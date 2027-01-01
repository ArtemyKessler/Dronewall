#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
using namespace juce;
// Offline render through the finished VST3, with automation: dwrender Dronewall.vst3 jobs.json (see Tools/demo/render.py)
int main (int, char** v)
{
    ScopedJuceInitialiser_GUI g; VST3PluginFormat f; OwnedArray<PluginDescription> d; f.findAllTypesForFile (d, v[1]); String err;
    auto job = JSON::parse (File (v[2])); auto* mm = MessageManager::getInstance(); int bad = 0;
    for (auto& j : *job.getArray())
    {
        auto p = f.createInstanceFromDescription (*d[0], 44100, 256, err); if (! p) return 3;
        XmlElement in ("DRONEWALL"); if (j["amp"].toString().isNotEmpty()) in.setAttribute ("ampFile", j["amp"].toString()); if (j["cab"].toString().isNotEmpty()) in.setAttribute ("cabFile", j["cab"].toString());
        for (auto& kv : j["set"].getDynamicObject()->getProperties()) { auto* e = in.createNewChildElement ("PARAM"); e->setAttribute ("id", kv.name.toString()); e->setAttribute ("value", (double) kv.value); }
        MemoryBlock a, b; AudioProcessor::copyXmlToBinary (in, a); XmlElement out ("VST3PluginState"); out.createNewChildElement ("IComponent")->addTextElement (a.toBase64Encoding()); AudioProcessor::copyXmlToBinary (out, b);
        p->prepareToPlay (44100, 256); p->setStateInformation (b.getData(), (int) b.getSize()); mm->runDispatchLoopUntil (500); p->releaseResources(); p->setNonRealtime (true); p->prepareToPlay (44100, 256);
        for (int k = 0; k < 400; ++k) { AudioBuffer<float> z (2, 256); z.clear(); MidiBuffer m; p->processBlock (z, m); if (k % 40 == 0) mm->runDispatchLoopUntil (40); }
        AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (File (j["in"].toString()))); const int len = (int) r->lengthInSamples;
        AudioBuffer<float> x (2, len); r->read (&x, 0, len, 0, true, true); if (r->numChannels == 1) x.copyFrom (1, 0, x, 0, 0, len);
        std::map<String, AudioProcessorParameter*> byName; for (auto* q : p->getParameters()) byName[q->getName (100)] = q;
        for (int s = 0; s < len; s += 256)
        {
            const int n = jmin (256, len - s); const double t = s / 44100.0;
            if (auto* au = j["auto"].getArray()) for (auto& e : *au)   // [name, time, normalised, ramp seconds from previous value]
            {
                const double t0 = e[1], ramp = e[4]; if (t < t0 || t > t0 + ramp + 0.01) continue;
                auto it = byName.find (e[0].toString()); if (it == byName.end()) { std::cout << "no param " << e[0].toString() << "\n"; return 4; }
                const double k = ramp > 0 ? jlimit (0.0, 1.0, (t - t0) / ramp) : 1.0; it->second->setValue ((float) ((double) e[2] + ((double) e[3] - (double) e[2]) * k));
            }
            AudioBuffer<float> w (x.getArrayOfWritePointers(), 2, s, n); MidiBuffer m; p->processBlock (w, m);
        }
        File o (j["out"].toString()); o.deleteFile(); WavAudioFormat wf; std::unique_ptr<AudioFormatWriter> wr (wf.createWriterFor (new FileOutputStream (o), 44100, 2, 24, {}, 0)); wr->writeFromAudioSampleBuffer (x, 0, len);
        std::cout << o.getFileName() << "  latency " << p->getLatencySamples() << "  peak " << x.getMagnitude (0, len) << std::endl; if (j["amp"].toString().isNotEmpty() && p->getLatencySamples() == 0) ++bad;
    }
    return bad;
}

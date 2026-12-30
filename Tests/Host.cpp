#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>
using namespace juce;
struct Win : DocumentWindow { Win() : DocumentWindow ("host", Colours::black, 0) { setUsingNativeTitleBar (true); } void closeButtonPressed() override {} };
struct App { std::unique_ptr<AudioPluginInstance> p; std::atomic<bool> run { true }; std::atomic<long> blocks { 0 }; std::atomic<float> peak { 0 };
 void audio() { Random r; double ph = 0; while (run) { int n = 1 + r.nextInt (512); AudioBuffer<float> b (2, n); for (int i = 0; i < n; ++i) { float v = 0.2f * (float) std::sin (ph); ph += 0.00784; b.setSample (0, i, v); b.setSample (1, i, v); } MidiBuffer m; p->processBlock (b, m); peak = jmax (peak.load(), b.getMagnitude (0, n)); ++blocks; Thread::sleep (2); } } };
struct Seq : Timer { App& a; std::unique_ptr<Win> w; int step = 0; Seq (App& x) : a (x) { startTimer (400); }
 void timerCallback() override { if (step == 16) { stopTimer(); w.reset(); MessageManager::getInstance()->stopDispatchLoop(); return; }
  if (step % 2 == 0) { w = std::make_unique<Win>(); auto* e = a.p->createEditor(); w->setContentOwned (e, true); w->setTopLeftPosition (50, 50); w->setVisible (true); std::cout << "open " << e->getWidth() << "x" << e->getHeight() << std::endl; }
  else { w.reset(); std::cout << "closed, blocks " << a.blocks << std::endl; } ++step; } };
// loadcheck: hands the real plugin a project that names a capture. At 44.1 kHz a loaded capture reports 27 samples of latency.
static int loadcheck (AudioPluginInstance& p, const char* path)
{
    XmlElement in ("DRONEWALL"); in.setAttribute ("ampFile", String (path)); MemoryBlock a; AudioProcessor::copyXmlToBinary (in, a);
    XmlElement out ("VST3PluginState"); out.createNewChildElement ("IComponent")->addTextElement (a.toBase64Encoding()); MemoryBlock b; AudioProcessor::copyXmlToBinary (out, b);
    p.prepareToPlay (44100, 512); p.setStateInformation (b.getData(), (int) b.getSize()); MessageManager::getInstance()->runDispatchLoopUntil (600); p.releaseResources(); p.prepareToPlay (44100, 512);
    float peak = 0; bool finite = true; double ph = 0;
    for (int k = 0; k < 170; ++k)
    {
        AudioBuffer<float> b2 (2, 512); MidiBuffer m;
        for (int i = 0; i < 512; ++i) { const float v = 0.2f * (float) std::sin (ph); ph += 0.0157; b2.setSample (0, i, v); b2.setSample (1, i, v); }
        p.processBlock (b2, m); for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b2.getSample (0, i)); peak = jmax (peak, b2.getMagnitude (0, 512));
    }
    const bool ok = p.getLatencySamples() > 0 && finite && peak > 1.0e-4f;
    std::cout << File (path).getFileName() << ": latency " << p.getLatencySamples() << ", peak " << peak << (ok ? "  ok" : "  FAILED") << std::endl; return ok ? 0 : 1;
}
int main (int argc, char** v) { ScopedJuceInitialiser_GUI g; VST3PluginFormat f; OwnedArray<PluginDescription> d; f.findAllTypesForFile (d, v[1]); if (d.isEmpty()) { std::cout << "not found\n"; return 2; }
 App a; String err; a.p = f.createInstanceFromDescription (*d[0], 44100, 512, err); if (! a.p) { std::cout << err << std::endl; return 3; }
 if (argc > 2) { int bad = 0; for (int i = 2; i < argc; ++i) bad += loadcheck (*a.p, v[i]); a.p.reset(); return bad; }
 a.p->prepareToPlay (44100, 512); std::thread t ([&] { a.audio(); }); { Seq s (a); MessageManager::getInstance()->runDispatchLoop(); } a.run = false; t.join();
 MemoryBlock mb; a.p->getStateInformation (mb); a.p->setStateInformation (mb.getData(), (int) mb.getSize()); a.p->releaseResources(); a.p.reset(); std::cout << d[0]->name << " done, peak " << a.peak << std::endl; return 0; }

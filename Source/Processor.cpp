#include "Processor.h"
#include "Editor.h"
using namespace juce;

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    using FP = AudioParameterFloat; using Attr = AudioParameterFloatAttributes;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dB = Attr().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; });
    auto pct = Attr().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto sec = Attr().withStringFromValueFunction ([] (float v, int) { return String (v, v < 10 ? 1 : 0) + " s"; });
    auto secInf = Attr().withStringFromValueFunction ([] (float v, int) { return v >= 59.9f ? String ("endless") : String (v, v < 10 ? 1 : 0) + " s"; });
    auto met = Attr().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " m"; });
    auto skew = [] (float a, float b, float mid) { NormalisableRange<float> r (a, b); r.setSkewForCentre (mid); return r; };
    auto add = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, Attr a)
    { l.add (std::make_unique<FP> (ParameterID { id, 1 }, name, r, def, a)); };
    add ("input",   "Input",    { -24, 36 }, 0, dB);
    add ("level",   "Level",    { -36, 18 }, 0, dB);
    add ("feedback","Feedback", { 0, 100 }, 40, pct);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "harmonic", 1 }, "Harmonic",
        StringArray { "same note", "octave", "octave + fifth", "two octaves", "two octaves + third", "three octaves" }, 2));
    add ("bloom",   "Bloom",    skew (0.2f, 20, 3), 3, sec);
    add ("decay",   "Decay",    skew (0.5f, 60, 10), 10, secInf);
    add ("howl",    "Howl",     { 0, 100 }, 0, pct);
    add ("distance","Distance", skew (0.5f, 15, 4), 3, met);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "freezeSource", 1 }, "Freeze Source", StringArray { "after amp", "before amp" }, 0));
    add ("freezeLevel", "Freeze Level", { -36, 12 }, 0, dB);
    add ("freezeFade",  "Freeze Fade", skew (0.05f, 20, 2), 1.5f, sec);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "cab", 2 }, "Cabinet", true));
    add ("sub", "Sub", { 0, 100 }, 0, pct);
    auto cents = Attr().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " ct"; });
    auto ms = Attr().withStringFromValueFunction ([] (float v, int) { return String (v, v < 10 ? 1 : 0) + " ms"; });
    auto pan = Attr().withStringFromValueFunction ([] (float v, int) { const int i = roundToInt (v); return i == 0 ? String ("centre") : String (std::abs (i)) + (i < 0 ? " L" : " R"); });
    // Stacks 2 to 4 start detuned, delayed and spread, so switching one on is already a wall.
    static constexpr float pans[] { 0, -80, 80, 0 }, tune[] { 0, -7, 6, -13 }, late[] { 0, 11, 17, 29 };
    for (int i = 0; i < dw::kStacks; ++i)
    {
        const String n = "Stack " + String (i + 1) + " ";
        auto id = [i] (const char* w) { return ParameterID { DronewallProcessor::stackId (i, w), 3 }; };
        if (i > 0) l.add (std::make_unique<AudioParameterBool> (id ("on"), n + "On", false));
        if (i > 0) l.add (std::make_unique<AudioParameterBool> (ParameterID { DronewallProcessor::cabId (i), 3 }, n + "Cabinet", true));
        l.add (std::make_unique<FP> (id ("level"), n + "Level", NormalisableRange<float> (-36, 12), 0.0f, dB));
        l.add (std::make_unique<FP> (id ("pan"), n + "Pan", NormalisableRange<float> (-100, 100), pans[i], pan));
        l.add (std::make_unique<FP> (id ("detune"), n + "Detune", NormalisableRange<float> (-50, 50), tune[i], cents));
        l.add (std::make_unique<FP> (id ("delay"), n + "Delay", skew (0, 100, 25), late[i], ms));
    }
    return l;
}

DronewallProcessor::DronewallProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
      state (*this, nullptr, "DRONEWALL", layout())
{
    pIn = raw ("input"); pLevel = raw ("level"); pFb = raw ("feedback"); pHarm = raw ("harmonic"); pBloom = raw ("bloom");
    pDecay = raw ("decay"); pHowl = raw ("howl"); pDist = raw ("distance"); pFrz = raw ("freeze"); pFrzSrc = raw ("freezeSource");
    pFrzLvl = raw ("freezeLevel"); pFrzFade = raw ("freezeFade"); pSub = raw ("sub");
    for (int i = 0; i < dw::kStacks; ++i)
        pStack[i] = { i > 0 ? raw (stackId (i, "on")) : nullptr, raw (cabId (i)), raw (stackId (i, "level")), raw (stackId (i, "pan")), raw (stackId (i, "detune")), raw (stackId (i, "delay")) };
}

bool DronewallProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    auto ok = [] (const AudioChannelSet& s) { return s == AudioChannelSet::mono() || s == AudioChannelSet::stereo(); };
    return ok (b.getMainInputChannelSet()) && ok (b.getMainOutputChannelSet());
}

void DronewallProcessor::prepareToPlay (double sr, int block)
{
    engine.prepare (sr);
    mono.assign ((size_t) jmax (block, 8192), 0); right.assign (mono.size(), 0);
    setLatencySamples (engine.latencySamples());
}

void DronewallProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd;
    const int total = b.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    if (mono.empty() || outs == 0 || b.getNumChannels() == 0) return;
    dw::Params p;
    p.inputDb = *pIn; p.levelDb = *pLevel; p.feedback = *pFb * 0.01f;
    static constexpr int mult[] { 1, 2, 3, 4, 5, 8 };
    p.harmonic = mult[jlimit (0, 5, (int) *pHarm)];
    p.bloomS = *pBloom; p.decayS = *pDecay; p.holdForever = *pDecay >= 59.9f;
    p.howl = *pHowl * 0.01f; p.distanceM = *pDist;
    p.freeze = *pFrz > 0.5f; p.freezePre = *pFrzSrc > 0.5f; p.freezeDb = *pFrzLvl; p.freezeFadeS = *pFrzFade; p.sub = *pSub * 0.01f;
    for (int i = 0; i < dw::kStacks; ++i)
    {
        const auto& q = pStack[i];
        p.stacks[i] = { i == 0 || *q.on > 0.5f, *q.cab > 0.5f, *q.level, *q.pan * 0.01f, *q.cents, *q.delay };
    }

    for (int s = 0; s < total;)
    {
        const int n = jmin (total - s, (int) mono.size());
        if (ins >= 2) for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (b.getSample (0, s + i) + b.getSample (1, s + i));
        else if (ins == 1) std::copy_n (b.getReadPointer (0, s), n, mono.data());
        else std::fill_n (mono.data(), n, 0.0f);
        if (outs >= 2) engine.process (mono.data(), b.getWritePointer (0, s), b.getWritePointer (1, s), n, p);
        else
        {
            engine.process (mono.data(), b.getWritePointer (0, s), right.data(), n, p);
            for (int i = 0; i < n; ++i) b.setSample (0, s + i, 0.5f * (b.getSample (0, s + i) + right[(size_t) i]));
        }
        s += n;
    }
}

void DronewallProcessor::load (int i, const File& f, const ToneInfo& tone)
{
    String err; const int stack = i / 2;
    if (! f.existsAsFile()) err = "file not found";
    else if (isAmp (i))
    {
        try { engine.loadAmp (stack, f); }
        catch (const std::exception& e)
        {
            const String why (CharPointer_UTF8 (e.what()));
            err = why.contains ("Could not parse .nam") ? String ("The file is damaged")
                                                        : "Cannot load: " + (why.contains ("]: ") ? why.fromLastOccurrenceOf ("]: ", false, false) : why);
            const auto log = t3k::Client::modelCacheDirectory().getParentDirectory().getChildFile ("log.txt");
            log.getParentDirectory().createDirectory();
            log.appendText (Time::getCurrentTime().toISO8601 (true) + "  load, " + String (f.getSize()) + " bytes: " + why + "\r\n");
        }
    }
    else err = engine.loadCab (stack, f);
    if (err.isNotEmpty()) { if (isAmp (i)) engine.clearAmp (stack); else engine.clearCab (stack); }
    { const ScopedLock sl (slotLock); slots[i] = { f.getFullPathName(), err, tone }; }
    triggerAsyncUpdate();
}
void DronewallProcessor::clear (int i)
{
    if (isAmp (i)) engine.clearAmp (i / 2); else engine.clearCab (i / 2);
    { const ScopedLock sl (slotLock); slots[i] = {}; }
    triggerAsyncUpdate();
}

// The first stack keeps the names from version 0.1, so older projects open.
static String slotKey (int i) { return (i < 2 ? String() : "s" + String (i / 2 + 1)) + (isAmp (i) ? "amp" : "cab"); }

void DronewallProcessor::getStateInformation (MemoryBlock& mb)
{
    auto t = state.copyState();
    for (int i = 0; i < dw::kStacks * 2; ++i) { const auto s = slot (i); t.setProperty (slotKey (i) + "File", s.path, nullptr); s.tone.write (t, slotKey (i)); }
    if (auto xml = t.createXml()) copyXmlToBinary (*xml, mb);
}
void DronewallProcessor::setStateInformation (const void* d, int n)
{
    auto xml = getXmlFromBinary (d, n);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
    auto t = ValueTree::fromXml (*xml);
    state.replaceState (t.createCopy());
    for (int i = 0; i < dw::kStacks * 2; ++i)
    {
        const String f = t.getProperty (slotKey (i) + "File").toString();
        if (File::isAbsolutePath (f)) load (i, File (f), ToneInfo::read (t, slotKey (i))); else clear (i);
    }
}
AudioProcessorEditor* DronewallProcessor::createEditor() { return new DronewallEditor (*this); }
#if ! DW_TEST
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DronewallProcessor(); }
#endif

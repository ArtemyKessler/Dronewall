#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Tones.h"

class DronewallProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    DronewallProcessor();
    ~DronewallProcessor() override { cancelPendingUpdate(); }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dronewall"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    struct Slot { juce::String path, error; ToneInfo tone; };
    void load (int slot, const juce::File&, const ToneInfo& = {});
    void clear (int slot);
    Slot slot (int i) const { const juce::ScopedLock sl (slotLock); return slots[i]; }
    static juce::String cabId (int stack) { return stack == 0 ? "cab" : "cab" + juce::String (stack + 1); }
    static juce::String stackId (int stack, const char* what) { return "s" + juce::String (stack + 1) + what; }
    int selectedStack = 0;   // which stack the window shows

    juce::AudioProcessorValueTreeState state;
    dw::Engine engine;
    ToneBrowser tones { *this };
private:
    void handleAsyncUpdate() override { setLatencySamples (engine.latencySamples()); }
    std::atomic<float>* raw (const juce::String& id) { return state.getRawParameterValue (id); }
    juce::CriticalSection slotLock; Slot slots[dw::kStacks * 2];
    std::vector<float> mono, right;
    std::atomic<float> *pIn, *pLevel, *pFb, *pHarm, *pBloom, *pDecay, *pHowl, *pDist, *pFrz, *pFrzSrc, *pFrzLvl, *pFrzFade, *pSub;
    struct { std::atomic<float> *on, *cab, *level, *pan, *cents, *delay; } pStack[dw::kStacks];
};

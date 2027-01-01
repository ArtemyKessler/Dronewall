#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <memory>
#include <vector>

namespace dw
{
constexpr int kChunk = 64; // internal block; also the shortest feedback loop

constexpr int kStacks = 4;

struct StackParams
{
    bool on = false;
    bool cab = true;         // off for captures that already contain a cabinet
    float levelDb = 0, pan = 0, cents = 0, delayMs = 0; // pan -1..1
};

struct Params
{
    float sub = 0;           // 0..1, one octave down, before the amps
    StackParams stacks[kStacks]; // the first is always on
    float inputDb = 0, levelDb = 0;
    float feedback = 0;      // 0..1
    int harmonic = 1;        // multiple of the tracked note
    float bloomS = 3, decayS = 8;
    bool holdForever = false;
    float howl = 0;          // 0..1
    float distanceM = 3;
    bool freeze = false;
    bool freezePre = false;
    float freezeDb = 0, freezeFadeS = 1.5f;
};

/** Monophonic pitch tracker (normalised square difference), 25..700 Hz. */
class PitchTracker
{
public:
    void prepare (double sr);
    void process (const float* x, int n);
    float hz() const { return pitch; }       // last confident pitch, 0 if none yet
private:
    void analyse();
    void consider (float hz);
    float strength (double hz) const;        // how much of one frequency is in the analysed stretch
    static constexpr int W = 1024, Hop = 256;
    double decRate = 6000;
    int factor = 8, phase = 0, fill = 0;
    float lp[4] {}, lpCoef = 0.2f;
    std::vector<float> ring, lin, nsdf;
    int pos = 0;
    float hist[2] {}, pitch = 0;
    float fast = 0, slow = 0, fastFall = 0, slowRise = 0;
    int sinceAttack = 0, attackSpan = 0, other = 0;   // samples, samples, readings
};

/** Infinite hold: averages the spectrum of the last moment and resynthesises it with random phases. */
class Freezer
{
public:
    Freezer() : fft (Order) {}
    void prepare (double sr);
    void capture (const std::vector<float>& ring, int writePos);
    void next (float* l, float* r, int n);   // overwrites l and r
    bool active() const { return running; }
    void stop() { running = false; }
private:
    static constexpr int Order = 14, N = 1 << Order, Hop = N / 4, Frames = 4;
    static constexpr int CapLen = N + (Frames - 1) * Hop;
    void synth (int ch);
    juce::dsp::FFT fft;
    std::vector<float> window, cap, work, mag, ola[2];
    int stage = 0, hopPos = 0;
    bool running = false, pendingR = false;
    juce::Random rng { 1977 };
    friend class Engine;
};

/** Delay line that can also run at a slightly or very different speed. When it runs out of room it
    jumps by a stretch that lines up with what was just played, so held notes stay smooth. */
class Shifter
{
public:
    void prepare (double sr, float minJumpMs, float maxJumpMs);
    void process (const float* in, float* out, int n, double ratio, float delaySamples);
private:
    float read (double delay) const;
    int bestJump (double from, int direction) const;
    std::vector<float> ring; int mask = 0, pos = 0;
    int minJump = 0, maxJump = 0, window = 0, fadeLen = 1, fade = 0;
    double off = 0, offOld = 0; float base = 0;
};

class AmpModel; // NAM model plus sample-rate conversion

class Engine
{
public:
    Engine();
    ~Engine();
    void prepare (double sr);
    /** in: mono. outL/outR may alias in. Any n. */
    void process (const float* in, float* outL, float* outR, int n, const Params&);

    /** Throws std::exception when the file cannot be used. Not for the audio thread. */
    void loadAmp (int stack, const juce::File&);
    void clearAmp (int stack);
    juce::String loadCab (int stack, const juce::File&); // returns an error or empty
    void clearCab (int stack);
    int latencySamples() const { return latency.load(); }

    std::atomic<float> noteHz { 0 }, feedbackHz { 0 }, feedbackLevel { 0 }, outPeak { 0 };

private:
    void chunk (const float* in, float* outL, float* outR, int n, const Params&);
    using F = juce::dsp::IIR::Filter<float>;
    struct Cab { F hp, lp1, lp2, bump; };
    struct Stack
    {
        Stack();
        ~Stack();
        std::unique_ptr<AmpModel> amp;
        juce::dsp::Convolution conv { juce::dsp::Convolution::Latency { 0 } };
        std::atomic<bool> ownCab { false };
        Cab builtIn;
        Shifter shifter;
        float l = 0, r = 0;
    };
    void builtInAmp (float* x, int n);
    static void builtInCab (Cab&, float* x, int n);
    static void convolve (Stack&, float* x, int n);
    void swapAmp (int stack, std::unique_ptr<AmpModel>);
    void shareCab();         // stacks without a cabinet of their own use the first one's

    double sr = 0;
    juce::SpinLock ampLock;
    Stack stacks[kStacks];
    std::atomic<int> latency { 0 };
    juce::AudioBuffer<float> firstIr; double firstIrRate = 0;

    Shifter octave;
    PitchTracker tracker;
    Freezer freezer;
    std::vector<float> preRing, postRing; int ringPos = 0;
    bool wasFrozen = false; float freezeGain = 0;

    float env = 0, ref = 0, bloom = 0, logHz = 0; double oscPhase = 0, driftPhase = 0;
    bool note = false;
    float inGain = 1, outGain = 1, fbAmt = 0, howlAmt = 0, frzLvl = 1, delay = 400;

    F ampHp, ampMid, ampPost, howlHp, howlLp, dcL, dcR, subLp1, subLp2;
    float subAmt = 0, wallNorm = 1;
};
} // namespace dw

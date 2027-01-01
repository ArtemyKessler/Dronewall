#include "Engine.h"
#include "NAM/get_dsp.h"
#include "NAM/container.h"
#include "NAM/convnet.h"
#include "NAM/linear.h"
#include "NAM/lstm.h"
#include "NAM/sequential.h"
#include "NAM/wavenet/model.h"
// Two iPlug2 names that the resampler expects from its host project.
#define DEFAULT_BLOCK_SIZE 1024
namespace iplug { constexpr double PI = 3.14159265358979323846; }
#include "dsp/ResamplingContainer/ResamplingContainer.h"

namespace dw
{
static float db (float d) { return std::pow (10.0f, d * 0.05f); }

//==============================================================================
void PitchTracker::prepare (double sr)
{
    factor = juce::jmax (1, (int) std::lround (sr / 6000.0));
    decRate = sr / factor;
    lpCoef = 1.0f - (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 900.0 / sr);
    ring.assign (W, 0); lin.assign (W, 0); nsdf.assign (W, 0);
    pos = fill = phase = 0; pitch = 0;
    std::fill (std::begin (lp), std::end (lp), 0.0f);
    std::fill (std::begin (hist), std::end (hist), 0.0f);
    fast = slow = 0; other = 0;
    fastFall = (float) std::exp (-1.0 / (0.06 * sr)); slowRise = 1.0f - (float) std::exp (-1.0 / (0.1 * sr));
    attackSpan = (int) (0.6 * sr); sinceAttack = attackSpan;
}

void PitchTracker::process (const float* x, int n)
{
    for (int i = 0; i < n; ++i)
    {
        float v = x[i];
        fast = juce::jmax (std::abs (v), fast * fastFall);
        if (fast > 0.003f && fast > 1.8f * slow) sinceAttack = 0;
        else if (sinceAttack < attackSpan) ++sinceAttack;
        slow += slowRise * (fast - slow);
        for (auto& s : lp) { s += lpCoef * (v - s); v = s; }
        if (++phase < factor) continue;
        phase = 0;
        ring[(size_t) pos] = v;
        pos = (pos + 1) % W;
        if (++fill >= Hop) { fill = 0; analyse(); }
    }
}

void PitchTracker::analyse()
{
    for (int i = 0; i < W; ++i) lin[(size_t) i] = ring[(size_t) ((pos + i) % W)];
    const int maxLag = juce::jmin (W / 2, (int) (decRate / 25.0)), minLag = (int) (decRate / 700.0);
    const int len = W - maxLag;
    float e0 = 0, eL = 0;
    for (int i = 0; i < len; ++i) e0 += lin[(size_t) i] * lin[(size_t) i];
    if (e0 / (float) len < 1.0e-7f) { hist[0] = hist[1] = 0; other = 0; return; }
    eL = e0;
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        const float* a = lin.data(); const float* b = a + lag;
        float s[4] {};
        int i = 0;
        for (; i + 4 <= len; i += 4) for (int k = 0; k < 4; ++k) s[k] += a[i + k] * b[i + k];
        nsdf[(size_t) lag] = 2.0f * (s[0] + s[1] + s[2] + s[3]) / (e0 + eL + 1.0e-12f);
        eL += b[len] * b[len] * (lag < maxLag ? 1.0f : 0.0f) - b[0] * b[0];
    }
    int lag = 0;
    while (lag < maxLag && nsdf[(size_t) lag] > 0) ++lag;       // leave the zero-lag lobe
    lag = juce::jmax (lag, minLag, 1);
    float best = 0;
    for (int i = lag; i < maxLag; ++i) best = juce::jmax (best, nsdf[(size_t) i]);
    if (best < 0.8f) return;
    for (int i = lag; i < maxLag; ++i)
    {
        const float a = nsdf[(size_t) i - 1], b = nsdf[(size_t) i], c = nsdf[(size_t) i + 1];
        if (b >= 0.92f * best && b >= a && b >= c)
        {
            const float den = a - 2 * b + c;
            const float off = std::abs (den) > 1.0e-9f ? 0.5f * (a - c) / den : 0.0f;
            float hz = (float) decRate / ((float) i + off);
            // Two strings a fifth apart repeat together an octave below the root, where nothing sounds.
            const float own = strength (hz), second = strength (2.0 * hz), third = strength (3.0 * hz);
            if (own < 0.04f * juce::jmax (second, third)) hz *= 2.0f;
            consider (hz);
            return;
        }
    }
}

float PitchTracker::strength (double hz) const
{
    float re = 0, im = 0;
    const float w = (float) (juce::MathConstants<double>::twoPi * hz / decRate), h = juce::MathConstants<float>::twoPi / (float) W;
    for (int i = 0; i < W; ++i)
    {
        const float v = lin[(size_t) i] * (0.5f - 0.5f * std::cos (h * (float) i));
        re += v * std::cos (w * (float) i); im += v * std::sin (w * (float) i);
    }
    return std::sqrt (re * re + im * im);
}

/** Decides whether a reading may move the note. A ringing chord loses its strings one by one and a muted one
    leaves scraps, and both read as other notes; only a new attack, a bend or a slide is really a change. */
void PitchTracker::consider (float hz)
{
    hist[1] = hist[0]; hist[0] = hz;
    const auto close = [] (float a, float b, float tolerance) { return b > 0 && std::abs (a / b - 1.0f) < tolerance; };
    if (! close (hist[0], hist[1], 0.03f)) { other = 0; return; }

    float all = 0, end = 0;
    for (int i = 0; i < W; ++i) { const float e = lin[(size_t) i] * lin[(size_t) i]; all += e; if (i >= W * 3 / 4) end += e; }
    if (end * 4.0f < 0.25f * all) { other = 0; return; }     // the sound is being cut off

    if (pitch <= 0 || sinceAttack < attackSpan || close (hz, pitch, 0.1f)) { pitch = hz; other = 0; return; }

    // A quiet legato change has no attack: believe it once it has lasted, unless it is just a partial of the same note.
    const float ratio = hz > pitch ? hz / pitch : pitch / hz;
    for (float r : { 1.5f, 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f }) if (close (ratio, r, 0.03f)) { other = 0; return; }
    if (++other >= 10) { pitch = hz; other = 0; }            // about 0.4 s
}

//==============================================================================
void Freezer::prepare (double)
{
    window.resize (N);
    for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    cap.assign (CapLen, 0); work.assign (2 * N, 0); mag.assign (N / 2 + 1, 0);
    for (auto& o : ola) o.assign (N, 0);
    running = false; stage = 0; hopPos = 0;
}

void Freezer::capture (const std::vector<float>& ring, int writePos)
{
    const int size = (int) ring.size();
    int p = writePos - CapLen; while (p < 0) p += size;
    const int first = juce::jmin (CapLen, size - p);
    std::copy_n (ring.data() + p, first, cap.data());
    std::copy_n (ring.data(), CapLen - first, cap.data() + first);
    std::fill (mag.begin(), mag.end(), 0.0f);
    if (! running) for (auto& o : ola) std::fill (o.begin(), o.end(), 0.0f);
    stage = 0; hopPos = 0; running = true; pendingR = false;
}

void Freezer::synth (int ch)
{
    for (int k = 0; k <= N / 2; ++k)
    {
        const float ph = rng.nextFloat() * juce::MathConstants<float>::twoPi;
        const float m = (k == 0 || k == N / 2) ? 0.0f : mag[(size_t) k];
        work[(size_t) (2 * k)] = m * std::cos (ph);
        work[(size_t) (2 * k + 1)] = m * std::sin (ph);
    }
    fft.performRealOnlyInverseTransform (work.data());
    auto& o = ola[ch];
    const float g = 1.0f / 0.75f; // Hann analysis and synthesis, four overlapping frames
    for (int i = 0; i < N; ++i) o[(size_t) i] += work[(size_t) i] * window[(size_t) i] * g;
}

void Freezer::next (float* l, float* r, int n)
{
    juce::FloatVectorOperations::clear (l, n);
    juce::FloatVectorOperations::clear (r, n);
    if (! running) return;
    if (stage < Frames) // one FFT per chunk, so pressing the button never spikes the CPU
    {
        std::fill (work.begin(), work.end(), 0.0f);
        for (int i = 0; i < N; ++i) work[(size_t) i] = cap[(size_t) (stage * Hop + i)] * window[(size_t) i];
        fft.performRealOnlyForwardTransform (work.data(), true);
        for (int k = 0; k <= N / 2; ++k)
        {
            const float re = work[(size_t) (2 * k)], im = work[(size_t) (2 * k + 1)];
            mag[(size_t) k] += (re * re + im * im) / (float) Frames;
        }
        if (++stage == Frames) { for (auto& m : mag) m = std::sqrt (m); hopPos = Hop; }
        return;
    }
    if (pendingR) { synth (1); pendingR = false; }
    for (int i = 0; i < n; ++i)
    {
        if (hopPos >= Hop)
        {
            for (auto& o : ola) { std::copy (o.begin() + Hop, o.end(), o.begin()); std::fill (o.end() - Hop, o.end(), 0.0f); }
            synth (0);
            // The new right frame starts at zero under its window, so doing it one chunk later is inaudible.
            if (i == 0) pendingR = true; else synth (1);
            hopPos = 0;
        }
        l[i] = ola[0][(size_t) hopPos];
        r[i] = ola[1][(size_t) hopPos];
        ++hopPos;
    }
}

//==============================================================================
void Shifter::prepare (double sr, float minMs, float maxMs)
{
    int size = 1; while (size < (int) (sr * 0.4)) size <<= 1;
    ring.assign ((size_t) size, 0); mask = size - 1; pos = 0;
    minJump = (int) (sr * minMs * 0.001); maxJump = (int) (sr * maxMs * 0.001);
    window = (int) (sr * 0.02); fadeLen = juce::jmax (1, (int) (sr * 0.012));
    off = offOld = 0; fade = 0; base = 0;
}

float Shifter::read (double delay) const
{
    const double p = (double) (pos + mask + 1) - delay; const int i = (int) p; const float t = (float) (p - i);
    const float a = ring[(size_t) ((i - 1) & mask)], b = ring[(size_t) (i & mask)], c = ring[(size_t) ((i + 1) & mask)], d = ring[(size_t) ((i + 2) & mask)];
    return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

int Shifter::bestJump (double from, int dir) const
{
    const int r0 = pos + mask + 1 - (int) from;
    auto score = [&] (int j, int step)
    {
        float xy = 0, yy = 1.0e-9f;
        for (int k = 0; k < window; k += step)
        {
            const float x = ring[(size_t) ((r0 - k) & mask)], y = ring[(size_t) ((r0 + dir * j - k) & mask)];
            xy += x * y; yy += y * y;
        }
        return xy / std::sqrt (yy);
    };
    const int coarse = juce::jmax (1, minJump / 150);
    int best = maxJump; float top = -1.0e9f;
    for (int j = minJump; j <= maxJump; j += coarse) if (const float s = score (j, 4); s > top) { top = s; best = j; }
    const int lo = juce::jmax (minJump, best - coarse), hi = juce::jmin (maxJump, best + coarse); top = -1.0e9f;
    for (int j = lo; j <= hi; ++j) if (const float s = score (j, 2); s > top) { top = s; best = j; }
    return best;
}

void Shifter::process (const float* in, float* out, int n, double ratio, float target)
{
    const double drift = 1.0 - ratio; const bool still = std::abs (drift) < 1.0e-6;
    const float step = (target - base) / (float) n * juce::jmin (1.0f, (float) n / 2000.0f); // glide, so moving the knob does not zip
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) pos] = in[i];
        base += step;
        if (! still) { off += drift; offOld += drift; }
        if (fade == 0)
        {
            double next = off;
            if (still) next = 0;
            else if (drift > 0 && off > maxJump + 2) next = off - bestJump (base + off, 1);
            else if (drift < 0 && off < 3)           next = off + bestJump (base + off, -1);
            if (next != off) { offOld = off; off = next; fade = fadeLen; }
        }
        if (still && fade == 0 && base < 0.01f) out[i] = in[i];
        else
        {
            // The newest sample is `pos`; the interpolator looks two ahead.
            auto at = [&] (double o) { return read (juce::jmax (o + base, still ? 0.0 : 2.0) ); };
            if (still && fade == 0) out[i] = base < 2.0f ? in[i] + (read (2.0) - in[i]) * base * 0.5f : read (base);
            else
            {
                float y = at (juce::jmax (0.0, off) + (still ? 2.0 : 0.0));
                if (fade > 0) { const float t = (float) fade / (float) fadeLen; y += (at (juce::jmax (0.0, offOld) + (still ? 2.0 : 0.0)) - y) * t; --fade; }
                out[i] = y;
            }
        }
        pos = (pos + 1) & mask;
    }
}

//==============================================================================
/** NAM Core registers its formats from static objects. JUCE builds the plugin through a static library,
    where the linker drops files nobody refers to, and the formats with them. Naming them here keeps them. */
static void registerFormats()
{
    static const bool once = []
    {
        auto& r = nam::ConfigParserRegistry::instance();
        const std::pair<const char*, nam::ConfigParserFunction> all[] {
            { "WaveNet", nam::wavenet::create_config }, { "SlimmableContainer", nam::container::create_config },
            { "LSTM", nam::lstm::create_config },       { "ConvNet", nam::convnet::create_config },
            { "Linear", nam::linear::create_config },   { "Sequential", nam::sequential::create_config } };
        for (auto& [name, make] : all) if (! r.has (name)) r.registerParser (name, make);
        return true;
    }();
    juce::ignoreUnused (once);
}

class AmpModel
{
public:
    explicit AmpModel (const juce::File& f)
    {
       #if JUCE_WINDOWS
        const std::filesystem::path p (f.getFullPathName().toWideCharPointer());
       #else
        const std::filesystem::path p (f.getFullPathName().toStdString());
       #endif
        registerFormats();
        model = nam::get_dsp (p, nam::DspLoadOptions { false });
        if (model == nullptr) throw std::runtime_error ("not a NAM model");
        if (model->NumInputChannels() != 1 || model->NumOutputChannels() != 1) throw std::runtime_error ("only mono captures work");
        rate = model->GetExpectedSampleRate();
        if (rate <= 0) rate = 48000;
        if (model->HasLoudness()) gain = db ((float) (-18.0 - model->GetLoudness()));
    }
    void prepare (double hostRate)
    {
        resample = std::abs (hostRate - rate) > 0.5;
        if (resample)
        {
            rs = std::make_unique<Rs> (rate);
            rs->Reset (hostRate, kChunk);
            fn = [this] (float** i, float** o, int n) { model->process (i, o, n); };
        }
        const int maxBlock = (int) std::ceil (kChunk * rate / hostRate) + 8;
        model->SetPrewarmOnReset (true);
        model->Reset (rate, maxBlock);
    }
    void process (float* x, int n)
    {
        float* in[] { x }; float* out[] { tmp };
        if (resample) rs->ProcessBlock (in, out, n, fn);
        else          model->process (in, out, n);
        for (int i = 0; i < n; ++i) x[i] = tmp[i] * gain;
    }
    int latency() const { return resample ? rs->GetLatency() : 0; }
private:
    using Rs = dsp::ResamplingContainer<float, 1, 12>;
    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<Rs> rs;
    Rs::BlockProcessFunc fn;
    double rate = 48000; float gain = 1; bool resample = false;
    float tmp[kChunk] {};
};

//==============================================================================
Engine::Stack::Stack() = default;
Engine::Stack::~Stack() = default;
Engine::Engine() = default;
Engine::~Engine() = default;

void Engine::prepare (double newSr)
{
    sr = newSr;
    {
        const juce::SpinLock::ScopedLockType sl (ampLock);
        for (auto& k : stacks) if (k.amp) k.amp->prepare (sr);
        latency = stacks[0].amp ? stacks[0].amp->latency() : 0;
    }
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kChunk, 1 };
    using C = juce::dsp::IIR::Coefficients<float>;
    ampHp.coefficients   = C::makeHighPass (sr, 90.0f, 0.7f);
    ampMid.coefficients  = C::makeLowPass (sr, 4200.0f, 0.7f);
    ampPost.coefficients = C::makeHighShelf (sr, 1800.0f, 0.7f, 0.7f);
    howlHp.coefficients  = C::makeHighPass (sr, 90.0f, 0.7f);
    howlLp.coefficients  = C::makeLowPass (sr, 2200.0f, 0.7f);
    dcL.coefficients = C::makeFirstOrderHighPass (sr, 12.0f); dcR.coefficients = C::makeFirstOrderHighPass (sr, 12.0f);
    subLp1.coefficients = C::makeLowPass (sr, 500.0f, 0.6f); subLp2.coefficients = C::makeLowPass (sr, 900.0f, 0.7f);
    for (auto* f : { &ampHp, &ampMid, &ampPost, &howlHp, &howlLp, &dcL, &dcR, &subLp1, &subLp2 }) f->reset();
    for (auto& k : stacks)
    {
        k.conv.prepare (spec); k.conv.reset();
        k.builtIn.hp.coefficients   = C::makeHighPass (sr, 55.0f, 0.8f);
        k.builtIn.bump.coefficients = C::makePeakFilter (sr, 110.0f, 0.9f, 1.8f);
        k.builtIn.lp1.coefficients  = C::makeLowPass (sr, 3600.0f, 0.9f);
        k.builtIn.lp2.coefficients  = C::makeLowPass (sr, 5000.0f, 0.7f);
        for (auto* f : { &k.builtIn.hp, &k.builtIn.bump, &k.builtIn.lp1, &k.builtIn.lp2 }) f->reset();
        k.shifter.prepare (sr, 12.0f, 45.0f);
        k.l = k.r = 0;
    }
    octave.prepare (sr, 16.0f, 60.0f);
    subAmt = 0; wallNorm = 1;

    tracker.prepare (sr);
    freezer.prepare (sr);
    preRing.assign (1 << 16, 0); postRing.assign (1 << 16, 0); ringPos = 0;
    wasFrozen = false; freezeGain = 0; env = ref = bloom = 0; logHz = 0; note = false;
    fbAmt = howlAmt = 0;
}

void Engine::swapAmp (int i, std::unique_ptr<AmpModel> next)
{
    if (next && sr > 0) next->prepare (sr);
    const int l = next && sr > 0 ? next->latency() : 0;
    { const juce::SpinLock::ScopedLockType sl (ampLock); std::swap (stacks[i].amp, next); }
    if (i == 0) latency = l;
} // the old model is freed here, outside the lock

void Engine::loadAmp (int i, const juce::File& f) { swapAmp (i, std::make_unique<AmpModel> (f)); }
void Engine::clearAmp (int i) { swapAmp (i, nullptr); }

juce::String Engine::loadCab (int i, const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || rd->lengthInSamples < 8 || rd->sampleRate <= 0) return "not a readable audio file";
    const int len = (int) juce::jmin (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 0.5));
    juce::AudioBuffer<float> all ((int) rd->numChannels, len);
    rd->read (&all, 0, len, 0, true, true);
    juce::AudioBuffer<float> mono (1, len);
    mono.copyFrom (0, 0, all, 0, 0, len);
    // Half a second is plenty for a cabinet; fade the cut so that a room tail does not click.
    if (rd->lengthInSamples > len) mono.applyGainRamp (len - len / 8, len / 8, 1.0f, 0.0f);
    // Match loudness for pink-ish material between 70 Hz and 5 kHz, where a guitar lives.
    const int order = 15, size = 1 << order;
    std::vector<float> h ((size_t) size * 2, 0.0f);
    for (int i = 0; i < len; ++i) h[(size_t) (i % size)] += mono.getSample (0, i);
    juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (h.data(), true);
    double sum = 0, weight = 0;
    for (int k = 1; k < size / 2; ++k)
    {
        const double f = k * rd->sampleRate / size;
        if (f < 70 || f > 5000) continue;
        sum += (double) h[(size_t) k] * h[(size_t) k] / f; weight += 1.0 / f;
    }
    const double level = std::sqrt (sum / juce::jmax (1.0e-9, weight));
    if (! (level > 1.0e-7) || ! std::isfinite (level)) return "the file is silent";
    mono.applyGain ((float) (1.0 / level));
    auto& k = stacks[i];
    if (i == 0) { firstIr = mono; firstIrRate = rd->sampleRate; }
    k.conv.loadImpulseResponse (std::move (mono), rd->sampleRate, juce::dsp::Convolution::Stereo::no,
                                juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    k.ownCab = true;
    if (i == 0) shareCab();
    return {};
}
void Engine::clearCab (int i)
{
    stacks[i].ownCab = false;
    if (i == 0) firstIr.setSize (0, 0);
    shareCab();
}
void Engine::shareCab()
{
    if (firstIr.getNumSamples() == 0) return;
    for (int i = 1; i < kStacks; ++i)
        if (! stacks[i].ownCab)
        {
            auto copy = firstIr;
            stacks[i].conv.loadImpulseResponse (std::move (copy), firstIrRate, juce::dsp::Convolution::Stereo::no,
                                                juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        }
}

void Engine::builtInAmp (float* x, int n)
{
    for (int i = 0; i < n; ++i)
    {
        float v = ampHp.processSample (x[i]);
        v = std::tanh (18.0f * v + 0.15f) - 0.1489f;
        v = ampMid.processSample (v);
        v = std::tanh (5.0f * v);
        x[i] = 0.2f * ampPost.processSample (v);
    }
}
void Engine::builtInCab (Cab& c, float* x, int n)
{
    for (int i = 0; i < n; ++i)
        x[i] = c.lp2.processSample (c.lp1.processSample (c.bump.processSample (c.hp.processSample (x[i]))));
}
void Engine::convolve (Stack& k, float* x, int n)
{
    float* ch[] { x };
    juce::dsp::AudioBlock<float> block (ch, 1, (size_t) n);
    k.conv.process (juce::dsp::ProcessContextReplacing<float> (block));
}

void Engine::process (const float* in, float* l, float* r, int n, const Params& p)
{
    float peak = 0;
    for (int i = 0; i < n; i += kChunk)
    {
        const int m = juce::jmin (kChunk, n - i);
        float buf[kChunk]; std::copy_n (in + i, m, buf);
        chunk (buf, l + i, r + i, m, p);
        for (int k = 0; k < m; ++k) peak = juce::jmax (peak, std::abs (l[i + k]), std::abs (r[i + k]));
    }
    float prev = outPeak.load(); while (peak > prev && ! outPeak.compare_exchange_weak (prev, peak)) {}
}

void Engine::chunk (const float* in, float* l, float* r, int n, const Params& p)
{
    const int mask = (int) preRing.size() - 1;
    const float dt = (float) (n / sr);
    auto glide = [dt] (float& v, float target, float tau) { v += (target - v) * (1.0f - std::exp (-dt / tau)); };

    float x[kChunk], fl[kChunk], fr[kChunk];
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        x[i] = std::isfinite (in[i]) ? juce::jlimit (-8.0f, 8.0f, in[i]) : 0.0f;
        pk = juce::jmax (pk, std::abs (x[i]));
        preRing[(size_t) ((ringPos + i) & mask)] = x[i];
    }

    // --- what is being played -------------------------------------------------
    tracker.process (x, n);
    env = juce::jmax (pk, env * std::exp (-dt / 0.15f));
    if (env > 0.004f) note = true; else if (env < 0.0015f) note = false;
    if (note) ref = juce::jmax (env, ref * std::exp (-dt / 20.0f));
    const float hz = tracker.hz();
    const bool singing = note && hz > 0 && p.feedback > 0.001f;
    if (singing) glide (bloom, 1.0f, p.bloomS * 0.5f);
    else if (p.feedback <= 0.001f) glide (bloom, 0.0f, 0.1f);
    else if (! p.holdForever) glide (bloom, 0.0f, p.decayS * 0.33f);
    if (hz > 0)
    {
        const float target = std::log2 (juce::jlimit (20.0f, 4000.0f, hz * (float) p.harmonic));
        if (logHz == 0 || bloom < 0.001f) logHz = target; else glide (logHz, target, 0.18f);
    }

    // --- smoothed controls ----------------------------------------------------
    const float g0 = inGain, fb0 = fbAmt, hw0 = howlAmt, out0 = outGain, d0 = delay;
    glide (inGain, db (p.inputDb), 0.02f);
    glide (outGain, db (p.levelDb), 0.02f);
    glide (fbAmt, p.feedback * p.feedback * juce::jlimit (0.0f, 0.5f, 1.6f * ref) * bloom, 0.03f);
    glide (howlAmt, p.howl * p.howl * 0.5f, 0.03f);
    glide (frzLvl, db (p.freezeDb), 0.03f);
    glide (delay, juce::jmax ((float) kChunk + 2.0f, p.distanceM / 343.0f * (float) sr), 0.15f);

    // --- freeze ---------------------------------------------------------------
    if (p.freeze && ! wasFrozen) freezer.capture (p.freezePre ? preRing : postRing, ringPos);
    wasFrozen = p.freeze;
    freezer.next (fl, fr, n);
    const float fg0 = freezeGain;
    freezeGain = juce::jlimit (0.0f, 1.0f, freezeGain + (p.freeze ? 1.0f : -1.0f) * dt / juce::jmax (0.02f, p.freezeFadeS));
    if (! p.freeze && freezeGain <= 0) freezer.stop();

    // --- one octave down ----------------------------------------------------------
    float sub[kChunk];
    const float sub0 = subAmt; glide (subAmt, p.sub * 1.6f, 0.03f);
    if (p.sub > 0 || subAmt > 1.0e-4f)
    {
        octave.process (x, sub, n, 0.5, 0);
        for (int i = 0; i < n; ++i) sub[i] = subLp2.processSample (subLp1.processSample (sub[i])) * (sub0 + (subAmt - sub0) * (float) (i + 1) / (float) n);
    }
    else juce::FloatVectorOperations::clear (sub, n);

    // --- speaker talking back to the strings ------------------------------------
    const double drift = 1.0 + 0.0015 * std::sin (driftPhase);
    driftPhase = std::fmod (driftPhase + 2.0 * juce::MathConstants<double>::pi * 0.23 * dt, 2.0 * juce::MathConstants<double>::pi);
    const double inc = 2.0 * juce::MathConstants<double>::pi * std::exp2 (logHz) * drift / sr;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) (i + 1) / (float) n;
        const auto mix = [t] (float a, float b) { return a + (b - a) * t; };
        oscPhase += inc;
        const float osc = (float) std::sin (oscPhase) * mix (fb0, fbAmt);
        const float rd = (float) (ringPos + i) - mix (d0, delay) + (float) preRing.size();
        const int ri = (int) rd; const float fracPart = rd - (float) ri;
        const float a = postRing[(size_t) (ri & mask)], b = postRing[(size_t) ((ri + 1) & mask)];
        const float room = std::tanh (4.0f * howlLp.processSample (howlHp.processSample (a + (b - a) * fracPart)));
        float v = x[i] + sub[i] + osc + room * mix (hw0, howlAmt);
        if (p.freezePre) v += 0.5f * (fl[i] + fr[i]) * mix (fg0, freezeGain) * frzLvl;
        x[i] = v * mix (g0, inGain);
    }
    oscPhase = std::fmod (oscPhase, 2.0 * juce::MathConstants<double>::pi);

    // --- the wall: every stack hears the same strings ------------------------------
    float amps[kStacks][kChunk], first[kChunk], left[kChunk] {}, right[kChunk] {};
    bool own[kStacks] {}, live[kStacks] {};
    int count = 0;
    for (int s = 0; s < kStacks; ++s)
    {
        const bool on = s == 0 || p.stacks[s].on; count += on;
        live[s] = on || stacks[s].l + stacks[s].r > 1.0e-4f;
    }
    {
        const juce::SpinLock::ScopedTryLockType tl (ampLock);
        for (int s = 0; s < kStacks; ++s)
        {
            if (! live[s]) continue;
            own[s] = tl.isLocked() && stacks[s].amp != nullptr;
            juce::FloatVectorOperations::copy (amps[s], x, n);
            if (own[s])                         stacks[s].amp->process (amps[s], n);
            else if (s > 0)                     juce::FloatVectorOperations::copy (amps[s], amps[0], n);
            else if (tl.isLocked())             builtInAmp (amps[s], n);
            else                                juce::FloatVectorOperations::clear (amps[s], n);
        }
    }
    const float norm0 = wallNorm; glide (wallNorm, 1.0f / std::sqrt ((float) count), 0.05f);
    const bool firstHasIr = stacks[0].ownCab.load();
    for (int s = 0; s < kStacks; ++s)
    {
        if (! live[s]) continue;
        auto& k = stacks[s]; const auto& q = p.stacks[s]; float* y = amps[s];
        const bool ownCab = k.ownCab.load();
        if (s > 0 && ! own[s] && ! ownCab) juce::FloatVectorOperations::copy (y, first, n); // a plain copy of the first stack
        else if (! q.cab) {}
        else if (ownCab || (s > 0 && firstHasIr)) convolve (k, y, n);
        else builtInCab (k.builtIn, y, n);
        for (int i = 0; i < n; ++i) if (! std::isfinite (y[i])) y[i] = 0;
        if (s == 0) juce::FloatVectorOperations::copy (first, y, n);

        float out[kChunk];
        k.shifter.process (y, out, n, std::exp2 (q.cents / 1200.0), (float) (q.delayMs * 0.001 * sr));
        const bool on = s == 0 || q.on; const float g = on ? db (q.levelDb) : 0.0f;
        const float a = (juce::jlimit (-1.0f, 1.0f, q.pan) + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        const float l0 = k.l, r0 = k.r;
        // Centre is unity on both sides; hard left or right is 3 dB up on that side.
        glide (k.l, g * juce::MathConstants<float>::sqrt2 * std::cos (a), 0.03f);
        glide (k.r, g * juce::MathConstants<float>::sqrt2 * std::sin (a), 0.03f);
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) (i + 1) / (float) n, w = out[i] * (norm0 + (wallNorm - norm0) * t);
            left[i]  += w * (l0 + (k.l - l0) * t);
            right[i] += w * (r0 + (k.r - r0) * t);
        }
    }

    // --- out ----------------------------------------------------------------------
    auto ceiling = [] (float v)
    {
        const float a = std::abs (v);
        return a <= 0.7f ? v : std::copysign (0.7f + 0.28f * std::tanh ((a - 0.7f) / 0.28f), v);
    };
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) (i + 1) / (float) n;
        const float yl = dcL.processSample (left[i]), yr = dcR.processSample (right[i]);
        postRing[(size_t) ((ringPos + i) & mask)] = 0.5f * (yl + yr);
        const float g = out0 + (outGain - out0) * t;
        const float f = p.freezePre ? 0.0f : (fg0 + (freezeGain - fg0) * t) * frzLvl;
        l[i] = ceiling ((yl + fl[i] * f) * g);
        r[i] = ceiling ((yr + fr[i] * f) * g);
    }
    ringPos = (ringPos + n) & mask;
    noteHz = note ? hz : 0.0f; feedbackHz = std::exp2 (logHz); feedbackLevel = p.feedback > 0.001f ? bloom : 0.0f;
}
} // namespace dw

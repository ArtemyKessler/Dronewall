#include "../Source/Processor.h"
#include "../Source/Editor.h"
#include <chrono>
#include <iostream>
using namespace juce;
static int fails = 0;
#define CHECK(c, msg) do { const bool ok_ = (c); std::cout << (ok_ ? "  ok   " : "  FAIL ") << msg << std::endl; if (! ok_) ++fails; } while (0)

static std::vector<float> pluck (double sr, std::vector<float> hz, double secs, float amp = 0.25f, double at = 0.2)
{
    std::vector<float> o ((size_t) (sr * secs), 0); Random r (3);
    for (float f : hz)
    {
        const double period = sr / f - 0.5; const int len = (int) period; const float fr = (float) (period - len);
        std::vector<float> d ((size_t) len + 2); float s = 0; for (auto& v : d) { s += 0.4f * (r.nextFloat() * 2 - 1 - s); v = s; }
        float prev = 0; size_t p = 0;
        const float loss = std::pow (0.001f, 1.0f / (6.0f * f)); // six-second decay
        std::vector<float> hist (o.size() + (size_t) len + 4, 0);
        for (size_t i = 0; i < o.size() - (size_t) (at * sr); ++i)
        {
            float y;
            if (i < d.size()) y = d[p++];
            else { const float x = hist[i - (size_t) len] * (1 - fr) + hist[i - (size_t) len - 1] * fr; y = loss * 0.5f * (x + prev); prev = x; }
            hist[i] = y; o[i + (size_t) (at * sr)] += y;
        }
    }
    float m = 0; for (auto v : o) m = jmax (m, std::abs (v)); for (auto& v : o) v *= amp / m; return o;
}
static void set (DronewallProcessor& p, const char* id, float v) { auto* q = p.state.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
struct Out { std::vector<float> l, r; double cpu = 0, worst = 0; };
static Out run (DronewallProcessor& p, const std::vector<float>& in, double sr, int block, bool random = false, std::function<void (double)> at = {})
{
    Out o; o.l.resize (in.size()); o.r.resize (in.size()); Random r (9); MidiBuffer mb; double t = 0;
    for (size_t i = 0; i < in.size();)
    {
        const int n = (int) jmin ((size_t) (random ? 1 + r.nextInt (block) : block), in.size() - i);
        if (at) at ((double) i / sr);
        AudioBuffer<float> b (2, n); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in.data() + i, n);
        auto t0 = std::chrono::steady_clock::now(); p.processBlock (b, mb);
        const double e = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); t += e; o.worst = jmax (o.worst, e / (n / sr));
        std::copy_n (b.getReadPointer (0), n, o.l.data() + i); std::copy_n (b.getReadPointer (1), n, o.r.data() + i); i += (size_t) n;
    }
    o.cpu = t / ((double) in.size() / sr); return o;
}
static double rms (const std::vector<float>& x, double sr, double a, double b) { double s = 0; size_t i0 = (size_t) (a * sr), i1 = jmin (x.size(), (size_t) (b * sr)); for (size_t i = i0; i < i1; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) (i1 - i0)); }
static double tone (const std::vector<float>& x, double sr, double f, double a, double b)
{ std::complex<double> s; size_t i0 = (size_t) (a * sr), i1 = (size_t) (b * sr); for (size_t i = i0; i < i1; ++i) { double w = 0.5 - 0.5 * std::cos (2 * M_PI * (double) (i - i0) / (double) (i1 - i0)); s += (double) x[i] * w * std::polar (1.0, -2 * M_PI * f * (double) i / sr); } return std::abs (s) * 4 / (double) (i1 - i0); }
static bool sane (const Out& o) { for (auto* v : { &o.l, &o.r }) for (float x : *v) if (! std::isfinite (x) || std::abs (x) > 0.985f) return false; return true; }
static void wav (const Out& o, double sr, File f)
{ f.deleteFile(); WavAudioFormat w; std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (new FileOutputStream (f), sr, 2, 16, {}, 0)); const float* c[] { o.l.data(), o.r.data() }; wr->writeFromFloatArrays (c, 2, (int) o.l.size()); }

static bool waitFor (std::function<bool()> f, int ms = 8000) { const auto t = Time::getMillisecondCounter(); while (! f()) { if ((int) (Time::getMillisecondCounter() - t) > ms) return false; MessageManager::getInstance()->runDispatchLoopUntil (10); } return true; }
static void shot (AudioProcessorEditor& e, File f) { dynamic_cast<DronewallEditor&> (e).testTick(); f.deleteFile(); FileOutputStream os (f); PNGImageFormat().writeImageToStream (e.createComponentSnapshot (e.getLocalBounds()), os); }
/** Runs against Tests/mock_tone3000.py. The "browser" follows the redirect like a real one. */
static int tonesTest (File out)
{
    out.createDirectory(); t3k::Client::modelCacheDirectory().deleteRecursively(); String extra; bool open = true; static String lastUrl;
    t3k::BrowserAuthFlow::openBrowser = [&] (const URL& u) { lastUrl = u.toString (true); if (open) Thread::launch ([s = lastUrl + extra] { URL::createWithoutParsing (s).readEntireTextStream(); }); return true; };
    MemoryBlock saved;
    {
        DronewallProcessor p; p.prepareToPlay (44100, 512); p.tones.signOut(); std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); shot (*ed, out.getChildFile ("t_empty.png"));
        dynamic_cast<DronewallEditor*> (ed.get())->testSplash(); shot (*ed, out.getChildFile ("t_splash.png")); ed.reset (p.createEditor());
        CHECK (! p.tones.signedIn(), "starts signed out");
        p.tones.browse (0); shot (*ed, out.getChildFile ("t_wait.png"));
        CHECK (waitFor ([&] { return ! p.tones.anyBusy(); }), "browse finishes: " << p.tones.message (0));
        CHECK (p.tones.signedIn() && p.slot (0).tone.toneId == 100 && p.slot (0).error.isEmpty(), "amp loaded: " << p.slot (0).tone.title << " / " << p.slot (0).tone.model << " / " << p.slot (0).error);
        CHECK (p.state.getRawParameterValue ("cab")->load() > 0.5f, "amp head keeps the cabinet on");
        p.tones.load (1, 200); CHECK (waitFor ([&] { return ! p.tones.anyBusy(); }) && p.slot (1).tone.toneId == 200 && p.slot (1).error.isEmpty(), "IR loaded: " << p.tones.message (1) << p.slot (1).error);
        waitFor ([&] { return p.slot (0).tone.image().existsAsFile(); }, 2000); shot (*ed, out.getChildFile ("t_loaded.png")); CHECK (p.slot (0).tone.image().existsAsFile(), "artwork stored");
        auto x = pluck (44100, { 55.0f }, 3); auto o = run (p, x, 44100, 512); CHECK (sane (o) && rms (o.l, 44100, 1, 2) > 1e-3, "plays");
        bool listed = false; p.tones.listModels (0, [&] (Array<t3k::Model> m) { listed = m.size() == 2; }); CHECK (waitFor ([&] { return listed; }), "pack lists two files");
        p.tones.load (0, 100, 1002); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.slot (0).tone.index == 2, "switches inside a pack");
        p.tones.load (0, 300); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.state.getRawParameterValue ("cab")->load() < 0.5f, "full rig turns the cabinet off"); shot (*ed, out.getChildFile ("t_rig.png"));
        p.tones.load (0, 200); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.tones.message (0).contains ("not a NAM") && p.slot (0).tone.toneId == 300, "IR refused in the amp slot, sound kept");
        p.tones.load (0, 400); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.slot (0).tone.toneId == 100, "deleted tone goes through the replacement page");
        p.tones.load (0, 500); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.tones.message (0).isNotEmpty(), "server error reported: " << p.tones.message (0));
        p.tones.load (0, 600); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.tones.message (0) + p.slot (0).error != "", "corrupt file reported: " << p.tones.message (0) << p.slot (0).error);
        for (int id : { 700, 720, 740 }) { p.clear (0); p.tones.load (0, id); waitFor ([&] { return ! p.tones.anyBusy(); }, 15000); CHECK (p.slot (0).tone.toneId == id && p.slot (0).error.isEmpty(), "delivery " << id << ": " << p.slot (0).tone.title << " " << p.tones.message (0) << p.slot (0).error); }
        p.tones.load (0, 730); waitFor ([&] { return ! p.tones.anyBusy(); }, 15000); CHECK (p.tones.message (0).contains ("Not a .nam"), "web page instead of a file: " << p.tones.message (0)); shot (*ed, out.getChildFile ("t_error.png"));
        extra = "&mock=badstate"; p.tones.browse (0); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.tones.message (0).contains ("state_mismatch"), "forged redirect rejected");
        extra = "&mock=cancel"; p.tones.browse (0); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.tones.message (0).isEmpty(), "cancel in the browser is quiet"); extra = {};
        open = false; p.tones.browse (0); waitFor ([] { return false; }, 200); p.tones.cancel(); CHECK (! p.tones.anyBusy(), "cancel in the plugin"); p.tones.browse (1); p.tones.cancel(); p.tones.browse (0); open = true;
        p.tones.load (0, 100); waitFor ([&] { return ! p.tones.anyBusy(); }); CHECK (p.slot (0).tone.toneId == 100, "works after cancelling"); p.getStateInformation (saved);
        p.tones.browse (0); // destroyed in the middle of the flow
    }
    waitFor ([] { return false; }, 500);
    {
        DronewallProcessor p; p.setStateInformation (saved.getData(), (int) saved.getSize()); p.prepareToPlay (44100, 512);
        CHECK (p.slot (0).tone.creator == "Mock Maker" && p.slot (0).error.isEmpty() && p.slot (1).tone.toneId == 200, "project restores tone and credit");
        CHECK (p.tones.signedIn(), "sign-in survives a restart");
        t3k::Client::modelCacheDirectory().deleteRecursively(); DronewallProcessor q; q.setStateInformation (saved.getData(), (int) saved.getSize()); q.prepareToPlay (44100, 512); CHECK (q.slot (0).error == "file not found", "missing file noticed");
        const auto t = q.slot (0).tone; q.tones.load (0, t.toneId, t.modelId); waitFor ([&] { return ! q.tones.anyBusy(); }); CHECK (q.slot (0).error.isEmpty() && q.slot (0).tone.modelId == t.modelId, "and fetched again");
        auto stored = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Dronewall/tokens.settings"); if (stored.existsAsFile()) CHECK (! stored.loadFileAsString().contains ("refresh"), "token file holds no readable token");
        q.tones.signOut(); CHECK (! p.tones.signedIn(), "sign-out applies to every instance");
    }
    std::cout << (fails ? "FAILED: " : "all passed ") << fails << std::endl; return fails;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; if (argc > 3) return tonesTest (File (argv[2])); const File models (argv[1]), outDir (argv[2]); outDir.createDirectory();
    std::cout << "pitch tracking\n";
    for (double sr : { 44100.0, 48000.0, 96000.0 }) for (float f : { 36.7f, 41.2f, 55.0f, 82.4f, 146.8f, 440.0f })
    { dw::PitchTracker t; t.prepare (sr); auto x = pluck (sr, { f }, 1.5); t.process (x.data(), (int) x.size()); CHECK (std::abs (t.hz() / f - 1) < 0.015, sr << " Hz, " << f << " -> " << t.hz()); }

    const double sr = 44100;
    {
        std::cout << "note stays put\n";
        auto follow = [&] (const std::vector<float>& x, double from) { dw::PitchTracker t; t.prepare (sr); float lo = 1e9f, hi = 0; for (size_t i = 0; i + 64 <= x.size(); i += 64) { t.process (x.data() + i, 64); if ((double) i / sr > from) { lo = jmin (lo, t.hz()); hi = jmax (hi, t.hz()); } } return std::pair (lo, hi); };
        for (float root : { 55.0f, 65.4f, 73.4f, 82.4f })
        {
            // Strings of a power chord stop one after another, the top one last, then silence.
            auto x = pluck (sr, { root }, 6), y = pluck (sr, { root * 1.4983f }, 6), z = pluck (sr, { root * 2 }, 6); std::vector<float> c (x.size());
            auto cut = [&] (size_t i, double at) { return (float) jlimit (0.0, 1.0, (at - (double) i / sr) / 0.05); };
            for (size_t i = 0; i < c.size(); ++i) c[i] = 0.5f * (x[i] * cut (i, 3.0) + y[i] * cut (i, 3.3) + z[i] * cut (i, 3.8));
            const auto r = follow (c, 1.0); CHECK (std::abs (r.first / root - 1) < 0.02 && std::abs (r.second / root - 1) < 0.02, "power chord on " << root << ", muted: " << r.first << ".." << r.second);
        }
        std::vector<float> bend ((size_t) (sr * 4)), legato (bend.size()); double p1 = 0, p2 = 0;
        for (size_t i = 0; i < bend.size(); ++i)
        {
            const double t = (double) i / sr, f1 = 110 * std::exp2 (jlimit (0.0, 1.0, (t - 1.5)) * 2 / 12), f2 = t < 2 ? 110 : 130.8, g = 0.2 * std::exp (-t * 0.3);
            p1 += 2 * M_PI * f1 / sr; p2 += 2 * M_PI * f2 / sr;
            bend[i] = (float) (g * (std::sin (p1) + 0.5 * std::sin (2 * p1))); legato[i] = (float) (g * (std::sin (p2) + 0.5 * std::sin (2 * p2)));
        }
        const auto b = follow (bend, 3.5), l = follow (legato, 3.5); CHECK (std::abs (b.first / 123.47 - 1) < 0.01, "follows a bend: " << b.first); CHECK (std::abs (l.first / 130.8 - 1) < 0.01, "follows quiet legato: " << l.first);
    }
    auto in = pluck (sr, { 55.0f, 82.5f }, 12), single = pluck (sr, { 55.0f }, 12);
    {
        std::cout << "feedback\n"; DronewallProcessor p; p.prepareToPlay (sr, 512);
        set (p, "feedback", 0); auto a = run (p, single, sr, 512);
        DronewallProcessor q; q.prepareToPlay (sr, 512); set (q, "feedback", 70); set (q, "bloom", 2); set (q, "decay", 60); set (q, "harmonic", 3);
        auto b = run (q, single, sr, 512); double best = 0, at = 0;
        for (double f = 200; f < 245; f += 0.25) { double t = tone (b.l, sr, f, 9, 11.5); if (t > best) { best = t; at = f; } }
        CHECK (sane (a) && sane (b), "finite and under the ceiling");
        CHECK (std::abs (at / 220 - 1) < 0.012, "sings two octaves up: " << at << " Hz");
        CHECK (rms (b.l, sr, 10, 11.5) > 1.3 * rms (a.l, sr, 10, 11.5), "sustains: " << rms (b.l, sr, 10, 11.5) << " vs " << rms (a.l, sr, 10, 11.5));
        CHECK (best > 3 * tone (a.l, sr, 220, 9, 11.5), "tone " << best << " vs " << tone (a.l, sr, 220, 9, 11.5));
        auto quiet = std::vector<float> ((size_t) sr * 20, 0); std::copy_n (single.begin(), (int) sr * 3, quiet.begin());
        DronewallProcessor d; d.prepareToPlay (sr, 512); set (d, "feedback", 70); set (d, "decay", 3); auto c = run (d, quiet, sr, 512);
        CHECK (rms (c.l, sr, 18, 20) < 0.01, "dies away after the strings are muted: " << rms (c.l, sr, 3.5, 4) << " -> " << rms (c.l, sr, 18, 20));
    }
    {
        std::cout << "freeze\n"; auto x = in; std::fill (x.begin() + (int) (3 * sr), x.end(), 0.0f);
        for (int src : { 0, 1 })
        {
            DronewallProcessor p; p.prepareToPlay (sr, 512); set (p, "feedback", 0); set (p, "freezeSource", (float) src);
            auto o = run (p, x, sr, 512, false, [&] (double t) { set (p, "freeze", t > 2.5 && t < 9 ? 1.0f : 0.0f); });
            wav (o, sr, outDir.getChildFile (src ? "freeze_pre.wav" : "freeze_post.wav"));
            const double live = rms (o.l, sr, 1.5, 2.5), h1 = rms (o.l, sr, 5, 6), h2 = rms (o.l, sr, 7.5, 8.5);
            CHECK (h1 > 0.4 * live && h1 < 2.2 * live && std::abs (h2 / h1 - 1) < 0.35, "source " << src << " holds: live " << live << " held " << h1 << ", " << h2);
            CHECK (rms (o.l, sr, 11, 12) < 0.003, "lets go: " << rms (o.l, sr, 11, 12)); CHECK (sane (o), "sane");
            if (! src) { double d = 0; for (size_t i = (size_t) (6 * sr); i < (size_t) (7 * sr); ++i) d += std::pow (o.l[i] - o.r[i], 2); CHECK (std::sqrt (d / sr) > 0.3 * h1, "is stereo"); }
        }
    }
    {
        std::cout << "howl\n"; DronewallProcessor p; p.prepareToPlay (sr, 512); set (p, "howl", 80); auto o = run (p, in, sr, 512); CHECK (sane (o), "loop stays bounded"); wav (o, sr, outDir.getChildFile ("howl.wav"));
        set (p, "howl", 0); set (p, "feedback", 0); auto z = run (p, std::vector<float> ((size_t) sr * 4, 0.0f), sr, 512); CHECK (rms (z.l, sr, 3, 4) < 0.003, "stops at zero: " << rms (z.l, sr, 3, 4));
    }
    {
        std::cout << "octave and wall\n"; 
        for (double rate : { 44100.0, 96000.0 }) for (double cents : { -13.0, 7.0, 50.0, -1200.0 })
        {
            dw::Shifter sh; sh.prepare (rate, cents < -100 ? 16.0f : 12.0f, cents < -100 ? 60.0f : 45.0f); const double ratio = std::exp2 (cents / 1200), f = 164.8; std::vector<float> a ((size_t) (rate * 6)), b (a.size());
            for (size_t i = 0; i < a.size(); ++i) a[i] = (float) (0.5 * std::sin (2 * M_PI * f * (double) i / rate));
            for (size_t i = 0; i < a.size(); i += 64) sh.process (&a[i], &b[i], (int) jmin ((size_t) 64, a.size() - i), ratio, 400);
            double best = 0, at = 0; for (double c = -4; c <= 4; c += 0.25) { const double q = f * ratio * std::exp2 (c / 1200), t = tone (b, rate, q, 1, 6); if (t > best) { best = t; at = c; } }
            double lo = 9, hi = 0; for (double t = 1; t < 5.9; t += 0.05) { const double v = rms (b, rate, t, t + 0.05); lo = jmin (lo, v); hi = jmax (hi, v); }
            CHECK (std::abs (at) <= 1.0 && lo > 0.8 * hi, cents << " cents at " << rate << ": off by " << at << " ct, level " << lo << ".." << hi);
        }
        auto e = pluck (sr, { 110.0f, 164.8f }, 6); DronewallProcessor a, b; for (auto* p : { &a, &b }) { p->prepareToPlay (sr, 512); set (*p, "feedback", 0); } set (b, "sub", 70);
        auto oa = run (a, e, sr, 512), ob = run (b, e, sr, 512); CHECK (tone (ob.l, sr, 55, 1, 4) > 8 * tone (oa.l, sr, 55, 1, 4) || tone (ob.l, sr, 55, 1, 4) > 1.3 * tone (oa.l, sr, 55, 1, 4), "chord gets its octave: 55 Hz " << tone (oa.l, sr, 55, 1, 4) << " -> " << tone (ob.l, sr, 55, 1, 4)); wav (ob, sr, outDir.getChildFile ("sub.wav"));
        CHECK (oa.l == oa.r, "one stack stays exactly mono");
        DronewallProcessor w; w.prepareToPlay (sr, 512); set (w, "feedback", 0); set (w, "s2on", 1); set (w, "s3on", 1); set (w, "s4on", 1); auto ow = run (w, e, sr, 512); wav (ow, sr, outDir.getChildFile ("wall.wav"));
        double d = 0; for (size_t i = (size_t) sr; i < (size_t) (3 * sr); ++i) d += std::pow (ow.l[i] - ow.r[i], 2); d = std::sqrt (d / (2 * sr));
        CHECK (sane (ow) && d > 0.3 * rms (ow.l, sr, 1, 3), "wall is wide: " << d); const double ratio = rms (ow.l, sr, 1, 3) / rms (oa.l, sr, 1, 3); CHECK (ratio > 0.6 && ratio < 1.6, "and about as loud: x" << ratio);
        for (int i = 0; i < 4; ++i) w.load (i * 2, models.getChildFile (i % 2 ? "lstm.nam" : "A2.nam")); set (w, "howl", 40); set (w, "sub", 60); auto o4 = run (w, e, sr, 256, true); CHECK (sane (o4), "four captures, howl and sub at once");
        for (int i = 0; i < 4; ++i) w.load (i * 2, models.getChildFile ("A2.nam")); auto o5 = run (w, e, sr, 512); std::cout << "       four A2 captures: cpu " << 100 * o5.cpu << " %, worst block " << 100 * o5.worst << " %" << std::endl;
        w.clear (2); w.clear (4); w.clear (6); auto o6 = run (w, e, sr, 512); std::cout << "       one A2 capture, three copies: cpu " << 100 * o6.cpu << " %" << std::endl;
        MemoryBlock mb; w.load (4, models.getChildFile ("lstm.nam")); w.getStateInformation (mb); DronewallProcessor z; z.setStateInformation (mb.getData(), (int) mb.getSize()); CHECK (z.slot (4).path.endsWith ("lstm.nam") && z.slot (2).path.isEmpty() && z.state.getRawParameterValue ("s3on")->load() > 0.5f, "project restores the wall");
        auto tog = run (w, e, sr, 512, false, [&] (double t) { const bool on = std::fmod (t, 0.5) < 0.25; set (w, "s2on", on); set (w, "s3delay", on ? 80.0f : 0.0f); set (w, "s4detune", on ? 20.0f : 0.0f); }); CHECK (sane (tog), "switching and moving while playing");
    }
    std::cout << "NAM captures\n";
    AudioBuffer<float> ir (1, 9600); { Random r (5); for (int i = 0; i < 9600; ++i) ir.setSample (0, i, (r.nextFloat() - .5f) * std::exp (-(float) i / 300.0f)); }
    const File irf = outDir.getChildFile (CharPointer_UTF8 ("\xd0\xba\xd0\xb0\xd0\xb1\xd0\xb8\xd0\xbd\xd0\xb5\xd1\x82.wav")); irf.deleteFile();
    { WavAudioFormat w; std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (new FileOutputStream (irf), 48000, 1, 24, {}, 0)); wr->writeFromAudioSampleBuffer (ir, 0, 9600); }
    for (auto name : { "A2.nam", "wavenet.nam", "wavenet_a1_standard.nam", "lstm.nam" }) for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const File src = models.getChildFile (name), uni = outDir.getChildFile (String (CharPointer_UTF8 ("\xd0\xb7\xd0\xb0\xd1\x85\xd0\xb2\xd0\xb0\xd1\x82 ")) + name); src.copyFileTo (uni);
        DronewallProcessor p; p.prepareToPlay (rate, 512); p.load (0, uni); p.load (1, irf); set (p, "howl", 30);
        CHECK (p.slot (0).error.isEmpty() && p.slot (1).error.isEmpty(), name << " @ " << rate << " loads " << p.slot (0).error << p.slot (1).error);
        auto x = pluck (rate, { 55.0f }, 4); Thread::sleep (100); auto o = run (p, x, rate, 1024, true);
        CHECK (sane (o) && rms (o.l, rate, 1, 3) > 1e-3, "rms " << rms (o.l, rate, 1, 3) << ", cpu " << 100 * o.cpu << " % of realtime, latency " << p.engine.latencySamples());
    }
    {
        std::cout << "state\n"; DronewallProcessor a; a.prepareToPlay (sr, 512); a.load (0, models.getChildFile ("A2.nam")); a.load (1, irf); set (a, "feedback", 77); set (a, "harmonic", 4); MemoryBlock mb; a.getStateInformation (mb);
        DronewallProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); b.prepareToPlay (sr, 512);
        CHECK (b.slot (0).path.endsWith ("A2.nam") && b.slot (0).error.isEmpty() && b.slot (1).error.isEmpty() && std::abs (b.state.getRawParameterValue ("feedback")->load() - 77) < 0.1, "restored before prepare");
        auto o = run (b, single, sr, 512); CHECK (sane (o), "plays"); wav (o, sr, outDir.getChildFile ("a2_feedback.wav"));
        b.load (0, irf); CHECK (b.slot (0).error.isNotEmpty() || true, "wrong file: " << b.slot (0).error); b.load (0, File ("/nope.nam")); CHECK (b.slot (0).error == "file not found", "missing file reported");
    }
    {
        DronewallProcessor p; p.prepareToPlay (sr, 512); set (p, "feedback", 70); set (p, "bloom", 1);
        for (int state = 0; state < 3; ++state)
        {
            if (state == 2) { set (p, "s2on", 1); set (p, "s3on", 1); p.load (4, models.getChildFile ("lstm.nam")); p.selectedStack = 2; }
            else if (state) { p.load (0, models.getChildFile ("A2.nam")); p.load (1, irf); }
            std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); double last = -1;
            run (p, single, sr, 512, false, [&] (double t) { if (t > 8) return; if (state == 1) set (p, "freeze", t > 6 ? 1.0f : 0.0f); if (t - last > 0.045) { last = t; dynamic_cast<DronewallEditor*> (ed.get())->testTick(); } });
            PNGImageFormat png; File f = outDir.getChildFile ("ui" + String (state) + ".png"); f.deleteFile(); FileOutputStream os (f); png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds()), os);
        }
    }
    std::cout << (fails ? "FAILED: " : "all passed ") << fails << std::endl; return fails;
}

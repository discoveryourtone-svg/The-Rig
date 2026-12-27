// RigChecks: sound and safety checks with no screen needed.
//   RigChecks            runs everything
//   RigChecks <name>     runs one check (names are in the list at the bottom)
//   RigChecks speed      how much processor time the rig uses (information only)
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/rig/RigProcessor.h"
#include <cstdlib>
#include <functional>
#include <iostream>
#include <new>

// ── Counts memory requests made while the audio is running (there should be none) ──
static thread_local bool watching = false;
static thread_local int  requests = 0;
#if defined (__SANITIZE_ADDRESS__)   // the memory-error build brings its own allocator
#elif defined (__GLIBC__)
extern "C" void* __libc_malloc (size_t);
extern "C" void* __libc_realloc (void*, size_t);
extern "C" void* malloc (size_t n)            { if (watching) ++requests; return __libc_malloc (n); }
extern "C" void* realloc (void* p, size_t n)  { if (watching) ++requests; return __libc_realloc (p, n); }
#else
void* operator new (size_t n)              { if (watching) ++requests; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (size_t n)            { return operator new (n); }
void operator delete (void* p) noexcept    { std::free (p); }
void operator delete[] (void* p) noexcept  { std::free (p); }
void operator delete (void* p, size_t) noexcept   { std::free (p); }
void operator delete[] (void* p, size_t) noexcept { std::free (p); }
#endif

using namespace juce;
static int fails = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << std::endl; if (! ok) ++fails; }

using R = RigProcessor;
static constexpr double kSr = 48000.0;

static RangedAudioParameter* param (AudioProcessor& p, const char* id)
{
    for (auto* q : p.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (q)) if (r->paramID == id) return r;
    std::cout << "no parameter " << id << "\n"; std::exit (2);
}
static void set (AudioProcessor& p, const char* id, float v) { auto* q = param (p, id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

static std::unique_ptr<R> makeRig (double sr = kSr, int bs = 256)
{
    auto r = std::make_unique<R>();
    r->setRateAndBufferSizeDetails (sr, bs);
    r->prepareToPlay (sr, bs);
    return r;
}
// Every piece switched off: the guitar goes straight through (then the output limiter).
static void allOff (R& r)
{
    set (r.getBlock (R::sculptor), "engage", 0); set (r.getBlock (R::engine), "bypass", 1);
    set (r.getBlock (R::powerhouse), "power", 0); set (r.getBlock (R::powerhouse), "cabinet", 0);
    set (r.getBlock (R::hypnotist), "bypass", 1); set (r.getBlock (R::alchemist), "bypass", 1);
    set (r.getBlock (R::alchemist), "mix", 0);    set (r.getBlock (R::alchemist), "verb", 0);
}

using Fn = std::function<float (int)>;
// Runs `seconds` of `in` through p in blocks; before(k) is called before block k.
static std::vector<float> run (AudioProcessor& p, double sr, int bs, double seconds, const Fn& in, const std::function<void (int)>& before = {}, bool pace = false)
{
    std::vector<float> out; MidiBuffer midi; const int blocks = (int) (seconds * sr / bs);
    AudioBuffer<float> b (2, bs); out.reserve ((size_t) (blocks * bs));
    for (int k = 0; k < blocks; ++k)
    {
        if (before) before (k);
        for (int i = 0; i < bs; ++i) { const float v = in (k * bs + i); b.setSample (0, i, v); b.setSample (1, i, v); }
        p.processBlock (b, midi);
        for (int i = 0; i < bs; ++i) out.push_back (b.getSample (0, i));
        if (pace && k % 20 == 0) Thread::sleep (1);
    }
    return out;
}
static Fn sine (double hz, double sr, float a) { return [=] (int i) { return a * (float) std::sin (MathConstants<double>::twoPi * hz * i / sr); }; }
static float rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return (float) std::sqrt (s / (double) (b - a)); }
// The sharpest corner in the wave (third difference): a click stands far above a smooth tone.
static float corner (const std::vector<float>& v, size_t a, size_t b)
{
    float m = 0; for (size_t i = jmax ((size_t) 3, a); i < b; ++i) m = jmax (m, std::abs (v[i] - 3 * v[i - 1] + 3 * v[i - 2] - v[i - 3])); return m;
}
static float dB (float g) { return Decibels::gainToDecibels (g, -200.0f); }

//==============================================================================
static void checkMemory()
{
    auto r = makeRig(); AudioBuffer<float> b (2, 256); MidiBuffer midi; auto in = sine (110, kSr, 0.2f); int pos = 0;
    auto block = [&] { for (int i = 0; i < 256; ++i, ++pos) { b.setSample (0, i, in (pos)); b.setSample (1, i, in (pos)); }
                       watching = true; r->processBlock (b, midi); watching = false; };
    for (int k = 0; k < 200; ++k) block();
    requests = 0; for (int k = 0; k < 200; ++k) block();
    check (requests == 0, "no memory requests while playing (" + String (requests) + " in 200 blocks)");
    set (r->getBlock (R::cabinet), "cab", 2); requests = 0; block();
    check (requests == 0, "no memory requests when the cab changes (" + String (requests) + ")");
    set (r->getBlock (R::engine), "mode", 2); set (r->getBlock (R::hypnotist), "mode", 3); set (r->getBlock (R::powerhouse), "bass", 9); set (r->getBlock (R::alchemist), "voice", 0);
    requests = 0; for (int k = 0; k < 50; ++k) block();
    check (requests == 0, "no memory requests while settings move (" + String (requests) + ")");
}

static void checkBigBlocks()
{
    // Some hosts send more samples than they said they would.
    auto r = makeRig (kSr, 128); allOff (*r); set (r->getBlock (R::powerhouse), "power", 1); set (r->getBlock (R::engine), "bypass", 0);
    auto s = makeRig (kSr, 128); allOff (*s); set (s->getBlock (R::powerhouse), "power", 1); set (s->getBlock (R::engine), "bypass", 0);
    auto big = run (*r, kSr, 1024, 1.0, sine (110, kSr, 0.1f)); auto small = run (*s, kSr, 128, 1.0, sine (110, kSr, 0.1f));
    float worst = 0; for (size_t i = big.size() / 2; i < jmin (big.size(), small.size()); ++i) worst = jmax (worst, std::abs (big[i] - small[i]));
    check (worst < 1.0e-3f, "blocks 8x bigger than promised sound the same (difference " + String (dB (worst), 1) + " dB)");
    AudioBuffer<float> none (2, 0); MidiBuffer midi; r->processBlock (none, midi); check (true, "an empty block is harmless");
}

static void clickCheck (const char* what, const std::function<void (R&)>& setup, const std::function<void (R&, bool)>& flip, float limit, float level = 0.2f)
{
    auto r = makeRig (kSr, 256); allOff (*r); setup (*r);
    const int at = 400; bool on = false;
    auto v = run (*r, kSr, 256, 5.0, sine (110, kSr, level), [&] (int k) { if (k >= at && (k - at) % 97 == 0) { on = ! on; flip (*r, on); } }, true);
    const float steady = corner (v, 300 * 256, at * 256), moved = corner (v, at * 256, v.size());
    check (moved < jmax (steady * 4.0f, limit), String (what) + " doesn't click (sharpest corner " + String (dB (moved), 1) + " dB, steady " + String (dB (steady), 1) + " dB)");
}

static void checkClicks()
{
    clickCheck ("CABINET switch", [] (R& r) { set (r.getBlock (R::powerhouse), "cabinet", 1); },
                [] (R& r, bool on) { set (r.getBlock (R::powerhouse), "cabinet", on ? 0.0f : 1.0f); }, 0.0003f, 0.01f);   // quiet, so the output limiter stays out of it
    clickCheck ("opening the tuner", [] (R&) {}, [] (R& r, bool on) { r.tunerOpen.store (on); }, 0.003f);
    // a note too quiet for the gate, so it is shut when you switch it off
    auto r = makeRig(); allOff (*r); set (*r, "gate", -30.0f);
    auto v = run (*r, kSr, 256, 2.0, sine (110, kSr, 0.012f), [&] (int k) { if (k == 200) set (*r, "gate", -90.0f); });
    const float c = corner (v, 199 * 256, 202 * 256); check (c < 3.0e-4f, "switching the noise gate off doesn't click (sharpest corner " + String (dB (c), 1) + " dB)");
}

static void checkKnobSteps()
{
    // Turn a knob steadily and listen for the fizz a stepped knob adds above the note.
    auto fizz = [] (int block, const char* id, float a, float b, bool move)
    {
        auto r = makeRig (kSr, 1024); auto& p = r->getBlock (block);
        if (block == R::powerhouse) set (p, "volume", 2);
        set (p, id, move ? a : (a + b) * 0.5f);
        auto v = run (p, kSr, 1024, 2.0, sine (110, kSr, 0.02f), [&] (int k) { if (move) set (p, id, a + (b - a) * jlimit (0.0f, 1.0f, (float) (k - 20) / 50.0f)); });
        dsp::IIR::Filter<float> f1 (dsp::IIR::Coefficients<float>::makeHighPass (kSr, 3000)), f2 (dsp::IIR::Coefficients<float>::makeHighPass (kSr, 3000));
        for (auto& x : v) x = f2.processSample (f1.processSample (x));
        return dB (rms (v, 25 * 1024, 70 * 1024));
    };
    struct K { int b; const char* id; float from, to; const char* what; };
    for (auto& k : { K { R::powerhouse, "volume", 1, 4, "amp VOLUME" }, K { R::powerhouse, "bass", 0, 10, "amp BASS" }, K { R::engine, "drive", 0, 3, "Engine DRIVE" } })
    {
        const float still = fizz (k.b, k.id, k.from, k.to, false), moving = fizz (k.b, k.id, k.from, k.to, true);
        check (moving < jmax (still + 12.0f, -115.0f), String (k.what) + " turns smoothly (fizz " + String (moving, 1) + " dB, still " + String (still, 1) + " dB)");
    }
}

static void checkReverbTick()
{
    auto r = makeRig(); auto& a = r->getBlock (R::alchemist);
    set (a, "mix", 0); set (a, "feedback", 0); set (a, "verb", 100); set (a, "space", 1.0f); r->prepareToPlay (kSr, 256);
    auto in = sine (440, kSr, 0.1f); auto v = run (a, kSr, 256, 24.0, in);
    for (size_t i = 0; i < v.size(); ++i) v[i] -= in ((int) i);
    std::vector<float> peaks; const size_t w = 480;                       // 10 ms windows, after the reverb has built up
    for (size_t i = (size_t) (10 * kSr); i + w < v.size(); i += w) peaks.push_back (corner (v, i, i + w));
    // a tick is a window far sharper than the ones just around it
    float worst = 0; for (size_t i = 4; i + 4 < peaks.size(); ++i) { std::vector<float> n (peaks.begin() + (long) i - 4, peaks.begin() + (long) i + 5); std::nth_element (n.begin(), n.begin() + 4, n.end()); worst = jmax (worst, peaks[i] / n[4]); }
    check (worst < 2.0f, "the big reverbs have no regular tick (sharpest moment " + String (worst, 2) + "x its surroundings)");
}

static void checkSampleRates()
{
    float ref[3] = {};
    for (double sr : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        const double hz[3] = { 41.2, 82.4, 1000.0 }; float g[3]; bool finite = true;
        for (int i = 0; i < 3; ++i)
        {
            auto r = makeRig (sr, 512); auto& p = r->getBlock (R::powerhouse); set (p, "volume", 1);
            auto v = run (p, sr, 512, 1.0, sine (hz[i], sr, 0.01f)); for (float x : v) finite &= std::isfinite (x);
            g[i] = dB (rms (v, v.size() / 2, v.size()) / (0.01f * 0.70711f)); if (sr == 48000.0) ref[i] = g[i];
        }
        const float off = jmax (std::abs (g[0] - ref[0]), std::abs (g[1] - ref[1]), std::abs (g[2] - ref[2]));
        check (finite && off < 0.5f, "amp tone at " + String (sr / 1000.0, 1) + " kHz: low E bass " + String (g[0], 2) + ", low E " + String (g[1], 2) + ", 1 kHz " + String (g[2], 2) + " dB");
    }
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        auto r = makeRig (sr, 512); auto v = run (*r, sr, 512, 2.0, sine (110, sr, 0.2f), {}, true); bool ok = true; for (float x : v) ok &= std::isfinite (x) && std::abs (x) <= 1.0f;
        const auto t = r->tuner.read (440.0f);
        check (ok && t.valid && t.name == "A" && t.octave == 2 && std::abs (t.cents) < 2.0f, "whole rig and tuner at " + String (sr / 1000.0, 1) + " kHz (A2 reads " + String (t.cents, 2) + " cents)");
    }
    for (double sr : { 48000.0, 192000.0 })
    {
        auto r = makeRig (sr, 512); allOff (*r); run (*r, sr, 512, 0.6, sine (61.74, sr, 0.2f)); const auto t = r->tuner.read (440.0f);
        check (t.valid && t.name == "B" && t.octave == 1 && std::abs (t.cents) < 3.0f, "tuner hears a 7-string's low B at " + String (sr / 1000.0, 0) + " kHz (" + t.name + String (t.octave) + " " + String (t.cents, 2) + " cents)");
    }
}

static void checkBadInput()
{
    auto r = makeRig(); auto good = sine (110, kSr, 0.2f);
    auto v = run (*r, kSr, 256, 3.0, [&] (int i) { return i == 24000 ? std::numeric_limits<float>::quiet_NaN() : i == 30000 ? std::numeric_limits<float>::infinity() : i == 36000 ? 1.0e30f : good (i); }, {}, true);
    bool finite = true; for (float x : v) finite &= std::isfinite (x);
    const float before = dB (rms (v, 12000, 23000)), level = finite ? dB (rms (v, v.size() * 3 / 4, v.size())) : -200.0f;
    check (finite && std::abs (level - before) < 3.0f, "one bad sample from another plugin doesn't silence the rig (" + String (before, 1) + " dB before, " + String (level, 1) + " dB after)");
}

static void checkSaving()
{
    auto r = makeRig(); auto& a = r->getBlock (R::alchemist); MidiBuffer midi; AudioBuffer<float> b (2, 256); b.clear();
    // a tapped tempo, saved, loaded, and saved again before any sound is played
    auto tapped = [] (AudioProcessor& p) { MemoryBlock mb; p.getStateInformation (mb); auto x = AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()); return x->getBoolAttribute ("tapActive") || x->getStringAttribute ("tapActive") == "1"; };
    auto withTap = [&a] (bool on, double ms) { MemoryBlock mb, res; a.getStateInformation (mb); auto x = AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()); x->setAttribute ("tapActive", on ? 1 : 0); x->setAttribute ("tapMs", ms); AudioProcessor::copyXmlToBinary (*x, res); return res; };
    auto on = withTap (true, 432.0), off = withTap (false, 375.0);
    a.setStateInformation (on.getData(), (int) on.getSize());
    check (tapped (a), "a tapped tempo survives saving again straight after loading");
    for (int k = 0; k < 20; ++k) r->processBlock (b, midi);
    check (tapped (a), "a tapped tempo is still there after playing");
    a.setStateInformation (off.getData(), (int) off.getSize()); for (int k = 0; k < 20; ++k) { b.clear(); r->processBlock (b, midi); }
    check (! tapped (a), "loading a sound without a tapped tempo clears the old one");
    // every setting on every piece survives
    Random rng (7); std::vector<float> want;
    for (int i = 0; i < R::numBlocks; ++i) for (auto* p : r->getBlock (i).getParameters()) { const float v = rng.nextFloat(); p->setValueNotifyingHost (p->isBoolean() ? (v < 0.5f ? 0.0f : 1.0f) : v); want.push_back (p->getValue()); }
    check (r->pedalMoved.exchange (false), "moving a pedal knob is noticed, so the DAW knows to save");
    MemoryBlock mb; r->getStateInformation (mb); auto r2 = makeRig(); r2->setStateInformation (mb.getData(), (int) mb.getSize());
    check (! r2->pedalMoved.load(), "loading a project doesn't count as a change");
    float worst = 0; size_t n = 0; for (int i = 0; i < R::numBlocks; ++i) for (auto* p : r2->getBlock (i).getParameters()) worst = jmax (worst, std::abs (p->getValue() - want[n++]));
    check (worst < 0.002f, "all " + String ((int) n) + " pedal, amp and cab settings survive saving (worst " + String (worst, 4) + ")");
}

static void checkHostBypass()
{
    auto r = makeRig(); const int lat = r->getLatencySamples(); MidiBuffer midi; AudioBuffer<float> b (2, 256); int at = -1;
    for (int k = 0; k < 4 && at < 0; ++k) { b.clear(); if (k == 0) { b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f); } r->processBlockBypassed (b, midi); for (int i = 0; i < 256; ++i) if (std::abs (b.getSample (0, i)) > 0.5f) { at = k * 256 + i; break; } }
    check (at == lat, "bypassed in the DAW, the guitar stays in time (reported " + String (lat) + " samples, measured " + String (at) + ")");
}

static void checkEcho()
{
    // Switching the Alchemist off mid-note must not put a click in the echo.
    auto r = makeRig(); auto& a = r->getBlock (R::alchemist); set (a, "verb", 0); set (a, "mix", 100); set (a, "feedback", 0); set (a, "time", 300); r->prepareToPlay (kSr, 256);
    auto in = sine (110, kSr, 0.2f); auto v = run (a, kSr, 256, 2.0, in, [&] (int k) { if (k == 189) set (a, "bypass", 1); });
    for (size_t i = 0; i < v.size(); ++i) v[i] -= in ((int) i);
    const float steady = corner (v, 30000, 48000), after = corner (v, 48384, v.size());
    check (after < jmax (0.003f, steady * 4.0f), "switching the Alchemist off leaves clean echoes (corner " + String (dB (after), 1) + " dB, steady " + String (dB (steady), 1) + " dB)");
}

static void checkLimiters()
{
    auto modeRig = [] (int m) { auto r = std::make_unique<R>(); r->limiterMode.store (m); r->setRateAndBufferSizeDetails (kSr, 256); r->prepareToPlay (kSr, 256); return r; };
    {   // everything off, normal level: MORE ROOM must only turn it down, nothing else
        auto r = modeRig (R::limiterMoreRoom); allOff (*r); auto in = sine (110, kSr, 0.5f); auto v = run (*r, kSr, 256, 2.0, in); const int lat = r->getLatencySamples();
        float worst = 0; for (size_t i = v.size() / 2; i < v.size(); ++i) worst = jmax (worst, std::abs (v[i] - Decibels::decibelsToGain (R::moreRoomDb) * in ((int) i - lat)));
        check (worst < 1.0e-4f, "MORE ROOM only changes the volume, and in time (difference " + String (dB (worst), 1) + " dB)");
    }
    for (int m : { (int) R::limiterSameVolume, (int) R::limiterMoreRoom })
    {   // very loud bursts and noise, straight into the limiter
        CleanLimiter c; c.prepare (kSr); Random rng (3); float peak = 0; std::vector<float> l (256), q (256);
        for (int k = 0; k < 800; ++k)
        {
            const float a = (k / 40) % 3 == 0 ? 8.0f : (k / 40) % 3 == 1 ? 0.3f : 2.0f;
            for (int i = 0; i < 256; ++i) { l[(size_t) i] = a * (rng.nextFloat() * 2 - 1); q[(size_t) i] = a * ((k * 256 + i) % 400 < 200 ? 1.0f : -1.0f); }
            c.process (l.data(), q.data(), 256, Decibels::decibelsToGain (m == R::limiterSameVolume ? R::sameVolumeDb : R::moreRoomDb));
            for (int i = 0; i < 256; ++i) peak = jmax (peak, std::abs (l[(size_t) i]), std::abs (q[(size_t) i]));
        }
        check (dB (peak) <= -0.499f, String (m == R::limiterSameVolume ? "SAME VOLUME" : "MORE ROOM") + " never passes -0.5 dB (peak " + String (dB (peak), 2) + " dB)");
    }
    {   // the button, while a quiet note rings
        auto r = modeRig (0); allOff (*r); auto v = run (*r, kSr, 256, 4.0, sine (110, kSr, 0.05f), [&] (int k) { if (k > 200 && k % 50 == 0) r->limiterMode.store ((k / 50) % 3); });
        const float c = corner (v, 200 * 256, v.size()); check (c < 3.0e-4f, "the LIMITER button doesn't click (sharpest corner " + String (dB (c), 1) + " dB)");
    }
    // how the three compare on the same playing, soft and hard, at the default settings
    for (float level : { 0.03f, 0.2f, 0.6f })
    {
        std::cout << "  playing at " << String (dB (level), 0) << " dB:";
        for (int m = 0; m < 3; ++m)
        {
            auto r = modeRig (m); auto v = run (*r, kSr, 256, 8.0, [level] (int i) { const float n[] = { 82.4f, 110.0f, 146.8f, 98.0f }; const float t = (float) (i % 24000) / 48000.0f, f = n[(i / 24000) % 4]; return level * std::exp (-t * 4) * (std::sin (6.2831853f * f * t) + 0.5f * std::sin (12.566371f * f * t)); }, {}, true);
            float pk = 0; int hot = 0; for (float x : v) { pk = jmax (pk, std::abs (x)); if (std::abs (x) >= (m == 0 ? 0.9999f : 0.944f)) ++hot; }
            std::cout << "  " << (m == 0 ? "current" : m == 1 ? "same volume" : "more room") << " " << String (dB (rms (v, v.size() / 4, v.size())), 1) << " (peak " << String (dB (pk), 1) << ", at the ceiling " << String (100.0 * hot / (double) v.size(), 2) << "%)";
        }
        std::cout << std::endl;
    }
}

static void speed()
{
    auto time = [] (const std::function<void (R&)>& setup, int bs, int block)
    {
        auto r = makeRig (kSr, bs); setup (*r); AudioProcessor& p = block < 0 ? (AudioProcessor&) *r : r->getBlock (block);
        auto in = sine (110, kSr, 0.2f); run (p, kSr, bs, 1.0, in, {}, true);
        const auto t0 = Time::getMillisecondCounterHiRes(); run (p, kSr, bs, 8.0, in); return (Time::getMillisecondCounterHiRes() - t0) / 80.0;
    };
    for (int bs : { 64, 512 })
    {
        std::cout << "  " << bs << "-sample blocks: whole rig " << String (time ([] (R&) {}, bs, -1), 2) << "% of one core";
        for (int b = 0; b < R::numBlocks; ++b) std::cout << ", " << R::blockName (b) + 4 << " " << String (time ([] (R&) {}, bs, b), 2);
        std::cout << std::endl;
    }
}

static void sample (const char* path)
{
    // A fixed performance written to a file, to compare one build with another.
    auto r = makeRig(); set (r->getBlock (R::hypnotist), "bypass", 1); set (r->getBlock (R::alchemist), "verb", 0);
    auto v = run (*r, kSr, 256, 6.0, [] (int i) { const float n[] = { 82.4f, 110.0f, 146.8f, 98.0f }; const float t = (float) (i % 12000) / 48000.0f, f = n[(i / 12000) % 4]; return 0.2f * std::exp (-t * 5) * (std::sin (6.2831853f * f * t) + 0.5f * std::sin (12.566371f * f * t)); }, {}, true);
    AudioBuffer<float> b (1, (int) v.size()); b.copyFrom (0, 0, v.data(), (int) v.size());
    std::unique_ptr<OutputStream> os (File::getCurrentWorkingDirectory().getChildFile (path).createOutputStream()); WavAudioFormat wav;
    if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), kSr, 1, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const String only (argc > 1 ? argv[1] : "");
    if (only == "speed")  { speed(); return 0; }
    if (only == "sample") { sample (argc > 2 ? argv[2] : "rig.wav"); return 0; }
    const std::pair<const char*, void (*)()> all[] = { { "memory", checkMemory }, { "blocks", checkBigBlocks }, { "clicks", checkClicks }, { "knobs", checkKnobSteps }, { "tick", checkReverbTick },
        { "rates", checkSampleRates }, { "badinput", checkBadInput }, { "saving", checkSaving }, { "hostbypass", checkHostBypass }, { "echo", checkEcho }, { "limiters", checkLimiters } };
    for (auto& c : all) if (only.isEmpty() || only == c.first) { std::cout << c.first << std::endl; c.second(); }
    std::cout << (fails == 0 ? String ("ALL PASS") : "FAILURES: " + String (fails)) << std::endl;
    return fails ? 1 : 0;
}

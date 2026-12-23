// Offline tests for the DSP core (no JUCE needed):
//   g++ -std=c++17 -O2 -Wall -Wextra -I../Source/DSP test_engine.cpp -o test_engine && ./test_engine [out_dir]
#include <algorithm>
#include <functional>
#include <set>
#include <sstream>
#include <cmath>
#include <numeric>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "EngineGlue.h"
#include "Presets.h"
#include "Randomizer.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static const int SR = 48000;

struct Audio { std::vector<float> l, r; };

static void writeWav (const std::string& path, const Audio& a)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return;
    const uint32_t n = (uint32_t) a.l.size(), dataBytes = n * 4, rate = (uint32_t) SR, byteRate = rate * 4;
    const uint16_t fmt = 1, ch = 2, align = 4, bits = 16;
    const uint32_t fmtSize = 16, riffSize = 36 + dataBytes;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riffSize, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f);
    std::fwrite (&fmtSize, 4, 1, f); std::fwrite (&fmt, 2, 1, f); std::fwrite (&ch, 2, 1, f);
    std::fwrite (&rate, 4, 1, f); std::fwrite (&byteRate, 4, 1, f); std::fwrite (&align, 2, 1, f);
    std::fwrite (&bits, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&dataBytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i)
        for (float x : { a.l[i], a.r[i] })
        { const int16_t v = (int16_t) (std::max (-1.0f, std::min (1.0f, x)) * 32767.0f); std::fwrite (&v, 2, 1, f); }
    std::fclose (f);
}

// A clean test patch: one osc, wide-open filter, no envelope movement, no effects.
static void cleanValues (float* v)
{
    defaultValues (v);
    v[O1_WAVE] = 2; v[O1_LEVEL] = 1.0f;
    v[F_TYPE] = 1; v[CUTOFF] = 12000.0f; v[RESO] = 0.0f; v[ENV_AMT] = 0.0f; v[KEY_TRACK] = 0.0f;
    v[AE_A] = 0.0005f; v[AE_S] = 1.0f; v[AE_R] = 0.05f;
    v[D_TYPE] = 0; v[DLY_MIX] = 0.0f; v[VOLUME] = 0.7f; v[UNISON] = 1;
}

struct Rig
{
    AtomicPattern pattern;
    AcidEngine engine;
    float values[P_COUNT];
    AcidEngine::Transport tr;
    Rig() { pattern.assignAll (defaultPattern()); engine.prepare (SR, &pattern); cleanValues (values); }

    void block()
    {
        const auto sp = buildSynthParams (values, values, 0.0f, values);   // same chain as the plugin: morph, macros, matrix
        engine.beginBlock (sp, makeSeqParams (values), makeGenSettings (values), tr);
    }

    Audio render (double seconds, int block_ = 128)
    {
        const int n = (int) (seconds * SR);
        Audio a; a.l.resize ((size_t) n); a.r.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            if (i % block_ == 0) block();
            engine.renderSample (a.l[(size_t) i], a.r[(size_t) i]);
        }
        engine.endBlock();
        return a;
    }
};

// load a factory preset the way the plugin does; returns the MIDI note to play
static int setupPreset (Rig& r, const Preset& p)
{
    presetToValues (p, r.values);
    if (p.pattern >= 0) loadFactoryPattern (r.pattern, p.pattern);
    const bool seq = r.values[SEQ_ON] > 0.5f;
    if (seq) r.tr.playing = true;
    return seq ? 36 : 45;
}

static double goertzel (const std::vector<float>& x, size_t from, size_t count, double freq)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (6.283185307 * (double) i / (double) count);   // hann
        const double ph = 6.283185307 * freq * (double) (from + i) / SR;
        re += x[from + i] * w * std::cos (ph);
        im += x[from + i] * w * std::sin (ph);
    }
    return 2.0 * std::sqrt (re * re + im * im) / (double) count * 2.0;
}

static float peakOf (const Audio& a, size_t from = 0)
{
    float p = 0; for (size_t i = from; i < a.l.size(); ++i) p = std::max ({ p, std::fabs (a.l[i]), std::fabs (a.r[i]) });
    return p;
}
static float rmsOf (const Audio& a, size_t from = 0)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < a.l.size(); ++i) { s += a.l[i] * a.l[i] + a.r[i] * a.r[i]; n += 2; }
    return n ? (float) std::sqrt (s / (double) n) : 0.0f;
}
static bool finite (const Audio& a)
{
    for (size_t i = 0; i < a.l.size(); ++i) if (! std::isfinite (a.l[i]) || ! std::isfinite (a.r[i])) return false;
    return true;
}
static double centroid (const std::vector<float>& x, size_t from, size_t count)
{
    double num = 0, den = 0;
    for (double f = 100; f < 12000; f *= 1.12) { const double m = goertzel (x, from, count, f); num += m * f; den += m; }
    return den > 0 ? num / den : 0;
}

int main (int argc, char** argv)
{
    const std::string outDir = argc > 1 ? argv[1] : "";

    // "levels" mode: print the loudness of every preset (loudest 100 ms) so volumes can be balanced
    if (argc > 2 && std::string (argv[2]) == "levels")
    {
        for (const auto& p : factoryPresets())
        {
            Rig r; const int note = setupPreset (r, p);
            r.block(); if (note >= 0) r.engine.noteOn (note, 100);
            auto a = r.render (3.0);
            double best = 0; const size_t win = (size_t) (SR * 0.1);
            for (size_t i = 0; i + win < a.l.size(); i += win / 2)
            {
                double e = 0; for (size_t k = 0; k < win; ++k) e += 0.5 * (a.l[i + k] * a.l[i + k] + a.r[i + k] * a.r[i + k]);
                best = std::max (best, std::sqrt (e / (double) win));
            }
            std::printf ("%s/%s\t%.4f\t%.4f\t%.4f\n", p.category.c_str(), p.name.c_str(), best, peakOf (a), (double) r.values[VOLUME]);
        }
        return 0;
    }

    // ------------------------------------------------------------ parameter table
    {
        bool order = true;
        for (int i = 0; i < P_COUNT; ++i) if (kSpecs[i].index != i) order = false;
        CHECK (order, "parameter table matches the enum order");
        bool counts = countChoices (kSpecs[MX1_DST].choices) == kMappableCount + 1
                   && countChoices (kSpecs[MX1_SRC].choices) == kMappableCount + 1 + kNumMacros + kNumLiveSources;
        CHECK (counts, "matrix menu lengths match the mappable knob list");
        bool floats = true;
        for (int i = 0; i < kMappableCount; ++i) if (kSpecs[kMappable[i]].type != PType::Float) floats = false;
        CHECK (floats, "every mappable knob is continuous");
        bool ids = true;
        for (int i = 0; i < P_COUNT; ++i) for (int j = i + 1; j < P_COUNT; ++j) if (! std::strcmp (kSpecs[i].id, kSpecs[j].id)) ids = false;
        CHECK (ids, "parameter ids are unique");
    }

    // ------------------------------------------------------------ oscillators
    {
        const double f0 = 440.0 * std::pow (2.0, (45 - 69) / 12.0);   // MIDI 45
        auto harmonics = [&] (int wave)
        {
            Rig r; r.values[O1_WAVE] = (float) wave; r.block(); r.engine.noteOn (45, 90);
            auto a = r.render (1.0);
            std::vector<double> h;
            for (int k = 1; k <= 4; ++k) h.push_back (goertzel (a.l, SR / 2, 24000, f0 * k));
            return h;
        };
        const auto sine = harmonics (0), saw = harmonics (2), sqr = harmonics (3), tri = harmonics (1);
        std::printf ("harmonics sine %.3f %.3f | saw %.3f %.3f %.3f | sqr %.3f %.3f %.3f | tri %.3f %.3f %.3f\n",
                     sine[0], sine[1], saw[0], saw[1], saw[2], sqr[0], sqr[1], sqr[2], tri[0], tri[1], tri[2]);
        CHECK (sine[0] > 0.1 && sine[1] < sine[0] * 0.03 && sine[2] < sine[0] * 0.03, "SINE is a pure tone");
        CHECK (saw[1] > saw[0] * 0.35 && saw[2] > saw[0] * 0.2, "SAW has all harmonics");
        CHECK (sqr[1] < sqr[0] * 0.08 && sqr[2] > sqr[0] * 0.2, "SQR has odd harmonics only");
        CHECK (tri[2] > tri[0] * 0.02 && tri[2] < tri[0] * 0.2 && tri[1] < tri[0] * 0.05, "TRI is odd-only and soft");
    }

    // ------------------------------------------------------------ the wavetable library, played through the whole engine
    {
        int silent = 0, nonFinite = 0, hot = 0, played = 0;
        for (int w = wt::kFirstTable; w < wt::kFirstTable + wt::kNumTables; w += 13)
            for (int note : { 28, 60, 96 })
            {
                Rig r; r.values[O1_WAVE] = (float) w; r.values[O1_PW] = (w % 2) ? 0.5f : 0.2f; r.block(); r.engine.noteOn (note, 100);
                const auto a = r.render (0.2);
                ++played;
                if (! finite (a)) ++nonFinite;
                if (rmsOf (a, SR / 20) < 0.01f && note < 90) { ++silent; std::printf ("  silent: %s at note %d\n", wt::name (w - wt::kFirstTable).c_str(), note); }
                if (peakOf (a) > 3.0f) ++hot;
            }
        std::printf ("library through the engine: %d notes, %d silent, %d non-finite, %d hot\n", played, silent, nonFinite, hot);
        CHECK (nonFinite == 0, "every library wave renders finite audio at low, middle and high notes");
        CHECK (silent == 0, "no library wave is silent at low and middle notes (a wave made of very high partials may fade away on the highest notes: band-limiting)");
        CHECK (hot == 0, "no library wave is wildly loud");
    }

    // ------------------------------------------------------------ FM
    {
        const double f1 = 440.0 * std::pow (2.0, (45 - 69) / 12.0);
        const double f2 = f1 * std::pow (2.0, 7.0 / 12.0);
        auto sideband = [&] (float fm)
        {
            Rig r; r.values[O1_WAVE] = 0; r.values[O2_WAVE] = 0; r.values[O2_LEVEL] = 0.0f;
            r.values[O2_SEMI] = 7; r.values[FM21] = fm; r.block(); r.engine.noteOn (45, 90);
            auto a = r.render (1.0);
            return goertzel (a.l, SR / 2, 24000, f1 + f2);
        };
        const double off = sideband (0.0f), on = sideband (0.6f);
        std::printf ("FM sideband at f1+f2: off %.5f on %.5f\n", off, on);
        CHECK (on > off * 20.0 + 0.01, "FM 2>1 creates sidebands even with oscillator 2 muted");
    }

    // ------------------------------------------------------------ detune + unison
    {
        const double f0 = 440.0 * std::pow (2.0, (45 - 69) / 12.0);
        const double detuned = f0 * std::pow (2.0, 50.0 / 1200.0);
        auto mag = [&] (float fine)
        {
            Rig r; r.values[O2_WAVE] = 2; r.values[O2_LEVEL] = 1.0f; r.values[O2_FINE] = fine; r.block(); r.engine.noteOn (45, 90);
            auto a = r.render (1.5);
            return goertzel (a.l, SR / 2, 48000, detuned);
        };
        CHECK (mag (50.0f) > mag (0.0f) * 3.0, "oscillator fine tune shifts oscillator 2 by cents");

        Rig mono; mono.values[UNISON] = 1; mono.block(); mono.engine.noteOn (45, 90);
        auto m = mono.render (0.5);
        float maxDiff = 0; for (size_t i = 0; i < m.l.size(); ++i) maxDiff = std::max (maxDiff, std::fabs (m.l[i] - m.r[i]));
        CHECK (maxDiff < 1.0e-5f, "unison 1 is centred (L equals R)");

        Rig uni; uni.values[UNISON] = 5; uni.values[UNI_DETUNE] = 0.5f; uni.values[UNI_SPREAD] = 1.0f; uni.block(); uni.engine.noteOn (45, 90);
        auto u = uni.render (1.0);
        double ll = 0, rr = 0, lr = 0;
        for (size_t i = SR / 4; i < u.l.size(); ++i) { ll += u.l[i] * u.l[i]; rr += u.r[i] * u.r[i]; lr += u.l[i] * u.r[i]; }
        const double corr = lr / std::sqrt (ll * rr);
        std::printf ("unison 5 stereo correlation %.3f, rms %.3f vs mono %.3f\n", corr, rmsOf (u, SR / 4), rmsOf (m, SR / 8));
        CHECK (corr < 0.97 && corr > -0.5, "unison spreads and decorrelates the stereo image");
        CHECK (rmsOf (u, SR / 4) < rmsOf (m, SR / 8) * 1.8 && rmsOf (u, SR / 4) > rmsOf (m, SR / 8) * 0.4, "unison level stays comparable to a single voice");
    }

    // ------------------------------------------------------------ filter types on noise
    {
        auto band = [&] (int type, float cutoff)
        {
            Rig r; r.values[O1_LEVEL] = 0.0f; r.values[NOISE] = 1.0f; r.values[F_TYPE] = (float) type;
            r.values[CUTOFF] = cutoff; r.values[RESO] = 0.2f; r.block(); r.engine.noteOn (45, 90);
            auto a = r.render (2.0);
            auto g = [&] (double f) { double s = 0; for (int k = 0; k < 8; ++k) s += goertzel (a.l, SR / 2 + (size_t) k * 6000, 6000, f * (1 + 0.013 * k)); return s / 8; };
            return std::vector<double> { g (150), g (cutoff), g (cutoff * 6) };
        };
        const auto lp = band (1, 1000), lp18 = band (0, 1000), bp = band (2, 1000), hp = band (3, 1000);
        std::printf ("noise bands low/mid/high  LP24 %.4f %.4f %.4f | LP18 %.4f %.4f %.4f | BP %.4f %.4f %.4f | HP %.4f %.4f %.4f\n",
                     lp[0], lp[1], lp[2], lp18[0], lp18[1], lp18[2], bp[0], bp[1], bp[2], hp[0], hp[1], hp[2]);
        CHECK (lp[0] > lp[2] * 8.0, "LP24 passes lows and removes highs");
        CHECK (lp18[0] > lp18[2] * 4.0 && lp18[2] > lp[2], "LP18 is gentler than LP24");
        CHECK (bp[1] > bp[0] * 1.5 && bp[1] > bp[2] * 1.5, "BP passes the middle");
        CHECK (hp[2] > hp[0] * 8.0, "HP passes highs and removes lows");
    }

    // ------------------------------------------------------------ envelopes
    {
        VoiceParams vp = makeSynthParams (Rig().values).voice;
        vp.aenv = { 0.1f, 0.3f, 0.5f, 0.2f };
        AcidVoice v; v.prepare (SR); v.setParams (vp); v.noteOn (48, false, false);
        VoiceMods m; float vl, vr;
        float at20 = 0, at100 = 0, atSus = 0, relStart = 0, relEnd = 0;
        for (int i = 0; i < SR * 2; ++i)
        {
            v.getNextSample (m, vl, vr);
            if (i == (int) (0.02 * SR)) at20 = v.getAmpLevel();
            if (i == (int) (0.1 * SR)) at100 = v.getAmpLevel();
            if (i == (int) (1.5 * SR)) { atSus = v.getAmpLevel(); v.noteOff(); }
            if (i == (int) (1.5 * SR) + 1) relStart = v.getAmpLevel();
            if (i == (int) (1.5 * SR) + (int) (0.2 * SR)) relEnd = v.getAmpLevel();
        }
        std::printf ("amp env: 20ms %.3f  100ms %.3f  sustain %.3f  release %.3f -> %.3f\n", at20, at100, atSus, relStart, relEnd);
        CHECK (at20 < 0.5f && at100 > 0.9f, "attack time is respected (about 100 ms)");
        CHECK (std::fabs (atSus - 0.5f) < 0.03f, "sustain level holds");
        CHECK (relEnd < relStart * 0.05f, "release time is respected (about 200 ms)");

        // filter envelope sweeps the brightness
        Rig r; r.values[CUTOFF] = 300; r.values[ENV_AMT] = 1.0f; r.values[FE_D] = 0.3f; r.values[FE_S] = 0.0f; r.values[F_TYPE] = 1;
        r.block(); r.engine.noteOn (45, 90);
        auto a = r.render (1.0);
        const double early = centroid (a.l, 200, 4800), late = centroid (a.l, SR / 2, 4800);
        std::printf ("filter env centroid early %.0f Hz late %.0f Hz\n", early, late);
        CHECK (early > late * 1.5, "filter envelope closes the filter over time");
    }

    // ------------------------------------------------------------ pitch envelope
    {
        Rig r; r.values[O1_WAVE] = 0; r.values[PENV_AMT] = 12; r.values[PENV_TIME] = 0.2f; r.block(); r.engine.noteOn (45, 90);
        auto a = r.render (1.5);
        auto zc = [&] (size_t from, size_t n) { int c = 0; for (size_t i = from + 1; i < from + n; ++i) if ((a.l[i] > 0) != (a.l[i - 1] > 0)) ++c; return c; };
        const int early = zc (480, 2400), late = zc (SR, 2400);
        std::printf ("pitch env zero crossings early %d late %d\n", early, late);
        CHECK (early > late * 1.2, "pitch envelope starts high and settles to pitch");
    }

    // ------------------------------------------------------------ LFOs
    {
        auto ampCycles = [&] (bool sync, float rate, int div, double bpm)
        {
            Rig r; r.values[O1_WAVE] = 0; r.values[L1_SHAPE] = 0; r.values[L1_RATE] = rate; r.values[L1_SYNC] = sync ? 1.0f : 0.0f;
            r.values[L1_DIV] = (float) div; r.values[L1_DEPTH] = 1.0f; r.values[L1_DEST] = 4;     // AMP
            r.tr.bpm = bpm; r.block(); r.engine.noteOn (57, 90);
            auto a = r.render (4.0);
            // smooth envelope follower, then count full cycles with hysteresis
            std::vector<float> env (a.l.size()); float e = 0;
            for (size_t i = 0; i < a.l.size(); ++i) { e += (std::fabs (a.l[i]) - e) * 0.003f; env[i] = e; }
            float lo = 1e9f, hi = -1e9f; double mean = 0; size_t cnt = 0;
            for (size_t i = SR / 2; i < env.size(); ++i) { lo = std::min (lo, env[i]); hi = std::max (hi, env[i]); mean += env[i]; ++cnt; }
            mean /= (double) cnt; const float h = 0.15f * (hi - lo);
            int cyc = 0; bool above = env[SR / 2] > mean;
            for (size_t i = SR / 2; i < env.size(); ++i)
            {
                if (! above && env[i] > mean + h) { above = true; ++cyc; }
                else if (above && env[i] < mean - h) above = false;
            }
            return cyc;
        };
        const int free = ampCycles (false, 2.0f, 3, 120);         // 2 Hz for 3.5 s -> ~7 cycles
        const int synced = ampCycles (true, 5.0f, 3, 120);        // 1/4 at 120 bpm = 2 Hz -> ~7 cycles
        const int synced2 = ampCycles (true, 5.0f, 3, 60);        // 1/4 at 60 bpm = 1 Hz -> ~3-4 cycles
        std::printf ("LFO cycles: free %d  synced@120 %d  synced@60 %d\n", free, synced, synced2);
        CHECK (free >= 6 && free <= 8, "LFO free rate (2 Hz) modulates amplitude");
        CHECK (synced >= 6 && synced <= 8, "LFO tempo sync (1/4 @ 120 bpm = 2 Hz)");
        CHECK (synced2 >= 3 && synced2 <= 4, "LFO sync follows tempo changes");
    }

    // ------------------------------------------------------------ distortion
    {
        const char* names[] = { "OFF", "SOFT", "HARD", "FOLD", "TUBE", "CRUSH" };
        float refRms = 0;
        for (int t = 0; t < 6; ++t)
        {
            Rig r; r.values[D_TYPE] = (float) t; r.values[D_DRIVE] = 0.8f; r.values[D_MIX] = 1.0f; r.block(); r.engine.noteOn (45, 100);
            auto a = r.render (1.0);
            const float rms = rmsOf (a, SR / 4), pk = peakOf (a);
            if (t == 0) refRms = rms;
            std::printf ("dist %-5s rms %.3f peak %.3f\n", names[t], rms, pk);
            CHECK (finite (a) && pk <= 1.0001f, (std::string ("distortion ") + names[t] + " is finite and bounded").c_str());
            if (t > 0) CHECK (rms > refRms * 0.3f && rms < refRms * 3.5f, (std::string ("distortion ") + names[t] + " keeps a usable level").c_str());
        }
        // each type must really change the sound
        auto spectrumAt3 = [&] (int t)
        {
            Rig r; r.values[O1_WAVE] = 0; r.values[D_TYPE] = (float) t; r.values[D_DRIVE] = 0.8f; r.block(); r.engine.noteOn (45, 100);
            auto a = r.render (1.0);
            const double f0 = 440.0 * std::pow (2.0, (45 - 69) / 12.0);
            return goertzel (a.l, SR / 2, 24000, f0 * 3);
        };
        CHECK (spectrumAt3 (2) > spectrumAt3 (0) * 5 + 0.01 && spectrumAt3 (3) > spectrumAt3 (0) * 5 + 0.01, "HARD and FOLD add harmonics to a sine");
    }

    // ------------------------------------------------------------ delay
    {
        dsp::PingPongDelay d; d.prepare (SR, 2.0);
        const float time = 12000.0f;
        d.setParams (time, 0.5f, 18000.0f, 1.0f);
        float l = 0, r = 0;
        for (int i = 0; i < SR; ++i) { l = r = 0; d.process (l, r); }     // let the time glide settle
        std::vector<float> L, R;
        for (int i = 0; i < 60000; ++i) { l = r = (i == 0 ? 1.0f : 0.0f); d.process (l, r); L.push_back (l); R.push_back (r); }
        auto peakAround = [&] (const std::vector<float>& x, int c) { float p = 0; for (int i = std::max (0, c - 60); i < std::min ((int) x.size(), c + 60); ++i) p = std::max (p, std::fabs (x[(size_t) i])); return p; };
        const float l1 = peakAround (L, 12000), r1 = peakAround (R, 12000), r2 = peakAround (R, 24000), l2 = peakAround (L, 24000), l3 = peakAround (L, 36000);
        std::printf ("delay taps: L@d %.3f R@d %.3f L@2d %.3f R@2d %.3f L@3d %.3f\n", l1, r1, l2, r2, l3);
        CHECK (l1 > 0.1f && r1 < l1 * 0.3f, "first echo is on the left");
        CHECK (r2 > 0.05f && l2 < r2 * 0.3f, "second echo ping-pongs to the right");
        CHECK (l3 > 0.01f && l3 < r2, "echoes decay with feedback");
    }

    // ------------------------------------------------------------ matrix + macros
    {
        float v[P_COUNT]; defaultValues (v);
        float o[P_COUNT];

        applyMatrix (v, o);
        bool same = true; for (int i = 0; i < P_COUNT; ++i) if (o[i] != v[i]) same = false;
        CHECK (same, "empty matrix changes nothing");

        v[MX1_SRC] = 1; v[MX1_DST] = 1; v[MX1_AMT] = 1.0f;       // MACRO 1 -> CUTOFF
        v[MACRO1] = 0.0f; applyMatrix (v, o);
        CHECK (std::fabs (o[CUTOFF] - v[CUTOFF]) < 0.5f, "macro at zero leaves the target where the knob is");
        v[MACRO1] = 0.5f; applyMatrix (v, o);
        const float c1 = o[CUTOFF];
        v[MACRO1] = 1.0f; applyMatrix (v, o);
        std::printf ("macro->cutoff: 0 -> %.0f, 0.5 -> %.0f, 1 -> %.0f Hz\n", v[CUTOFF], c1, o[CUTOFF]);
        CHECK (c1 > v[CUTOFF] && o[CUTOFF] > c1 && o[CUTOFF] <= kSpecs[CUTOFF].max + 0.01f, "macro opens the cutoff and stays in range");

        v[MX1_AMT] = -1.0f; applyMatrix (v, o);
        CHECK (std::fabs (o[CUTOFF] - kSpecs[CUTOFF].min) < 0.5f, "negative amount closes the cutoff, clamped to range");

        // two slots on the same target add up
        v[MX1_AMT] = 0.2f; v[MX2_SRC] = 1; v[MX2_DST] = 1; v[MX2_AMT] = 0.2f; v[MACRO1] = 1.0f; applyMatrix (v, o);
        float single[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) single[i] = v[i]; single[MX2_AMT] = 0.0f; float os[P_COUNT]; applyMatrix (single, os);
        CHECK (o[CUTOFF] > os[CUTOFF], "two slots on one target add together");

        // knob to knob: RESO -> DRIVE (positions looked up in the target list)
        auto posOf = [] (int param) { for (int q = 0; q < kMappableCount; ++q) if (kMappable[q] == param) return q; return -1; };
        float k[P_COUNT]; defaultValues (k);
        k[MX1_SRC] = (float) (kNumMacros + 1 + posOf (RESO)); k[MX1_DST] = (float) (1 + posOf (D_DRIVE)); k[MX1_AMT] = 1.0f;
        k[RESO] = 0.8f; k[D_DRIVE] = 0.1f; applyMatrix (k, o);
        std::printf ("knob->knob: reso %.2f drives distortion %.2f -> %.2f\n", k[RESO], k[D_DRIVE], o[D_DRIVE]);
        CHECK (posOf (RESO) >= 0 && posOf (D_DRIVE) >= 0, "matrix menu positions line up with the knobs");
        CHECK (o[D_DRIVE] > k[D_DRIVE] + 0.5f && o[RESO] == k[RESO], "a knob can drive another knob");

        // loops: A->B and B->A must stay finite and stable
        float lp[P_COUNT]; defaultValues (lp);
        lp[MX1_SRC] = 1 + kNumMacros + 0; lp[MX1_DST] = 2; lp[MX1_AMT] = 1.0f;        // CUTOFF -> RESO
        lp[MX2_SRC] = 1 + kNumMacros + 1; lp[MX2_DST] = 1; lp[MX2_AMT] = 1.0f;        // RESO -> CUTOFF
        applyMatrix (lp, o);
        bool ok = true; for (int i = 0; i < P_COUNT; ++i) if (! std::isfinite (o[i])) ok = false;
        applyMatrix (o, o);
        CHECK (ok && o[CUTOFF] <= kSpecs[CUTOFF].max && o[RESO] <= 1.0f, "mutual mappings cannot run away");

        // audible: macro opens the filter
        Rig r; r.values[O1_WAVE] = 2; r.values[CUTOFF] = 300; r.values[F_TYPE] = 1; r.values[ENV_AMT] = 0;
        float A[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) A[i] = r.values[i];
        A[MX1_SRC] = 1; A[MX1_DST] = 1; A[MX1_AMT] = 1.0f;
        auto brightness = [&] (float macro)
        {
            Rig q; float live[P_COUNT]; defaultValues (live); live[MACRO1] = macro;
            q.engine.noteOn (45, 90);
            Audio a; a.l.resize (SR); a.r.resize (SR);
            for (int i = 0; i < SR; ++i)
            {
                if (i % 128 == 0) q.engine.beginBlock (buildSynthParams (A, A, 0.0f, live), makeSeqParams (A), makeGenSettings (A), q.tr);
                q.engine.renderSample (a.l[(size_t) i], a.r[(size_t) i]);
            }
            return centroid (a.l, SR / 2, 4800);
        };
        const double b0 = brightness (0.0f), b1 = brightness (1.0f);
        std::printf ("macro 1 brightness: %.0f Hz -> %.0f Hz\n", b0, b1);
        CHECK (b1 > b0 * 1.8, "turning the macro audibly opens the filter");
    }

    // ------------------------------------------------------------ morph
    {
        float a[P_COUNT], b[P_COUNT], o[P_COUNT];
        defaultValues (a); defaultValues (b);
        a[CUTOFF] = 100; b[CUTOFF] = 6400; a[O1_WAVE] = 0; b[O1_WAVE] = 3; a[RESO] = 0.2f; b[RESO] = 0.8f; a[SEQ_LENGTH] = 8; b[SEQ_LENGTH] = 16;
        morphValues (a, b, 0.0f, o); CHECK (o[CUTOFF] == a[CUTOFF] && o[O1_WAVE] == 0, "morph 0 = scene A");
        morphValues (a, b, 1.0f, o); CHECK (std::fabs (o[CUTOFF] - 6400) < 1 && o[O1_WAVE] == 3, "morph 1 = scene B");
        morphValues (a, b, 0.5f, o);
        std::printf ("morph 0.5: cutoff %.0f (geometric mean 800), reso %.2f, wave %.0f\n", o[CUTOFF], o[RESO], o[O1_WAVE]);
        CHECK (std::fabs (o[CUTOFF] - 800) < 20 && std::fabs (o[RESO] - 0.5f) < 1e-4f, "morph blends cutoff evenly by ear and linear knobs linearly");
        CHECK (o[SEQ_LENGTH] == 8, "morph never touches the sequencer settings");
    }

    // ------------------------------------------------------------ patterns
    {
        const auto p = parsePattern ("0 . 3a 7s . 12 5t .");
        CHECK (p[0].gate && p[0].offset == 0 && ! p[1].gate && p[2].offset == 3 && p[2].accent && p[3].slide && p[5].offset == 12 && p[6].tie, "pattern notation parses");

        int cnt = 0; for (int i = 0; i < 16; ++i) cnt += euclidGate (i, 5, 16, 0) ? 1 : 0;
        int cnt8 = 0; for (int i = 0; i < 8; ++i) cnt8 += euclidGate (i, 3, 8, 0) ? 1 : 0;
        CHECK (cnt == 5 && cnt8 == 3, "euclidean rhythm has exactly the requested hits");

        std::mt19937 rng (99);
        GenSettings g; g.lockProb = 0.0f; auto none = generatePattern (rng, g);
        int locks0 = 0; for (auto& s : none) if (s.cut != 0) ++locks0;
        g.lockProb = 0.9f; int locks1 = 0; for (int n = 0; n < 20; ++n) for (auto& s : generatePattern (rng, g)) if (s.cut != 0) ++locks1;
        CHECK (locks0 == 0 && locks1 > 20, "cutoff locks follow the lock amount");

        g = GenSettings(); g.euclid = true; g.hits = 6;
        int gates = 0; for (auto& s : generatePattern (rng, g)) gates += s.gate ? 1 : 0;
        CHECK (gates == 6, "euclid generator mode produces the right number of notes");

        int slideBad = 0; double total = 0; g = GenSettings();
        for (int n = 0; n < 200; ++n) { auto q = generatePattern (rng, g); for (int i = 0; i < 16; ++i) { total += q[(size_t) i].gate; if (q[(size_t) i].slide && ! q[(size_t) ((i + 1) % 16)].gate) ++slideBad; } mutatePattern (rng, q, g); }
        CHECK (slideBad == 0 && total / 200 > 8 && total / 200 < 14.5, "generator: no slide into a rest, sane density");
    }

    // ------------------------------------------------------------ factory patterns
    {
        int withSlide = 0, below = 0, multi = 0, shapeBad = 0, tieBad = 0, slideBad = 0, rangeBad = 0, nameBad = 0, mirrorBad = 0;
        std::vector<std::array<Step, kMaxSteps>> all;
        std::set<std::string> names;
        for (int i = 0; i < kNumFactoryPatterns; ++i)
        {
            const int bars = factoryPatternBars (i);
            names.insert (factoryPatternName (i));
            multi += bars > 1 ? 1 : 0;

            std::istringstream text (factoryPatternText (i));
            std::string tok; int n = 0;
            while (text >> tok) { if (tok == "|") { if (n != 16) ++shapeBad; n = 0; } else ++n; }
            if (n != 16 || (bars != 1 && bars != 2 && bars != 4)) ++shapeBad;

            AtomicPattern ap; loadFactoryPattern (ap, i);
            std::array<Step, kMaxSteps> q;
            for (int k = 0; k < kMaxSteps; ++k) q[(size_t) k] = ap.get (k);
            all.push_back (q);
            for (int k = bars * 16; k < kMaxSteps; ++k)
                if (q[(size_t) k].offset != q[(size_t) (k % (bars * 16))].offset || q[(size_t) k].gate != q[(size_t) (k % (bars * 16))].gate) ++mirrorBad;

            bool anySlide = false, anyBelow = false;
            for (int k = 0; k < bars * 16; ++k)
            {
                const Step& st = q[(size_t) k];
                anySlide |= st.slide; anyBelow |= st.gate && st.offset < 0;
                if (st.gate && (st.offset < -12 || st.offset > 36)) ++rangeBad;            // what the step editor can show
                if (st.tie)                                                                // a tie holds the note before it
                {
                    const Step& prev = q[(size_t) ((k + bars * 16 - 1) % (bars * 16))];
                    if (k % 16 == 0 || ! prev.gate || prev.offset != st.offset || prev.slide) ++tieBad;
                }
                // a slide must reach a new note, also when a preset loops only the first 1 or 2 bars
                for (int loop = 1; loop <= bars; loop *= 2)
                    if (st.slide && k < loop * 16)
                    {
                        const Step& nx = q[(size_t) ((k + 1) % (loop * 16))];
                        if (! nx.gate || nx.tie) ++slideBad;
                    }
            }
            withSlide += anySlide ? 1 : 0; below += anyBelow ? 1 : 0;
        }
        if ((int) names.size() != kNumFactoryPatterns) ++nameBad;

        int closest = 1000;                                       // steps (of 8 bars) in which the two nearest patterns differ
        for (size_t x = 0; x < all.size(); ++x)
            for (size_t y = x + 1; y < all.size(); ++y)
            {
                int d = 0;
                for (size_t k = 0; k < (size_t) kMaxSteps; ++k)
                    d += (all[x][k].gate != all[y][k].gate || (all[x][k].gate && all[x][k].offset != all[y][k].offset)) ? 1 : 0;
                closest = std::min (closest, d);
            }

        std::printf ("factory patterns: %d, with slides %d, below root %d, multi-bar %d, closest pair differs in %d/128 steps\n",
                     kNumFactoryPatterns, withSlide, below, multi, closest);
        CHECK (kNumFactoryPatterns == 48 && nameBad == 0, "48 factory patterns with different names");
        CHECK (shapeBad == 0, "every bar has 16 steps and patterns are 1, 2 or 4 bars");
        CHECK (tieBad == 0 && slideBad == 0, "ties hold a note, slides reach one");
        CHECK (rangeBad == 0 && mirrorBad == 0, "offsets fit the step editor; the loader repeats the pattern over 8 bars");
        CHECK (withSlide >= 32 && below >= 28 && multi >= 14 && multi <= 24, "most patterns slide and dip below the root, about a third run over 2-4 bars");
        CHECK (closest >= 32, "no two factory patterns are alike");

        const auto q = parsePattern ("-12a^-4 . 3s^7 5 | 9");
        CHECK (q[0].offset == -12 && q[0].accent && q[0].cut == -4 && q[2].slide && q[2].cut == 7 && ! q[4].gate, "notation: below root, cutoff locks, bar separator");
    }

    // ------------------------------------------------------------ generator against its knobs
    {
        std::mt19937 rng (7);
        struct Stats { double gates = 0, accents = 0, slides = 0, locks = 0, roots = 0; int lo = 99, hi = -99, offScale = 0, deadSlides = 0, sameSlides = 0, noRoot = 0; };
        auto inScale = [] (int off, int scale) { const auto& sc = scaleIntervals (scale); return std::find (sc.begin(), sc.end(), ((off % 12) + 12) % 12) != sc.end(); };
        auto run = [&] (const GenSettings& g, bool mutate)
        {
            Stats st; const int N = 600;
            for (int n = 0; n < N; ++n)
            {
                auto q = generatePattern (rng, g);
                if (mutate) for (int m = 0; m < 8; ++m) mutatePattern (rng, q, g);
                if (! q[0].gate && ! g.euclid) ++st.noRoot;
                for (int i = 0; i < 16; ++i)
                {
                    const Step& x = q[(size_t) i];
                    if (x.slide && (i >= g.length || ! q[(size_t) ((i + 1) % g.length)].gate || ! x.gate)) ++st.deadSlides;
                    if (x.slide && x.offset == q[(size_t) ((i + 1) % g.length)].offset) ++st.sameSlides;
                    if (! x.gate) continue;
                    st.gates += 1; st.accents += x.accent; st.slides += x.slide; st.locks += x.cut != 0; st.roots += x.offset == 0;
                    st.lo = std::min (st.lo, x.offset); st.hi = std::max (st.hi, x.offset);
                    if (! inScale (x.offset, g.scale)) ++st.offScale;
                }
            }
            st.accents /= st.gates; st.slides /= st.gates; st.locks /= st.gates; st.roots /= st.gates; st.gates /= N;
            return st;
        };

        GenSettings g;
        const Stats def = run (g, false);
        GenSettings lowD = g, highD = g; lowD.density = 0.25f; highD.density = 1.0f;
        const double d0 = run (lowD, false).gates, d1 = run (highD, false).gates;
        std::printf ("generator: notes per bar %.1f / %.1f / %.1f for density .25 / .7 / 1\n", d0, def.gates, d1);
        CHECK (d0 < 6.5 && std::fabs (def.gates - 11.5) < 1.2 && d1 == 16.0, "DENSITY sets how many steps play");

        GenSettings a0 = g, a1 = g, a9 = g; a0.accentProb = 0; a1.accentProb = 0.6f; a9.accentProb = 1;
        const double r0 = run (a0, false).accents, r1 = run (a1, false).accents, r9 = run (a9, false).accents;
        std::printf ("generator: accents %.2f / %.2f / %.2f / %.2f for .0 / .25 / .6 / 1\n", r0, def.accents, r1, r9);
        CHECK (r0 == 0 && std::fabs (def.accents - 0.25) < 0.06 && std::fabs (r1 - 0.6) < 0.08 && r9 == 1.0, "ACCENT sets the share of accents");

        double beat = 0, weak = 0;
        for (int n = 0; n < 600; ++n) { auto q = generatePattern (rng, highD); for (int i = 0; i < 16; i += 4) { beat += q[(size_t) i].accent; weak += q[(size_t) i + 1].accent; } }
        CHECK (beat > weak * 1.5, "accents respect the pulse");

        GenSettings s0 = g, s8 = g; s0.slideProb = 0; s8.slideProb = 0.8f; s0.density = s8.density = 1;
        const Stats st0 = run (s0, false), st8 = run (s8, false);
        CHECK (st0.slides == 0 && std::fabs (st8.slides - 0.8) < 0.05, "SLIDE sets the share of slides");
        CHECK (def.sameSlides == 0 && st8.sameSlides == 0, "a generated slide always goes to another note");

        GenSettings l0 = g, l9 = g; l0.lockProb = 0; l9.lockProb = 0.9f;
        CHECK (run (l0, false).locks == 0 && std::fabs (run (l9, false).locks - 0.9) < 0.05, "LOCKS sets the share of cutoff locks");

        int offScale = 0, offMutated = 0, dead = 0, noRoot = 0;
        for (int sc = 0; sc < 19; ++sc)
        {
            GenSettings x = g; x.scale = sc; x.octaves = 1 + sc % 3; x.slideProb = 0.5f;
            const Stats a = run (x, false), b = run (x, true);
            offScale += a.offScale; offMutated += b.offScale; dead += a.deadSlides + b.deadSlides; noRoot += a.noRoot + b.noRoot;
        }
        CHECK (offScale == 0 && offMutated == 0, "generated and mutated notes stay in the chosen scale");
        CHECK (dead == 0, "no slide into a rest");
        CHECK (noRoot == 0, "the first step always plays");

        GenSettings o1 = g, o3 = g; o1.octaves = 1; o3.octaves = 3;
        const Stats p1 = run (o1, false), p3 = run (o3, false), m1 = run (o1, true);
        std::printf ("generator: offsets %d..%d / %d..%d / %d..%d, root share %.2f\n", p1.lo, p1.hi, def.lo, def.hi, p3.lo, p3.hi, def.roots);
        CHECK (p1.lo == 0 && p1.hi <= 11 && m1.lo == 0 && m1.hi <= 11 && def.lo == -12 && def.hi == 12 && p3.lo == -12 && p3.hi == 24, "RANGE sets the span");
        CHECK (def.roots > 0.3 && def.roots < 0.65, "the root is the anchor");

        GenSettings e = g; e.euclid = true; e.hits = 7;
        bool hitsOk = true, rotOk = true;
        for (int n = 0; n < 100; ++n)
        {
            e.rotate = n % 16;
            auto q = generatePattern (rng, e);
            for (int i = 0; i < 16; ++i) rotOk &= q[(size_t) i].gate == euclidGate (i, 7, 16, e.rotate);
            for (int m = 0; m < 6; ++m) mutatePattern (rng, q, e);
            int c = 0; for (auto& x : q) c += x.gate; hitsOk &= c == 7;
        }
        CHECK (rotOk && hitsOk, "euclid HITS and ROTATE set the rhythm, and MUTATE keeps the number of hits");

        GenSettings sh = g; sh.length = 11;
        bool lenOk = true; for (int n = 0; n < 100; ++n) { auto q = generatePattern (rng, sh); mutatePattern (rng, q, sh); for (int i = 11; i < 16; ++i) lenOk &= ! q[(size_t) i].gate; }
        CHECK (lenOk, "nothing is written past the bar length");

        // phrase writing: a bar contains a figure that comes back (rhythm and notes agree at some shorter period far more than by chance)
        double rep = 0, chance = 0;                                   // chance: the same notes in a shuffled order
        auto agreement = [] (const PatternData& q)
        {
            double best = 0;
            for (int per : { 3, 4, 6, 8 })
            {
                int same = 0;
                for (int i = per; i < 16; ++i) same += q[(size_t) i].gate == q[(size_t) (i - per)].gate && (! q[(size_t) i].gate || q[(size_t) i].offset == q[(size_t) (i - per)].offset);
                best = std::max (best, same / (double) (16 - per));
            }
            return best;
        };
        for (int n = 0; n < 600; ++n)
        {
            auto q = generatePattern (rng, g);
            rep += agreement (q) / 600;
            std::shuffle (q.begin() + 1, q.end(), rng);
            chance += agreement (q) / 600;
        }
        std::printf ("generator: best repeat agreement %.2f (shuffled %.2f)\n", rep, chance);
        CHECK (rep > chance + 0.18, "a generated bar repeats a motif");

        auto base = generatePattern (rng, g); int changed = 0;
        for (int n = 0; n < 200; ++n)
        {
            auto q = base; mutatePattern (rng, q, g);
            int diff = 0; for (size_t i = 0; i < 16; ++i) diff += q[i].gate != base[i].gate || q[i].offset != base[i].offset || q[i].accent != base[i].accent || q[i].slide != base[i].slide || q[i].cut != base[i].cut;
            changed += diff >= 1 && diff <= 8;
        }
        CHECK (changed >= 195, "MUTATE makes a few edits and keeps the phrase");
    }

    // ------------------------------------------------------------ sequencer
    {
        Rig r; r.values[SEQ_ON] = 1; r.values[CUTOFF] = 500; r.values[RESO] = 0.7f; r.values[ENV_AMT] = 0.7f; r.values[FE_D] = 0.3f; r.values[D_TYPE] = 1;
        r.values[VOLUME] = 0.7f; r.values[AE_R] = 0.02f; r.values[AE_S] = 1.0f;
        r.block(); r.engine.noteOn (36, 100);
        const int total = SR * 4; Audio a; a.l.resize ((size_t) total); a.r.resize ((size_t) total);
        std::vector<int> seen; int last = -2;
        for (int i = 0; i < total; ++i)
        {
            if (i % 256 == 0) r.block();
            r.engine.renderSample (a.l[(size_t) i], a.r[(size_t) i]);
            const int s = r.engine.getUiStep(); if (s != last) { seen.push_back (s); last = s; }
        }
        bool order = seen.size() >= 30; for (size_t i = 1; i < seen.size() && order; ++i) if (seen[i] != (seen[i - 1] + 1) % 16) order = false;
        std::printf ("sequencer: peak %.3f rms %.3f steps %zu\n", peakOf (a), rmsOf (a), seen.size());
        CHECK (finite (a) && peakOf (a) > 0.05f && peakOf (a) <= 1.0f, "sequencer is audible, finite, not clipping");
        CHECK (order, "steps advance 0..15 in order and loop");
        CHECK (seen.size() >= 31 && seen.size() <= 34, "step count matches tempo (1/16 @ 120 bpm)");
        if (! outDir.empty()) writeWav (outDir + "/sequencer.wav", a);

        r.engine.noteOff (36);
        for (int i = 0; i < SR / 2; ++i) { if (i % 256 == 0) r.block(); float l, rr; r.engine.renderSample (l, rr); }
        float tail = 0; for (int i = 0; i < SR / 4; ++i) { if (i % 256 == 0) r.block(); float l, rr; r.engine.renderSample (l, rr); tail = std::max ({ tail, std::fabs (l), std::fabs (rr) }); }
        CHECK (tail < 1e-3f && r.engine.getUiStep() == -1, "releasing the key stops the sequencer (gated mode)");

        auto crossings = [&] (int root)
        {
            Rig q; q.values[SEQ_ON] = 1; q.values[CUTOFF] = 6000; q.values[RESO] = 0; q.values[ENV_AMT] = 0; q.values[D_TYPE] = 0;
            q.block(); q.engine.noteOn (root, 100);
            auto x = q.render (2.0); int c = 0; for (size_t i = 1; i < x.l.size(); ++i) if ((x.l[i] > 0) != (x.l[i - 1] > 0)) ++c; return c;
        };
        const int zl = crossings (36), zh = crossings (48);
        CHECK (zh > zl * 1.5, "holding a higher key transposes the pattern up");

        // evolve: pattern changes over cycles only when evolve > 0
        auto changed = [&] (float evolve)
        {
            Rig q; q.values[SEQ_ON] = 1; q.values[SEQ_EVOLVE] = evolve; const auto before = q.pattern.snapshot();
            q.block(); q.engine.noteOn (36, 100); q.render (20.0);
            const auto after = q.pattern.snapshot(); int diff = 0;
            for (int i = 0; i < 16; ++i) diff += (before[(size_t) i].offset != after[(size_t) i].offset || before[(size_t) i].gate != after[(size_t) i].gate || before[(size_t) i].accent != after[(size_t) i].accent || before[(size_t) i].slide != after[(size_t) i].slide || before[(size_t) i].cut != after[(size_t) i].cut) ? 1 : 0;
            return diff;
        };
        const int d0 = changed (0.0f), d1 = changed (1.0f);
        std::printf ("evolve: steps changed after 10 cycles: off %d, full %d\n", d0, d1);
        CHECK (d0 == 0 && d1 >= 3, "EVOLVE mutates the pattern over time and is inert at zero");

        // shift: the whole pattern moves later / earlier inside the bar
        {
            auto firstOnset = [&] (int shift)
            {
                Rig q; q.values[SEQ_ON] = 1; q.values[SEQ_BARS] = 0; q.values[SEQ_SHIFT] = (float) shift;
                q.values[CUTOFF] = 6000; q.values[ENV_AMT] = 0; q.values[D_TYPE] = 0;
                for (int i = 0; i < kNumSteps; ++i) { Step st; st.gate = (i == 0); q.pattern.set (i, st); }
                q.block(); q.engine.noteOn (36, 100);
                const auto a = q.render (3.0);
                const int win = (int) (0.01 * SR); bool quiet = true;
                for (size_t i = 0; i + (size_t) win < a.l.size(); i += (size_t) win)
                {
                    double e = 0; for (int k = 0; k < win; ++k) e += (double) a.l[i + (size_t) k] * a.l[i + (size_t) k];
                    const bool loud = e / win > 1e-4;
                    if (loud && quiet) return (double) i / SR;
                    quiet = ! loud;
                }
                return -1.0;
            };
            const double t0 = firstOnset (0), t4 = firstOnset (4), tm4 = firstOnset (-4);
            std::printf ("shift: first note at %.3f (0), %.3f (+4), %.3f (-4)\n", t0, t4, tm4);
            CHECK (t0 >= 0.0 && std::fabs ((t4 - t0) - 0.5) < 0.05, "SHIFT +4 pushes the pattern four steps (0.5 s) later");
            CHECK (std::fabs ((tm4 - t0) - 1.5) < 0.05, "SHIFT -4 wraps round: the note comes 12 steps (1.5 s) later");
        }

        // bars: a 2-bar loop with a different second bar plays bar 1 then bar 2, then loops
        {
            Rig b2; b2.values[SEQ_ON] = 1; b2.values[SEQ_BARS] = 1;            // 2 bars
            b2.values[CUTOFF] = 6000; b2.values[ENV_AMT] = 0; b2.values[D_TYPE] = 0;
            for (int bar = 0; bar < kMaxBars; ++bar)
                for (int i = 0; i < kNumSteps; ++i) { Step st; st.gate = (bar % 2 == 0 && i == 0) || (bar % 2 == 1 && i == 8); b2.pattern.set (bar * kNumSteps + i, st); }
            b2.block(); b2.engine.noteOn (36, 100);
            const auto a = b2.render (9.0);
            std::vector<double> on; const int win = (int) (0.02 * SR); bool quiet = true;
            for (size_t i = 0; i + (size_t) win < a.l.size(); i += (size_t) win)
            {
                double e = 0; for (int k = 0; k < win; ++k) e += (double) a.l[i + (size_t) k] * a.l[i + (size_t) k];
                const bool loud = e / win > 1e-4;
                if (loud && quiet) on.push_back ((double) i / SR);
                quiet = ! loud;
            }
            std::printf ("2 bars: note starts at");
            for (double t : on) std::printf (" %.2f", t);
            std::printf ("\n");
            bool ok = on.size() >= 4;
            if (ok) ok = std::fabs ((on[1] - on[0]) - 3.0) < 0.15 && std::fabs ((on[2] - on[1]) - 1.0) < 0.15 && std::fabs ((on[3] - on[2]) - 3.0) < 0.15;
            CHECK (ok, "a 2-bar loop plays bar 1's step 1, bar 2's step 9, then loops (3 s / 1 s / 3 s apart)");
            CHECK (b2.engine.getUiBar() >= 0 && b2.engine.getUiBar() <= 1, "the playing bar is reported");

            // the same pattern with 1 bar: only the first bar loops (every 2 s)
            Rig b1; b1.values[SEQ_ON] = 1; b1.values[SEQ_BARS] = 0; b1.values[CUTOFF] = 6000; b1.values[ENV_AMT] = 0; b1.values[D_TYPE] = 0;
            for (int bar = 0; bar < kMaxBars; ++bar)
                for (int i = 0; i < kNumSteps; ++i) { Step st; st.gate = (bar % 2 == 0 && i == 0) || (bar % 2 == 1 && i == 8); b1.pattern.set (bar * kNumSteps + i, st); }
            b1.block(); b1.engine.noteOn (36, 100);
            const auto c = b1.render (7.0);
            std::vector<double> on1; quiet = true;
            for (size_t i = 0; i + (size_t) win < c.l.size(); i += (size_t) win)
            {
                double e = 0; for (int k = 0; k < win; ++k) e += (double) c.l[i + (size_t) k] * c.l[i + (size_t) k];
                const bool loud = e / win > 1e-4;
                if (loud && quiet) on1.push_back ((double) i / SR);
                quiet = ! loud;
            }
            CHECK (on1.size() >= 3 && std::fabs ((on1[1] - on1[0]) - 2.0) < 0.15, "with 1 bar only the first bar loops (2 s apart)");

            // editing one bar keeps the unused bars in step with the loop
            AtomicPattern ap; ap.assignAll (defaultPattern());
            Step x; x.gate = true; x.offset = 7; ap.set (0 * kNumSteps + 3, x); ap.mirror (0, 2);
            CHECK (ap.get (2 * kNumSteps + 3).offset == 7 && ap.get (4 * kNumSteps + 3).offset == 7 && ap.get (1 * kNumSteps + 3).offset != 7, "mirror: bars past the loop repeat it");
        }

        // direct MIDI mode
        Rig m; m.values[SEQ_ON] = 0; m.block(); m.engine.noteOn (45, 90);
        auto am = m.render (0.25); m.engine.noteOff (45); m.render (0.5); auto t = m.render (0.25);
        CHECK (peakOf (am) > 0.05f && peakOf (t) < 1e-3f, "direct MIDI mode plays and releases to silence");

        // chord mode: several keys sound at once, each on its own voice, and they all let go again
        {
            Rig c; c.values[SEQ_ON] = 0; c.values[POLY] = 1; c.values[O1_WAVE] = 3; c.block();
            c.engine.noteOn (48, 90); auto one = c.render (0.3);
            c.engine.noteOn (55, 90); c.engine.noteOn (60, 90); c.engine.noteOn (64, 90); auto many = c.render (0.3);
            CHECK (rmsOf (many) > rmsOf (one) * 1.2f, "chord mode: four held keys are louder than one (they all sound)");
            c.engine.noteOff (48); c.engine.noteOff (55); auto some = c.render (0.3);
            CHECK (rmsOf (some) > 0.01f, "chord mode: letting go of two keys leaves the other two sounding");
            c.engine.noteOff (60); c.engine.noteOff (64); c.render (0.6); auto gone = c.render (0.2);
            CHECK (peakOf (gone) < 1e-3f, "chord mode: all keys released = silence");
            Rig s; s.values[SEQ_ON] = 0; s.values[POLY] = 0; s.values[O1_WAVE] = 3; s.block();
            s.engine.noteOn (48, 90); s.engine.noteOn (55, 90); s.engine.noteOn (60, 90); auto mono = s.render (0.3);
            CHECK (rmsOf (mono) < rmsOf (many) * 0.95f, "with chord mode off the keyboard stays monophonic");
        }
    }

    // ------------------------------------------------------------ presets
    {
        const auto& presets = factoryPresets();
        std::printf ("%zu factory presets\n", presets.size());
        bool allGood = true;
        for (const auto& p : presets)
        {
            Rig r; const int note = setupPreset (r, p);
            r.block(); if (note >= 0) r.engine.noteOn (note, 100);
            auto a = r.render (2.0);
            if (note >= 0) r.engine.noteOff (note);
            const float pk = peakOf (a);
            float rm = 0; { const size_t win = (size_t) (SR * 0.1); for (size_t i = 0; i + win < a.l.size(); i += win / 2) { double e = 0; for (size_t k = 0; k < win; ++k) e += 0.5 * (a.l[i + k] * a.l[i + k] + a.r[i + k] * a.r[i + k]); rm = std::max (rm, (float) std::sqrt (e / (double) win)); } }
            const bool good = finite (a) && pk > 0.05f && pk <= 1.0001f && rm > 0.04f && (rm < 0.30f || p.name == "INIT");
            std::printf ("  %-6s %-16s peak %.3f rms %.3f %s\n", p.category.c_str(), p.name.c_str(), pk, rm, good ? "" : "  <-- check");
            if (! good) allGood = false;
            if (! outDir.empty()) { std::string n = p.category + "_" + p.name; for (auto& c : n) if (c == ' ') c = '_'; writeWav (outDir + "/preset_" + n + ".wav", a); }
        }
        CHECK (allGood, "every factory preset is finite, audible and not clipping");
        for (const auto& e : presetdata::errors()) std::printf("  preset error: %s\n", e.c_str());
        CHECK (presetdata::errors().empty(), "every preset line parses: known ids, valid choice names, values in range");
        CHECK (presets.size() >= 100, "at least 100 factory presets");
        CHECK (presetCategories().size() >= 7, "presets are spread over at least 7 categories");
        bool patOk = true; for (const auto& p : presets) if (p.pattern >= kNumFactoryPatterns) patOk = false;
        CHECK (patOk, "every preset points at a real factory pattern");
    }

    // ------------------------------------------------------------ presets sound different from each other
    {
        const auto& presets = factoryPresets();
        std::vector<std::vector<float>> fp;
        for (const auto& p : presets)
        {
            Rig r; const int note = setupPreset (r, p);
            r.block(); if (note >= 0) r.engine.noteOn (note, 100);
            auto a = r.render (2.5);
            // analyse the loudest 8192 samples
            size_t at = 0; double bestE = -1;
            for (size_t i = 0; i + 8192 < a.l.size(); i += 2048) { double e = 0; for (size_t k = 0; k < 8192; ++k) e += a.l[i + k] * a.l[i + k]; if (e > bestE) { bestE = e; at = i; } }
            // 12 log-spaced band energies (dB) over 60 Hz..12 kHz, from a Goertzel scan
            std::vector<float> f;
            for (int b = 0; b < 12; ++b)
            {
                double e = 0; const double lo = 60.0 * std::pow (200.0, b / 12.0), hi = 60.0 * std::pow (200.0, (b + 1) / 12.0);
                for (int k = 0; k < 6; ++k) { const double fr = lo * std::pow (hi / lo, (k + 0.5) / 6.0); const double g = goertzel (a.l, at, 8192, fr); e += g * g; }
                f.push_back (10.0f * std::log10 ((float) e + 1e-9f));
            }
            const float mean = std::accumulate (f.begin(), f.end(), 0.0f) / 12.0f;
            for (auto& v : f) v -= mean;                       // level-independent shape
            fp.push_back (f);
        }
        int close = 0; float minD = 1e9f; std::string pair;
        for (size_t i = 0; i < fp.size(); ++i)
            for (size_t j = i + 1; j < fp.size(); ++j)
            {
                float d = 0; for (int k = 0; k < 12; ++k) d += (fp[i][(size_t) k] - fp[j][(size_t) k]) * (fp[i][(size_t) k] - fp[j][(size_t) k]);
                d = std::sqrt (d / 12.0f);
                if (d < 0.5f) { ++close; std::printf ("  nearly identical spectrum: %s vs %s (%.2f dB)\n", presets[i].name.c_str(), presets[j].name.c_str(), d); }
                if (d < minD) { minD = d; pair = presets[i].name + " / " + presets[j].name; }
            }
        std::printf ("closest preset pair: %s (%.2f dB rms spectrum difference)\n", pair.c_str(), minD);
        CHECK (close <= 3, "factory presets are not near-duplicates of each other");
    }

    // ------------------------------------------------------------ loading a preset must not leak the old sound
    {
        Rig r; r.values[DLY_MIX] = 0.6f; r.values[DLY_FB] = 0.9f; r.values[DLY_TIME] = 3; r.values[D_TYPE] = 1;
        r.block(); r.engine.noteOn (45, 100);
        r.render (0.5); r.engine.noteOff (45); r.render (0.2);
        auto tail = r.render (0.3);
        r.engine.flush();
        r.values[DLY_TIME] = 0; r.block();
        auto after = r.render (0.5);
        std::printf ("echo tail before flush rms %.4f, after flush peak %.6f\n", rmsOf (tail, 0), peakOf (after));
        CHECK (rmsOf (tail, 0) > 0.001f && peakOf (after) < 1e-6f, "flush silences the previous sound's echo tail");

        // a held key keeps sounding through the sequencer after a flush
        Rig q; q.values[SEQ_ON] = 1; q.block(); q.engine.noteOn (36, 100); q.render (0.3);
        q.engine.flush();
        auto s = q.render (1.0);
        CHECK (peakOf (s) > 0.05f, "the sequencer keeps playing a held key after a flush");
    }

    // ------------------------------------------------------------ randomiser
    {
        std::mt19937 rng (2024);
        int silent = 0, bad = 0, loud = 0; double rmsSum = 0;
        const int N = 300;
        for (int n = 0; n < N; ++n)
        {
            Rig r; randomizePatch (rng, r.values, 1.0f);
            r.values[SEQ_ON] = 0; r.block(); r.engine.noteOn (45, 100);
            auto a = r.render (1.0);
            const float pk = peakOf (a), rm = rmsOf (a, SR / 8);
            if (! finite (a) || pk > 1.0001f) ++bad;
            if (pk < 0.02f) ++silent;
            if (rm > 0.45f) ++loud;
            rmsSum += rm;
        }
        std::printf ("randomiser: %d patches, silent %d, loud %d, bad %d, mean rms %.3f\n", N, silent, loud, bad, rmsSum / N);
        CHECK (bad == 0, "randomised patches are finite and never clip");
        CHECK (silent <= N / 25, "randomised patches are almost always audible");
        CHECK (loud <= N / 20, "randomised patches stay at a sane level");

        float a[P_COUNT], b[P_COUNT]; defaultValues (a); for (int i = 0; i < P_COUNT; ++i) b[i] = a[i];
        randomizePatch (rng, b, 0.0f);
        bool same = true; for (int i = 0; i < P_COUNT; ++i) if (std::fabs (a[i] - b[i]) > 1e-5f) same = false;
        CHECK (same, "randomise amount 0 changes nothing");
        randomizePatch (rng, b, 1.0f);
        CHECK (b[VOLUME] == a[VOLUME] && b[TUNING] == a[TUNING] && b[SEQ_LENGTH] == a[SEQ_LENGTH] && b[MX1_SRC] == a[MX1_SRC], "randomiser leaves volume, tuning, sequencer and matrix alone");
    }

    // ------------------------------------------------------------ preset macros: named, connected, and they change the sound
    {
        int unnamed = 0, unconnected = 0, flat = 0, tested = 0;
        for (const auto& p : factoryPresets())
        {
            if (p.category == "INIT") continue;
            float v[P_COUNT]; presetToValues (p, v);
            for (int m = 0; m < 2; ++m)          // presets set up macros 1 and 2; 3 and 4 stay free for the user
            {
                if (p.macroName[m].empty()) { ++unnamed; std::printf ("  macro %d of %s/%s has no name\n", m + 1, p.category.c_str(), p.name.c_str()); }
                bool used = false;
                for (int sl = 0; sl < kNumMatrixSlots; ++sl) if ((int) v[MX1_SRC + sl * 3] == m + 1 && v[MX1_DST + sl * 3] > 0.5f) used = true;
                if (! used) { ++unconnected; std::printf ("  macro %d of %s/%s is not connected\n", m + 1, p.category.c_str(), p.name.c_str()); continue; }

                auto run = [&] (float amount)
                {
                    Rig r; const int note = setupPreset (r, p);
                    r.values[MACRO1 + m] = amount;
                    r.block(); if (note >= 0) r.engine.noteOn (note, 100);
                    Audio a = r.render (note >= 0 && r.values[SEQ_ON] < 0.5f ? 0.5 : 1.2);
                    if (note >= 0 && r.values[SEQ_ON] < 0.5f)       // a second, overlapping note so glide macros have something to act on
                    {
                        r.engine.noteOn (note + 7, 100);
                        Audio b = r.render (0.8);
                        a.l.insert (a.l.end(), b.l.begin(), b.l.end()); a.r.insert (a.r.end(), b.r.begin(), b.r.end());
                    }
                    return a;
                };
                const Audio lo = run (0.0f), hi = run (1.0f);
                double d = 0, e = 0;
                for (size_t i = 0; i < lo.l.size(); ++i) { const double x = hi.l[i] - lo.l[i]; d += x * x; e += (double) lo.l[i] * lo.l[i]; }
                const double rel = std::sqrt (d / std::max (e, 1e-12));
                ++tested;
                if (rel < 0.03) { ++flat; std::printf ("  macro %d (%s) of %s/%s barely changes the sound (%.3f)\n", m + 1, p.macroName[m].c_str(), p.category.c_str(), p.name.c_str(), rel); }
            }
        }
        std::printf ("macros tested: %d\n", tested);
        CHECK (unnamed == 0, "every macro in every preset has a name");
        CHECK (unconnected == 0, "every macro in every preset is connected to something");
        CHECK (flat == 0, "every preset macro audibly changes the sound");
    }

    // ------------------------------------------------------------ the sampler source (sits beside the oscillators)
    {
        // a 440 Hz sine, one second long, as "your own file" (root note A4 = 69)
        static UserSample us; us.sampleRate = SR; us.l.resize ((size_t) SR);
        for (size_t i = 0; i < us.l.size(); ++i) us.l[i] = 0.5f * std::sin (6.2831853f * 440.0f * (float) i / (float) SR);
        us.r = us.l;
        auto setup = [&] (Rig& r)
        {
            r.values[O1_LEVEL] = 0.0f; r.values[O2_LEVEL] = 0.0f; r.values[O3_LEVEL] = 0.0f; r.values[NOISE] = 0.0f;
            r.values[SMP_SND] = (float) kUserSample; r.values[SMP_LEVEL] = 1.0f; r.values[SMP_ROOT] = 69.0f;
            r.values[AE_S] = 1.0f; r.values[AE_R] = 0.02f;
            r.engine.setUserSample (&us);
        };
        {
            Rig r; setup (r); r.block(); r.engine.noteOn (69, 110);
            auto a = r.render (0.5);
            const double at = goertzel (a.l, 8000, 8192, 440.0), off = goertzel (a.l, 8000, 8192, 523.25);
            CHECK (at > 0.1 && off < at * 0.1, "sampler plays a file at its root note unchanged"); std::printf ("      440 Hz level %.3f\n", at);
        }
        {
            Rig r; setup (r); r.block(); r.engine.noteOn (81, 110);          // an octave up
            auto a = r.render (0.5);
            const double up = goertzel (a.l, 8000, 8192, 880.0), root = goertzel (a.l, 8000, 8192, 440.0);
            CHECK (up > 0.1 && root < up * 0.1, "sampler follows the keyboard (A5 plays 880 Hz)"); std::printf ("      880 Hz level %.3f\n", up);
        }
        {
            Rig r; setup (r); r.values[SMP_LOOP] = 0.0f; r.block(); r.engine.noteOn (69, 110);
            auto a = r.render (1.5);
            CHECK (rmsOf (a, (size_t) (1.2 * SR)) < 0.002f, "a one-shot sample ends and goes quiet");
            Rig r2; setup (r2); r2.values[SMP_LOOP] = 1.0f; r2.block(); r2.engine.noteOn (69, 110);
            auto b = r2.render (1.5);
            CHECK (rmsOf (b, (size_t) (1.2 * SR)) > 0.05f, "with LOOP on the sample keeps sounding while the key is held");
        }
        {
            Rig r; setup (r); r.values[SMP_START] = 0.5f; r.block(); r.engine.noteOn (69, 110);
            auto a = r.render (0.8);
            // started half-way: the sound runs out at about 0.5 s
            CHECK (rmsOf (a, (size_t) (0.1 * SR)) > 0.05f && rmsOf (a, (size_t) (0.65 * SR)) < 0.002f, "START moves where the sample begins");
        }
        {
            Rig r; setup (r); r.values[SMP_SND] = (float) drumSampleIndex ("909"); r.block(); r.engine.noteOn (60, 110);
            auto a = r.render (0.5);
            CHECK (peakOf (a) > 0.05f && finite (a), "a built-in drum sound works as an oscillator source too");
            Rig r2; setup (r2); r2.values[SMP_LEVEL] = 0.0f; r2.block(); r2.engine.noteOn (60, 110);
            CHECK (peakOf (r2.render (0.3)) < 1e-4f, "sampler level 0 is silent");
        }
        // the synth's sequencer can play a sample as its voice
        {
            Rig r; setup (r); r.values[SEQ_ON] = 1.0f; r.tr.playing = true; r.tr.havePpq = true; r.tr.ppq = 0.0; r.tr.bpm = 120.0;
            r.values[SMP_SND] = (float) drumSampleIndex ("909"); r.values[SMP_ROOT] = 60.0f; r.values[AE_S] = 0.0f; r.values[AE_D] = 0.3f;
            r.block(); r.engine.noteOn (60, 100);
            auto a = r.render (2.0);
            CHECK (peakOf (a) > 0.05f && finite (a), "a sample plays from the step sequencer");
        }
    }

    // ------------------------------------------------------------ velocity, bend, wheel, aftertouch and the live matrix sources
    {
        const float A4 = 440.0f;
        // a plain sine, half level, so that level and pitch can be read straight off the output
        auto setup = [] (Rig& r) { r.values[SEQ_ON] = 0; r.values[O1_WAVE] = 0; r.values[ANALOG] = 0; r.values[VOLUME] = 0.5f; r.values[VELO] = 0; r.values[F_TYPE] = 4; };
        auto route = [] (Rig& r, int slot, int source, int target, float amt)
        {
            int pos = 0; while (kMappable[pos] != target) ++pos;
            r.values[MX1_SRC + slot * 3] = (float) (kFirstLiveSrc + source); r.values[MX1_DST + slot * 3] = (float) (pos + 1); r.values[MX1_AMT + slot * 3] = amt;
        };
        auto hz = [] (const Audio& a, double from = 0.1, double len = 0.3)          // from the upward zero crossings
        {
            double first = -1, last = 0; int n = 0;
            for (size_t i = (size_t) (from * SR); i + 1 < (size_t) ((from + len) * SR); ++i)
                if (a.l[i] <= 0 && a.l[i + 1] > 0) { const double t = i + a.l[i] / (double) (a.l[i] - a.l[i + 1]); if (first < 0) first = t; else ++n; last = t; }
            return n > 0 ? (float) (n * SR / (last - first)) : 0.0f;
        };
        auto level = [] (const Audio& a, double from = 0.1, double len = 0.3)
        { double e = 0; const size_t s = (size_t) (from * SR), n = (size_t) (len * SR); for (size_t i = s; i < s + n; ++i) e += (double) a.l[i] * a.l[i]; return (float) std::sqrt (e / (double) n); };
        auto bright = [] (const Audio& a)
        { double d = 0, e = 1e-12; for (size_t i = SR / 10; i < a.l.size(); ++i) { d += std::pow ((double) a.l[i] - a.l[i - 1], 2); e += (double) a.l[i] * a.l[i]; } return (float) std::sqrt (d / e); };
        auto same = [] (const Audio& a, const Audio& b) { return a.l == b.l && a.r == b.r; };

        // ---- names and menus
        {
            const std::string names = std::string (kSpecs[MX1_SRC].choices);
            std::vector<std::string> n; std::stringstream ss (names); std::string part; while (std::getline (ss, part, '|')) n.push_back (part);
            CHECK ((int) n.size() == kFirstLiveSrc + kNumLiveSources && n[(size_t) kFirstLiveSrc] == "LFO 1" && n.back() == "RANDOM" && n[(size_t) kFirstLiveSrc - 1] == "ANALOG",
                   "the live sources follow the knob names, so older source positions are unchanged");
            const auto p = presetdata::parse ("X/Y/-/velo=0.7 mx5src=LFO_1 mx5dst=CUTOFF mx5amt=0.2 mx6src=MOD_WHEEL mx6dst=RESO mx7src=FILT_ENV mx7dst=DRIVE");
            float v[P_COUNT]; presetToValues (p, v);
            CHECK (presetdata::errors().empty() && v[VELO] == 0.7f && v[MX5_SRC] == kFirstLiveSrc + SRC_LFO1 && v[MX6_SRC] == kFirstLiveSrc + SRC_WHEEL && v[MX7_SRC] == kFirstLiveSrc + SRC_FILT_ENV,
                   "presets can write velo and the live source names");
            CHECK (VELO < kSoundEnd && BEND >= kSeqEnd, "VELO is part of the sound; BEND is a setting presets leave alone");
        }

        // ---- a route that does nothing costs nothing and changes nothing
        {
            Rig a, b; setup (a); setup (b); route (b, 0, SRC_LFO1, VOLUME, 0.0f);
            const auto sp = buildSynthParams (b.values, b.values, 0.0f, b.values);
            a.block(); b.block(); a.engine.noteOn (69, 100); b.engine.noteOn (69, 100);
            CHECK (sp.live.n == 0 && same (a.render (0.3), b.render (0.3)), "no live source in use = the plain render, bit for bit");
        }

        // ---- every source moves its target, with the right polarity
        auto tone = [&] (int source, float amt, int note, int velocity, const std::function<void (Rig&)>& before)
        {
            Rig r; setup (r); route (r, 0, source, TUNING, amt);
            r.block(); if (before) before (r); r.engine.noteOn (note, velocity);
            const auto a = r.render (0.6);
            return 12.0f * std::log2 (hz (a) / (A4 * std::exp2 ((note - 69) / 12.0f)));      // semitones of shift (amt 0.25 = 6 per unit)
        };
        {
            const float at0 = tone (SRC_AFTERTOUCH, 0.25f, 69, 100, nullptr), at1 = tone (SRC_AFTERTOUCH, 0.25f, 69, 100, [] (Rig& r) { r.engine.aftertouch (1.0f); });
            const float atn = tone (SRC_AFTERTOUCH, -0.25f, 69, 100, [] (Rig& r) { r.engine.aftertouch (1.0f); });
            const float mw = tone (SRC_WHEEL, 0.25f, 69, 100, [] (Rig& r) { r.engine.modWheel (0.5f); });
            const float ve = tone (SRC_VELOCITY, 0.25f, 69, 127, nullptr), vs = tone (SRC_VELOCITY, 0.25f, 69, 32, nullptr);
            const float nl = tone (SRC_NOTE, 0.25f, 42, 100, nullptr), nm = tone (SRC_NOTE, 0.25f, 60, 100, nullptr), nh = tone (SRC_NOTE, 0.25f, 78, 100, nullptr);
            std::printf ("live: aftertouch %.2f %.2f %.2f, wheel %.2f, velocity %.2f %.2f, note %.2f %.2f %.2f st\n", at0, at1, atn, mw, ve, vs, nl, nm, nh);
            CHECK (std::fabs (at0) < 0.1f && std::fabs (at1 - 6) < 0.15f && std::fabs (atn + 6) < 0.15f, "AFTERTOUCH moves its target, either way");
            CHECK (std::fabs (mw - 3) < 0.15f, "MOD WHEEL moves its target");
            CHECK (std::fabs (ve - 6) < 0.15f && std::fabs (vs - 6 * 32 / 127.0f) < 0.15f, "VELOCITY follows how hard the key is hit (0..1)");
            CHECK (std::fabs (nl + 3) < 0.2f && std::fabs (nm) < 0.1f && std::fabs (nh - 3) < 0.2f, "NOTE is bipolar around C4");

            const auto env = [&] (int source, float sustain)
            {
                Rig r; setup (r); route (r, 0, source, TUNING, 0.25f);
                if (source == SRC_FILT_ENV) { r.values[FE_S] = sustain; r.values[FE_D] = 0.02f; } else r.values[AE_S] = sustain;
                r.block(); r.engine.noteOn (69, 100);
                return 12.0f * std::log2 (hz (r.render (0.6), 0.25) / A4);
            };
            const float f1 = env (SRC_FILT_ENV, 1.0f), f5 = env (SRC_FILT_ENV, 0.5f), a1 = env (SRC_AMP_ENV, 1.0f), a5 = env (SRC_AMP_ENV, 0.5f);
            std::printf ("live: filter env %.2f / %.2f, amp env %.2f / %.2f st at sustain 1 / .5\n", f1, f5, a1, a5);
            CHECK (std::fabs (f1 - 6) < 0.15f && std::fabs (f5 - 3) < 0.15f, "FILT ENV moves its target");
            CHECK (std::fabs (a1 - 6) < 0.15f && std::fabs (a5 - 3) < 0.15f, "AMP ENV moves its target");

            for (int l = 0; l < 2; ++l)
            {
                Rig r; setup (r); route (r, 0, l == 0 ? SRC_LFO1 : SRC_LFO2, TUNING, 0.25f);
                r.values[l == 0 ? L1_SHAPE : L2_SHAPE] = 3; r.values[l == 0 ? L1_RATE : L2_RATE] = 1.0f;       // square, 1 Hz
                r.block(); r.engine.noteOn (69, 100);
                const auto a = r.render (1.0);
                const float up = 12.0f * std::log2 (hz (a, 0.05, 0.4) / A4), down = 12.0f * std::log2 (hz (a, 0.55, 0.4) / A4);
                CHECK (std::fabs (up - 6) < 0.15f && std::fabs (down + 6) < 0.15f, l == 0 ? "LFO 1 is bipolar (and needs no depth of its own)" : "LFO 2 is bipolar");
            }

            Rig r; setup (r); route (r, 0, SRC_RANDOM, TUNING, 0.5f); r.block();
            std::vector<float> got;
            for (int n = 0; n < 8; ++n) { r.engine.noteOn (69, 100); got.push_back (12.0f * std::log2 (hz (r.render (0.3), 0.05, 0.2) / A4)); r.engine.noteOff (69); r.render (0.2); }
            const auto mm = std::minmax_element (got.begin(), got.end());
            std::printf ("live: random %.2f .. %.2f st\n", *mm.first, *mm.second);
            CHECK (*mm.first > -0.1f && *mm.second < 12.1f && *mm.second - *mm.first > 3.0f, "RANDOM takes a new value (0..1) with every note");
        }

        // ---- an LFO keeps doing its own job while it is also a source
        {
            Rig a, b; setup (a); setup (b);
            for (Rig* r : { &a, &b }) { r->values[L1_DEST] = 2; r->values[L1_DEPTH] = 0.5f; r->values[L1_RATE] = 3.0f; }
            route (b, 0, SRC_LFO1, DLY_FB, 0.3f);                  // the delay is off, so this route is silent
            a.block(); b.block(); a.engine.noteOn (69, 100); b.engine.noteOn (69, 100);
            const auto x = a.render (0.5), y = b.render (0.5);
            double d = 0; for (size_t i = 0; i < x.l.size(); ++i) d = std::max (d, (double) std::fabs (x.l[i] - y.l[i]));
            CHECK (d < 0.02, "an LFO's own target works as before");
        }

        // ---- chord mode: per voice
        {
            Rig r; setup (r); r.values[POLY] = 1; route (r, 0, SRC_VELOCITY, TUNING, 0.25f); r.block();
            r.engine.noteOn (69, 127); r.engine.noteOn (76, 32);
            const auto a = r.render (1.0);
            auto at = [&] (float st) { return goertzel (a.l, SR / 4, 16384, A4 * std::exp2 (st / 12.0f)); };
            CHECK (at (6.0f) > 0.05 && at (7 + 6 * 32 / 127.0f) > 0.05 && at (0.0f) < at (6.0f) * 0.1 && at (7.0f) < at (6.0f) * 0.1,
                   "chord mode: each voice follows its own velocity");
        }

        // ---- a global target (the delay) follows too, and LFO rate can be played
        {
            Rig r; setup (r); route (r, 0, SRC_AFTERTOUCH, DLY_MIX, 1.0f); r.values[DLY_FB] = 0.5f; r.values[DLY_TIME] = 3;
            r.block(); r.engine.noteOn (69, 100); r.render (0.1); r.engine.noteOff (69);
            const float dry = level (r.render (1.0), 0.3, 0.6);
            r.engine.aftertouch (1.0f); r.engine.noteOn (69, 100); r.render (0.1); r.engine.noteOff (69);
            CHECK (dry < 1e-4f && level (r.render (1.0), 0.3, 0.6) > 0.01f, "aftertouch can open the delay");

            Rig q; setup (q); route (q, 0, SRC_WHEEL, L1_RATE, 0.5f); q.values[L1_RATE] = 0.5f; q.block(); q.engine.noteOn (69, 100);
            q.render (0.2); const float p0 = q.engine.getUiLfoPhase (0); q.render (0.1); const float slow = std::fmod (q.engine.getUiLfoPhase (0) - p0 + 1.0f, 1.0f);
            q.engine.modWheel (1.0f); q.render (0.2); const float p1 = q.engine.getUiLfoPhase (0); q.render (0.02); const float quick = std::fmod (q.engine.getUiLfoPhase (0) - p1 + 1.0f, 1.0f) * 5.0f;
            CHECK (quick > slow * 3.0f, "the wheel can speed up an LFO");
        }

        // ---- mod wheel without a slot: opens the cutoff
        {
            auto run = [&] (float wheel, bool slot)
            {
                Rig r; setup (r); r.values[O1_WAVE] = 2; r.values[CUTOFF] = 300; if (slot) route (r, 0, SRC_WHEEL, VOLUME, -0.3f);
                r.block(); r.engine.modWheel (wheel); r.engine.noteOn (45, 100); return r.render (0.6);
            };
            const auto off = run (0, false), on = run (1, false), slotted = run (1, true);
            std::printf ("wheel: brightness %.4f off, %.4f up, %.4f up with a slot\n", bright (off), bright (on), bright (slotted));
            CHECK (bright (on) > bright (off) * 1.5f, "with no slot on it the mod wheel opens the cutoff");
            CHECK (std::fabs (bright (slotted) - bright (off)) < bright (off) * 0.05f && level (slotted) < level (off) * 0.8f, "once a slot uses the wheel, only the slot acts");
        }

        // ---- pitch bend
        {
            auto run = [&] (float range, float bend)
            {
                Rig r; setup (r); r.values[BEND] = range; r.block(); r.engine.noteOn (69, 100); r.engine.pitchBend (bend);
                return 12.0f * std::log2 (hz (r.render (0.6)) / A4);
            };
            const float u = run (2, 1.0f), d = run (2, -1.0f), o = run (12, 1.0f), h = run (7, 0.5f);
            std::printf ("bend: %.2f %.2f %.2f %.2f st\n", u, d, o, h);
            CHECK (std::fabs (u - 2) < 0.1f && std::fabs (d + 2) < 0.1f && std::fabs (o - 12) < 0.1f && std::fabs (h - 3.5f) < 0.1f, "pitch bend covers the BEND range");
            CHECK (kSpecs[BEND].def == 2.0f && kSpecs[BEND].min == 1.0f && kSpecs[BEND].max == 12.0f, "BEND is 1..12 semitones, 2 by default");

            Rig r; setup (r); r.block(); r.engine.noteOn (69, 100); r.engine.pitchBend (1.0f); r.engine.modWheel (1.0f); r.engine.aftertouch (1.0f);
            r.engine.allNotesOff(); r.render (0.3); r.engine.noteOn (69, 100);
            CHECK (std::fabs (hz (r.render (0.6)) - A4) < 1.0f, "all-notes-off lets the bend go back");
        }

        // ---- no zipper noise: a jump in a controller never makes a bigger step in the wave than the settled tone has
        {
            auto step = [] (const Audio& a, size_t from, size_t to) { float m = 0; for (size_t i = from + 1; i < to; ++i) m = std::max (m, std::fabs (a.l[i] - a.l[i - 1])); return m; };
            auto worst = [&] (const std::function<void (Rig&)>& patch, const std::function<void (Rig&)>& jump)
            {
                Rig r; setup (r); patch (r); r.block(); r.engine.noteOn (69, 100);
                const auto a = r.render (0.3); jump (r); const auto b = r.render (0.05); const auto c = r.render (0.3);
                const float settled = std::max (step (a, a.l.size() / 2, a.l.size()), step (c, c.l.size() / 2, c.l.size()));
                return std::max (step (b, 1, b.l.size()), std::fabs (b.l[0] - a.l.back())) / settled;
            };
            const auto touch = [] (Rig& r) { r.engine.aftertouch (1.0f); };
            const float lv = worst ([&] (Rig& r) { route (r, 0, SRC_AFTERTOUCH, VOLUME, 0.5f); }, touch);
            const float cu = worst ([&] (Rig& r) { r.values[CUTOFF] = 200; route (r, 0, SRC_AFTERTOUCH, CUTOFF, 0.6f); }, touch);
            const float pw = worst ([] (Rig&) {}, [] (Rig& r) { r.engine.pitchBend (1.0f); });
            std::printf ("smoothness: largest step against a settled tone: level %.3f, cutoff %.3f, bend %.3f\n", lv, cu, pw);
            CHECK (lv < 1.05f && cu < 1.1f && pw < 1.05f, "controller jumps are smoothed");

            Rig r; setup (r); route (r, 0, SRC_LFO1, VOLUME, 0.4f); r.values[L1_SHAPE] = 3; r.values[L1_RATE] = 7.0f; r.block(); r.engine.noteOn (69, 100);
            const auto a = r.render (1.0);
            const float loud = level (a, 0.02, 0.04);
            CHECK (step (a, SR / 20, a.l.size()) < loud * 1.4142f * 2.0f * std::sin (3.14159265f * A4 / SR) * 1.15f, "even a square LFO makes no clicks");
        }

        // ---- velocity and the VELO knob
        {
            auto key = [&] (float velo, int velocity, int what)
            {
                Rig r; setup (r); r.values[O1_WAVE] = 2; r.values[VELO] = velo; r.values[CUTOFF] = what == 1 ? 200.0f : 12000.0f; r.values[ENV_AMT] = what == 1 ? 0.8f : 0.0f; r.values[FE_S] = 1.0f;
                r.block(); r.engine.noteOn (45, velocity); return r.render (0.6);
            };
            const float soft = level (key (0.4f, 30, 0)), mid = level (key (0.4f, 99, 0)), hard = level (key (1.0f, 1, 0));
            std::printf ("velocity: level %.3f at 30, %.3f at 99 (VELO .4), %.3f at 1 (VELO 1)\n", soft, mid, hard);
            CHECK (soft < mid * 0.8f && soft > mid * 0.6f && hard < mid * 0.05f, "VELO sets how much velocity scales the level");
            CHECK (bright (key (1.0f, 30, 1)) < bright (key (1.0f, 99, 1)) * 0.7f, "velocity also scales the envelope depth");
            CHECK (same (key (0.0f, 30, 1), key (0.0f, 99, 1)), "with VELO at 0 all soft velocities sound alike");
            CHECK (! same (key (0.0f, 99, 1), key (0.0f, 100, 1)), "velocity 100 and up still accents");

            auto seq = [] (float velo)
            {
                Rig r; r.values[SEQ_ON] = 1; r.values[VELO] = velo; r.values[CUTOFF] = 500; r.values[ENV_AMT] = 0.7f; r.block(); r.engine.noteOn (36, 30); return r.render (2.0);
            };
            CHECK (same (seq (0.0f), seq (1.0f)), "sequences do not change when VELO moves");

            Rig z; setup (z); z.block(); z.engine.noteOn (69, 90); z.render (0.2); z.engine.noteOn (69, 0); z.render (0.3);
            CHECK (peakOf (z.render (0.2)) < 1e-3f, "a note on with velocity 0 is a note off");

            Rig c; setup (c); c.values[POLY] = 1; c.values[VELO] = 1.0f; c.block(); c.engine.noteOn (69, 99); c.engine.noteOn (76, 25);
            const auto a = c.render (0.6);
            const double g1 = goertzel (a.l, SR / 4, 16384, 440.0), g2 = goertzel (a.l, SR / 4, 16384, 659.255);
            CHECK (g2 / g1 > 0.18 && g2 / g1 < 0.35, "chord mode: each voice has its own loudness");

            Rig b; setup (b); b.values[VELO] = 1.0f; b.block(); b.engine.noteOn (69, 30); b.engine.noteOn (81, 99); b.render (0.3); b.engine.noteOff (81);
            const float back = level (b.render (0.6));
            Rig s; setup (s); s.values[VELO] = 1.0f; s.block(); s.engine.noteOn (69, 30);
            CHECK (std::fabs (back - level (s.render (0.6))) < 0.01f, "going back to a held key returns to its velocity");
        }
    }

    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}

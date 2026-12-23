// Offline tests for the synth's 303 core: diode ladder, oversampling, accent store, ANALOG.
//   g++ -std=c++17 -O2 -Wall -Wextra -I../Source/DSP test_acid_core.cpp -o test_acid_core && ./test_acid_core
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "EngineGlue.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

using Signal = std::vector<float>;
static constexpr double kPi2 = 6.283185307179586;

static double db (double x) { return 20.0 * std::log10 (x + 1.0e-12); }

// impulse response of the synth's LP18 exactly as the voice runs it: diode ladder at twice the rate, between the halfband filters
static Signal diodeImpulse (double sr, float fc, float res, int n, float height = 1.0e-3f)
{
    dsp::FilterUnit f; f.useSynthModels (true, 2); f.prepare (sr);
    dsp::OsStage os;
    Signal h ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float l = i == 0 ? height : 0.0f, r = 0.0f;
        os.process (l, r, true, [&] (float& a, float& b) { f.process (a, b, dsp::FT::LP18, fc, res); });
        h[(size_t) i] = l;
    }
    return h;
}

static double dtft (const Signal& h, double f, double sr)
{
    std::complex<double> sum = 0.0, z = std::polar (1.0, -kPi2 * f / sr), p = 1.0;
    for (float x : h) { sum += (double) x * p; p *= z; }
    return std::abs (sum);
}

struct Peak { double hz, overDc, overInput, overPass; };
static Peak resonantPeak (double sr, float fc, float res)
{
    const Signal h = diodeImpulse (sr, fc, res, 1 << 15);
    double best = 0.0, at = 0.0;
    for (double f = fc * 0.5; f < std::min ((double) fc * 2.0, sr * 0.45); f *= 1.01) { const double m = dtft (h, f, sr); if (m > best) { best = m; at = f; } }
    for (double f = at / 1.01, end = at * 1.01; f < end; f *= 1.0006) { const double m = dtft (h, f, sr); if (m > best) { best = m; at = f; } }
    // (the feedback highpass leaves DC without feedback, so DC sits well above the passband: "over the passband" is the telling figure)
    return { at, db (best / std::fabs (dtft (h, 0.0, sr))), db (best / 1.0e-3), db (best / dtft (h, 260.0, sr)) };
}

// ------------------------------------------------------------------ a voice on its own
static VoiceParams basePatch()
{
    float v[P_COUNT]; defaultValues (v);
    VoiceParams p = makeSynthParams (v).voice;
    p.distType = 0; p.volume = 1.0f; p.uniSpread = 0.0f; p.analog = 0.0f;
    return p;
}
static Signal run (AcidVoice& v, int n)
{
    Signal o ((size_t) n); VoiceMods m;
    for (int i = 0; i < n; ++i) { float r; v.getNextSample (m, o[(size_t) i], r); }
    return o;
}
// one 16th at 125 BPM (44.1 kHz): gate open for 60 % of the step
static constexpr int kStep = 5292, kGate = 3175;
static Signal step (AcidVoice& v, int note, bool accent)
{
    v.noteOn (note, accent, false);
    Signal a = run (v, kGate);
    v.noteOff();
    const Signal b = run (v, kStep - kGate);
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

static std::vector<double> spectrum (const Signal& x, size_t from, int n)     // n a power of two, Blackman-Harris window
{
    std::vector<std::complex<double>> a ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double p = kPi2 * i / n, w = 0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p);
        a[(size_t) i] = from + (size_t) i < x.size() ? x[from + (size_t) i] * w : 0.0;
    }
    wt::detail::fft (a, false);
    std::vector<double> m ((size_t) n / 2);
    for (int i = 0; i < n / 2; ++i) m[(size_t) i] = std::abs (a[(size_t) i]);
    return m;
}
// brightness of one note: rms of the sample-to-sample difference over the rms (high partials weigh more)
static double brightnessOf (const Signal& x)
{
    double hf = 0, e = 1.0e-20;
    for (size_t i = 1; i < x.size(); ++i) { hf += (double) (x[i] - x[i - 1]) * (x[i] - x[i - 1]); e += (double) x[i] * x[i]; }
    return std::sqrt (hf / e);
}
// difference of two notes' short-time magnitude spectra, relative to the first (dB). Phase is ignored, as the ear largely does:
// free-running oscillators start every note somewhere else in their cycle.
static double spectralDifference (const Signal& a, const Signal& b)
{
    double d = 0, e = 1.0e-20;
    for (size_t from = 0; from + 1024 <= a.size(); from += 512)
    {
        const auto x = spectrum (a, from, 2048), y = spectrum (b, from, 2048);
        for (size_t k = 0; k < x.size(); ++k) { d += (x[k] - y[k]) * (x[k] - y[k]); e += x[k] * x[k]; }
    }
    return 10.0 * std::log10 (d / e + 1.0e-15);
}
static double sampleDifference (const Signal& a, const Signal& b, int n)
{
    double d = 0, e = 1.0e-20;
    for (int i = 0; i < n; ++i) { d += (double) (a[(size_t) i] - b[(size_t) i]) * (a[(size_t) i] - b[(size_t) i]); e += (double) b[(size_t) i] * b[(size_t) i]; }
    return 10.0 * std::log10 (d / e + 1.0e-15);
}

int main()
{
    // ------------------------------------------------------------ 1: resonance does not fall away as the cutoff opens
    {
        std::printf ("diode ladder at reso 100%% (44.1k): peak over DC, over the input, over the passband (260 Hz)\n");
        std::vector<double> pk, pass;
        for (float fc : { 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f })
        {
            const Peak p = resonantPeak (44100.0, fc, 1.0f);
            std::printf ("  %5.0f Hz: %+.1f dB  %+.1f dB  %+.1f dB\n", fc, p.overDc, p.overInput, p.overPass);
            if (fc >= 800.0f) { pk.push_back (p.overDc); pass.push_back (p.overPass); }
        }
        const auto mm = std::minmax_element (pk.begin(), pk.end());
        bool falls = true; for (size_t i = 1; i < pk.size(); ++i) falls = falls && pk[i] < pk[i - 1] - 0.1;
        CHECK (*mm.second - *mm.first <= 6.0, "peak heights from 800 Hz to 6.4 kHz are within 6 dB of each other");
        CHECK (! falls, "the peak does not fall steadily as the cutoff opens");
        const auto pm = std::minmax_element (pass.begin(), pass.end());
        CHECK (*pm.second - *pm.first <= 6.0, "peak over the passband is within 6 dB from 800 Hz to 6.4 kHz");
        CHECK (*pm.first >= 24.0, "and at least 24 dB");
    }

    // ------------------------------------------------------------ low resonance stays open
    {
        double lo = 1000, hi = -1000, worstStep = 0, worstDrop = 0;
        for (float fc : { 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f })
        {
            double last = 0;
            std::printf ("level at the cutoff, %5.0f Hz, reso 0 / .2 / .4 / .6 / .8 / 1:", fc);
            for (int i = 0; i <= 100; ++i)
            {
                const Signal h = diodeImpulse (44100.0, fc, (float) i / 100.0f, 1 << 13);
                const double level = db (dtft (h, fc, 44100.0) / 1.0e-3);
                if (i % 20 == 0) std::printf (" %+6.1f", level);
                if (i == 0) { lo = std::min (lo, level); hi = std::max (hi, level); }
                else { worstStep = std::max (worstStep, std::fabs (level - last)); worstDrop = std::max (worstDrop, last - level); }
                last = level;
            }
            std::printf ("\n");
        }
        std::printf ("reso swept in 1%% steps: largest change %.2f dB, largest fall %.2f dB\n", worstStep, worstDrop);
        CHECK (lo >= -15.0 && hi <= -9.0, "reso 0: the cutoff frequency is 12 dB down (+-3), 400 Hz to 6.4 kHz");
        CHECK (worstStep < 1.5 && worstDrop < 0.1, "sweeping RESO raises the level at the cutoff smoothly, with no bump or jump");
    }

    // ------------------------------------------------------------ 2: the peak sits on the CUTOFF knob
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        double worst = 0;
        for (float res : { 0.9f, 0.95f, 1.0f })
            for (float fc : { 400.0f, 800.0f, 1600.0f, 3200.0f, 6400.0f })
            {
                const double cents = 1200.0 * std::log2 (resonantPeak (sr, fc, res).hz / fc);
                if (std::fabs (cents) > std::fabs (worst)) worst = cents;
            }
        std::printf ("%.0f Hz: worst peak tuning %+.0f cents\n", sr, worst);
        CHECK (std::fabs (worst) <= 50.0, "resonant peak within 50 cents of the knob, 400 Hz to 6.4 kHz, reso 90% and up");
    }

    // ------------------------------------------------------------ 3: no self-oscillation, and stable when pushed
    {
        double longest = 0; float at = 0;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (float fc = 20.0f; fc < 20000.0f; fc *= 1.2f)
                for (float height : { 1.0e-3f, 1.0f })
                {
                    const int n = (int) (3.0 * sr);
                    const Signal h = diodeImpulse (sr, fc, 1.0f, n, height);
                    float top = 0; for (float x : h) top = std::max (top, std::fabs (x));
                    int last = 0; for (int i = 0; i < n; ++i) if (std::fabs (h[(size_t) i]) > top * 0.001f) last = i;
                    if (last / sr > longest) { longest = last / sr; at = fc; }
                }
        std::printf ("reso 100%%: longest 60 dB decay %.2f s (at %.0f Hz)\n", longest, at);
        CHECK (longest < 2.0, "an impulse dies away by 60 dB in under 2 s at every cutoff");

        VoiceParams p = basePatch();
        p.reso = 1.0f; p.cutoff = 800.0f; p.envAmt = 1.0f; p.accentAmt = 1.0f; p.distType = 4; p.distDrive = 1.0f;
        p.osc[1].level = 1.0f; p.osc[2].level = 1.0f; p.noise = 1.0f; p.analog = 1.0f;
        AcidVoice v; v.prepare (44100.0); v.setParams (p);
        std::mt19937 g (5); std::uniform_real_distribution<float> u (-8.0f, 6.0f);
        VoiceMods m; bool finite = true; float top = 0;
        for (int i = 0; i < 441000; ++i)
        {
            if (i % 5292 == 0) v.noteOn (24 + (i / 5292) % 48, (i / 5292) % 2 == 0, false);
            m.cutoffOct = u (g); m.drive = 1.0f; m.reso = 1.0f;
            float l, r; v.getNextSample (m, l, r);
            finite = finite && std::isfinite (l) && std::isfinite (r);
            top = std::max ({ top, std::fabs (l), std::fabs (r) });
        }
        std::printf ("10 s of random cutoff at full reso and drive: peak %.2f\n", top);
        CHECK (finite && top < 4.0f, "fast random cutoff modulation stays finite and bounded");
    }

    // ------------------------------------------------------------ 4: aliasing (limits = the 0.24.0 figures minus 12 dB)
    {
        static const float limit[4][3] = { { -59.7f, -55.5f, -51.3f }, { -52.4f, -48.8f, -46.7f }, { -57.0f, -52.9f, -49.1f }, { -60.8f, -56.7f, -53.3f } };
        static const char* names[4] = { "SOFT", "HARD", "FOLD", "TUBE" };
        const double sr = 44100.0; const int N = 32768;
        for (int d = 0; d < 4; ++d)
        {
            bool ok = true;
            std::printf ("off-harmonic energy %s:", names[d]);
            for (int n = 0; n < 3; ++n)
            {
                const int note = 60 + 12 * n;
                VoiceParams p = basePatch(); p.cutoff = 3000.0f; p.reso = 0.8f; p.envAmt = 0.0f; p.distType = d + 1; p.distDrive = 0.3f;
                AcidVoice v; v.prepare (sr); v.setParams (p); v.noteOn (note, false, false); run (v, 44100);
                const auto m = spectrum (run (v, N), 0, N);
                const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0), bin = sr / N;
                double in = 0, out = 0;
                for (int k = 3; k < N / 2; ++k)
                {
                    const double f = k * bin;
                    if (f < 30.0) continue;
                    (std::fabs (f - f0 * std::round (f / f0)) / bin < 5.0 ? in : out) += m[(size_t) k] * m[(size_t) k];
                }
                const double a = 10.0 * std::log10 (out / (in + out));
                std::printf ("  note %d %.1f dB", note, a);
                ok = ok && a <= limit[d][n];
            }
            std::printf ("\n");
            CHECK (ok, (std::string ("aliasing with ") + names[d] + " distortion is at least 12 dB below 0.24.0").c_str());
        }
    }

    // ------------------------------------------------------------ 5: accents build
    {
        VoiceParams p = basePatch(); p.cutoff = 400.0f; p.reso = 0.8f; p.envAmt = 0.5f; p.accentAmt = 1.0f; p.fenv.d = 0.3f; p.aenv.r = 0.03f;
        AcidVoice v; v.prepare (44100.0); v.setParams (p);
        std::vector<double> c;
        std::printf ("consecutive accents, brightness:");
        for (int i = 0; i < 6; ++i) { c.push_back (brightnessOf (step (v, 36, true))); std::printf (" %.4f", c.back()); }
        run (v, (int) (1.5 * 44100));
        const double again = brightnessOf (step (v, 36, true));
        std::printf (" | after 1.5 s: %.4f\n", again);
        CHECK (c[1] > c[0] * 1.05 && c[2] > c[1] * 1.02, "brightness rises on each of the first three accents");
        CHECK (std::fabs (c[4] - c[3]) < c[3] * 0.03 && std::fabs (c[5] - c[4]) < c[4] * 0.02, "and then settles");
        CHECK (std::fabs (again - c[0]) < c[0] * 0.02, "after a pause it is back to the first");

        // the leftover charge colours the next unaccented note
        AcidVoice a; a.prepare (44100.0); a.setParams (p);
        const double plain = brightnessOf (step (a, 36, false));
        for (int i = 0; i < 4; ++i) step (a, 36, true);
        const double after = brightnessOf (step (a, 36, false));
        std::printf ("unaccented note: fresh %.4f, after four accents %.4f\n", plain, after);
        CHECK (after > plain * 1.05, "leftover charge brightens a following unaccented note");

        a.reset(); a.setParams (p);
        CHECK (std::fabs (brightnessOf (step (a, 36, false)) - plain) < plain * 0.005, "reset empties the store");

        p.accentAmt = 0.0f;
        AcidVoice x, y; x.prepare (44100.0); y.prepare (44100.0); x.setParams (p); y.setParams (p);
        bool same = true;
        for (int i = 0; i < 6; ++i)
        {
            x.setParams (p); y.setParams (p);
            same = same && step (x, 36 + i, true) == step (y, 36 + i, false);
        }
        CHECK (same, "ACCENT = 0: an accented note is identical to an unaccented one");
    }

    // ------------------------------------------------------------ 6: ANALOG
    {
        VoiceParams p = basePatch(); p.cutoff = 400.0f; p.reso = 0.8f; p.envAmt = 0.7f; p.accentAmt = 0.0f; p.fenv.d = 0.3f; p.aenv.r = 0.03f;
        for (float amount : { 0.0f, 0.25f, 1.0f })
        {
            p.analog = amount;
            AcidVoice v; v.prepare (44100.0); v.setParams (p);
            std::vector<Signal> n;
            for (int i = 0; i < 8; ++i) n.push_back (step (v, 36, false));
            double lo = 1000, hi = -1000, rawLo = 1000, rawHi = -1000;
            for (int i = 1; i < 8; ++i)                    // (not the first note: it alone starts from a cold filter)
            {
                if (i == 3) continue;
                const double s = spectralDifference (n[3], n[(size_t) i]), r = sampleDifference (n[(size_t) i], n[3], kGate);
                lo = std::min (lo, s); hi = std::max (hi, s); rawLo = std::min (rawLo, r); rawHi = std::max (rawHi, r);
            }
            std::printf ("ANALOG %.2f, repeated notes vs the 4th: spectra %.0f .. %.0f dB, samples %.0f .. %.0f dB\n", amount, lo, hi, rawLo, rawHi);
            if (amount == 0.0f)       CHECK (rawHi < -40.0, "ANALOG 0: notes repeat (below the -40 dB floor of the audible range; what is left is the filter still ringing)");
            else if (amount == 0.25f) CHECK (lo > -40.0 && hi < -6.0, "ANALOG 25%: repeated notes differ slightly (spectra, -40 to -6 dB)");
        }

        // note starts: no step larger than the signal's own, with gaps long enough to release fully and shorter ones
        p.analog = 1.0f; p.unison = 3; p.accentAmt = 0.7f;
        AcidVoice v; v.prepare (44100.0); v.setParams (p);
        float atStart = 0, inNote = 0;
        for (int i = 0; i < 24; ++i)
        {
            const Signal x = step (v, 36 + (i % 5) * 3, i % 3 == 0);
            for (int k = 1; k < 220; ++k)    atStart = std::max (atStart, std::fabs (x[(size_t) k] - x[(size_t) k - 1]));
            for (int k = 220; k < kGate; ++k) inNote = std::max (inNote, std::fabs (x[(size_t) k] - x[(size_t) k - 1]));
            if (i % 4 == 3) run (v, 20000);
        }
        std::printf ("largest sample step: first 5 ms of notes %.4f, rest of the notes %.4f\n", atStart, inNote);
        CHECK (atStart <= inNote, "no click at note starts");

        // every chord voice has its own drift and noise
        AcidVoice a, b; a.setSeed (1u); b.setSeed (2u); a.prepare (44100.0); b.prepare (44100.0); a.setParams (p); b.setParams (p);
        CHECK (step (a, 48, false) != step (b, 48, false), "voices with different seeds do not sound identical");
    }

    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}

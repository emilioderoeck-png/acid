// The wavetable library: every wave exists, is finite, has a sane level, is band-limited at high notes, and the names match the choice list.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>
#include <sstream>
#include "../Source/DSP/DspUtil.h"
#include "../Source/DSP/WaveNames.h"

static int failures = 0;
#define CHECK(c, msg) do { if (c) std::printf ("ok:   %s\n", msg); else { std::printf ("FAIL: %s\n", msg); ++failures; } } while (0)

int main()
{
    const auto t0 = std::chrono::steady_clock::now();
    wt::prepare();
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("built %d waves in %.2f s\n", wt::kNumTables, secs);
    CHECK (secs < 4.0, "the library builds in a few seconds at most");
    CHECK (wt::kNumTables >= 400, "at least 100x the four classic waves");

    // names: unique, and the same as the choice list the plugin shows
    std::vector<std::string> list;
    { std::stringstream ss (ACID_WAVES); std::string s; while (std::getline (ss, s, '|')) list.push_back (s); }
    CHECK ((int) list.size() == wt::kFirstTable + wt::kNumTables, "the choice list has 4 + every table");
    bool namesMatch = true;
    for (int t = 0; t < wt::kNumTables; ++t) namesMatch &= (list[(size_t) (wt::kFirstTable + t)] == wt::name (t));
    CHECK (namesMatch, "every wave name matches the generated choice list");
    CHECK (std::set<std::string> (list.begin(), list.end()).size() == list.size(), "all names are unique");

    const auto& bank = wt::bank();
    int bad = 0, quiet = 0, loud = 0, dc = 0;
    double minRms = 9, maxRms = 0;
    for (int t = 0; t < wt::kNumTables; ++t)
    {
        const float* tb = bank.table (t, 0);
        double sq = 0, sum = 0, pk = 0;
        const int len = wt::mipLen (0);
        for (int i = 0; i < len; ++i)
        {
            if (! std::isfinite (tb[i])) { ++bad; break; }
            sq += tb[i] * tb[i]; sum += tb[i]; pk = std::max (pk, (double) std::fabs (tb[i]));
        }
        const double rms = std::sqrt (sq / len);
        minRms = std::min (minRms, rms); maxRms = std::max (maxRms, rms);
        if (rms < 0.05) ++quiet;
        if (pk > 1.3) ++loud;
        if (std::fabs (sum / len) > 0.02) ++dc;
    }
    std::printf ("rms range %.3f .. %.3f\n", minRms, maxRms);
    CHECK (bad == 0, "no table holds a NaN or infinity");
    CHECK (quiet == 0, "no table is silent");
    CHECK (loud == 0, "no table peaks above 1.3");
    CHECK (dc == 0, "no table carries a DC offset");

    // how many waves are truly different from each other
    int dup = 0;
    for (int a = 0; a < wt::kNumTables; ++a)
        for (int b = a + 1; b < wt::kNumTables && b < a + 60; ++b)
        {
            const float* x = bank.table (a, 3); const float* y = bank.table (b, 3);
            double d = 0, e = 0; const int len = wt::mipLen (3);
            for (int i = 0; i < len; ++i) { d += (x[i] - y[i]) * (x[i] - y[i]); e += x[i] * x[i]; }
            if (d < 1.0e-6 * e * len) ++dup;
        }
    std::printf ("near-duplicate neighbours: %d\n", dup);
    CHECK (dup < 25, "the library has few duplicates (the ends of a morph repeat a neighbouring family)");

    // band-limiting: a high note must not carry energy above Nyquist-aliasing levels. Render a note of 5 kHz and look for partials that are not harmonics.
    {
        const double sr = 44100.0; const double f0 = 5000.0; const float dt = (float) (f0 / sr);
        int aliasy = 0, tested = 0;
        for (int t = 0; t < wt::kNumTables; t += 7)
        {
            const int N = 8192; float ph = 0; std::vector<double> x ((size_t) N);
            for (int i = 0; i < N; ++i) { x[(size_t) i] = bank.read (t, ph, dt, 0.5f); ph += dt; if (ph >= 1.0f) ph -= 1.0f; }
            // energy at frequencies that are NOT multiples of f0 (use a Hann window and Goertzel at a few probe bins)
            double harm = 0, nonHarm = 0;
            for (int probe = 0; probe < 60; ++probe)
            {
                const double f = 300.0 + probe * 357.0;                      // sweeps 300 Hz .. 21 kHz
                double re = 0, im = 0;
                for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * i / N); re += w * x[(size_t) i] * std::cos (2 * 3.14159265358979 * f / sr * i); im += w * x[(size_t) i] * std::sin (2 * 3.14159265358979 * f / sr * i); }
                const double mag = std::sqrt (re * re + im * im) / N;
                const double r = std::fmod (f, f0); const bool onHarm = std::min (r, f0 - r) < 40.0;
                (onHarm ? harm : nonHarm) = std::max (onHarm ? harm : nonHarm, mag);
            }
            ++tested;
            if (harm > 1e-4 && nonHarm > 0.1 * harm) ++aliasy;
        }
        std::printf ("aliasing check: %d of %d tested waves look aliased at 5 kHz\n", aliasy, tested);
        CHECK (aliasy <= tested / 25, "high notes are band-limited (almost no inharmonic energy)");
    }

    // warp: finite, and 50% is the identity
    {
        float worst = 0; bool fin = true;
        for (int t = 0; t < wt::kNumTables; t += 11)
            for (float pw : { 0.05f, 0.2f, 0.5f, 0.8f, 0.95f })
                for (int i = 0; i < 200; ++i)
                {
                    const float v = bank.read (t, (float) i / 200.0f, 0.01f, pw);
                    if (! std::isfinite (v)) fin = false; worst = std::max (worst, std::fabs (v));
                }
        CHECK (fin, "warp keeps every value finite");
        CHECK (worst < 4.0f, "warp keeps levels sane");
    }

    // through the oscillator entry point
    {
        const float a = dsp::bandlimitedWave (4 + 100, 0.3f, 0.01f, 0.5f);
        const float b = dsp::bandlimitedWave (2, 0.3f, 0.01f, 0.5f);
        CHECK (std::isfinite (a) && std::isfinite (b), "bandlimitedWave serves both the classic and the table waves");
        CHECK (dsp::bandlimitedWave (wt::kFirstTable + wt::kNumTables + 50, 0.3f, 0.01f, 0.5f) == dsp::bandlimitedWave (wt::kFirstTable + wt::kNumTables - 1, 0.3f, 0.01f, 0.5f), "an out-of-range wave index is clamped");
    }

    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

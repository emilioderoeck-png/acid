// The last-resort guard: whatever puts a non-finite value into the delay, an effect or a voice, the sound must come back.
//   c++ -std=c++17 -O2 -I../Source/DSP test_recovery.cpp -o t && ./t
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include "EngineGlue.h"

static int fails = 0;
static void check (bool ok, const char* what) { if (! ok) { std::printf ("FAIL %s\n", what); ++fails; } }

int main()
{
    const float bad[] = { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() };
    auto tone = [] (int i) { return 0.4f * std::sin (0.03f * (float) i); };

    // ---- the delay, at full feedback
    for (float x : bad)
    {
        dsp::PingPongDelay d; d.prepare (44100.0, 4.0); d.setParams (500.0f, 0.97f, 8000.0f, 1.0f);
        bool finite = true; float peak = 0.0f;
        for (int i = 0; i < 44100; ++i)
        {
            float l = i == 1000 ? x : tone (i), r = l;
            d.process (l, r);
            if (i > 3000) { finite &= std::isfinite (l) && std::isfinite (r); peak = std::max (peak, std::fabs (l)); }
        }
        check (finite && peak > 0.1f && peak < 100.0f, "delay");
    }

    // ---- every effect in the rack, with a bad input sample
    int effects = 0;
    for (int type = 1; type < dsp::fx::COUNT; ++type)
        for (float x : bad)
        {
            auto rack = std::make_unique<dsp::fx::Rack>(); rack->prepare (44100.0);
            FxSlotParams p[kNumFxSlots] {};
            p[0] = { type, 1.0f, 0.3f, 0.6f, 0.7f };
            dsp::fx::Ctx c; c.qps = 2.0;
            bool finite = true; float peak = 0.0f;
            for (int i = 0; i < 4 * 44100; ++i)
            {
                c.ppq = i * c.qps / 44100.0;
                float l = i == 20000 ? x : tone (i), r = l;
                rack->process (l, r, p, c);
                if (i > 3 * 44100) { finite &= std::isfinite (l) && std::isfinite (r); peak = std::max (peak, std::fabs (l)); }
            }
            if (! (finite && peak > 1.0e-3f && peak < 30.0f)) { std::printf ("   effect %d after %s: finite %d peak %g\n", type, std::isnan (x) ? "NaN" : "inf", (int) finite, (double) peak); ++fails; }
            ++effects;
        }

    // ---- the engine: a broken setting for a moment, then a good one: the next note sounds
    for (int idx : { (int) CUTOFF, (int) RESO, (int) D_DRIVE })
        for (float x : bad)
        {
            float v[P_COUNT]; defaultValues (v); v[SEQ_ON] = 0.0f; v[D_TYPE] = 1.0f; v[D_MIX] = 1.0f; v[DLY_MIX] = 0.3f;
            auto pat = std::make_unique<AtomicPattern>(); pat->assignAll (defaultPattern());
            auto e = std::make_unique<AcidEngine>(); wt::prepare(); e->prepare (44100.0, pat.get());
            AcidEngine::Transport t;
            bool finite = true;
            auto run = [&] (int blocks) { float peak = 0; for (int b = 0; b < blocks; ++b) { e->beginBlock (buildSynthParams (v, v, 0, v), makeSeqParams (v), makeGenSettings (v), t);
                                          for (int i = 0; i < 256; ++i) { float l, r; e->renderSample (l, r); finite &= std::isfinite (l) && std::isfinite (r); peak = std::max (peak, std::fabs (l)); } } return peak; };
            run (1); e->noteOn (40, 100); run (20);
            const float good = v[idx]; v[idx] = x; run (4); v[idx] = good;
            e->noteOff (40); run (20); e->noteOn (43, 100);
            const float after = run (40);
            if (! (finite && after > 0.02f && after < 4.0f)) { std::printf ("   setting %d: finite %d peak after %g\n", idx, (int) finite, (double) after); ++fails; }
        }

    std::printf (fails == 0 ? "All recovery tests passed (%d effect cases).\n" : "%d effect cases, FAILURES above\n", effects);
    return fails == 0 ? 0 : 1;
}

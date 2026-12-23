#pragma once
#include "Wavetables.h"
// Sound randomiser: new, musically sensible patch values. No JUCE dependency.

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <random>
#include <vector>
#include "ParamSpec.h"

// amount 0..1: 1 = a completely new sound, lower values drift the current sound part-way
// towards a random one. Volume, tuning, glide and accent amount are never touched.
inline void randomizePatch (std::mt19937& rng, float* values, float amount)
{
    auto uni = [&] (float a, float b) { return std::uniform_real_distribution<float> (a, b) (rng); };
    auto chance = [&] (float p) { return uni (0.0f, 1.0f) < p; };
    auto logUni = [&] (float a, float b) { return std::exp (uni (std::log (a), std::log (b))); };
    auto pick = [&] (std::initializer_list<float> w) -> int
    {
        float sum = 0.0f;
        for (float x : w) sum += x;
        float r = uni (0.0f, sum);
        int i = 0;
        for (float x : w) { if (r < x) return i; r -= x; ++i; }
        return (int) w.size() - 1;
    };
    auto interval = [&]() -> float
    {
        static const float v[] = { -7, -5, -3, 3, 5, 7, 12 };
        return v[pick ({ 1, 1, 1, 2, 2, 2, 2 })];
    };

    float n[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) n[i] = values[i];

    // ---- oscillators: osc 1 is always audible, 2 and 3 join in some of the time
    n[O1_WAVE] = (float) pick ({ 12, 12, 45, 31 });
    if (chance (0.25f)) n[O1_WAVE] = (float) (wt::kFirstTable + std::min (wt::kNumTables - 1, (int) uni (0.0f, (float) wt::kNumTables)));   // sometimes a wave from the library
    n[O1_LEVEL] = uni (0.65f, 1.0f);
    n[O1_OCT] = (float) (pick ({ 1, 6, 1 }) - 1);
    n[O1_SEMI] = 0.0f; n[O1_FINE] = 0.0f; n[O1_PW] = uni (0.25f, 0.75f);

    const bool o2 = chance (0.6f);
    n[O2_WAVE] = (float) pick ({ 12, 12, 45, 31 });
    if (chance (0.4f)) n[O2_WAVE] = (float) (wt::kFirstTable + std::min (wt::kNumTables - 1, (int) uni (0.0f, (float) wt::kNumTables)));   // sometimes a wave from the library
    n[O2_LEVEL] = o2 ? uni (0.3f, 0.9f) : 0.0f;
    n[O2_OCT] = (float) (pick ({ 2, 4, 2 }) - 1);
    n[O2_SEMI] = chance (0.3f) ? interval() : 0.0f;
    n[O2_FINE] = uni (-25.0f, 25.0f);
    n[O2_PW] = uni (0.2f, 0.8f);

    const bool o3 = chance (0.35f);
    n[O3_WAVE] = (float) pick ({ 12, 12, 45, 31 });
    if (chance (0.4f)) n[O3_WAVE] = (float) (wt::kFirstTable + std::min (wt::kNumTables - 1, (int) uni (0.0f, (float) wt::kNumTables)));   // sometimes a wave from the library
    n[O3_LEVEL] = o3 ? uni (0.25f, 0.8f) : 0.0f;
    n[O3_OCT] = (float) (pick ({ 2, 3, 2 }) - 2);
    n[O3_SEMI] = chance (0.2f) ? interval() : 0.0f;
    n[O3_FINE] = uni (-20.0f, 20.0f);
    n[O3_PW] = uni (0.2f, 0.8f);

    n[NOISE] = chance (0.15f) ? uni (0.05f, 0.3f) : 0.0f;
    n[FM21] = chance (0.35f) ? uni (0.05f, 0.7f) : 0.0f;
    n[FM32] = chance (0.2f) ? uni (0.05f, 0.5f) : 0.0f;
    n[FM_ENV] = chance (0.5f) ? uni (0.3f, 1.0f) : 0.0f;

    const bool uni_ = chance (0.4f);
    n[UNISON] = uni_ ? (float) (2 + pick ({ 4, 3, 2, 1 })) : 1.0f;
    n[UNI_DETUNE] = uni (0.1f, 0.5f);
    n[UNI_SPREAD] = uni (0.3f, 0.9f);

    n[ANALOG] = uni (0.1f, 0.6f);

    n[PENV_AMT] = chance (0.2f) ? uni (-12.0f, 24.0f) : 0.0f;
    n[PENV_TIME] = logUni (0.02f, 0.3f);

    // ---- filter and envelopes
    // the 303 ladder family most of the time, the rest of the filter library now and then
    static const int kOtherFilters[] = { 4, 5, 6, 8, 9, 10, 12, 13, 14, 17, 18, 19, 20, 21, 22, 24, 25, 27 };
    n[F_TYPE] = chance (0.75f) ? (float) pick ({ 40, 40, 10, 10 }) : (float) kOtherFilters[(int) uni (0.0f, 17.99f)];
    n[CUTOFF] = logUni (250.0f, 6000.0f);
    n[RESO] = uni (0.05f, 0.85f);
    n[ENV_AMT] = chance (0.8f) ? uni (0.2f, 1.0f) : uni (-0.6f, 0.2f);
    n[KEY_TRACK] = chance (0.4f) ? uni (0.2f, 0.7f) : 0.0f;

    // second filter: off most of the time, otherwise a colouring stage
    static const int kColourFilters[] = { 12, 13, 14, 18, 19, 20, 21, 22, 23, 25, 26, 4, 9 };
    const bool useF2 = chance (0.4f);
    n[F2_TYPE] = (float) kColourFilters[(int) uni (0.0f, 12.99f)];
    n[F2_CUTOFF] = logUni (250.0f, 5000.0f);
    n[F2_RESO] = uni (0.2f, 0.8f);
    n[F2_ENV] = chance (0.5f) ? uni (-0.5f, 0.8f) : 0.0f;
    n[F2_MIX] = useF2 ? uni (0.3f, 0.9f) : 0.0f;
    n[F2_ROUTE] = chance (0.3f) ? 1.0f : 0.0f;

    n[FE_A] = chance (0.75f) ? 0.0005f : logUni (0.01f, 0.5f);
    n[FE_D] = logUni (0.08f, 1.5f);
    n[FE_S] = chance (0.7f) ? uni (0.0f, 0.2f) : uni (0.2f, 0.7f);
    n[FE_R] = logUni (0.05f, 0.8f);

    n[AE_A] = chance (0.8f) ? 0.002f : logUni (0.01f, 0.4f);
    n[AE_D] = logUni (0.15f, 1.5f);
    n[AE_S] = chance (0.65f) ? uni (0.6f, 1.0f) : uni (0.0f, 0.3f);    // sometimes a plucky, decaying sound
    n[AE_R] = logUni (0.02f, 0.6f);

    // ---- LFOs
    for (int i = 0; i < 2; ++i)
    {
        const int base = i == 0 ? (int) L1_SHAPE : (int) L2_SHAPE;
        const bool on = chance (i == 0 ? 0.65f : 0.35f);
        const int dest = on ? 1 + pick ({ 6, 2, 1, 1, 2, 2, 1 }) : 0;
        n[base + (L1_SHAPE - L1_SHAPE)] = (float) pick ({ 30, 20, 15, 20, 15 });
        n[base + (L1_RATE - L1_SHAPE)]  = logUni (0.15f, 10.0f);
        n[base + (L1_SYNC - L1_SHAPE)]  = chance (0.5f) ? 1.0f : 0.0f;
        n[base + (L1_DIV - L1_SHAPE)]   = (float) pick ({ 1, 2, 3, 4, 4, 3, 1, 1 });
        n[base + (L1_DEST - L1_SHAPE)]  = (float) dest;
        n[base + (L1_DEPTH - L1_SHAPE)] = dest == 2 ? uni (0.03f, 0.15f) : uni (0.15f, 0.7f);   // pitch: gentle vibrato range
    }

    // ---- effects
    n[D_TYPE] = (float) pick ({ 20, 30, 10, 15, 15, 10 });
    n[D_DRIVE] = (int) n[D_TYPE] == 5 ? uni (0.1f, 0.5f) : uni (0.1f, 0.7f);
    n[D_MIX] = uni (0.5f, 1.0f);
    n[DLY_MIX] = chance (0.4f) ? uni (0.1f, 0.4f) : 0.0f;
    n[DLY_TIME] = (float) pick ({ 1, 3, 4, 2, 2, 1 });
    n[DLY_FB] = uni (0.2f, 0.6f);
    n[DLY_TONE] = uni (0.3f, 0.9f);

    // ---- effects rack: slots 1 and 2 only (3 and 4 are left alone), sensible choices and gentle settings
    {
        // CHORUS FLANGER PHASER AUTOPAN REVERB BITCRUSH COMPRESS TAPE DUB ECHO WAVESHAPE LO-FI COMB WIDENER
        static const int kSlot1[] = { 1, 2, 3, 5, 6, 7, 8, 16, 17, 19, 20, 22, 13 };
        static const int kSlot2[] = { 6, 17, 1, 16, 13, 6, 17 };
        const bool a = chance (0.45f), b = a && chance (0.4f);
        const int t1 = a ? kSlot1[(int) uni (0.0f, 12.99f)] : 0;
        const int t2 = b ? kSlot2[(int) uni (0.0f, 6.99f)] : 0;
        const int t[2] = { t1, t2 };
        for (int k = 0; k < 2; ++k)
        {
            const int base = FX1_TYPE + k * kFxStride;
            n[base] = (float) t[k];
            if (t[k] == 0) continue;
            const bool wet = t[k] == 6 || t[k] == 17;                 // reverb, dub echo: keep them as a background
            n[base + 1] = wet ? uni (0.12f, 0.35f) : uni (0.25f, 0.7f);
            n[base + 2] = uni (0.2f, 0.8f);
            n[base + 3] = uni (0.25f, 0.7f);
            n[base + 4] = uni (0.2f, 0.8f);
            if (t[k] == 7) { n[base + 2] = uni (0.35f, 0.8f); n[base + 3] = uni (0.0f, 0.3f); }   // bitcrusher: not destroyed
        }
    }

    // ---- blend into the current values
    for (int i = 0; i < kSoundEnd; ++i)
    {
        if (i == TUNING || i == GLIDE || i == VOLUME || i == ACCENT) continue;

        if (kSpecs[i].type == PType::Float) values[i] += (n[i] - values[i]) * amount;
        else if (chance (amount))           values[i] = n[i];
    }
}

#pragma once
// Modulation matrix + macro knobs. No JUCE dependency.
//
// Each of the 8 slots reads one SOURCE knob and moves one DESTINATION knob:
//   source  = OFF | MACRO 1-4 | any mappable knob (its current position, 0..1)
//   dest    = OFF | any mappable knob
//   amount  = -100% .. +100% of the destination's full travel
// The destination moves in its own knob travel (so a cutoff knob moves evenly by ear, like turning it by hand).
// Sources are read before any slot is applied, so knobs can drive each other without feedback loops.

#include <algorithm>
#include <cmath>
#include "ParamSpec.h"

inline float paramToNorm (int idx, float v)
{
    const auto& s = kSpecs[idx];
    const float range = s.max - s.min;
    if (range <= 0.0f) return 0.0f;
    const float prop = std::clamp ((v - s.min) / range, 0.0f, 1.0f);
    return s.skew == 1.0f ? prop : std::pow (prop, s.skew);   // same convention as juce::NormalisableRange
}

inline float normToParam (int idx, float n)
{
    const auto& s = kSpecs[idx];
    n = std::clamp (n, 0.0f, 1.0f);
    const float prop = s.skew == 1.0f ? n : std::pow (n, 1.0f / s.skew);
    return s.min + (s.max - s.min) * prop;
}

// value of a matrix source (0..1); src: 0 = off, 1..4 = macros, 5.. = mappable knobs
inline float matrixSourceValue (const float* v, int src)
{
    if (src <= 0) return 0.0f;
    if (src <= kNumMacros) return std::clamp (v[MACRO1 + src - 1], 0.0f, 1.0f);
    const int k = src - 1 - kNumMacros;
    return k < kMappableCount ? paramToNorm (kMappable[k], v[kMappable[k]]) : 0.0f;
}

// in: values after morph. out: the same values with the matrix applied (may alias in).
inline void applyMatrix (const float* in, float* out)
{
    float snapshot[P_COUNT];
    for (int i = 0; i < P_COUNT; ++i) snapshot[i] = in[i];
    if (out != in)
        for (int i = 0; i < P_COUNT; ++i) out[i] = in[i];

    float offset[P_COUNT] = {};   // accumulated per destination in knob travel
    bool touched[P_COUNT] = {};

    for (int m = 0; m < kNumMatrixSlots; ++m)
    {
        const int base = MX1_SRC + m * 3;
        const int src = (int) std::lround (snapshot[base]);
        const int dst = (int) std::lround (snapshot[base + 1]);
        const float amt = snapshot[base + 2];
        if (src <= 0 || dst <= 0 || dst > kMappableCount || amt == 0.0f) continue;
#if ! ACID_HEARTBREAK
        if (src >= kFirstLiveSrc) continue;                       // live sources are the engine's job
#endif

        const int target = kMappable[dst - 1];
        offset[target] += amt * matrixSourceValue (snapshot, src);
        touched[target] = true;
    }

    for (int i = 0; i < P_COUNT; ++i)
        if (touched[i])
            out[i] = normToParam (i, paramToNorm (i, snapshot[i]) + offset[i]);
}

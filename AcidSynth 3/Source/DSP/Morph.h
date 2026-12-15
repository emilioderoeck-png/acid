#pragma once
// MORPH: blends two sound scenes (A and B) into one set of values. No JUCE dependency.

#include <algorithm>
#include <cmath>
#include "ParamSpec.h"

// out[i] = a[i] for everything that is not part of the sound (sequencer, generator, ...).
// Continuous parameters blend smoothly (geometrically for positive log-skewed ones such as
// cutoff and times, so the sweep is musically even); switches, menus and steps flip at the midpoint.
inline void morphValues (const float* a, const float* b, float t, float* out)
{
    t = std::clamp (t, 0.0f, 1.0f);
    const bool exactA = t <= 0.0f, exactB = t >= 1.0f;    // the ends are exactly scene A / scene B

    for (int i = 0; i < P_COUNT; ++i)
    {
        out[i] = a[i];
        if (i >= kSoundEnd || exactA) continue;
        if (exactB) { out[i] = b[i]; continue; }

        const auto& s = kSpecs[i];
        if (s.type == PType::Float)
        {
            if (s.min > 0.0f && s.skew < 1.0f && a[i] > 0.0f && b[i] > 0.0f)
                out[i] = std::exp (std::log (a[i]) + (std::log (b[i]) - std::log (a[i])) * t);
            else
                out[i] = a[i] + (b[i] - a[i]) * t;
        }
        else
        {
            out[i] = t < 0.5f ? a[i] : b[i];
        }
    }
}

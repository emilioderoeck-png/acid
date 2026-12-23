#pragma once
// Turns the flat array of real-unit parameter values into the engine's settings structs.
// Shared by the plugin and the offline tests. No JUCE dependency.

#include "AcidEngine.h"
#include "MacroMatrix.h"
#include "Morph.h"
#include "ParamSpec.h"
#include "SynthParams.h"

inline AcidEngine::SeqParams makeSeqParams (const float* v)
{
    AcidEngine::SeqParams s;
    s.on        = v[SEQ_ON] > 0.5f;
    s.latch     = v[SEQ_LATCH] > 0.5f;
    s.retrigger = v[SEQ_RETRIG] > 0.5f;
    s.length    = (int) std::lround (v[SEQ_LENGTH]);
    s.bars      = 1 << std::clamp ((int) std::lround (v[SEQ_BARS]), 0, 3);
    s.stepLenQ  = seqRateQuarters ((int) std::lround (v[SEQ_RATE]));
    s.swing     = (double) v[SEQ_SWING] * 0.5;
    s.gateLen   = (double) v[SEQ_GATE];
    s.evolve    = v[SEQ_EVOLVE];
    s.shift     = (int) std::lround (v[SEQ_SHIFT]);
    s.poly      = v[POLY] > 0.5f;
    return s;
}

inline GenSettings makeGenSettings (const float* v)
{
    GenSettings g;
    g.density    = v[GEN_DENSITY];
    g.accentProb = v[GEN_ACCENT];
    g.slideProb  = v[GEN_SLIDE];
    g.lockProb   = v[GEN_LOCKS];
    g.scale      = (int) std::lround (v[GEN_SCALE]);
    g.octaves    = 1 + (int) std::lround (v[GEN_RANGE]);
    g.length     = (int) std::lround (v[SEQ_LENGTH]);
    g.euclid     = (int) std::lround (v[GEN_MODE]) == 1;
    g.hits       = (int) std::lround (v[GEN_HITS]);
    g.rotate     = (int) std::lround (v[GEN_ROT]);
    return g;
}

// Gathers the matrix slots that listen to live sources. `knobs` are the values the matrix reads, `values` its result.
inline void collectLive (const float* knobs, const float* values, LiveMod& live)
{
    for (int m = 0; m < kNumMatrixSlots; ++m)
    {
        const int b = MX1_SRC + m * 3;
        const int src = (int) std::lround (knobs[b]) - kFirstLiveSrc;
        const int dst = (int) std::lround (knobs[b + 1]);
        const float amt = knobs[b + 2];
        if (src < 0 || src >= kNumLiveSources || dst <= 0 || dst > kMappableCount || amt == 0.0f) continue;

        const int param = kMappable[dst - 1];
        float base = paramToNorm (param, knobs[param]);           // where the knob and the macro / knob slots leave the target
        for (int k = 0; k < kNumMatrixSlots; ++k)
        {
            const int c = MX1_SRC + k * 3;
            const int s = (int) std::lround (knobs[c]);
            if (s > 0 && s < kFirstLiveSrc && (int) std::lround (knobs[c + 1]) == dst)
                base += knobs[c + 2] * matrixSourceValue (knobs, s);
        }
        live.route[(size_t) live.n++] = { src, param, amt, base };
        live.wheelUsed |= src == SRC_WHEEL;
    }
    if (live.n > 0)
        for (int i = 0; i < P_COUNT; ++i) live.values[(size_t) i] = values[i];
}

// The whole per-block chain: scenes A/B -> morph -> macros + matrix -> synth settings.
// `macroSource` supplies the live macro positions (they are global, not part of a scene).
inline SynthParams buildSynthParams (const float* sceneA, const float* sceneB, float morph, const float* live)
{
    float blended[P_COUNT], finalValues[P_COUNT];
    morphValues (sceneA, sceneB, morph, blended);
    for (int i = 0; i < kNumMacros; ++i) blended[MACRO1 + i] = live[MACRO1 + i];
    applyMatrix (blended, finalValues);
    SynthParams s = makeSynthParams (finalValues);
    collectLive (blended, finalValues, s.live);
    return s;
}

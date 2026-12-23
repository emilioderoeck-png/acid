#pragma once
// Plain-data snapshot of all sound parameters, built from an array of real-unit values.
// No JUCE dependency.

#include <array>
#include <cmath>
#include "CommonParams.h"
#include "ParamSpec.h"

struct OscParams  { int wave = 2; float level = 0.0f; int oct = 0; int semi = 0; float fine = 0.0f; float pw = 0.5f; };
struct EnvParams  { float a = 0.001f, d = 0.3f, s = 1.0f, r = 0.02f; };


struct SampleParams { int sound = 0; float level = 0.0f; int root = 60; int semi = 0; float fine = 0.0f; float start = 0.0f; bool loop = false; };

struct VoiceParams
{
    OscParams osc[3];
    SampleParams sample;
    float noise = 0.0f, fm21 = 0.0f, fm32 = 0.0f, fmEnv = 0.0f;
    int   unison = 1;
    float uniDetune = 0.3f, uniSpread = 0.6f;
    float tuning = 0.0f, glideMs = 60.0f, volume = 0.7f;
    float analog = 0.25f;
    float velo = 0.4f;
    float pitchEnvAmt = 0.0f, pitchEnvTime = 0.08f;
    int   filterType = 0;
    float cutoff = 600.0f, reso = 0.6f, envAmt = 0.6f, keyTrack = 0.0f, accentAmt = 0.7f;
    int   filter2Type = 12;
    float cutoff2 = 1500.0f, reso2 = 0.4f, envAmt2 = 0.0f, mix2 = 0.0f;
    bool  filter2Parallel = false;
    EnvParams fenv, aenv;
    int   distType = 1;
    float distDrive = 0.35f, distMix = 1.0f;
};

// matrix routes from live sources: the engine applies them while notes play, on top of the knobs and macros
struct LiveRoute { int src = 0; int param = 0; float amt = 0.0f, base = 0.0f; };      // base: the target in knob travel
struct LiveMod
{
    int  n = 0;
    bool wheelUsed = false;                            // a slot listens to the mod wheel, so its built-in cutoff job is off
    std::array<LiveRoute, kNumMatrixSlots> route {};
    std::array<float, P_COUNT> values {};              // the settled parameter values; the engine writes the live targets into them
};

struct SynthParams
{
    VoiceParams voice;
    LfoParams   lfo[2];
    DelayParams delay;
    FxSlotParams fx[kNumFxSlots];
    int bendRange = 2;
    LiveMod live;
};

inline SynthParams makeSynthParams (const float* v)
{
    SynthParams s;
    auto I = [&] (int idx) { return (int) std::lround (v[idx]); };

    for (int k = 0; k < 3; ++k)
    {
        const int base = O1_WAVE + k * (O2_WAVE - O1_WAVE);
        auto& o = s.voice.osc[k];
        o.wave  = I (base + (O1_WAVE  - O1_WAVE));
        o.level = v[base + (O1_LEVEL - O1_WAVE)];
        o.oct   = I (base + (O1_OCT   - O1_WAVE));
        o.semi  = I (base + (O1_SEMI  - O1_WAVE));
        o.fine  = v[base + (O1_FINE   - O1_WAVE)];
        o.pw    = v[base + (O1_PW     - O1_WAVE)];
    }

    auto& x = s.voice;
    x.sample = { I (SMP_SND), v[SMP_LEVEL], I (SMP_ROOT), I (SMP_SEMI), v[SMP_FINE], v[SMP_START], v[SMP_LOOP] > 0.5f };
    x.noise = v[NOISE]; x.fm21 = v[FM21]; x.fm32 = v[FM32]; x.fmEnv = v[FM_ENV];
    x.unison = I (UNISON); x.uniDetune = v[UNI_DETUNE]; x.uniSpread = v[UNI_SPREAD];
    x.tuning = v[TUNING]; x.glideMs = v[GLIDE]; x.volume = v[VOLUME];
    x.analog = v[ANALOG];
    x.velo = v[VELO];
    x.pitchEnvAmt = v[PENV_AMT]; x.pitchEnvTime = v[PENV_TIME];
    x.filterType = I (F_TYPE); x.cutoff = v[CUTOFF]; x.reso = v[RESO]; x.envAmt = v[ENV_AMT];
    x.keyTrack = v[KEY_TRACK]; x.accentAmt = v[ACCENT];
    x.filter2Type = I (F2_TYPE); x.cutoff2 = v[F2_CUTOFF]; x.reso2 = v[F2_RESO]; x.envAmt2 = v[F2_ENV];
    x.mix2 = v[F2_MIX]; x.filter2Parallel = I (F2_ROUTE) == 1;
    x.fenv = { v[FE_A], v[FE_D], v[FE_S], v[FE_R] };
    x.aenv = { v[AE_A], v[AE_D], v[AE_S], v[AE_R] };
    x.distType = I (D_TYPE); x.distDrive = v[D_DRIVE]; x.distMix = v[D_MIX];

    for (int i = 0; i < 2; ++i)
    {
        const int base = L1_SHAPE + i * (L2_SHAPE - L1_SHAPE);
        auto& l = s.lfo[i];
        l.shape = I (base + (L1_SHAPE - L1_SHAPE));
        l.rate  = v[base + (L1_RATE  - L1_SHAPE)];
        l.sync  = v[base + (L1_SYNC  - L1_SHAPE)] > 0.5f;
        l.div   = I (base + (L1_DIV  - L1_SHAPE));
        l.depth = v[base + (L1_DEPTH - L1_SHAPE)];
        l.dest  = I (base + (L1_DEST - L1_SHAPE));
    }

    s.bendRange = I (BEND);
    s.delay = { I (DLY_TIME), v[DLY_MIX], v[DLY_FB], v[DLY_TONE] };

    for (int k = 0; k < kNumFxSlots; ++k)
    {
        const int b = FX1_TYPE + k * kFxStride;
        s.fx[k] = { I (b), v[b + 1], v[b + 2], v[b + 3], v[b + 4] };
    }

    return s;
}

// values array initialised with every parameter's default
inline void defaultValues (float* values)
{
    for (int i = 0; i < P_COUNT; ++i) values[i] = kSpecs[i].def;
}

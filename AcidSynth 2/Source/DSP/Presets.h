#pragma once
// Factory presets. Values are in real units (choice params use the index). No JUCE dependency.

#include <vector>
#include "ParamSpec.h"

namespace pn
{
    constexpr int SINE = 0, TRI = 1, SAW = 2, SQR = 3;
    constexpr int LP18 = 0, LP24 = 1, BP = 2, HP = 3;
    constexpr int D_OFF = 0, D_SOFT = 1, D_HARD = 2, D_FOLD = 3, D_TUBE = 4, D_CRUSH = 5;
    constexpr int L_OFF = 0, L_CUT = 1, L_PITCH = 2, L_RESO = 3, L_AMP = 4, L_PW = 5, L_FM = 6, L_DRIVE = 7;
    constexpr int LS_SINE = 0, LS_TRI = 1, LS_SAW = 2, LS_SQR = 3, LS_SH = 4;
    constexpr int DIV_2BAR = 0, DIV_1 = 1, DIV_2 = 2, DIV_4 = 3, DIV_8 = 4, DIV_16 = 5, DIV_8T = 6, DIV_16T = 7;
    constexpr int DLY_16 = 0, DLY_8 = 1, DLY_8D = 2, DLY_4 = 3, DLY_4D = 4, DLY_2 = 5;
}

struct PresetValue { int idx; float value; };

struct Preset
{
    const char* name;
    std::vector<PresetValue> values;
    int pattern;        // factory pattern index, or -1 to keep the current pattern
};

inline const std::vector<Preset>& factoryPresets()
{
    using namespace pn;
    static const std::vector<Preset> presets = {
        { "INIT", {}, -1 },

        { "303 CLASSIC", {
            { O1_WAVE, SAW }, { CUTOFF, 500 }, { RESO, 0.7f }, { ENV_AMT, 0.7f }, { FE_D, 0.28f }, { ACCENT, 0.8f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.35f } }, 0 },

        { "303 SQUARE", {
            { O1_WAVE, SQR }, { CUTOFF, 450 }, { RESO, 0.75f }, { ENV_AMT, 0.75f }, { FE_D, 0.22f }, { ACCENT, 0.8f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.45f } }, 1 },

        { "SQUELCH", {
            { O1_WAVE, SAW }, { CUTOFF, 350 }, { RESO, 0.88f }, { ENV_AMT, 0.95f }, { FE_D, 0.18f }, { ACCENT, 1.0f },
            { D_TYPE, D_HARD }, { D_DRIVE, 0.3f }, { VOLUME, 0.55f } }, 4 },

        { "DEEP SUB", {
            { O1_WAVE, SINE }, { O2_WAVE, TRI }, { O2_LEVEL, 0.5f }, { O2_OCT, -1 },
            { F_TYPE, LP24 }, { CUTOFF, 280 }, { RESO, 0.1f }, { ENV_AMT, 0.0f },
            { AE_D, 0.4f }, { AE_S, 0.9f }, { AE_R, 0.15f }, { D_TYPE, D_TUBE }, { D_DRIVE, 0.15f }, { VOLUME, 0.8f } }, -1 },

        { "REESE", {
            { O1_WAVE, SAW }, { O2_WAVE, SAW }, { O2_LEVEL, 0.8f }, { O2_FINE, 18 },
            { O3_WAVE, SAW }, { O3_LEVEL, 0.8f }, { O3_OCT, -1 }, { O3_FINE, -14 },
            { F_TYPE, LP24 }, { CUTOFF, 600 }, { RESO, 0.25f }, { ENV_AMT, 0.25f }, { FE_D, 0.6f }, { FE_S, 0.35f },
            { AE_R, 0.1f }, { L1_SHAPE, LS_SINE }, { L1_RATE, 0.35f }, { L1_DEST, L_CUT }, { L1_DEPTH, 0.35f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.5f } }, -1 },

        { "SUPERSAW", {
            { O1_WAVE, SAW }, { O2_WAVE, SAW }, { O2_LEVEL, 0.8f }, { O2_FINE, 7 },
            { O3_WAVE, SAW }, { O3_LEVEL, 0.6f }, { O3_OCT, 1 }, { O3_FINE, -5 },
            { UNISON, 5 }, { UNI_DETUNE, 0.45f }, { UNI_SPREAD, 0.85f },
            { F_TYPE, LP24 }, { CUTOFF, 5000 }, { RESO, 0.1f }, { ENV_AMT, 0.2f }, { FE_D, 0.5f }, { FE_S, 0.5f },
            { AE_A, 0.03f }, { AE_D, 0.5f }, { AE_S, 0.8f }, { AE_R, 0.45f },
            { D_TYPE, D_OFF }, { DLY_MIX, 0.25f }, { DLY_TIME, DLY_8D }, { DLY_FB, 0.45f } }, -1 },

        { "FM BELL", {
            { O1_WAVE, SINE }, { O2_WAVE, SINE }, { O2_LEVEL, 0.0f }, { O2_OCT, 1 }, { O2_SEMI, 5 },
            { FM21, 0.55f }, { FM_ENV, 0.6f },
            { F_TYPE, LP24 }, { CUTOFF, 9000 }, { RESO, 0.0f }, { ENV_AMT, 0.0f }, { FE_D, 0.8f }, { FE_S, 0.0f },
            { AE_A, 0.001f }, { AE_D, 1.4f }, { AE_S, 0.0f }, { AE_R, 0.9f },
            { D_TYPE, D_OFF }, { DLY_MIX, 0.3f }, { DLY_TIME, DLY_8D }, { DLY_FB, 0.45f } }, -1 },

        { "FM BASS", {
            { O1_WAVE, SINE }, { O2_WAVE, SINE }, { O2_LEVEL, 0.0f }, { FM21, 0.35f }, { FM_ENV, 0.8f },
            { PENV_AMT, 12 }, { PENV_TIME, 0.05f },
            { F_TYPE, LP24 }, { CUTOFF, 4000 }, { RESO, 0.0f }, { ENV_AMT, 0.0f }, { FE_D, 0.25f }, { FE_S, 0.0f },
            { AE_D, 0.35f }, { AE_S, 0.6f }, { AE_R, 0.12f }, { D_TYPE, D_SOFT }, { D_DRIVE, 0.2f } }, -1 },

        { "WOBBLE", {
            { O1_WAVE, SAW }, { O2_WAVE, SQR }, { O2_LEVEL, 0.6f }, { O2_OCT, -1 },
            { F_TYPE, LP24 }, { CUTOFF, 220 }, { RESO, 0.55f }, { ENV_AMT, 0.0f },
            { L1_SHAPE, LS_SINE }, { L1_SYNC, 1 }, { L1_DIV, DIV_8 }, { L1_DEST, L_CUT }, { L1_DEPTH, 0.75f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.55f } }, -1 },

        { "PLUCK", {
            { O1_WAVE, TRI }, { O2_WAVE, SAW }, { O2_LEVEL, 0.5f }, { O2_FINE, 6 },
            { CUTOFF, 700 }, { RESO, 0.25f }, { ENV_AMT, 0.7f }, { FE_D, 0.25f },
            { AE_D, 0.35f }, { AE_S, 0.0f }, { AE_R, 0.1f }, { D_TYPE, D_OFF },
            { DLY_MIX, 0.25f }, { DLY_TIME, DLY_8D }, { DLY_FB, 0.4f } }, -1 },

        { "CRUSHED ACID", {
            { O1_WAVE, SAW }, { CUTOFF, 520 }, { RESO, 0.75f }, { ENV_AMT, 0.8f }, { FE_D, 0.25f }, { ACCENT, 0.9f },
            { D_TYPE, D_CRUSH }, { D_DRIVE, 0.45f }, { D_MIX, 0.7f } }, 2 },

        { "FOLD LEAD", {
            { O1_WAVE, SAW }, { O2_WAVE, SQR }, { O2_LEVEL, 0.5f }, { O2_FINE, 9 },
            { UNISON, 2 }, { UNI_DETUNE, 0.15f },
            { F_TYPE, LP24 }, { CUTOFF, 3500 }, { RESO, 0.2f }, { ENV_AMT, 0.3f }, { FE_D, 0.4f }, { FE_S, 0.3f },
            { AE_S, 0.9f }, { AE_R, 0.12f },
            { L2_SHAPE, LS_SINE }, { L2_RATE, 5.5f }, { L2_DEST, L_PITCH }, { L2_DEPTH, 0.09f },
            { D_TYPE, D_FOLD }, { D_DRIVE, 0.45f }, { DLY_MIX, 0.2f }, { DLY_TIME, DLY_8D } }, -1 },

        { "GLASS PAD", {
            { O1_WAVE, TRI }, { O2_WAVE, SINE }, { O2_LEVEL, 0.7f }, { O2_OCT, 1 },
            { O3_WAVE, SAW }, { O3_LEVEL, 0.3f }, { O3_FINE, 8 },
            { UNISON, 4 }, { UNI_DETUNE, 0.35f }, { UNI_SPREAD, 0.8f },
            { CUTOFF, 2500 }, { RESO, 0.15f }, { ENV_AMT, 0.1f }, { FE_D, 0.8f }, { FE_S, 0.3f },
            { AE_A, 0.6f }, { AE_D, 0.8f }, { AE_S, 0.8f }, { AE_R, 1.2f },
            { L1_SHAPE, LS_TRI }, { L1_RATE, 0.25f }, { L1_DEST, L_CUT }, { L1_DEPTH, 0.3f },
            { D_TYPE, D_OFF }, { DLY_MIX, 0.35f }, { DLY_TIME, DLY_4D }, { DLY_FB, 0.5f } }, -1 },

        { "NOISE SWEEP", {
            { NOISE, 0.7f }, { O1_WAVE, SAW }, { O1_LEVEL, 0.25f },
            { F_TYPE, BP }, { CUTOFF, 700 }, { RESO, 0.75f }, { ENV_AMT, 1.0f }, { FE_A, 0.6f }, { FE_D, 1.5f }, { FE_S, 0.0f },
            { AE_A, 0.05f }, { AE_D, 0.5f }, { AE_S, 1.0f }, { AE_R, 0.6f }, { D_TYPE, D_SOFT }, { D_DRIVE, 0.2f } }, -1 },

        { "HOOVER", {
            { O1_WAVE, SAW }, { O2_WAVE, SAW }, { O2_LEVEL, 1.0f }, { O2_FINE, 12 },
            { UNISON, 7 }, { UNI_DETUNE, 0.6f }, { UNI_SPREAD, 1.0f },
            { PENV_AMT, 12 }, { PENV_TIME, 0.35f },
            { F_TYPE, LP24 }, { CUTOFF, 2200 }, { RESO, 0.35f }, { ENV_AMT, 0.2f },
            { AE_S, 1.0f }, { AE_R, 0.25f },
            { L2_SHAPE, LS_SINE }, { L2_RATE, 6.0f }, { L2_DEST, L_PITCH }, { L2_DEPTH, 0.1f },
            { D_TYPE, D_HARD }, { D_DRIVE, 0.3f } }, -1 },

        { "SUB KICK", {
            { O1_WAVE, SINE }, { PENV_AMT, 36 }, { PENV_TIME, 0.06f },
            { F_TYPE, LP24 }, { CUTOFF, 12000 }, { RESO, 0.0f }, { ENV_AMT, 0.0f },
            { AE_D, 0.25f }, { AE_S, 0.0f }, { AE_R, 0.05f }, { D_TYPE, D_SOFT }, { D_DRIVE, 0.25f }, { VOLUME, 0.8f } }, -1 },

        { "EVOLVER", {
            { O1_WAVE, SAW }, { O2_WAVE, SQR }, { O2_LEVEL, 0.5f }, { O2_OCT, -1 },
            { CUTOFF, 650 }, { RESO, 0.7f }, { ENV_AMT, 0.7f }, { FE_D, 0.22f }, { ACCENT, 0.85f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.4f }, { DLY_MIX, 0.3f }, { DLY_TIME, DLY_8D }, { DLY_FB, 0.45f },
            { SEQ_ON, 1 }, { SEQ_EVOLVE, 0.35f } }, 0 },

        { "ROLLING BASS", {
            { O1_WAVE, SQR }, { O2_WAVE, SAW }, { O2_LEVEL, 0.7f }, { O2_OCT, -1 },
            { F_TYPE, LP24 }, { CUTOFF, 260 }, { RESO, 0.4f }, { ENV_AMT, 0.6f }, { FE_D, 0.2f },
            { D_TYPE, D_TUBE }, { D_DRIVE, 0.4f }, { SEQ_ON, 1 } }, 4 },

        { "RAVE STAB", {
            { O1_WAVE, SAW }, { O2_WAVE, SQR }, { O2_LEVEL, 0.6f }, { O2_FINE, 8 },
            { UNISON, 5 }, { UNI_DETUNE, 0.5f }, { UNI_SPREAD, 0.9f },
            { CUTOFF, 1500 }, { RESO, 0.3f }, { ENV_AMT, 0.7f }, { FE_D, 0.3f },
            { AE_D, 0.35f }, { AE_S, 0.0f }, { AE_R, 0.15f },
            { D_TYPE, D_SOFT }, { D_DRIVE, 0.3f }, { DLY_MIX, 0.3f }, { DLY_TIME, DLY_4D }, { DLY_FB, 0.45f } }, -1 },
    };
    return presets;
}

// defaults first, then the preset's own values
inline void presetToValues (const Preset& p, float* values)
{
    for (int i = 0; i < P_COUNT; ++i) values[i] = kSpecs[i].def;
    for (const auto& v : p.values) values[v.idx] = v.value;
}

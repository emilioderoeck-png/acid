#pragma once
// ACIDsquared parameter table: the single source of truth for every synth parameter. No JUCE dependency, so the JUCE
// layout, the presets, the randomiser, the morph and the offline tests all share it.

#include "CommonParams.h"
#include "DrumLibrary.h"

enum P : int
{
    // ---- oscillators
    O1_WAVE, O1_LEVEL, O1_OCT, O1_SEMI, O1_FINE, O1_PW,
    O2_WAVE, O2_LEVEL, O2_OCT, O2_SEMI, O2_FINE, O2_PW,
    O3_WAVE, O3_LEVEL, O3_OCT, O3_SEMI, O3_FINE, O3_PW,
    // ---- sampler: a fourth sound source beside the oscillators (a built-in sound or your own file, played from the keyboard / sequencer)
    SMP_SND, SMP_LEVEL, SMP_ROOT, SMP_SEMI, SMP_FINE, SMP_START, SMP_LOOP,
    NOISE, FM21, FM32, FM_ENV,
    UNISON, UNI_DETUNE, UNI_SPREAD,
    TUNING, GLIDE, VOLUME, PENV_AMT, PENV_TIME,
    ANALOG,                 // drift, free-running oscillators, note-to-note variation
    VELO,                   // how much key velocity scales level and filter-envelope depth
    // ---- filter + envelopes
    F_TYPE, CUTOFF, RESO, ENV_AMT, KEY_TRACK, ACCENT,
    F2_TYPE, F2_CUTOFF, F2_RESO, F2_ENV, F2_MIX, F2_ROUTE,     // second filter (serial or parallel)
    FE_A, FE_D, FE_S, FE_R,
    AE_A, AE_D, AE_S, AE_R,
    // ---- LFOs
    L1_SHAPE, L1_RATE, L1_SYNC, L1_DIV, L1_DEPTH, L1_DEST,
    L2_SHAPE, L2_RATE, L2_SYNC, L2_DIV, L2_DEPTH, L2_DEST,
    // ---- effects
    D_TYPE, D_DRIVE, D_MIX,
    DLY_MIX, DLY_TIME, DLY_FB, DLY_TONE,
    // ---- effects rack: 4 slots, each an effect type + mix + 3 parameters whose meaning depends on the type
    FX1_TYPE, FX1_MIX, FX1_P1, FX1_P2, FX1_P3,
    FX2_TYPE, FX2_MIX, FX2_P1, FX2_P2, FX2_P3,
    FX3_TYPE, FX3_MIX, FX3_P1, FX3_P2, FX3_P3,
    FX4_TYPE, FX4_MIX, FX4_P1, FX4_P2, FX4_P3,
    // ---- modulation matrix: 8 slots, each "source knob -> destination knob" (part of the sound)
    MX1_SRC, MX1_DST, MX1_AMT, MX2_SRC, MX2_DST, MX2_AMT, MX3_SRC, MX3_DST, MX3_AMT, MX4_SRC, MX4_DST, MX4_AMT,
    MX5_SRC, MX5_DST, MX5_AMT, MX6_SRC, MX6_DST, MX6_AMT, MX7_SRC, MX7_DST, MX7_AMT, MX8_SRC, MX8_DST, MX8_AMT,
    MX9_SRC, MX9_DST, MX9_AMT, MX10_SRC, MX10_DST, MX10_AMT, MX11_SRC, MX11_DST, MX11_AMT, MX12_SRC, MX12_DST, MX12_AMT,
    MX13_SRC, MX13_DST, MX13_AMT, MX14_SRC, MX14_DST, MX14_AMT, MX15_SRC, MX15_DST, MX15_AMT, MX16_SRC, MX16_DST, MX16_AMT,
    // ---- sequencer (everything from SEQ_ON up to GEN_MODE is stored in presets)
    SEQ_ON, SEQ_LATCH, SEQ_RETRIG, SEQ_LENGTH, SEQ_BARS, SEQ_RATE, SEQ_SWING, SEQ_GATE, SEQ_EVOLVE, SEQ_SHIFT,
    // ---- generator
    GEN_MODE, GEN_HITS, GEN_ROT, GEN_DENSITY, GEN_ACCENT, GEN_SLIDE, GEN_LOCKS, GEN_SCALE, GEN_RANGE,
    // ---- globals
    RAND_AMT,
    MACRO1, MACRO2, MACRO3, MACRO4,    // global performance knobs: not part of a scene or a preset
    POLY,                              // chord mode: play several notes at once (a setting of the plugin, not of a preset)
    BEND,                              // pitch-bend range: set for your controller, so presets leave it alone
    P_COUNT
};

constexpr int kNumMatrixSlots = 16;
constexpr int kNumMacros = 4;
constexpr int kFxStride = FX2_TYPE - FX1_TYPE;      // 5 parameters per slot
constexpr int kSoundEnd = SEQ_ON;    // params [0, kSoundEnd) are "the sound": morph + randomiser act on these
constexpr int kSeqEnd   = GEN_MODE;  // params [0, kSeqEnd) are stored in factory presets

#define ACID_LFO_DESTS "OFF|CUTOFF|PITCH|RESO|AMP|PW|FM|DRIVE"

// Knobs that can be used as a matrix source or destination (continuous parameters), grouped for the menus.
// Keep kMappable, ACID_MAP_NAMES and kMapGroups in the same order; the offline test checks the counts.
constexpr int kMappable[] = {
    // FILTER
    CUTOFF, RESO, ENV_AMT, ACCENT, KEY_TRACK, F2_CUTOFF, F2_RESO, F2_ENV, F2_MIX,
    // ENVELOPE
    FE_A, FE_D, FE_S, FE_R, AE_A, AE_D, AE_S, AE_R,
    // OSC
    O1_LEVEL, O2_LEVEL, O3_LEVEL, O1_PW, O2_PW, O3_PW, O2_FINE, O3_FINE, NOISE, FM21, FM32, FM_ENV, SMP_LEVEL, SMP_FINE, SMP_START,
    UNI_DETUNE, UNI_SPREAD, TUNING, GLIDE, VOLUME, PENV_AMT, PENV_TIME,
    // LFO
    L1_RATE, L1_DEPTH, L2_RATE, L2_DEPTH,
    // FX
    D_DRIVE, D_MIX, DLY_MIX, DLY_FB, DLY_TONE,
    FX1_MIX, FX1_P1, FX1_P2, FX1_P3, FX2_MIX, FX2_P1, FX2_P2, FX2_P3,
    FX3_MIX, FX3_P1, FX3_P2, FX3_P3, FX4_MIX, FX4_P1, FX4_P2, FX4_P3,
    // CHARACTER (added later: saved projects store positions in this list, so new knobs go at the end)
    ANALOG,
};
constexpr int kMappableCount = (int) (sizeof (kMappable) / sizeof (kMappable[0]));

constexpr MapGroup kMapGroups[] = { { "FILTER", 9 }, { "ENVELOPE", 8 }, { "OSC", 22 }, { "LFO", 4 }, { "FX", 21 }, { "CHARACTER", 1 } };

#define ACID_MAP_NAMES "CUTOFF|RESO|ENV AMT|ACCENT|KEYTRK|F2 CUT|F2 RESO|F2 ENV|F2 MIX|" \
    "F.ATK|F.DEC|F.SUS|F.REL|A.ATK|A.DEC|A.SUS|A.REL|" \
    "O1 LVL|O2 LVL|O3 LVL|O1 PW|O2 PW|O3 PW|O2 FINE|O3 FINE|NOISE|FM 2>1|FM 3>2|FM ENV|SMP LVL|SMP TUNE|SMP START|" \
    "UNI DET|UNI SPR|TUNING|GLIDE|LEVEL|P.ENV|P.TIME|" \
    "L1 RATE|L1 DEPTH|L2 RATE|L2 DEPTH|" \
    "DRIVE|DIST MIX|DLY MIX|DLY FB|DLY TONE|" \
    "FX1 MIX|FX1 P1|FX1 P2|FX1 P3|FX2 MIX|FX2 P1|FX2 P2|FX2 P3|FX3 MIX|FX3 P1|FX3 P2|FX3 P3|FX4 MIX|FX4 P1|FX4 P2|FX4 P3|ANALOG"
// live sources (things that move while notes play) follow the knob names in the source list
enum LiveSource { SRC_LFO1, SRC_LFO2, SRC_FILT_ENV, SRC_AMP_ENV, SRC_VELOCITY, SRC_NOTE, SRC_WHEEL, SRC_AFTERTOUCH, SRC_RANDOM, kNumLiveSources };
#define ACID_LIVE_NAMES "LFO 1|LFO 2|FILT ENV|AMP ENV|VELOCITY|NOTE|MOD WHEEL|AFTERTOUCH|RANDOM"
constexpr int kFirstLiveSrc = 1 + kNumMacros + 65;     // the source choice of LFO 1
// saved projects store source positions: a knob added to kMappable from now on must be listed AFTER the live names here
static_assert (kMappableCount == 65, "a new mappable knob must not move the live sources");
#define ACID_MX_SRC "OFF|MACRO 1|MACRO 2|MACRO 3|MACRO 4|" ACID_MAP_NAMES "|" ACID_LIVE_NAMES
#define ACID_MX_DST "OFF|" ACID_MAP_NAMES

inline const ParamSpec kSpecs[P_COUNT] = {
    // ---- osc 1
    ch (O1_WAVE,  "o1wave",  "Osc1 Wave",  ACID_WAVES, 2),
    fl (O1_LEVEL, "o1level", "Osc1 Level", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (O1_OCT,   "o1oct",   "Osc1 Octave", -3, 3, 0, "sint"),
    it (O1_SEMI,  "o1semi",  "Osc1 Semi",  -12, 12, 0, "sint"),
    fl (O1_FINE,  "o1fine",  "Osc1 Fine",  -100.0f, 100.0f, 0.0f, 1.0f, "cents"),
    fl (O1_PW,    "o1pw",    "Osc1 Pulse Width", 0.05f, 0.95f, 0.5f, 1.0f, "pct"),
    // ---- osc 2
    ch (O2_WAVE,  "o2wave",  "Osc2 Wave",  ACID_WAVES, 2),
    fl (O2_LEVEL, "o2level", "Osc2 Level", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (O2_OCT,   "o2oct",   "Osc2 Octave", -3, 3, 0, "sint"),
    it (O2_SEMI,  "o2semi",  "Osc2 Semi",  -12, 12, 0, "sint"),
    fl (O2_FINE,  "o2fine",  "Osc2 Fine",  -100.0f, 100.0f, 0.0f, 1.0f, "cents"),
    fl (O2_PW,    "o2pw",    "Osc2 Pulse Width", 0.05f, 0.95f, 0.5f, 1.0f, "pct"),
    // ---- osc 3
    ch (O3_WAVE,  "o3wave",  "Osc3 Wave",  ACID_WAVES, 3),
    fl (O3_LEVEL, "o3level", "Osc3 Level", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (O3_OCT,   "o3oct",   "Osc3 Octave", -3, 3, 0, "sint"),
    it (O3_SEMI,  "o3semi",  "Osc3 Semi",  -12, 12, 0, "sint"),
    fl (O3_FINE,  "o3fine",  "Osc3 Fine",  -100.0f, 100.0f, 0.0f, 1.0f, "cents"),
    fl (O3_PW,    "o3pw",    "Osc3 Pulse Width", 0.05f, 0.95f, 0.5f, 1.0f, "pct"),
    // ---- sampler
    it (SMP_SND,   "smpsnd",   "Sample Sound", 0, kNumDrumSamples, kUserSample, "int"),
    fl (SMP_LEVEL, "smplevel", "Sample Level", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (SMP_ROOT,  "smproot",  "Sample Root Note", 12, 108, 60, "note"),
    it (SMP_SEMI,  "smpsemi",  "Sample Semi", -12, 12, 0, "sint"),
    fl (SMP_FINE,  "smpfine",  "Sample Fine", -100.0f, 100.0f, 0.0f, 1.0f, "cents"),
    fl (SMP_START, "smpstart", "Sample Start", 0.0f, 0.9f, 0.0f, 1.0f, "pct"),
    bl (SMP_LOOP,  "smploop",  "Sample Loop", false),
    // ---- mix / FM / unison
    fl (NOISE,    "noise",   "Noise",      0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (FM21,     "fm21",    "FM 2>1",     0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (FM32,     "fm32",    "FM 3>2",     0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (FM_ENV,   "fmenv",   "FM Env",     0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (UNISON,   "unison",  "Unison Voices", 1, 7, 1, "int"),
    fl (UNI_DETUNE, "unidetune", "Unison Detune", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    fl (UNI_SPREAD, "unispread", "Unison Spread", 0.0f, 1.0f, 0.6f, 1.0f, "pct"),
    // ---- global
    fl (TUNING,   "tuning",  "Tuning",     -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (GLIDE,    "glide",   "Glide",      5.0f, 300.0f, 60.0f, 0.5f, "ms"),
    fl (VOLUME,   "volume",  "Level",      0.0f, 1.0f, 0.7f, 1.0f, "pct"),
    fl (PENV_AMT, "penvamt", "Pitch Env",  -24.0f, 24.0f, 0.0f, 1.0f, "st"),
    fl (PENV_TIME,"penvtime","Pitch Env Time", 0.01f, 1.0f, 0.08f, 0.4f, "time"),
    fl (ANALOG,   "analog",  "Analog",     0.0f, 1.0f, 0.25f, 1.0f, "pct"),
    fl (VELO,     "velo",    "Velocity",   0.0f, 1.0f, 0.4f, 1.0f, "pct"),
    // ---- filter
    ch (F_TYPE,   "ftype",   "Filter Type", ACID_FILTER_TYPES, 0),
    fl (CUTOFF,   "cutoff",  "Cutoff",     40.0f, 12000.0f, 600.0f, 0.3f, "hz"),
    fl (RESO,     "resonance","Resonance", 0.0f, 1.0f, 0.6f, 1.0f, "pct"),
    fl (ENV_AMT,  "envamt",  "Env Amount", -1.0f, 1.0f, 0.6f, 1.0f, "pct"),
    fl (KEY_TRACK,"keytrack","Key Track",  0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (ACCENT,   "accent",  "Accent",     0.0f, 1.0f, 0.7f, 1.0f, "pct"),
    ch (F2_TYPE,  "f2type",  "Filter 2 Type", ACID_FILTER_TYPES, 12),
    fl (F2_CUTOFF,"f2cutoff","Filter 2 Cutoff", 40.0f, 12000.0f, 1500.0f, 0.3f, "hz"),
    fl (F2_RESO,  "f2reso",  "Filter 2 Resonance", 0.0f, 1.0f, 0.4f, 1.0f, "pct"),
    fl (F2_ENV,   "f2env",   "Filter 2 Env Amount", -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (F2_MIX,   "f2mix",   "Filter 2 Mix", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    ch (F2_ROUTE, "f2route", "Filter 2 Routing", "SERIAL|PARALLEL", 0),
    // ---- filter envelope
    fl (FE_A, "fenva", "Filter Attack",  0.0005f, 2.0f, 0.0005f, 0.35f, "time"),
    fl (FE_D, "fenvd", "Filter Decay",   0.02f,   3.0f, 0.35f,   0.4f,  "time"),
    fl (FE_S, "fenvs", "Filter Sustain", 0.0f,    1.0f, 0.0f,    1.0f,  "pct"),
    fl (FE_R, "fenvr", "Filter Release", 0.01f,   3.0f, 0.1f,    0.4f,  "time"),
    // ---- amp envelope
    fl (AE_A, "aenva", "Amp Attack",  0.0005f, 2.0f, 0.002f, 0.35f, "time"),
    fl (AE_D, "aenvd", "Amp Decay",   0.02f,   3.0f, 0.3f,   0.4f,  "time"),
    fl (AE_S, "aenvs", "Amp Sustain", 0.0f,    1.0f, 1.0f,   1.0f,  "pct"),
    fl (AE_R, "aenvr", "Amp Release", 0.005f,  3.0f, 0.02f,  0.4f,  "time"),
    // ---- LFO 1
    ch (L1_SHAPE, "l1shape", "LFO1 Shape", ACID_LFO_SHAPES, 0),
    fl (L1_RATE,  "l1rate",  "LFO1 Rate",  0.05f, 30.0f, 2.0f, 0.4f, "hz"),
    bl (L1_SYNC,  "l1sync",  "LFO1 Sync",  false),
    ch (L1_DIV,   "l1div",   "LFO1 Division", ACID_LFO_DIVS, 3),
    fl (L1_DEPTH, "l1depth", "LFO1 Depth", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    ch (L1_DEST,  "l1dest",  "LFO1 Dest",  ACID_LFO_DESTS, 0),
    // ---- LFO 2
    ch (L2_SHAPE, "l2shape", "LFO2 Shape", ACID_LFO_SHAPES, 1),
    fl (L2_RATE,  "l2rate",  "LFO2 Rate",  0.05f, 30.0f, 5.0f, 0.4f, "hz"),
    bl (L2_SYNC,  "l2sync",  "LFO2 Sync",  false),
    ch (L2_DIV,   "l2div",   "LFO2 Division", ACID_LFO_DIVS, 3),
    fl (L2_DEPTH, "l2depth", "LFO2 Depth", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    ch (L2_DEST,  "l2dest",  "LFO2 Dest",  ACID_LFO_DESTS, 0),
    // ---- distortion
    ch (D_TYPE,   "dtype",   "Distortion Type", "OFF|SOFT|HARD|FOLD|TUBE|CRUSH", 1),
    fl (D_DRIVE,  "ddrive",  "Distortion Drive", 0.0f, 1.0f, 0.12f, 1.0f, "pct"),
    fl (D_MIX,    "dmix",    "Distortion Mix",   0.0f, 1.0f, 1.0f,  1.0f, "pct"),
    // ---- delay
    fl (DLY_MIX,  "dlymix",  "Delay Mix",  0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    ch (DLY_TIME, "dlytime", "Delay Time", "1/16|1/8|1/8D|1/4|1/4D|1/2", 2),
    fl (DLY_FB,   "dlyfb",   "Delay Feedback", 0.0f, 0.95f, 0.4f, 1.0f, "pct"),
    fl (DLY_TONE, "dlytone", "Delay Tone", 0.0f, 1.0f, 0.6f, 1.0f, "pct"),
    // ---- effects rack
    ch (FX1_TYPE, "fx1type", "FX1 Type", ACID_FX_TYPES, 0),
    fl (FX1_MIX,  "fx1mix",  "FX1 Mix",  0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX1_P1,   "fx1p1",   "FX1 Param 1", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX1_P2,   "fx1p2",   "FX1 Param 2", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX1_P3,   "fx1p3",   "FX1 Param 3", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (FX2_TYPE, "fx2type", "FX2 Type", ACID_FX_TYPES, 0),
    fl (FX2_MIX,  "fx2mix",  "FX2 Mix",  0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX2_P1,   "fx2p1",   "FX2 Param 1", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX2_P2,   "fx2p2",   "FX2 Param 2", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX2_P3,   "fx2p3",   "FX2 Param 3", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (FX3_TYPE, "fx3type", "FX3 Type", ACID_FX_TYPES, 0),
    fl (FX3_MIX,  "fx3mix",  "FX3 Mix",  0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX3_P1,   "fx3p1",   "FX3 Param 1", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX3_P2,   "fx3p2",   "FX3 Param 2", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX3_P3,   "fx3p3",   "FX3 Param 3", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (FX4_TYPE, "fx4type", "FX4 Type", ACID_FX_TYPES, 0),
    fl (FX4_MIX,  "fx4mix",  "FX4 Mix",  0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX4_P1,   "fx4p1",   "FX4 Param 1", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX4_P2,   "fx4p2",   "FX4 Param 2", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    fl (FX4_P3,   "fx4p3",   "FX4 Param 3", 0.0f, 1.0f, 0.5f, 1.0f, "pct"),
    // ---- modulation matrix
    ch (MX1_SRC, "mx1src", "Mod 1 Source", ACID_MX_SRC, 0),
    ch (MX1_DST, "mx1dst", "Mod 1 Dest", ACID_MX_DST, 0),
    fl (MX1_AMT, "mx1amt", "Mod 1 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX2_SRC, "mx2src", "Mod 2 Source", ACID_MX_SRC, 0),
    ch (MX2_DST, "mx2dst", "Mod 2 Dest", ACID_MX_DST, 0),
    fl (MX2_AMT, "mx2amt", "Mod 2 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX3_SRC, "mx3src", "Mod 3 Source", ACID_MX_SRC, 0),
    ch (MX3_DST, "mx3dst", "Mod 3 Dest", ACID_MX_DST, 0),
    fl (MX3_AMT, "mx3amt", "Mod 3 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX4_SRC, "mx4src", "Mod 4 Source", ACID_MX_SRC, 0),
    ch (MX4_DST, "mx4dst", "Mod 4 Dest", ACID_MX_DST, 0),
    fl (MX4_AMT, "mx4amt", "Mod 4 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX5_SRC, "mx5src", "Mod 5 Source", ACID_MX_SRC, 0),
    ch (MX5_DST, "mx5dst", "Mod 5 Dest", ACID_MX_DST, 0),
    fl (MX5_AMT, "mx5amt", "Mod 5 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX6_SRC, "mx6src", "Mod 6 Source", ACID_MX_SRC, 0),
    ch (MX6_DST, "mx6dst", "Mod 6 Dest", ACID_MX_DST, 0),
    fl (MX6_AMT, "mx6amt", "Mod 6 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX7_SRC, "mx7src", "Mod 7 Source", ACID_MX_SRC, 0),
    ch (MX7_DST, "mx7dst", "Mod 7 Dest", ACID_MX_DST, 0),
    fl (MX7_AMT, "mx7amt", "Mod 7 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX8_SRC, "mx8src", "Mod 8 Source", ACID_MX_SRC, 0),
    ch (MX8_DST, "mx8dst", "Mod 8 Dest", ACID_MX_DST, 0),
    fl (MX8_AMT, "mx8amt", "Mod 8 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX9_SRC, "mx9src", "Mod 9 Source", ACID_MX_SRC, 0),
    ch (MX9_DST, "mx9dst", "Mod 9 Dest", ACID_MX_DST, 0),
    fl (MX9_AMT, "mx9amt", "Mod 9 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX10_SRC, "mx10src", "Mod 10 Source", ACID_MX_SRC, 0),
    ch (MX10_DST, "mx10dst", "Mod 10 Dest", ACID_MX_DST, 0),
    fl (MX10_AMT, "mx10amt", "Mod 10 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX11_SRC, "mx11src", "Mod 11 Source", ACID_MX_SRC, 0),
    ch (MX11_DST, "mx11dst", "Mod 11 Dest", ACID_MX_DST, 0),
    fl (MX11_AMT, "mx11amt", "Mod 11 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX12_SRC, "mx12src", "Mod 12 Source", ACID_MX_SRC, 0),
    ch (MX12_DST, "mx12dst", "Mod 12 Dest", ACID_MX_DST, 0),
    fl (MX12_AMT, "mx12amt", "Mod 12 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX13_SRC, "mx13src", "Mod 13 Source", ACID_MX_SRC, 0),
    ch (MX13_DST, "mx13dst", "Mod 13 Dest", ACID_MX_DST, 0),
    fl (MX13_AMT, "mx13amt", "Mod 13 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX14_SRC, "mx14src", "Mod 14 Source", ACID_MX_SRC, 0),
    ch (MX14_DST, "mx14dst", "Mod 14 Dest", ACID_MX_DST, 0),
    fl (MX14_AMT, "mx14amt", "Mod 14 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX15_SRC, "mx15src", "Mod 15 Source", ACID_MX_SRC, 0),
    ch (MX15_DST, "mx15dst", "Mod 15 Dest", ACID_MX_DST, 0),
    fl (MX15_AMT, "mx15amt", "Mod 15 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    ch (MX16_SRC, "mx16src", "Mod 16 Source", ACID_MX_SRC, 0),
    ch (MX16_DST, "mx16dst", "Mod 16 Dest", ACID_MX_DST, 0),
    fl (MX16_AMT, "mx16amt", "Mod 16 Amount", -1.0f, 1.0f, 0.5f, 1.0f, "pct"),
    // ---- sequencer
    bl (SEQ_ON,     "seqon",     "Sequencer On",  false),
    bl (SEQ_LATCH,  "seqlatch",  "Seq Latch",     false),
    bl (SEQ_RETRIG, "seqretrig", "Seq Retrigger", true),
    it (SEQ_LENGTH, "seqlength", "Seq Length", 1, 16, 16, "int"),
    ch (SEQ_BARS,   "seqbars",   "Seq Bars", "1|2|4|8", 0),
    ch (SEQ_RATE,   "seqrate",   "Seq Rate", "1/16|1/8|1/16T|1/32", 0),
    fl (SEQ_SWING,  "seqswing",  "Seq Swing", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (SEQ_GATE,   "seqgate",   "Seq Gate",  0.1f, 1.0f, 0.6f, 1.0f, "pct"),
    fl (SEQ_EVOLVE, "seqevolve", "Seq Evolve", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (SEQ_SHIFT,  "seqshift",  "Seq Shift", -15, 15, 0, "sint"),     // pushes the whole pattern later (+) or earlier (-), wrapping inside the bar length
    // ---- generator
    ch (GEN_MODE,    "genmode",    "Gen Mode", "RANDOM|EUCLID", 0),
    it (GEN_HITS,    "genhits",    "Gen Euclid Hits", 1, 16, 5, "int"),
    it (GEN_ROT,     "genrot",     "Gen Euclid Rotate", 0, 15, 0, "int"),
    fl (GEN_DENSITY, "gendensity", "Gen Density", 0.1f, 1.0f, 0.7f, 1.0f, "pct"),
    fl (GEN_ACCENT,  "genaccent",  "Gen Accent",  0.0f, 1.0f, 0.25f, 1.0f, "pct"),
    fl (GEN_SLIDE,   "genslide",   "Gen Slide",   0.0f, 1.0f, 0.2f, 1.0f, "pct"),
    fl (GEN_LOCKS,   "genlocks",   "Gen Cutoff Locks", 0.0f, 1.0f, 0.25f, 1.0f, "pct"),
    ch (GEN_SCALE,   "genscale",   "Gen Scale", "MINOR|PHRYG|PENTA|BLUES|CHROM|MAJOR|DORIAN|LYDIAN|MIXOLYD|HARM MIN|MEL MIN|PHRYG DOM|HUNGARIAN|ARABIC|JAPANESE|WHOLE TONE|MAJ PENTA|LOCRIAN|DIMINISHED", 0),
    ch (GEN_RANGE,   "genrange",   "Gen Range", "1 OCT|2 OCT|3 OCT", 1),
    // ---- globals
    fl (RAND_AMT, "randamt", "Randomise Amount", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (MACRO1,   "macro1",  "Macro 1",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO2,   "macro2",  "Macro 2",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO3,   "macro3",  "Macro 3",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO4,   "macro4",  "Macro 4",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    bl (POLY,     "poly",    "Chord Mode (Poly)", false),
    it (BEND,     "bend",    "Bend Range", 1, 12, 2, "int"),
};

#undef ACID_LFO_DESTS
#undef ACID_MAP_NAMES
#undef ACID_MX_SRC
#undef ACID_MX_DST


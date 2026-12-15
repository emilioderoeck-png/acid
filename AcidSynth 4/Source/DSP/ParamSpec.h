#pragma once
// Single source of truth for every parameter. No JUCE dependency, so the JUCE layout,
// the presets, the randomiser, the morph and the offline tests all share this table.

#include "DrumLibrary.h"

enum class PType { Float, Choice, Int, Bool };

enum P : int
{
    // ---- oscillators
    O1_WAVE, O1_LEVEL, O1_OCT, O1_SEMI, O1_FINE, O1_PW,
    O2_WAVE, O2_LEVEL, O2_OCT, O2_SEMI, O2_FINE, O2_PW,
    O3_WAVE, O3_LEVEL, O3_OCT, O3_SEMI, O3_FINE, O3_PW,
    NOISE, FM21, FM32, FM_ENV,
    UNISON, UNI_DETUNE, UNI_SPREAD,
    TUNING, GLIDE, VOLUME, PENV_AMT, PENV_TIME,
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
    // ---- sequencer (everything from SEQ_ON up to GEN_MODE is stored in presets)
    SEQ_ON, SEQ_LATCH, SEQ_RETRIG, SEQ_LENGTH, SEQ_RATE, SEQ_SWING, SEQ_GATE, SEQ_EVOLVE,
    // ---- drum machine / sampler (stored in presets; not morphed or randomised)
    DR_ON, DR_FREE, DR_MIDI, DR_RATE, DR_SWING, DR_LEVEL, DR_ROUTE,
    PAD1_SMP, PAD1_LVL, PAD1_PIT, PAD1_DEC, PAD1_PAN, PAD1_TONE, PAD1_CHK, PAD1_MUTE,
    PAD2_SMP, PAD2_LVL, PAD2_PIT, PAD2_DEC, PAD2_PAN, PAD2_TONE, PAD2_CHK, PAD2_MUTE,
    PAD3_SMP, PAD3_LVL, PAD3_PIT, PAD3_DEC, PAD3_PAN, PAD3_TONE, PAD3_CHK, PAD3_MUTE,
    PAD4_SMP, PAD4_LVL, PAD4_PIT, PAD4_DEC, PAD4_PAN, PAD4_TONE, PAD4_CHK, PAD4_MUTE,
    PAD5_SMP, PAD5_LVL, PAD5_PIT, PAD5_DEC, PAD5_PAN, PAD5_TONE, PAD5_CHK, PAD5_MUTE,
    PAD6_SMP, PAD6_LVL, PAD6_PIT, PAD6_DEC, PAD6_PAN, PAD6_TONE, PAD6_CHK, PAD6_MUTE,
    PAD7_SMP, PAD7_LVL, PAD7_PIT, PAD7_DEC, PAD7_PAN, PAD7_TONE, PAD7_CHK, PAD7_MUTE,
    PAD8_SMP, PAD8_LVL, PAD8_PIT, PAD8_DEC, PAD8_PAN, PAD8_TONE, PAD8_CHK, PAD8_MUTE,
    // ---- generator
    GEN_MODE, GEN_HITS, GEN_ROT, GEN_DENSITY, GEN_ACCENT, GEN_SLIDE, GEN_LOCKS, GEN_SCALE, GEN_RANGE,
    // ---- globals
    RAND_AMT, MORPH,
    MACRO1, MACRO2, MACRO3, MACRO4,    // global performance knobs: not part of a scene or a preset
    P_COUNT
};

constexpr int kNumMatrixSlots = 8;
constexpr int kNumMacros = 4;
constexpr int kNumFxSlots = 4;
constexpr int kFxStride = FX2_TYPE - FX1_TYPE;      // 5 parameters per slot
constexpr int kNumPads = 8;
constexpr int kPadStride = PAD2_SMP - PAD1_SMP;     // 8 parameters per pad
constexpr int kUserSample = kNumDrumSamples;        // PADn_SMP value that means "the sample you loaded"
constexpr int kSoundEnd = SEQ_ON;    // params [0, kSoundEnd) are "the sound": morph + randomiser act on these
constexpr int kSeqEnd   = GEN_MODE;  // params [0, kSeqEnd) are stored in factory presets

struct ParamSpec
{
    int index;
    const char* id;
    const char* name;
    PType type;
    float min, max, def, skew;   // skew 1 = linear, < 1 favours the low end (JUCE convention)
    const char* fmt;             // pct hz time ms st cents int sint none
    const char* choices;         // '|' separated, choice params only
};

constexpr int countChoices (const char* s)
{
    int n = 1;
    for (; *s != 0; ++s) if (*s == '|') ++n;
    return n;
}

constexpr ParamSpec fl (int i, const char* id, const char* nm, float mn, float mx, float df, float sk, const char* fmt)
{ return { i, id, nm, PType::Float, mn, mx, df, sk, fmt, "" }; }

constexpr ParamSpec it (int i, const char* id, const char* nm, int mn, int mx, int df, const char* fmt)
{ return { i, id, nm, PType::Int, (float) mn, (float) mx, (float) df, 1.0f, fmt, "" }; }

constexpr ParamSpec ch (int i, const char* id, const char* nm, const char* choices, int df)
{ return { i, id, nm, PType::Choice, 0.0f, (float) (countChoices (choices) - 1), (float) df, 1.0f, "", choices }; }

constexpr ParamSpec bl (int i, const char* id, const char* nm, bool df)
{ return { i, id, nm, PType::Bool, 0.0f, 1.0f, df ? 1.0f : 0.0f, 1.0f, "", "" }; }

#define ACID_WAVES "SINE|TRI|SAW|SQR"
#define ACID_LFO_SHAPES "SINE|TRI|SAW|SQR|S&H"
#define ACID_LFO_DIVS "2 BAR|1/1|1/2|1/4|1/8|1/16|1/8T|1/16T"
#define ACID_FILTER_TYPES "LP18 303|LP24|BP|HP|LP12|LP36|LP MS20|LP6|HP12|HP24|BP12|BP24|NOTCH|NOTCH 2|PEAK|LSHELF|HSHELF|DJ|PHASER 4|PHASER 8|COMB +|COMB -|FLANGE +|FLANGE -|STRING|VOWEL|RINGMOD|SCREAM|SHIFT +|SHIFT -"
#define ACID_LFO_DESTS "OFF|CUTOFF|PITCH|RESO|AMP|PW|FM|DRIVE"
#define ACID_FX_TYPES "OFF|CHORUS|FLANGER|PHASER|TREMOLO|AUTOPAN|REVERB|BITCRUSH|COMPRESS|EQ|DJ FILTER|RINGMOD|FREQ SHIFT|WIDENER|STUTTER|TRANCE GATE|TAPE|DUB ECHO|PITCH|WAVESHAPE|LO-FI|TRANSIENT|COMB|PUMP"

// Knobs that can be used as a matrix source or destination (continuous parameters), grouped for the menus.
// Keep kMappable, ACID_MAP_NAMES and kMapGroups in the same order; the offline test checks the counts.
constexpr int kMappable[] = {
    // FILTER
    CUTOFF, RESO, ENV_AMT, ACCENT, KEY_TRACK, F2_CUTOFF, F2_RESO, F2_ENV, F2_MIX,
    // ENVELOPE
    FE_A, FE_D, FE_S, FE_R, AE_A, AE_D, AE_S, AE_R,
    // OSC
    O1_LEVEL, O2_LEVEL, O3_LEVEL, O1_PW, O2_PW, O3_PW, O2_FINE, O3_FINE, NOISE, FM21, FM32, FM_ENV,
    UNI_DETUNE, UNI_SPREAD, TUNING, GLIDE, VOLUME, PENV_AMT, PENV_TIME,
    // LFO
    L1_RATE, L1_DEPTH, L2_RATE, L2_DEPTH,
    // FX
    D_DRIVE, D_MIX, DLY_MIX, DLY_FB, DLY_TONE,
    FX1_MIX, FX1_P1, FX1_P2, FX1_P3, FX2_MIX, FX2_P1, FX2_P2, FX2_P3,
    FX3_MIX, FX3_P1, FX3_P2, FX3_P3, FX4_MIX, FX4_P1, FX4_P2, FX4_P3,
    // DRUMS
    DR_LEVEL,
    PAD1_LVL, PAD1_PIT, PAD1_DEC, PAD1_TONE, PAD2_LVL, PAD2_PIT, PAD2_DEC, PAD2_TONE,
    PAD3_LVL, PAD3_PIT, PAD3_DEC, PAD3_TONE, PAD4_LVL, PAD4_PIT, PAD4_DEC, PAD4_TONE,
    PAD5_LVL, PAD5_PIT, PAD5_DEC, PAD5_TONE, PAD6_LVL, PAD6_PIT, PAD6_DEC, PAD6_TONE,
    PAD7_LVL, PAD7_PIT, PAD7_DEC, PAD7_TONE, PAD8_LVL, PAD8_PIT, PAD8_DEC, PAD8_TONE
};
constexpr int kMappableCount = (int) (sizeof (kMappable) / sizeof (kMappable[0]));

struct MapGroup { const char* name; int count; };
constexpr MapGroup kMapGroups[] = { { "FILTER", 9 }, { "ENVELOPE", 8 }, { "OSC", 19 }, { "LFO", 4 }, { "FX", 21 }, { "DRUMS", 33 } };

#define ACID_MAP_NAMES "CUTOFF|RESO|ENV AMT|ACCENT|KEYTRK|F2 CUT|F2 RESO|F2 ENV|F2 MIX|" \
    "F.ATK|F.DEC|F.SUS|F.REL|A.ATK|A.DEC|A.SUS|A.REL|" \
    "O1 LVL|O2 LVL|O3 LVL|O1 PW|O2 PW|O3 PW|O2 FINE|O3 FINE|NOISE|FM 2>1|FM 3>2|FM ENV|" \
    "UNI DET|UNI SPR|TUNING|GLIDE|LEVEL|P.ENV|P.TIME|" \
    "L1 RATE|L1 DEPTH|L2 RATE|L2 DEPTH|" \
    "DRIVE|DIST MIX|DLY MIX|DLY FB|DLY TONE|" \
    "FX1 MIX|FX1 P1|FX1 P2|FX1 P3|FX2 MIX|FX2 P1|FX2 P2|FX2 P3|FX3 MIX|FX3 P1|FX3 P2|FX3 P3|FX4 MIX|FX4 P1|FX4 P2|FX4 P3|" \
    "DRUM LVL|" \
    "PAD1 LVL|PAD1 PIT|PAD1 DEC|PAD1 TONE|PAD2 LVL|PAD2 PIT|PAD2 DEC|PAD2 TONE|" \
    "PAD3 LVL|PAD3 PIT|PAD3 DEC|PAD3 TONE|PAD4 LVL|PAD4 PIT|PAD4 DEC|PAD4 TONE|" \
    "PAD5 LVL|PAD5 PIT|PAD5 DEC|PAD5 TONE|PAD6 LVL|PAD6 PIT|PAD6 DEC|PAD6 TONE|" \
    "PAD7 LVL|PAD7 PIT|PAD7 DEC|PAD7 TONE|PAD8 LVL|PAD8 PIT|PAD8 DEC|PAD8 TONE"
#define ACID_MX_SRC "OFF|MACRO 1|MACRO 2|MACRO 3|MACRO 4|" ACID_MAP_NAMES
#define ACID_MX_DST "OFF|" ACID_MAP_NAMES

// the sound each pad starts with (looked up by name; the offline test checks they exist)
inline const int kDefaultPadSample[kNumPads] = {
    drumSampleIndex ("909"), drumSampleIndex ("909 SNARE"), drumSampleIndex ("909 CLAP"), drumSampleIndex ("HAT 909"),
    drumSampleIndex ("OPEN 909"), drumSampleIndex ("TOM MID"), drumSampleIndex ("COWBELL 808"), drumSampleIndex ("RIM 808") };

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
    fl (D_DRIVE,  "ddrive",  "Distortion Drive", 0.0f, 1.0f, 0.35f, 1.0f, "pct"),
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
    // ---- sequencer
    bl (SEQ_ON,     "seqon",     "Sequencer On",  false),
    bl (SEQ_LATCH,  "seqlatch",  "Seq Latch",     false),
    bl (SEQ_RETRIG, "seqretrig", "Seq Retrigger", true),
    it (SEQ_LENGTH, "seqlength", "Seq Length", 1, 16, 16, "int"),
    ch (SEQ_RATE,   "seqrate",   "Seq Rate", "1/16|1/8|1/16T|1/32", 0),
    fl (SEQ_SWING,  "seqswing",  "Seq Swing", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (SEQ_GATE,   "seqgate",   "Seq Gate",  0.1f, 1.0f, 0.6f, 1.0f, "pct"),
    fl (SEQ_EVOLVE, "seqevolve", "Seq Evolve", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    // ---- drum machine
    bl (DR_ON,    "dron",    "Drums On",        false),
    bl (DR_FREE,  "drfree",  "Drums Free Run",  false),
    bl (DR_MIDI,  "drmidi",  "Pads On Keys C1-G1", false),
    ch (DR_RATE,  "drrate",  "Drum Rate", "1/16|1/8|1/16T|1/32", 0),
    fl (DR_SWING, "drswing", "Drum Swing",      0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (DR_LEVEL, "drlevel", "Drum Level",      0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    ch (DR_ROUTE, "drroute", "Drum Routing", "THRU FX|DRY", 0),
    it (PAD1_SMP,  "pad1smp",  "Pad 1 Sound", 0, kNumDrumSamples, kDefaultPadSample[0], "int"),
    fl (PAD1_LVL,  "pad1lvl",  "Pad 1 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD1_PIT,  "pad1pit",  "Pad 1 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD1_DEC,  "pad1dec",  "Pad 1 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD1_PAN,  "pad1pan",  "Pad 1 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD1_TONE, "pad1tone", "Pad 1 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD1_CHK,  "pad1chk",  "Pad 1 Choke", 0, 3, 0, "int"),
    bl (PAD1_MUTE, "pad1mute", "Pad 1 Mute",  false),
    it (PAD2_SMP,  "pad2smp",  "Pad 2 Sound", 0, kNumDrumSamples, kDefaultPadSample[1], "int"),
    fl (PAD2_LVL,  "pad2lvl",  "Pad 2 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD2_PIT,  "pad2pit",  "Pad 2 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD2_DEC,  "pad2dec",  "Pad 2 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD2_PAN,  "pad2pan",  "Pad 2 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD2_TONE, "pad2tone", "Pad 2 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD2_CHK,  "pad2chk",  "Pad 2 Choke", 0, 3, 0, "int"),
    bl (PAD2_MUTE, "pad2mute", "Pad 2 Mute",  false),
    it (PAD3_SMP,  "pad3smp",  "Pad 3 Sound", 0, kNumDrumSamples, kDefaultPadSample[2], "int"),
    fl (PAD3_LVL,  "pad3lvl",  "Pad 3 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD3_PIT,  "pad3pit",  "Pad 3 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD3_DEC,  "pad3dec",  "Pad 3 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD3_PAN,  "pad3pan",  "Pad 3 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD3_TONE, "pad3tone", "Pad 3 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD3_CHK,  "pad3chk",  "Pad 3 Choke", 0, 3, 0, "int"),
    bl (PAD3_MUTE, "pad3mute", "Pad 3 Mute",  false),
    it (PAD4_SMP,  "pad4smp",  "Pad 4 Sound", 0, kNumDrumSamples, kDefaultPadSample[3], "int"),
    fl (PAD4_LVL,  "pad4lvl",  "Pad 4 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD4_PIT,  "pad4pit",  "Pad 4 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD4_DEC,  "pad4dec",  "Pad 4 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD4_PAN,  "pad4pan",  "Pad 4 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD4_TONE, "pad4tone", "Pad 4 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD4_CHK,  "pad4chk",  "Pad 4 Choke", 0, 3, 0, "int"),
    bl (PAD4_MUTE, "pad4mute", "Pad 4 Mute",  false),
    it (PAD5_SMP,  "pad5smp",  "Pad 5 Sound", 0, kNumDrumSamples, kDefaultPadSample[4], "int"),
    fl (PAD5_LVL,  "pad5lvl",  "Pad 5 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD5_PIT,  "pad5pit",  "Pad 5 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD5_DEC,  "pad5dec",  "Pad 5 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD5_PAN,  "pad5pan",  "Pad 5 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD5_TONE, "pad5tone", "Pad 5 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD5_CHK,  "pad5chk",  "Pad 5 Choke", 0, 3, 0, "int"),
    bl (PAD5_MUTE, "pad5mute", "Pad 5 Mute",  false),
    it (PAD6_SMP,  "pad6smp",  "Pad 6 Sound", 0, kNumDrumSamples, kDefaultPadSample[5], "int"),
    fl (PAD6_LVL,  "pad6lvl",  "Pad 6 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD6_PIT,  "pad6pit",  "Pad 6 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD6_DEC,  "pad6dec",  "Pad 6 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD6_PAN,  "pad6pan",  "Pad 6 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD6_TONE, "pad6tone", "Pad 6 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD6_CHK,  "pad6chk",  "Pad 6 Choke", 0, 3, 0, "int"),
    bl (PAD6_MUTE, "pad6mute", "Pad 6 Mute",  false),
    it (PAD7_SMP,  "pad7smp",  "Pad 7 Sound", 0, kNumDrumSamples, kDefaultPadSample[6], "int"),
    fl (PAD7_LVL,  "pad7lvl",  "Pad 7 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD7_PIT,  "pad7pit",  "Pad 7 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD7_DEC,  "pad7dec",  "Pad 7 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD7_PAN,  "pad7pan",  "Pad 7 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD7_TONE, "pad7tone", "Pad 7 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD7_CHK,  "pad7chk",  "Pad 7 Choke", 0, 3, 0, "int"),
    bl (PAD7_MUTE, "pad7mute", "Pad 7 Mute",  false),
    it (PAD8_SMP,  "pad8smp",  "Pad 8 Sound", 0, kNumDrumSamples, kDefaultPadSample[7], "int"),
    fl (PAD8_LVL,  "pad8lvl",  "Pad 8 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD8_PIT,  "pad8pit",  "Pad 8 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD8_DEC,  "pad8dec",  "Pad 8 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD8_PAN,  "pad8pan",  "Pad 8 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD8_TONE, "pad8tone", "Pad 8 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    it (PAD8_CHK,  "pad8chk",  "Pad 8 Choke", 0, 3, 0, "int"),
    bl (PAD8_MUTE, "pad8mute", "Pad 8 Mute",  false),
    // ---- generator
    ch (GEN_MODE,    "genmode",    "Gen Mode", "RANDOM|EUCLID", 0),
    it (GEN_HITS,    "genhits",    "Gen Euclid Hits", 1, 16, 5, "int"),
    it (GEN_ROT,     "genrot",     "Gen Euclid Rotate", 0, 15, 0, "int"),
    fl (GEN_DENSITY, "gendensity", "Gen Density", 0.1f, 1.0f, 0.7f, 1.0f, "pct"),
    fl (GEN_ACCENT,  "genaccent",  "Gen Accent",  0.0f, 1.0f, 0.25f, 1.0f, "pct"),
    fl (GEN_SLIDE,   "genslide",   "Gen Slide",   0.0f, 1.0f, 0.2f, 1.0f, "pct"),
    fl (GEN_LOCKS,   "genlocks",   "Gen Cutoff Locks", 0.0f, 1.0f, 0.25f, 1.0f, "pct"),
    ch (GEN_SCALE,   "genscale",   "Gen Scale", "MINOR|PHRYG|PENTA|BLUES|CHROM", 0),
    ch (GEN_RANGE,   "genrange",   "Gen Range", "1 OCT|2 OCT|3 OCT", 1),
    // ---- globals
    fl (RAND_AMT, "randamt", "Randomise Amount", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (MORPH,    "morph",   "Morph",             0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO1,   "macro1",  "Macro 1",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO2,   "macro2",  "Macro 2",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO3,   "macro3",  "Macro 3",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO4,   "macro4",  "Macro 4",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
};

#undef ACID_WAVES
#undef ACID_LFO_SHAPES
#undef ACID_LFO_DIVS
#undef ACID_LFO_DESTS
#undef ACID_FILTER_TYPES
#undef ACID_FX_TYPES
#undef ACID_MAP_NAMES
#undef ACID_MX_SRC
#undef ACID_MX_DST

// quarter notes per LFO cycle for each division choice
inline double lfoDivisionQuarters (int i)
{
    static const double q[] = { 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 1.0 / 3.0, 1.0 / 6.0 };
    return q[i < 0 ? 0 : (i > 7 ? 7 : i)];
}

// quarter notes per delay time choice
inline double delayTimeQuarters (int i)
{
    static const double q[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return q[i < 0 ? 0 : (i > 5 ? 5 : i)];
}

// step length (quarter notes) for each sequencer rate choice
inline double seqRateQuarters (int i)
{
    static const double q[] = { 0.25, 0.5, 1.0 / 6.0, 0.125 };
    return q[i < 0 ? 0 : (i > 3 ? 3 : i)];
}

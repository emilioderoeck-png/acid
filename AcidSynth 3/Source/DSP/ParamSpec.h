#pragma once
// Single source of truth for every parameter. No JUCE dependency, so the JUCE layout,
// the presets, the randomiser, the morph and the offline tests all share this table.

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
    // ---- modulation matrix: 8 slots, each "source knob -> destination knob" (part of the sound)
    MX1_SRC, MX1_DST, MX1_AMT, MX2_SRC, MX2_DST, MX2_AMT, MX3_SRC, MX3_DST, MX3_AMT, MX4_SRC, MX4_DST, MX4_AMT,
    MX5_SRC, MX5_DST, MX5_AMT, MX6_SRC, MX6_DST, MX6_AMT, MX7_SRC, MX7_DST, MX7_AMT, MX8_SRC, MX8_DST, MX8_AMT,
    // ---- sequencer (everything from SEQ_ON up to GEN_MODE is stored in presets)
    SEQ_ON, SEQ_LATCH, SEQ_RETRIG, SEQ_LENGTH, SEQ_RATE, SEQ_SWING, SEQ_GATE, SEQ_EVOLVE,
    // ---- generator
    GEN_MODE, GEN_HITS, GEN_ROT, GEN_DENSITY, GEN_ACCENT, GEN_SLIDE, GEN_LOCKS, GEN_SCALE, GEN_RANGE,
    // ---- globals
    RAND_AMT, MORPH,
    MACRO1, MACRO2, MACRO3, MACRO4,    // global performance knobs: not part of a scene or a preset
    P_COUNT
};

constexpr int kNumMatrixSlots = 8;
constexpr int kNumMacros = 4;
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

// Knobs that can be used as a matrix source or destination (continuous sound parameters).
// Keep kMappable and ACID_MAP_NAMES in the same order; the offline test checks the counts.
constexpr int kMappable[] = {
    CUTOFF, RESO, ENV_AMT, ACCENT, KEY_TRACK, O1_LEVEL, O2_LEVEL, O3_LEVEL, O1_PW, O2_PW, O3_PW,
    O2_FINE, O3_FINE, NOISE, FM21, FM32, FM_ENV, UNI_DETUNE, UNI_SPREAD, TUNING, GLIDE, VOLUME,
    PENV_AMT, PENV_TIME, FE_A, FE_D, FE_S, FE_R, AE_A, AE_D, AE_S, AE_R,
    L1_RATE, L1_DEPTH, L2_RATE, L2_DEPTH, D_DRIVE, D_MIX, DLY_MIX, DLY_FB, DLY_TONE,
    F2_CUTOFF, F2_RESO, F2_ENV, F2_MIX
};
constexpr int kMappableCount = (int) (sizeof (kMappable) / sizeof (kMappable[0]));

#define ACID_MAP_NAMES "CUTOFF|RESO|ENV AMT|ACCENT|KEYTRK|O1 LVL|O2 LVL|O3 LVL|O1 PW|O2 PW|O3 PW|" \
    "O2 FINE|O3 FINE|NOISE|FM 2>1|FM 3>2|FM ENV|UNI DET|UNI SPR|TUNING|GLIDE|LEVEL|" \
    "P.ENV|P.TIME|F.ATK|F.DEC|F.SUS|F.REL|A.ATK|A.DEC|A.SUS|A.REL|" \
    "L1 RATE|L1 DEPTH|L2 RATE|L2 DEPTH|DRIVE|DIST MIX|DLY MIX|DLY FB|DLY TONE|" \
    "F2 CUT|F2 RESO|F2 ENV|F2 MIX"
#define ACID_MX_SRC "OFF|MACRO 1|MACRO 2|MACRO 3|MACRO 4|" ACID_MAP_NAMES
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

#pragma once
// HEARTBREAK parameter table: the single source of truth for every drum-machine parameter. Same shape as the ACIDsquared
// table (see ParamSpec.h), so the matrix, morph, presets and widgets are shared. No JUCE dependency.

#include "CommonParams.h"
#include "DrumLibrary.h"

enum P : int
{
    // ---- eight pads: sound, level, pitch, decay, pan, tone, drive, choke group, mute
    PAD1_SMP, PAD1_LVL, PAD1_PIT, PAD1_DEC, PAD1_PAN, PAD1_TONE, PAD1_DRV, PAD1_CHK, PAD1_MUTE,
    PAD2_SMP, PAD2_LVL, PAD2_PIT, PAD2_DEC, PAD2_PAN, PAD2_TONE, PAD2_DRV, PAD2_CHK, PAD2_MUTE,
    PAD3_SMP, PAD3_LVL, PAD3_PIT, PAD3_DEC, PAD3_PAN, PAD3_TONE, PAD3_DRV, PAD3_CHK, PAD3_MUTE,
    PAD4_SMP, PAD4_LVL, PAD4_PIT, PAD4_DEC, PAD4_PAN, PAD4_TONE, PAD4_DRV, PAD4_CHK, PAD4_MUTE,
    PAD5_SMP, PAD5_LVL, PAD5_PIT, PAD5_DEC, PAD5_PAN, PAD5_TONE, PAD5_DRV, PAD5_CHK, PAD5_MUTE,
    PAD6_SMP, PAD6_LVL, PAD6_PIT, PAD6_DEC, PAD6_PAN, PAD6_TONE, PAD6_DRV, PAD6_CHK, PAD6_MUTE,
    PAD7_SMP, PAD7_LVL, PAD7_PIT, PAD7_DEC, PAD7_PAN, PAD7_TONE, PAD7_DRV, PAD7_CHK, PAD7_MUTE,
    PAD8_SMP, PAD8_LVL, PAD8_PIT, PAD8_DEC, PAD8_PAN, PAD8_TONE, PAD8_DRV, PAD8_CHK, PAD8_MUTE,
    // ---- bus filters (the same 30 filter types as the synth)
    F_TYPE, CUTOFF, RESO, F_MIX,
    F2_TYPE, F2_CUTOFF, F2_RESO, F2_MIX, F2_ROUTE,
    // ---- LFOs
    L1_SHAPE, L1_RATE, L1_SYNC, L1_DIV, L1_DEPTH, L1_DEST,
    L2_SHAPE, L2_RATE, L2_SYNC, L2_DIV, L2_DEPTH, L2_DEST,
    // ---- distortion + delay
    D_TYPE, D_DRIVE, D_MIX,
    DLY_MIX, DLY_TIME, DLY_FB, DLY_TONE,
    // ---- effects rack
    FX1_TYPE, FX1_MIX, FX1_P1, FX1_P2, FX1_P3,
    FX2_TYPE, FX2_MIX, FX2_P1, FX2_P2, FX2_P3,
    FX3_TYPE, FX3_MIX, FX3_P1, FX3_P2, FX3_P3,
    FX4_TYPE, FX4_MIX, FX4_P1, FX4_P2, FX4_P3,
    // ---- master (before the bus effects, like a mixer fader feeding an effects chain)
    DR_LEVEL,
    // ---- modulation matrix
    MX1_SRC, MX1_DST, MX1_AMT, MX2_SRC, MX2_DST, MX2_AMT, MX3_SRC, MX3_DST, MX3_AMT, MX4_SRC, MX4_DST, MX4_AMT,
    MX5_SRC, MX5_DST, MX5_AMT, MX6_SRC, MX6_DST, MX6_AMT, MX7_SRC, MX7_DST, MX7_AMT, MX8_SRC, MX8_DST, MX8_AMT,
    MX9_SRC, MX9_DST, MX9_AMT, MX10_SRC, MX10_DST, MX10_AMT, MX11_SRC, MX11_DST, MX11_AMT, MX12_SRC, MX12_DST, MX12_AMT,
    MX13_SRC, MX13_DST, MX13_AMT, MX14_SRC, MX14_DST, MX14_AMT, MX15_SRC, MX15_DST, MX15_AMT, MX16_SRC, MX16_DST, MX16_AMT,
    // ---- sequencer settings stored in presets
    DR_RATE, DR_SWING,
    // ---- transport behaviour (not stored in presets)
    DR_ON, DR_FREE,
    // ---- globals
    RAND_AMT,
    MACRO1, MACRO2, MACRO3, MACRO4,
    P_COUNT
};

constexpr int kNumMatrixSlots = 16;
constexpr int kNumMacros = 4;
constexpr int kFxStride = FX2_TYPE - FX1_TYPE;      // 5 parameters per slot
constexpr int kPadStride = PAD2_SMP - PAD1_SMP;     // 9 parameters per pad
constexpr int kSoundEnd = DR_RATE;   // params [0, kSoundEnd) are "the kit": morph + randomiser act on these
constexpr int kSeqEnd   = DR_ON;     // params [0, kSeqEnd) are stored in factory presets

#define ACID_LFO_DESTS "OFF|CUTOFF|PITCH|RESO|LEVEL|PAN|DRIVE|F2 CUT"

// Knobs that can be used as a matrix source or destination, grouped for the menus.
// Keep kMappable, ACID_MAP_NAMES and kMapGroups in the same order; the offline test checks the counts.
constexpr int kMappable[] = {
    // FILTER
    CUTOFF, RESO, F_MIX, F2_CUTOFF, F2_RESO, F2_MIX,
    // LFO
    L1_RATE, L1_DEPTH, L2_RATE, L2_DEPTH,
    // FX
    D_DRIVE, D_MIX, DLY_MIX, DLY_FB, DLY_TONE,
    FX1_MIX, FX1_P1, FX1_P2, FX1_P3, FX2_MIX, FX2_P1, FX2_P2, FX2_P3,
    FX3_MIX, FX3_P1, FX3_P2, FX3_P3, FX4_MIX, FX4_P1, FX4_P2, FX4_P3, DR_LEVEL,
    // PADS
    PAD1_LVL, PAD1_PIT, PAD1_DEC, PAD1_TONE, PAD1_DRV, PAD1_PAN,
    PAD2_LVL, PAD2_PIT, PAD2_DEC, PAD2_TONE, PAD2_DRV, PAD2_PAN,
    PAD3_LVL, PAD3_PIT, PAD3_DEC, PAD3_TONE, PAD3_DRV, PAD3_PAN,
    PAD4_LVL, PAD4_PIT, PAD4_DEC, PAD4_TONE, PAD4_DRV, PAD4_PAN,
    PAD5_LVL, PAD5_PIT, PAD5_DEC, PAD5_TONE, PAD5_DRV, PAD5_PAN,
    PAD6_LVL, PAD6_PIT, PAD6_DEC, PAD6_TONE, PAD6_DRV, PAD6_PAN,
    PAD7_LVL, PAD7_PIT, PAD7_DEC, PAD7_TONE, PAD7_DRV, PAD7_PAN,
    PAD8_LVL, PAD8_PIT, PAD8_DEC, PAD8_TONE, PAD8_DRV, PAD8_PAN,
};
constexpr int kMappableCount = (int) (sizeof (kMappable) / sizeof (kMappable[0]));

constexpr MapGroup kMapGroups[] = { { "FILTER", 6 }, { "LFO", 4 }, { "FX", 22 }, { "PAD 1", 6 }, { "PAD 2", 6 }, { "PAD 3", 6 }, { "PAD 4", 6 }, { "PAD 5", 6 }, { "PAD 6", 6 }, { "PAD 7", 6 }, { "PAD 8", 6 } };

#define ACID_MAP_NAMES "CUTOFF|RESO|FILT MIX|F2 CUT|F2 RESO|F2 MIX|" \
    "L1 RATE|L1 DEPTH|L2 RATE|L2 DEPTH|" \
    "DRIVE|DIST MIX|DLY MIX|DLY FB|DLY TONE|" \
    "FX1 MIX|FX1 P1|FX1 P2|FX1 P3|FX2 MIX|FX2 P1|FX2 P2|FX2 P3|FX3 MIX|FX3 P1|FX3 P2|FX3 P3|FX4 MIX|FX4 P1|FX4 P2|FX4 P3|DRUM LVL|" \
    "PAD1 LVL|PAD1 PIT|PAD1 DEC|PAD1 TONE|PAD1 DRV|PAD1 PAN|" \
    "PAD2 LVL|PAD2 PIT|PAD2 DEC|PAD2 TONE|PAD2 DRV|PAD2 PAN|" \
    "PAD3 LVL|PAD3 PIT|PAD3 DEC|PAD3 TONE|PAD3 DRV|PAD3 PAN|" \
    "PAD4 LVL|PAD4 PIT|PAD4 DEC|PAD4 TONE|PAD4 DRV|PAD4 PAN|" \
    "PAD5 LVL|PAD5 PIT|PAD5 DEC|PAD5 TONE|PAD5 DRV|PAD5 PAN|" \
    "PAD6 LVL|PAD6 PIT|PAD6 DEC|PAD6 TONE|PAD6 DRV|PAD6 PAN|" \
    "PAD7 LVL|PAD7 PIT|PAD7 DEC|PAD7 TONE|PAD7 DRV|PAD7 PAN|" \
    "PAD8 LVL|PAD8 PIT|PAD8 DEC|PAD8 TONE|PAD8 DRV|PAD8 PAN"
#define ACID_MX_SRC "OFF|MACRO 1|MACRO 2|MACRO 3|MACRO 4|" ACID_MAP_NAMES
#define ACID_MX_DST "OFF|" ACID_MAP_NAMES

// the sound each pad starts with (looked up by name; the offline test checks they exist)
inline const int kDefaultPadSample[kNumPads] = {
    drumSampleIndex ("909"), drumSampleIndex ("909 SNARE"), drumSampleIndex ("909 CLAP"), drumSampleIndex ("HAT 909"),
    drumSampleIndex ("OPEN 909"), drumSampleIndex ("TOM MID"), drumSampleIndex ("COWBELL 808"), drumSampleIndex ("RIM 808") };

inline const ParamSpec kSpecs[P_COUNT] = {
    // ---- pads
    it (PAD1_SMP,  "pad1smp",  "Pad 1 Sound", 0, kNumDrumSamples, kDefaultPadSample[0], "int"),
    fl (PAD1_LVL,  "pad1lvl",  "Pad 1 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD1_PIT,  "pad1pit",  "Pad 1 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD1_DEC,  "pad1dec",  "Pad 1 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD1_PAN,  "pad1pan",  "Pad 1 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD1_TONE, "pad1tone", "Pad 1 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD1_DRV,  "pad1drv",  "Pad 1 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD1_CHK,  "pad1chk",  "Pad 1 Choke", 0, 3, 0, "int"),
    bl (PAD1_MUTE, "pad1mute", "Pad 1 Mute",  false),
    it (PAD2_SMP,  "pad2smp",  "Pad 2 Sound", 0, kNumDrumSamples, kDefaultPadSample[1], "int"),
    fl (PAD2_LVL,  "pad2lvl",  "Pad 2 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD2_PIT,  "pad2pit",  "Pad 2 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD2_DEC,  "pad2dec",  "Pad 2 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD2_PAN,  "pad2pan",  "Pad 2 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD2_TONE, "pad2tone", "Pad 2 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD2_DRV,  "pad2drv",  "Pad 2 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD2_CHK,  "pad2chk",  "Pad 2 Choke", 0, 3, 0, "int"),
    bl (PAD2_MUTE, "pad2mute", "Pad 2 Mute",  false),
    it (PAD3_SMP,  "pad3smp",  "Pad 3 Sound", 0, kNumDrumSamples, kDefaultPadSample[2], "int"),
    fl (PAD3_LVL,  "pad3lvl",  "Pad 3 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD3_PIT,  "pad3pit",  "Pad 3 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD3_DEC,  "pad3dec",  "Pad 3 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD3_PAN,  "pad3pan",  "Pad 3 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD3_TONE, "pad3tone", "Pad 3 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD3_DRV,  "pad3drv",  "Pad 3 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD3_CHK,  "pad3chk",  "Pad 3 Choke", 0, 3, 0, "int"),
    bl (PAD3_MUTE, "pad3mute", "Pad 3 Mute",  false),
    it (PAD4_SMP,  "pad4smp",  "Pad 4 Sound", 0, kNumDrumSamples, kDefaultPadSample[3], "int"),
    fl (PAD4_LVL,  "pad4lvl",  "Pad 4 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD4_PIT,  "pad4pit",  "Pad 4 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD4_DEC,  "pad4dec",  "Pad 4 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD4_PAN,  "pad4pan",  "Pad 4 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD4_TONE, "pad4tone", "Pad 4 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD4_DRV,  "pad4drv",  "Pad 4 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD4_CHK,  "pad4chk",  "Pad 4 Choke", 0, 3, 0, "int"),
    bl (PAD4_MUTE, "pad4mute", "Pad 4 Mute",  false),
    it (PAD5_SMP,  "pad5smp",  "Pad 5 Sound", 0, kNumDrumSamples, kDefaultPadSample[4], "int"),
    fl (PAD5_LVL,  "pad5lvl",  "Pad 5 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD5_PIT,  "pad5pit",  "Pad 5 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD5_DEC,  "pad5dec",  "Pad 5 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD5_PAN,  "pad5pan",  "Pad 5 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD5_TONE, "pad5tone", "Pad 5 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD5_DRV,  "pad5drv",  "Pad 5 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD5_CHK,  "pad5chk",  "Pad 5 Choke", 0, 3, 0, "int"),
    bl (PAD5_MUTE, "pad5mute", "Pad 5 Mute",  false),
    it (PAD6_SMP,  "pad6smp",  "Pad 6 Sound", 0, kNumDrumSamples, kDefaultPadSample[5], "int"),
    fl (PAD6_LVL,  "pad6lvl",  "Pad 6 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD6_PIT,  "pad6pit",  "Pad 6 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD6_DEC,  "pad6dec",  "Pad 6 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD6_PAN,  "pad6pan",  "Pad 6 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD6_TONE, "pad6tone", "Pad 6 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD6_DRV,  "pad6drv",  "Pad 6 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD6_CHK,  "pad6chk",  "Pad 6 Choke", 0, 3, 0, "int"),
    bl (PAD6_MUTE, "pad6mute", "Pad 6 Mute",  false),
    it (PAD7_SMP,  "pad7smp",  "Pad 7 Sound", 0, kNumDrumSamples, kDefaultPadSample[6], "int"),
    fl (PAD7_LVL,  "pad7lvl",  "Pad 7 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD7_PIT,  "pad7pit",  "Pad 7 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD7_DEC,  "pad7dec",  "Pad 7 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD7_PAN,  "pad7pan",  "Pad 7 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD7_TONE, "pad7tone", "Pad 7 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD7_DRV,  "pad7drv",  "Pad 7 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD7_CHK,  "pad7chk",  "Pad 7 Choke", 0, 3, 0, "int"),
    bl (PAD7_MUTE, "pad7mute", "Pad 7 Mute",  false),
    it (PAD8_SMP,  "pad8smp",  "Pad 8 Sound", 0, kNumDrumSamples, kDefaultPadSample[7], "int"),
    fl (PAD8_LVL,  "pad8lvl",  "Pad 8 Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
    fl (PAD8_PIT,  "pad8pit",  "Pad 8 Pitch", -12.0f, 12.0f, 0.0f, 1.0f, "st"),
    fl (PAD8_DEC,  "pad8dec",  "Pad 8 Decay", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD8_PAN,  "pad8pan",  "Pad 8 Pan",   -1.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (PAD8_TONE, "pad8tone", "Pad 8 Tone",  0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (PAD8_DRV,  "pad8drv",  "Pad 8 Drive", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    it (PAD8_CHK,  "pad8chk",  "Pad 8 Choke", 0, 3, 0, "int"),
    bl (PAD8_MUTE, "pad8mute", "Pad 8 Mute",  false),
    // ---- bus filter 1
    ch (F_TYPE,   "ftype",   "Filter Type", ACID_FILTER_TYPES, 0),
    fl (CUTOFF,   "cutoff",  "Cutoff",     20.0f, 16000.0f, 1800.0f, 0.3f, "hz"),
    fl (RESO,     "resonance","Resonance", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    fl (F_MIX,    "fmix",    "Filter Mix", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    // ---- bus filter 2
    ch (F2_TYPE,  "f2type",  "Filter 2 Type", ACID_FILTER_TYPES, 3),
    fl (F2_CUTOFF,"f2cutoff","Filter 2 Cutoff", 40.0f, 16000.0f, 200.0f, 0.3f, "hz"),
    fl (F2_RESO,  "f2reso",  "Filter 2 Resonance", 0.0f, 1.0f, 0.2f, 1.0f, "pct"),
    fl (F2_MIX,   "f2mix",   "Filter 2 Mix", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    ch (F2_ROUTE, "f2route", "Filter 2 Routing", "SERIAL|PARALLEL", 0),
    // ---- LFO 1
    ch (L1_SHAPE, "l1shape", "LFO1 Shape", ACID_LFO_SHAPES, 0),
    fl (L1_RATE,  "l1rate",  "LFO1 Rate",  0.05f, 30.0f, 2.0f, 0.4f, "hz"),
    bl (L1_SYNC,  "l1sync",  "LFO1 Sync",  true),
    ch (L1_DIV,   "l1div",   "LFO1 Division", ACID_LFO_DIVS, 3),
    fl (L1_DEPTH, "l1depth", "LFO1 Depth", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    ch (L1_DEST,  "l1dest",  "LFO1 Dest",  ACID_LFO_DESTS, 0),
    // ---- LFO 2
    ch (L2_SHAPE, "l2shape", "LFO2 Shape", ACID_LFO_SHAPES, 1),
    fl (L2_RATE,  "l2rate",  "LFO2 Rate",  0.05f, 30.0f, 5.0f, 0.4f, "hz"),
    bl (L2_SYNC,  "l2sync",  "LFO2 Sync",  true),
    ch (L2_DIV,   "l2div",   "LFO2 Division", ACID_LFO_DIVS, 4),
    fl (L2_DEPTH, "l2depth", "LFO2 Depth", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    ch (L2_DEST,  "l2dest",  "LFO2 Dest",  ACID_LFO_DESTS, 0),
    // ---- distortion
    ch (D_TYPE,   "dtype",   "Distortion Type", ACID_DIST_TYPES, 0),
    fl (D_DRIVE,  "ddrive",  "Distortion Drive", 0.0f, 1.0f, 0.3f, 1.0f, "pct"),
    fl (D_MIX,    "dmix",    "Distortion Mix",   0.0f, 1.0f, 1.0f,  1.0f, "pct"),
    // ---- delay
    fl (DLY_MIX,  "dlymix",  "Delay Mix",  0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    ch (DLY_TIME, "dlytime", "Delay Time", ACID_DELAY_TIMES, 2),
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
    // ---- master
    fl (DR_LEVEL, "drlevel", "Level", 0.0f, 1.0f, 0.8f, 1.0f, "pct"),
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
    ch (DR_RATE,  "drrate",  "Seq Rate", ACID_SEQ_RATES, 0),
    fl (DR_SWING, "drswing", "Seq Swing", 0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    bl (DR_ON,    "dron",    "Sequencer On",  true),
    bl (DR_FREE,  "drfree",  "Free Run (no transport)", false),
    // ---- globals
    fl (RAND_AMT, "randamt", "Randomise Amount", 0.0f, 1.0f, 1.0f, 1.0f, "pct"),
    fl (MACRO1,   "macro1",  "Macro 1",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO2,   "macro2",  "Macro 2",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO3,   "macro3",  "Macro 3",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
    fl (MACRO4,   "macro4",  "Macro 4",           0.0f, 1.0f, 0.0f, 1.0f, "pct"),
};

#undef ACID_LFO_DESTS
#undef ACID_MAP_NAMES
#undef ACID_MX_SRC
#undef ACID_MX_DST

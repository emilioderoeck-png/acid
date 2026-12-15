#pragma once
// Factory presets. Each one is a line of text:   CATEGORY/NAME/PATTERN/id=value id=value ...
//   - id is a parameter id from ParamSpec.h (cutoff, resonance, f2type, ...)
//   - value is a number in real units, or the name of a choice (SAW, LP24, COMB_+ ...; underscores stand for spaces)
//   - PATTERN is a factory pattern number, or - to keep the current pattern
// Anything not named stays at its default. A line that does not parse is reported by presetdata::errors()
// and checked by the offline tests. No JUCE dependency.

#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>
#include "ParamSpec.h"

struct PresetValue { int idx; float value; };

struct Preset
{
    std::string name, category;
    std::vector<PresetValue> values;
    int pattern = -1;        // factory pattern index, or -1 to keep the current pattern
};

namespace presetdata
{
    inline const std::vector<const char*>& lines()
    {
        static const std::vector<const char*> l = {
            "INIT/INIT/-/",

            // =============================================================== ACID
            "ACID/CLASSIC 303/0/o1wave=SAW cutoff=500 resonance=0.7 envamt=0.7 fenvd=0.28 accent=0.8 dtype=SOFT ddrive=0.35 volume=0.31",
            "ACID/CHICAGO 87/0/o1wave=SAW cutoff=560 resonance=0.62 envamt=0.62 fenvd=0.34 accent=0.7 glide=80 dtype=SOFT ddrive=0.28 seqgate=0.5 volume=0.32",
            "ACID/SQUARE BITE/1/o1wave=SQR cutoff=450 resonance=0.75 envamt=0.75 fenvd=0.22 accent=0.8 dtype=SOFT ddrive=0.45 volume=0.28",
            "ACID/SQUELCH/4/o1wave=SAW cutoff=350 resonance=0.88 envamt=0.95 fenvd=0.18 accent=1 dtype=HARD ddrive=0.3 volume=0.37",
            "ACID/WAREHOUSE 4AM/8/o1wave=SAW o2wave=SQR o2level=0.4 o2oct=-1 cutoff=380 resonance=0.82 envamt=0.85 fenvd=0.24 accent=1 dtype=HARD ddrive=0.5 dlymix=0.25 dlytime=1/8D dlyfb=0.4 volume=0.36",
            "ACID/BASEMENT SQUELCH/6/o1wave=SAW cutoff=300 resonance=0.9 envamt=0.95 fenvd=0.16 accent=0.9 glide=90 dtype=TUBE ddrive=0.55 volume=0.32",
            "ACID/RUSTY NAIL/2/o1wave=SAW cutoff=600 resonance=0.7 envamt=0.7 fenvd=0.25 accent=0.9 dtype=CRUSH ddrive=0.5 dmix=0.6 volume=0.5",
            "ACID/TIN CAN/10/o1wave=SQR o1pw=0.3 ftype=BP12 cutoff=900 resonance=0.7 envamt=0.6 fenvd=0.2 accent=0.8 dtype=SOFT ddrive=0.4 volume=0.45",
            "ACID/PHASE SHIFT/0/o1wave=SAW cutoff=420 resonance=0.8 envamt=0.8 fenvd=0.2 accent=0.9 dtype=SOFT ddrive=0.4 f2type=PHASER_8 f2cutoff=900 f2reso=0.6 f2env=0.3 f2mix=0.7 f2route=SERIAL volume=0.36",
            "ACID/VOWEL ACID/9/o1wave=SAW cutoff=800 resonance=0.5 envamt=0.5 fenvd=0.3 accent=0.8 dtype=SOFT ddrive=0.4 f2type=VOWEL f2cutoff=600 f2reso=0.6 f2env=0.6 f2mix=0.8 f2route=SERIAL volume=0.37",
            "ACID/LIQUID SPINE/14/o1wave=SAW ftype=LP24 cutoff=420 resonance=0.75 envamt=0.7 fenvd=0.3 dtype=SOFT ddrive=0.3 f2type=COMB_+ f2cutoff=220 f2reso=0.5 f2mix=0.4 f2route=PARALLEL volume=0.33",
            "ACID/SLIME TIME/5/o1wave=SAW ftype=LP_MS20 cutoff=500 resonance=0.8 envamt=0.5 fenvd=0.3 l1shape=TRI l1rate=0.7 l1dest=CUTOFF l1depth=0.4 dtype=SOFT ddrive=0.3 volume=0.29",
            "ACID/RAINY ACID/3/o1wave=SAW o2wave=TRI o2level=0.4 cutoff=700 resonance=0.6 envamt=0.6 fenvd=0.3 dtype=SOFT ddrive=0.3 dlymix=0.4 dlytime=1/4D dlyfb=0.55 dlytone=0.4 volume=0.28",
            "ACID/ACID TONGUE/13/o1wave=SAW cutoff=600 resonance=0.8 envamt=0.7 fenvd=0.25 accent=0.85 dtype=SOFT ddrive=0.4 f2type=NOTCH_2 f2cutoff=1400 f2reso=0.7 f2env=0.7 f2mix=0.7 f2route=SERIAL volume=0.31",
            "ACID/DIRTY SOCKS/7/o1wave=SAW o2wave=SQR o2level=0.6 o2fine=12 cutoff=480 resonance=0.72 envamt=0.7 fenvd=0.25 dtype=FOLD ddrive=0.5 volume=0.38",
            "ACID/SCREAMER/18/o1wave=SAW ftype=SCREAM cutoff=700 resonance=0.8 envamt=0.6 fenvd=0.2 accent=0.9 dtype=OFF volume=0.4",
            "ACID/RING OF FIRE/17/o1wave=SAW cutoff=520 resonance=0.75 envamt=0.7 fenvd=0.22 dtype=SOFT ddrive=0.4 f2type=RINGMOD f2cutoff=210 f2reso=0.5 f2mix=0.35 f2route=SERIAL volume=0.33",
            "ACID/FLANGE FLOOD/20/o1wave=SAW cutoff=500 resonance=0.7 envamt=0.7 fenvd=0.3 accent=0.8 dtype=SOFT ddrive=0.3 f2type=FLANGE_+ f2cutoff=600 f2reso=0.7 f2mix=0.5 f2route=PARALLEL volume=0.32",
            "ACID/PIPE DREAM/19/o1wave=SAW ftype=BP24 cutoff=600 resonance=0.8 envamt=0.5 fenvd=0.3 glide=110 dtype=SOFT ddrive=0.3 volume=0.63",
            "ACID/NEON SLIDE/19/o1wave=SAW cutoff=520 resonance=0.7 envamt=0.65 fenvd=0.3 glide=160 dtype=SOFT ddrive=0.3 dlymix=0.2 dlytime=1/8D volume=0.32",
            "ACID/STEEL ACID/4/o1wave=SAW ftype=LP_MS20 cutoff=450 resonance=0.7 envamt=0.8 fenvd=0.25 accent=0.9 dtype=HARD ddrive=0.4 volume=0.35",
            "ACID/DRIPPING TAP/18/o1wave=SAW cutoff=380 resonance=0.85 envamt=0.3 fenvd=0.2 l1shape=S&H l1rate=7 l1dest=CUTOFF l1depth=0.35 dtype=SOFT ddrive=0.3 volume=0.3",

            // =============================================================== BASS
            "BASS/DEEP SUB/-/o1wave=SINE o2wave=TRI o2level=0.5 o2oct=-1 ftype=LP24 cutoff=280 resonance=0.1 envamt=0 aenvd=0.4 aenvs=0.9 aenvr=0.15 dtype=TUBE ddrive=0.15 volume=0.34",
            "BASS/REESE/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=18 o3wave=SAW o3level=0.8 o3oct=-1 o3fine=-14 ftype=LP24 cutoff=600 resonance=0.25 envamt=0.25 fenvd=0.6 fenvs=0.35 aenvr=0.1 l1shape=SINE l1rate=0.35 l1dest=CUTOFF l1depth=0.35 dtype=SOFT ddrive=0.5 volume=0.3",
            "BASS/FM BASS/-/o1wave=SINE o2wave=SINE o2level=0 fm21=0.35 fmenv=0.8 penvamt=12 penvtime=0.05 ftype=LP24 cutoff=4000 resonance=0 envamt=0 fenvd=0.25 aenvd=0.35 aenvs=0.6 aenvr=0.12 dtype=SOFT ddrive=0.2 volume=0.32",
            "BASS/ROLLING BASS/4/o1wave=SQR o2wave=SAW o2level=0.7 o2oct=-1 ftype=LP24 cutoff=260 resonance=0.4 envamt=0.6 fenvd=0.2 dtype=TUBE ddrive=0.4 seqon=1 volume=0.34",
            "BASS/WOBBLE/-/o1wave=SAW o2wave=SQR o2level=0.6 o2oct=-1 ftype=LP24 cutoff=220 resonance=0.55 envamt=0 l1shape=SINE l1sync=1 l1div=1/8 l1dest=CUTOFF l1depth=0.75 dtype=SOFT ddrive=0.55 volume=0.3",
            "BASS/TUBE THUMP/-/o1wave=SINE o2wave=SQR o2level=0.35 o2oct=-1 ftype=LP18_303 cutoff=420 resonance=0.2 envamt=0.4 fenvd=0.15 aenvd=0.3 aenvs=0.5 dtype=TUBE ddrive=0.6 volume=0.32",
            "BASS/SUB OCTAVE/-/o1wave=SINE o2wave=SINE o2level=0.7 o2oct=-1 o3wave=TRI o3level=0.2 o3oct=1 ftype=LP12 cutoff=700 resonance=0.05 envamt=0 dtype=SOFT ddrive=0.2 volume=0.31",
            "BASS/GROWL/-/o1wave=SAW o2wave=SINE o2level=0.5 o2oct=-1 fm21=0.2 l1shape=SAW l1rate=6 l1dest=FM l1depth=0.5 ftype=LP24 cutoff=520 resonance=0.5 envamt=0.3 fenvd=0.3 dtype=FOLD ddrive=0.5 volume=0.37",
            "BASS/ELECTRO BOUNCE/13/o1wave=SQR o2wave=SAW o2level=0.4 o2oct=-1 ftype=LP24 cutoff=380 resonance=0.35 envamt=0.5 fenvd=0.14 aenvd=0.18 aenvs=0 dtype=SOFT ddrive=0.4 seqon=1 seqgate=0.45 volume=0.38",
            "BASS/DETROIT LOW/10/o1wave=SAW o2wave=SQR o2level=0.5 o2oct=-1 ftype=LP18_303 cutoff=300 resonance=0.5 envamt=0.6 fenvd=0.3 dtype=SOFT ddrive=0.3 dlymix=0.2 dlytime=1/8D seqon=1 volume=0.33",
            "BASS/EBM DRIVE/11/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=8 ftype=LP24 cutoff=700 resonance=0.2 envamt=0.3 fenvd=0.15 aenvd=0.12 aenvs=0 dtype=HARD ddrive=0.45 seqon=1 seqgate=0.4 volume=0.6",
            "BASS/DUB WEIGHT/12/o1wave=SINE o2wave=TRI o2level=0.6 o2oct=-1 ftype=LP24 cutoff=250 resonance=0.25 envamt=0.2 fenvd=0.5 aenvd=0.6 aenvs=0.6 aenvr=0.3 dtype=TUBE ddrive=0.3 dlymix=0.3 dlytime=1/4D dlyfb=0.55 seqon=1 seqgate=0.9 volume=0.32",
            "BASS/BREAK PUNCH/14/o1wave=SQR o1pw=0.4 o2wave=SAW o2level=0.5 o2oct=-1 ftype=LP18_303 cutoff=350 resonance=0.55 envamt=0.75 fenvd=0.12 aenvd=0.18 aenvs=0.2 dtype=HARD ddrive=0.4 seqon=1 seqgate=0.5 volume=0.44",
            "BASS/MOVING WALL/-/o1wave=SAW o2wave=SAW o2level=0.7 o2fine=10 o2oct=-1 ftype=LP24 cutoff=450 resonance=0.3 envamt=0.2 fenvd=0.5 dtype=SOFT ddrive=0.4 f2type=PHASER_4 f2cutoff=400 f2reso=0.7 f2mix=0.8 f2route=SERIAL l2shape=TRI l2rate=0.3 l2dest=CUTOFF l2depth=0.5 volume=0.3",
            "BASS/SQUARE SUB/-/o1wave=SQR o1pw=0.5 o2wave=SINE o2level=0.8 o2oct=-1 ftype=LP12 cutoff=500 resonance=0.15 envamt=0.2 fenvd=0.2 dtype=SOFT ddrive=0.2 volume=0.29",
            "BASS/FOLDED THUNDER/-/o1wave=SINE o2wave=SAW o2level=0.4 o2oct=-1 ftype=LP24 cutoff=900 resonance=0.2 envamt=0.3 fenvd=0.4 dtype=FOLD ddrive=0.65 aenvd=0.5 aenvs=0.7 volume=0.36",
            "BASS/OFFBEAT PUMP/2/o1wave=SAW o2wave=SQR o2level=0.5 o2oct=-1 ftype=LP24 cutoff=240 resonance=0.35 envamt=0.5 fenvd=0.16 aenvd=0.2 aenvs=0 dtype=TUBE ddrive=0.4 seqon=1 seqgate=0.4 volume=0.53",
            "BASS/RUBBER BAND/-/o1wave=TRI o2wave=SQR o2level=0.5 o2oct=-1 penvamt=-7 penvtime=0.12 glide=140 ftype=LP18_303 cutoff=400 resonance=0.45 envamt=0.5 fenvd=0.25 dtype=SOFT ddrive=0.35 volume=0.3",
            "BASS/COMB GROWLER/-/o1wave=SAW o2wave=SAW o2level=0.5 o2oct=-1 ftype=LP24 cutoff=500 resonance=0.2 envamt=0.4 fenvd=0.3 f2type=COMB_- f2cutoff=110 f2reso=0.7 f2mix=0.6 f2route=SERIAL dtype=HARD ddrive=0.3 volume=0.39",

            // =============================================================== LEAD
            "LEAD/FOLD LEAD/-/o1wave=SAW o2wave=SQR o2level=0.5 o2fine=9 unison=2 unidetune=0.15 ftype=LP24 cutoff=3500 resonance=0.2 envamt=0.3 fenvd=0.4 fenvs=0.3 aenvs=0.9 aenvr=0.12 l2shape=SINE l2rate=5.5 l2dest=PITCH l2depth=0.09 dtype=FOLD ddrive=0.45 dlymix=0.2 dlytime=1/8D volume=0.36",
            "LEAD/HOOVER/-/o1wave=SAW o2wave=SAW o2level=1 o2fine=12 unison=7 unidetune=0.6 unispread=1 penvamt=12 penvtime=0.35 ftype=LP24 cutoff=2200 resonance=0.35 envamt=0.2 aenvs=1 aenvr=0.25 l2shape=SINE l2rate=6 l2dest=PITCH l2depth=0.1 dtype=HARD ddrive=0.3 volume=0.36",
            "LEAD/SAW SCREAM/-/o1wave=SAW o2wave=SAW o2level=0.7 o2fine=6 ftype=SCREAM cutoff=1800 resonance=0.5 envamt=0.3 fenvd=0.4 fenvs=0.3 aenvs=1 aenvr=0.15 glide=100 dtype=OFF dlymix=0.2 dlytime=1/8D volume=0.45",
            "LEAD/PWM LEAD/-/o1wave=SQR o2wave=SQR o2level=0.8 o2fine=7 ftype=LP24 cutoff=3000 resonance=0.2 envamt=0.2 fenvd=0.4 fenvs=0.4 aenvs=1 aenvr=0.2 l1shape=TRI l1rate=0.6 l1dest=PW l1depth=0.7 dtype=SOFT ddrive=0.25 dlymix=0.2 dlytime=1/8D volume=0.27",
            "LEAD/FM STAB LEAD/-/o1wave=SINE o2wave=SINE o2level=0 o2oct=1 fm21=0.45 fmenv=0.7 ftype=LP24 cutoff=6000 resonance=0.1 aenvd=0.4 aenvs=0.6 aenvr=0.2 l2shape=SINE l2rate=5 l2dest=PITCH l2depth=0.06 dtype=SOFT ddrive=0.2 dlymix=0.2 dlytime=1/8D volume=0.28",
            "LEAD/CHIP SQUARE/-/o1wave=SQR o1pw=0.25 o2wave=SQR o2level=0.5 o2oct=1 ftype=LP24 cutoff=9000 resonance=0 aenvs=1 aenvr=0.05 l2shape=SQR l2rate=7 l2dest=PITCH l2depth=0.05 dtype=CRUSH ddrive=0.35 dmix=0.6 volume=0.24",
            "LEAD/SYNC SOLO/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=-9 penvamt=7 penvtime=0.2 glide=120 ftype=LP24 cutoff=2800 resonance=0.35 envamt=0.3 fenvd=0.35 fenvs=0.3 aenvs=1 aenvr=0.15 dtype=HARD ddrive=0.35 volume=0.36",
            "LEAD/CHOIR LEAD/-/o1wave=SAW o2wave=TRI o2level=0.5 ftype=LP24 cutoff=3000 resonance=0.1 aenva=0.08 aenvs=1 aenvr=0.4 f2type=VOWEL f2cutoff=300 f2reso=0.7 f2mix=0.85 f2route=SERIAL glide=140 dtype=OFF dlymix=0.25 dlytime=1/4D volume=0.89",
            "LEAD/RING BELL LEAD/-/o1wave=SINE o2wave=TRI o2level=0.4 o2oct=1 ftype=LP24 cutoff=7000 resonance=0 aenvd=0.8 aenvs=0.3 aenvr=0.5 f2type=RINGMOD f2cutoff=523 f2reso=0.6 f2mix=0.45 f2route=SERIAL dtype=OFF dlymix=0.3 dlytime=1/8D dlyfb=0.5 volume=0.44",
            "LEAD/PORTA SINE/-/o1wave=SINE o2wave=TRI o2level=0.3 o2oct=1 ftype=LP24 cutoff=5000 resonance=0 aenvs=1 aenvr=0.25 glide=200 l2shape=SINE l2rate=5 l2dest=PITCH l2depth=0.07 dtype=OFF dlymix=0.2 dlytime=1/8D volume=0.25",
            "LEAD/RAVE WHISTLE/-/o1wave=SINE o1oct=1 o2wave=SINE o2level=0.5 o2oct=2 fm21=0.12 ftype=LP24 cutoff=5000 resonance=0.35 aenvs=1 aenvr=0.15 glide=60 l2shape=SINE l2rate=6 l2dest=PITCH l2depth=0.12 dtype=SOFT ddrive=0.2 volume=0.29",
            "LEAD/SHIFT LEAD/-/o1wave=SAW o2wave=SAW o2level=0.6 o2fine=5 ftype=LP24 cutoff=4000 resonance=0.2 aenvs=1 aenvr=0.2 f2type=SHIFT_+ f2cutoff=120 f2reso=0.5 f2mix=0.5 f2route=SERIAL dtype=SOFT ddrive=0.25 dlymix=0.25 dlytime=1/8D volume=0.34",
            "LEAD/METAL FM/-/o1wave=SINE o2wave=SINE o2level=0 o2semi=7 o2oct=1 fm21=0.7 fmenv=0.3 ftype=LP24 cutoff=8000 resonance=0.1 aenvd=0.7 aenvs=0.6 aenvr=0.3 dtype=HARD ddrive=0.25 volume=0.36",
            "LEAD/ACID LEAD/0/o1wave=SAW o1oct=1 ftype=LP18_303 cutoff=900 resonance=0.6 envamt=0.5 fenvd=0.3 accent=0.8 glide=90 dtype=SOFT ddrive=0.3 dlymix=0.3 dlytime=1/8D dlyfb=0.45 seqon=1 volume=0.33",
            "LEAD/ARP LEAD/15/o1wave=SAW o2wave=SQR o2level=0.4 o2fine=8 ftype=LP24 cutoff=1800 resonance=0.35 envamt=0.5 fenvd=0.2 aenvd=0.25 aenvs=0.2 dtype=SOFT ddrive=0.25 dlymix=0.3 dlytime=1/8D dlyfb=0.45 seqon=1 volume=0.6",
            "LEAD/MONO BRASS/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=6 ftype=LP24 cutoff=1200 resonance=0.15 envamt=0.5 fenva=0.08 fenvd=0.3 fenvs=0.5 aenva=0.04 aenvs=1 aenvr=0.12 dtype=SOFT ddrive=0.3 volume=0.3",

            // =============================================================== PAD
            "PAD/GLASS PAD/-/o1wave=TRI o2wave=SINE o2level=0.7 o2oct=1 o3wave=SAW o3level=0.3 o3fine=8 unison=4 unidetune=0.35 unispread=0.8 cutoff=2500 resonance=0.15 envamt=0.1 fenvd=0.8 fenvs=0.3 aenva=0.6 aenvd=0.8 aenvs=0.8 aenvr=1.2 l1shape=TRI l1rate=0.25 l1dest=CUTOFF l1depth=0.3 dtype=OFF dlymix=0.35 dlytime=1/4D dlyfb=0.5 volume=0.32",
            "PAD/STRING MACHINE/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=11 o3wave=SAW o3level=0.6 o3fine=-9 unison=3 unidetune=0.25 unispread=0.9 ftype=LP12 cutoff=3200 resonance=0.1 aenva=0.35 aenvs=1 aenvr=0.8 l2shape=SINE l2rate=0.4 l2dest=PITCH l2depth=0.03 dtype=OFF f2type=PHASER_4 f2cutoff=1200 f2reso=0.4 f2mix=0.45 f2route=SERIAL dlymix=0.2 dlytime=1/4D volume=0.34",
            "PAD/WARM DRIFT/-/o1wave=SAW o2wave=TRI o2level=0.8 o2oct=-1 o2fine=6 unison=3 unidetune=0.2 ftype=LP24 cutoff=1100 resonance=0.2 envamt=0.2 fenva=1.2 fenvd=1.5 fenvs=0.5 aenva=0.9 aenvs=1 aenvr=1.4 l1shape=SINE l1rate=0.12 l1dest=CUTOFF l1depth=0.4 dtype=TUBE ddrive=0.2 dlymix=0.3 dlytime=1/4D dlyfb=0.5 volume=0.24",
            "PAD/NOISE DRIFT/-/o1wave=TRI o1level=0.8 noise=0.3 ftype=LP24 cutoff=1500 resonance=0.45 envamt=0.2 fenva=1.5 fenvd=2 fenvs=0.6 aenva=1 aenvs=1 aenvr=1.6 l1shape=S&H l1rate=0.6 l1dest=CUTOFF l1depth=0.3 dtype=OFF dlymix=0.4 dlytime=1/2 dlyfb=0.55 volume=0.38",
            "PAD/FORMANT CHOIR/-/o1wave=SAW o2wave=SAW o2level=0.7 o2fine=9 unison=3 unidetune=0.25 ftype=LP24 cutoff=4000 resonance=0.05 aenva=0.5 aenvs=1 aenvr=1 f2type=VOWEL f2cutoff=500 f2reso=0.7 f2mix=0.9 f2route=SERIAL f2env=0.35 fenva=1.5 fenvd=1.5 fenvs=0.5 dtype=OFF dlymix=0.3 dlytime=1/4D dlyfb=0.5 volume=0.42",
            "PAD/PHASE CLOUD/-/o1wave=SAW o2wave=TRI o2level=0.7 o2oct=1 unison=4 unidetune=0.3 unispread=1 ftype=LP24 cutoff=2800 resonance=0.1 aenva=0.7 aenvs=1 aenvr=1.3 f2type=PHASER_8 f2cutoff=700 f2reso=0.8 f2mix=0.8 f2route=SERIAL l2shape=SINE l2rate=0.2 l2dest=CUTOFF l2depth=0.25 dtype=OFF dlymix=0.3 dlytime=1/4D volume=0.38",
            "PAD/SLOW FLANGE/-/o1wave=SAW o2wave=SQR o2level=0.4 o2fine=7 unison=3 unidetune=0.2 ftype=LP24 cutoff=2600 resonance=0.15 aenva=0.6 aenvs=1 aenvr=1.2 f2type=FLANGE_+ f2cutoff=300 f2reso=0.8 f2mix=0.6 f2route=PARALLEL dtype=OFF dlymix=0.25 dlytime=1/4D volume=0.28",
            "PAD/DARK ROOM/-/o1wave=SAW o2wave=SAW o2level=0.8 o2oct=-1 o2fine=8 ftype=LP24 cutoff=500 resonance=0.35 envamt=0.2 fenva=1.5 fenvd=2 fenvs=0.5 aenva=1 aenvs=1 aenvr=1.8 l1shape=SINE l1rate=0.09 l1dest=CUTOFF l1depth=0.45 dtype=TUBE ddrive=0.25 dlymix=0.35 dlytime=1/2 dlyfb=0.55 dlytone=0.3 volume=0.25",
            "PAD/SHIMMER/-/o1wave=SINE o2wave=TRI o2level=0.6 o2oct=1 unison=3 unidetune=0.2 ftype=LP12 cutoff=6000 resonance=0 aenva=0.6 aenvs=1 aenvr=1.5 f2type=SHIFT_+ f2cutoff=400 f2reso=0.4 f2mix=0.35 f2route=PARALLEL dtype=OFF dlymix=0.45 dlytime=1/4D dlyfb=0.6 volume=0.2",
            "PAD/TAPE ORGAN/-/o1wave=SQR o2wave=SQR o2level=0.5 o2oct=1 o3wave=SINE o3level=0.6 o3oct=-1 ftype=LP12 cutoff=3000 resonance=0.05 aenva=0.02 aenvs=1 aenvr=0.2 l2shape=SINE l2rate=5.8 l2dest=PITCH l2depth=0.05 dtype=TUBE ddrive=0.35 dlymix=0.15 dlytime=1/8D volume=0.26",
            "PAD/ICE FIELD/-/o1wave=TRI o2wave=SINE o2level=0.8 o2oct=2 fm21=0.12 unison=5 unidetune=0.2 unispread=1 ftype=LP12 cutoff=7000 resonance=0 aenva=0.9 aenvs=1 aenvr=1.8 f2type=NOTCH f2cutoff=2500 f2reso=0.7 f2mix=0.6 f2route=SERIAL l1shape=TRI l1rate=0.18 l1dest=CUTOFF l1depth=0.3 dtype=OFF dlymix=0.4 dlytime=1/4D dlyfb=0.55 volume=0.2",
            "PAD/BREATHING/-/o1wave=SAW o1level=0.6 noise=0.4 ftype=LP24 cutoff=1000 resonance=0.3 aenva=0.8 aenvs=1 aenvr=1.2 l1shape=SINE l1rate=0.2 l1dest=AMP l1depth=0.35 l2shape=TRI l2rate=0.2 l2dest=CUTOFF l2depth=0.5 dtype=OFF dlymix=0.3 dlytime=1/4D volume=0.64",

            // =============================================================== PLUCK
            "PLUCK/PLUCK/-/o1wave=TRI o2wave=SAW o2level=0.5 o2fine=6 cutoff=700 resonance=0.25 envamt=0.7 fenvd=0.25 aenvd=0.35 aenvs=0 aenvr=0.1 dtype=OFF dlymix=0.25 dlytime=1/8D dlyfb=0.4 volume=0.67",
            "PLUCK/FM BELL/-/o1wave=SINE o2wave=SINE o2level=0 o2oct=1 o2semi=5 fm21=0.55 fmenv=0.6 ftype=LP24 cutoff=9000 resonance=0 envamt=0 fenvd=0.8 fenvs=0 aenva=0.001 aenvd=1.4 aenvs=0 aenvr=0.9 dtype=OFF dlymix=0.3 dlytime=1/8D dlyfb=0.45 volume=0.28",
            "PLUCK/WOODEN KEYS/-/o1wave=TRI o2wave=SINE o2level=0.5 o2oct=1 o2semi=7 fm21=0.2 fmenv=0.9 ftype=LP24 cutoff=3000 resonance=0.1 envamt=0.4 fenvd=0.1 aenvd=0.3 aenvs=0 aenvr=0.2 dtype=SOFT ddrive=0.2 volume=0.34",
            "PLUCK/STRING PLUCK/-/o1wave=SAW o1level=1 noise=0.15 ftype=STRING cutoff=262 keytrack=1 resonance=0.8 envamt=0 aenvd=1.2 aenvs=0.4 aenvr=0.3 dtype=OFF dlymix=0.2 dlytime=1/8D volume=1",
            "PLUCK/KALIMBA/-/o1wave=SINE o2wave=SINE o2level=0 o2oct=2 fm21=0.3 fmenv=0.9 ftype=LP24 cutoff=8000 resonance=0 aenvd=0.5 aenvs=0 aenvr=0.4 dtype=OFF dlymix=0.3 dlytime=1/8D dlyfb=0.4 volume=0.34",
            "PLUCK/GLASS TAP/-/o1wave=SINE o1oct=1 o2wave=TRI o2level=0.6 o2oct=2 ftype=LP24 cutoff=4500 resonance=0.3 envamt=0.3 fenvd=0.1 aenvd=0.25 aenvs=0 dtype=OFF dlymix=0.35 dlytime=1/8D dlyfb=0.5 volume=0.73",
            "PLUCK/RUBBER PLUCK/-/o1wave=SQR o2wave=SAW o2level=0.4 penvamt=-5 penvtime=0.08 ftype=LP24 cutoff=600 resonance=0.4 envamt=0.7 fenvd=0.2 aenvd=0.3 aenvs=0 dtype=SOFT ddrive=0.3 volume=0.27",
            "PLUCK/BLIP/-/o1wave=SQR o1pw=0.2 ftype=LP24 cutoff=4000 resonance=0.2 envamt=0.2 fenvd=0.05 aenvd=0.08 aenvs=0 aenvr=0.03 dtype=OFF dlymix=0.25 dlytime=1/16 volume=0.78",
            "PLUCK/HARP COMB/-/o1wave=SAW noise=0.15 ftype=LP24 cutoff=4000 resonance=0 envamt=0 aenvd=0.5 aenvs=0 f2type=COMB_+ f2cutoff=262 keytrack=1 f2reso=0.9 f2mix=0.8 f2route=SERIAL dtype=OFF dlymix=0.3 dlytime=1/4D volume=0.37",
            "PLUCK/DRY BONE/-/o1wave=TRI o1oct=1 o2wave=SQR o2level=0.3 o2oct=2 ftype=LP12 cutoff=1800 resonance=0.5 envamt=0.4 fenvd=0.08 aenvd=0.15 aenvs=0 aenvr=0.05 dtype=SOFT ddrive=0.2 volume=0.44",

            // =============================================================== STAB
            "STAB/RAVE STAB/-/o1wave=SAW o2wave=SQR o2level=0.6 o2fine=8 unison=5 unidetune=0.5 unispread=0.9 cutoff=1500 resonance=0.3 envamt=0.7 fenvd=0.3 aenvd=0.35 aenvs=0 aenvr=0.15 dtype=SOFT ddrive=0.3 dlymix=0.3 dlytime=1/4D dlyfb=0.45 volume=0.35",
            "STAB/SUPERSAW/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=7 o3wave=SAW o3level=0.6 o3oct=1 o3fine=-5 unison=5 unidetune=0.45 unispread=0.85 ftype=LP24 cutoff=5000 resonance=0.1 envamt=0.2 fenvd=0.5 fenvs=0.5 aenva=0.03 aenvd=0.5 aenvs=0.8 aenvr=0.45 dtype=OFF dlymix=0.25 dlytime=1/8D dlyfb=0.45 volume=0.35",
            "STAB/DETROIT STAB/-/o1wave=SAW o2wave=SAW o2level=0.8 o2semi=3 o3wave=SAW o3level=0.7 o3semi=7 ftype=LP24 cutoff=1800 resonance=0.25 envamt=0.5 fenvd=0.25 aenvd=0.3 aenvs=0 aenvr=0.12 dtype=SOFT ddrive=0.3 dlymix=0.35 dlytime=1/8D dlyfb=0.5 volume=0.39",
            "STAB/HOUSE ORGAN/-/o1wave=SQR o2wave=SQR o2level=0.6 o2oct=1 o3wave=SINE o3level=0.5 o3oct=-1 ftype=LP12 cutoff=3500 resonance=0.1 aenvd=0.25 aenvs=0.4 aenvr=0.08 dtype=SOFT ddrive=0.25 dlymix=0.2 dlytime=1/8D volume=0.3",
            "STAB/FIFTH STAB/-/o1wave=SAW o2wave=SAW o2level=0.8 o2semi=7 o3wave=SQR o3level=0.5 o3oct=1 ftype=LP24 cutoff=2200 resonance=0.2 envamt=0.5 fenvd=0.2 aenvd=0.22 aenvs=0 aenvr=0.1 dtype=SOFT ddrive=0.35 volume=0.41",
            "STAB/MINOR STAB/-/o1wave=SAW o2wave=TRI o2level=0.8 o2semi=3 o3wave=SAW o3level=0.6 o3semi=7 ftype=LP24 cutoff=1500 resonance=0.3 envamt=0.6 fenvd=0.3 aenvd=0.4 aenvs=0 aenvr=0.15 dtype=TUBE ddrive=0.3 dlymix=0.3 dlytime=1/4D volume=0.44",
            "STAB/DUB CHORD/-/o1wave=SAW o2wave=SQR o2level=0.6 o2semi=3 o3wave=SAW o3level=0.6 o3semi=7 ftype=LP18_303 cutoff=900 resonance=0.35 envamt=0.5 fenvd=0.35 aenvd=0.4 aenvs=0 aenvr=0.2 dtype=SOFT ddrive=0.25 dlymix=0.5 dlytime=1/4D dlyfb=0.7 dlytone=0.35 volume=0.37",
            "STAB/ACID HIT/-/o1wave=SAW o2wave=SAW o2level=0.7 o2semi=7 ftype=LP18_303 cutoff=700 resonance=0.75 envamt=0.8 fenvd=0.2 aenvd=0.25 aenvs=0 aenvr=0.1 dtype=HARD ddrive=0.4 volume=0.44",
            "STAB/STRING STAB/-/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=11 unison=3 unidetune=0.3 ftype=LP12 cutoff=3000 resonance=0.1 aenva=0.02 aenvd=0.4 aenvs=0.1 aenvr=0.3 dtype=OFF dlymix=0.2 dlytime=1/8D volume=0.58",
            "STAB/PHASER KEYS/-/o1wave=SAW o2wave=SQR o2level=0.4 o2semi=7 ftype=LP24 cutoff=2500 resonance=0.15 aenvd=0.4 aenvs=0.1 aenvr=0.2 f2type=PHASER_4 f2cutoff=1000 f2reso=0.5 f2mix=0.6 f2route=SERIAL dtype=SOFT ddrive=0.3 dlymix=0.25 dlytime=1/8D volume=0.36",

            // =============================================================== FX
            "FX/NOISE SWEEP/-/noise=0.7 o1wave=SAW o1level=0.25 ftype=BP cutoff=700 resonance=0.75 envamt=1 fenva=0.6 fenvd=1.5 fenvs=0 aenva=0.05 aenvd=0.5 aenvs=1 aenvr=0.6 dtype=SOFT ddrive=0.2 volume=0.36",
            "FX/RISER/-/noise=0.6 o1wave=SAW o1level=0.3 penvamt=12 penvtime=1 ftype=BP12 cutoff=300 resonance=0.7 envamt=1 fenva=2 fenvd=2 fenvs=1 aenva=1.5 aenvs=1 aenvr=0.5 dtype=SOFT ddrive=0.2 dlymix=0.25 dlytime=1/8D volume=0.68",
            "FX/DOWNLIFTER/-/noise=0.5 o1wave=SAW o1level=0.4 penvamt=-24 penvtime=1 ftype=LP24 cutoff=6000 resonance=0.3 envamt=-0.8 fenvd=1.5 fenvs=0 aenvd=1.5 aenvs=0.6 aenvr=0.8 dtype=SOFT ddrive=0.2 volume=0.39",
            "FX/LASER/-/o1wave=SAW o2wave=SQR o2level=0.5 o2fine=15 penvamt=24 penvtime=0.12 ftype=LP24 cutoff=5000 resonance=0.5 aenvd=0.5 aenvs=0 aenvr=0.1 dtype=HARD ddrive=0.3 dlymix=0.2 dlytime=1/8D volume=0.34",
            "FX/ALIEN PHONE/-/o1wave=SQR o2wave=SINE o2level=0.5 o2semi=6 fm21=0.5 ftype=BP12 cutoff=1500 resonance=0.6 aenvs=1 aenvr=0.1 f2type=RINGMOD f2cutoff=137 f2reso=0.8 f2mix=0.6 f2route=SERIAL l1shape=S&H l1rate=9 l1dest=PITCH l1depth=0.35 dtype=SOFT ddrive=0.2 volume=0.51",
            "FX/ROBOT TALK/-/o1wave=SAW o2wave=SQR o2level=0.5 o2oct=-1 ftype=LP24 cutoff=3000 resonance=0.1 aenvs=1 aenvr=0.05 f2type=VOWEL f2cutoff=200 f2reso=0.9 f2mix=1 f2route=SERIAL l1shape=S&H l1rate=4 l1dest=CUTOFF l1depth=0.6 dtype=SOFT ddrive=0.25 volume=0.34",
            "FX/TAPE STOP/-/o1wave=SAW o2wave=SAW o2level=0.7 o2fine=9 penvamt=-24 penvtime=0.9 ftype=LP24 cutoff=3000 resonance=0.2 envamt=-0.5 fenvd=1 aenvd=1 aenvs=0 aenvr=0.2 dtype=TUBE ddrive=0.3 volume=0.27",
            "FX/SIREN/-/o1wave=SINE o2wave=TRI o2level=0.4 l2shape=TRI l2rate=0.7 l2dest=PITCH l2depth=0.9 ftype=LP24 cutoff=4000 resonance=0.2 aenvs=1 aenvr=0.3 dtype=SOFT ddrive=0.3 dlymix=0.3 dlytime=1/4D volume=0.2",
            "FX/WIND/-/noise=0.9 o1level=0 ftype=LP12 cutoff=700 resonance=0.75 envamt=0.2 fenva=2 fenvd=2 fenvs=0.5 aenva=1.5 aenvs=1 aenvr=2 l1shape=S&H l1rate=0.5 l1dest=CUTOFF l1depth=0.5 dtype=OFF dlymix=0.3 dlytime=1/2 volume=0.56",
            "FX/SCI-FI ZAP/-/o1wave=SINE o2wave=SINE o2level=0 o2oct=1 fm21=0.8 fmenv=1 penvamt=18 penvtime=0.08 ftype=LP24 cutoff=9000 resonance=0.2 aenvd=0.3 aenvs=0 aenvr=0.1 dtype=SOFT ddrive=0.2 dlymix=0.35 dlytime=1/8D dlyfb=0.5 volume=0.3",
            "FX/BIT CRUNCH/-/o1wave=SAW o2wave=SQR o2level=0.5 o2oct=1 ftype=LP24 cutoff=6000 resonance=0.3 aenvd=0.3 aenvs=0.5 l1shape=SAW l1rate=5 l1dest=DRIVE l1depth=0.6 dtype=CRUSH ddrive=0.65 dmix=0.9 volume=0.57",
            "FX/SPACE DRIP/-/o1wave=SINE o2wave=SINE o2level=0.6 o2oct=1 o2semi=7 fm21=0.3 fmenv=0.7 ftype=LP24 cutoff=7000 resonance=0 aenvd=0.2 aenvs=0 dtype=OFF dlymix=0.55 dlytime=1/4D dlyfb=0.8 dlytone=0.5 volume=0.48",
            "FX/RADIO STATIC/-/noise=0.8 o1level=0 ftype=HP12 cutoff=1500 resonance=0.4 aenvs=1 aenvr=0.1 l1shape=S&H l1rate=12 l1dest=AMP l1depth=0.5 f2type=NOTCH f2cutoff=1800 f2reso=0.6 f2mix=0.7 f2route=SERIAL dtype=CRUSH ddrive=0.5 dmix=0.7 volume=0.79",
            "FX/ENGINE/-/o1wave=SAW o2wave=SQR o2level=0.6 o2oct=-1 ftype=LP24 cutoff=350 resonance=0.4 aenvs=1 aenvr=0.3 l1shape=SQR l1rate=12 l1dest=AMP l1depth=0.5 l2shape=TRI l2rate=0.4 l2dest=PITCH l2depth=0.15 dtype=HARD ddrive=0.4 volume=0.31",

            // =============================================================== PERC
            "PERC/SUB KICK/-/o1wave=SINE penvamt=24 penvtime=0.06 ftype=LP24 cutoff=12000 resonance=0 envamt=0 aenvd=0.25 aenvs=0 aenvr=0.05 dtype=SOFT ddrive=0.25 volume=0.31",
            "PERC/PUNCH KICK/-/o1wave=SINE o2wave=TRI o2level=0.4 penvamt=24 penvtime=0.04 ftype=LP24 cutoff=9000 resonance=0 aenvd=0.3 aenvs=0 aenvr=0.04 dtype=HARD ddrive=0.35 volume=0.34",
            "PERC/NOISE HAT/-/noise=1 o1level=0 ftype=HP12 cutoff=5500 resonance=0.2 aenvd=0.08 aenvs=0 aenvr=0.03 dtype=SOFT ddrive=0.6 volume=0.8",
            "PERC/OPEN HAT/-/noise=1 o1level=0 ftype=HP12 cutoff=5000 resonance=0.25 aenvd=0.35 aenvs=0 aenvr=0.12 dtype=SOFT ddrive=0.6 volume=0.38",
            "PERC/SNARE-ISH/-/o1wave=TRI noise=0.8 penvamt=14 penvtime=0.05 ftype=LP24 cutoff=3500 resonance=0.2 aenvd=0.18 aenvs=0 aenvr=0.05 dtype=SOFT ddrive=0.4 volume=0.36",
            "PERC/TOM/-/o1wave=SINE o2wave=TRI o2level=0.3 penvamt=14 penvtime=0.12 ftype=LP24 cutoff=3000 resonance=0 aenvd=0.35 aenvs=0 aenvr=0.1 dtype=SOFT ddrive=0.2 volume=0.3",
            "PERC/CLAP-ISH/-/noise=1 o1level=0 ftype=BP12 cutoff=1500 resonance=0.35 aenvd=0.22 aenvs=0 aenvr=0.06 l1shape=SAW l1rate=22 l1dest=AMP l1depth=0.5 dtype=SOFT ddrive=0.5 dlymix=0.2 dlytime=1/16 volume=0.6",
            "PERC/RIMSHOT/-/o1wave=SQR o1oct=2 o2wave=SQR o2level=0.5 o2oct=2 o2semi=6 ftype=LP24 cutoff=4500 resonance=0.3 aenvd=0.06 aenvs=0 aenvr=0.02 dtype=HARD ddrive=0.3 volume=0.67",

            // =============================================================== SEQ  (sound + sequencer, ready to play with one held key)
            "SEQ/EVOLVER/0/o1wave=SAW o2wave=SQR o2level=0.5 o2oct=-1 cutoff=650 resonance=0.7 envamt=0.7 fenvd=0.22 accent=0.85 dtype=SOFT ddrive=0.4 dlymix=0.3 dlytime=1/8D dlyfb=0.45 seqon=1 seqevolve=0.35 volume=0.3",
            "SEQ/LIVING ACID/8/o1wave=SAW cutoff=450 resonance=0.8 envamt=0.8 fenvd=0.22 accent=0.9 dtype=SOFT ddrive=0.4 seqon=1 seqevolve=0.6 l1shape=TRI l1rate=0.2 l1dest=CUTOFF l1depth=0.2 volume=0.34",
            "SEQ/SLOW BURN/5/o1wave=SAW o2wave=SAW o2level=0.4 o2oct=-1 ftype=LP24 cutoff=300 resonance=0.6 envamt=0.5 fenvd=0.4 dtype=TUBE ddrive=0.4 seqon=1 seqevolve=0.15 seqrate=1/8 dlymix=0.35 dlytime=1/4D dlyfb=0.55 volume=0.28",
            "SEQ/ENDLESS ARP/15/o1wave=SQR o2wave=SAW o2level=0.5 o2fine=7 ftype=LP24 cutoff=1500 resonance=0.35 envamt=0.5 fenvd=0.18 aenvd=0.2 aenvs=0 dtype=SOFT ddrive=0.25 dlymix=0.35 dlytime=1/8D dlyfb=0.5 seqon=1 seqevolve=0.3 volume=0.35",
            "SEQ/TRANCE GATE/18/o1wave=SAW o2wave=SAW o2level=0.8 o2fine=9 unison=3 unidetune=0.3 ftype=LP24 cutoff=2500 resonance=0.3 envamt=0.3 fenvd=0.2 aenvd=0.15 aenvs=0 dtype=SOFT ddrive=0.25 dlymix=0.3 dlytime=1/8D dlyfb=0.5 seqon=1 seqgate=0.4 volume=0.47",
            "SEQ/MINOR SPIRAL/16/o1wave=SAW o2wave=TRI o2level=0.5 o2oct=1 ftype=LP18_303 cutoff=700 resonance=0.65 envamt=0.65 fenvd=0.25 accent=0.8 dtype=SOFT ddrive=0.35 dlymix=0.3 dlytime=1/8D dlyfb=0.45 seqon=1 seqevolve=0.25 volume=0.31",
            "SEQ/OCTAVE ROLLER/17/o1wave=SQR o2wave=SAW o2level=0.6 o2oct=-1 ftype=LP24 cutoff=600 resonance=0.45 envamt=0.6 fenvd=0.2 dtype=TUBE ddrive=0.4 seqon=1 volume=0.33",
            "SEQ/PHASED PULSE/9/o1wave=SAW cutoff=500 resonance=0.7 envamt=0.6 fenvd=0.22 dtype=SOFT ddrive=0.35 f2type=PHASER_8 f2cutoff=800 f2reso=0.7 f2mix=0.6 f2route=SERIAL seqon=1 seqevolve=0.2 volume=0.44",
        };
        return l;
    }

    inline std::vector<std::string>& errors() { static std::vector<std::string> e; return e; }

    inline std::string normalise (std::string s)
    {
        for (auto& c : s) c = c == '_' ? ' ' : (char) std::toupper ((unsigned char) c);
        return s;
    }

    // number, or the name of one of the parameter's choices
    inline bool parseValue (const ParamSpec& sp, const std::string& tok, float& out)
    {
        char* end = nullptr;
        const double d = std::strtod (tok.c_str(), &end);
        if (end != tok.c_str() && *end == 0)
        {
            out = (float) d;
            return true;
        }
        if (sp.type != PType::Choice || sp.choices == nullptr) return false;

        const std::string want = normalise (tok);
        std::string cur;
        int idx = 0, firstWordMatch = -1, firstWordHits = 0;
        const std::string all = std::string (sp.choices) + "|";
        for (char c : all)
        {
            if (c != '|') { cur += c; continue; }
            const std::string n = normalise (cur);
            if (n == want) { out = (float) idx; return true; }
            if (n.substr (0, n.find (' ')) == want) { firstWordMatch = idx; ++firstWordHits; }
            cur.clear();
            ++idx;
        }
        if (firstWordHits == 1) { out = (float) firstWordMatch; return true; }
        return false;
    }

    inline int findParam (const std::string& id)
    {
        for (int i = 0; i < kSeqEnd; ++i)
            if (id == kSpecs[i].id) return i;
        return -1;
    }

    inline Preset parse (const char* line)
    {
        Preset p;
        const std::string s (line);
        const size_t a = s.find ('/'), b = s.find ('/', a + 1), c = s.find ('/', b + 1);
        if (a == std::string::npos || b == std::string::npos || c == std::string::npos)
        {
            errors().push_back (std::string ("bad preset line: ") + line);
            return p;
        }
        p.category = s.substr (0, a);
        p.name = s.substr (a + 1, b - a - 1);
        const std::string pat = s.substr (b + 1, c - b - 1);
        p.pattern = pat == "-" ? -1 : std::atoi (pat.c_str());

        const std::string body = s.substr (c + 1);
        size_t i = 0;
        while (i < body.size())
        {
            while (i < body.size() && body[i] == ' ') ++i;
            if (i >= body.size()) break;
            size_t j = i;
            while (j < body.size() && body[j] != ' ') ++j;
            const std::string tok = body.substr (i, j - i);
            i = j;

            const size_t eq = tok.find ('=');
            const int idx = eq == std::string::npos ? -1 : findParam (tok.substr (0, eq));
            float v = 0.0f;
            if (idx < 0 || ! parseValue (kSpecs[idx], tok.substr (eq + 1), v))
            {
                errors().push_back (p.category + "/" + p.name + ": cannot read '" + tok + "'");
                continue;
            }
            const auto& sp = kSpecs[idx];
            if (v < sp.min || v > sp.max)
                errors().push_back (p.category + "/" + p.name + ": " + tok + " is outside " + std::to_string (sp.min) + ".." + std::to_string (sp.max));
            p.values.push_back ({ idx, v < sp.min ? sp.min : (v > sp.max ? sp.max : v) });
        }
        return p;
    }
}

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = []
    {
        std::vector<Preset> v;
        for (const char* l : presetdata::lines()) v.push_back (presetdata::parse (l));
        return v;
    }();
    return presets;
}

// category names in the order they first appear
inline const std::vector<std::string>& presetCategories()
{
    static const std::vector<std::string> cats = []
    {
        std::vector<std::string> c;
        for (const auto& p : factoryPresets())
        {
            bool known = false;
            for (const auto& x : c) if (x == p.category) known = true;
            if (! known) c.push_back (p.category);
        }
        return c;
    }();
    return cats;
}

// defaults first, then the preset's own values
inline void presetToValues (const Preset& p, float* values)
{
    for (int i = 0; i < P_COUNT; ++i) values[i] = kSpecs[i].def;
    for (const auto& v : p.values) values[v.idx] = v.value;
}

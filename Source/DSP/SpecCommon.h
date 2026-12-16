#pragma once
// Pieces shared by the ACIDsquared and HEARTBREAK parameter tables. No JUCE dependency.

enum class PType { Float, Choice, Int, Bool };

struct ParamSpec
{
    int index;
    const char* id;
    const char* name;
    PType type;
    float min, max, def, skew;   // skew 1 = linear, < 1 favours the low end (JUCE convention)
    const char* fmt;             // pct hz time ms st cents int sint note none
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

struct MapGroup { const char* name; int count; };

#include "WaveNames.h"          // ACID_WAVES: SINE|TRI|SAW|SQR, then the wavetable library (generated)
#define ACID_LFO_SHAPES "SINE|TRI|SAW|SQR|S&H"
#define ACID_LFO_DIVS "2 BAR|1/1|1/2|1/4|1/8|1/16|1/8T|1/16T"
#define ACID_FILTER_TYPES "LP18 303|LP24|BP|HP|LP12|LP36|LP MS20|LP6|HP12|HP24|BP12|BP24|NOTCH|NOTCH 2|PEAK|LSHELF|HSHELF|DJ|PHASER 4|PHASER 8|COMB +|COMB -|FLANGE +|FLANGE -|STRING|VOWEL|RINGMOD|SCREAM|SHIFT +|SHIFT -"
#define ACID_FX_TYPES "OFF|CHORUS|FLANGER|PHASER|TREMOLO|AUTOPAN|REVERB|BITCRUSH|COMPRESS|EQ|DJ FILTER|RINGMOD|FREQ SHIFT|WIDENER|STUTTER|TRANCE GATE|TAPE|DUB ECHO|PITCH|WAVESHAPE|LO-FI|TRANSIENT|COMB|PUMP|EROSION"
#define ACID_DIST_TYPES "OFF|SOFT|HARD|FOLD|TUBE|CRUSH"
#define ACID_DELAY_TIMES "1/16|1/8|1/8D|1/4|1/4D|1/2"
#define ACID_SEQ_RATES "1/16|1/8|1/16T|1/32"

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

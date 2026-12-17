#pragma once
// Pattern data model, factory patterns, and the generator (random + Euclidean). No JUCE dependency.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

constexpr int kNumSteps = 16;                   // steps in one bar
constexpr int kMaxBars  = 8;                    // the loop can run over 1, 2, 4 or 8 bars
constexpr int kMaxSteps = kNumSteps * kMaxBars;

struct Step
{
    int  offset = 0;       // semitones above the root note
    bool gate   = false;   // step plays a note
    bool accent = false;   // accented note
    bool slide  = false;   // glide from this note into the next step's note (303 behaviour)
    bool tie    = false;   // do not retrigger: hold the previous note through this step
    int  cut    = 0;       // per-step filter cutoff lock, -12..+12 (quarter-octave units)
};

using PatternData = std::array<Step, kNumSteps>;

struct AtomicStep
{
    std::atomic<int>  offset { 0 };
    std::atomic<bool> gate   { false };
    std::atomic<bool> accent { false };
    std::atomic<bool> slide  { false };
    std::atomic<bool> tie    { false };
    std::atomic<int>  cut    { 0 };
};

// Lock-free shared pattern: the editor and the evolve feature write, the audio thread reads.
class AtomicPattern
{
public:
    // all bars one after the other: bar b, step i lives at index b * kNumSteps + i
    std::array<AtomicStep, kMaxSteps> steps;

    Step get (int i) const
    {
        const auto& s = steps[(size_t) i];
        return { s.offset.load(), s.gate.load(), s.accent.load(), s.slide.load(), s.tie.load(), s.cut.load() };
    }

    void set (int i, const Step& v)
    {
        auto& s = steps[(size_t) i];
        s.offset.store (v.offset);
        s.gate.store (v.gate);
        s.accent.store (v.accent);
        s.slide.store (v.slide);
        s.tie.store (v.tie);
        s.cut.store (v.cut);
    }

    PatternData snapshot (int bar = 0) const
    {
        PatternData p;
        for (int i = 0; i < kNumSteps; ++i) p[(size_t) i] = get (bar * kNumSteps + i);
        return p;
    }

    void assign (const PatternData& p, int bar = 0)
    {
        for (int i = 0; i < kNumSteps; ++i) set (bar * kNumSteps + i, p[(size_t) i]);
    }

    // the same bar in every bar slot (what a generated or loaded pattern looks like before you edit single bars)
    void assignAll (const PatternData& p)
    {
        for (int b = 0; b < kMaxBars; ++b) assign (p, b);
    }

    void copyBar (int from, int to)
    {
        if (from != to) assign (snapshot (from), to);
    }

    // with `bars` bars in the loop, the bars after them repeat the loop (bar j = bar j % bars). Editing a bar keeps that true,
    // so asking for more bars later starts from copies of what you hear now.
    void mirror (int bar, int bars)
    {
        for (int j = bars; j < kMaxBars; ++j)
            if (j % bars == bar) copyBar (bar, j);
    }
};

// ---------------------------------------------------------------- text notation
// "0a 0 12 . 3a . 7s 7 ..." : '.' = rest, number = semitone offset above the root,
// suffix letters: a = accent, s = slide, t = tie.  Missing steps are rests.
inline PatternData parsePattern (const std::string& text)
{
    PatternData p;
    size_t i = 0;
    int idx = 0;
    while (i < text.size() && idx < kNumSteps)
    {
        while (i < text.size() && text[i] == ' ') ++i;
        if (i >= text.size()) break;
        size_t j = i;
        while (j < text.size() && text[j] != ' ') ++j;
        const std::string tok = text.substr (i, j - i);
        i = j;

        Step s;
        if (tok != ".")
        {
            s.gate = true;
            s.offset = std::atoi (tok.c_str());
            for (char c : tok)
            {
                if (c == 'a') s.accent = true;
                if (c == 's') s.slide = true;
                if (c == 't') s.tie = true;
            }
        }
        p[(size_t) idx++] = s;
    }
    return p;
}

constexpr int kNumFactoryPatterns = 28;

inline const char* factoryPatternName (int i)
{
    static const char* n[kNumFactoryPatterns] = {
        "CLASSIC", "DRIVING", "OFFBEAT", "ARP UP", "ROLLING", "SPARSE", "ZIGZAG", "BOUNCE",
        "ACID TRAIN", "HOUSE JACK", "DETROIT", "EBM DRIVE", "DUB ROOT", "ELECTRO", "BREAK BASS", "MINOR ARP",
        "PHRYGIAN", "OCTAVES", "STUTTER", "SLIDER", "ACCENT RUN", "LONG TIE", "SYNCOPATED", "ONE DROP",
        "TRANCE ROLL", "PROG PULSE", "UPLIFT", "PROG BOUNCE" };
    return n[std::clamp (i, 0, kNumFactoryPatterns - 1)];
}

inline PatternData factoryPattern (int i)
{
    static const char* text[kNumFactoryPatterns] = {
        "0a 0 12 . 3a . 7s 7 0 12 . 10a 0 7s 3a .",
        "0 0 0a 0 0 0 0a 0 0 0 0a 0 0 0 0a 12",
        ". 0 . 0a . 0 . 12 . 0 . 0a . 12 . 7",
        "0 3 7 12 0 3 7 12 0 3 7 12 0 3 7a 15",
        "0 . 0 0a 12 . 0 0 7 . 0 0a 10s 12 0 .",
        "0a . . . 0 . . 7 . . 0a . . 12 . .",
        "0 12s 7 3 0a 12s 7 3 0 10s 5 3 0a 7 12 .",
        "0 . 12a 0 . 7 . 5s 3 . 0a . 12 . 0 7s",
        "0a 0 0 0a 0 0 12 0 0a 0 0 0a 7s 5 3 0",
        ". 0 . 0 . 0a . 0 . 0 . 0a . 0 12 .",
        "0 . 7 . 10a . 7 . 0 . 7 . 12a . 10s 7",
        "0 0 12 0 0 0 12 0 0 0 12 0 7 7 10 12",
        "0a . . . . . 0 . . . . . 7 . 10s .",
        "0 . . 0 . . 0a . 7 . . 5 . . 3 .",
        "0a . . 0 . 0 . . 0a . 0 . . 12a . 7",
        "0 3 7 3 0 3 7 12 10 7 3 7 0 3 7 3",
        "0 1a 0 . 3 . 1 0 . 7a 5 3s 1 0 . .",
        "0 12 0 12 0a 12 0 12 7 19 7 19 5a 17 5 17",
        "0a 0a . 0 0a . 0 0 0a 0a . 0 7a . 12 .",
        "0s 3s 5s 7s 10s 12s 10s 7s 5s 3s 0s 3s 7s 12s 7 0",
        "0a 0 3a 0 7a 0 10a 0 12a 0 10a 0 7a 0 3a 12",
        "0a 0t 0t 0t 7 0t 0t 5 0 0t 0t 12s 10 0t 7 .",
        "0 . . 0a . . 7 . . 0 . 12a . . 10 .",
        "0 . . . 0 . . . 0 . . . 0 . 7 .",
        ". 0 0 0a . 0 0 0 . 0 0 0a . 0 0 12",
        ". 0 . 0 . 0a . 0 . 0 . 0a . 0 . 7",
        "0a 0 0 0 0 0 12 0 3a 3 3 3 5 5 7a 7",
        "0 . 0 0a . 0 . 0 12 . 0 0a . 0 7 .",
    };
    return parsePattern (text[std::clamp (i, 0, kNumFactoryPatterns - 1)]);
}

inline PatternData defaultPattern() { return factoryPattern (0); }

// ---------------------------------------------------------------- generator
struct GenSettings
{
    float density    = 0.7f;   // chance a step plays (random mode)
    float accentProb = 0.25f;
    float slideProb  = 0.2f;
    float lockProb   = 0.25f;  // chance a step gets a random cutoff lock
    int   scale      = 0;      // index into scaleIntervals()
    int   octaves    = 2;      // 1..3
    int   length     = kNumSteps;
    bool  euclid     = false;
    int   hits       = 5;      // euclid: number of gate steps spread over `length`
    int   rotate     = 0;      // euclid: rotate the rhythm
};

inline const std::vector<int>& scaleIntervals (int scale)
{
    static const std::vector<std::vector<int>> scales = {
        { 0, 2, 3, 5, 7, 8, 10 },        // natural minor
        { 0, 1, 3, 5, 7, 8, 10 },        // phrygian
        { 0, 3, 5, 7, 10 },              // minor pentatonic
        { 0, 3, 5, 6, 7, 10 },           // blues
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },  // chromatic
        { 0, 2, 4, 5, 7, 9, 11 },        // major
        { 0, 2, 3, 5, 7, 9, 10 },        // dorian
        { 0, 2, 4, 6, 7, 9, 11 },        // lydian
        { 0, 2, 4, 5, 7, 9, 10 },        // mixolydian
        { 0, 2, 3, 5, 7, 8, 11 },        // harmonic minor
        { 0, 2, 3, 5, 7, 9, 11 },        // melodic minor
        { 0, 1, 4, 5, 7, 8, 10 },        // phrygian dominant
        { 0, 2, 3, 6, 7, 8, 11 },        // hungarian minor
        { 0, 1, 4, 5, 7, 8, 11 },        // arabic (double harmonic)
        { 0, 1, 5, 7, 8 },               // japanese (in sen)
        { 0, 2, 4, 6, 8, 10 },           // whole tone
        { 0, 2, 4, 7, 9 },               // major pentatonic
        { 0, 1, 3, 5, 6, 8, 10 },        // locrian
        { 0, 2, 3, 5, 6, 8, 9, 11 }      // diminished (whole-half)
    };
    return scales[(size_t) std::clamp (scale, 0, (int) scales.size() - 1)];
}

inline int randomOffset (std::mt19937& rng, const GenSettings& g)
{
    const auto& sc = scaleIntervals (g.scale);
    std::uniform_int_distribution<int> degree (0, (int) sc.size() - 1);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);

    int oct = 0;
    if (g.octaves > 1 && u (rng) > 0.65f)
        oct = std::uniform_int_distribution<int> (1, g.octaves - 1) (rng);

    return sc[(size_t) degree (rng)] + 12 * oct;
}

// Euclidean rhythm: spreads `hits` gates as evenly as possible over `steps` positions.
inline bool euclidGate (int i, int hits, int steps, int rotate)
{
    steps = std::clamp (steps, 1, kNumSteps);
    hits  = std::clamp (hits, 0, steps);
    const int k = (((i + rotate) % steps) + steps) % steps;
    return (k * hits) % steps < hits;
}

// A slide only makes sense when the next step actually plays.
inline void sanitizeSlides (PatternData& p, int length)
{
    length = std::clamp (length, 1, kNumSteps);
    for (int i = 0; i < kNumSteps; ++i)
    {
        auto& s = p[(size_t) i];
        if (i >= length) { s.slide = false; continue; }
        const auto& next = p[(size_t) ((i + 1) % length)];
        if (! s.gate || ! next.gate) s.slide = false;
    }
}

inline int randomLock (std::mt19937& rng)
{
    int v = std::uniform_int_distribution<int> (-8, 8) (rng);
    return v;
}

inline PatternData generatePattern (std::mt19937& rng, const GenSettings& g)
{
    PatternData p;
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const int len = std::clamp (g.length, 1, kNumSteps);

    bool gotFirst = false;
    for (int i = 0; i < len; ++i)
    {
        Step s;
        s.gate = g.euclid ? euclidGate (i, g.hits, len, g.rotate) : ((i == 0) || u (rng) < g.density);
        if (s.gate)
        {
            const bool first = ! gotFirst;       // the first note usually sits on the root
            gotFirst = true;
            s.offset = (first && u (rng) < 0.7f) ? 0 : randomOffset (rng, g);
            s.accent = u (rng) < g.accentProb;
            s.slide  = u (rng) < g.slideProb;
            s.cut    = u (rng) < g.lockProb ? randomLock (rng) : 0;
        }
        p[(size_t) i] = s;
    }

    sanitizeSlides (p, len);
    return p;
}

// Small random edits to an existing pattern instead of a full re-roll.
inline void mutatePattern (std::mt19937& rng, PatternData& p, const GenSettings& g, int minChanges = 2, int maxChanges = 4)
{
    const int len = std::clamp (g.length, 1, kNumSteps);
    const int changes = minChanges + (int) (rng() % (unsigned) (std::max (maxChanges - minChanges, 0) + 1));
    std::uniform_int_distribution<int> idx (0, len - 1);
    std::uniform_int_distribution<int> what (0, 4);

    for (int c = 0; c < changes; ++c)
    {
        auto& s = p[(size_t) idx (rng)];
        switch (what (rng))
        {
            case 0:  s.gate = ! s.gate; if (s.gate) s.offset = randomOffset (rng, g); break;
            case 1:  if (s.gate) s.offset = randomOffset (rng, g); break;
            case 2:  if (s.gate) s.accent = ! s.accent; break;
            case 3:  if (s.gate) s.slide = ! s.slide; break;
            default: if (s.gate && g.lockProb > 0.0f) s.cut = (s.cut != 0 && (rng() & 1u)) ? 0 : randomLock (rng); break;
        }
    }

    sanitizeSlides (p, len);
}

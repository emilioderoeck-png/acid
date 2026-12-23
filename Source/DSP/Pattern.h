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
// suffix letters: a = accent, s = slide (into the next step), t = tie.  "^N" after them locks the step's cutoff at N
// quarter-octaves (-12..+12), e.g. "3a^-4".  Missing steps are rests.  Reading stops at '|' (the end of a bar).
inline PatternData parsePattern (const std::string& text)
{
    PatternData p;
    size_t i = 0;
    int idx = 0;
    while (i < text.size() && idx < kNumSteps)
    {
        while (i < text.size() && text[i] == ' ') ++i;
        if (i >= text.size() || text[i] == '|') break;
        size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '|') ++j;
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
            const size_t lock = tok.find ('^');
            if (lock != std::string::npos) s.cut = std::clamp (std::atoi (tok.c_str() + lock + 1), -12, 12);
        }
        p[(size_t) idx++] = s;
    }
    return p;
}

constexpr int kNumFactoryPatterns = 48;

inline const char* factoryPatternName (int i)
{
    static const char* n[kNumFactoryPatterns] = {
        "CLASSIC", "DRIVING", "OFFBEAT", "ARP UP", "ROLLING", "SPARSE",
        "ZIGZAG", "BOUNCE", "ACID TRAIN", "HOUSE JACK", "DETROIT", "EBM DRIVE",
        "DUB ROOT", "ELECTRO", "BREAK BASS", "MINOR ARP", "PHRYGIAN", "OCTAVES",
        "STUTTER", "SLIDER", "ACCENT RUN", "LONG TIE", "SYNCOPATED", "ONE DROP",
        "TRANCE ROLL", "PROG PULSE", "UPLIFT", "PROG BOUNCE", "SQUELCH TALK", "FIVE ROUND",
        "SEVEN UP", "TRITONE", "CHROMA CREEP", "LOW DIVE", "HIGH SQUEAL", "CALL BACK",
        "WAREHOUSE", "HALF TIME", "NIGHT DRIFT", "DUB SKANK", "DUB STEPS", "ELECTRO SNAP",
        "ROBOT FUNK", "SKIP BEAT", "UNDERTOW", "GATE CLIMB", "SKY LIFT", "AFTER HOURS" };
    return n[std::clamp (i, 0, kNumFactoryPatterns - 1)];
}

// The written patterns: 1, 2 or 4 bars, bars separated by '|'. Notation as for parsePattern().
// Slots 0-27 keep the general character of the old pattern in the same slot, so existing presets still suit theirs.
inline const char* factoryPatternText (int i)
{
    static const char* text[kNumFactoryPatterns] = {
        // core acid: root anchor, octave drops and jumps, slides into accents
        "0a . 0 12s 0a . -12 . 3s 5a 0 . -12 0 10s 12a",
        "0 0 -12 0 0a 0 0 12 0 0 -12 0 0a 0s 1a 0",
        ". . -12 . . . 0a . . . -12 . . . 3s 5a",
        "0 3 7 10s 12a . 0 3 7 10 15s 12a . . 7 . | "
        "0 3 7 10s 12a . 15 12 10s 7a . 3 -2 . -12 .",
        "-12 0 0 -12 0a 0 -12 0 0 -12 0 0a -12 0 3s 1",
        "0a 0t . . . . -5 . . . -2s 0a . . 12 .",
        // broken and machine grooves
        "12 0 10s -2 7a -5 3s -9a 12 0 10 -2s 0a . 13s 12a",
        "-12a . 12 . -12 12s 0 . -12a . 12 . 10s 7 -12 .",
        "0a 0 0 12s 0a 0 10 0 0a 0 0 12s 13a 12 3s 5 | "
        "0a 0 0 12s 0a 0 -2 0 0s 1a 0s 3a 0s 6a 7s 12a",
        ". . 0a . . 12 . 0 . . 0a . 10s 12 . .",
        "0 . 7 . . 10a . 7 . . 3s 5a . . -2 . | "
        ". . 7 . 12a . . 10s 7 . 5 . 3s 0a . .",
        "0a 0 12 0 -12a 0 12 0 0a 0 12 0 1a 1 -2a -2",
        // dub, electro and breaks
        "-12a -12t . . . . . . . . -5 -5t . . -2s 0",
        "0a . . 0 . . -12 . . 10a . . 12 . 13 . | "
        "0a . . 0 . . -12 . 3a . 3 . 1s 0a . .",
        "0a . 0 . . . 12a . . -12 . 0 . 3s 5 .",
        "0 3 7 3 8a 7 3 . 0 3 7 12s 15a 12 7 . | "
        "-4 0 3 0 7a 3 0 . -2 2 5 8s 10a 7 5 .",
        "0a . 1s 0 . 0 13s 12a . . 1 0a . 3s 1a . | "
        "0a . 1s 0 . 5 3s 1a . . -12 . 8s 7a 1s 0",
        "0 12 -12 0 12a . 0 -12 . 12 0s 12a -12 . 12 -12",
        // accents, slides and ties
        "0a 0 0 . 0a 0 . 0 0 . 12a 12 12 . 6s 7",
        "0s 12s 10s 7a . . 3s 5s 3s 0a . . -2s 0s 13s 12a",
        "0 . 0 0a 3a 5a 6a . 0 . 0 12a 12a 10a . . | "
        "0 . 0 0a 3a 5a 6a 7a . . -12 0a 1a 3a 6a 7a",
        "0a 0t 0t 0t 0t 0s 3a 3t . . 10 10t 10t 10s 12a .",
        "0a . . -12 . . 3a . . 5 . . 7s 6 . .",
        ". . . . . . . . 0a . . . -12a . -2s 0",
        // trance and progressive
        ". 0 0a 0 . 0 0a 0 . -4 -4a -4 . -2 -2a 10",
        "0 . 0 . 0a . 0 . 0 . 0 7s 10a . 7 .",
        ". 0 12 0 . 0 12 0 . 0 12 0a . 7 12 . | "
        ". -4 8 -4 . -4 8 -4 . -4 8 -4a . 3 8 . | "
        ". 3 15 3 . 3 15 3 . 3 15 3a . 10 15 . | "
        ". -2 10 -2 . -2 10 -2 . -2 5s 10a . 12s 14 15a",
        "0 . . 0a . . -12 0 . . 3a . . 5s 7 . | "
        "12 . . 12a . . 0 10 . . 7a . . 3s 1 0",
        // odd cycles: rhythms that are not tied to 4s
        "0 . 12a . . 0s 3a . -12 . . 10s 12a . 0 .",
        "0a . 7 . -12 0a . 7 . -12 0a . 7 . -12 3a",
        "0a 0 10s 12a . 3 . 0a 0 10s 12a . 3 . 0a 6",
        "0a . 6s 7 0 . . -6a . 0 . 6s 5a . 0 . | "
        "0a . 6s 7 12 . 18s 19a . . -12 . -6s -5a . .",
        "0 0 1s 2a . 0 3s 4a . 0 5s 6a . -1s 0a .",
        "12a . . 0 . -12s -11 -12a . . 12s 0 . . -12 .",
        // call and answer
        "0 . 0 24a . . 0s 19s 22a . 0 . 24s 12a . .",
        "0a . 3 . 5s 6a . . . . . . . . . . | "
        ". . . . . . . . 12s 10 . 7a . 3 1 . | "
        "0a . 3 . 5s 6a . . . . -12 . . . . . | "
        ". . 12a . 15s 12 . 10a . 7s 6 . 5s 3a 1s 0",
        "-12a . -12 0 . -12 . 0a -12 . -12 1s 0a . -12 .",
        "0a 0t 0t . . . . . . . 7s 10a 10t . . .",
        "0a 0t 0t 0t 0t 0t . . . . . . . . . . | "
        ". . . . 7s 8 8t 8t 8t . . . . . . . | "
        "-4 -4t -4t -4t . . . . . . 3s 5a 5t . . . | "
        ". . . . . . . . -2 -2t -2t -2t -2s 0a 0t .",
        ". . . 12a . . . . . . 10s 12 . . . 3a | "
        ". . . 12a . . . . 7s 5a . . -12 -12t . .",
        // more bass, electro, offbeat and trance
        "0a 0t . -2 . . -4 . -5a -5t . . -12 . -2s -1",
        "0a 0 . . 12a . . 0 . 0 . -12 -2s 0a . . | "
        "0a 0 . . 15a . . 12 . 10 . -12 6s 5a . 3",
        "0 . 12 0a . . 10 . 0 12a . . 3s 5 . 12",
        ". . 0a . . . -12 -12 . . 3a . . . -2 0 | "
        ". . 0a . . . -12 -12 . 5s 6a . 7 . 10s 12a",
        "0 -12 -12 7a 0 -12 -12 7a 1s 0 -12 8a -2 -12 -11s -12a",
        "0a . 0 0 . 0 3a . 3 3 . 5a . 5 7 . | "
        "8a . 8 8 . 8 10a . 10 10 . 12a . 14s 15a .",
        ". 0 12a . . 0 12 . . 0 12a . . 7s 10 . | "
        ". 3 15a . . 5 17 . . 7 19a . 12s 19s 22s 24a",
        "0 . . . . . 1s 0a 0t . . . -5 . . .",
    };
    return text[std::clamp (i, 0, kNumFactoryPatterns - 1)];
}

// how many different bars a factory pattern has (a preset needs SEQ_BARS at least this high to play all of it)
inline int factoryPatternBars (int i)
{
    int n = 1;
    for (const char* c = factoryPatternText (i); *c != 0; ++c)
        if (*c == '|') ++n;
    return n;
}

// one bar of a factory pattern; bars past its end repeat it
inline PatternData factoryPattern (int i, int bar = 0)
{
    const std::string text = factoryPatternText (i);
    size_t from = 0;
    for (int b = bar % factoryPatternBars (i); b > 0; --b) from = text.find ('|', from) + 1;
    return parsePattern (text.substr (from));
}

// loads a factory pattern into all the bar slots, repeating it (so it agrees with mirror())
inline void loadFactoryPattern (AtomicPattern& p, int i)
{
    for (int b = 0; b < kMaxBars; ++b) p.assign (factoryPattern (i, b), b);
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
    const int v = std::uniform_int_distribution<int> (1, 8) (rng);
    return (rng() & 1u) ? v : -v;
}

// Pitches are handled as scale degrees: 0 is the root, negative ones lie below it. RANGE is the span they may cover:
// 1 = the octave above the root, 2 = an octave either side, 3 = one octave down and two up.
struct ScaleRange
{
    const std::vector<int>& sc;
    int n, lo, hi;

    explicit ScaleRange (const GenSettings& g)
        : sc (scaleIntervals (g.scale)), n ((int) sc.size()),
          lo (g.octaves > 1 ? -n : 0),
          hi (g.octaves > 2 ? 2 * n : g.octaves > 1 ? n : n - 1) {}

    int offset (int degree) const
    {
        const int oct = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
        return 12 * oct + sc[(size_t) (degree - oct * n)];
    }

    // the degree at (or just below) a semitone offset, kept inside the range
    int degreeOf (int semis) const
    {
        int d = lo;
        while (d < hi && offset (d + 1) <= semis) ++d;
        return d;
    }

    int fold (int d) const       // bring a degree back into the range by octaves
    {
        while (d > hi) d -= n;
        while (d < lo) d += n;
        return std::clamp (d, lo, hi);
    }
};

inline int randomDegree (std::mt19937& rng, const ScaleRange& r)
{
    return std::uniform_int_distribution<int> (r.lo, r.hi) (rng);
}

// the next note of a line: mostly the root or a small move, sometimes an octave jump or a leap
inline int nextDegree (std::mt19937& rng, const ScaleRange& r, int prev)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const float k = u (rng);
    if (k < 0.36f) return 0;                                                    // the anchor
    if (k < 0.52f) return r.fold ((u (rng) < 0.5f ? 0 : prev) + (u (rng) < 0.5f ? r.n : -r.n));   // octave up or down
    if (k < 0.82f) return r.fold (prev + (u (rng) < 0.5f ? 1 : -1) * (u (rng) < 0.7f ? 1 : 2));
    return randomDegree (rng, r);
}

// a different note from `a` and `b`: a neighbour or an octave away, so a slide has somewhere to go
inline int otherDegree (std::mt19937& rng, const ScaleRange& r, int a, int b)
{
    for (int tries = 0; tries < 12; ++tries)
    {
        const int moves[] = { 1, -1, r.n, -r.n, 2 };
        const int d = r.fold (a + moves[rng() % 5u]);
        if (d != a && d != b) return d;
    }
    for (int d = r.lo; d <= r.hi; ++d)
        if (d != a && d != b) return d;
    return a;
}

// Writes a phrase: a short motif, repeated with small changes, then an ending that leads back to the start.
inline PatternData generatePattern (std::mt19937& rng, const GenSettings& g)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const ScaleRange r (g);
    const int len = std::clamp (g.length, 1, kNumSteps);

    // one set of dice per step, so that repeating the motif repeats its rhythm, notes and articulation
    struct Dice { float gate = 1, accent = 1, slide = 1, lock = 1; int degree = 0, cut = 0; };
    std::array<Dice, kNumSteps> d;

    static const int motifs[] = { 3, 4, 6, 8, 8, 8 };                          // 3 and 6 pull against the beat
    const int motif = std::min (len, motifs[rng() % 6u]);
    int prev = 0;
    auto roll = [&] (Dice& x)
    {
        x.gate = u (rng); x.accent = u (rng); x.slide = u (rng); x.lock = u (rng); x.cut = randomLock (rng);
        x.degree = prev = nextDegree (rng, r, prev);
    };

    const int ending = len - std::max (2, len / 4);
    for (int i = 0; i < len; ++i)
    {
        if (i < motif) { roll (d[(size_t) i]); continue; }
        d[(size_t) i] = d[(size_t) (i % motif)];
        if (i >= ending)
        {
            if (u (rng) < 0.6f) roll (d[(size_t) i]);
        }
        else
        {
            Dice fresh; roll (fresh);
            if (u (rng) < 0.08f) d[(size_t) i] = fresh;                        // a changed step
            else if (u (rng) < 0.12f) d[(size_t) i].degree = fresh.degree;      // the same rhythm, another note
        }
    }

    PatternData p;
    std::array<int, kNumSteps> degree {};
    bool gotFirst = false;
    for (int i = 0; i < len; ++i)
    {
        const Dice& x = d[(size_t) i];
        Step s;
        s.gate = g.euclid ? euclidGate (i, g.hits, len, g.rotate) : (i == 0 || x.gate < g.density);
        if (s.gate)
        {
            degree[(size_t) i] = gotFirst ? x.degree : 0;                      // the first note sits on the root
            gotFirst = true;
            // accents lean on the pulse: the beat most, then the off-beats, then the steps between (they average out to the knob)
            const float w = i % 4 == 0 ? 1.45f : i % 4 == 2 ? 1.15f : 0.7f;
            const float a = std::clamp (g.accentProb, 0.0f, 1.0f);
            s.accent = x.accent < a * w + a * a * (1.0f - w);
            s.slide  = x.slide < g.slideProb;
            s.cut    = x.lock < g.lockProb ? x.cut : 0;
        }
        p[(size_t) i] = s;
    }
    sanitizeSlides (p, len);

    // a slide leads somewhere: if both ends are the same note, move one of them
    for (int i = 0; i < len; ++i)
    {
        const int j = (i + 1) % len;
        if (! p[(size_t) i].slide || i == j || degree[(size_t) i] != degree[(size_t) j]) continue;
        if (j != 0) degree[(size_t) j] = otherDegree (rng, r, degree[(size_t) i], degree[(size_t) i]);
        else        degree[(size_t) i] = otherDegree (rng, r, 0, degree[(size_t) ((i + len - 1) % len)]);
    }

    for (int i = 0; i < len; ++i)
        if (p[(size_t) i].gate) p[(size_t) i].offset = r.offset (degree[(size_t) i]);
    return p;
}

// A few musical edits to an existing pattern instead of a full re-roll: the phrase stays recognisable.
inline void mutatePattern (std::mt19937& rng, PatternData& p, const GenSettings& g, int minChanges = 2, int maxChanges = 4)
{
    const ScaleRange r (g);
    const int len = std::clamp (g.length, 1, kNumSteps);
    const int changes = minChanges + (int) (rng() % (unsigned) (std::max (maxChanges - minChanges, 0) + 1));

    auto pick = [&] (bool gated, int from)       // a random step from `from` on that does (or does not) play; -1 if none
    {
        int found[kNumSteps], n = 0;
        for (int i = from; i < len; ++i) if (p[(size_t) i].gate == gated) found[n++] = i;
        return n > 0 ? found[rng() % (unsigned) n] : -1;
    };

    for (int c = 0, tries = 0; c < changes && tries < 64; ++tries)
    {
        const int what = (int) (rng() % 7u);
        const int i = pick (true, what <= 1 ? 1 : 0);       // the first note keeps its pitch: it is the anchor
        if (what == 4)                                      // add a note
        {
            const int k = pick (false, 0);
            if (k < 0) continue;
            Step s;
            s.gate = true;
            s.offset = r.offset (rng() % 3u == 0 ? 0 : randomDegree (rng, r));
            if (g.euclid)                                   // the number of hits stays: move a note here instead
            {
                const int from = pick (true, 1);
                if (from < 0) continue;
                s = p[(size_t) from];
                p[(size_t) from] = Step {};
            }
            p[(size_t) k] = s;
            ++c;
            continue;
        }
        if (i < 0) continue;
        auto& s = p[(size_t) i];
        const Step before = s;
        switch (what)
        {
            case 0:                                          // octave jump
            {
                const int d = r.degreeOf (s.offset);
                s.offset = r.offset (r.fold (d + (rng() & 1u ? r.n : -r.n)));
                break;
            }
            case 1:                                          // one step up or down the scale
                s.offset = r.offset (r.fold (r.degreeOf (s.offset) + (rng() & 1u ? 1 : -1)));
                break;
            case 2:  s.accent = ! s.accent && g.accentProb > 0.0f; break;
            case 3:
                s.slide = ! s.slide && g.slideProb > 0.0f && p[(size_t) ((i + 1) % len)].gate;
                break;
            case 5:                                          // drop a note (never the first; euclid keeps its hits)
                if (i > 0 && ! g.euclid) s = Step {};
                break;
            default:
                if (g.lockProb > 0.0f) s.cut = (s.cut != 0 && (rng() & 1u)) ? 0 : randomLock (rng);
                break;
        }
        if (s.gate != before.gate || s.offset != before.offset || s.accent != before.accent || s.slide != before.slide || s.cut != before.cut)
            ++c;
    }

    for (int i = 0; i < len; ++i)                            // a tie needs a note before it
        if (p[(size_t) i].tie && ! p[(size_t) ((i + len - 1) % len)].gate) p[(size_t) i].tie = false;
    sanitizeSlides (p, len);
}

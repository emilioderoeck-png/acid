#pragma once
// Pattern data model + acid pattern generator. No JUCE dependency.

#include <algorithm>
#include <array>
#include <atomic>
#include <random>
#include <vector>

constexpr int kNumSteps = 16;

struct Step
{
    int  offset = 0;       // semitones above the root note
    bool gate   = false;   // step plays a note
    bool accent = false;   // accented note
    bool slide  = false;   // glide from this note into the next step's note (303 behaviour)
    bool tie    = false;   // do not retrigger: hold the previous note through this step
};

using PatternData = std::array<Step, kNumSteps>;

struct AtomicStep
{
    std::atomic<int>  offset { 0 };
    std::atomic<bool> gate   { false };
    std::atomic<bool> accent { false };
    std::atomic<bool> slide  { false };
    std::atomic<bool> tie    { false };
};

// Lock-free shared pattern: the editor writes, the audio thread reads.
class AtomicPattern
{
public:
    std::array<AtomicStep, kNumSteps> steps;

    Step get (int i) const
    {
        const auto& s = steps[(size_t) i];
        return { s.offset.load(), s.gate.load(), s.accent.load(), s.slide.load(), s.tie.load() };
    }

    void set (int i, const Step& v)
    {
        auto& s = steps[(size_t) i];
        s.offset.store (v.offset);
        s.gate.store (v.gate);
        s.accent.store (v.accent);
        s.slide.store (v.slide);
        s.tie.store (v.tie);
    }

    PatternData snapshot() const
    {
        PatternData p;
        for (int i = 0; i < kNumSteps; ++i) p[(size_t) i] = get (i);
        return p;
    }

    void assign (const PatternData& p)
    {
        for (int i = 0; i < kNumSteps; ++i) set (i, p[(size_t) i]);
    }
};

inline PatternData defaultPattern()
{
    static const int  offs[kNumSteps] = { 0, 0, 12, 0, 3, 0, 7, 0, 0, 12, 0, 10, 0, 7, 3, 0 };
    static const int  gate[kNumSteps] = { 1, 1, 1,  0, 1, 0, 1, 1, 1, 1,  0, 1,  1, 1, 1, 0 };
    static const int  acc [kNumSteps] = { 1, 0, 0,  0, 1, 0, 0, 0, 1, 0,  0, 1,  0, 0, 1, 0 };
    static const int  sld [kNumSteps] = { 0, 0, 0,  0, 0, 0, 1, 0, 0, 0,  0, 0,  0, 1, 0, 0 };

    PatternData p;
    for (size_t i = 0; i < (size_t) kNumSteps; ++i)
        p[i] = { offs[i], gate[i] != 0, acc[i] != 0, sld[i] != 0, false };
    return p;
}

// ---------------------------------------------------------------- generator

struct GenSettings
{
    float density    = 0.7f;   // chance a step plays
    float accentProb = 0.25f;
    float slideProb  = 0.2f;
    int   scale      = 0;      // index into scaleIntervals()
    int   octaves    = 2;      // 1..3
    int   length     = kNumSteps;
};

inline const std::vector<int>& scaleIntervals (int scale)
{
    static const std::vector<std::vector<int>> scales = {
        { 0, 2, 3, 5, 7, 8, 10 },        // natural minor
        { 0, 1, 3, 5, 7, 8, 10 },        // phrygian
        { 0, 3, 5, 7, 10 },              // minor pentatonic
        { 0, 3, 5, 6, 7, 10 },           // blues
        { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }   // chromatic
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

inline PatternData generatePattern (std::mt19937& rng, const GenSettings& g)
{
    PatternData p;
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const int len = std::clamp (g.length, 1, kNumSteps);

    for (int i = 0; i < len; ++i)
    {
        Step s;
        s.gate = (i == 0) || u (rng) < g.density;
        if (s.gate)
        {
            s.offset = (i == 0 && u (rng) < 0.7f) ? 0 : randomOffset (rng, g);
            s.accent = u (rng) < g.accentProb;
            s.slide  = u (rng) < g.slideProb;
        }
        p[(size_t) i] = s;
    }

    sanitizeSlides (p, len);
    return p;
}

// Small random edits to an existing pattern instead of a full re-roll.
inline void mutatePattern (std::mt19937& rng, PatternData& p, const GenSettings& g)
{
    const int len = std::clamp (g.length, 1, kNumSteps);
    const int changes = 2 + (int) (rng() % 3);
    std::uniform_int_distribution<int> idx (0, len - 1);
    std::uniform_int_distribution<int> what (0, 3);

    for (int c = 0; c < changes; ++c)
    {
        auto& s = p[(size_t) idx (rng)];
        switch (what (rng))
        {
            case 0:  s.gate = ! s.gate; if (s.gate) s.offset = randomOffset (rng, g); break;
            case 1:  if (s.gate) s.offset = randomOffset (rng, g); break;
            case 2:  if (s.gate) s.accent = ! s.accent; break;
            default: if (s.gate) s.slide = ! s.slide; break;
        }
    }

    sanitizeSlides (p, len);
}

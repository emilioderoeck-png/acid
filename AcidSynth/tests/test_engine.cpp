// Offline sanity tests for the DSP core (no JUCE needed):
//   g++ -std=c++17 -O2 -Wall -Wextra -I../Source/DSP test_engine.cpp -o test_engine && ./test_engine [out.wav]
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include "AcidEngine.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("FAIL: %s\n", msg); ++failures; } else std::printf ("ok:   %s\n", msg); } while (0)

static void writeWav (const char* path, const std::vector<float>& s, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (! f) return;
    const uint32_t dataBytes = (uint32_t) (s.size() * 2), rate = (uint32_t) sr, byteRate = rate * 2;
    const uint16_t fmt = 1, ch = 1, align = 2, bits = 16;
    const uint32_t fmtSize = 16, riffSize = 36 + dataBytes;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riffSize, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f);
    std::fwrite (&fmtSize, 4, 1, f); std::fwrite (&fmt, 2, 1, f); std::fwrite (&ch, 2, 1, f);
    std::fwrite (&rate, 4, 1, f); std::fwrite (&byteRate, 4, 1, f); std::fwrite (&align, 2, 1, f);
    std::fwrite (&bits, 2, 1, f); std::fwrite ("data", 1, 4, f); std::fwrite (&dataBytes, 4, 1, f);
    for (float x : s) { const int16_t v = (int16_t) (std::max (-1.0f, std::min (1.0f, x)) * 32767.0f); std::fwrite (&v, 2, 1, f); }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    const int sr = 48000;
    AtomicPattern pattern;
    pattern.assign (defaultPattern());

    AcidEngine engine;
    engine.prepare (sr, &pattern);

    AcidVoice::Params vp;
    vp.cutoff = 500.0f; vp.resonance = 0.7f; vp.envMod = 0.7f; vp.decay = 0.3f; vp.drive = 0.4f;

    AcidEngine::SeqParams sp;
    sp.on = true; sp.length = 16; sp.stepLenQ = 0.25; sp.gateLen = 0.6;

    AcidEngine::Transport tr;   // free-running at 120 bpm

    // ---------------------------------------------------------- sequencer
    const int total = sr * 4;                  // 4 s = 2 bars at 120 bpm = 2 pattern cycles
    std::vector<float> out ((size_t) total);
    std::vector<int> stepSeen;
    bool anyNaN = false;
    float peak = 0.0f;

    engine.beginBlock (vp, sp, tr);
    engine.noteOn (36, 100);                   // root C2

    int block = 256, lastStep = -2;
    for (int pos = 0; pos < total; pos += block)
    {
        engine.beginBlock (vp, sp, tr);
        for (int i = 0; i < block && pos + i < total; ++i)
        {
            const float y = engine.renderSample();
            out[(size_t) (pos + i)] = y;
            if (! std::isfinite (y)) anyNaN = true;
            peak = std::max (peak, std::fabs (y));
            const int s = engine.getUiStep();
            if (s != lastStep) { stepSeen.push_back (s); lastStep = s; }
        }
    }

    float rms = 0.0f;
    for (float x : out) rms += x * x;
    rms = std::sqrt (rms / (float) total);

    std::printf ("peak %.3f  rms %.3f  steps seen %zu\n", peak, rms, stepSeen.size());
    CHECK (! anyNaN, "no NaN/Inf in output");
    CHECK (peak > 0.05f, "sequencer produces audible output");
    CHECK (peak < 1.0f, "output does not clip");

    bool inOrder = stepSeen.size() >= 30;
    for (size_t i = 1; i < stepSeen.size() && inOrder; ++i)
        if (stepSeen[i] != (stepSeen[i - 1] + 1) % 16) inOrder = false;
    CHECK (inOrder, "pattern steps advance 0..15 in order and loop");

    // step timing: 1/16 at 120 bpm = 125 ms -> 32 steps in 4 s (first one quantised to the next boundary)
    CHECK (stepSeen.size() >= 31 && stepSeen.size() <= 34, "step count matches tempo (1/16 @ 120 bpm)");

    // key release (gated mode) should silence the sequencer
    engine.noteOff (36);
    float tail = 0.0f;
    for (int i = 0; i < sr / 2; ++i) tail = std::max (tail, std::fabs (engine.renderSample()));
    float tail2 = 0.0f;
    for (int i = 0; i < sr / 4; ++i) tail2 = std::max (tail2, std::fabs (engine.renderSample()));
    CHECK (tail2 < 1.0e-4f, "releasing the key stops the sequencer (gated mode)");
    CHECK (engine.getUiStep() == -1, "UI step cleared after stop");

    // transposition: a different root must change the pitch content (compare zero-crossing rates)
    auto zcr = [&] (int rootNote)
    {
        AcidEngine e; e.prepare (sr, &pattern);
        AcidVoice::Params p2 = vp; p2.cutoff = 6000.0f; p2.resonance = 0.0f; p2.envMod = 0.0f; p2.drive = 0.0f;
        e.beginBlock (p2, sp, tr); e.noteOn (rootNote, 100);
        int crossings = 0; float prev = 0.0f;
        for (int i = 0; i < sr * 2; ++i)
        {
            if (i % 256 == 0) e.beginBlock (p2, sp, tr);
            const float y = e.renderSample();
            if ((y > 0.0f) != (prev > 0.0f)) ++crossings;
            prev = y;
        }
        return crossings;
    };
    const int zLow = zcr (36), zHigh = zcr (48);
    std::printf ("zero crossings root36 %d, root48 %d\n", zLow, zHigh);
    CHECK (zHigh > zLow * 1.5, "holding a higher key transposes the pattern up");

    // ---------------------------------------------------------- direct MIDI mode
    AcidEngine e2; e2.prepare (sr, &pattern);
    AcidEngine::SeqParams off = sp; off.on = false;
    e2.beginBlock (vp, off, tr);
    e2.noteOn (45, 90);
    float pk = 0.0f;
    for (int i = 0; i < sr / 4; ++i) pk = std::max (pk, std::fabs (e2.renderSample()));
    CHECK (pk > 0.05f, "direct MIDI note plays with sequencer off");
    e2.noteOff (45);
    float t2 = 0.0f;
    for (int i = 0; i < sr / 2; ++i) t2 = std::max (t2, std::fabs (e2.renderSample()));
    float t3 = 0.0f;
    for (int i = 0; i < sr / 4; ++i) t3 = std::max (t3, std::fabs (e2.renderSample()));
    CHECK (t3 < 1.0e-4f, "direct MIDI note releases to silence");

    // ---------------------------------------------------------- generator
    std::mt19937 rng (1234);
    GenSettings g;
    int slideBad = 0, gateTotal = 0;
    for (int n = 0; n < 200; ++n)
    {
        auto p = generatePattern (rng, g);
        for (int i = 0; i < 16; ++i)
        {
            gateTotal += p[(size_t) i].gate ? 1 : 0;
            if (p[(size_t) i].slide && ! p[(size_t) ((i + 1) % 16)].gate) ++slideBad;
        }
        mutatePattern (rng, p, g);
    }
    std::printf ("avg active steps %.1f of 16 (density %.2f)\n", gateTotal / 200.0, g.density);
    CHECK (slideBad == 0, "generator never produces a slide into a rest");
    CHECK (gateTotal / 200.0 > 8.0 && gateTotal / 200.0 < 14.5, "generator density is in a sane range");

    if (argc > 1) { writeWav (argv[1], out, sr); std::printf ("wrote %s\n", argv[1]); }

    std::printf ("%s\n", failures == 0 ? "ALL PASSED" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}

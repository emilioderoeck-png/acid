#pragma once
// The drum machine of HEARTBREAK: 8 pads, each with a sound (one of the built-in library or a sample you loaded),
// its own 16-step lane (any length from 1 to 16, so lanes can run against each other) and a small voice
// (level, pitch, decay, pan, tone, drive, choke group). Played by its own sequencer, locked to the host tempo, or from MIDI keys.
// No JUCE dependency.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>
#include "DrumLibrary.h"
#include "SampleData.h"
#include "SpecCommon.h"

constexpr int kDrumSteps = 16;

struct PadParams { int sample = 0; float level = 0.8f, pitch = 0.0f, decay = 1.0f, pan = 0.0f, tone = 1.0f, drive = 0.0f; int choke = 0; bool mute = false; };

struct DrumParams
{
    bool on = true, freeRun = false;
    int rate = 0;
    float swing = 0.0f, level = 0.8f;
    PadParams pad[kNumPads];
};

// a step holds a velocity: 0 = off, 1..127 = the hit's velocity (kVelHit is a normal hit, kVelAccent the loudest)
constexpr int kVelHit = 92, kVelAccent = 127;
// patterns saved by earlier versions held 0 / 1 / 2 (off / hit / accent)
inline int velFromLegacy (int v) { return v <= 0 ? 0 : (v == 1 ? kVelHit : (v == 2 ? kVelAccent : std::min (v, 127))); }

struct DrumPatternData
{
    std::array<std::array<uint8_t, kDrumSteps>, kNumPads> step {};
    std::array<int, kNumPads> length { 16, 16, 16, 16, 16, 16, 16, 16 };
};

// thread-safe copy of the pattern: the interface edits it, the audio thread reads it
class AtomicDrumPattern
{
public:
    AtomicDrumPattern() { for (auto& p : s) for (auto& v : p) v.store (0); for (auto& l : n) l.store (16); }

    int get (int pad, int i) const { return s[(size_t) pad][(size_t) i].load (std::memory_order_relaxed); }
    void set (int pad, int i, int v) { s[(size_t) pad][(size_t) i].store ((uint8_t) std::clamp (v, 0, 127), std::memory_order_relaxed); }
    int  length (int pad) const { return n[(size_t) pad].load (std::memory_order_relaxed); }
    void setLength (int pad, int len) { n[(size_t) pad].store (std::clamp (len, 1, kDrumSteps), std::memory_order_relaxed); }

    DrumPatternData snapshot() const
    {
        DrumPatternData d;
        for (int p = 0; p < kNumPads; ++p) { d.length[(size_t) p] = length (p); for (int i = 0; i < kDrumSteps; ++i) d.step[(size_t) p][(size_t) i] = (uint8_t) get (p, i); }
        return d;
    }
    void assign (const DrumPatternData& d)
    {
        for (int p = 0; p < kNumPads; ++p) { setLength (p, d.length[(size_t) p]); for (int i = 0; i < kDrumSteps; ++i) set (p, i, d.step[(size_t) p][(size_t) i]); }
    }
    void clearLane (int pad) { for (int i = 0; i < kDrumSteps; ++i) set (pad, i, 0); }

    // a lane written as text: '.' = off, 'x' = hit, 'X' = accent (a velocity per step is edited in the interface). The text length (1..16) becomes the lane length.
    void setLane (int pad, const std::string& text)
    {
        clearLane (pad);
        const int len = std::clamp ((int) text.size(), 1, kDrumSteps);
        setLength (pad, text.empty() ? 16 : len);
        for (int i = 0; i < len && i < (int) text.size(); ++i) set (pad, i, text[(size_t) i] == 'X' ? kVelAccent : (text[(size_t) i] == 'x' ? kVelHit : 0));
    }

private:
    std::array<std::array<std::atomic<uint8_t>, kDrumSteps>, kNumPads> s;
    std::array<std::atomic<int>, kNumPads> n;
};

// ------------------------------------------------------------------------------------------------ pattern generator
// Writes a believable lane for a sound of the given category (KICK, SNARE, HAT, ...).
inline void generateDrumLane (std::mt19937& rng, const char* category, std::array<uint8_t, kDrumSteps>& lane, float density)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const std::string c (category);
    auto chance = [&] (float p) { return u (rng) < p; };
    lane.fill (0);
    density = std::clamp (density, 0.0f, 1.0f);

    // velocities: strong hits on the pulse, a normal hit elsewhere, and quiet ghost notes on the off-positions, all slightly different
    auto vel = [&] (int centre, int spread) { return std::clamp (centre + (int) std::lround ((u (rng) - 0.5f) * 2.0f * (float) spread), 8, 127); };
    for (int i = 0; i < kDrumSteps; ++i)
    {
        const bool beat = i % 4 == 0, off8 = i % 4 == 2, backbeat = i == 4 || i == 12;
        float p = 0.0f; int v = kVelHit; bool strong = false;
        if (c == "KICK")        { p = beat ? 0.95f : (off8 ? 0.12f : 0.07f + 0.1f * density); strong = beat; if (i == 0) p = 1.0f; }
        else if (c == "SNARE" || c == "CLAP") { p = backbeat ? 0.92f : (i % 2 == 1 ? 0.04f + 0.12f * density : 0.03f); strong = backbeat; }
        else if (c == "HAT")    { p = off8 ? 0.85f : (i % 2 == 1 ? 0.15f + 0.5f * density : (beat ? 0.2f : 0.1f)); strong = off8; }
        else if (c == "CYMBAL") { p = i == 0 ? 0.5f : 0.02f; strong = true; }
        else if (c == "TOM")    { p = i >= 11 ? 0.2f + 0.25f * density : 0.04f; }
        else                    { p = 0.08f + 0.3f * density * (i % 2 == 1 ? 1.0f : 0.7f); }   // PERC, RIM, FX, SYNTH: sparse and syncopated
        if (! chance (p)) continue;
        if (strong)                 v = i == 0 ? kVelAccent : vel (118, 9);
        else if (p < 0.35f)         v = vel (62, 14);                 // an unlikely hit is a ghost note
        else                        v = vel (kVelHit, 10);
        lane[(size_t) i] = (uint8_t) v;
    }
}

// ------------------------------------------------------------------------------------------------ the machine
class DrumMachine
{
public:
    void prepare (double sr, const AtomicDrumPattern* pat)
    {
        sampleRate = sr;
        pattern = pat;
        lib = &DrumLibrary::get();
        for (auto& x : uiStepIdx) x.store (-1);
        flush();
    }

    // user samples are owned by the processor; the engine only reads the pointers
    void setUserSample (int pad, const UserSample* s) { user[(size_t) pad].store (s); }

    void flush()
    {
        for (auto& v : voices) v.active = false;
        lastAbs = kNone;
        lastPpq = 0.0;
    }

    // thread-safe "play this pad now" for the interface (called from any thread)
    void requestTrigger (int pad, float vel) { pending[(size_t) pad].store (vel); }

    void setParams (const DrumParams& p) { params = p; }
    void setBusPitch (float semitones) { busRatio = semitones == 0.0f ? 1.0 : std::pow (2.0, (double) semitones / 12.0); }   // all pads, live (LFO)
    const DrumParams& getParams() const { return params; }

    bool wantsKey (int note) const { return note >= kFirstKey && note < kFirstKey + kNumPads; }
    void keyOn (int note, int velocity) { trigger (note - kFirstKey, std::clamp (velocity / 127.0f, 0.1f, 1.0f)); }

    int uiStep (int pad) const { return uiStepIdx[(size_t) pad].load(); }
    float uiPadFlash (int pad) const { return uiFlash[(size_t) pad].load(); }

    void trigger (int pad, float vel)
    {
        if (pad < 0 || pad >= kNumPads || lib == nullptr) return;
        const auto& pp = params.pad[pad];
        if (pp.mute) return;

        // choke: the same pad, or any pad in the same non-zero choke group, is cut off quickly
        for (auto& v : voices)
            if (v.active && ! v.fading && (v.pad == pad || (pp.choke > 0 && params.pad[v.pad].choke == pp.choke)))
                v.fading = true;

        const float* dl = nullptr; const float* dr = nullptr; int len = 0; double srcSr = drumsynth::kLibSr;
        if (pp.sample >= kUserSample)
        {
            const UserSample* u = user[(size_t) pad].load();
            if (u == nullptr || u->l.empty()) return;
            dl = u->l.data(); dr = u->r.empty() ? u->l.data() : u->r.data(); len = (int) u->l.size(); srcSr = u->sampleRate;
        }
        else
        {
            const auto& d = lib->data[(size_t) std::clamp (pp.sample, 0, kNumDrumSamples - 1)];
            dl = dr = d.data(); len = (int) d.size();
        }
        if (len < 2) return;

        Voice* slot = nullptr;
        for (auto& v : voices) if (! v.active) { slot = &v; break; }
        if (slot == nullptr)
        {
            slot = &voices[0];
            for (auto& v : voices) if (v.age > slot->age) slot = &v;
        }

        Voice& v = *slot;
        v = Voice();
        v.active = true; v.pad = pad;
        v.l = dl; v.r = dr; v.len = len;
        v.step = std::pow (2.0, pp.pitch / 12.0) * srcSr / sampleRate;
        v.gain = vel * pp.level;
        const float a = (pp.pan + 1.0f) * 0.25f * 3.14159265f;       // constant-power pan
        v.gl = std::cos (a) * 1.41421356f; v.gr = std::sin (a) * 1.41421356f;
        v.useDecay = pp.decay < 0.999f;
        v.decayCoef = v.useDecay ? (float) std::exp (-1.0 / (sampleRate * 0.015 * std::pow (300.0, (double) pp.decay))) : 1.0f;
        v.drive = pp.drive;
        v.driveGain = 1.0f + pp.drive * 8.0f;
        v.driveNorm = 1.0f / std::tanh (v.driveGain);
        // a soft hit is also a duller hit: the tone filter closes a little as the velocity drops
        const float softness = 1.0f - std::clamp (vel, 0.0f, 1.0f);
        const float toneEff = std::clamp (pp.tone - 0.35f * softness * softness, 0.0f, 1.0f);
        v.useTone = toneEff < 0.995f;
        v.toneCoef = 1.0f - std::exp (-6.2831853f * 200.0f * std::pow (100.0f, toneEff) / (float) sampleRate);
        uiFlash[(size_t) pad].store (vel);
    }

    // one stereo sample. ppq: position in quarter notes; running: the host transport is playing (or free-run is on)
    void process (double ppq, double qps, bool hostPlaying, float& outL, float& outR)
    {
        if (++pendingPoll >= 64)
        {
            pendingPoll = 0;
            for (int p = 0; p < kNumPads; ++p)
            {
                const float v = pending[(size_t) p].exchange (0.0f);
                if (v > 0.0f) trigger (p, v);
            }
            for (auto& f : uiFlash) f.store (f.load() * 0.9f);
        }

        const bool run = params.on && (hostPlaying || params.freeRun) && pattern != nullptr;
        if (run) stepSequencer (ppq, qps);
        else { lastAbs = kNone; for (auto& s : uiStepIdx) s.store (-1); }

        float l = 0.0f, r = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const int i0 = (int) v.pos;
            if (i0 >= v.len - 1) { v.active = false; continue; }
            const float f = (float) (v.pos - i0);
            float sl = v.l[i0] + (v.l[i0 + 1] - v.l[i0]) * f;
            float sr2 = v.r[i0] + (v.r[i0 + 1] - v.r[i0]) * f;
            v.pos += v.step * busRatio;

            if (v.useTone) { v.lpL += v.toneCoef * (sl - v.lpL); v.lpR += v.toneCoef * (sr2 - v.lpR); sl = v.lpL; sr2 = v.lpR; }
            if (v.drive > 0.001f) { sl = std::tanh (sl * v.driveGain) * v.driveNorm; sr2 = std::tanh (sr2 * v.driveGain) * v.driveNorm; }
            if (v.useDecay) { v.env *= v.decayCoef; if (v.env < 0.0005f) v.active = false; }
            if (v.fading) { v.fade *= 0.9985f; if (v.fade < 0.002f) v.active = false; }
            const float g = v.gain * v.env * v.fade;
            l += sl * g * v.gl;
            r += sr2 * g * v.gr;
            ++v.age;
        }
        outL = l * params.level;
        outR = r * params.level;
    }

    static constexpr int kFirstKey = 36;       // C1 .. G1 play the eight pads

private:
    static constexpr long long kNone = std::numeric_limits<long long>::min();

    struct Voice
    {
        bool active = false, fading = false, useDecay = false, useTone = false;
        int pad = 0, len = 0, age = 0;
        const float* l = nullptr; const float* r = nullptr;
        double pos = 0.0, step = 1.0;
        float gain = 1.0f, gl = 1.0f, gr = 1.0f, env = 1.0f, fade = 1.0f, decayCoef = 1.0f, toneCoef = 1.0f, lpL = 0.0f, lpR = 0.0f;
        float drive = 0.0f, driveGain = 1.0f, driveNorm = 1.0f;
    };

    void stepSequencer (double ppq, double qps)
    {
        const double L = seqRateQuarters (params.rate);
        const double swing = std::clamp ((double) params.swing, 0.0, 1.0) * 0.5;
        const double pairLen = 2.0 * L, firstLen = L * (1.0 + swing);
        const double pair = std::floor (ppq / pairLen), within = ppq - pair * pairLen;
        const bool second = within >= firstLen;
        const long long abs = (long long) pair * 2 + (second ? 1 : 0);
        const double start = pair * pairLen + (second ? firstLen : 0.0);

        if (abs == lastAbs) { lastPpq = ppq; return; }

        // a tiny step backwards is the host wobbling, not a new step: stay on the one already played
        if (lastAbs != kNone && abs < lastAbs && lastPpq - ppq < kBackTolerance) { lastPpq = ppq; return; }

        // anything but the very next step is a start or a jump (locate, loop): land cleanly, never mid-step
        const bool jump = lastAbs == kNone || abs < lastAbs || abs - lastAbs > 1;
        lastAbs = abs;
        lastPpq = ppq;
        if (jump && (ppq - start) / std::max (qps, 0.1) > 0.02) return;      // started mid-step: wait for the next one

        for (int p = 0; p < kNumPads; ++p)
        {
            const int len = pattern->length (p);
            const int idx = (int) (((abs % len) + len) % len);
            uiStepIdx[(size_t) p].store (idx);
            const int v = pattern->get (p, idx);
            if (v > 0) trigger (p, (float) v / 127.0f);
        }
    }

    static constexpr double kBackTolerance = 0.03;    // quarter notes (about 15 ms at 120 bpm)

    double sampleRate = 44100.0;
    const AtomicDrumPattern* pattern = nullptr;
    const DrumLibrary* lib = nullptr;
    DrumParams params;
    std::array<Voice, 24> voices;
    std::array<std::atomic<const UserSample*>, kNumPads> user {};
    std::array<std::atomic<float>, kNumPads> pending {};
    std::array<std::atomic<int>, kNumPads> uiStepIdx {};
    std::array<std::atomic<float>, kNumPads> uiFlash {};
    long long lastAbs = kNone;
    double lastPpq = 0.0, busRatio = 1.0;
    int pendingPoll = 0;
};

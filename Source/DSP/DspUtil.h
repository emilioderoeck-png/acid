#pragma once
// Small DSP building blocks. No JUCE dependency.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Wavetables.h"

namespace dsp
{
constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float wrap01 (float x) { return x - std::floor (x); }

// ------------------------------------------------------------------ oscillator waves
// wave: 0 SINE, 1 TRI, 2 SAW, 3 SQR (pulse width pw)

inline float naiveWave (int wave, float p, float pw)
{
    if (wave >= wt::kFirstTable) return wt::bank().read (wave - wt::kFirstTable, p, 0.002f, pw);    // (for drawing: a high-resolution look at the table)

    switch (wave)
    {
        case 0:  return std::sin (kTwoPi * p);
        case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        case 2:  return 2.0f * p - 1.0f;
        default: return p < pw ? 1.0f : -1.0f;
    }
}

// Band-limited step, four samples wide, minus the ideal step: a = distance from the edge in samples (0..2). A blend of the
// integral of a cubic B-spline (kills aliasing, rounds the top) and of a cubic Lagrange interpolator (keeps the top, aliases more):
// 3/4 B-spline, about 2 dB down at 9 kHz. The two-sample version before it let through far more aliasing.
inline float blepTail (float a)
{
    if (a < 1.0f)
        return 0.25f * (0.5f - a * (1.0f - a * (0.25f + a * (1.0f / 3.0f - a * 0.125f))))
             + 0.75f * (0.5f - a * (2.0f / 3.0f - a * a * (1.0f / 3.0f - a * 0.125f)));
    const float u = 2.0f - a;
    return 0.25f * (1.0f / 3.0f - a * (6.0f - a * (5.5f - a * (2.0f - a * 0.25f))) / 6.0f) + 0.75f * u * u * u * u / 24.0f;
}

// correction for a unit upward half-step at phase 0 (add 2x this for a saw's drop, subtract it for a rise)
inline float polyBlep (float t, float dt)
{
    float y = 0.0f;
    if (t < 2.0f * dt)        y -= 2.0f * blepTail (t / dt);
    if (t > 1.0f - 2.0f * dt) y += 2.0f * blepTail ((1.0f - t) / dt);
    return y;
}

// p in [0,1), dt = phase increment per sample
inline float bandlimitedWave (int wave, float p, float dt, float pw)
{
    if (wave >= wt::kFirstTable)                       // the wavetable library (pw bends the phase there)
        return wt::bank().read (wave - wt::kFirstTable, p, dt, pw);

    switch (wave)
    {
        case 0:  return std::sin (kTwoPi * p);
        case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        case 2:  return 2.0f * p - 1.0f - polyBlep (p, dt);
        default:
        {
            float v = p < pw ? 1.0f : -1.0f;
            v += polyBlep (p, dt);
            v -= polyBlep (wrap01 (p - pw + 1.0f), dt);
            return v;
        }
    }
}

// ------------------------------------------------------------------ ADSR
class Adsr
{
public:
    void prepare (double sr) { sampleRate = (float) sr; reset(); recompute(); }
    void reset() { stage = Idle; level = 0.0f; }

    void setParams (float a, float d, float s, float r)
    {
        attack  = std::max (a, 1.0e-4f);
        decay   = std::max (d, 1.0e-3f);
        sustain = std::clamp (s, 0.0f, 1.0f);
        release = std::max (r, 1.0e-3f);
        recompute();
    }

    // Starts from the current level (no click on retrigger). decayOverride > 0 replaces the decay time for this note.
    void gateOn (float decayOverride = -1.0f)
    {
        stage = Attack;
        noteDecay = decayOverride;                                   // kept, so a later setParams() does not undo it
        decayCoef = coefFor (noteDecay > 0.0f ? noteDecay : decay);
    }

    void gateOff()
    {
        if (stage != Idle) stage = Release;
    }

    float next()
    {
        switch (stage)
        {
            case Idle: return 0.0f;
            case Attack:
                level += attackInc;
                if (level >= 1.0f) { level = 1.0f; stage = Decay; }
                break;
            case Decay:
                level += (sustain - level) * decayCoef;
                if (std::fabs (level - sustain) < 1.0e-4f) { level = sustain; stage = Sustain; }
                break;
            case Sustain:
                level += (sustain - level) * 0.01f;   // follows sustain knob smoothly
                break;
            case Release:
                level -= level * releaseCoef;
                if (level < 1.0e-4f) { level = 0.0f; stage = Idle; }
                break;
        }
        return level;
    }

    float getLevel() const { return level; }
    bool  isActive() const { return stage != Idle; }
    bool  isReleasing() const { return stage == Release; }

private:
    enum Stage { Idle, Attack, Decay, Sustain, Release };

    // exponential approach reaching ~1% of the distance after `time` seconds
    float coefFor (float time) const { return 1.0f - std::exp (-4.6f / (std::max (time, 1.0e-3f) * sampleRate)); }

    void recompute()
    {
        attackInc   = 1.0f / (attack * sampleRate);
        decayCoef   = coefFor (noteDecay > 0.0f ? noteDecay : decay);
        releaseCoef = coefFor (release);
    }

    float sampleRate = 44100.0f;
    float noteDecay = -1.0f;
    float attack = 0.001f, decay = 0.3f, sustain = 1.0f, release = 0.02f;
    float attackInc = 0.01f, decayCoef = 0.001f, releaseCoef = 0.001f;
    float level = 0.0f;
    Stage stage = Idle;
};

// ------------------------------------------------------------------ LFO
// shape: 0 SINE, 1 TRI, 2 SAW (ramp down), 3 SQR, 4 S&H. All bipolar.

inline float lfoShapeValue (int shape, float p)
{
    switch (shape)
    {
        case 0:  return std::sin (kTwoPi * p);
        case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        case 2:  return 1.0f - 2.0f * p;
        case 3:  return p < 0.5f ? 1.0f : -1.0f;
        default: return 0.0f;   // S&H has no closed form, handled by the Lfo class
    }
}

class Lfo
{
public:
    void prepare (double sr) { sampleRate = (float) sr; phase = 0.0f; sh = 0.0f; seed = 0x9e3779b9u; }
    void setShape (int s) { shape = s; }
    void setRateHz (float hz) { inc = std::clamp (hz, 0.0f, 200.0f) / sampleRate; }

    float next()
    {
        const float v = shape == 4 ? sh : lfoShapeValue (shape, phase);
        phase += inc;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            sh = (float) (seed & 0xffffu) / 32768.0f - 1.0f;
        }
        return v;
    }

    float getPhase() const { return phase; }

private:
    float sampleRate = 44100.0f, phase = 0.0f, inc = 0.0f, sh = 0.0f;
    int shape = 0;
    uint32_t seed = 0x9e3779b9u;
};

// ------------------------------------------------------------------ distortion
// type: 0 OFF, 1 SOFT, 2 HARD, 3 FOLD, 4 TUBE, 5 CRUSH

// memoryless transfer function (CRUSH shows only its bit-reduction staircase here)
inline float distortStatic (int type, float x, float drive)
{
    drive = std::clamp (drive, 0.0f, 1.0f);
    switch (type)
    {
        case 1:  { const float g = 1.0f + drive * 12.0f; return std::tanh (x * g) / std::tanh (g); }
        case 2:  { const float g = 1.0f + drive * 10.0f; return std::clamp (x * g, -1.0f, 1.0f) * 0.8f; }
        case 3:  { const float g = 1.0f + drive * 7.0f;  return std::sin (x * g * 1.4f); }
        case 4:  { const float g = 1.0f + drive * 8.0f, b = 0.25f * drive;
                   return (std::tanh (x * g + b) - std::tanh (b)) / (std::tanh (g) + 0.05f); }
        case 5:  { const float levels = std::exp2 (11.0f - drive * 9.5f);
                   return std::round (std::clamp (x, -1.0f, 1.0f) * levels) / levels; }
        default: return x;
    }
}

class Distortion
{
public:
    void reset() { hold = 0.0f; counter = 0.0f; dcX = dcY = 0.0f; lastIn = lastDry = 0.0f; }
    void setDcCoef (float c) { dcCoef = c; }          // closer to 1 when called at twice the sample rate
    void setSmoothClip (bool b) { smoothClip = b; }   // HARD: average the clipper between samples (the synth voice, for less aliasing)

    float process (int type, float x, float drive, float mix)
    {
        if (type == 0 || mix <= 0.0f) return x;

        float y;
        if (type == 5)
        {
            const float rateDiv = 1.0f + std::clamp (drive, 0.0f, 1.0f) * 30.0f;
            counter += 1.0f;
            if (counter >= rateDiv) { counter -= rateDiv; hold = distortStatic (5, x, drive); }
            y = hold;
        }
        else if (type == 2 && smoothClip)
        {
            // antiderivative antialiasing: the mean of the clipper over the straight line from the last sample to this one.
            // The dry part gets the same half-sample average, so MIX does not comb.
            const float g = 1.0f + std::clamp (drive, 0.0f, 1.0f) * 10.0f, in = x * g;
            const auto area = [] (float v) { return std::fabs (v) <= 1.0f ? 0.5f * v * v : std::fabs (v) - 0.5f; };
            const float step = in - lastIn;
            y = 0.8f * (std::fabs (step) > 1.0e-3f ? (area (in) - area (lastIn)) / step : std::clamp (0.5f * (in + lastIn), -1.0f, 1.0f));
            x = 0.5f * (x + lastDry);
            lastDry = in / g;
            lastIn = in;
        }
        else
        {
            y = distortStatic (type, x, drive);
        }

        // DC blocker (the asymmetric TUBE curve in particular creates an offset)
        const float out = y - dcX + dcCoef * dcY;
        dcX = y;
        dcY = out;

        return x + (out - x) * std::min (mix, 1.0f);
    }

private:
    float hold = 0.0f, counter = 0.0f, dcX = 0.0f, dcY = 0.0f, dcCoef = 0.9995f;
    float lastIn = 0.0f, lastDry = 0.0f;
    bool smoothClip = false;
};

inline float softClip (float y)
{
    const float a = std::fabs (y);
    if (a <= 0.8f) return y;
    return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), y);
}

// ------------------------------------------------------------------ stereo ping-pong delay
class PingPongDelay
{
public:
    void prepare (double sr, double maxSeconds = 4.0)
    {
        sampleRate = (float) sr;
        size = (int) (maxSeconds * sr) + 4;
        bufL.assign ((size_t) size, 0.0f);
        bufR.assign ((size_t) size, 0.0f);
        pos = 0;
        lpL = lpR = 0.0f;
        cur = target = 0.25f * sampleRate;
    }

    void reset()
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        lpL = lpR = 0.0f;
    }

    // jump to the requested delay time instead of gliding there (used when a whole new sound is loaded)
    void snap() { cur = target; }

    // delaySamples: time of one echo; toneHz: low-pass in the feedback path
    void setParams (float delaySamples, float feedback, float toneHz, float mixAmount)
    {
        target = std::clamp (delaySamples, 4.0f, (float) (size - 4));
        fb     = std::clamp (feedback, 0.0f, 0.97f);
        mix    = std::clamp (mixAmount, 0.0f, 1.0f);
        lpCoef = 1.0f - std::exp (-kTwoPi * std::clamp (toneHz, 100.0f, 18000.0f) / sampleRate);
    }

    void process (float& l, float& r)
    {
        if (size == 0) return;
        cur += (target - cur) * 0.0004f;          // glides when the tempo changes

        const float yl = readLine (bufL, cur);
        const float yr = readLine (bufR, cur);

        lpR += lpCoef * (yr - lpR);               // feedback from R crosses back to L
        lpL += lpCoef * (yl - lpL);

        // last resort: never keep a non-finite value going round the loop
        if (! std::isfinite (lpL + lpR + yl + yr)) { reset(); if (! std::isfinite (cur)) cur = target; if (! std::isfinite (l + r)) l = r = 0.0f; return; }

        const float in = 0.5f * (l + r);
        bufL[(size_t) pos] = in + fb * lpR;       // input only enters the left line
        bufR[(size_t) pos] = lpL;                 // left echo feeds the right line: ping-pong
        if (++pos >= size) pos = 0;

        l += mix * yl;
        r += mix * yr;
    }

private:
    float readLine (const std::vector<float>& b, float delay) const
    {
        float rp = (float) pos - delay;
        while (rp < 0.0f) rp += (float) size;
        if (rp >= (float) size) rp = 0.0f;        // a hair below zero plus the length can round up to the length
        const int i0 = (int) rp;
        const int i1 = (i0 + 1) % size;
        const float f = rp - (float) i0;
        return b[(size_t) i0] * (1.0f - f) + b[(size_t) i1] * f;
    }

    std::vector<float> bufL, bufR;
    int size = 0, pos = 0;
    float sampleRate = 44100.0f, cur = 11025.0f, target = 11025.0f;
    float fb = 0.4f, mix = 0.0f, lpCoef = 0.5f, lpL = 0.0f, lpR = 0.0f;
};

} // namespace dsp

#pragma once
// Monophonic 303-style voice: PolyBLEP saw/square -> nonlinear 3-pole-tap ladder filter
// -> drive -> amp. No JUCE dependency, so it can be unit-tested anywhere.

#include <algorithm>
#include <cmath>

class AcidVoice
{
public:
    struct Params
    {
        bool  square    = false;
        float tuning    = 0.0f;    // semitones
        float cutoff    = 800.0f;  // Hz
        float resonance = 0.5f;    // 0..1
        float envMod    = 0.5f;    // 0..1
        float decay     = 0.3f;    // seconds
        float accentAmt = 0.6f;    // 0..1
        float glideMs   = 60.0f;   // milliseconds
        float drive     = 0.3f;    // 0..1
        float volume    = 0.7f;    // 0..1
    };

    void prepare (double sr)
    {
        sampleRate    = sr;
        const float s = (float) sr;
        smoothCoef    = 1.0f - std::exp (-1.0f / (0.005f * s));
        ampAttackInc  = 1.0f / (0.003f * s);
        ampReleaseDec = 1.0f / (0.015f * s);
        filtAttackInc = 1.0f / (0.002f * s);
        reset();
    }

    void reset()
    {
        phase = 0.0f;
        pitch = targetPitch = 48.0f;
        ampEnv = 0.0f;
        filtEnv = 0.0f;
        filtAttacking = false;
        gate = false;
        for (auto& s : stage) s = 0.0f;
        accentCur = accentTarget = 0.0f;
        initialised = false;
    }

    void setParams (const Params& p)
    {
        params  = p;
        cutoffT = std::log2 (std::max (p.cutoff, 20.0f));
        resT    = p.resonance;
        envModT = p.envMod;
        driveT  = p.drive;
        volT    = p.volume;
        tuneT   = p.tuning;

        const float tau = std::max (p.glideMs, 1.0f) * 0.001f / 3.0f;
        glideCoef = 1.0f - std::exp (-1.0f / (tau * (float) sampleRate));

        if (! initialised)
        {
            cutoffC = cutoffT; resC = resT; envModC = envModT;
            driveC = driveT;   volC = volT; tuneC = tuneT;
            initialised = true;
        }
    }

    // legato == true: glide to the new pitch without retriggering the envelopes (303 "slide").
    void noteOn (int note, bool accent, bool legato)
    {
        targetPitch  = (float) note;
        accentTarget = accent ? 1.0f : 0.0f;

        if (legato && ampEnv > 0.001f)
        {
            gate = true;
            return;
        }

        pitch         = targetPitch;
        gate          = true;
        filtAttacking = true;

        // Accented notes get a short, fixed-ish filter sweep like the real thing.
        const float dec = accent ? std::min (params.decay, 0.2f) : params.decay;
        filtDecayCoef   = std::exp (-1.0f / ((std::max (dec, 0.01f) / 3.0f) * (float) sampleRate));
    }

    void noteOff() { gate = false; }

    bool isSounding() const { return gate || ampEnv > 0.0f; }

    float getNextSample()
    {
        // parameter smoothing (always runs so values never jump when a note starts)
        cutoffC += (cutoffT - cutoffC) * smoothCoef;
        resC    += (resT    - resC)    * smoothCoef;
        envModC += (envModT - envModC) * smoothCoef;
        driveC  += (driveT  - driveC)  * smoothCoef;
        volC    += (volT    - volC)    * smoothCoef;
        tuneC   += (tuneT   - tuneC)   * smoothCoef;

        if (! gate && ampEnv <= 0.0f)
        {
            for (auto& s : stage) s = 0.0f;
            return 0.0f;
        }

        pitch     += (targetPitch  - pitch)     * glideCoef;
        accentCur += (accentTarget - accentCur) * smoothCoef;

        const float hz = 440.0f * std::exp2 ((pitch + tuneC - 69.0f) / 12.0f);
        const float dt = std::min (hz / (float) sampleRate, 0.45f);

        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;

        float osc;
        if (params.square)
        {
            osc  = phase < 0.5f ? 1.0f : -1.0f;
            osc += polyBlep (phase, dt);
            osc -= polyBlep (std::fmod (phase + 0.5f, 1.0f), dt);
        }
        else
        {
            osc = 2.0f * phase - 1.0f - polyBlep (phase, dt);
        }

        // envelopes
        if (gate) ampEnv = std::min (1.0f, ampEnv + ampAttackInc);
        else      ampEnv = std::max (0.0f, ampEnv - ampReleaseDec);

        if (filtAttacking)
        {
            filtEnv += filtAttackInc;
            if (filtEnv >= 1.0f) { filtEnv = 1.0f; filtAttacking = false; }
        }
        else
        {
            filtEnv *= filtDecayCoef;
        }

        const float acc      = accentCur * params.accentAmt;
        const float octaves  = envModC * filtEnv * (5.0f + 2.0f * acc);
        const float fc       = std::exp2 (cutoffC + octaves) * (1.0f + 0.5f * acc);

        float y = ladder (osc, fc, resC);
        y *= 1.0f + resC * 1.5f;   // partial makeup for the passband loss resonance causes

        const float d = 1.0f + driveC * 12.0f;
        y = std::tanh (y * d) / std::tanh (d);

        return y * ampEnv * (1.0f + 0.7f * acc) * volC * 0.55f;
    }

private:
    static float polyBlep (float t, float dt)
    {
        if (t < dt)         { t /= dt;                return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt)  { t = (t - 1.0f) / dt;    return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    // 4 cascaded one-pole stages with tanh nonlinearity and resonance feedback.
    // Output is tapped after stage 3 (18 dB/oct), closer to the 303's diode ladder than a 24 dB tap.
    float ladder (float in, float fc, float res)
    {
        fc = std::clamp (fc, 20.0f, 0.45f * (float) sampleRate);
        const float g = 1.0f - std::exp (-6.2831853f * fc / (float) sampleRate);
        const float k = res * 3.9f;

        const float u = std::tanh (in - k * stage[3]);
        stage[0] += g * (u - std::tanh (stage[0]));
        stage[1] += g * (std::tanh (stage[0]) - std::tanh (stage[1]));
        stage[2] += g * (std::tanh (stage[1]) - std::tanh (stage[2]));
        stage[3] += g * (std::tanh (stage[2]) - std::tanh (stage[3]));
        return stage[2];
    }

    Params params;
    double sampleRate = 44100.0;

    float phase = 0.0f, pitch = 48.0f, targetPitch = 48.0f, glideCoef = 0.01f;
    float ampEnv = 0.0f, filtEnv = 0.0f, filtDecayCoef = 0.999f;
    float ampAttackInc = 0.01f, ampReleaseDec = 0.01f, filtAttackInc = 0.01f;
    float accentCur = 0.0f, accentTarget = 0.0f;
    float smoothCoef = 0.01f;
    bool  gate = false, filtAttacking = false, initialised = false;

    float cutoffC = 10.0f, cutoffT = 10.0f, resC = 0.0f, resT = 0.0f, envModC = 0.0f, envModT = 0.0f;
    float driveC = 0.0f, driveT = 0.0f, volC = 0.0f, volT = 0.0f, tuneC = 0.0f, tuneT = 0.0f;
    float stage[4] { 0, 0, 0, 0 };
};

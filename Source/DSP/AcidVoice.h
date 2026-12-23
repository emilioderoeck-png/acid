#pragma once
// Monophonic stereo voice: 3 oscillators (each with its own waveform), FM, detune, unison,
// 3-mode nonlinear ladder filter, ADSR amp + filter envelopes, pitch envelope, accent, slide,
// and a distortion stage. No JUCE dependency, so it can be unit-tested anywhere.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "DspUtil.h"
#include "Filters.h"
#include "Oversample.h"
#include "SynthParams.h"

// per-sample modulation coming from the LFOs / sequencer
struct VoiceMods
{
    float cutoffOct = 0.0f;   // octaves added to the cutoff
    float pitchSemi = 0.0f;
    float reso      = 0.0f;
    float ampGain   = 1.0f;
    float pw        = 0.0f;
    float fm        = 0.0f;
    float drive     = 0.0f;
};

class AcidVoice
{
public:
    static constexpr int kMaxUnison = 7;
    static constexpr int kLatency = 3 * dsp::kOsDelay;        // filter, filter 2 and distortion: one oversampling stage each

    // each voice has its own random numbers (noise, start phases, drift); call before prepare()
    void setSeed (uint32_t s) { seed = s != 0 ? s : 1u; }

    // what the sampler plays: a library sound or the user's file (null = nothing)
    struct SampleSource { const float* l = nullptr; const float* r = nullptr; int len = 0; double sampleRate = 44100.0; };
    void setSampleSource (const SampleSource& s) { src = s; }

    void prepare (double sr)
    {
        sampleRate = (float) sr;
        invSr = 1.0f / sampleRate;
        smoothCoef = 1.0f - std::exp (-1.0f / (0.005f * sampleRate));
        (void) dsp::halfbandTaps();           // built on first use: not on the audio thread
        aenv.prepare (sr);
        fenv.prepare (sr);
        filter1.useSynthModels (true, 2);
        filter2.useSynthModels (true, 2);
        distL.setSmoothClip (true);
        distR.setSmoothClip (true);
        reset();
    }

    void reset()
    {
        for (auto& row : phase) row.fill (0.0f);
        pitch = targetPitch = 48.0f;
        accentCur = accentTarget = 0.0f;
        velOff = 0.0f;
        velCur = 1.0f;
        gate = false;
        penvLevel = 0.0f;
        aenv.reset();
        fenv.reset();
        filter1.prepare (sampleRate);
        filter2.prepare (sampleRate);
        filtersClean = true;
        distL.reset();
        distR.reset();
        initialised = false;
        stage1.reset(); stage2.reset(); stageDist.reset();
        for (auto* d : { &dryL, &dryR, &parL, &parR }) d->reset();
        smpActive = false; smpPos = 0.0;
        rng = seed;
        drng = seed ^ 0x6c8e9cf5u;
        for (auto& d : drift) d = 0.5f * nextDrift();
        driftRatio.fill (1.0f);
        driftCount = 0;
        for (auto& row : lastInc) row.fill (0.0f);
        idleSamples = 0;
        store = 0.0f;
        cutVar = cutVarTarget = 0.0f;
        envVar = 1.0f;
        freshPhases = true;
    }

    // a voice that is not being rendered still ages: its oscillators keep turning and its accent store keeps draining
    void tickIdle() { if (idleSamples < 0x3fffffff) ++idleSamples; }

    void setParams (const VoiceParams& p)
    {
        params = p;

        for (int k = 0; k < 3; ++k)
        {
            sLevel[k].set (p.osc[k].level);
            oscRatio[k] = std::exp2 ((float) (p.osc[k].oct * 12 + p.osc[k].semi) / 12.0f + p.osc[k].fine / 1200.0f);
        }
        sNoise.set (p.noise);
        sSmp.set (p.sample.level);
        sCutoff.set (std::log2 (std::max (p.cutoff, 20.0f)));
        sCutoff2.set (std::log2 (std::max (p.cutoff2, 20.0f)));
        sReso2.set (p.reso2);
        sMix2.set (p.mix2);
        sEnvAmt2.set (p.envAmt2);
        sReso.set (p.reso);
        sEnvAmt.set (p.envAmt);
        sVolume.set (p.volume);
        sDrive.set (p.distDrive);
        sMix.set (p.distMix);
        sFm21.set (p.fm21);
        sFm32.set (p.fm32);
        sTune.set (p.tuning);

        // unison layout: detune and pan spread symmetrically around the centre
        nUni = std::clamp (p.unison, 1, kMaxUnison);
        const float cents = p.uniDetune * 50.0f;
        const float norm  = 1.0f / std::sqrt ((float) nUni);
        for (int j = 0; j < nUni; ++j)
        {
            const float pos = nUni > 1 ? ((float) j - 0.5f * (float) (nUni - 1)) / (0.5f * (float) (nUni - 1)) : 0.0f;
            uniRatio[(size_t) j] = std::exp2 (pos * cents / 1200.0f);
            const float angle = (pos * p.uniSpread + 1.0f) * dsp::kPi * 0.25f;
            gainL[(size_t) j] = std::cos (angle) * 1.41421356f * norm;
            gainR[(size_t) j] = std::sin (angle) * 1.41421356f * norm;
        }

        aenv.setParams (p.aenv.a, p.aenv.d, p.aenv.s, p.aenv.r);
        fenv.setParams (p.fenv.a, p.fenv.d, p.fenv.s, p.fenv.r);

        const float tau = std::max (p.glideMs, 1.0f) * 0.001f / 3.0f;
        glideCoef = 1.0f - std::exp (-1.0f * invSr / tau);
        analog     = std::clamp (p.analog, 0.0f, 1.0f);
        driftCents = 12.0f * std::pow (analog, 1.29f);                      // about 2 cents at 25%, 12 at full
        chargeCoef = 1.0f - std::exp (-invSr / (0.02f + 0.085f * std::clamp (p.reso, 0.0f, 1.0f)));    // more resonance: slower, rounder charge
        leakCoef   = 1.0f - std::exp (-invSr / kStoreLeak);
        penvCoef  = 1.0f - std::exp (-4.6f * invSr / std::max (p.pitchEnvTime, 0.005f));

        if (! initialised)
        {
            for (auto& s : sLevel) s.snap();
            sNoise.snap(); sSmp.snap(); sCutoff.snap(); sReso.snap(); sEnvAmt.snap(); sVolume.snap();
            sDrive.snap(); sMix.snap(); sFm21.snap(); sFm32.snap(); sTune.snap();
            sCutoff2.snap(); sReso2.snap(); sMix2.snap(); sEnvAmt2.snap();
            initialised = true;
        }
    }

    // legato == true while a note is held: glide to the new pitch without retriggering (303 "slide")
    // velocity: how hard the key was hit, as (velocity - 100) / 100; 0 leaves level and envelope alone (the sequencer)
    void noteOn (int note, bool accent, bool legato, float velocity = 0.0f)
    {
        velOff = velocity;
        targetPitch  = (float) note;
        accentTarget = accent ? 1.0f : 0.0f;

        if (legato && gate && aenv.isActive())
            return;

        const bool silent = ! aenv.isActive() || aenv.getLevel() < 0.002f;
        pitch = targetPitch;
        catchUp();
        if (silent) accentCur = accentTarget;                                // nothing is sounding: no ramp needed
        if (silent) velCur = 1.0f + params.velo * velOff;
        if (analog > 0.0f)
        {
            if (freshPhases) randomisePhases();                             // from then on they run free
            cutVarTarget = 0.24f * analog * nextDrift();                    // a little different every note: cutoff ...
            envVar = 1.0f + 0.2f * analog * nextDrift();                    // ... and envelope time
            if (silent) cutVar = cutVarTarget;
        }
        else
        {
            if (silent) resetPhases();
            cutVar = cutVarTarget = 0.0f;
            envVar = 1.0f;
        }
        freshPhases = false;

        gate = true;
        smpPos = (double) params.sample.start * (double) std::max (src.len - 1, 0);     // the sampler restarts with every new note, not on a slide
        smpActive = true;
        aenv.gateOn();
        const float decay = params.fenv.d * envVar;
        fenv.gateOn (accent && params.accentAmt > 0.0f ? std::min (decay, 0.2f) : decay);   // accent = snappier filter sweep
        penvLevel = 1.0f;
    }

    void noteOff()
    {
        gate = false;
        aenv.gateOff();
        fenv.gateOff();
    }

    // let every smoothed control jump to its target (a voice that has been idle is not advanced, so it must catch up before a note)
    void snapSmoothers()
    {
        for (auto& s : sLevel) s.snap();
        sNoise.snap(); sSmp.snap(); sCutoff.snap(); sReso.snap(); sEnvAmt.snap(); sVolume.snap();
        sDrive.snap(); sMix.snap(); sFm21.snap(); sFm32.snap(); sTune.snap();
        sCutoff2.snap(); sReso2.snap(); sMix2.snap(); sEnvAmt2.snap();
        velCur = 1.0f + params.velo * velOff;
    }

    float getPitch() const { return pitch; }
    bool  isSounding() const { return gate || aenv.isActive(); }
    float getAmpLevel() const { return aenv.getLevel(); }
    float getFilterLevel() const { return fenv.getLevel(); }

    void getNextSample (const VoiceMods& m, float& outL, float& outR)
    {
        const float sc = smoothCoef;
        float lev[3] = { sLevel[0].next (sc), sLevel[1].next (sc), sLevel[2].next (sc) };
        const float noiseC  = sNoise.next (sc);
        const float smpC    = sSmp.next (sc);
        const float cutoffC = sCutoff.next (sc);
        const float resC    = sReso.next (sc);
        const float envAmtC = sEnvAmt.next (sc);
        const float volC    = sVolume.next (sc);
        const float driveC  = sDrive.next (sc);
        const float mixC    = sMix.next (sc);
        const float fm21C   = sFm21.next (sc);
        const float fm32C   = sFm32.next (sc);
        const float tuneC   = sTune.next (sc);
        const float cutoff2C = sCutoff2.next (sc);
        const float reso2C  = sReso2.next (sc);
        const float mix2C   = sMix2.next (sc);
        const float envAmt2C = sEnvAmt2.next (sc);

        if (! gate && ! aenv.isActive())
        {
            if (! filtersClean)
            {
                filter1.reset(); filter2.reset();
                stage1.reset(); stage2.reset(); stageDist.reset();
                for (auto* d : { &dryL, &dryR, &parL, &parR }) d->reset();
                filtersClean = true;
            }
            tickIdle();
            distL.reset(); distR.reset();
            outL = outR = 0.0f;
            return;
        }

        filtersClean = false;
        pitch     += (targetPitch  - pitch)     * glideCoef;
        accentCur += (accentTarget - accentCur) * sc;
        penvLevel -= penvLevel * penvCoef;
        velCur    += (1.0f + params.velo * velOff - velCur) * sc;           // VELO: scales level and envelope depth

        const float ae  = aenv.next();
        const float fe  = fenv.next();
        const float acc = accentCur * params.accentAmt;

        // ---- the accent capacitor: the filter envelope of accented notes charges it, and it leaks away over a few hundred ms
        const float push = accentTarget * fe;
        if (push > store) store += (push - store) * chargeCoef;
        store -= store * leakCoef;

        // ---- analog drift: a slow random walk per oscillator
        if (driftCount-- <= 0)
        {
            driftCount = kDriftBlock - 1;
            walkDrift (kDriftBlock);
        }
        cutVar += (cutVarTarget - cutVar) * sc;

        // ---- oscillators
        const float semis  = pitch + tuneC + params.pitchEnvAmt * penvLevel + m.pitchSemi;
        const float baseHz = 440.0f * std::exp2 ((semis - 69.0f) / 12.0f);

        const float fmScale = (1.0f - params.fmEnv + params.fmEnv * fe) * kFmIndex;
        const float fm21 = std::clamp (fm21C + m.fm, 0.0f, 1.0f) * fmScale;
        const float fm32 = std::clamp (fm32C + m.fm, 0.0f, 1.0f) * fmScale;

        float pw[3];
        for (int k = 0; k < 3; ++k) pw[k] = std::clamp (params.osc[k].pw + m.pw, 0.05f, 0.95f);

        const float levNorm = 1.0f / std::max (1.0f, 0.75f * (lev[0] + lev[1] + lev[2]));
        const bool use1 = lev[0] > 1.0e-4f;
        const bool use2 = lev[1] > 1.0e-4f || (use1 && fm21 > 1.0e-4f);
        const bool use3 = lev[2] > 1.0e-4f || (use2 && fm32 > 1.0e-4f);

        float sumL = 0.0f, sumR = 0.0f;
        for (int j = 0; j < nUni; ++j)
        {
            float inc[3];
            for (int k = 0; k < 3; ++k)
            {
                inc[k] = std::min (baseHz * oscRatio[k] * uniRatio[(size_t) j] * driftRatio[(size_t) k] * invSr, 0.45f);
                lastInc[(size_t) k][(size_t) j] = inc[k];
                float& ph = phase[(size_t) k][(size_t) j];
                ph += inc[k];
                if (ph >= 1.0f) ph -= 1.0f;
            }

            float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
            if (use3) s3 = dsp::bandlimitedWave (params.osc[2].wave, phase[2][(size_t) j], inc[2], pw[2]);
            if (use2) s2 = dsp::bandlimitedWave (params.osc[1].wave, dsp::wrap01 (phase[1][(size_t) j] + fm32 * s3), inc[1], pw[1]);
            if (use1) s1 = dsp::bandlimitedWave (params.osc[0].wave, dsp::wrap01 (phase[0][(size_t) j] + fm21 * s2), inc[0], pw[0]);

            const float mix = (s1 * lev[0] + s2 * lev[1] + s3 * lev[2]) * levNorm;
            sumL += mix * gainL[(size_t) j];
            sumR += mix * gainR[(size_t) j];
        }

        if (noiseC > 1.0e-4f)
        {
            const float nz = nextNoise() * noiseC * 0.6f;
            sumL += nz;
            sumR += nz;
        }

        // ---- sampler: plays at the pitch of the note (glide and pitch envelope included) relative to its root note
        if (smpC > 1.0e-4f && smpActive && src.l != nullptr && src.len > 1)
        {
            const double rel = (double) (semis - (float) params.sample.root + (float) params.sample.semi) + (double) params.sample.fine / 100.0;
            smpPos += std::exp2 (rel / 12.0) * src.sampleRate / (double) sampleRate;
            const int last = src.len - 1;
            if (smpPos >= (double) last)
            {
                if (params.sample.loop)
                {
                    const double startPos = (double) params.sample.start * (double) last, span = std::max (1.0, (double) last - startPos);
                    smpPos = startPos + std::fmod (smpPos - (double) last, span);
                }
                else
                {
                    smpActive = false;
                }
            }
            if (smpActive)
            {
                const int i0 = std::clamp ((int) smpPos, 0, last - 1);
                const float f = (float) (smpPos - (double) i0);
                const float sl = src.l[i0] + (src.l[i0 + 1] - src.l[i0]) * f;
                const float sr = src.r[i0] + (src.r[i0 + 1] - src.r[i0]) * f;
                sumL += sl * smpC * 0.8f;
                sumR += sr * smpC * 0.8f;
            }
        }

        // ---- filter (the nonlinear types run at twice the rate; every path is delayed alike, so nothing combs)
        const float res = std::clamp (resC + m.reso, 0.0f, 1.0f);
        float cutLog2 = cutoffC + m.cutoffOct + cutVar + envAmtC * velCur * fe * (5.0f + acc)
                      + params.accentAmt * store * kStoreOct * (0.7f + 0.6f * res)
                      + params.keyTrack * (pitch + tuneC - 60.0f) * (1.0f / 12.0f);
        float fc = std::exp2 (cutLog2) * (1.0f + 0.2f * acc);
        fc = std::clamp (fc, 20.0f, 0.45f * sampleRate);

        float yL = sumL, yR = sumR;
        const int type1 = params.filterType;
        stage1.process (yL, yR, dsp::filterIsNonlinear (type1), [&] (float& l, float& r) { filter1.process (l, r, type1, fc, res); });

        // ---- filter 2: serial (fed by filter 1) or parallel (fed by the oscillators), blended in by MIX
        const float thruL = dryL.process (yL), thruR = dryR.process (yR);            // filter 1, in step with filter 2's output
        const float oscL = parL.process (sumL), oscR = parR.process (sumR);          // the oscillators, in step with filter 1's output
        float wL = params.filter2Parallel ? oscL : yL;
        float wR = params.filter2Parallel ? oscR : yR;
        yL = thruL; yR = thruR;
        if (mix2C > 0.001f)
        {
            const float cut2 = cutoff2C + m.cutoffOct + cutVar + envAmt2C * velCur * fe * 5.0f
                             + params.keyTrack * (pitch + tuneC - 60.0f) * (1.0f / 12.0f);
            const float fc2 = std::clamp (std::exp2 (cut2), 20.0f, 0.45f * sampleRate);
            const int type2 = params.filter2Type;
            stage2.process (wL, wR, dsp::filterIsNonlinear (type2), [&] (float& l, float& r) { filter2.process (l, r, type2, fc2, reso2C); });
            yL += (wL - yL) * mix2C;
            yR += (wR - yR) * mix2C;
        }

        // ---- amp + distortion (an accent also punches the level, following the filter envelope)
        const float a = ae * (1.0f + acc * (0.7f + 0.35f * fe)) * m.ampGain * velCur;
        yL *= a;
        yR *= a;

        const float dr = std::clamp (driveC + m.drive, 0.0f, 1.0f);
        const int dist = params.distType;
        const bool overDist = dist >= 1 && dist <= 4;                                  // not CRUSH: its aliasing is the point
        const float dc = overDist ? 0.99975f : 0.9995f;
        distL.setDcCoef (dc); distR.setDcCoef (dc);
        stageDist.process (yL, yR, overDist, [&] (float& l, float& r) { l = distL.process (dist, l, dr, mixC); r = distR.process (dist, r, dr, mixC); });

        const float out = volC * 0.55f;
        outL = yL * out;
        outR = yR * out;

        // last resort: something in the voice has become non-finite. Start it again rather than stay silent or loud.
        if (! std::isfinite (outL + outR)) { reset(); outL = outR = 0.0f; }
    }

private:
    static constexpr float kFmIndex = 1.3f;   // phase-modulation depth in cycles at 100 %
    static constexpr float kStoreLeak = 0.4f;    // seconds: how fast the accent capacitor drains
    static constexpr float kStoreOct  = 3.5f;    // octaves of cutoff for a full capacitor at 100% accent
    static constexpr int   kDriftBlock = 32;     // samples between steps of the drift walk

    // random numbers for drift and note variation, apart from the noise oscillator's (-1..1)
    float nextDrift()
    {
        drng ^= drng << 13; drng ^= drng >> 17; drng ^= drng << 5;
        return (float) (drng & 0xffffffu) / 8388608.0f - 1.0f;
    }

    // advance the random walk by n samples (mean-reverting, time constant 1.5 s, never past +-1)
    void walkDrift (int n)
    {
        const float keep = std::exp (-(float) n * invSr / 1.5f);
        const float kick = 0.87f * std::sqrt (1.0f - keep * keep);      // uniform noise, so the spread settles around 0.5
        for (int k = 0; k < 3; ++k)
        {
            drift[k] = std::clamp (drift[k] * keep + kick * nextDrift(), -1.0f, 1.0f);
            driftRatio[(size_t) k] = analog > 0.0f ? std::exp2 (drift[k] * driftCents / 1200.0f) : 1.0f;
        }
    }

    // apply the time this voice spent without being rendered
    void catchUp()
    {
        if (idleSamples <= 0) return;
        store *= std::exp (-(float) idleSamples * invSr / kStoreLeak);
        if (analog > 0.0f)
        {
            walkDrift (idleSamples);
            for (int k = 0; k < 3; ++k)
                for (int j = 0; j < kMaxUnison; ++j)
                {
                    const double ph = (double) phase[(size_t) k][(size_t) j] + (double) lastInc[(size_t) k][(size_t) j] * (double) idleSamples;
                    phase[(size_t) k][(size_t) j] = (float) (ph - std::floor (ph));
                    if (phase[(size_t) k][(size_t) j] >= 1.0f) phase[(size_t) k][(size_t) j] = 0.0f;
                }
        }
        idleSamples = 0;
    }

    void randomisePhases()
    {
        for (auto& row : phase)
            for (int j = 0; j < kMaxUnison; ++j) row[(size_t) j] = 0.5f * (nextDrift() + 1.0f);
    }

    struct Smooth
    {
        float cur = 0.0f, tgt = 0.0f;
        void set (float v) { tgt = v; }
        void snap() { cur = tgt; }
        float next (float c) { cur += (tgt - cur) * c; return cur; }
    };

    float nextNoise()
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng & 0xffffffu) / 8388608.0f - 1.0f;
    }

    void resetPhases()
    {
        for (auto& row : phase)
            for (int j = 0; j < kMaxUnison; ++j)
            {
                nextNoise();
                // unison voices start at random phases so the stack does not add up to a click
                row[(size_t) j] = nUni > 1 ? 0.5f * (nextNoise() + 1.0f) : 0.0f;
            }
    }

    VoiceParams params;
    float sampleRate = 44100.0f, invSr = 1.0f / 44100.0f, smoothCoef = 0.01f;

    std::array<std::array<float, kMaxUnison>, 3> phase {};
    std::array<float, kMaxUnison> uniRatio { 1, 1, 1, 1, 1, 1, 1 }, gainL { 1, 1, 1, 1, 1, 1, 1 }, gainR { 1, 1, 1, 1, 1, 1, 1 };
    float oscRatio[3] = { 1.0f, 1.0f, 1.0f };
    int   nUni = 1;

    Smooth sLevel[3], sNoise, sSmp, sCutoff, sReso, sEnvAmt, sVolume, sDrive, sMix, sFm21, sFm32, sTune, sCutoff2, sReso2, sMix2, sEnvAmt2;

    dsp::Adsr aenv, fenv;
    dsp::FilterUnit filter1, filter2;
    bool filtersClean = true;
    dsp::Distortion distL, distR;

    float pitch = 48.0f, targetPitch = 48.0f, glideCoef = 0.01f;
    float accentCur = 0.0f, accentTarget = 0.0f;
    float penvLevel = 0.0f, penvCoef = 0.01f;
    float velOff = 0.0f, velCur = 1.0f;
    bool  gate = false, initialised = false;
    SampleSource src;
    double smpPos = 0.0;
    bool smpActive = false;
    uint32_t rng = 0x1234567u, seed = 0x1234567u, drng = 1u;

    dsp::OsStage stage1, stage2, stageDist;
    dsp::OsDelay dryL, dryR, parL, parR;

    float analog = 0.0f, driftCents = 0.0f;
    float drift[3] = { 0.0f, 0.0f, 0.0f };
    std::array<float, 3> driftRatio { 1.0f, 1.0f, 1.0f };
    std::array<std::array<float, kMaxUnison>, 3> lastInc {};
    int   driftCount = 0, idleSamples = 0;
    bool  freshPhases = true;
    float cutVar = 0.0f, cutVarTarget = 0.0f, envVar = 1.0f;
    float store = 0.0f, chargeCoef = 0.001f, leakCoef = 0.0001f;
};

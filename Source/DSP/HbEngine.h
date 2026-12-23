#pragma once
// HEARTBREAK's engine: the drum machine (8 pads, per-lane sequencer, MIDI keys) feeding a bus with two filters,
// two LFOs, distortion, a ping-pong delay and the 4-slot effects rack. No JUCE dependency.
//
// Call order per audio block:  beginBlock()  ->  noteOn/noteOff between samples  ->  renderSample() per sample.

#include <algorithm>
#include <array>
#include <cmath>
#include "CommonParams.h"
#include "DspUtil.h"
#include "Drums.h"
#include "Filters.h"
#include "Fx.h"
#include "HostClock.h"
#include "MacroMatrix.h"
#include "Morph.h"
#include "ParamSpec.h"

struct HbParams
{
    DrumParams drums;
    int   filterType = 0;
    float cutoff = 1800.0f, reso = 0.3f, mix = 0.0f;
    int   filter2Type = 3;
    float cutoff2 = 200.0f, reso2 = 0.2f, mix2 = 0.0f;
    bool  filter2Parallel = false;
    LfoParams lfo[2];
    int   distType = 0;
    float distDrive = 0.3f, distMix = 1.0f;
    DelayParams delay;
    FxSlotParams fx[kNumFxSlots];
};

inline HbParams makeHbParams (const float* v)
{
    HbParams s;
    auto I = [&] (int idx) { return (int) std::lround (v[idx]); };

    auto& d = s.drums;
    d.on = v[DR_ON] > 0.5f;  d.freeRun = v[DR_FREE] > 0.5f;
    d.rate = I (DR_RATE);  d.swing = v[DR_SWING];  d.level = v[DR_LEVEL];
    for (int k = 0; k < kNumPads; ++k)
    {
        const int b = PAD1_SMP + k * kPadStride;
        d.pad[k] = { I (b), v[b + 1], v[b + 2], v[b + 3], v[b + 4], v[b + 5], v[b + 6], I (b + 7), v[b + 8] > 0.5f };
    }

    s.filterType = I (F_TYPE);  s.cutoff = v[CUTOFF];  s.reso = v[RESO];  s.mix = v[F_MIX];
    s.filter2Type = I (F2_TYPE);  s.cutoff2 = v[F2_CUTOFF];  s.reso2 = v[F2_RESO];  s.mix2 = v[F2_MIX];
    s.filter2Parallel = I (F2_ROUTE) == 1;

    for (int i = 0; i < 2; ++i)
    {
        const int base = L1_SHAPE + i * (L2_SHAPE - L1_SHAPE);
        auto& l = s.lfo[i];
        l.shape = I (base + (L1_SHAPE - L1_SHAPE));
        l.rate  = v[base + (L1_RATE  - L1_SHAPE)];
        l.sync  = v[base + (L1_SYNC  - L1_SHAPE)] > 0.5f;
        l.div   = I (base + (L1_DIV  - L1_SHAPE));
        l.depth = v[base + (L1_DEPTH - L1_SHAPE)];
        l.dest  = I (base + (L1_DEST - L1_SHAPE));
    }

    s.distType = I (D_TYPE);  s.distDrive = v[D_DRIVE];  s.distMix = v[D_MIX];
    s.delay = { I (DLY_TIME), v[DLY_MIX], v[DLY_FB], v[DLY_TONE] };
    for (int k = 0; k < kNumFxSlots; ++k)
    {
        const int b = FX1_TYPE + k * kFxStride;
        s.fx[k] = { I (b), v[b + 1], v[b + 2], v[b + 3], v[b + 4] };
    }
    return s;
}

// scenes A/B -> morph -> macros + matrix -> engine settings (macros are global, not part of a scene)
inline HbParams buildHbParams (const float* sceneA, const float* sceneB, float morph, const float* live)
{
    float blended[P_COUNT], finalValues[P_COUNT];
    morphValues (sceneA, sceneB, morph, blended);
    for (int i = 0; i < kNumMacros; ++i) blended[MACRO1 + i] = live[MACRO1 + i];
    applyMatrix (blended, finalValues);
    return makeHbParams (finalValues);
}

inline void defaultValues (float* values)
{
    for (int i = 0; i < P_COUNT; ++i) values[i] = kSpecs[i].def;
}

class HbEngine
{
public:
    struct Transport { double bpm = 120.0; bool playing = false; bool havePpq = false; double ppq = 0.0; };

    void prepare (double sr, AtomicDrumPattern* pat)
    {
        sampleRate = sr;
        drums.prepare (sr, pat);
        for (auto& l : lfo) l.prepare (sr);
        for (auto& f : filter) f.prepare (sr);
        delay.prepare (sr, 4.0);
        rack.prepare (sr);
        clock.reset();
        flush();
    }

    void beginBlock (const HbParams& p, const Transport& t)
    {
        params = p;
        drums.setParams (p.drums);

        const double bpm = t.bpm > 1.0 ? t.bpm : 120.0;
        ppqPerSecond = bpm / 60.0;
        clock.beginBlock (t.playing, t.havePpq, t.ppq, ppqPerSecond / sampleRate);
        transportPlaying = t.playing;

        for (int i = 0; i < 2; ++i)
        {
            const auto& lp = p.lfo[i];
            lfo[(size_t) i].setShape (lp.shape);
            const float hz = lp.sync ? (float) (ppqPerSecond / lfoDivisionQuarters (lp.div)) : lp.rate;
            lfo[(size_t) i].setRateHz (hz);
        }

        const float delaySamples = (float) (delayTimeQuarters (p.delay.time) / ppqPerSecond * sampleRate);
        const float toneHz = 800.0f * std::pow (15.0f, p.delay.tone);
        delay.setParams (delaySamples, p.delay.feedback, toneHz, p.delay.mix);

        sCut.set (std::log2 (std::max (p.cutoff, 20.0f)));
        sCut2.set (std::log2 (std::max (p.cutoff2, 20.0f)));
        sReso.set (p.reso);  sReso2.set (p.reso2);
        sMix.set (p.mix);    sMix2.set (p.mix2);
        sDrive.set (p.distDrive);
        if (! initialised) { sCut.snap(); sCut2.snap(); sReso.snap(); sReso2.snap(); sMix.snap(); sMix2.snap(); sDrive.snap(); initialised = true; }
    }

    // pad keys (C1..G1); returns true when the note belonged to a pad
    bool noteOn (int note, int velocity)
    {
        if (! drums.wantsKey (note)) return false;
        drums.keyOn (note, velocity);
        return true;
    }

    // a fresh kit was loaded: silence the old tails and let the smoothed controls jump to their new values
    void flush()
    {
        drums.flush();
        delay.reset();
        delay.snap();
        rack.reset();
        for (auto& f : filter) f.reset();
        for (auto& d : dist) d.reset();
        initialised = false;
    }

    DrumMachine& getDrums() { return drums; }
    const DrumMachine& getDrums() const { return drums; }

    void renderSample (float& outL, float& outR)
    {
        float l = 0.0f, r = 0.0f;
        const double ppq = clock.now();
        drums.process (ppq, ppqPerSecond, transportPlaying, l, r);

        // ---- LFOs -> the bus
        float cutOct = 0.0f, cut2Oct = 0.0f, resMod = 0.0f, pitchSemi = 0.0f, drvMod = 0.0f, gain = 1.0f, pan = 0.0f;
        for (int i = 0; i < 2; ++i)
        {
            const auto& lp = params.lfo[i];
            const float v = lfo[(size_t) i].next();
            if (lp.dest == 0 || lp.depth <= 0.0f) continue;
            const float md = v * lp.depth;
            switch (lp.dest)
            {
                case 1: cutOct   += md * 4.0f; break;
                case 2: pitchSemi += md * std::fabs (md) * 12.0f; break;
                case 3: resMod   += md * 0.5f; break;
                case 4: gain     *= 1.0f - lp.depth * 0.5f * (1.0f - v); break;
                case 5: pan      += md; break;
                case 6: drvMod   += md * 0.5f; break;
                case 7: cut2Oct  += md * 4.0f; break;
                default: break;
            }
        }
        drums.setBusPitch (pitchSemi);

        const float sc = 0.002f;
        const float cutC = sCut.next (sc), cut2C = sCut2.next (sc), resC = sReso.next (sc), res2C = sReso2.next (sc);
        const float mixC = sMix.next (sc), mix2C = sMix2.next (sc), drvC = sDrive.next (sc);

        // ---- filter 1, then filter 2 (serial: fed by filter 1; parallel: fed by the dry bus)
        const float dryL = l, dryR = r;
        if (mixC > 0.001f)
        {
            float wl = l, wr = r;
            filter[0].process (wl, wr, params.filterType, std::clamp (std::exp2 (cutC + cutOct), 20.0f, 0.45f * (float) sampleRate), std::clamp (resC + resMod, 0.0f, 1.0f));
            l += (wl - l) * mixC;  r += (wr - r) * mixC;
        }
        if (mix2C > 0.001f)
        {
            float wl = params.filter2Parallel ? dryL : l, wr = params.filter2Parallel ? dryR : r;
            filter[1].process (wl, wr, params.filter2Type, std::clamp (std::exp2 (cut2C + cut2Oct), 20.0f, 0.45f * (float) sampleRate), res2C);
            l += (wl - l) * mix2C;  r += (wr - r) * mix2C;
        }

        l *= gain;  r *= gain;
        if (pan != 0.0f)
        {
            const float a = (std::clamp (pan, -1.0f, 1.0f) + 1.0f) * 0.25f * dsp::kPi;
            l *= std::cos (a) * 1.41421356f;  r *= std::sin (a) * 1.41421356f;
        }

        // ---- distortion, delay, effects rack
        const float dr = std::clamp (drvC + drvMod, 0.0f, 1.0f);
        l = dist[0].process (params.distType, l, dr, params.distMix);
        r = dist[1].process (params.distType, r, dr, params.distMix);
        if (! std::isfinite (l + r))                      // last resort: clear the bus rather than stay silent or loud
        {
            for (auto& f : filter) f.reset();
            for (auto& d : dist) d.reset();
            initialised = false;
            l = r = 0.0f;
        }
        delay.process (l, r);

        dsp::fx::Ctx fxCtx;
        fxCtx.sr = (float) sampleRate; fxCtx.ppq = ppq; fxCtx.qps = ppqPerSecond;
        rack.process (l, r, params.fx, fxCtx);

        outL = dsp::softClip (l);
        outR = dsp::softClip (r);
        clock.advance();
    }

    float getLfoPhase (int i) const { return lfo[(size_t) i].getPhase(); }
    float getUiLfoPhase (int i) const { return lfo[(size_t) i].getPhase(); }     // same name the synth engine uses, so the shared LFO view works for both

private:
    struct Smooth
    {
        float cur = 0.0f, tgt = 0.0f;
        void set (float v) { tgt = v; }
        void snap() { cur = tgt; }
        float next (float c) { cur += (tgt - cur) * c; return cur; }
    };

    double sampleRate = 44100.0, ppqPerSecond = 2.0;
    bool transportPlaying = false, initialised = false;
    HostClock clock;
    HbParams params;
    DrumMachine drums;
    dsp::Lfo lfo[2];
    dsp::FilterUnit filter[2];
    dsp::Distortion dist[2];
    dsp::PingPongDelay delay;
    dsp::fx::Rack rack;
    Smooth sCut, sCut2, sReso, sReso2, sMix, sMix2, sDrive;
};

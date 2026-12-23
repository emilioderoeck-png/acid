#pragma once
// Ties the voice, LFOs, delay and the step sequencer together. No JUCE dependency.
//
//  - Sequencer OFF: plain monophonic MIDI synth (last-note priority, legato = slide, velocity >= 100 = accent).
//  - Sequencer ON : the MIDI note you hold is the ROOT; the pattern plays as offsets above it.
//
// Call order per audio block:  beginBlock()  ->  noteOn/noteOff between samples  ->  renderSample() per sample  ->  endBlock().

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <random>
#include "AcidVoice.h"
#include "DspUtil.h"
#include "HostClock.h"
#include "MacroMatrix.h"
#include "SampleData.h"
#include "Fx.h"
#include "Pattern.h"
#include "SynthParams.h"

class AcidEngine
{
public:
    struct SeqParams
    {
        bool   on        = false;
        bool   latch     = false;   // keep playing after the key is released
        bool   retrigger = true;    // a new root note restarts the pattern from step 1
        int    length    = kNumSteps;   // steps in one bar
        int    bars      = 1;           // the loop is length x bars steps long
        double stepLenQ  = 0.25;    // step length in quarter notes (0.25 = 1/16)
        double swing     = 0.0;     // 0..0.5, delays every second step
        double gateLen   = 0.6;     // fraction of the step the gate stays open
        float  evolve    = 0.0f;    // 0..1: chance per pattern cycle that the pattern mutates itself
        int    shift     = 0;       // the pattern is pushed this many steps later (+) or earlier (-), wrapping inside the bar length
        bool   poly      = false;   // chord mode: with the sequencer off, every key you hold plays its own voice
    };

    struct Transport
    {
        double bpm      = 120.0;
        bool   playing  = false;
        bool   havePpq  = false;
        double ppq      = 0.0;
    };

    void prepare (double sr, AtomicPattern* pat)
    {
        sampleRate = sr;
        pattern    = pat;
        (void) scaleIntervals (0);                             // built on first use: not on the audio thread (EVOLVE)
        voice.prepare (sr);
        for (size_t i = 0; i < pv.size(); ++i)                 // every chord voice drifts in its own way
        {
            pv[i].setSeed (0x1234567u + 0x9e3779b9u * (uint32_t) (i + 1));
            pv[i].prepare (sr);
        }
        pvNote.fill (-1); pvAge.fill (0);
        for (auto& l : lfo) l.prepare (sr);
        delay.prepare (sr, 4.0);
        rack.prepare (sr);
        allNotesOff();
        resetControllers();
        snapControllers();
        for (auto& p : player) p = Player {};
        lead = 0;
        modCount = 0;
        rndState = 0x2545f491u;
        bendCoef = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
        modCoef  = 1.0f - std::exp (-(float) kModStep / (0.004f * (float) sr));
        clock.reset();
        seqPpq = 0.0;
        stepCutC = stepCutT = 0.0f;
        evolveRng.seed (12345u);
    }

    void beginBlock (const SynthParams& sp, const SeqParams& seqp, const GenSettings& genSettings, const Transport& t)
    {
        synth = sp;
        gen   = genSettings;
        // with live routes, a sounding voice gets its own modulated settings (applyLive below), never the plain ones
        const bool live = synth.live.n > 0;
        if (! live) { voice.setParams (sp.voice); voice.setSampleSource (sampleSourceFor (sp.voice.sample)); }
        for (auto& v : pv)
            if (! live || ! v.isSounding()) { v.setParams (sp.voice); v.setSampleSource (sampleSourceFor (sp.voice.sample)); }

        const bool wasOn = seq.on;
        seq = seqp;
        seq.length   = std::clamp (seq.length, 1, kNumSteps);
        seq.bars     = std::clamp (seq.bars, 1, kMaxBars);
        seq.swing    = std::clamp (seq.swing, 0.0, 0.5);
        seq.gateLen  = std::clamp (seq.gateLen, 0.05, 1.0);
        seq.stepLenQ = std::max (seq.stepLenQ, 1.0e-3);

        const double bpm = t.bpm > 1.0 ? t.bpm : 120.0;
        ppqPerSecond = bpm / 60.0;
        ppqPerSample = ppqPerSecond / sampleRate;
        clock.beginBlock (t.playing, t.havePpq, t.ppq, ppqPerSample);

        applyGlobals (sp);
        if (live) applyLive();

        // chord mode on or off: let go of whatever the other mode was playing
        if (seq.poly != polyNow)
        {
            polyNow = seq.poly;
            releasePoly();
            if (polyNow) { if (! seq.on) voice.noteOff(); }
            else if (! seq.on && numHeld > 0) fireHeld (false);
        }

        if (seq.on != wasOn)
        {
            releasePoly();
            stopSequencerNote();
            root = -1;
            if (seq.on)
            {
                if (numHeld > 0) { root = held[(size_t) (numHeld - 1)]; requestStart(); }
            }
            else if (numHeld > 0)
            {
                fireHeld (false);
            }
        }
    }

    // what the window shows: how many notes have sounded (keyboard or sequencer), the last pitch and how hard it was played
    std::atomic<unsigned> uiTriggers { 0 };
    std::atomic<int> uiNote { 60 };
    std::atomic<float> uiVel { 0.7f };

    void noteOn (int note, int velocity)
    {
        if (velocity <= 0) { noteOff (note); return; }      // MIDI's other way of saying note off
        heldVel[(size_t) (note & 127)] = velocity;
        const bool otherKeyHeld = numHeld > 0;
        removeHeld (note);
        pushHeld (note);

        if (! seq.on)
        {
            if (polyNow) { polyNoteOn (note, velocity); return; }
            fire (note, velocity >= 100, otherKeyHeld, velocity);   // legato = slide
            return;
        }

        const bool wasStopped = root < 0;
        root = note;
        if (wasStopped || seq.retrigger) requestStart();
    }

    void noteOff (int note)
    {
        removeHeld (note);

        if (! seq.on)
        {
            if (polyNow) { polyNoteOff (note); return; }
            if (numHeld == 0) voice.noteOff();
            else              fireHeld (true);
            return;
        }

        if (seq.latch) return;                       // pattern keeps running on the last root

        if (numHeld == 0)
        {
            root = -1;
            stopSequencerNote();
        }
        else
        {
            root = held[(size_t) (numHeld - 1)];     // last-note priority, no restart
        }
    }

    // Called when a whole new sound is loaded: silence the voice and the echo tail, and let every smoothed
    // control jump to its new value, so the old preset cannot bleed into the new one. Held keys stay held.
    void flush()
    {
        voice.reset();
        for (auto& v : pv) v.reset();
        pvNote.fill (-1);
        stopSequencerNote();
        delay.reset();
        delay.snap();
        rack.reset();
        snapControllers();                      // the wheels are where the player left them
        for (auto& p : player) p.fresh = true;
    }

    // ---- controllers (audio thread, between samples)
    void pitchBend (float amount)  { bendIn = std::clamp (amount, -1.0f, 1.0f); }     // -1..1 of the BEND range
    void modWheel (float amount)   { wheelIn = std::clamp (amount, 0.0f, 1.0f); }
    void aftertouch (float amount) { touchIn = std::clamp (amount, 0.0f, 1.0f); }
    void resetControllers()        { bendIn = wheelIn = touchIn = 0.0f; }

    // the file the sampler plays when its sound is set to "your sample" (owned by the processor)
    void setUserSample (const UserSample* s) { userSample.store (s); }

    // false on a live audio thread: until the sample library has been built elsewhere, library sounds are silent
    // instead of making the caller build it (about half a second). True (the default) for offline rendering.
    void setMayWaitForLibrary (bool may) { mayWaitForLibrary = may; }

    // when the engine plays a private copy of the pattern: the one EVOLVE's changes are written to as well (or nullptr)
    void setEvolveAlso (AtomicPattern* p) { evolveAlso = p; }

    void allNotesOff()
    {
        bendIn = touchIn = 0.0f;                // they spring back; the mod wheel stays put
        numHeld = 0;
        root = -1;
        voice.noteOff();
        releasePoly();
        stopSequencerNote();
    }

    void renderSample (float& outL, float& outR)
    {
        seqPpq = clock.now();
        if (seq.on && root >= 0)
        {
            double start = 0.0, len = 0.0;
            const long long abs = stepAt (seqPpq, start, len);

            if (abs != lastStepAbs)
            {
                lastStepAbs = abs;
                if (pendingStart)
                {
                    if (seq.retrigger) patternStartAbs = abs;
                    pendingStart = false;
                }
                onStep (abs, start, len);
            }

            if (gateOpen && ! holdThrough && seqPpq >= gateOffPpq)
            {
                voice.noteOff();
                gateOpen = false;
            }
        }
        else
        {
            stepCutT = 0.0f;
        }

        // ---- LFOs -> voice modulation
        const float lfoOut[2] = { lfo[0].next(), lfo[1].next() };
        lfoNow[0] = lfoOut[0]; lfoNow[1] = lfoOut[1];

        // ---- live matrix sources, at control rate
        if (synth.live.n > 0 && --modCount <= 0)
        {
            modCount = kModStep;
            stepSources();
            applyLive();
        }

        VoiceMods m;
        stepCutC += (stepCutT - stepCutC) * 0.002f;      // smooth per-step cutoff locks
        m.cutoffOct += stepCutC;

        // ---- pitch bend, and the mod wheel's own job while no matrix slot uses it
        glideTo (bendSemis, bendIn * (float) synth.bendRange);
        glideTo (wheelOct, synth.live.wheelUsed ? 0.0f : 2.0f * wheelIn);
        m.pitchSemi += bendSemis;
        m.cutoffOct += wheelOct;

        for (int i = 0; i < 2; ++i)
        {
            const auto& lp = synth.lfo[i];
            const float v = lfoOut[i];
            if (lp.dest == 0 || lp.depth <= 0.0f) continue;

            const float md = v * lp.depth;
            switch (lp.dest)
            {
                case 1: m.cutoffOct += md * 4.0f; break;
                case 2: m.pitchSemi += md * std::fabs (md) * 12.0f; break;   // quadratic: fine control for vibrato
                case 3: m.reso      += md * 0.5f; break;
                case 4: m.ampGain   *= 1.0f - lp.depth * 0.5f * (1.0f - v); break;
                case 5: m.pw        += md * 0.45f; break;
                case 6: m.fm        += md * 0.5f; break;
                case 7: m.drive     += md * 0.5f; break;
                default: break;
            }
        }

        voice.getNextSample (m, outL, outR);
        for (auto& v : pv)                                    // the chord voices (only the ones that are sounding cost anything)
        {
            if (! v.isSounding()) { v.tickIdle(); continue; }
            float pl = 0.0f, pr = 0.0f;
            v.getNextSample (m, pl, pr);
            outL += pl * kPolyGain; outR += pr * kPolyGain;
        }

        delay.process (outL, outR);

        dsp::fx::Ctx fxCtx;
        fxCtx.sr = (float) sampleRate; fxCtx.ppq = seqPpq; fxCtx.qps = ppqPerSecond;
        rack.process (outL, outR, synth.fx, fxCtx);

        outL = dsp::softClip (outL);
        outR = dsp::softClip (outR);

        clock.advance();
    }

    // publish values for the UI (call once per block)
    void endBlock()
    {
        uiLfoPhase0.store (lfo[0].getPhase());
        uiLfoPhase1.store (lfo[1].getPhase());
        float amp = voice.getAmpLevel();
        for (auto& v : pv) amp = std::max (amp, v.getAmpLevel());
        uiAmpEnv.store (amp);
        uiFiltEnv.store (voice.getFilterLevel());
    }

    int   getUiStep() const { return uiStep.load(); }
    int   getUiBar() const  { return uiBar.load(); }
    float getUiLfoPhase (int i) const { return i == 0 ? uiLfoPhase0.load() : uiLfoPhase1.load(); }
    float getUiAmpEnv() const { return uiAmpEnv.load(); }
    float getUiFilterEnv() const { return uiFiltEnv.load(); }

private:
    static constexpr long long kNoStep = std::numeric_limits<long long>::min();

    // Maps a position in quarter notes to an absolute step number, with swing.
    long long stepAt (double pos, double& start, double& len) const
    {
        const double L       = seq.stepLenQ;
        const double pairLen = 2.0 * L;
        const double pair    = std::floor (pos / pairLen);
        const double within  = pos - pair * pairLen;
        const double firstLen = L * (1.0 + seq.swing);

        if (within < firstLen)
        {
            start = pair * pairLen;
            len   = firstLen;
            return (long long) pair * 2;
        }

        start = pair * pairLen + firstLen;
        len   = pairLen - firstLen;
        return (long long) pair * 2 + 1;
    }

    // Start (or restart) the pattern: quantised to the next step, unless the key arrived
    // within a few ms after a step boundary, in which case it fires right away.
    void requestStart()
    {
        double start = 0.0, len = 0.0;
        const long long cur = stepAt (seqPpq, start, len);
        const double sinceStart = (seqPpq - start) / ppqPerSecond;   // seconds

        if (sinceStart <= graceSeconds)
        {
            if (seq.retrigger) patternStartAbs = cur;
            lastStepAbs  = kNoStep;     // fire the current step immediately
            pendingStart = false;
        }
        else
        {
            lastStepAbs  = cur;         // wait for the next boundary
            pendingStart = true;
        }
    }

    void stopSequencerNote()
    {
        if (gateOpen) voice.noteOff();
        gateOpen = false;
        holdThrough = false;
        prevSlide = false;
        prevSounding = false;
        pendingStart = false;
        lastStepAbs = kNoStep;
        stepCutT = 0.0f;
        uiStep.store (-1);
    }

    // the step of the pattern that plays at this position of the bar (SHIFT pushes the notes later or earlier)
    int shiftedStep (int idx) const
    {
        const int len = std::max (1, seq.length);
        return ((idx - seq.shift) % len + len) % len;
    }

    // velocity 0 = a sequencer note: VELO leaves it alone, and as a matrix source it counts as 80 (127 when accented)
    void fire (int note, bool accent, bool legato, int velocity = 0)
    {
        const float source = velocity > 0 ? (float) velocity / 127.0f : (accent ? 1.0f : kSeqVelocity);
        startPlayer (0, voice, note, source, legato);
        voice.noteOn (note, accent, legato, velocityOffset (velocity));
        uiNote.store (note);
        uiVel.store (velocity > 0 ? source : (accent ? 1.0f : 0.62f));
        uiTriggers.fetch_add (1u);
    }

    void fireHeld (bool legato)
    {
        const int note = held[(size_t) (numHeld - 1)];
        fire (note, false, legato, heldVel[(size_t) (note & 127)]);
    }

    static float velocityOffset (int velocity) { return velocity > 0 ? (float) (velocity - 100) / 100.0f : 0.0f; }

    // ---- live matrix sources. Player 0 is the mono voice, 1.. are the chord voices.
    struct Player
    {
        float velocity = 0.0f, random = 0.0f;      // of the note it is playing
        float src[kNumLiveSources] = {};           // the sources as they are applied (smoothed)
        bool  fresh = true;                        // nothing to glide from
    };

    AcidVoice& voiceOf (int i) { return i == 0 ? voice : pv[(size_t) (i - 1)]; }

    void readSources (Player& p, const AcidVoice& v, float note, float coef)
    {
        const float target[kNumLiveSources] = {
            lfoNow[0], lfoNow[1], v.getFilterLevel(), v.getAmpLevel(), p.velocity,
            std::clamp ((note - 60.0f) / 36.0f, -1.0f, 1.0f), wheelIn, touchIn, p.random };
        for (int s = 0; s < kNumLiveSources; ++s)
        {
            const bool direct = p.fresh || s == SRC_FILT_ENV || s == SRC_AMP_ENV;      // envelopes are smooth already
            p.src[s] += (target[s] - p.src[s]) * (direct ? 1.0f : coef);
        }
        p.fresh = false;
    }

    void stepSources()
    {
        for (int i = 0; i <= kPolyVoices; ++i)
            if (i == 0 || i == lead || voiceOf (i).isSounding())
                readSources (player[(size_t) i], voiceOf (i), voiceOf (i).getPitch(), modCoef);
    }

    // the settings as this player's sources leave them
    SynthParams modulated (const Player& p)
    {
        auto& live = synth.live;
        for (int a = 0; a < live.n; ++a)
        {
            const auto& r = live.route[(size_t) a];
            float n = r.base;
            for (int b = 0; b < live.n; ++b)
                if (live.route[(size_t) b].param == r.param) n += live.route[(size_t) b].amt * p.src[live.route[(size_t) b].src];
            live.values[(size_t) r.param] = normToParam (r.param, n);
        }
        return makeSynthParams (live.values.data());
    }

    void applyVoice (int i)
    {
        const SynthParams s = modulated (player[(size_t) i]);
        voiceOf (i).setParams (s.voice);
        voiceOf (i).setSampleSource (sampleSourceFor (s.voice.sample));
    }

    // every sounding voice, then what they share (LFO rate and depth, delay, effects), which follows the newest note
    void applyLive()
    {
        for (int i = 0; i <= kPolyVoices; ++i)
            if (i == 0 || voiceOf (i).isSounding()) applyVoice (i);

        const SynthParams s = modulated (player[(size_t) lead]);
        applyGlobals (s);
        synth.lfo[0] = s.lfo[0]; synth.lfo[1] = s.lfo[1];
        synth.delay = s.delay;
        for (int k = 0; k < kNumFxSlots; ++k) synth.fx[k] = s.fx[k];
    }

    void applyGlobals (const SynthParams& sp)
    {
        for (int i = 0; i < 2; ++i)
        {
            const auto& lp = sp.lfo[i];
            lfo[(size_t) i].setShape (lp.shape);
            const float hz = lp.sync ? (float) (ppqPerSecond / lfoDivisionQuarters (lp.div)) : lp.rate;
            lfo[(size_t) i].setRateHz (hz);
        }

        const float delaySamples = (float) (delayTimeQuarters (sp.delay.time) / ppqPerSecond * sampleRate);
        const float toneHz = 800.0f * std::pow (15.0f, sp.delay.tone);          // 800 Hz .. 12 kHz
        delay.setParams (delaySamples, sp.delay.feedback, toneHz, sp.delay.mix);
    }

    // a note is about to start on this voice: take its velocity and a new random number, and settle the sources before it sounds
    void startPlayer (int i, AcidVoice& v, int note, float velocity, bool legato)
    {
        auto& p = player[(size_t) i];
        rndState ^= rndState << 13; rndState ^= rndState >> 17; rndState ^= rndState << 5;
        p.velocity = velocity;
        p.random = (float) (rndState & 0xffffffu) / 16777216.0f;
        lead = i;
        if (synth.live.n <= 0) { p.fresh = true; return; }

        const bool silent = ! v.isSounding() || v.getAmpLevel() < 0.002f;
        if (silent) p.fresh = true;
        readSources (p, v, legato && ! silent ? v.getPitch() : (float) note, modCoef);
        applyVoice (i);
        if (silent) v.snapSmoothers();
    }

    void glideTo (float& value, float target) const
    {
        value += (target - value) * bendCoef;
        if (std::fabs (target - value) < 1.0e-5f) value = target;
    }

    void snapControllers()
    {
        bendSemis = bendIn * (float) synth.bendRange;
        wheelOct = synth.live.wheelUsed ? 0.0f : 2.0f * wheelIn;
    }

    void onStep (long long abs, double start, double len)
    {
        const long long rel = abs - patternStartAbs;
        const int total = seq.length * seq.bars;
        const int pos = (int) (((rel % total) + total) % total);      // where we are in the whole loop
        const int bar = pos / seq.length;
        const int idx = pos % seq.length;                               // the step inside its bar
        uiStep.store (idx);
        uiBar.store (bar);

        // EVOLVE: at the start of a cycle one of the bars may quietly mutate itself
        if (pos == 0 && seq.evolve > 0.0f)
        {
            std::uniform_real_distribution<float> u (0.0f, 1.0f);
            if (u (evolveRng) < seq.evolve)
            {
                const int target = seq.bars > 1 ? (int) (evolveRng() % (unsigned) seq.bars) : 0;
                auto p = pattern->snapshot (target);
                mutatePattern (evolveRng, p, gen, 1, 2);
                pattern->assign (p, target);
                pattern->mirror (target, seq.bars);
                if (evolveAlso != nullptr) { evolveAlso->assign (p, target); evolveAlso->mirror (target, seq.bars); }
            }
        }

        const Step st = pattern->get (bar * kNumSteps + shiftedStep (idx));
        stepCutT = (float) st.cut * 0.25f;     // quarter-octave units

        if (! st.gate)
        {
            if (gateOpen) voice.noteOff();
            gateOpen = false;
            holdThrough = false;
            prevSlide = false;
            prevSounding = false;
            return;
        }

        const bool tieIn = st.tie && prevSounding && gateOpen;

        if (! tieIn)
        {
            const int note = std::clamp (root + st.offset, 0, 127);
            const bool legato = prevSlide && prevSounding && gateOpen;
            fire (note, st.accent, legato);
            gateOpen = true;
        }

        const int nextPos = (pos + 1) % total;
        const Step next = pattern->get ((nextPos / seq.length) * kNumSteps + shiftedStep (nextPos % seq.length));
        const bool nextTies = next.gate && next.tie;

        holdThrough  = st.slide || nextTies;
        gateOffPpq   = start + len * seq.gateLen;
        prevSlide    = st.slide;
        prevSounding = true;
    }

    // ---- chord mode: a small pool of voices, one per held key; a new key takes a free voice, else the oldest one
    void polyNoteOn (int note, int velocity)
    {
        int idx = -1;
        for (size_t i = 0; i < pv.size(); ++i) if (pvNote[i] == note) { idx = (int) i; break; }        // the same key again: retrigger its voice
        if (idx < 0) for (size_t i = 0; i < pv.size(); ++i) if (! pv[i].isSounding()) { idx = (int) i; break; }
        if (idx < 0)
        {
            unsigned oldest = 0xffffffffu;
            for (size_t i = 0; i < pv.size(); ++i) if (pvAge[i] < oldest) { oldest = pvAge[i]; idx = (int) i; }
        }
        auto& v = pv[(size_t) idx];
        startPlayer (idx + 1, v, note, (float) velocity / 127.0f, false);
        if (! v.isSounding()) v.snapSmoothers();
        v.noteOn (note, velocity >= 100, false, velocityOffset (velocity));
        pvNote[(size_t) idx] = note;
        pvAge[(size_t) idx] = ++pvClock;
        uiNote.store (note);
        uiVel.store ((float) velocity / 127.0f);
        uiTriggers.fetch_add (1u);
    }

    void polyNoteOff (int note)
    {
        for (size_t i = 0; i < pv.size(); ++i)
            if (pvNote[i] == note) { pv[i].noteOff(); pvNote[i] = -1; }
    }

    void releasePoly()
    {
        for (size_t i = 0; i < pv.size(); ++i) { pv[i].noteOff(); pvNote[i] = -1; }
    }

    void pushHeld (int note)
    {
        if (numHeld < (int) held.size()) held[(size_t) numHeld++] = note;
        else
        {
            std::rotate (held.begin(), held.begin() + 1, held.end());
            held.back() = note;
        }
    }

    // library sound or the user's file, as the voice wants it
    AcidVoice::SampleSource sampleSourceFor (const SampleParams& sp) const
    {
        AcidVoice::SampleSource src;
        if (sp.level <= 0.0f) return src;
        if (sp.sound >= kUserSample)
        {
            if (const UserSample* u = userSample.load())
                if (u->l.size() > 1) { src.l = u->l.data(); src.r = u->r.empty() ? u->l.data() : u->r.data(); src.len = (int) u->l.size(); src.sampleRate = u->sampleRate; }
        }
        else
        {
            const DrumLibrary* lib = mayWaitForLibrary ? &DrumLibrary::get() : DrumLibrary::ready();
            if (lib == nullptr) return src;                  // (asked again every block: it sounds as soon as it is built)
            const auto& d = lib->data[(size_t) std::clamp (sp.sound, 0, kNumDrumSamples - 1)];
            src.l = src.r = d.data(); src.len = (int) d.size(); src.sampleRate = drumsynth::kLibSr;
        }
        return src;
    }

    void removeHeld (int note)
    {
        int j = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] != note) held[(size_t) j++] = held[(size_t) i];
        numHeld = j;
    }

    static constexpr int kPolyVoices = 6;
    static constexpr float kPolyGain = 0.6f;                 // a chord is louder than one note: keep it in the same ballpark
    AcidVoice voice;
    std::array<AcidVoice, kPolyVoices> pv;
    std::array<int, kPolyVoices> pvNote {};
    std::array<unsigned, kPolyVoices> pvAge {};
    unsigned pvClock = 0;
    bool polyNow = false;
    dsp::Lfo lfo[2];
    dsp::PingPongDelay delay;
    dsp::fx::Rack rack;
    HostClock clock;
    std::atomic<const UserSample*> userSample { nullptr };
    bool mayWaitForLibrary = true;

    AtomicPattern* pattern = nullptr;
    AtomicPattern* evolveAlso = nullptr;
    SynthParams synth;
    SeqParams seq;
    GenSettings gen;
    double sampleRate = 44100.0;

    double seqPpq = 0.0, ppqPerSample = 0.0, ppqPerSecond = 2.0;
    static constexpr double graceSeconds = 0.03;

    static constexpr int kModStep = 16;                      // samples between live modulation updates
    static constexpr float kSeqVelocity = 80.0f / 127.0f;
    std::array<Player, 1 + kPolyVoices> player {};
    std::array<int, 128> heldVel {};
    int   lead = 0, modCount = 0;
    uint32_t rndState = 0x2545f491u;
    float lfoNow[2] = { 0.0f, 0.0f };
    float bendIn = 0.0f, wheelIn = 0.0f, touchIn = 0.0f, bendSemis = 0.0f, wheelOct = 0.0f;
    float bendCoef = 0.01f, modCoef = 0.1f;

    std::array<int, 16> held {};
    int  numHeld = 0;
    int  root = -1;

    long long lastStepAbs = kNoStep;
    long long patternStartAbs = 0;
    bool pendingStart = false;

    bool   gateOpen = false, holdThrough = false, prevSlide = false, prevSounding = false;
    double gateOffPpq = 0.0;
    float  stepCutT = 0.0f, stepCutC = 0.0f;

    std::mt19937 evolveRng { 12345u };

    std::atomic<int>   uiStep { -1 };
    std::atomic<int>   uiBar  { 0 };
    std::atomic<float> uiLfoPhase0 { 0.0f };
    std::atomic<float> uiLfoPhase1 { 0.0f };
    std::atomic<float> uiAmpEnv { 0.0f };
    std::atomic<float> uiFiltEnv { 0.0f };
};

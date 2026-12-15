#pragma once
// Ties the voice and the step sequencer together. No JUCE dependency.
//
//  - Sequencer OFF: plain monophonic MIDI synth (last-note priority, legato = slide, velocity >= 100 = accent).
//  - Sequencer ON : the MIDI note you hold is the ROOT; the pattern plays as offsets above it.
//
// Call order per audio block:  beginBlock()  ->  (noteOn / noteOff between samples)  ->  renderSample() per sample.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include "AcidVoice.h"
#include "Pattern.h"

class AcidEngine
{
public:
    struct SeqParams
    {
        bool   on        = false;
        bool   latch     = false;   // keep playing after the key is released
        bool   retrigger = true;    // a new root note restarts the pattern from step 1
        int    length    = kNumSteps;
        double stepLenQ  = 0.25;    // step length in quarter notes (0.25 = 1/16)
        double swing     = 0.0;     // 0..0.5, delays every second step
        double gateLen   = 0.6;     // fraction of the step the gate stays open
    };

    struct Transport
    {
        double bpm      = 120.0;
        bool   playing  = false;
        bool   havePpq  = false;
        double ppq      = 0.0;
    };

    void prepare (double sr, const AtomicPattern* pat)
    {
        sampleRate = sr;
        pattern    = pat;
        voice.prepare (sr);
        allNotesOff();
        seqPpq = 0.0;
    }

    void beginBlock (const AcidVoice::Params& vp, const SeqParams& sp, const Transport& t)
    {
        voice.setParams (vp);

        const bool wasOn = seq.on;
        seq = sp;
        seq.length   = std::clamp (seq.length, 1, kNumSteps);
        seq.swing    = std::clamp (seq.swing, 0.0, 0.5);
        seq.gateLen  = std::clamp (seq.gateLen, 0.05, 1.0);
        seq.stepLenQ = std::max (seq.stepLenQ, 1.0e-3);

        const double bpm = t.bpm > 1.0 ? t.bpm : 120.0;
        ppqPerSecond = bpm / 60.0;
        ppqPerSample = ppqPerSecond / sampleRate;
        if (t.playing && t.havePpq) seqPpq = t.ppq;

        if (seq.on != wasOn)
        {
            stopSequencerNote();
            root = -1;
            if (seq.on)
            {
                if (numHeld > 0) { root = held[(size_t) (numHeld - 1)]; requestStart(); }
            }
            else if (numHeld > 0)
            {
                voice.noteOn (held[(size_t) (numHeld - 1)], false, false);
            }
        }
    }

    void noteOn (int note, int velocity)
    {
        const bool otherKeyHeld = numHeld > 0;
        removeHeld (note);
        pushHeld (note);

        if (! seq.on)
        {
            voice.noteOn (note, velocity >= 100, otherKeyHeld);   // legato = slide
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
            if (numHeld == 0) voice.noteOff();
            else              voice.noteOn (held[(size_t) (numHeld - 1)], false, true);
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

    void allNotesOff()
    {
        numHeld = 0;
        root = -1;
        voice.noteOff();
        stopSequencerNote();
    }

    float renderSample()
    {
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

        const float out = voice.getNextSample();
        seqPpq += ppqPerSample;
        return out;
    }

    // current pattern step for the UI, -1 when nothing is playing
    int getUiStep() const { return uiStep.load(); }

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
        uiStep.store (-1);
    }

    void onStep (long long abs, double start, double len)
    {
        const long long rel = abs - patternStartAbs;
        const int idx = (int) (((rel % seq.length) + seq.length) % seq.length);
        uiStep.store (idx);

        const Step st = pattern->get (idx);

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
            voice.noteOn (note, st.accent, legato);
            gateOpen = true;
        }

        const Step next = pattern->get ((idx + 1) % seq.length);
        const bool nextTies = next.gate && next.tie;

        holdThrough  = st.slide || nextTies;
        gateOffPpq   = start + len * seq.gateLen;
        prevSlide    = st.slide;
        prevSounding = true;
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

    void removeHeld (int note)
    {
        int j = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[(size_t) i] != note) held[(size_t) j++] = held[(size_t) i];
        numHeld = j;
    }

    AcidVoice voice;
    const AtomicPattern* pattern = nullptr;
    SeqParams seq;
    double sampleRate = 44100.0;

    double seqPpq = 0.0, ppqPerSample = 0.0, ppqPerSecond = 2.0;
    static constexpr double graceSeconds = 0.03;

    std::array<int, 16> held {};
    int  numHeld = 0;
    int  root = -1;

    long long lastStepAbs = kNoStep;
    long long patternStartAbs = 0;
    bool pendingStart = false;

    bool   gateOpen = false, holdThrough = false, prevSlide = false, prevSounding = false;
    double gateOffPpq = 0.0;

    std::atomic<int> uiStep { -1 };
};

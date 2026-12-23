#pragma once
// A whole new sound (preset, undo, random, loaded session) is written one parameter at a time while the audio thread is
// reading them. These two small classes make the audio thread see it as one step. No locks, no allocation, no JUCE.
//
//   ChangeGate   the writers say when they are busy; the reader only accepts a set it read with nobody writing
//   CleanSwitch  fades the old sound out, tells the audio thread when to switch, and fades the new one in

#include <algorithm>
#include <atomic>
#include <cstdint>

class ChangeGate
{
public:
    // ---- writers (any thread; calls may nest and overlap). Every begin() needs its end(): use a scope object.
    void begin() { writers.fetch_add (1); started.fetch_add (1); }
    void end (bool wantsCleanSwitch)                     // true: the old sound's tails are to be cleared
    {
        if (wantsCleanSwitch) clean.fetch_add (1);
        writers.fetch_sub (1);
    }

    // ---- reader: runs copy() and says whether what it copied is whole (nobody was writing meanwhile). Never waits.
    // cleanNumber then counts the clean switches asked for up to and including that set.
    template <typename Copy>
    bool tryRead (Copy&& copy, uint32_t& cleanNumber) const
    {
        const uint32_t s = started.load();
        if (writers.load() != 0) return false;
        copy();
        const uint32_t c = clean.load();
        if (writers.load() != 0 || started.load() != s) return false;
        cleanNumber = c;
        return true;
    }

private:
    std::atomic<int> writers { 0 };
    std::atomic<uint32_t> started { 0 }, clean { 0 };
};

// Audio thread only.
class CleanSwitch
{
public:
    static constexpr double kFadeSeconds = 0.004;

    void prepare (double sampleRate) { step = (float) (1.0 / std::max (1.0, kFadeSeconds * sampleRate)); gain = 1.0f; wanted = false; }

    void request() { wanted = true; }
    bool pending() const { return wanted; }
    bool fadedOut() const { return gain <= 0.0f; }          // switch now
    bool idle() const { return ! wanted && gain >= 1.0f; }   // nothing to do: leave the samples untouched

    void switched() { wanted = false; }                      // after fading out: the new sound fades in
    void switchedInSilence() { wanted = false; gain = 1.0f; }   // there was nothing to fade

    // the gain of the next sample
    float next()
    {
        gain = wanted ? std::max (0.0f, gain - step) : std::min (1.0f, gain + step);
        return gain;
    }

private:
    float gain = 1.0f, step = 0.005f;
    bool wanted = false;
};

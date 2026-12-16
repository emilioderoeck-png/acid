#pragma once
// A steady musical clock for the sequencers.
//
// Hosts do not report the playhead perfectly: right after play, and now and then while playing, the position can wobble
// by a few samples (even slightly backwards). A sequencer that re-reads the host position every block takes that wobble
// for a new step and fires it twice, off the beat. This clock keeps its own continuous position and only follows the
// host when it really moves: transport start, a locate, a loop, or a slow tempo-map drift beyond the tolerance.
// No JUCE dependency.

#include <algorithm>
#include <cmath>

class HostClock
{
public:
    static constexpr double kToleranceSamples = 192.0;     // about 4 ms: the host's own rounding, not a real move

    void reset() { ppq = 0.0; step = 0.0; wasPlaying = false; }

    // once per block
    void beginBlock (bool playing, bool havePpq, double hostPpq, double ppqPerSample)
    {
        step = ppqPerSample;
        if (playing)
        {
            if (havePpq)
            {
                if (! wasPlaying || std::fabs (hostPpq - ppq) > kToleranceSamples * step)
                    ppq = hostPpq;
                else
                    ppq += (hostPpq - ppq) * 0.03;     // inside the tolerance: drift gently towards the host, never a jump
            }
            else if (! wasPlaying)
            {
                ppq = 0.0;                     // a host without a position: every start begins at the top
            }
        }
        wasPlaying = playing;
    }

    double now() const { return ppq; }
    void advance() { ppq += step; }
    bool isPlaying() const { return wasPlaying; }

private:
    double ppq = 0.0, step = 0.0;
    bool wasPlaying = false;
};

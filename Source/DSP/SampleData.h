#pragma once
// A sample the user loaded from a file (stereo, at its own sample rate). Owned by the plugin processor; the audio thread
// only reads it through a pointer. No JUCE dependency.

#include <vector>

struct UserSample
{
    std::vector<float> l, r;
    double sampleRate = 44100.0;
};

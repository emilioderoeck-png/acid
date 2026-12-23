#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/ParamSpec.h"

// Builds the host-visible parameter list from the shared table in DSP/ParamSpec.h.
namespace Params
{
    inline juce::String sign (float v, const juce::String& body) { return (v > 0.0f ? "+" : "") + body; }

    inline juce::String format (const ParamSpec& s, float v)
    {
        const juce::String f (s.fmt);
        if (f == "pct")   return juce::String (juce::roundToInt (v * 100.0f)) + "%";
        if (f == "hz")    return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + "k" : (v >= 100.0f ? juce::String (juce::roundToInt (v)) : juce::String (v, 1)) + "Hz";
        if (f == "time")  return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + "ms" : juce::String (v, 2) + "s";
        if (f == "ms")    return juce::String (juce::roundToInt (v)) + "ms";
        if (f == "st")    return sign (v, juce::String (v, 1)) + "st";
        if (f == "cents") return sign (v, juce::String (juce::roundToInt (v))) + "c";
        if (f == "sint")  return sign (v, juce::String (juce::roundToInt (v)));
        if (f == "int")   return juce::String (juce::roundToInt (v));
        if (f == "note")                                     // MIDI note name, middle C = C3 (Logic's convention)
        {
            static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int n = juce::roundToInt (v);
            return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 2);
        }
        return juce::String (v, 2);
    }

    inline float parse (const ParamSpec& s, const juce::String& text)
    {
        const juce::String f (s.fmt);
        float v = text.retainCharacters ("0123456789.-+").getFloatValue();
        if (f == "pct") v *= 0.01f;
        else if (f == "hz" && text.containsIgnoreCase ("k")) v *= 1000.0f;
        else if (f == "time" && text.containsIgnoreCase ("ms")) v *= 0.001f;
        else if (f == "ms") { /* already in ms */ }
        return juce::jlimit (s.min, s.max, v);
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        for (int i = 0; i < P_COUNT; ++i)
        {
            const ParamSpec& s = kSpecs[i];
           #if ACID_HEARTBREAK
            const int versionHint = 1;
           #else
            const int versionHint = i == VELO || i == BEND ? 3 : i == ANALOG ? 2 : 1;    // added after release: a higher hint keeps Logic's saved automation in place
           #endif
            const juce::ParameterID pid { s.id, versionHint };

            if (s.type == PType::Choice)
            {
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, s.name, juce::StringArray::fromTokens (s.choices, "|", ""), (int) s.def));
            }
            else if (s.type == PType::Bool)
            {
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, s.name, s.def > 0.5f));
            }
            else
            {
                // integers are stepped float parameters, so every numeric knob is handled the same way
                const float step = s.type == PType::Int ? 1.0f : 0.0f;
                juce::NormalisableRange<float> range (s.min, s.max, step, s.skew);

                auto attrs = juce::AudioParameterFloatAttributes()
                                 .withStringFromValueFunction ([i] (float v, int) { return format (kSpecs[i], v); })
                                 .withValueFromStringFunction ([i] (const juce::String& t) { return parse (kSpecs[i], t); });

                layout.add (std::make_unique<juce::AudioParameterFloat> (pid, s.name, range, s.def, attrs));
            }
        }
        return layout;
    }
}

#pragma once
// Host parameters. Ids are the VisorParams field names (pads: padRoot1..4, padType1..4).
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <cmath>
#include "DSP/VisorParams.h"

#ifndef VISOR_KEYS
 #define VISOR_KEYS 0
#endif

namespace visorparams
{
inline juce::StringArray waveNames()      { return { "Saw", "Super", "Pulse", "Hollow" }; }
inline juce::StringArray stackNames()     { return { "Solo", "Octaves", "Fifths", "Chord", "Wide" }; }
inline juce::StringArray bandNames()      { return { "10", "16", "24", "32" }; }
inline juce::StringArray chopNames()      { return { "Off", "1/4", "1/8", "1/8T", "1/16" }; }
inline juce::StringArray noteModeNames()
{
    juce::StringArray s { "Follow voice", "Chords" };
    if (VISOR_KEYS != 0) s.add ("Keys");
    return s;
}
inline juce::StringArray keyNames()       { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }
inline juce::StringArray scaleNames()     { return { "Any note", "Major", "Minor", "Dorian", "Harmonic minor", "Minor pentatonic" }; }
inline juce::StringArray padTypeNames()   { return { "maj", "min", "7", "maj7", "min7", "sus4", "power", "min9" }; }
inline juce::StringArray padLenNames()    { return { "Hold", "Half bar", "One bar", "Two bars" }; }
inline juce::StringArray padNames()       { return { "Pad 1", "Pad 2", "Pad 3", "Pad 4" }; }

/** Calls fn (id, floatField) / fn (id, intField) for every field, in host order. */
template <class P, class F, class I>
void forEachField (P& p, F&& f, I&& i)
{
    f ("talk", p.talk);       f ("formant", p.formant);  f ("clarity", p.clarity);
    f ("heat", p.heat);       f ("space", p.space);      f ("mix", p.mix);
    f ("outDb", p.outDb);
    i ("wave", p.wave);       f ("detune", p.detune);    f ("sub", p.sub);
    i ("octave", p.octave);   f ("glide", p.glide);      i ("stack", p.stack);
    i ("bands", p.bands);     f ("smear", p.smear);      f ("snap", p.snap);
    i ("chop", p.chop);       f ("inDb", p.inDb);
    i ("noteMode", p.noteMode); i ("key", p.key);        i ("scale", p.scale);
    static const char* const roots[] = { "padRoot1", "padRoot2", "padRoot3", "padRoot4" };
    static const char* const types[] = { "padType1", "padType2", "padType3", "padType4" };
    for (int n = 0; n < 4; ++n) i (roots[n], p.padRoot[n]);
    for (int n = 0; n < 4; ++n) i (types[n], p.padType[n]);
    i ("padLen", p.padLen);   i ("pad", p.pad);
}

/** Parameters that a preset must never change. */
inline bool isNoteOrSetupId (juce::StringRef id)
{
    const juce::String s (id);
    return s == "noteMode" || s == "key" || s == "scale" || s.startsWith ("pad") || s == "inDb" || s == "mix";
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const VisorParams d;

    auto flt = [&] (const char* id, const String& name, NormalisableRange<float> range, float def,
                    std::function<String (float)> toText, std::function<float (const String&)> fromText)
    {
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
                .withValueFromStringFunction (fromText)));
    };
    auto percent = [&] (const char* id, const String& name, float def)
    {
        flt (id, name, { 0.0f, 1.0f }, def,
             [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; },
             [] (const String& s) { return jlimit (0.0f, 1.0f, s.getFloatValue() / 100.0f); });
    };
    auto decibels = [&] (const char* id, const String& name, float lo, float hi, float def)
    {
        flt (id, name, { lo, hi, 0.1f }, def,
             [] (float v) { return (v > 0.049f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; },
             [] (const String& s) { return s.getFloatValue(); });
    };
    auto choice = [&] (const char* id, const String& name, const StringArray& names, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, names, def));
    };

    percent ("talk", "Talk", d.talk);
    flt ("formant", "Formant", { -12.0f, 12.0f, 0.1f }, d.formant,
         [] (float v) { return (v > 0.049f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " st"; },
         [] (const String& s) { return s.getFloatValue(); });
    percent ("clarity", "Clarity", d.clarity);
    percent ("heat", "Heat", d.heat);
    percent ("space", "Space", d.space);
    percent ("mix", "Mix", d.mix);
    decibels ("outDb", "Output", -24.0f, 12.0f, d.outDb);

    choice ("wave", "Synth wave", waveNames(), d.wave);
    percent ("detune", "Detune", d.detune);
    percent ("sub", "Sub", d.sub);
    layout.add (std::make_unique<AudioParameterInt> (
        ParameterID { "octave", 1 }, "Octave", -2, 2, d.octave,
        AudioParameterIntAttributes()
            .withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " oct"; })
            .withValueFromStringFunction ([] (const String& s) { return s.getIntValue(); })));
    flt ("glide", "Glide", { 0.0f, 1.0f }, d.glide,
         [] (float v) { return String (roundToInt (v * v * 400.0f)) + " ms"; },
         [] (const String& s) { return std::sqrt (jlimit (0.0f, 1.0f, s.getFloatValue() / 400.0f)); });
    choice ("stack", "Note stack", stackNames(), d.stack);
    choice ("bands", "Bands", bandNames(), d.bands);
    percent ("smear", "Smear", d.smear);
    percent ("snap", "Pitch snap", d.snap);
    choice ("chop", "Chop", chopNames(), d.chop);
    decibels ("inDb", "Input trim", -24.0f, 24.0f, d.inDb);

    choice ("noteMode", "Notes from", noteModeNames(), VISOR_KEYS != 0 ? 2 : 0);
    choice ("key", "Key", keyNames(), d.key);
    choice ("scale", "Scale", scaleNames(), d.scale);
    for (int n = 0; n < 4; ++n)
        choice (("padRoot" + String (n + 1)).toRawUTF8(), "Pad " + String (n + 1) + " root", keyNames(), d.padRoot[n]);
    for (int n = 0; n < 4; ++n)
        choice (("padType" + String (n + 1)).toRawUTF8(), "Pad " + String (n + 1) + " chord", padTypeNames(), d.padType[n]);
    choice ("padLen", "Chord length", padLenNames(), d.padLen);
    choice ("pad", "Selected pad", padNames(), d.pad);
    return layout;
}

/** Lock-free snapshot of the parameter values for the audio thread. */
class Reader
{
public:
    void attach (juce::AudioProcessorValueTreeState& s)
    {
        VisorParams p;
        size_t n = 0;
        auto add = [&] (const char* id, auto&) { raw[n++] = s.getRawParameterValue (id); };
        forEachField (p, add, add);
        jassert (n == raw.size());
    }

    VisorParams read() const
    {
        VisorParams p;
        size_t n = 0;
        forEachField (p, [&] (const char*, float& v) { v = raw[n++]->load (std::memory_order_relaxed); },
                         [&] (const char*, int& v)   { v = juce::roundToInt (raw[n++]->load (std::memory_order_relaxed)); });
        return p;
    }

private:
    std::array<std::atomic<float>*, 33> raw {};
};
}

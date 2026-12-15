#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamID
{
    // voice
    inline constexpr const char* waveform  = "waveform";
    inline constexpr const char* tuning    = "tuning";
    inline constexpr const char* cutoff    = "cutoff";
    inline constexpr const char* resonance = "resonance";
    inline constexpr const char* envMod    = "envmod";
    inline constexpr const char* decay     = "decay";
    inline constexpr const char* accent    = "accent";
    inline constexpr const char* glide     = "glide";
    inline constexpr const char* drive     = "drive";
    inline constexpr const char* volume    = "volume";

    // sequencer
    inline constexpr const char* seqOn     = "seqon";
    inline constexpr const char* seqLatch  = "seqlatch";
    inline constexpr const char* seqRetrig = "seqretrig";
    inline constexpr const char* seqLength = "seqlength";
    inline constexpr const char* seqRate   = "seqrate";
    inline constexpr const char* seqSwing  = "seqswing";
    inline constexpr const char* seqGate   = "seqgate";

    // generator
    inline constexpr const char* genDensity = "gendensity";
    inline constexpr const char* genAccent  = "genaccent";
    inline constexpr const char* genSlide   = "genslide";
    inline constexpr const char* genScale   = "genscale";
    inline constexpr const char* genRange   = "genrange";
}

// step length in quarter notes for each seqRate choice
inline double stepLengthQuarters (int rateIndex)
{
    static const double v[] = { 0.25, 0.5, 1.0 / 6.0, 0.125 };
    return v[juce::jlimit (0, 3, rateIndex)];
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using juce::AudioParameterBool;
    using juce::AudioParameterChoice;
    using juce::AudioParameterFloat;
    using juce::AudioParameterInt;
    using juce::NormalisableRange;
    using juce::ParameterID;
    using juce::String;
    using juce::StringArray;
    using FA = juce::AudioParameterFloatAttributes;

    auto pct = FA().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + "%"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() / 100.0f; });
    auto hz  = FA().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " Hz"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto sec = FA().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto ms  = FA().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " ms"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });
    auto st  = FA().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " st"; })
                   .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // ---- voice
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::waveform, 1 }, "Waveform", StringArray { "SAW", "SQR" }, 0));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::tuning, 1 },   "Tuning",    NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, st));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::cutoff, 1 },   "Cutoff",    NormalisableRange<float> (40.0f, 8000.0f, 1.0f, 0.3f), 600.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::resonance, 1 },"Resonance", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::envMod, 1 },   "Env Mod",   NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.6f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::decay, 1 },    "Decay",     NormalisableRange<float> (0.08f, 2.0f, 0.001f, 0.4f), 0.35f, sec));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::accent, 1 },   "Accent",    NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.7f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::glide, 1 },    "Glide",     NormalisableRange<float> (5.0f, 300.0f, 1.0f, 0.5f), 60.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::drive, 1 },    "Drive",     NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::volume, 1 },   "Level",     NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.7f, pct));

    // ---- sequencer
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ParamID::seqOn, 1 },    "Sequencer On", false));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ParamID::seqLatch, 1 }, "Seq Latch",    false));
    layout.add (std::make_unique<AudioParameterBool>   (ParameterID { ParamID::seqRetrig, 1 },"Seq Retrigger",true));
    layout.add (std::make_unique<AudioParameterInt>    (ParameterID { ParamID::seqLength, 1 },"Seq Length", 1, 16, 16));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::seqRate, 1 },  "Seq Rate", StringArray { "1/16", "1/8", "1/16T", "1/32" }, 0));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::seqSwing, 1 }, "Seq Swing",    NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::seqGate, 1 },  "Seq Gate",     NormalisableRange<float> (0.1f, 1.0f, 0.001f), 0.6f, pct));

    // ---- generator
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::genDensity, 1 },"Gen Density", NormalisableRange<float> (0.1f, 1.0f, 0.001f), 0.7f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::genAccent, 1 }, "Gen Accent",  NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.25f, pct));
    layout.add (std::make_unique<AudioParameterFloat>  (ParameterID { ParamID::genSlide, 1 },  "Gen Slide",   NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.2f, pct));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::genScale, 1 },  "Gen Scale", StringArray { "MINOR", "PHRYG", "PENTA", "BLUES", "CHROM" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::genRange, 1 },  "Gen Range", StringArray { "1 OCT", "2 OCT", "3 OCT" }, 1));

    return layout;
}

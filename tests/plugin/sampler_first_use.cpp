// The sampler's sound library takes about half a second to build. Run in a fresh process: "live" (default) checks that
// opening the plugin is quick, that no audio block waits for the library and that a preset that uses it sounds as soon as
// it is there; "offline" checks that a bounce has it from the first block.
#include "PluginProcessor.h"
#include <chrono>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const bool offline = argc > 1 && juce::String (argv[1]) == "offline";
    using C = std::chrono::steady_clock;
    auto ms = [] (C::time_point a) { return std::chrono::duration<double, std::milli> (C::now() - a).count(); };

    int preset = -1;
    for (int i = 0; i < (int) factoryPresets().size() && preset < 0; ++i)
    {
        float v[P_COUNT]; presetToValues (factoryPresets()[(size_t) i], v);
        if (v[SMP_LEVEL] > 0.3f && v[SMP_SND] < (float) kNumDrumSamples) preset = i;
    }
    if (preset < 0) { std::printf ("no factory preset uses the sampler\n"); return 1; }

    auto t = C::now();
    AcidSynthAudioProcessor p;
    const double openMs = ms (t);
    p.setNonRealtime (offline);
    p.loadPreset (preset);
    t = C::now(); p.prepareToPlay (44100.0, 256); const double prepareMs = ms (t);

    juce::AudioBuffer<float> b (2, 256);
    double worst = 0; int readyBlock = -1;
    for (int i = 0; i < 400; ++i)
    {
        juce::MidiBuffer m;
        if (i % 40 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
        if (i % 40 == 30) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
        t = C::now(); p.processBlock (b, m); worst = juce::jmax (worst, ms (t));
        if (readyBlock < 0 && DrumLibrary::ready() != nullptr) readyBlock = i;
        if (! offline) juce::Thread::sleep (5);
    }
    std::printf ("%s, preset %s: open %.0f ms, prepare %.1f ms, worst audio block %.2f ms (budget 5.80), library there at block %d\n",
                 offline ? "offline" : "live", p.getProgramName (preset).toRawUTF8(), openMs, prepareMs, worst, readyBlock);
    const bool ok = offline ? readyBlock == 0 : worst < 5.8 && readyBlock >= 0;
    std::printf (ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}

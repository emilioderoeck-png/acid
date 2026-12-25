// Headless host: drives the processor the way a DAW would and fails on NaN,
// on level above +1 dBFS and on lost state. Built twice (VISOR and VISOR Keys).
#include "PluginProcessor.h"
#include <cstdio>

namespace
{
int failures = 0;
float worstPeak = 0.0f;

#define CHECK(condition, ...) \
    do { if (! (condition)) { if (++failures <= 30) { std::printf ("FAIL line %d: ", __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (false)

const float ceilingLevel = juce::Decibels::decibelsToGain (1.0f);

struct FakePlayHead : juce::AudioPlayHead
{
    double ppq = -2.0, bpm = 124.0;
    bool playing = true, hasEverything = true;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        if (hasEverything)
        {
            info.setPpqPosition (ppq);
            info.setBpm (bpm);
            info.setTimeSignature (TimeSignature { 4, 4 });
        }
        info.setIsPlaying (playing);
        return info;
    }
};

/** A buzzy vowel-like test voice with noise bursts, peak about -6 dBFS. */
struct Voice
{
    double phase = 0.0, rate = 48000.0;
    int n = 0;
    juce::Random random { 7 };

    float next()
    {
        phase += 180.0 / rate;
        phase -= std::floor (phase);
        ++n;
        const bool consonant = (n / 4800) % 5 == 4;
        const float tone = (float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * phase)
                                  + 0.15 * std::sin (juce::MathConstants<double>::twoPi * phase * 4.0));
        return consonant ? 0.3f * (random.nextFloat() * 2.0f - 1.0f) : tone;
    }
};

struct Host
{
    VisorProcessor p;
    FakePlayHead head;
    Voice voice;
    double rate = 48000.0;
    int maxBlock = 512;
    int feedBus = 0;            // input bus carrying the voice

    Host()
    {
        p.setPlayHead (&head);
        prepare (48000.0, 512);
    }

    void prepare (double newRate, int newBlock)
    {
        rate = newRate;
        maxBlock = newBlock;
        voice.rate = newRate;
        p.setRateAndBufferSizeDetails (rate, maxBlock);
        p.prepareToPlay (rate, maxBlock);
    }

    /** Processes n samples; returns the output peak, leaves the output in `last`. */
    float run (int n, juce::MidiBuffer midi = {}, bool bypass = false, const char* what = "")
    {
        const int channels = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
        last.setSize (channels, n, false, false, true);
        source.setSize (1, n, false, false, true);
        // hosts may hand over garbage in output-only channels
        for (int ch = 0; ch < channels; ++ch)
            juce::FloatVectorOperations::fill (last.getWritePointer (ch), 0.9f, n);

        for (int i = 0; i < n; ++i)
            source.setSample (0, i, voice.next());

        for (int bus = 0; bus < p.getBusCount (true); ++bus)
        {
            auto in = p.getBusBuffer (last, true, bus);
            for (int ch = 0; ch < in.getNumChannels(); ++ch)
                if (bus == feedBus) in.copyFrom (ch, 0, source, 0, 0, n);
                else                in.clear (ch, 0, n);
        }

        if (bypass) p.processBlockBypassed (last, midi);
        else        p.processBlock (last, midi);

        head.ppq += n * head.bpm / (60.0 * rate);

        float peak = 0.0f;
        auto out = p.getBusBuffer (last, false, 0);
        for (int ch = 0; ch < out.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float x = out.getSample (ch, i);
                CHECK (std::isfinite (x), "NaN/Inf output (%s)", what);
                peak = juce::jmax (peak, std::abs (x));
            }
        CHECK (peak <= ceilingLevel, "output %.2f dBFS above +1 (%s)", juce::Decibels::gainToDecibels (peak), what);
        worstPeak = juce::jmax (worstPeak, peak);
        return peak;
    }

    float seconds (double s, const char* what = "")
    {
        float peak = 0.0f;
        for (int done = 0; done < (int) (s * rate); done += maxBlock)
            peak = juce::jmax (peak, run (maxBlock, {}, false, what));
        return peak;
    }

    void set (const char* id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        CHECK (param != nullptr, "missing parameter %s", id);
        if (param != nullptr)
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    float get (const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

    juce::AudioBuffer<float> last, source;
};

std::vector<float> snapshot (VisorProcessor& p)
{
    std::vector<float> values;
    for (auto* param : p.getParameters())
        values.push_back (param->getValue());
    return values;
}

void randomise (VisorProcessor& p, juce::Random& r, int howMany)
{
    const auto& params = p.getParameters();
    for (int i = 0; i < howMany; ++i)
        params[r.nextInt (params.size())]->setValueNotifyingHost (r.nextFloat());
}

juce::MidiBuffer randomMidi (juce::Random& r, int length)
{
    juce::MidiBuffer midi;
    for (int i = r.nextInt (6); i > 0; --i)
    {
        const int at = r.nextInt (length);
        const int note = 36 + r.nextInt (48);
        switch (r.nextInt (6))
        {
            case 0:  midi.addEvent (juce::MidiMessage::noteOff (1, note), at); break;
            case 1:  midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, r.nextBool() ? 127 : 0), at); break;
            case 2:  midi.addEvent (juce::MidiMessage::pitchWheel (1, r.nextInt (16384)), at); break;
            case 3:  if (r.nextInt (8) == 0) { midi.addEvent (juce::MidiMessage::allNotesOff (1), at); break; }
                     [[fallthrough]];
            default: midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.2f + 0.8f * r.nextFloat()), at); break;
        }
    }
    return midi;
}

void testPresets()
{
    Host h;
    CHECK (h.p.getNumPrograms() == numVisorPresets, "program count");
    h.set ("key", 6.0f);
    h.set ("scale", 2.0f);
    h.set ("padRoot2", 3.0f);
    h.set ("padType3", 4.0f);
    h.set ("padLen", 3.0f);
    h.set ("pad", 2.0f);
    h.set ("noteMode", 1.0f);
    h.set ("inDb", -3.0f);
    h.set ("mix", 0.8f);
    const char* kept[] = { "key", "scale", "padRoot2", "padType3", "padLen", "pad", "noteMode", "inDb", "mix" };
    std::vector<float> before;
    for (auto* id : kept) before.push_back (h.get (id));

    for (int i = 0; i < numVisorPresets; ++i)
    {
        h.p.loadPreset (i);
        CHECK (h.p.currentPreset() == i, "preset index %d", i);
        CHECK (! h.p.presetModified(), "preset %d reads as modified right after loading", i);
        CHECK (h.p.getProgramName (i) == visorPresets[i].name, "program name %d", i);
        CHECK (std::abs (h.get ("talk") - visorPresets[i].p.talk) < 0.001f, "preset %d talk not applied", i);
        CHECK ((int) h.get ("stack") == visorPresets[i].p.stack, "preset %d stack not applied", i);
        size_t n = 0;
        for (auto* id : kept)
            CHECK (std::abs (h.get (id) - before[n++]) < 1.0e-4f, "preset %d changed %s", i, id);

        juce::MidiBuffer chord;
        if (VisorProcessor::isKeys)
            for (int note : { 57, 60, 64 })
                chord.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
        h.run (512, chord, false, visorPresets[i].name);
        for (int mode = 0; mode < (VisorProcessor::isKeys ? 3 : 2); ++mode)
        {
            h.set ("noteMode", (float) mode);
            h.seconds (0.5, visorPresets[i].name);
        }
        h.set ("noteMode", 1.0f);
    }

    h.p.loadPreset (2);
    h.set ("heat", 0.91f);
    CHECK (h.p.presetModified(), "an edit is not reported as modified");
    h.p.setCurrentProgram (4);
    CHECK (h.p.currentPreset() == 4, "setCurrentProgram");
}

void testRandomAutomation()
{
    Host h;
    juce::Random r (1234);
    const int sizes[] = { 1, 7, 32, 64, 511, 512, 1024, 4096, 9000 };

    for (int i = 0; i < 1500; ++i)
    {
        randomise (h.p, r, 1 + r.nextInt (4));
        if (i % 97 == 0) h.p.loadPreset (r.nextInt (numVisorPresets));
        if (i % 131 == 0) h.p.resetKeyDetection();
        h.head.playing = (i / 100) % 3 != 1;
        h.head.hasEverything = (i / 100) % 4 != 3;
        h.p.setPlayHead ((i / 200) % 3 == 2 ? nullptr : &h.head);
        const int n = sizes[r.nextInt (juce::numElementsInArray (sizes))];   // may exceed the prepared size
        h.run (n, VisorProcessor::isKeys ? randomMidi (r, n) : juce::MidiBuffer(), false, "random automation");
    }
}

void testLayouts()
{
    using Set = juce::AudioChannelSet;
    const auto none = Set::disabled(), mono = Set::mono(), stereo = Set::stereo();

    struct Case { Set in, side, out; bool ok; };
    std::vector<Case> cases;
    if (VisorProcessor::isKeys)
        cases = { { stereo, stereo, stereo, true }, { stereo, mono, stereo, true }, { stereo, none, stereo, true },
                  { mono, stereo, stereo, true },   { mono, mono, stereo, true },   { mono, none, stereo, true },
                  { stereo, stereo, mono, false },  { mono, none, mono, false } };
    else
        cases = { { mono, none, mono, true }, { mono, none, stereo, true }, { stereo, none, stereo, true },
                  { stereo, none, mono, false } };

    int number = 0;
    for (const auto& c : cases)
    {
        ++number;
        Host h;
        auto layout = h.p.getBusesLayout();
        layout.inputBuses.getReference (0) = c.in;
        if (VisorProcessor::isKeys)
            layout.inputBuses.getReference (1) = c.side;
        layout.outputBuses.getReference (0) = c.out;

        CHECK (h.p.checkBusesLayoutSupported (layout) == c.ok, "layout %d support", number);
        if (! c.ok)
            continue;
        CHECK (h.p.setBusesLayout (layout), "layout %d not accepted", number);

        for (int bus = 0; bus < h.p.getBusCount (true); ++bus)
        {
            if (h.p.getChannelCountOfBus (true, bus) == 0)
                continue;
            h.feedBus = bus;
            h.prepare (48000.0, 512);
            h.p.loadPreset (0);
            h.set ("mix", 1.0f);
            juce::MidiBuffer chord;
            chord.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
            h.run (512, chord);
            const float peak = h.seconds (1.0, "layouts");
            CHECK (peak > 0.01f, "layout %d, voice on bus %d: silent output", number, bus);

            // bypass passes the voice through, whichever bus it is on
            h.run (512, {}, true, "bypass");
            h.run (512, {}, true, "bypass");
            auto out = h.p.getBusBuffer (h.last, false, 0);
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
            {
                float error = 0.0f;
                for (int i = 0; i < 512; ++i)
                    error = juce::jmax (error, std::abs (out.getSample (ch, i) - h.source.getSample (0, i)));
                CHECK (error < 1.0e-6f, "layout %d, bus %d: bypass is not the voice", number, bus);
            }
        }
    }
}

/** Only for VISOR Keys: the voice may move between the two input buses. */
void testSideChainSwitching()
{
    Host h;
    if (h.p.getBusCount (true) < 2)
        return;
    for (int bus : { 0, 1, 0, 1 })
    {
        h.feedBus = bus;
        h.seconds (1.0, "switching");
        h.run (512, {}, true);
        h.run (512, {}, true);
        CHECK (h.p.getBusBuffer (h.last, false, 0).getMagnitude (0, 0, 512) > 0.05f, "voice lost on bus %d", bus);
    }
}

void testState()
{
    juce::Random r (99);
    for (int round = 0; round < 40; ++round)
    {
        Host a, b;
        a.p.loadPreset (r.nextInt (numVisorPresets));
        randomise (a.p, r, 40);
        a.p.uiScale = 0.6f + 1.4f * r.nextFloat();

        juce::MemoryBlock state;
        a.p.getStateInformation (state);
        randomise (b.p, r, 40);
        b.p.setStateInformation (state.getData(), (int) state.getSize());

        const auto va = snapshot (a.p), vb = snapshot (b.p);
        for (size_t i = 0; i < va.size(); ++i)
            CHECK (std::abs (va[i] - vb[i]) < 1.0e-4f, "lost parameter %s: %f -> %f",
                   a.p.getParameters()[(int) i]->getName (40).toRawUTF8(), va[i], vb[i]);
        CHECK (a.p.currentPreset() == b.p.currentPreset(), "lost preset index");
        CHECK (std::abs (a.p.uiScale - b.p.uiScale) < 1.0e-4f, "lost UI size");

        // saving again gives the same project data
        juce::MemoryBlock again;
        b.p.getStateInformation (again);
        CHECK (state == again, "state changes on re-save");
        b.run (512, {}, false, "after restore");
    }

    Host h;
    h.p.loadPreset (3);
    const auto before = snapshot (h.p);
    const char junk[] = "not a state";
    h.p.setStateInformation (junk, (int) sizeof (junk));
    h.p.setStateInformation (nullptr, 0);
    CHECK (snapshot (h.p) == before && h.p.currentPreset() == 3, "junk state changed something");
}

void testSampleRates()
{
    Host h;
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0, 22050.0, 48000.0 })
        for (int block : { 1, 64, 1024, 4096 })
        {
            h.prepare (rate, block);
            h.seconds (block == 1 ? 0.05 : 0.3, "sample rates");
            h.p.releaseResources();
        }
    h.prepare (48000.0, 512);
    h.p.reset();
    h.seconds (0.2, "after reset");
}

void testParameterText()
{
    Host h;
    for (auto* param : h.p.getParameters())
    {
        const auto name = param->getName (64);
        CHECK (name.isNotEmpty() && param->isAutomatable(), "parameter not named or automatable");
        for (float v : { 0.0f, 0.5f, 1.0f })
        {
            const auto text = param->getText (v, 64);
            const float back = param->getValueForText (text);
            CHECK (text.isNotEmpty() && param->getText (back, 64) == text, "%s: text '%s' does not round trip", name.toRawUTF8(), text.toRawUTF8());
        }
    }
    const int modes = h.p.apvts.getParameter ("noteMode")->getAllValueStrings().size();
    CHECK (modes == (VisorProcessor::isKeys ? 3 : 2), "note mode choices: %d", modes);
    CHECK ((int) h.get ("noteMode") == (VisorProcessor::isKeys ? 2 : 0), "note mode default");
}

void testEditor()
{
    Host h;
    for (int i = 0; i < 3; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (h.p.createEditor());
        CHECK (editor != nullptr && editor->getWidth() > 0, "no editor");
        h.run (512);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        h.p.loadPreset (i * 3);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
}
}

int main()
{
    const juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("host test: %s\n", VisorProcessor::isKeys ? "VISOR Keys" : "VISOR");

    const struct { const char* name; void (*fn)(); } tests[] = {
        { "parameter text",       testParameterText },
        { "presets",              testPresets },
        { "random automation",    testRandomAutomation },
        { "bus layouts, bypass",  testLayouts },
        { "side chain switching", testSideChainSwitching },
        { "state round trip",     testState },
        { "sample rates",         testSampleRates },
        { "editor open/close",    testEditor },
    };

    for (const auto& t : tests)
    {
        const int before = failures;
        t.fn();
        std::printf ("  %-22s %s\n", t.name, failures == before ? "ok" : "FAILED");
        std::fflush (stdout);
    }

    std::printf ("worst output peak %.2f dBFS, %d failure(s)\n", juce::Decibels::gainToDecibels (worstPeak), failures);
    return failures == 0 ? 0 : 1;
}

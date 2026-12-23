// What a change of the whole sound does while playing: preset, undo, random sound and loading a session, each through the
// real processor. An audio block is forced half-way through every change (from a parameter listener), which is exactly what
// a running audio thread does now and then. Fails if any change is more than 1.3x as loud as the louder of the two sounds,
// if a note sent along with a change is lost, or if a single knob turn is held back or faded.
// Arguments: number of changes per kind (default 300), seed.
#include "PluginProcessor.h"
#include <random>

namespace
{
    constexpr int kBlock = 128, kBefore = 300, kAfter = 300;

    struct HalfWay : juce::AudioProcessorListener
    {
        std::function<void()> run; int countdown = -1;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { if (countdown > 0 && --countdown == 0 && run) run(); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    };

    struct Player
    {
        AcidSynthAudioProcessor p;
        juce::AudioBuffer<float> b { 2, kBlock };
        float block (int note = -1)
        {
            juce::MidiBuffer m;
            if (note >= 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
            p.processBlock (b, m);
            return b.getMagnitude (0, kBlock);
        }
        float blocks (int n) { float x = 0; for (int i = 0; i < n; ++i) x = juce::jmax (x, block()); return x; }
    };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const int changes = argc > 1 ? atoi (argv[1]) : 300;
    std::mt19937 g ((unsigned) (argc > 2 ? atoi (argv[2]) : 3));
    const int programs = (int) factoryPresets().size();
    int failures = 0;
#if ! ACID_HEARTBREAK
    DrumLibrary::get();
#endif

    const char* kinds[] = { "preset", "undo", "random sound", "load session" };
    for (int kind = 0; kind < 4; ++kind)
    {
        int over = 0, done = 0, caught = 0; double worst = 0; juce::String worstName;
        for (int k = 0; k < changes; ++k)
        {
            const int a = 1 + (int) (g() % (unsigned) (programs - 1)), c = 1 + (int) (g() % (unsigned) (programs - 1));
            Player pl; pl.p.prepareToPlay (44100.0, kBlock);
            juce::MemoryBlock session;
            if (kind == 3) { pl.p.loadPreset (c); pl.p.getStateInformation (session); }
            if (kind == 1) { pl.p.loadPreset (c); }
            pl.p.loadPreset (a);
            juce::MemoryBlock first; pl.p.getStateInformation (first);
            pl.block (40);
            pl.blocks (kBefore);

            HalfWay half; int midBlocks = 1 + (int) (g() % 3u); float during = 0;
            half.run = [&] { during = pl.blocks (midBlocks); ++caught; };
            // interrupt after a random one of the parameter writes this kind of change makes
            float va[P_COUNT], vc[P_COUNT]; presetToValues (factoryPresets()[(size_t) a], va); presetToValues (factoryPresets()[(size_t) c], vc);
            int differ = 0; for (int i = 0; i < P_COUNT; ++i) differ += va[i] != vc[i] ? 1 : 0;
            const int writes = kind == 0 ? (int) kSeqEnd : (kind == 2 ? 20 : juce::jmax (1, differ));
            half.countdown = 1 + (int) (g() % (unsigned) writes);
            pl.p.addListener (&half);
            if (kind == 0) pl.p.loadPreset (c);
            if (kind == 1) pl.p.undo();
            if (kind == 2) pl.p.randomizeSound();
            if (kind == 3) pl.p.setStateInformation (session.getData(), (int) session.getSize());
            pl.p.removeListener (&half);
            const float after = pl.blocks (kAfter);

            // each of the two sounds on its own, played over the same stretch of time (a later, accented step of the
            // sequencer is not a burst)
            juce::MemoryBlock target; pl.p.getStateInformation (target);
            auto alone = [&] (const juce::MemoryBlock& state)
            {
                Player ref; ref.p.setStateInformation (state.getData(), (int) state.getSize()); ref.p.prepareToPlay (44100.0, kBlock);
                ref.block (40);
                return ref.blocks (kBefore + midBlocks + kAfter);
            };
            const float loudA = alone (first), loudB = alone (target);

            const double ratio = juce::jmax (during, after) / juce::jmax (loudA, loudB, 0.05f);
            ++done;
            if (ratio > 1.3) ++over;
            if (ratio > worst) { worst = ratio; worstName = pl.p.getProgramName (a) + " -> " + (kind == 2 ? juce::String ("random") : pl.p.getProgramName (c)); }
        }
        std::printf ("%-13s %d changes (%d caught half-way): %d over 1.3x the louder sound, worst %.2fx (%s)\n", kinds[kind], done, caught, over, worst, worstName.toRawUTF8());
        failures += over;
    }

    // a note that arrives in the same block as a preset change, while another sound is still ringing, must be heard
    {
        int lost = 0;
        for (int k = 0; k < 40; ++k)
        {
            Player pl; pl.p.prepareToPlay (44100.0, kBlock);
            pl.p.loadPreset (1); pl.block (40); pl.blocks (40);
            pl.p.loadPreset (0);                              // INIT: no sequencer
            pl.block (52);
            if (pl.blocks (60) < 0.02f) ++lost;
        }
        std::printf ("note sent with a preset change: %d of 40 lost\n", lost);
        failures += lost;
    }

    // one knob is not a new sound: nothing is faded or cleared, and it applies from the next block
    {
        Player x, y; x.p.prepareToPlay (44100.0, kBlock); y.p.prepareToPlay (44100.0, kBlock);
        x.block (40); y.block (40); x.blocks (100); y.blocks (100);
        x.p.setParam (CUTOFF, 2000.0f);                          // a knob turn
        y.p.pushUndo(); y.p.setParam (CUTOFF, 2000.0f);
        bool same = true;
        for (int i = 0; i < 50; ++i) { x.block(); y.block(); for (int n = 0; n < kBlock; ++n) same &= x.b.getSample (0, n) == y.b.getSample (0, n); }
        y.p.undo(); y.block();
        const float level = y.blocks (3);
        std::printf ("knob turn: %s; undoing one knob keeps sounding: %s\n", same ? "unaffected" : "CHANGED", level > 0.02f ? "yes" : "NO");
        failures += same && level > 0.02f ? 0 : 1;
    }

    std::printf (failures == 0 ? "PASS\n" : "FAIL\n");
    return failures == 0 ? 0 : 1;
}

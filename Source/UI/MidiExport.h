#pragma once
#include <algorithm>
#include <numeric>
#include <memory>
#include "../PluginProcessor.h"
#include "TELookAndFeel.h"

// Turns the sequenced pattern into a standard MIDI file, and a small button that either drags that file straight into Logic (or the Finder,
// or any other host that accepts files) or saves it where you choose.

namespace MidiExport
{
    constexpr int kTicks = 480;                                  // ticks per quarter note

    inline juce::File tempFile (const juce::String& name)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AcidLab");
        dir.createDirectory();
        return dir.getChildFile (name);
    }

    // start of step n in ticks, with the same swing the engine plays: every second step arrives late
    inline int stepTick (int n, double stepTicks, double swing)
    {
        const double pair = std::floor (n / 2.0);
        const double t = pair * 2.0 * stepTicks + ((n & 1) ? stepTicks * (1.0 + swing) : 0.0);
        return (int) std::lround (t);
    }

    inline bool writeFile (const juce::File& file, const juce::MidiMessageSequence& seq)
    {
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (kTicks);
        mf.addTrack (seq);
        file.deleteFile();
        juce::FileOutputStream os (file);
        if (! os.openedOk()) return false;
        os.setPosition (0);
        os.truncate();
        return mf.writeTo (os);
    }

#if ! ACID_HEARTBREAK
    // The acid line: root note 36 (the same key number the drum pads start on), one 16th (or the chosen rate) per step, bars x length steps. Accents are loud, slides overlap the next
    // note (legato), ties lengthen the note before them.
    inline bool writeSynthPattern (AcidSynthAudioProcessor& proc, const juce::File& file)
    {
        const int length = std::max (1, juce::roundToInt (proc.getParam (SEQ_LENGTH)));
        const int bars   = proc.getBars();
        const double stepTicks = seqRateQuarters (juce::roundToInt (proc.getParam (SEQ_RATE))) * kTicks;
        const double swing     = (double) proc.getParam (SEQ_SWING) * 0.5;
        const double gate      = (double) proc.getParam (SEQ_GATE);
        const int total = length * bars;
        const int shift = juce::roundToInt (proc.getParam (SEQ_SHIFT));
        const int root  = 36;

        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, "ACIDsquared pattern"), 0.0);

        int  openNote = -1, openStart = 0;                       // a note that a tie or slide may still lengthen
        int  openEnd = 0, openVel = 100;

        auto flush = [&]
        {
            if (openNote < 0) return;
            seq.addEvent (juce::MidiMessage::noteOn  (1, openNote, (juce::uint8) openVel), (double) openStart);
            seq.addEvent (juce::MidiMessage::noteOff (1, openNote), (double) std::max (openEnd, openStart + 1));
            openNote = -1;
        };

        for (int n = 0; n < total; ++n)
        {
            const Step st = proc.pattern.get ((n / length) * kNumSteps + (((n % length) - shift) % length + length) % length);
            const int t0 = stepTick (n, stepTicks, swing);
            const int t1 = stepTick (n + 1, stepTicks, swing);

            if (st.tie && openNote >= 0)
            {
                openEnd = t1;                                    // hold the previous note through this step
                continue;
            }

            if (! st.gate) { flush(); continue; }

            const bool slidIn = openNote >= 0 && openEnd > t0;   // the previous step slid into this one: its note already overlaps
            if (! slidIn) flush();
            else
            {
                // legato: keep the old note sounding a little into this one, then start the new one
                seq.addEvent (juce::MidiMessage::noteOn  (1, openNote, (juce::uint8) openVel), (double) openStart);
                seq.addEvent (juce::MidiMessage::noteOff (1, openNote), (double) (t0 + 12));
                openNote = -1;
            }

            openNote  = juce::jlimit (0, 127, root + st.offset);
            openStart = t0;
            openVel   = st.accent ? 127 : 96;
            openEnd   = t0 + std::max (6, (int) std::lround ((double) (t1 - t0) * gate));
            if (st.slide) openEnd = t1 + 12;
        }
        flush();

        seq.updateMatchedPairs();
        // the loop is exactly the pattern's length: an end marker keeps Logic from trimming a quiet last step
        const int endTick = stepTick (total, stepTicks, swing);
        seq.addEvent (juce::MidiMessage::endOfTrack(), (double) endTick);
        return writeFile (file, seq);
    }

    inline juce::File makeFile (AcidSynthAudioProcessor& proc)
    {
        auto f = tempFile ("ACIDsquared pattern.mid");
        return writeSynthPattern (proc, f) ? f : juce::File();
    }
#else
    // The drum lanes: pad 1..8 on C1..G1 (the keys the plugin plays), velocity from each step's bar. Lanes of different length loop against
    // each other, so the file is as long as they take to line up again (at most four bars).
    inline bool writeDrumPattern (AcidSynthAudioProcessor& proc, const juce::File& file)
    {
        int total = 1;
        for (int p = 0; p < kNumPads; ++p)
            total = std::lcm (total, std::max (1, proc.drumPattern.length (p)));
        total = std::min (total, 64);
        if (total < 16) total = 16;

        const double stepTicks = seqRateQuarters (juce::roundToInt (proc.getParam (DR_RATE))) * kTicks;
        const double swing     = std::clamp ((double) proc.getParam (DR_SWING), 0.0, 1.0) * 0.5;

        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, "HEARTBREAK pattern"), 0.0);

        for (int p = 0; p < kNumPads; ++p)
        {
            const int len = std::max (1, proc.drumPattern.length (p));
            const int note = 36 + p;   // C1 .. G1, the keys the plugin plays
            for (int n = 0; n < total; ++n)
            {
                const int v = proc.drumPattern.get (p, n % len);
                if (v <= 0) continue;
                const int t0 = stepTick (n, stepTicks, swing);
                const int dur = std::max (12, (int) std::lround (stepTicks * 0.5));
                seq.addEvent (juce::MidiMessage::noteOn  (10, note, (juce::uint8) juce::jlimit (1, 127, v)), (double) t0);
                seq.addEvent (juce::MidiMessage::noteOff (10, note), (double) (t0 + dur));
            }
        }

        seq.updateMatchedPairs();
        seq.addEvent (juce::MidiMessage::endOfTrack(), (double) stepTick (total, stepTicks, swing));
        return writeFile (file, seq);
    }

    inline juce::File makeFile (AcidSynthAudioProcessor& proc)
    {
        auto f = tempFile ("HEARTBREAK pattern.mid");
        return writeDrumPattern (proc, f) ? f : juce::File();
    }
#endif
}

// The button: drag it onto a Logic track (or the tracks area) to drop the pattern as a MIDI region; click it to save the file somewhere.
class MidiDragButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDragButton (AcidSynthAudioProcessor& p) : proc (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Drag this into Logic to drop the pattern as a MIDI region. Click to save the .mid file instead.");
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool hot = isMouseOver() || dragging;
        g.setColour (hot ? TE::ink : TE::bg);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (TE::ink);
        g.drawRoundedRectangle (r, 4.0f, 1.5f);
        g.setColour (hot ? TE::bg : TE::ink);
        g.setFont (TE::mono (11.0f, true));
        g.drawText ("DRAG MIDI", getLocalBounds().withTrimmedLeft (14), juce::Justification::centred, false);

        // a little grip made of dots
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 2; ++x)
                g.fillEllipse (7.0f + (float) x * 4.0f, (float) getHeight() * 0.5f - 6.0f + (float) y * 5.0f, 2.2f, 2.2f);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
    void mouseDown  (const juce::MouseEvent&) override { dragging = false; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;
        repaint();

        const auto file = MidiExport::makeFile (proc);
        if (file == juce::File()) { dragging = false; return; }

        juce::Component::SafePointer<MidiDragButton> self (this);
        juce::StringArray files;
        files.add (file.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this,
            [self] { if (self != nullptr) { self->dragging = false; self->repaint(); } });
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() >= 6) return;

        const auto file = MidiExport::makeFile (proc);
        if (file == juce::File()) return;

        chooser = std::make_unique<juce::FileChooser> ("Save the pattern as a MIDI file",
                                                        juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (file.getFileName()),
                                                        "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [file] (const juce::FileChooser& fc)
                              {
                                  auto dest = fc.getResult();
                                  if (dest != juce::File()) file.copyFileTo (dest.withFileExtension ("mid"));
                              });
    }

private:
    AcidSynthAudioProcessor& proc;
    bool dragging = false;
    std::unique_ptr<juce::FileChooser> chooser;       // owned here only, so closing the window closes its dialog
};

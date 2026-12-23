#pragma once
#if ACID_HEARTBREAK
#include <algorithm>
#include <numeric>
#include <memory>
#include "MidiExport.h"

// HEARTBREAK: audio stems. Every pad's lane is rendered on its own through the whole bus (filters, distortion, delay, effects rack), as a loop that
// is as long as the lanes take to line up again (at least one bar, at most four) at the tempo the host last told us. The tail of the last hit
// wraps round to the start, so the file loops seamlessly in Logic. The stems add up to the full mix. Drag one pad's stem from its ">" button,
// or all of them at once from DRAG STEMS.

namespace StemExport
{
    inline bool padHasHits (AcidSynthAudioProcessor& proc, int pad)
    {
        if (proc.getParam (PAD1_MUTE + pad * kPadStride) > 0.5f) return false;
        for (int i = 0; i < kDrumSteps; ++i)
            if (proc.drumPattern.get (pad, i) > 0) return true;
        return false;
    }

    inline juce::String cleanName (const juce::String& s)
    {
        juce::String out;
        for (auto c : s.toUpperCase())
            if (juce::CharacterFunctions::isLetterOrDigit (c) || c == ' ') out << juce::String::charToString (c);
        out = out.trim();
        while (out.contains ("  ")) out = out.replace ("  ", " ");
        return out;
    }

    // one pad (pad >= 0), or everything at once (pad < 0)
    inline juce::File renderStem (AcidSynthAudioProcessor& proc, int pad)
    {
        const double sr = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 44100.0;
        const double bpm = proc.getHostBpm() > 1.0f ? (double) proc.getHostBpm() : 120.0;

        float live[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) live[i] = proc.getParam (i);
        HbParams hb = buildHbParams (live, live, 0.0f, live);
        hb.drums.on = true;
        hb.drums.freeRun = false;
        if (pad >= 0)
            for (int k = 0; k < kNumPads; ++k)
                if (k != pad) hb.drums.pad[k].mute = true;

        int steps = 1;
        for (int p = 0; p < kNumPads; ++p)
            steps = std::lcm (steps, std::max (1, proc.drumPattern.length (p)));
        steps = std::min (steps, 64);
        if (steps < 16) steps = 16;

        const double stepQ = seqRateQuarters (juce::roundToInt (live[DR_RATE]));
        const double loopQ = (double) steps * stepQ;
        const int len = std::max (64, (int) std::lround (loopQ * 60.0 / bpm * sr));

        auto eng = std::make_unique<HbEngine>();
        eng->prepare (sr, &proc.drumPattern);
        for (int p = 0; p < kNumPads; ++p) eng->getDrums().setUserSample (p, proc.getUserSample (p));

        HbEngine::Transport tr;
        tr.bpm = bpm; tr.playing = true; tr.havePpq = true;
        const double qPerSample = bpm / 60.0 / sr;
        const int cycles = (double) len > sr * 8.0 ? 2 : 3;               // warm up, so the tails of earlier hits are already ringing at the start

        juce::AudioBuffer<float> out (2, len);
        out.clear();
        for (int c = 0; c < cycles; ++c)
            for (int i = 0; i < len; ++i)
            {
                if (i % 256 == 0)
                {
                    tr.ppq = (double) c * loopQ + (double) i * qPerSample;
                    eng->beginBlock (hb, tr);
                }
                float l = 0.0f, r = 0.0f;
                eng->renderSample (l, r);
                if (c == cycles - 1) { out.setSample (0, i, l); out.setSample (1, i, r); }
            }

        juce::String name = "HEARTBREAK ";
        if (pad >= 0) name << juce::String (pad + 1) << " " << cleanName (proc.getPadSoundName (pad)) << " ";
        else          name << "MIX ";
        name << juce::String (juce::roundToInt (bpm)) << "bpm.wav";

        auto file = MidiExport::tempFile (name);
        file.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
        if (os == nullptr) return {};
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w == nullptr) return {};
        os.release();                                                     // the writer owns the stream now
        if (! w->writeFromAudioSampleBuffer (out, 0, len)) return {};
        w.reset();
        return file;
    }

    // one pad's single hit (no pattern): the sound as it comes out of the plugin, through the bus, with its tail
    inline juce::File renderHit (AcidSynthAudioProcessor& proc, int pad)
    {
        const double sr = proc.getSampleRate() > 1000.0 ? proc.getSampleRate() : 44100.0;
        const double bpm = 40.0;                                          // slow, so that the one hit never comes round again while we render

        float live[P_COUNT];
        for (int i = 0; i < P_COUNT; ++i) live[i] = proc.getParam (i);
        HbParams hb = buildHbParams (live, live, 0.0f, live);
        hb.drums.on = true;
        hb.drums.freeRun = false;
        for (int k = 0; k < kNumPads; ++k)
            if (k != pad) hb.drums.pad[k].mute = true;
        hb.drums.pad[pad].mute = false;

        AtomicDrumPattern one;
        one.setLength (pad, kDrumSteps);
        one.set (pad, 0, kVelAccent);

        const double stepQ = seqRateQuarters (juce::roundToInt (live[DR_RATE]));
        const double loopSecs = (double) kDrumSteps * stepQ * 60.0 / bpm;
        const int len = std::max (64, (int) std::lround (std::min (3.5, loopSecs * 0.98) * sr));

        auto eng = std::make_unique<HbEngine>();
        eng->prepare (sr, &one);
        for (int p = 0; p < kNumPads; ++p) eng->getDrums().setUserSample (p, proc.getUserSample (p));

        HbEngine::Transport tr;
        tr.bpm = bpm; tr.playing = true; tr.havePpq = true;
        const double qPerSample = bpm / 60.0 / sr;

        juce::AudioBuffer<float> out (2, len);
        out.clear();
        for (int i = 0; i < len; ++i)
        {
            if (i % 256 == 0)
            {
                tr.ppq = (double) i * qPerSample;
                eng->beginBlock (hb, tr);
            }
            float l = 0.0f, r = 0.0f;
            eng->renderSample (l, r);
            const int fadeStart = len - (int) (0.08 * sr);
            const float g = i > fadeStart ? (float) (len - i) / (float) std::max (1, len - fadeStart) : 1.0f;      // no click at the end
            out.setSample (0, i, l * g); out.setSample (1, i, r * g);
        }

        const auto name = "HEARTBREAK " + juce::String (pad + 1) + " " + cleanName (proc.getPadSoundName (pad)) + " HIT.wav";
        auto file = MidiExport::tempFile (name);
        file.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (file.createOutputStream());
        if (os == nullptr) return {};
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (w == nullptr) return {};
        os.release();
        if (! w->writeFromAudioSampleBuffer (out, 0, len)) return {};
        w.reset();
        return file;
    }

    inline juce::StringArray renderAllStems (AcidSynthAudioProcessor& proc)
    {
        juce::StringArray files;
        for (int p = 0; p < kNumPads; ++p)
            if (padHasHits (proc, p))
                if (auto f = renderStem (proc, p); f != juce::File()) files.add (f.getFullPathName());
        return files;
    }
}

// the ">" button of a pad row: a click plays the pad, a drag takes the pad's stem along
class StemTrigger : public juce::TextButton
{
public:
    std::function<void()> onStemDrag;

    void mouseDown (const juce::MouseEvent& e) override { dragged = false; juce::TextButton::mouseDown (e); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragged) return;
        juce::TextButton::mouseDrag (e);
        if (e.getDistanceFromDragStart() < 8) return;
        dragged = true;
        setState (juce::Button::buttonNormal);
        if (onStemDrag) onStemDrag();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged) { dragged = false; setState (juce::Button::buttonNormal); repaint(); return; }
        juce::TextButton::mouseUp (e);
    }

private:
    bool dragged = false;
};

// DRAG STEMS: all the pads that have hits, one audio file each (drop them on Logic's track area to get one track per stem). A click saves them in a folder.
class StemDragButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StemDragButton (AcidSynthAudioProcessor& p) : proc (p)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        setTooltip ("Drag this into Logic to drop every pad as its own audio loop (one track each). Click to save them in a folder. "
                    "To take one pad only, drag its > button.");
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
        g.drawText ("DRAG STEMS", getLocalBounds().withTrimmedLeft (14), juce::Justification::centred, false);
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
        const auto files = StemExport::renderAllStems (proc);
        if (files.isEmpty()) { dragging = false; return; }
        juce::Component::SafePointer<StemDragButton> self (this);
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this,
            [self] { if (self != nullptr) { self->dragging = false; self->repaint(); } });
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() >= 6) return;
        const auto files = StemExport::renderAllStems (proc);
        if (files.isEmpty()) return;
        chooser = std::make_unique<juce::FileChooser> ("Save the stems in a folder", juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [files] (const juce::FileChooser& fc)
                              {
                                  const auto dir = fc.getResult();
                                  if (dir == juce::File() || ! dir.isDirectory()) return;
                                  for (const auto& f : files) juce::File (f).copyFileTo (dir.getChildFile (juce::File (f).getFileName()));
                              });
    }

private:
    AcidSynthAudioProcessor& proc;
    bool dragging = false;
    std::unique_ptr<juce::FileChooser> chooser;       // owned here only, so closing the window closes its dialog
};

namespace StemExport
{
    // drag one pad's stem
    inline void dragPad (AcidSynthAudioProcessor& proc, int pad, juce::Component* source)
    {
        const auto f = renderStem (proc, pad);
        if (f == juce::File()) return;
        juce::StringArray files;
        files.add (f.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, source);
    }
}
// the two grips on every pad row: LOOP drags the pad's pattern as an audio loop, HIT drags the single drum sound
class PadDragHandle : public juce::Component, public juce::SettableTooltipClient
{
public:
    PadDragHandle() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void init (AcidSynthAudioProcessor& p, bool singleHit) { proc = &p; hit = singleHit; }

    std::function<int()> padIndex;
    std::function<void()> onGrab;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool hot = isMouseOver() || dragging;
        g.setColour (hot ? TE::ink : TE::bg);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (TE::ink);
        g.drawRoundedRectangle (r, 3.0f, 1.2f);
        g.setColour (hot ? TE::bg : TE::ink);
        g.setFont (TE::mono (9.0f, true));
        g.drawText (hit ? "HIT" : "LOOP", getLocalBounds().withTrimmedLeft (9), juce::Justification::centred, false);
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 2; ++x)
                g.fillEllipse (3.5f + (float) x * 3.0f, (float) getHeight() * 0.5f - 4.0f + (float) y * 3.5f, 1.8f, 1.8f);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
    void mouseDown  (const juce::MouseEvent&) override { dragging = false; if (onGrab) onGrab(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 6) return;
        dragging = true;
        repaint();
        if (proc == nullptr) { dragging = false; return; }
        const int pad = padIndex ? padIndex() : 0;
        const auto f = hit ? StemExport::renderHit (*proc, pad) : StemExport::renderStem (*proc, pad);
        if (f == juce::File()) { dragging = false; repaint(); return; }
        juce::StringArray files;
        files.add (f.getFullPathName());
        juce::Component::SafePointer<PadDragHandle> self (this);
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this,
            [self] { if (self != nullptr) { self->dragging = false; self->repaint(); } });
    }

private:
    AcidSynthAudioProcessor* proc = nullptr;
    bool hit = false, dragging = false;
};
#endif

#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>
#include <cstring>
#include <memory>
#include "Pages.h"
#include "Views.h"
#include "StemExport.h"

// HEARTBREAK's PADS page: an 8-pad sampler and step sequencer. Each pad plays a sound from the built-in library (280+ synthesised
// kicks, snares, hats, percussion and metal) or a sample you load yourself, and has its own 16-step lane with its own length (polymeter).

// ---------------------------------------------------------------------------------------------- the step grid
// 8 lanes of 16 steps. Each step is a bar: click or drag to set its velocity, right-click to clear, Cmd-click to flip it on or off.
class DrumGrid : public juce::Component
{
public:
    static constexpr int kRowH = 44;
    static constexpr int kStepW = 21, kGroupGap = 6;

    explicit DrumGrid (AcidSynthAudioProcessor& p) : proc (p) {}

    static int widthNeeded() { return kDrumSteps * kStepW + (kDrumSteps / 4 - 1) * kGroupGap; }

    void paint (juce::Graphics& g) override
    {
        // a dark display with one LED bar per step: the bar's height is the velocity
        g.setColour (TE::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);

        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const int len = proc.drumPattern.length (pad);
            const int playing = proc.getDrumStepPlaying (pad);

            for (int i = 0; i < kDrumSteps; ++i)
            {
                const auto r = cell (pad, i).toFloat().reduced (1.5f, 5.0f);
                const int v = proc.drumPattern.get (pad, i);
                const bool inLoop = i < len;
                const bool now = inLoop && i == playing;

                g.setColour (TE::panelLine.withAlpha (inLoop ? 0.55f : 0.22f));        // the empty slot
                g.fillRoundedRectangle (r, 2.0f);

                if (v > 0)
                {
                    const float h = juce::jmax (3.0f, r.getHeight() * (float) v / 127.0f);
                    const auto bar = r.withTop (r.getBottom() - h);
                    if (inLoop)
                    {
                        g.setColour (TE::glow.withAlpha (0.20f));                      // a soft glow round the lit part
                        g.fillRoundedRectangle (bar.expanded (1.5f), 3.0f);
                    }
                    g.setColour (inLoop ? TE::glow : TE::glow.withAlpha (0.3f));
                    g.fillRoundedRectangle (bar, 2.0f);
                    if (v >= 120 && inLoop)                                            // a full-velocity hit also gets a bright cap
                    {
                        g.setColour (TE::onPanel);
                        g.fillRect (bar.withHeight (2.0f));
                    }
                }

                if (now)                                                               // the step that is playing now
                {
                    g.setColour (TE::onPanel);
                    g.drawRoundedRectangle (r.expanded (1.5f, 3.0f), 3.0f, 1.6f);
                }
            }
        }
    }

    // a step is a bar: click or drag to set its height (the velocity). A click near the bottom, or a right-click, clears it.
    // Cmd/Ctrl-click flips a step on at a normal hit or off, without caring about the height.
    void mouseDown (const juce::MouseEvent& e) override
    {
        int pad, step;
        if (! locate (e.getPosition(), pad, step)) return;
        mode = (e.mods.isRightButtonDown() || e.mods.isPopupMenu()) ? Erase : (e.mods.isCommandDown() ? Flip : Paint);
        if (mode == Flip)
        {
            flipTo = proc.drumPattern.get (pad, step) > 0 ? 0 : kVelHit;
            proc.pushUndo (2000 + pad);
            proc.drumPattern.set (pad, step, flipTo);
            repaint();
            return;
        }
        apply (pad, step, e.getPosition().y);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        int pad, step;
        if (locate (e.getPosition(), pad, step))
            apply (pad, step, e.getPosition().y);
    }

    juce::Rectangle<int> cell (int pad, int step) const
    {
        const int x = step * kStepW + (step / 4) * kGroupGap;
        return { x, pad * kRowH, kStepW, kRowH };
    }

private:
    bool locate (juce::Point<int> p, int& pad, int& step) const
    {
        pad = juce::jlimit (0, kNumPads - 1, p.y / kRowH);
        for (int i = 0; i < kDrumSteps; ++i)
            if (cell (pad, i).expanded (kGroupGap / 2, 0).contains (p.x, cell (pad, i).getY()))
            {
                step = i;
                return true;
            }
        return false;
    }

    void apply (int pad, int step, int y)
    {
        int v = 0;
        if (mode == Flip)       v = flipTo;
        else if (mode == Paint)
        {
            const auto r = cell (pad, step).toFloat().reduced (1.5f, 5.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, (r.getBottom() - (float) y) / r.getHeight());
            v = frac < 0.07f ? 0 : juce::jlimit (6, 127, juce::roundToInt (frac * 127.0f));
        }
        if (proc.drumPattern.get (pad, step) != v)
        {
            proc.pushUndo (2000 + pad);                 // painting along one lane is a single undo step
            proc.drumPattern.set (pad, step, v);
            repaint();
        }
    }

    enum Mode { Paint, Erase, Flip };
    Mode mode = Paint;
    int flipTo = kVelHit;
    AcidSynthAudioProcessor& proc;
};

// ---------------------------------------------------------------------------------------------- the page
class DrumsPage : public PageBase,
                  public juce::FileDragAndDropTarget
{
public:
    explicit DrumsPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        on = toggle (DR_ON, "SEQUENCER");
        freeRun = toggle (DR_FREE, "FREE RUN");
        rate = choice (DR_RATE, "RATE");
        swing = add<MiniKnob> (p.apvts, (int) DR_SWING);
        level = add<MiniKnob> (p.apvts, (int) DR_LEVEL);

        randomBtn.onClick = [this] { proc.randomizeDrums(); };
        clearBtn.onClick  = [this] { proc.clearDrums(); };
        addAndMakeVisible (randomBtn);
        addAndMakeVisible (clearBtn);
        addAndMakeVisible (midiBtn);
        addAndMakeVisible (stemsBtn);

        grid = add<DrumGrid> (p);

        waveView = add<SampleView> ([this]
        {
            SampleView::Info info;
            const int smp = juce::roundToInt (proc.getParam (PAD1_SMP + selected * kPadStride));
            info.label = "PAD " + juce::String (selected + 1) + "   " + proc.getPadSoundName (selected);
            if (const float base = smp < kUserSample ? drumSampleMidi (smp) : -1.0f; base >= 0.0f)
            {
                const float shift = proc.getParam (PAD1_PIT + selected * kPadStride);
                if (std::abs (shift) >= 0.5f)               // the pad's pitch knob moves the key
                    info.label += "  >  " + juce::String (drumKeyName (base + shift));
            }
            if (smp >= kUserSample)
            {
                if (auto* u = proc.getUserSample (selected)) { info.data = u->l.data(); info.length = (int) u->l.size(); }
            }
            else
            {
                const auto& d = DrumLibrary::get().data[(size_t) juce::jlimit (0, kNumDrumSamples - 1, smp)];
                info.data = d.data(); info.length = (int) d.size();
            }
            return info;
        }, "SELECTED PAD");

        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const int b = PAD1_SMP + pad * kPadStride;
            auto& r = rows[(size_t) pad];

            r.sound = add<MenuParamButton> (p.apvts, b,
                                            [this, pad] (juce::PopupMenu& m, int cur) { buildSoundMenu (m, pad, cur); },
                                            [this, pad] (int) { return proc.getPadSoundName (pad); },
                                            [this, pad] (int id) { onSoundSpecial (pad, id); });

            r.trig.setButtonText (">");
            r.trig.onClick = [this, pad] { selected = pad; proc.triggerPad (pad); repaint(); };
            r.trig.onStemDrag = [this, pad] { selected = pad; repaint(); StemExport::dragPad (proc, pad, &rows[(size_t) pad].trig); };
            r.trig.setTooltip ("Click to play this pad. Drag it into Logic to drop this pad's loop as an audio file (a stem).");
            addAndMakeVisible (r.trig);

            for (auto* h : { &r.loopH, &r.hitH })
            {
                h->init (proc, h == &r.hitH);
                h->padIndex = [pad] { return pad; };
                h->onGrab = [this, pad] { selected = pad; repaint(); };
                addAndMakeVisible (*h);
            }
            r.loopH.setTooltip ("Drag into Logic: this pad's pattern as an audio loop (through the plug-in's filters, drive, delay and effects).");
            r.hitH.setTooltip ("Drag into Logic: this pad's single drum hit as an audio file (one-shot, with its tail).");

            r.level = add<MiniKnob> (p.apvts, b + (PAD1_LVL - PAD1_SMP));
            r.pitch = add<MiniKnob> (p.apvts, b + (PAD1_PIT - PAD1_SMP), true);
            r.decay = add<MiniKnob> (p.apvts, b + (PAD1_DEC - PAD1_SMP));
            r.pan   = add<MiniKnob> (p.apvts, b + (PAD1_PAN - PAD1_SMP), true);
            r.tone  = add<MiniKnob> (p.apvts, b + (PAD1_TONE - PAD1_SMP));
            r.drive = add<MiniKnob> (p.apvts, b + (PAD1_DRV - PAD1_SMP));

            r.choke = add<MenuParamButton> (p.apvts, b + (PAD1_CHK - PAD1_SMP),
                                            [] (juce::PopupMenu& m, int cur)
                                            {
                                                m.addItem (1, "NO CHOKE GROUP", true, cur == 0);
                                                for (int g = 1; g <= 3; ++g) m.addItem (g + 1, "CHOKE GROUP " + juce::String (g), true, cur == g);
                                            },
                                            [] (int v) { return v == 0 ? juce::String ("-") : juce::String (v); });
            r.mute = toggle (b + (PAD1_MUTE - PAD1_SMP), "M");

            r.length.setButtonText ("16");
            r.length.onClick = [this, pad] { showLengthMenu (pad); };
            addAndMakeVisible (r.length);
        }
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();

        // ---- header row
        auto head = area.removeFromTop (50);
        {
            auto h = head;
            on->setBounds      (h.removeFromLeft (110).withHeight (28).translated (0, 16));
            h.removeFromLeft (6);
            freeRun->setBounds (h.removeFromLeft (96).withHeight (28).translated (0, 16));
            h.removeFromLeft (16);
            rate->setBounds    (h.removeFromLeft (84).withHeight (40).translated (0, 8));
            h.removeFromLeft (14);
            swingLabel = h.removeFromLeft (46).withHeight (14).translated (0, 6);
            swing->setBounds (swingLabel.getX() + 8, swingLabel.getBottom() + 1, 30, 30);
            h.removeFromLeft (4);
            levelLabel = h.removeFromLeft (46).withHeight (14).translated (0, 6);
            level->setBounds (levelLabel.getX() + 8, levelLabel.getBottom() + 1, 30, 30);
            h.removeFromLeft (20);
            randomBtn.setBounds (h.removeFromLeft (84).withHeight (28).translated (0, 16));
            h.removeFromLeft (6);
            clearBtn.setBounds  (h.removeFromLeft (70).withHeight (28).translated (0, 16));
            h.removeFromLeft (8);
            midiBtn.setBounds (h.removeFromLeft (100).withHeight (28).translated (0, 16));
            h.removeFromLeft (6);
            stemsBtn.setBounds (h.removeFromLeft (108).withHeight (28).translated (0, 16));
            h.removeFromLeft (16);
            waveView->setBounds (h.withTrimmedBottom (2));                          // the selected pad's waveform fills the rest
        }

        // ---- column captions
        auto cap = area.removeFromTop (14);
        capRow = cap;

        // ---- the eight rows
        rowsTop = area.getY();
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            auto r = area.removeFromTop (DrumGrid::kRowH);
            const int kRowHalf = DrumGrid::kRowH / 2;
            auto& row = rows[(size_t) pad];

            numberCells[(size_t) pad] = r.removeFromLeft (22);
            r.removeFromLeft (2);
            row.sound->setBounds (r.removeFromLeft (128).withSizeKeepingCentre (128, 28));
            r.removeFromLeft (3);
            row.trig.setBounds (r.removeFromLeft (28).withSizeKeepingCentre (28, 28));
            r.removeFromLeft (3);
            {
                auto hc = r.removeFromLeft (38);                                  // the two grips, one above the other
                row.loopH.setBounds (hc.removeFromTop (kRowHalf).withTrimmedBottom (1).withSizeKeepingCentre (38, 19));
                row.hitH.setBounds (hc.withTrimmedTop (1).withSizeKeepingCentre (38, 19));
            }
            r.removeFromLeft (4);
            for (auto* k : { row.level, row.pitch, row.decay, row.pan, row.tone, row.drive })
            {
                auto kc = r.removeFromLeft (36);
                k->setBounds (kc.withSizeKeepingCentre (34, 34));
            }
            r.removeFromLeft (4);
            row.choke->setBounds (r.removeFromLeft (34).withSizeKeepingCentre (34, 26));
            r.removeFromLeft (2);
            row.mute->setBounds (r.removeFromLeft (30).withSizeKeepingCentre (28, 26));
            r.removeFromLeft (2);
            row.length.setBounds (r.removeFromLeft (46).withSizeKeepingCentre (46, 26));
            r.removeFromLeft (8);
            gridX = r.getX();
        }

        grid->setBounds (gridX, rowsTop, DrumGrid::widthNeeded(), DrumGrid::kRowH * kNumPads);

        area.removeFromTop (6);
        note (area.removeFromTop (14), "PLAYS WITH THE HOST TRANSPORT, OR PRESS FREE RUN.  KEYS C1-G1 PLAY PADS 1-8 LIVE.  CLICK A PAD NUMBER TO SEE ITS WAVEFORM.");
        note (area.removeFromTop (14), "EACH STEP IS A BAR: CLICK OR DRAG TO SET ITS VELOCITY. RIGHT-CLICK CLEARS, CMD-CLICK FLIPS ON OR OFF. LEN SETS EACH LANE'S LOOP LENGTH.");
        note (area.removeFromTop (14), "SOUND MENU: 280+ BUILT-IN SOUNDS BY FAMILY, OR LOAD YOUR OWN FILE, OR DROP A FILE ON A ROW.");
    }

    void paint (juce::Graphics& g) override
    {
        PageBase::paint (g);

        g.setColour (TE::grey);
        g.setFont (TE::mono (9.0f, true));
        g.drawText ("SWING", swingLabel, juce::Justification::centred, false);
        g.drawText ("LEVEL", levelLabel, juce::Justification::centred, false);

        // column captions over the knobs
        {
            const auto& r0 = rows[0];
            for (auto item : { std::make_pair (r0.level, "LVL"), std::make_pair (r0.pitch, "PIT"), std::make_pair (r0.decay, "DEC"),
                               std::make_pair (r0.pan, "PAN"), std::make_pair (r0.tone, "TONE"), std::make_pair (r0.drive, "DRV") })
                g.drawText (item.second, juce::Rectangle<int> (item.first->getX() - 4, capRow.getY(), item.first->getWidth() + 8, capRow.getHeight()), juce::Justification::centred, false);
            g.drawText ("SOUND", juce::Rectangle<int> (r0.sound->getX(), capRow.getY(), 80, capRow.getHeight()), juce::Justification::centredLeft, false);
            g.drawText ("CHK", juce::Rectangle<int> (r0.choke->getX(), capRow.getY(), r0.choke->getWidth(), capRow.getHeight()), juce::Justification::centred, false);
            g.drawText ("LEN", juce::Rectangle<int> (r0.length.getX(), capRow.getY(), r0.length.getWidth(), capRow.getHeight()), juce::Justification::centred, false);
            for (int i = 0; i < kDrumSteps; ++i)
                if (i % 4 == 0)
                    g.drawText (juce::String (i + 1), juce::Rectangle<int> (gridX + grid->cell (0, i).getX(), capRow.getY(), DrumGrid::kStepW, capRow.getHeight()), juce::Justification::centred, false);
        }

        // pad numbers; they light up when the pad is hit
        g.setFont (TE::mono (12.0f, true));
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const float flash = proc.getPadFlash (pad);
            const auto cell = numberCells[(size_t) pad].toFloat();
            // a small dark key per pad: it lights up neon when the pad is hit, and carries an outline while its waveform is showing
            const auto key = cell.withSizeKeepingCentre (22.0f, 24.0f);
            g.setColour (TE::panel);
            g.fillRoundedRectangle (key, 4.0f);
            if (flash > 0.02f)
            {
                g.setColour (TE::glow.withAlpha (juce::jlimit (0.0f, 1.0f, flash)));
                g.fillRoundedRectangle (key.reduced (1.0f), 3.0f);
            }
            if (pad == selected)
            {
                g.setColour (TE::glow);
                g.drawRoundedRectangle (key.expanded (2.0f), 5.0f, 1.4f);
            }
            g.setColour (flash > 0.5f ? TE::panel : TE::glow);
            g.drawText (juce::String (pad + 1), cell, juce::Justification::centred, false);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.x < 26 && e.y >= rowsTop)                                    // a pad number: select it
        {
            selected = juce::jlimit (0, kNumPads - 1, (e.y - rowsTop) / DrumGrid::kRowH);
            repaint();
        }
    }

    void refresh() override
    {
        waveView->repaint();
        grid->repaint();
        repaint (0, rowsTop, 24, DrumGrid::kRowH * kNumPads);                        // pad number flashes
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            auto& r = rows[(size_t) pad];
            r.sound->refreshText();                                                  // a loaded file's name
            const auto len = juce::String (proc.drumPattern.length (pad));
            if (r.length.getButtonText() != len) r.length.setButtonText (len);
        }
    }

    // ---- dropping an audio file on a row loads it into that pad
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (const auto& f : files)
            if (isAudioFile (juce::File (f))) return true;
        return false;
    }

    void filesDropped (const juce::StringArray& files, int, int y) override
    {
        const int pad = juce::jlimit (0, kNumPads - 1, (y - rowsTop) / DrumGrid::kRowH);
        for (const auto& f : files)
            if (isAudioFile (juce::File (f)) && proc.loadUserSample (pad, juce::File (f)))
                return;
    }

private:
    static bool isAudioFile (const juce::File& f)
    {
        const auto ext = f.getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg" || ext == ".m4a" || ext == ".caf";
    }

    static juce::String soundLabel (int i)
    {
        const auto key = drumSampleKey (i);
        return key.empty() ? juce::String (drumSampleName (i)) : juce::String (drumSampleName (i)) + "   (" + key + ")";
    }

    void buildSoundMenu (juce::PopupMenu& m, int pad, int cur)
    {
        selected = pad;
        for (int c = 0; c < kNumDrumCategories; ++c)
        {
            // family menu: sounds without a group first, then one sub-menu per group (KICK > HOUSE, TECHNO ...)
            juce::PopupMenu sub;
            std::vector<std::string> groups;
            for (int i = 0; i < kNumDrumSamples; ++i)
            {
                if (drumSampleCategory (i) != kDrumCategories[c]) continue;
                const auto g = drumSampleGroup (i);
                if (g.empty()) sub.addItem (i + 1, soundLabel (i), true, i == cur);
                else if (std::find (groups.begin(), groups.end(), g) == groups.end()) groups.push_back (g);
            }
            for (const auto& g : groups)
            {
                juce::PopupMenu gm;
                for (int i = 0; i < kNumDrumSamples; ++i)
                    if (drumSampleCategory (i) == kDrumCategories[c] && drumSampleGroup (i) == g)
                        gm.addItem (i + 1, soundLabel (i), true, i == cur);
                sub.addSubMenu (juce::String (g), gm);
            }
            m.addSubMenu (kDrumCategories[c], sub);
        }
        m.addSeparator();
        m.addItem (kUserSample + 1, "YOUR SAMPLE: " + (proc.hasUserSample (pad) ? proc.getPadSoundName (pad) : juce::String ("EMPTY")),
                   proc.hasUserSample (pad), cur == kUserSample);
        m.addItem (10001, "LOAD A FILE...");
        m.addItem (10002, "CLEAR YOUR SAMPLE", proc.hasUserSample (pad));
    }

    void onSoundSpecial (int pad, int id)
    {
        if (id == 10002) { proc.clearUserSample (pad); return; }
        if (id != 10001) return;

        chooser = std::make_unique<juce::FileChooser> ("Load a sample into pad " + juce::String (pad + 1), juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf");
        juce::Component::SafePointer<DrumsPage> self (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [self, pad] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (self != nullptr && f.existsAsFile())
                                      self->proc.loadUserSample (pad, f);
                              });
    }

    void showLengthMenu (int pad)
    {
        juce::PopupMenu m;
        const int cur = proc.drumPattern.length (pad);
        for (int n = 1; n <= kDrumSteps; ++n)
            m.addItem (n, juce::String (n) + (n == 16 ? "  (FULL BAR)" : (n == 12 ? "  (TRIPLET FEEL)" : "")), true, n == cur);

        juce::Component::SafePointer<DrumsPage> self (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rows[(size_t) pad].length).withParentComponent (findParentComponentOfClass<juce::AudioProcessorEditor>()),
                         [self, pad] (int id) { if (self != nullptr && id > 0) { self->proc.drumPattern.setLength (pad, id); self->grid->repaint(); } });
    }

    struct Row
    {
        MenuParamButton* sound = nullptr;
        StemTrigger trig;
        PadDragHandle loopH, hitH;
        MiniKnob *level = nullptr, *pitch = nullptr, *decay = nullptr, *pan = nullptr, *tone = nullptr, *drive = nullptr;
        MenuParamButton* choke = nullptr;
        ToggleWidget* mute = nullptr;
        juce::TextButton length;
    };

    std::array<Row, kNumPads> rows;
    std::array<juce::Rectangle<int>, kNumPads> numberCells {};
    ToggleWidget *on = nullptr, *freeRun = nullptr;
    ChoiceWidget *rate = nullptr;
    SampleView* waveView = nullptr;
    int selected = 0;
    MiniKnob *swing = nullptr, *level = nullptr;
    juce::TextButton randomBtn { "RANDOM" }, clearBtn { "CLEAR" };
    MidiDragButton midiBtn { proc };
    StemDragButton stemsBtn { proc };
    DrumGrid* grid = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> swingLabel, levelLabel, capRow;
    int rowsTop = 0, gridX = 0;
};

#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>
#include <cstring>
#include <memory>
#include "Pages.h"
#include "Views.h"

// HEARTBREAK's PADS page: an 8-pad sampler and step sequencer. Each pad plays a sound from the built-in library (280+ synthesised
// kicks, snares, hats, percussion and metal) or a sample you load yourself, and has its own 16-step lane with its own length (polymeter).

// ---------------------------------------------------------------------------------------------- the step grid
// 8 lanes of 16 steps. Click a step to cycle off / hit / accent, drag to paint, right-click to clear.
class DrumGrid : public juce::Component
{
public:
    static constexpr int kRowH = 44;
    static constexpr int kStepW = 21, kGroupGap = 6;

    explicit DrumGrid (AcidSynthAudioProcessor& p) : proc (p) {}

    static int widthNeeded() { return kDrumSteps * kStepW + (kDrumSteps / 4 - 1) * kGroupGap; }

    void paint (juce::Graphics& g) override
    {
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const int len = proc.drumPattern.length (pad);
            const int playing = proc.getDrumStepPlaying (pad);

            for (int i = 0; i < kDrumSteps; ++i)
            {
                const auto r = cell (pad, i).toFloat().reduced (1.5f, 5.0f);
                const int v = proc.drumPattern.get (pad, i);
                const bool inLoop = i < len;

                if (v == 0)
                {
                    g.setColour (inLoop ? TE::key : TE::bg);
                    g.fillRoundedRectangle (r, 3.0f);
                    g.setColour (inLoop ? TE::line : TE::line.withAlpha (0.5f));
                    g.drawRoundedRectangle (r, 3.0f, 1.0f);
                }
                else
                {
                    g.setColour (inLoop ? TE::ink : TE::ink.withAlpha (0.35f));
                    g.fillRoundedRectangle (r, 3.0f);
                    if (v == 2)                                   // accent: a body-coloured dot
                    {
                        g.setColour (TE::bg);
                        g.fillEllipse (r.getCentreX() - 2.5f, r.getCentreY() - 2.5f, 5.0f, 5.0f);
                    }
                }

                if (inLoop && i == playing)                       // the step that is playing now
                {
                    g.setColour (TE::ink);
                    g.drawRoundedRectangle (r.expanded (1.5f, 3.0f), 4.0f, 2.2f);
                }
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int pad, step;
        if (! locate (e.getPosition(), pad, step)) return;

        if (e.mods.isRightButtonDown() || e.mods.isPopupMenu())
            paintValue = 0;
        else
            paintValue = (proc.drumPattern.get (pad, step) + 1) % 3;      // off -> hit -> accent -> off

        apply (pad, step);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        int pad, step;
        if (locate (e.getPosition(), pad, step))
            apply (pad, step);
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

    void apply (int pad, int step)
    {
        if (proc.drumPattern.get (pad, step) != paintValue)
        {
            proc.drumPattern.set (pad, step, paintValue);
            repaint();
        }
    }

    AcidSynthAudioProcessor& proc;
    int paintValue = 1;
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

        grid = add<DrumGrid> (p);

        waveView = add<SampleView> ([this]
        {
            SampleView::Info info;
            const int smp = juce::roundToInt (proc.getParam (PAD1_SMP + selected * kPadStride));
            info.label = "PAD " + juce::String (selected + 1) + "   " + proc.getPadSoundName (selected);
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
            addAndMakeVisible (r.trig);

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
            auto& row = rows[(size_t) pad];

            numberCells[(size_t) pad] = r.removeFromLeft (22);
            r.removeFromLeft (2);
            row.sound->setBounds (r.removeFromLeft (142).withSizeKeepingCentre (142, 28));
            r.removeFromLeft (3);
            row.trig.setBounds (r.removeFromLeft (28).withSizeKeepingCentre (28, 28));
            r.removeFromLeft (6);
            for (auto* k : { row.level, row.pitch, row.decay, row.pan, row.tone, row.drive })
            {
                auto kc = r.removeFromLeft (38);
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
        note (area.removeFromTop (14), "CLICK A STEP: HIT, THEN ACCENT. RIGHT-CLICK CLEARS. LEN SETS EACH LANE'S LOOP LENGTH FOR POLYRHYTHMS.");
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
            if (pad == selected)                                           // the pad whose waveform is showing
            {
                g.setColour (TE::ink.withAlpha (0.18f));
                g.fillRoundedRectangle (cell.withSizeKeepingCentre (22.0f, 24.0f), 4.0f);
            }
            if (flash > 0.02f)
            {
                g.setColour (TE::ink.withAlpha (juce::jlimit (0.0f, 1.0f, flash)));
                g.fillRoundedRectangle (cell.withSizeKeepingCentre (18.0f, 18.0f), 3.0f);
                g.setColour (flash > 0.5f ? TE::bg : TE::num);
            }
            else
                g.setColour (TE::num);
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
                if (g.empty()) sub.addItem (i + 1, drumSampleName (i), true, i == cur);
                else if (std::find (groups.begin(), groups.end(), g) == groups.end()) groups.push_back (g);
            }
            for (const auto& g : groups)
            {
                juce::PopupMenu gm;
                for (int i = 0; i < kNumDrumSamples; ++i)
                    if (drumSampleCategory (i) == kDrumCategories[c] && drumSampleGroup (i) == g)
                        gm.addItem (i + 1, drumSampleName (i), true, i == cur);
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
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rows[(size_t) pad].length),
                         [self, pad] (int id) { if (self != nullptr && id > 0) { self->proc.drumPattern.setLength (pad, id); self->grid->repaint(); } });
    }

    struct Row
    {
        MenuParamButton* sound = nullptr;
        juce::TextButton trig;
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
    DrumGrid* grid = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> swingLabel, levelLabel, capRow;
    int rowsTop = 0, gridX = 0;
};

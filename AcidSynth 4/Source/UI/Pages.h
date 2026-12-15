#pragma once
#include <array>
#include <memory>
#include <utility>
#include <vector>
#include "Widgets.h"
#include "Views.h"

// The five pages of the interface. Every control is bound to a parameter of the shared table,
// so everything on every page is automatable in the host.

class PageBase : public juce::Component
{
public:
    explicit PageBase (AcidSynthAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        g.setColour (TE::grey);
        g.setFont (TE::mono (10.0f, true));
        for (const auto& l : labels)
            g.drawText (l.second, l.first, juce::Justification::centredLeft, false);

        g.setFont (TE::mono (10.0f));
        for (const auto& n : notes)
            g.drawText (n.second, n.first, juce::Justification::centredLeft, false);
    }

    virtual void refresh() {}   // called ~30 times a second while the page is showing

protected:
    template <typename T, typename... Args>
    T* add (Args&&... args)
    {
        auto c = std::make_unique<T> (std::forward<Args> (args)...);
        T* r = c.get();
        addAndMakeVisible (*r);
        owned.push_back (std::move (c));
        return r;
    }

    KnobWidget*   knob (int idx, const juce::String& text, bool bipolar = false) { return add<KnobWidget> (proc.apvts, idx, text, bipolar); }
    ChoiceWidget* choice (int idx, const juce::String& text) { return add<ChoiceWidget> (proc.apvts, idx, text); }
    ToggleWidget* toggle (int idx, const juce::String& text, bool ink = false) { return add<ToggleWidget> (proc.apvts, idx, text, ink); }
    BarWidget*    bar (int idx, int textWidth = 48) { return add<BarWidget> (proc.apvts, idx, textWidth); }

    void label (juce::Rectangle<int> r, const juce::String& t) { labels.push_back ({ r, t }); }
    void note (juce::Rectangle<int> r, const juce::String& t) { notes.push_back ({ r, t }); }

    // standard cells
    static constexpr int kKnobW = 84, kKnobH = 96;

    AcidSynthAudioProcessor& proc;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels, notes;
};

// ====================================================================== OSC
class OscPage : public PageBase
{
public:
    explicit OscPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        for (int k = 0; k < 3; ++k)
        {
            const int b = O1_WAVE + k * (O2_WAVE - O1_WAVE);
            wave[k]  = choice (b + (O1_WAVE - O1_WAVE), "WAVE");
            level[k] = knob (b + (O1_LEVEL - O1_WAVE), "LEVEL");
            oct[k]   = knob (b + (O1_OCT - O1_WAVE),   "OCT", true);
            semi[k]  = knob (b + (O1_SEMI - O1_WAVE),  "SEMI", true);
            fine[k]  = knob (b + (O1_FINE - O1_WAVE),  "FINE", true);
            pw[k]    = knob (b + (O1_PW - O1_WAVE),    "PULSE");
        }

        view = add<WaveView> (p);
        noise = knob (NOISE, "NOISE");        fm21 = knob (FM21, "FM 2>1");       fm32 = knob (FM32, "FM 3>2");      fmEnv = knob (FM_ENV, "FM ENV");
        unison = knob (UNISON, "UNISON");     detune = knob (UNI_DETUNE, "DETUNE"); spread = knob (UNI_SPREAD, "SPREAD"); glide = knob (GLIDE, "GLIDE");
        tune = knob (TUNING, "TUNE", true);   penv = knob (PENV_AMT, "P.ENV", true); ptime = knob (PENV_TIME, "P.TIME");   vol = knob (VOLUME, "LEVEL");
    }

    void resized() override
    {
        labels.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (520);
        area.removeFromLeft (16);
        auto right = area;

        for (int k = 0; k < 3; ++k)
        {
            auto row = left.removeFromTop (kKnobH + 22);
            label (row.removeFromTop (16), "OSCILLATOR " + juce::String (k + 1));
            wave[k]->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
            for (auto* c : { level[k], oct[k], semi[k], fine[k], pw[k] })
                c->setBounds (row.removeFromLeft (kKnobW));
            left.removeFromTop (6);
        }

        label (right.removeFromTop (16), "MIX / FM / UNISON / PITCH");
        view->setBounds (right.removeFromTop (100));
        right.removeFromTop (8);

        const int cw = right.getWidth() / 4;
        for (auto row : { std::array<KnobWidget*, 4> { noise, fm21, fm32, fmEnv },
                          std::array<KnobWidget*, 4> { unison, detune, spread, glide },
                          std::array<KnobWidget*, 4> { tune, penv, ptime, vol } })
        {
            auto r = right.removeFromTop (kKnobH);
            for (auto* c : row) c->setBounds (r.removeFromLeft (cw));
        }
    }

    void refresh() override { view->repaint(); }

private:
    std::array<ChoiceWidget*, 3> wave {};
    std::array<KnobWidget*, 3> level {}, oct {}, semi {}, fine {}, pw {};
    WaveView* view = nullptr;
    KnobWidget *noise, *fm21, *fm32, *fmEnv, *unison, *detune, *spread, *glide, *tune, *penv, *ptime, *vol;
};

// ====================================================================== FILTER
class FilterPage : public PageBase
{
public:
    explicit FilterPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        response = add<FilterView> (p);
        type = choice (F_TYPE, "TYPE");
        cutoff = knob (CUTOFF, "CUTOFF");   reso = knob (RESO, "RESO");   envAmt = knob (ENV_AMT, "ENV AMT", true);
        keyTrack = knob (KEY_TRACK, "KEY TRK"); accent = knob (ACCENT, "ACCENT");

        type2 = choice (F2_TYPE, "TYPE");
        cutoff2 = knob (F2_CUTOFF, "CUTOFF");   reso2 = knob (F2_RESO, "RESO");   env2 = knob (F2_ENV, "ENV AMT", true);
        mix2 = knob (F2_MIX, "MIX");            route2 = choice (F2_ROUTE, "ROUTING");

        fenv = add<EnvelopeView> (p, (int) FE_A, (int) FE_D, (int) FE_S, (int) FE_R, "FILTER ENVELOPE", [&p] { return p.engine.getUiFilterEnv(); });
        aenv = add<EnvelopeView> (p, (int) AE_A, (int) AE_D, (int) AE_S, (int) AE_R, "AMP ENVELOPE",    [&p] { return p.engine.getUiAmpEnv(); });

        const int f[4] = { FE_A, FE_D, FE_S, FE_R }, a[4] = { AE_A, AE_D, AE_S, AE_R };
        const char* names[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        for (int i = 0; i < 4; ++i) { fk[(size_t) i] = knob (f[i], names[i]); ak[(size_t) i] = knob (a[i], names[i]); }
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (520);
        area.removeFromLeft (16);
        auto right = area;

        label (left.removeFromTop (16), "FILTER RESPONSE");
        response->setBounds (left.removeFromTop (150));
        left.removeFromTop (6);

        label (left.removeFromTop (16), "FILTER 1");
        auto row = left.removeFromTop (kKnobH);
        type->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
        for (auto* c : { cutoff, reso, envAmt, keyTrack, accent })
            c->setBounds (row.removeFromLeft (kKnobW));

        left.removeFromTop (4);
        label (left.removeFromTop (16), "FILTER 2   MIX AT ZERO = BYPASSED");
        auto row2 = left.removeFromTop (kKnobH);
        type2->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
        for (auto* c : { cutoff2, reso2, env2, mix2 })
            c->setBounds (row2.removeFromLeft (kKnobW));
        route2->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));

        left.removeFromTop (6);
        note (left.removeFromTop (13), "SERIAL = FILTER 2 EATS FILTER 1.  PARALLEL = BOTH EAT THE OSCILLATORS.");
        note (left.removeFromTop (13), "ON COMB / VOWEL / RINGMOD / SHIFT THE CUTOFF IS THE PITCH OF THE EFFECT.");

        auto place = [&] (const char* title, EnvelopeView* v, std::array<KnobWidget*, 4>& k)
        {
            label (right.removeFromTop (16), title);
            v->setBounds (right.removeFromTop (118));
            right.removeFromTop (4);
            auto r = right.removeFromTop (kKnobH);
            const int cw = r.getWidth() / 4;
            for (auto* c : k) c->setBounds (r.removeFromLeft (cw));
            right.removeFromTop (8);
        };
        place ("FILTER ENVELOPE", fenv, fk);
        place ("AMP ENVELOPE", aenv, ak);
    }

    void refresh() override { response->repaint(); fenv->repaint(); aenv->repaint(); }

private:
    FilterView* response = nullptr;
    ChoiceWidget *type = nullptr, *type2 = nullptr, *route2 = nullptr;
    KnobWidget *cutoff, *reso, *envAmt, *keyTrack, *accent, *cutoff2, *reso2, *env2, *mix2;
    EnvelopeView *fenv = nullptr, *aenv = nullptr;
    std::array<KnobWidget*, 4> fk {}, ak {};
};

// ====================================================================== MOD: two LFOs + modulation matrix
class ModPage : public PageBase
{
public:
    explicit ModPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        for (int i = 0; i < 2; ++i)
        {
            const int b = i == 0 ? (int) L1_SHAPE : (int) L2_SHAPE;
            lfoView[(size_t) i] = add<LfoView> (p, i);
            shape[(size_t) i] = choice (b + (L1_SHAPE - L1_SHAPE), "SHAPE");
            dest[(size_t) i]  = choice (b + (L1_DEST - L1_SHAPE),  "TARGET");
            rate[(size_t) i]  = knob (b + (L1_RATE - L1_SHAPE), "RATE");
            divChoice[(size_t) i]   = choice (b + (L1_DIV - L1_SHAPE), "SYNC DIV");
            sync[(size_t) i]  = toggle (b + (L1_SYNC - L1_SHAPE), "TEMPO SYNC");
            depth[(size_t) i] = knob (b + (L1_DEPTH - L1_SHAPE), "DEPTH");
        }

        for (int m = 0; m < kNumMatrixSlots; ++m)
        {
            const int b = MX1_SRC + m * 3;
            src[(size_t) m] = add<MenuParamButton> (p.apvts, b,
                                                    [this] (juce::PopupMenu& menu, int cur) { buildMatrixMenu (menu, true, cur); },
                                                    [this] (int v) { return matrixText (v, true); });
            dst[(size_t) m] = add<MenuParamButton> (p.apvts, b + 1,
                                                    [this] (juce::PopupMenu& menu, int cur) { buildMatrixMenu (menu, false, cur); },
                                                    [this] (int v) { return matrixText (v, false); });
            amt[(size_t) m] = bar (b + 2, 44);
        }
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (440);
        area.removeFromLeft (20);
        auto right = area;

        for (int i = 0; i < 2; ++i)
        {
            label (left.removeFromTop (16), "LFO " + juce::String (i + 1));
            auto row = left.removeFromTop (92);
            lfoView[(size_t) i]->setBounds (row.removeFromLeft (250));
            row.removeFromLeft (8);
            shape[(size_t) i]->setBounds (row.removeFromLeft (84).withHeight (40).translated (0, 6));
            dest[(size_t) i]->setBounds (row.removeFromLeft (84).withHeight (40).translated (0, 6));
            left.removeFromTop (4);

            auto row2 = left.removeFromTop (kKnobH);
            rate[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW));
            divChoice[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
            sync[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW).withHeight (28).translated (4, 24));
            depth[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW));
            left.removeFromTop (14);
        }

        label (right.removeFromTop (16), "MODULATION MATRIX");
        auto head = right.removeFromTop (14);
        label (head.removeFromLeft (156), "SOURCE");
        label (head.removeFromLeft (140), "TARGET");
        label (head, "AMOUNT");

        for (int m = 0; m < kNumMatrixSlots; ++m)
        {
            auto row = right.removeFromTop (42);
            src[(size_t) m]->setBounds (row.removeFromLeft (150).withHeight (26).translated (0, 8));
            row.removeFromLeft (6);
            dst[(size_t) m]->setBounds (row.removeFromLeft (134).withHeight (26).translated (0, 8));
            row.removeFromLeft (6);
            amt[(size_t) m]->setBounds (row.withHeight (26).translated (0, 8));
        }

        right.removeFromTop (8);
        note (right.removeFromTop (14), "SOURCE = A MACRO (TOP RIGHT, DOUBLE-CLICK ITS NAME TO RENAME) OR ANY KNOB.");
        note (right.removeFromTop (14), "TARGET MOVES BY AMOUNT x SOURCE. A KNOB CAN DRIVE ANOTHER KNOB.");
    }

    void refresh() override
    {
        lfoView[0]->repaint(); lfoView[1]->repaint();
        for (int m = 0; m < kNumMatrixSlots; ++m) { src[(size_t) m]->refreshText(); dst[(size_t) m]->refreshText(); }   // macro names can change
    }

private:
    // choice list of the source parameter: OFF, MACRO 1-4, then the knob names (the target list is the same without the macros)
    static const juce::StringArray& matrixNames()
    {
        static const juce::StringArray n = juce::StringArray::fromTokens (kSpecs[MX1_SRC].choices, "|", "");
        return n;
    }

    void buildMatrixMenu (juce::PopupMenu& menu, bool source, int cur)
    {
        const auto& n = matrixNames();
        const int first = source ? 5 : 1;                       // choice index of the first knob name
        menu.addItem (1, "OFF", true, cur == 0);
        if (source)
        {
            juce::PopupMenu macros;
            for (int k = 1; k <= kNumMacros; ++k)
                macros.addItem (k + 1, "MACRO " + juce::String (k) + "   " + proc.getMacroName (k - 1), true, cur == k);
            menu.addSubMenu ("MACROS", macros);
        }
        int pos = 0;
        for (const auto& grp : kMapGroups)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < grp.count; ++i, ++pos)
                sub.addItem (first + pos + 1, n[5 + pos], true, cur == first + pos);
            menu.addSubMenu (grp.name, sub);
        }
    }

    juce::String matrixText (int v, bool source) const
    {
        const auto& n = matrixNames();
        if (v <= 0) return "OFF";
        if (source && v <= kNumMacros) return "M" + juce::String (v) + " " + proc.getMacroName (v - 1);
        return n[juce::jlimit (5, n.size() - 1, source ? v : v + 4)];
    }

    std::array<LfoView*, 2> lfoView {};
    std::array<ChoiceWidget*, 2> shape {}, dest {}, divChoice {};
    std::array<KnobWidget*, 2> rate {}, depth {};
    std::array<ToggleWidget*, 2> sync {};
    std::array<MenuParamButton*, kNumMatrixSlots> src {}, dst {};
    std::array<BarWidget*, kNumMatrixSlots> amt {};
};

// ====================================================================== FX: distortion, delay and the four-slot effects rack
class FxPage : public PageBase
{
public:
    explicit FxPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        curve = add<DistortionView> (p);
        dtype = choice (D_TYPE, "TYPE");
        drive = knob (D_DRIVE, "DRIVE");   dmix = knob (D_MIX, "MIX");

        dtime = choice (DLY_TIME, "TIME");
        dlyMix = knob (DLY_MIX, "MIX");    fb = knob (DLY_FB, "FEEDBACK");   tone = knob (DLY_TONE, "TONE");

        for (int k = 0; k < kNumFxSlots; ++k)
        {
            const int b = FX1_TYPE + k * kFxStride;
            slotType[(size_t) k] = choice (b, "SLOT " + juce::String (k + 1));
            slotMix[(size_t) k]  = knob (b + 1, "MIX");
            for (int j = 0; j < 3; ++j)
                slotParam[(size_t) k][(size_t) j] = knob (b + 2 + j, "P" + juce::String (j + 1));
        }
        updateSlotCaptions (true);
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (372);
        area.removeFromLeft (24);
        auto right = area;

        label (left.removeFromTop (16), "DISTORTION");
        curve->setBounds (left.removeFromTop (150));
        left.removeFromTop (6);
        auto row = left.removeFromTop (kKnobH);
        dtype->setBounds (row.removeFromLeft (kKnobW + 16).withHeight (40).translated (0, 16));
        drive->setBounds (row.removeFromLeft (kKnobW));
        dmix->setBounds (row.removeFromLeft (kKnobW));
        left.removeFromTop (8);

        label (left.removeFromTop (16), "PING-PONG DELAY");
        auto r2 = left.removeFromTop (kKnobH);
        dtime->setBounds (r2.removeFromLeft (kKnobW + 16).withHeight (40).translated (0, 16));
        dlyMix->setBounds (r2.removeFromLeft (kKnobW));
        fb->setBounds (r2.removeFromLeft (kKnobW));
        tone->setBounds (r2.removeFromLeft (kKnobW));
        left.removeFromTop (8);
        note (left.removeFromTop (14), "DRIVE ALSO RESPONDS TO THE LFO AND TO ACCENTS.");
        note (left.removeFromTop (14), "THE DELAY IS SYNCED TO THE HOST TEMPO.");

        label (right.removeFromTop (16), "EFFECTS RACK   THE SIGNAL RUNS 1 > 2 > 3 > 4");
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto r = right.removeFromTop (kKnobH + 2);
            slotType[(size_t) k]->setBounds (r.removeFromLeft (136).withHeight (40).translated (0, 16).withTrimmedRight (10));
            slotMix[(size_t) k]->setBounds (r.removeFromLeft (kKnobW));
            for (int j = 0; j < 3; ++j)
                slotParam[(size_t) k][(size_t) j]->setBounds (r.removeFromLeft (kKnobW));
        }
        right.removeFromTop (2);
        note (right.removeFromTop (14), "CHORUS FLANGER PHASER TREMOLO AUTOPAN REVERB BITCRUSH");
        note (right.removeFromTop (14), "COMPRESS EQ DJ FILTER RINGMOD FREQ SHIFT WIDENER STUTTER");
        note (right.removeFromTop (14), "TRANCE GATE TAPE DUB ECHO PITCH WAVESHAPE LO-FI TRANSIENT COMB PUMP");
    }

    void refresh() override { curve->repaint(); updateSlotCaptions (false); }

private:
    // the three knobs of each slot take the names of whatever effect is loaded there
    void updateSlotCaptions (bool force)
    {
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            const int type = juce::roundToInt (proc.getParam (FX1_TYPE + k * kFxStride));
            if (! force && type == lastType[(size_t) k]) continue;
            lastType[(size_t) k] = type;

            slotMix[(size_t) k]->setCaption (type == 0 ? "-" : "MIX");
            slotMix[(size_t) k]->setAlpha (type == 0 ? 0.35f : 1.0f);
            for (int j = 0; j < 3; ++j)
            {
                slotParam[(size_t) k][(size_t) j]->setCaption (type == 0 ? "-" : juce::String (dsp::fx::paramLabel (type, j)));
                slotParam[(size_t) k][(size_t) j]->setAlpha (type == 0 ? 0.35f : 1.0f);
            }
        }
    }

    DistortionView* curve = nullptr;
    ChoiceWidget *dtype = nullptr, *dtime = nullptr;
    KnobWidget *drive, *dmix, *dlyMix, *fb, *tone;
    std::array<ChoiceWidget*, kNumFxSlots> slotType {};
    std::array<KnobWidget*, kNumFxSlots> slotMix {};
    std::array<std::array<KnobWidget*, 3>, kNumFxSlots> slotParam {};
    std::array<int, kNumFxSlots> lastType { -1, -1, -1, -1 };
};

// ====================================================================== SEQ: sequencer, generator, pattern grid with cutoff locks
class SeqPage : public PageBase
{
public:
    explicit SeqPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        seqOn = toggle (SEQ_ON, "SEQ");  latch = toggle (SEQ_LATCH, "LATCH");  retrig = toggle (SEQ_RETRIG, "RETRIG");
        rate = choice (SEQ_RATE, "RATE");
        length = knob (SEQ_LENGTH, "LENGTH");  swing = knob (SEQ_SWING, "SWING");  gate = knob (SEQ_GATE, "GATE");  evolve = knob (SEQ_EVOLVE, "EVOLVE");

        mode = choice (GEN_MODE, "MODE");
        hits = knob (GEN_HITS, "HITS");  rot = knob (GEN_ROT, "ROTATE");
        density = knob (GEN_DENSITY, "DENSITY");  accents = knob (GEN_ACCENT, "ACCENTS");  slides = knob (GEN_SLIDE, "SLIDES");  locks = knob (GEN_LOCKS, "LOCKS");
        scale = choice (GEN_SCALE, "SCALE");  range = choice (GEN_RANGE, "RANGE");

        randomBtn.onClick = [this] { proc.randomizePattern(); syncFromPattern(); };
        mutateBtn.onClick = [this] { proc.mutatePattern();    syncFromPattern(); };
        addAndMakeVisible (randomBtn);
        addAndMakeVisible (mutateBtn);

        for (int i = 0; i < kNumSteps; ++i) setupColumn (i);
        syncFromPattern();
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();

        // ---- sequencer row
        label (area.removeFromTop (16), "SEQUENCER");
        {
            auto row = area.removeFromTop (kKnobH - 10);
            auto toggles = row.removeFromLeft (kKnobW);
            for (auto* t : { seqOn, latch, retrig })
            {
                t->setBounds (toggles.removeFromTop (26).withTrimmedRight (10));
                toggles.removeFromTop (4);
            }
            rate->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 8));
            for (auto* c : { length, swing, gate, evolve })
                c->setBounds (row.removeFromLeft (kKnobW));

            row.removeFromLeft (20);
            note (row.removeFromTop (14), "SEQ ON: THE KEY YOU HOLD IS THE ROOT NOTE.");
            note (row.removeFromTop (14), "EVOLVE: THE PATTERN MUTATES ITSELF EVERY CYCLE.");
            note (row.removeFromTop (14), "LOCKS: PER-STEP CUTOFF OFFSETS (LANE BELOW THE GRID).");
        }

        // ---- generator row
        label (area.removeFromTop (16), "GENERATOR");
        {
            auto row = area.removeFromTop (kKnobH - 10);
            mode->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 8));
            for (auto* c : { hits, rot, density, accents, slides, locks })
                c->setBounds (row.removeFromLeft (kKnobW - 8));
            row.removeFromLeft (8);

            auto combos = row.removeFromLeft (kKnobW + 8);
            scale->setBounds (combos.removeFromTop (44));
            range->setBounds (combos.removeFromTop (44));

            auto buttons = row.removeFromLeft (110);
            randomBtn.setBounds (buttons.removeFromTop (30).withTrimmedLeft (8));
            buttons.removeFromTop (8);
            mutateBtn.setBounds (buttons.removeFromTop (30).withTrimmedLeft (8));
        }

        // ---- pattern grid: 16 columns in 4 groups of 4
        label (area.removeFromTop (18), "PATTERN   (EUCLID MODE USES HITS + ROTATE, LENGTH SETS THE LOOP)");
        {
            const int gap = 14;
            const int cw  = (area.getWidth() - 3 * gap) / kNumSteps;
            int x = area.getX() + (area.getWidth() - (kNumSteps * cw + 3 * gap)) / 2;

            for (int i = 0; i < kNumSteps; ++i)
            {
                if (i > 0 && i % 4 == 0) x += gap;
                auto col = juce::Rectangle<int> (x, area.getY(), cw, area.getHeight());
                x += cw;

                ledBounds[(size_t) i] = col.removeFromTop (16);
                auto lockArea = col.removeFromBottom (22);
                auto keys = col.removeFromBottom (104);

                auto& c = columns[(size_t) i];
                c.offset.setBounds (col.withTrimmedBottom (4).reduced (1, 0));
                c.gate.setBounds   (keys.removeFromTop (30).reduced (1, 0));
                keys.removeFromTop (4);
                c.accent.setBounds (keys.removeFromTop (22).reduced (1, 0));
                keys.removeFromTop (4);
                c.slide.setBounds  (keys.removeFromTop (22).reduced (1, 0));
                keys.removeFromTop (4);
                c.tie.setBounds    (keys.removeFromTop (22).reduced (1, 0));
                c.lock.setBounds   (lockArea.reduced (0, 2));
            }
            lockLabel = juce::Rectangle<int> (area.getX(), area.getBottom() - 22, 0, 0);
        }
    }

    void paint (juce::Graphics& g) override
    {
        PageBase::paint (g);

        const int shownStep = proc.engine.getUiStep();
        const int len = juce::roundToInt (proc.getParam (SEQ_LENGTH));

        for (int i = 0; i < kNumSteps; ++i)
        {
            const auto c = ledBounds[(size_t) i].toFloat().getCentre();
            const float d = 7.0f;

            if (i >= len)
            {
                g.setColour (TE::line);
                g.drawEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d, 1.0f);
            }
            else if (i == shownStep)
            {
                // the playing step: a ring round a dot, so it reads differently from the filled gate dots
                g.setColour (TE::accent);
                g.drawEllipse (c.x - d * 0.5f - 2.5f, c.y - d * 0.5f - 2.5f, d + 5.0f, d + 5.0f, 2.0f);
                g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
            }
            else
            {
                g.setColour (proc.pattern.steps[(size_t) i].gate.load() ? TE::ink : TE::line);
                g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
            }
        }
    }

    void refresh() override
    {
        syncFromPattern();      // picks up generator results, evolve and state loaded by the host
        repaint();
    }

private:
    struct StepColumn
    {
        juce::Slider offset { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
        juce::ToggleButton gate, accent, slide, tie;
        juce::Slider lock { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    };

    void setupColumn (int i)
    {
        auto& c = columns[(size_t) i];

        c.offset.setRange (-12.0, 36.0, 1.0);
        c.offset.setDoubleClickReturnValue (true, 0.0);
        c.offset.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 44, 14);
        c.offset.textFromValueFunction = [] (double v) { return (v > 0.0 ? "+" : "") + juce::String ((int) v); };
        c.offset.valueFromTextFunction = [] (const juce::String& t) { return (double) t.getIntValue(); };
        c.offset.onValueChange = [this, i] { writeStep (i); };
        addAndMakeVisible (c.offset);

        // per-step cutoff lock, in quarter octaves
        c.lock.setRange (-12.0, 12.0, 1.0);
        c.lock.setDoubleClickReturnValue (true, 0.0);
        c.lock.onValueChange = [this, i] { writeStep (i); };
        addAndMakeVisible (c.lock);

        const bool first = (i == 0);
        auto prep = [&] (juce::ToggleButton& b, const char* text, bool ink)
        {
            b.setButtonText (first ? text : "");
            b.getProperties().set ("ink", ink);
            b.onClick = [this, i] { writeStep (i); };
            addAndMakeVisible (b);
        };
        prep (c.gate,   "GATE",  false);
        prep (c.accent, "ACC",   true);
        prep (c.slide,  "SLIDE", true);
        prep (c.tie,    "TIE",   true);
    }

    void writeStep (int i)
    {
        if (updating) return;
        const auto& c = columns[(size_t) i];
        Step s;
        s.offset = juce::roundToInt (c.offset.getValue());
        s.gate   = c.gate.getToggleState();
        s.accent = c.accent.getToggleState();
        s.slide  = c.slide.getToggleState();
        s.tie    = c.tie.getToggleState();
        s.cut    = juce::roundToInt (c.lock.getValue());
        proc.pattern.set (i, s);
    }

    void syncFromPattern()
    {
        updating = true;
        for (int i = 0; i < kNumSteps; ++i)
        {
            auto& c = columns[(size_t) i];
            const auto s = proc.pattern.get (i);

            if (! c.offset.isMouseButtonDown()) c.offset.setValue ((double) s.offset, juce::dontSendNotification);
            if (! c.lock.isMouseButtonDown())   c.lock.setValue ((double) s.cut, juce::dontSendNotification);

            c.gate.setToggleState   (s.gate,   juce::dontSendNotification);
            c.accent.setToggleState (s.accent, juce::dontSendNotification);
            c.slide.setToggleState  (s.slide,  juce::dontSendNotification);
            c.tie.setToggleState    (s.tie,    juce::dontSendNotification);
        }
        updating = false;
    }

    ToggleWidget *seqOn = nullptr, *latch = nullptr, *retrig = nullptr;
    ChoiceWidget *rate = nullptr, *mode = nullptr, *scale = nullptr, *range = nullptr;
    KnobWidget *length, *swing, *gate, *evolve, *hits, *rot, *density, *accents, *slides, *locks;
    juce::TextButton randomBtn { "RANDOM" }, mutateBtn { "MUTATE" };

    std::array<StepColumn, kNumSteps> columns;
    std::array<juce::Rectangle<int>, kNumSteps> ledBounds;
    juce::Rectangle<int> lockLabel;
    bool updating = false;
};

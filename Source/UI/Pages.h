#pragma once
#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "Widgets.h"
#include "Views.h"
#include "MidiExport.h"

// The pages of the interface (the synth and the drum machine each use their own set). Every control is bound to a parameter of the shared table,
// so everything on every page is automatable in the host.

class PageBase : public juce::Component
{
public:
    explicit PageBase (AcidSynthAudioProcessor& p) : proc (p) {}

    // the quiet shapes behind the sections (in page coordinates): the background lives in the gaps between them
    const std::vector<juce::Rectangle<int>>& getDecks() const { return decks; }

    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < decks.size(); ++i)
            Skins::current().drawDeck (g, decks[i], (int) i);

        g.setFont (TE::mono (10.0f, true));
        for (const auto& l : labels)
        {
            g.setColour (TE::grey);
            g.drawText (l.second, l.first, juce::Justification::centredLeft, false);

            // section titles (wide ones) trail off into a hairline, so every group reads as a block
            if (l.first.getWidth() > 200)
            {
                const int tw = juce::GlyphArrangement::getStringWidthInt (TE::mono (10.0f, true), l.second) + 10;
                g.setColour (TE::line.withAlpha (0.55f));
                g.fillRect (juce::Rectangle<int> (l.first.getX() + tw, l.first.getCentreY(), juce::jmax (0, l.first.getWidth() - tw), 1));
            }
        }

        g.setFont (TE::mono (10.0f));
        g.setColour (TE::grey);                       // (the hints must not inherit whatever was drawn last)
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
    void deck (juce::Rectangle<int> r) { if (TE::pixelUi) decks.push_back (r); }

    // a new section: its deck, its title inside it, and the room left for its controls
    juce::Rectangle<int> section (juce::Rectangle<int> r, const juce::String& title)
    {
        deck (r);
        r = r.reduced (4, 0).withTrimmedTop (4);
        label (r.removeFromTop (18).withTrimmedLeft (4), title);
        return r;
    }

    // standard cells
    static constexpr int kKnobW = 84, kKnobH = 96;

    AcidSynthAudioProcessor& proc;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels, notes;
    std::vector<juce::Rectangle<int>> decks;
};

#if ! ACID_HEARTBREAK
// ====================================================================== OSC (+ the sampler, which sits in the same place as the oscillators)
class OscPage : public PageBase,
                public juce::FileDragAndDropTarget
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
            pw[k]    = knob (b + (O1_PW - O1_WAVE),    "PW/WARP");

            // step through the wave list: previous / next (wrapping around), and a random wave
            const int idx = b;
            auto step = [this, idx] (int d)
            {
                const int n = (int) juce::StringArray::fromTokens (kSpecs[idx].choices, "|", "").size();
                const int cur = juce::roundToInt (proc.getParam (idx));
                proc.beginGesture (idx);
                proc.setParam (idx, (float) (((cur + d) % n + n) % n));
                proc.endGesture (idx);
            };
            auto& prev = arrows[(size_t) k * 3];  auto& next = arrows[(size_t) k * 3 + 1];  auto& rnd = arrows[(size_t) k * 3 + 2];
            prev.setButtonText ("<");  next.setButtonText (">");  rnd.setButtonText ("RND");
            prev.setTooltip ("Previous wave");  next.setTooltip ("Next wave");  rnd.setTooltip ("A random wave from the library");
            prev.onClick = [step] { step (-1); };
            next.onClick = [step] { step (1); };
            rnd.onClick  = [this, idx]
            {
                const int n = (int) juce::StringArray::fromTokens (kSpecs[idx].choices, "|", "").size();
                proc.beginGesture (idx);
                proc.setParam (idx, (float) juce::Random::getSystemRandom().nextInt (n));
                proc.endGesture (idx);
            };
            prev.setTooltip ("The previous wave in the list.");  next.setTooltip ("The next wave in the list.");  rnd.setTooltip ("A random wave from the library.");
            for (int j = 0; j < 3; ++j) addAndMakeVisible (arrows[(size_t) k * 3 + (size_t) j]);
        }

        // sampler: a built-in sound or your own file, played at pitch from the keyboard or the sequencer
        smpSound = add<MenuParamButton> (p.apvts, (int) SMP_SND,
                                         [this] (juce::PopupMenu& m, int cur) { buildSoundMenu (m, cur); },
                                         [this] (int v) { return v >= kUserSample ? proc.getSynthSampleName() : juce::String (drumSampleName (v)); },
                                         [this] (int id) { onSoundSpecial (id); });
        smpLevel = knob (SMP_LEVEL, "LEVEL");
        smpRoot  = knob (SMP_ROOT, "ROOT");
        smpSemi  = knob (SMP_SEMI, "SEMI", true);
        smpFine  = knob (SMP_FINE, "FINE", true);
        smpStart = knob (SMP_START, "START");
        smpLoop  = toggle (SMP_LOOP, "LOOP");
        polyT    = toggle (POLY, "CHORDS");
        loadBtn.onClick = [this] { chooseFile(); };
        addAndMakeVisible (loadBtn);
        clearBtn.onClick = [this] { proc.clearSynthSample(); };
        addAndMakeVisible (clearBtn);
        loadBtn.setTooltip ("Load your own sound into the sampler, or drop a file here.");
        clearBtn.setTooltip ("Forget your own sample.");

        smpView = add<SampleView> ([this]
        {
            SampleView::Info info;
            const int smp = juce::roundToInt (proc.getParam (SMP_SND));
            info.start = proc.getParam (SMP_START);
            if (smp >= kUserSample)
            {
                if (auto* u = proc.getSynthSampleData()) { info.data = u->l.data(); info.length = (int) u->l.size(); }
                info.label = proc.getSynthSampleName();
            }
            else
            {
                const auto& d = DrumLibrary::get().data[(size_t) juce::jlimit (0, kNumDrumSamples - 1, smp)];
                info.data = d.data(); info.length = (int) d.size();
                info.label = drumSampleName (smp);
            }
            return info;
        }, "SAMPLER   WAVEFORM");

        view = add<WaveView> (p);
        noise = knob (NOISE, "NOISE");        fm21 = knob (FM21, "FM 2>1");       fm32 = knob (FM32, "FM 3>2");      fmEnv = knob (FM_ENV, "FM ENV");
        unison = knob (UNISON, "UNISON");     detune = knob (UNI_DETUNE, "DETUNE"); spread = knob (UNI_SPREAD, "SPREAD"); glide = knob (GLIDE, "GLIDE");
        analog = knob (ANALOG, "ANALOG");
        velo = knob (VELO, "VELO");           bend = knob (BEND, "BEND");
        tune = knob (TUNING, "TUNE", true);   penv = knob (PENV_AMT, "P.ENV", true); ptime = knob (PENV_TIME, "P.TIME");   vol = knob (VOLUME, "LEVEL");
    }

    void resized() override
    {
        labels.clear(); notes.clear(); decks.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (520);
        area.removeFromLeft (12);
        auto right = area;

        // three oscillators and the sampler: four decks of the same shape
        const int rowH = kKnobH + 18, gap = 12;
        for (int k = 0; k < 3; ++k)
        {
            auto row = section (left.removeFromTop (rowH), "OSCILLATOR " + juce::String (k + 1)).withHeight (kKnobH - 4);
            {
                auto col = row.removeFromLeft (kKnobW);
                wave[k]->setBounds (col.withHeight (40).translated (0, 12));
                auto ar = col.withTrimmedTop (56).withHeight (22).withTrimmedLeft (4).withTrimmedRight (2);
                arrows[(size_t) k * 3].setBounds (ar.removeFromLeft (24));
                ar.removeFromLeft (2);
                arrows[(size_t) k * 3 + 1].setBounds (ar.removeFromLeft (24));
                ar.removeFromLeft (2);
                arrows[(size_t) k * 3 + 2].setBounds (ar);
            }
            for (auto* c : { level[k], oct[k], semi[k], fine[k], pw[k] })
                c->setBounds (row.removeFromLeft (kKnobW));
            left.removeFromTop (gap);
        }
        {
            auto row = section (left.removeFromTop (rowH), "SAMPLER").withHeight (kKnobH - 4);
            auto first = row.removeFromLeft (kKnobW + 36);
            smpSound->setBounds (first.withHeight (28).translated (0, 8).withTrimmedRight (6));
            auto under = first.withTrimmedTop (42).withHeight (24);
            loadBtn.setBounds (under.removeFromLeft (38));
            under.removeFromLeft (1);
            clearBtn.setBounds (under.removeFromLeft (42));
            under.removeFromLeft (1);
            smpLoop->setBounds (under.removeFromLeft (38));
            for (auto* c : { smpLevel, smpRoot, smpSemi, smpFine, smpStart })
                c->setBounds (row.removeFromLeft (75));
        }

        auto mix = section (right.removeFromTop (400), "MIX / FM / UNISON / PITCH");
        view->setBounds (mix.removeFromTop (80));
        mix.removeFromTop (4);
        const int cell = mix.getWidth() / 5;
        for (auto row : { std::array<KnobWidget*, 5> { noise, fm21, fm32, fmEnv, velo },          // five to a row
                          std::array<KnobWidget*, 5> { tune, penv, ptime, vol, bend },
                          std::array<KnobWidget*, 5> { unison, detune, spread, glide, analog } })
        {
            auto r = mix.removeFromTop (89);
            for (auto* c : row) c->setBounds (r.removeFromLeft (cell));
        }
        polyT->setBounds (mix.removeFromTop (24).removeFromLeft (110));

        right.removeFromTop (gap);
        smpView->setBounds (right.removeFromTop (80));
    }

    void refresh() override
    {
        view->repaint(); smpView->repaint(); smpSound->refreshText();
        for (int k = 0; k < 3; ++k)                                          // a silent oscillator's knobs step back
        {
            const float strength = proc.getParam (O1_LEVEL + k * (O2_WAVE - O1_WAVE)) <= 0.0f ? 0.55f : 1.0f;
            for (auto* c : { level[k], oct[k], semi[k], fine[k], pw[k] }) c->setStrength (strength);
        }
    }

    // ---- drop an audio file anywhere on the page to load it into the sampler
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (const auto& f : files) if (isAudioFile (juce::File (f))) return true;
        return false;
    }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        for (const auto& f : files)
            if (isAudioFile (juce::File (f)) && proc.loadSynthSample (juce::File (f))) return;
    }

private:
    static bool isAudioFile (const juce::File& f)
    {
        const auto ext = f.getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg" || ext == ".m4a" || ext == ".caf";
    }

    // the built-in sounds by family (and group inside a family), then your own file
    void buildSoundMenu (juce::PopupMenu& m, int cur)
    {
        for (int c = 0; c < kNumDrumCategories; ++c)
        {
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
        m.addItem (kUserSample + 1, "YOUR FILE: " + (proc.hasSynthSample() ? proc.getSynthSampleName() : juce::String ("NONE")), proc.hasSynthSample(), cur == kUserSample);
        m.addItem (10001, "LOAD A FILE...");
        m.addItem (10002, "CLEAR YOUR FILE", proc.hasSynthSample());
    }

    void onSoundSpecial (int id)
    {
        if (id == 10001) chooseFile();
        else if (id == 10002) proc.clearSynthSample();
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample into the sampler", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf");
        juce::Component::SafePointer<OscPage> self (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [self] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (self != nullptr && f.existsAsFile()) self->proc.loadSynthSample (f);
                              });
    }

    std::array<ChoiceWidget*, 3> wave {};
    std::array<juce::TextButton, 9> arrows;     // per oscillator: previous, next, random wave
    std::array<KnobWidget*, 3> level {}, oct {}, semi {}, fine {}, pw {};
    MenuParamButton* smpSound = nullptr;
    KnobWidget *smpLevel = nullptr, *smpRoot = nullptr, *smpSemi = nullptr, *smpFine = nullptr, *smpStart = nullptr;
    ToggleWidget* smpLoop = nullptr;
    ToggleWidget* polyT = nullptr;
    juce::TextButton loadBtn { "LOAD" }, clearBtn { "CLEAR" };
    SampleView* smpView = nullptr;
    std::unique_ptr<juce::FileChooser> chooser;
    WaveView* view = nullptr;
    KnobWidget *noise, *fm21, *fm32, *fmEnv, *unison, *detune, *spread, *glide, *tune, *penv, *ptime, *vol, *analog, *velo, *bend;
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

        for (auto* c : { cutoff, reso, envAmt, accent, fk[1] }) c->setStar (true);      // the five that make the sound
    }

    void resized() override
    {
        labels.clear(); notes.clear(); decks.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (520);
        area.removeFromLeft (12);
        auto right = area;
        const int gap = 12;

        response->setBounds (section (left.removeFromTop (162), "FILTER RESPONSE").withHeight (132));
        left.removeFromTop (gap);

        {
            auto row = section (left.removeFromTop (166), "FILTER 1").withHeight (136);
            auto first = row.removeFromLeft (kKnobW);
            type->setBounds (first.removeFromTop (40).translated (0, 2));
            keyTrack->setBounds (first.withTrimmedTop (8).reduced (8, 0));
            const int cell = row.getWidth() / 4;
            for (auto* c : { cutoff, reso, envAmt, accent })
                c->setBounds (row.removeFromLeft (cell));
        }
        left.removeFromTop (gap);

        {
            auto row2 = section (left.removeFromTop (140), "FILTER 2").withTrimmedTop (8).withHeight (kKnobH);
            type2->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
            for (auto* c : { cutoff2, reso2, env2, mix2 })
                c->setBounds (row2.removeFromLeft (kKnobW));
            route2->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
        }

        {
            auto r = section (right.removeFromTop (248), "FILTER ENVELOPE");
            fenv->setBounds (r.removeFromTop (100));
            r.removeFromTop (4);
            auto row = r.removeFromTop (118);
            const int other = (row.getWidth() - 132) / 3;
            for (int i = 0; i < 4; ++i)                                             // DECAY is the big one
                fk[(size_t) i]->setBounds (row.removeFromLeft (i == 1 ? 132 : other).withSizeKeepingCentre (i == 1 ? 132 : other, i == 1 ? 118 : kKnobH));
        }
        right.removeFromTop (gap);
        {
            auto r = section (right.removeFromTop (232), "AMP ENVELOPE");
            aenv->setBounds (r.removeFromTop (104));
            r.removeFromTop (4);
            auto row = r.removeFromTop (kKnobH);
            const int cw = row.getWidth() / 4;
            for (auto* c : ak) c->setBounds (row.removeFromLeft (cw));
        }
    }

    void refresh() override
    {
        response->repaint(); fenv->repaint(); aenv->repaint();
        const float strength = proc.getParam (F2_MIX) <= 0.0f ? 0.55f : 1.0f;       // filter 2 is bypassed: its knobs step back
        for (auto* c : { cutoff2, reso2, env2, mix2 }) c->setStrength (strength);
    }

private:
    FilterView* response = nullptr;
    ChoiceWidget *type = nullptr, *type2 = nullptr, *route2 = nullptr;
    KnobWidget *cutoff, *reso, *envAmt, *keyTrack, *accent, *cutoff2, *reso2, *env2, *mix2;
    EnvelopeView *fenv = nullptr, *aenv = nullptr;
    std::array<KnobWidget*, 4> fk {}, ak {};
};

#else
// ====================================================================== FILTER (HEARTBREAK: the two bus filters, which treat all eight pads together)
class FilterPage : public PageBase
{
public:
    explicit FilterPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        response = add<FilterView> (p);
        type = choice (F_TYPE, "TYPE");
        cutoff = knob (CUTOFF, "CUTOFF");   reso = knob (RESO, "RESO");   mix = knob (F_MIX, "MIX");

        type2 = choice (F2_TYPE, "TYPE");
        cutoff2 = knob (F2_CUTOFF, "CUTOFF");   reso2 = knob (F2_RESO, "RESO");   mix2 = knob (F2_MIX, "MIX");
        route2 = choice (F2_ROUTE, "ROUTING");
    }

    void resized() override
    {
        labels.clear(); notes.clear();
        auto area = getLocalBounds();
        label (area.removeFromTop (16), "BUS FILTER RESPONSE");
        response->setBounds (area.removeFromTop (190));
        area.removeFromTop (10);

        auto cols = area.removeFromTop (kKnobH + 22);
        auto a = cols.removeFromLeft (cols.getWidth() / 2 - 10);
        cols.removeFromLeft (20);
        auto b = cols;

        label (a.removeFromTop (16), "FILTER 1   MIX AT ZERO = BYPASSED");
        type->setBounds (a.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
        for (auto* c : { cutoff, reso, mix }) c->setBounds (a.removeFromLeft (kKnobW));

        label (b.removeFromTop (16), "FILTER 2   MIX AT ZERO = BYPASSED");
        type2->setBounds (b.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
        for (auto* c : { cutoff2, reso2, mix2 }) c->setBounds (b.removeFromLeft (kKnobW));
        route2->setBounds (b.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));

        area.removeFromTop (6);
        note (area.removeFromTop (14), "THE FILTERS SIT AFTER ALL EIGHT PADS. SERIAL = FILTER 2 EATS FILTER 1.  PARALLEL = BOTH EAT THE DRY DRUMS.");
        note (area.removeFromTop (14), "ON COMB / VOWEL / RINGMOD / SHIFT THE CUTOFF IS THE PITCH OF THE EFFECT.  A LFO ON THE MOD PAGE CAN SWEEP THE CUTOFF.");
        note (area.removeFromTop (14), "TRY THE LFO ON CUTOFF WITH A BAND-PASS OR A COMB FOR A RHYTHMIC FILTER SWEEP LOCKED TO THE TEMPO.");
    }

    void refresh() override { response->repaint(); }

private:
    FilterView* response = nullptr;
    ChoiceWidget *type = nullptr, *type2 = nullptr, *route2 = nullptr;
    KnobWidget *cutoff, *reso, *mix, *cutoff2, *reso2, *mix2;
};

#endif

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

#if ACID_HEARTBREAK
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
            auto row = right.removeFromTop (26);                         // sixteen slots share the page
            src[(size_t) m]->setBounds (row.removeFromLeft (150).withHeight (22).translated (0, 2));
            row.removeFromLeft (6);
            dst[(size_t) m]->setBounds (row.removeFromLeft (134).withHeight (22).translated (0, 2));
            row.removeFromLeft (6);
            amt[(size_t) m]->setBounds (row.withHeight (22).translated (0, 2));
        }

        right.removeFromTop (6);
#if ACID_HEARTBREAK
        note (right.removeFromTop (14), "SOURCE = A MACRO (DOUBLE-CLICK ITS NAME TO RENAME) OR ANY KNOB.");
#else
        note (right.removeFromTop (14), "SOURCE = A MACRO (DOUBLE-CLICK ITS NAME TO RENAME), ANY KNOB, OR LIVE.");
#endif
        note (right.removeFromTop (14), "TARGET MOVES BY AMOUNT x SOURCE. A KNOB CAN DRIVE ANOTHER KNOB.");
    }

#else
    void resized() override
    {
        labels.clear(); notes.clear(); decks.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (440);
        area.removeFromLeft (12);
        auto right = area;

        for (int i = 0; i < 2; ++i)
        {
            auto s = section (left.removeFromTop (240), "LFO " + juce::String (i + 1)).withTrimmedTop (4);
            auto row = s.removeFromTop (100);
            lfoView[(size_t) i]->setBounds (row.removeFromLeft (250));
            row.removeFromLeft (8);
            shape[(size_t) i]->setBounds (row.removeFromLeft (84).withHeight (40).translated (0, 6));
            dest[(size_t) i]->setBounds (row.removeFromLeft (84).withHeight (40).translated (0, 6));
            s.removeFromTop (8);

            auto row2 = s.removeFromTop (kKnobH);
            rate[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW));
            divChoice[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW).withHeight (40).translated (0, 16));
            sync[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW).withHeight (28).translated (4, 24));
            depth[(size_t) i]->setBounds (row2.removeFromLeft (kKnobW));
            left.removeFromTop (12);
        }

        auto m2 = section (right.removeFromTop (492), "MODULATION MATRIX").reduced (2, 0);
        auto head = m2.removeFromTop (14);
        label (head.removeFromLeft (156), "SOURCE");
        label (head.removeFromLeft (140), "TARGET");
        label (head, "AMOUNT");
        m2.removeFromTop (6);

        for (int m = 0; m < kNumMatrixSlots; ++m)
        {
            auto row = m2.removeFromTop (27);                            // sixteen slots share the page
            src[(size_t) m]->setBounds (row.removeFromLeft (150).withHeight (22).translated (0, 2));
            row.removeFromLeft (6);
            dst[(size_t) m]->setBounds (row.removeFromLeft (134).withHeight (22).translated (0, 2));
            row.removeFromLeft (6);
            amt[(size_t) m]->setBounds (row.withHeight (22).translated (0, 2));
        }
    }
#endif

    void refresh() override
    {
        lfoView[0]->repaint(); lfoView[1]->repaint();
        for (int m = 0; m < kNumMatrixSlots; ++m) { src[(size_t) m]->refreshText(); dst[(size_t) m]->refreshText(); }   // macro names can change
    }

private:
    // choice list of the source parameter: OFF, the macros, then the knob names (the target list is the same without the macros)
    static const juce::StringArray& matrixNames()
    {
        static const juce::StringArray n = juce::StringArray::fromTokens (kSpecs[MX1_SRC].choices, "|", "");
        return n;
    }

    void buildMatrixMenu (juce::PopupMenu& menu, bool source, int cur)
    {
        const auto& n = matrixNames();
        const int first = source ? 1 + kNumMacros : 1;           // choice index of the first knob name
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
                sub.addItem (first + pos + 1, n[1 + kNumMacros + pos], true, cur == first + pos);
            menu.addSubMenu (grp.name, sub);
        }
#if ! ACID_HEARTBREAK
        if (source)
        {
            juce::PopupMenu live;                                   // these move while you play
            for (int k = 0; k < kNumLiveSources; ++k)
                live.addItem (kFirstLiveSrc + k + 1, n[kFirstLiveSrc + k], true, cur == kFirstLiveSrc + k);
            menu.addSubMenu ("LIVE", live);
        }
#endif
    }

    juce::String matrixText (int v, bool source) const
    {
        const auto& n = matrixNames();
        if (v <= 0) return "OFF";
        if (source && v <= kNumMacros) return "M" + juce::String (v) + " " + proc.getMacroName (v - 1);
        return n[juce::jlimit (1 + kNumMacros, n.size() - 1, source ? v : v + kNumMacros)];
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
            grip[(size_t) k] = add<SlotGrip> (proc.apvts, k, kRackRow);
            slotType[(size_t) k] = choice (b, "SLOT " + juce::String (k + 1));
            slotMix[(size_t) k]  = knob (b + 1, "MIX");
            for (int j = 0; j < 3; ++j)
                slotParam[(size_t) k][(size_t) j] = knob (b + 2 + j, "P" + juce::String (j + 1));
        }
        updateSlotCaptions (true);
    }

#if ACID_HEARTBREAK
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
#if ACID_HEARTBREAK
        note (left.removeFromTop (14), "THE BUS EFFECTS PROCESS ALL EIGHT PADS TOGETHER.");
#else
        note (left.removeFromTop (14), "DRIVE ALSO RESPONDS TO THE LFO AND TO ACCENTS.");
#endif
        note (left.removeFromTop (14), "THE DELAY IS SYNCED TO THE HOST TEMPO.");

        label (right.removeFromTop (16), "EFFECTS RACK   THE SIGNAL RUNS 1 > 2 > 3 > 4   DRAG THE GRIP TO REORDER");
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto r = right.removeFromTop (kKnobH + 2);
            grip[(size_t) k]->setBounds (r.removeFromLeft (26).withHeight (60).translated (0, 14));
            slotType[(size_t) k]->setBounds (r.removeFromLeft (136).withHeight (40).translated (0, 16).withTrimmedRight (10));
            slotMix[(size_t) k]->setBounds (r.removeFromLeft (kKnobW));
            for (int j = 0; j < 3; ++j)
                slotParam[(size_t) k][(size_t) j]->setBounds (r.removeFromLeft (kKnobW));
        }
        right.removeFromTop (2);
        note (right.removeFromTop (14), "CHORUS FLANGER PHASER TREMOLO AUTOPAN REVERB BITCRUSH");
        note (right.removeFromTop (14), "COMPRESS EQ DJ FILTER RINGMOD FREQ SHIFT WIDENER STUTTER");
        note (right.removeFromTop (14), "TRANCE GATE TAPE DUB ECHO PITCH WAVESHAPE LO-FI TRANSIENT COMB PUMP EROSION");
    }

#else
    void resized() override
    {
        labels.clear(); notes.clear(); decks.clear();
        auto area = getLocalBounds();
        auto left = area.removeFromLeft (372);
        area.removeFromLeft (12);
        auto right = area;

        {
            auto s = section (left.removeFromTop (312), "DISTORTION");
            curve->setBounds (s.removeFromTop (180));
            s.removeFromTop (6);
            auto row = s.removeFromTop (kKnobH);
            dtype->setBounds (row.removeFromLeft (kKnobW + 16).withHeight (40).translated (0, 16));
            drive->setBounds (row.removeFromLeft (kKnobW));
            dmix->setBounds (row.removeFromLeft (kKnobW));
        }
        left.removeFromTop (12);
        {
            auto s = section (left.removeFromTop (168), "PING-PONG DELAY").withTrimmedTop (22);
            auto r2 = s.removeFromTop (kKnobH);
            dtime->setBounds (r2.removeFromLeft (kKnobW + 16).withHeight (40).translated (0, 16));
            dlyMix->setBounds (r2.removeFromLeft (kKnobW));
            fb->setBounds (r2.removeFromLeft (kKnobW));
            tone->setBounds (r2.removeFromLeft (kKnobW));
        }

        auto rack = section (right.removeFromTop (492), "EFFECTS RACK").withTrimmedTop (6);
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            auto r = rack.removeFromTop (kRackRow).withTrimmedTop (6).withHeight (kKnobH);
            grip[(size_t) k]->setBounds (r.removeFromLeft (26).withHeight (60).translated (0, 14));
            slotType[(size_t) k]->setBounds (r.removeFromLeft (136).withHeight (40).translated (0, 16).withTrimmedRight (10));
            slotMix[(size_t) k]->setBounds (r.removeFromLeft (kKnobW));
            for (int j = 0; j < 3; ++j)
                slotParam[(size_t) k][(size_t) j]->setBounds (r.removeFromLeft (kKnobW));
        }
    }
#endif

    void refresh() override { curve->repaint(); updateSlotCaptions (false); }

private:
    // an empty slot's knobs step back (their captions stay readable)
    static void fade (KnobWidget& k, bool off)
    {
        if (TE::pixelUi) k.setStrength (off ? 0.55f : 1.0f);
        else             k.setAlpha (off ? 0.35f : 1.0f);
    }

    static constexpr int kRackRow = ACID_HEARTBREAK ? kKnobH + 2 : 112;

    // the three knobs of each slot take the names of whatever effect is loaded there
    void updateSlotCaptions (bool force)
    {
        for (int k = 0; k < kNumFxSlots; ++k)
        {
            const int type = juce::roundToInt (proc.getParam (FX1_TYPE + k * kFxStride));
            if (! force && type == lastType[(size_t) k]) continue;
            lastType[(size_t) k] = type;

            slotMix[(size_t) k]->setCaption (type == 0 ? "-" : "MIX");
            fade (*slotMix[(size_t) k], type == 0);
            for (int j = 0; j < 3; ++j)
            {
                slotParam[(size_t) k][(size_t) j]->setCaption (type == 0 ? "-" : juce::String (dsp::fx::paramLabel (type, j)));
                fade (*slotParam[(size_t) k][(size_t) j], type == 0);
            }
        }
    }

    DistortionView* curve = nullptr;
    ChoiceWidget *dtype = nullptr, *dtime = nullptr;
    KnobWidget *drive, *dmix, *dlyMix, *fb, *tone;
    std::array<SlotGrip*, kNumFxSlots> grip {};
    std::array<ChoiceWidget*, kNumFxSlots> slotType {};
    std::array<KnobWidget*, kNumFxSlots> slotMix {};
    std::array<std::array<KnobWidget*, 3>, kNumFxSlots> slotParam {};
    std::array<int, kNumFxSlots> lastType { -1, -1, -1, -1 };
};

#if ! ACID_HEARTBREAK
// ====================================================================== SEQ: sequencer, generator, pattern grid with cutoff locks
class SeqPage : public PageBase
{
public:
    explicit SeqPage (AcidSynthAudioProcessor& p) : PageBase (p)
    {
        seqOn = toggle (SEQ_ON, "SEQ");  latch = toggle (SEQ_LATCH, "LATCH");  retrig = toggle (SEQ_RETRIG, "RETRIG");
        rate = choice (SEQ_RATE, "RATE");
        bars = choice (SEQ_BARS, "BARS");
        shiftBar = bar (SEQ_SHIFT, 56);
        length = knob (SEQ_LENGTH, "LENGTH");  swing = knob (SEQ_SWING, "SWING");  gate = knob (SEQ_GATE, "GATE");  evolve = knob (SEQ_EVOLVE, "EVOLVE");

        mode = choice (GEN_MODE, "MODE");
        hits = knob (GEN_HITS, "HITS");  rot = knob (GEN_ROT, "ROTATE");
        density = knob (GEN_DENSITY, "DENSITY");  accents = knob (GEN_ACCENT, "ACCENTS");  slides = knob (GEN_SLIDE, "SLIDES");  locks = knob (GEN_LOCKS, "LOCKS");
        scale = choice (GEN_SCALE, "SCALE");  range = choice (GEN_RANGE, "RANGE");

        randomBtn.onClick = [this] { proc.randomizePattern(); syncFromPattern(); };
        clearBtn.onClick  = [this] { proc.clearPattern();     syncFromPattern(); };
        clearBtn.setTooltip ("Empty the bar you are looking at: every step off, 0 semitones, no accent, slide, tie or cutoff lock");
        addAndMakeVisible (clearBtn);
        mutateBtn.onClick = [this] { proc.mutatePattern();    syncFromPattern(); };
        addAndMakeVisible (randomBtn);
        addAndMakeVisible (mutateBtn);
        addAndMakeVisible (midiBtn);

        // bar tabs: the pattern grid shows (and edits) one bar of the loop at a time
        for (int b = 0; b < kMaxBars; ++b)
        {
            auto& t = barBtns[(size_t) b];
            t.setButtonText (juce::String (b + 1));
            t.setClickingTogglesState (false);
            t.onClick = [this, b] { proc.setViewBar (b); syncFromPattern(); updateBarButtons(); repaint(); };
            addAndMakeVisible (t);
        }
        copyBtn.onClick = [this] { proc.copyBarToAll (proc.getViewBar()); syncFromPattern(); };
        addAndMakeVisible (copyBtn);

        randomBtn.setTooltip ("Write a new pattern with the generator's settings.");
        mutateBtn.setTooltip ("Change a few things in the pattern, keeping its character.");
        copyBtn.setTooltip ("Copy the bar you see to every bar.");
        for (auto& t : barBtns) t.setTooltip ("Show and edit this bar.");

        for (int i = 0; i < kNumSteps; ++i) setupColumn (i);
        syncFromPattern();
    }

    void resized() override
    {
        labels.clear(); notes.clear(); decks.clear();
        auto area = getLocalBounds();

        // ---- sequencer row
        {
            auto row = section (area.removeFromTop (104), "SEQUENCER").withHeight (82);
            auto toggles = row.removeFromLeft (kKnobW);
            for (auto* t : { seqOn, latch, retrig })
            {
                t->setBounds (toggles.removeFromTop (25).withTrimmedRight (10));
                toggles.removeFromTop (3);
            }
            rate->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 8));
            bars->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 8));
            for (auto* c : { length, swing, gate, evolve })
                c->setBounds (row.removeFromLeft (kKnobW));
        }
        area.removeFromTop (10);

        // ---- generator row
        {
            auto row = section (area.removeFromTop (104), "GENERATOR").withHeight (82);
            mode->setBounds (row.removeFromLeft (kKnobW).withHeight (40).translated (0, 8));
            for (auto* c : { hits, rot, density, accents, slides, locks })
                c->setBounds (row.removeFromLeft (kKnobW - 8));
            row.removeFromLeft (8);

            auto combos = row.removeFromLeft (kKnobW + 8);
            scale->setBounds (combos.removeFromTop (41));
            range->setBounds (combos.removeFromTop (41));

            auto buttons = row.removeFromLeft (110).withTrimmedTop (6);
            randomBtn.setBounds (buttons.removeFromTop (30).withTrimmedLeft (8));
            buttons.removeFromTop (8);
            mutateBtn.setBounds (buttons.removeFromTop (30).withTrimmedLeft (8));
        }
        area.removeFromTop (10);

        deck (area);
        area = area.reduced (8, 0).withTrimmedTop (4).withTrimmedBottom (2);
        // ---- pattern grid: 16 columns in 4 groups of 4
        {
            auto lr = area.removeFromTop (22);
            label (lr, "PATTERN");
            midiBtn.setBounds (lr.removeFromRight (100).reduced (0, 1));
            lr.removeFromRight (8);
            copyBtn.setBounds (lr.removeFromRight (84).reduced (0, 1));
            lr.removeFromRight (6);
            clearBtn.setBounds (lr.removeFromRight (60).reduced (0, 1));
            lr.removeFromRight (10);
            for (int b = kMaxBars - 1; b >= 0; --b)
                barBtns[(size_t) b].setBounds (lr.removeFromRight (30).reduced (2, 1));
        }
        {
            // the SHIFT bar under the grid: push the whole pattern later (right) or earlier (left), to find the groove
            auto row = area.removeFromBottom (24).withTrimmedTop (2);
            label (row.removeFromLeft (50), "SHIFT");
            shiftBar->setBounds (row.removeFromLeft (360));
        }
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
                auto keys = col.removeFromBottom (100);

                auto& c = columns[(size_t) i];
                c.offset.setBounds (col.withTrimmedBottom (4).reduced (1, 0));
                c.gate.setBounds   (keys.removeFromTop (28).reduced (1, 0));
                keys.removeFromTop (3);
                c.accent.setBounds (keys.removeFromTop (21).reduced (1, 0));
                keys.removeFromTop (3);
                c.slide.setBounds  (keys.removeFromTop (21).reduced (1, 0));
                keys.removeFromTop (3);
                c.tie.setBounds    (keys.removeFromTop (21).reduced (1, 0));
                c.lock.setBounds   (lockArea.reduced (0, 2));
            }
            lockLabel = juce::Rectangle<int> (area.getX(), area.getBottom() - 22, 0, 0);
        }
    }

    void paint (juce::Graphics& g) override
    {
        PageBase::paint (g);

        const int viewBar = proc.getViewBar();
        const int shownStep = proc.engine.getUiBar() == viewBar ? proc.engine.getUiStep() : -1;      // the playing step only lights in its own bar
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
                g.setColour (TE::neon.withAlpha (0.22f));                                   // a soft neon glow round it
                g.fillEllipse (c.x - d * 0.5f - 5.0f, c.y - d * 0.5f - 5.0f, d + 10.0f, d + 10.0f);
                g.setColour (TE::neon);
                g.drawEllipse (c.x - d * 0.5f - 2.5f, c.y - d * 0.5f - 2.5f, d + 5.0f, d + 5.0f, 2.0f);
                g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
            }
            else
            {
                g.setColour (proc.pattern.steps[(size_t) (viewBar * kNumSteps + slotFor (i))].gate.load() ? TE::ink : TE::line);
                g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
            }
        }
    }

    void refresh() override
    {
        const int nb = proc.getBars();
        if (proc.getViewBar() >= nb) proc.setViewBar (nb - 1);
        updateBarButtons();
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
        c.offset.setTooltip ("Semitones above the root note. Double-click for zero.");
        c.lock.setTooltip ("Cutoff offset for this step only. Double-click for zero.");

        auto prep = [&] (juce::ToggleButton& b, const char* text, int kind, const char* tip)
        {
            b.setButtonText (first ? text : "");
            b.setTooltip (tip);
            b.getProperties().set ("step", kind);
            b.onClick = [this, i] { writeStep (i); };
            addAndMakeVisible (b);
        };
        prep (c.gate,   "GATE",  Skins::kGate,   "Gate: this step plays a note.");
        prep (c.accent, "ACC",   Skins::kAccent, "Accent: this step hits harder and brighter.");
        prep (c.slide,  "SLIDE", Skins::kSlide,  "Slide: glide from this note into the next.");
        prep (c.tie,    "TIE",   Skins::kTie,    "Tie: hold the note on through this step.");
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
        const int bar = proc.getViewBar();
        proc.pushUndo (3000 + bar * kNumSteps + i);            // dragging one step's slider is a single undo step
        proc.editStep (bar, slotFor (i), s);
    }

    // the column at position i of the bar shows the step of the pattern that plays there (SHIFT moves the pattern under the columns)
    int slotFor (int i) const
    {
        const int len = juce::jmax (1, juce::roundToInt (proc.getParam (SEQ_LENGTH)));
        if (i >= len) return i;
        return ((i - juce::roundToInt (proc.getParam (SEQ_SHIFT))) % len + len) % len;
    }

    void updateBarButtons()
    {
        const int nb = proc.getBars(), cur = proc.getViewBar();
        for (int b = 0; b < kMaxBars; ++b)
        {
            auto& t = barBtns[(size_t) b];
            t.setVisible (b < nb && nb > 1);
            t.setToggleState (b == cur, juce::dontSendNotification);
            t.setColour (juce::TextButton::buttonColourId, b == cur ? TE::ink : TE::key);
            t.setColour (juce::TextButton::textColourOffId, b == cur ? TE::bg : TE::ink);
        }
        copyBtn.setVisible (nb > 1);
        copyBtn.setButtonText ("COPY TO ALL");
    }

    void syncFromPattern()
    {
        updating = true;
        for (int i = 0; i < kNumSteps; ++i)
        {
            auto& c = columns[(size_t) i];
            const auto s = proc.pattern.get (proc.getViewBar() * kNumSteps + slotFor (i));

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
    ChoiceWidget *rate = nullptr, *bars = nullptr, *mode = nullptr, *scale = nullptr, *range = nullptr;
    BarWidget* shiftBar = nullptr;
    KnobWidget *length, *swing, *gate, *evolve, *hits, *rot, *density, *accents, *slides, *locks;
    juce::TextButton randomBtn { "RANDOM" }, mutateBtn { "MUTATE" }, copyBtn { "COPY TO ALL" }, clearBtn { "CLEAR" };
    MidiDragButton midiBtn { proc };
    std::array<juce::TextButton, kMaxBars> barBtns;

    std::array<StepColumn, kNumSteps> columns;
    std::array<juce::Rectangle<int>, kNumSteps> ledBounds;
    juce::Rectangle<int> lockLabel;
    bool updating = false;
};
#endif

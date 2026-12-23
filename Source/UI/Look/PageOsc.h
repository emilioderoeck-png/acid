#pragma once
#include "Parts.h"
#include "../Widgets.h"

// OSC. The floor's front edge is the three oscillators mixed; oscillators 2 and 3 stand on their own waves, the sampler on
// its sample and the mix block on the pitch envelope. Drop an audio file anywhere below the tabs to load it.
namespace Look
{
    // lies under the page's controls and takes dropped files
    struct FileDrop : juce::Component, juce::FileDragAndDropTarget
    {
        explicit FileDrop (PageContext& c) : ctx (c) { c.host.addControl (*this); }
        ~FileDrop() override { ctx.host.removeControl (this); }

        static bool isAudioFile (const juce::File& f)
        {
            const auto ext = f.getFileExtension().toLowerCase();
            return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg" || ext == ".m4a" || ext == ".caf";
        }
        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            for (const auto& f : files) if (isAudioFile (juce::File (f))) return true;
            return false;
        }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            for (const auto& f : files)
                if (isAudioFile (juce::File (f)) && ctx.proc.loadSynthSample (juce::File (f))) return;
        }
        PageContext& ctx;
    };

    struct OscUi : PageUi
    {
        static constexpr int kStride = O2_WAVE - O1_WAVE;

        struct Osc
        {
            Osc (PageContext& c, int k)
                : wave (c, O1_WAVE + k * kStride), level (c, O1_LEVEL + k * kStride), oct (c, O1_OCT + k * kStride),
                  semi (c, O1_SEMI + k * kStride), fine (c, O1_FINE + k * kStride), pw (c, O1_PW + k * kStride),
                  prev (c, "<", "The previous wave in the list."), next (c, ">", "The next wave in the list."), rnd (c, "RND", "A random wave from the library.")
            {
                ChoiceWidget::buildWaveMenu (wave, c.param (O1_WAVE + k * kStride).getAllValueStrings());
                const int index = O1_WAVE + k * kStride;
                auto set = [&c, index] (int v)
                {
                    c.proc.beginGesture (index);
                    c.proc.setParam (index, (float) v);
                    c.proc.endGesture (index);
                };
                const int n = c.param (index).getAllValueStrings().size();
                prev.onClick = [&c, index, n, set] { set ((juce::roundToInt (c.proc.getParam (index)) + n - 1) % n); };
                next.onClick = [&c, index, n, set] { set ((juce::roundToInt (c.proc.getParam (index)) + 1) % n); };
                rnd.onClick  = [n, set] { set (juce::Random::getSystemRandom().nextInt (n)); };
            }
            Choice wave;
            Knob level, oct, semi, fine, pw;
            Press prev, next, rnd;
        };

        explicit OscUi (PageContext& c)
            : PageUi (c), drop (c), osc { { { c, 0 }, { c, 1 }, { c, 2 } } },
              sound (c.proc.apvts, (int) SMP_SND,
                     [this] (juce::PopupMenu& m, int cur) { soundMenu (m, cur); },
                     [this] (int v) { return v >= kUserSample ? ctx.proc.getSynthSampleName() : juce::String (drumSampleName (v)); },
                     [this] (int id) { if (id == 10001) chooseFile(); else if (id == 10002) ctx.proc.clearSynthSample(); }),
              smpLevel (c, SMP_LEVEL), smpRoot (c, SMP_ROOT), smpSemi (c, SMP_SEMI), smpFine (c, SMP_FINE), smpStart (c, SMP_START),
              noise (c, NOISE), fm21 (c, FM21), fm32 (c, FM32), fmEnv (c, FM_ENV), velo (c, VELO),
              tune (c, TUNING), penv (c, PENV_AMT), ptime (c, PENV_TIME), volume (c, VOLUME), bend (c, BEND),
              unison (c, UNISON), detune (c, UNI_DETUNE), spread (c, UNI_SPREAD), glide (c, GLIDE), analog (c, ANALOG),
              loop (c, SMP_LOOP, "LOOP"), chords (c, POLY, "CHORDS"),
              load (c, "LOAD", "Load your own sound into the sampler, or drop a file here."),
              clear (c, "CLEAR", "Forget your own sample.")
        {
            sound.setAlpha (0.0f);
            c.host.addControl (sound);
            load.onClick = [this] { chooseFile(); };
            clear.onClick = [this] { ctx.proc.clearSynthSample(); };
        }
        ~OscUi() override { chooser.reset(); ctx.host.removeControl (&sound); }

        void layout() override
        {
            drop.setBounds (0, 292, 980, 448);
            for (int k = 0; k < 3; ++k)
            {
                auto& o = osc[(size_t) k];
                const int y = 376 + k * 94;
                o.wave.setBounds (16, y + 28, 130, 22);
                o.prev.setBounds (18, y + 51, 20, 18);
                o.next.setBounds (40, y + 51, 20, 18);
                o.rnd.setBounds (62, y + 51, 30, 18);
                o.level.setBounds (166, y + 7, 60, 70);
                Knob* a[4] = { &o.oct, &o.semi, &o.fine, &o.pw };
                for (int j = 0; j < 4; ++j) a[j]->setBounds (294 + j * 82 - 30, y + 12, 60, 58);
            }
            sound.setBounds (16, 692, 112, 17);
            load.setBounds (18, 712, 44, 19);
            clear.setBounds (66, 712, 50, 19);
            loop.setBounds (120, 712, 44, 19);
            Knob* s[5] = { &smpLevel, &smpRoot, &smpSemi, &smpFine, &smpStart };
            for (int i = 0; i < 5; ++i) s[i]->setBounds (212 + i * 80 - 18, 684, 78, 38);
            Knob* m[3][5] = { { &noise, &fm21, &fm32, &fmEnv, &velo }, { &tune, &penv, &ptime, &volume, &bend }, { &unison, &detune, &spread, &glide, &analog } };
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 5; ++i) m[j][i]->setBounds (646 + i * 74 - 33, 410 + j * 104 - 26, 66, 66);
            chords.setBounds (622, 706, 62, 19);
        }

        void describe (Draw& d, Snapshot& s) override
        {
            auto& L = d.list;
            const auto& pal = d.pal;
            const auto K = kBlack;
            auto& proc = ctx.proc;
            sound.refreshText();

            // ---- the floor: the mix, two cycles of the lowest note's pitch
            {
                mixWave();
                s.floorSamples = shape;
                s.floorLo = -0.4f; s.floorHi = 1.4f;
                s.floorId = 2;
                s.floor.filterPage = false;
                s.floor.front = 372.0f; s.floor.horizon = 290.0f; s.floor.rows = 9; s.floor.columns = 44;
            }
            { juce::Path below; below.addRectangle (0.0f, 420.0f, 980.0f, 320.0f); L.mass (below, K, 0.0f); }

            auto small = [&] (Knob& k, int param, float x, float y, float r, const juce::String& name, uint32_t ink, uint32_t lab, bool bipolar, float strength, bool side)
            {
                Draw::Small o;
                o.ink = ink; o.lab = lab; o.bipolar = bipolar; o.strength = strength; o.side = side; o.nameWidth = side ? 42.0f : 70.0f;
                o.state = ctx.host.stateOf (k);
                o.focus = ctx.host.focusShown (k);
                if (ink == K) { o.track = K; o.trackAlpha = 0.18f; }
                d.small (x, y, r, d.norm (param), name, d.text (param), o);
            };

            // ---- the three oscillators
            for (int k = 0; k < 3; ++k)
            {
                auto& o = osc[(size_t) k];
                const float y = 376.0f + (float) k * 94.0f;
                const float level = proc.getParam (O1_LEVEL + k * kStride), strength = level <= 0.0f ? 0.55f : 1.0f;
                const uint32_t bg = k == 1 ? pal.d : K;
                if (k > 0)
                {
                    const int wave = juce::roundToInt (proc.getParam (O1_WAVE + k * kStride));
                    const float pw = proc.getParam (O1_PW + k * kStride), amp = 7.0f * (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, level));
                    const float cycles = 9.0f + 3.0f * (float) k;
                    d.panel (0.0f, 606.0f, y, bg, 0.8f, [wave, pw, amp, cycles] (float q)
                    {
                        const float t = q * cycles;
                        return 7.0f + amp * juce::jlimit (-1.0f, 1.0f, dsp::naiveWave (wave, t - std::floor (t), pw));
                    });
                }
                d.title (18, y + 8.0f, "OSC " + juce::String (k + 1), pal.c);
                d.pick (18, y + 44.0f, "Wave", d.parts (O1_WAVE + k * kStride).first, pal.p, pal.c, ctx.host.stateOf (o.wave), ctx.host.focusShown (o.wave), 112);
                for (int j = 0; j < 2; ++j)
                {
                    auto& b = j == 0 ? o.prev : o.next;
                    juce::Path p;
                    if (j == 0) p.addTriangle (31, y + 54, 22, y + 60, 31, y + 66);
                    else        p.addTriangle (44, y + 54, 53, y + 60, 44, y + 66);
                    L.fill (p, pal.c);
                    if (ctx.host.stateOf (b) > 0 || ctx.host.focusShown (b)) L.rect (j == 0 ? 22.0f : 44.0f, y + 68.0f, 9, 1.5f, pal.p);
                }
                const float rw = L.cut (66, y + 65.0f, "RND", 8.4f, pal.c);
                if (ctx.host.stateOf (o.rnd) > 0 || ctx.host.focusShown (o.rnd)) L.rect (66, y + 68.0f, rw, 1.5f, pal.p);

                small (o.level, O1_LEVEL + k * kStride, 196, y + 33.0f, 20, "Level", pal.c, pal.p, false, strength, false);
                small (o.oct,  O1_OCT + k * kStride,  294, y + 33.0f, 15, "Oct",  pal.c, pal.p, true, strength, false);
                small (o.semi, O1_SEMI + k * kStride, 376, y + 33.0f, 15, "Semi", pal.c, pal.p, true, strength, false);
                small (o.fine, O1_FINE + k * kStride, 458, y + 33.0f, 15, "Fine", pal.c, pal.p, true, strength, false);
                small (o.pw,   O1_PW + k * kStride,   540, y + 33.0f, 15, "PW warp", pal.c, pal.p, false, strength, false);
            }

            // ---- the sampler: its edge is the sample, from where it starts
            {
                sampleOutline();
                const auto o = outline;
                d.panel (0.0f, 606.0f, 664.0f, pal.c, 0.8f, [o] (float q) { return 3.0f + 20.0f * (*o)[(size_t) juce::jlimit (0, (int) o->size() - 1, (int) (q * (float) o->size()))]; });
                d.title (18, 671, "SAMPLER", K);
                const auto name = juce::roundToInt (proc.getParam (SMP_SND)) >= kUserSample ? proc.getSynthSampleName() : juce::String (drumSampleName (juce::roundToInt (proc.getParam (SMP_SND))));
                d.pick (18, 704, "", name.toUpperCase(), K, K, ctx.host.stateOf (sound), ctx.host.focusShown (sound), 96);
                d.button (18, 712, "Load", false, K, pal.c, ctx.host.stateOf (load), ctx.host.focusShown (load), 7.4f);
                d.button (66, 712, "Clear", false, K, pal.c, ctx.host.stateOf (clear), ctx.host.focusShown (clear), 7.4f);
                d.button (120, 712, "Loop", loop.getToggleState(), K, pal.c, ctx.host.stateOf (loop), ctx.host.focusShown (loop), 7.4f);
                small (smpLevel, SMP_LEVEL, 212, 703, 12, "Level", K, K, false, 1.0f, true);
                small (smpRoot,  SMP_ROOT,  292, 703, 12, "Root",  K, K, false, 1.0f, true);
                small (smpSemi,  SMP_SEMI,  372, 703, 12, "Semi",  K, K, true,  1.0f, true);
                small (smpFine,  SMP_FINE,  452, 703, 12, "Fine",  K, K, true,  1.0f, true);
                small (smpStart, SMP_START, 532, 703, 12, "Start", K, K, false, 1.0f, true);
            }

            // ---- mix, fm, pitch and unison: the edge is the pitch envelope
            {
                const float amt = juce::jlimit (-1.0f, 1.0f, proc.getParam (PENV_AMT) / 12.0f) * 44.0f;
                const float tau = 0.03f + 0.4f * d.norm (PENV_TIME);
                d.panel (606.0f, 980.0f, 356.0f, pal.c, 1.0f, [amt, tau] (float q) { return q < 0.02f ? q / 0.02f * amt : amt * std::exp (-(q - 0.02f) / tau); });
                d.title (622, 362, "MIX", K);
                struct Cell { Knob& k; int param; const char* name; bool bipolar; };
                const Cell cells[15] = { { noise, NOISE, "Noise", false }, { fm21, FM21, "FM 2>1", false }, { fm32, FM32, "FM 3>2", false }, { fmEnv, FM_ENV, "FM env", false }, { velo, VELO, "Velo", false },
                                         { tune, TUNING, "Tune", true }, { penv, PENV_AMT, "P.env", true }, { ptime, PENV_TIME, "P.time", false }, { volume, VOLUME, "Level", false }, { bend, BEND, "Bend", false },
                                         { unison, UNISON, "Unison", false }, { detune, UNI_DETUNE, "Detune", false }, { spread, UNI_SPREAD, "Spread", false }, { glide, GLIDE, "Glide", false }, { analog, ANALOG, "Analog", false } };
                for (int i = 0; i < 15; ++i)
                    small (cells[i].k, cells[i].param, 646.0f + (float) (i % 5) * 74.0f, 410.0f + (float) (i / 5) * 104.0f, 19, cells[i].name, K, K, cells[i].bipolar, 1.0f, false);
                d.button (622, 706, "Chords", chords.getToggleState(), K, pal.c, ctx.host.stateOf (chords), ctx.host.focusShown (chords), 8.4f);
            }
        }

    private:
        void mixWave()
        {
            int wave[3]; float level[3], pw[3], ratio[3];
            uint64_t key = 7;
            auto add = [&key] (float v) { key = key * 1000003u + (uint64_t) (int64_t) std::llround ((double) v * 10000.0); };
            for (int k = 0; k < 3; ++k)
            {
                const int o = k * kStride;
                auto& p = ctx.proc;
                wave[k]  = juce::roundToInt (p.getParam (O1_WAVE + o));
                level[k] = p.getParam (O1_LEVEL + o);
                pw[k]    = p.getParam (O1_PW + o);
                const float st = p.getParam (O1_OCT + o) * 12.0f + p.getParam (O1_SEMI + o) + p.getParam (O1_FINE + o) * 0.01f;
                ratio[k] = std::pow (2.0f, st / 12.0f);
                add ((float) wave[k]); add (level[k]); add (pw[k]); add (ratio[k]);
            }
            const float fm21v = ctx.proc.getParam (FM21) * 1.3f, fm32v = ctx.proc.getParam (FM32) * 1.3f;
            add (fm21v); add (fm32v);
            if (key == shapeKey) return;
            shapeKey = key;

            constexpr int n = 2400;
            auto wrap = [] (float x) { return x - std::floor (x); };
            std::vector<float> y ((size_t) n);
            float top = -1.0e9f, bottom = 1.0e9f;
            for (int i = 0; i < n; ++i)
            {
                const float q = -0.4f + 1.8f * (float) i / (float) (n - 1);
                const float t = 4.0f * q;                                              // two cycles of the mix an octave down, four of the note
                const float s3 = dsp::naiveWave (wave[2], wrap (t * ratio[2] / ratio[0]), pw[2]);
                const float s2 = dsp::naiveWave (wave[1], wrap (t * ratio[1] / ratio[0] + fm32v * s3), pw[1]);
                const float s1 = dsp::naiveWave (wave[0], wrap (t + fm21v * s2), pw[0]);
                y[(size_t) i] = s1 * level[0] + s2 * level[1] + s3 * level[2];
                top = juce::jmax (top, y[(size_t) i]);
                bottom = juce::jmin (bottom, y[(size_t) i]);
            }
            // the line uses the whole height it has, whatever the levels and offsets are (silence stays flat)
            const float span = top - bottom;
            for (auto& v : y) v = span < 0.001f ? 22.0f : 44.0f * (v - bottom) / span;
            shape = std::make_shared<const std::vector<float>> (std::move (y));
        }

        void sampleOutline()
        {
            const int smp = juce::roundToInt (ctx.proc.getParam (SMP_SND));
            const float start = ctx.proc.getParam (SMP_START);
            const float* data = nullptr;
            int length = 0;
            if (smp >= kUserSample)
            {
                if (auto* u = ctx.proc.getSynthSampleData()) { data = u->l.data(); length = (int) u->l.size(); }
            }
            else
            {
                const auto& v = DrumLibrary::get().data[(size_t) juce::jlimit (0, kNumDrumSamples - 1, smp)];
                data = v.data(); length = (int) v.size();
            }
            const uint64_t key = (uint64_t) reinterpret_cast<uintptr_t> (data) * 31u + (uint64_t) length * 1000003u + (uint64_t) juce::roundToInt (start * 1000.0f) + 1;
            if (key == outlineKey && outline != nullptr) return;
            outlineKey = key;

            std::vector<float> bins (150, 0.0f);
            const int from = (int) (start * (float) length);
            float peak = 0.001f;
            for (int b = 0; b < 150 && data != nullptr; ++b)
            {
                const int a = from + (int) ((int64_t) (length - from) * b / 150), z = from + (int) ((int64_t) (length - from) * (b + 1) / 150);
                for (int i = a; i < z && i < length; ++i) bins[(size_t) b] = juce::jmax (bins[(size_t) b], std::abs (data[i]));
                peak = juce::jmax (peak, bins[(size_t) b]);
            }
            for (auto& v : bins) v /= peak;
            outline = std::make_shared<const std::vector<float>> (std::move (bins));
        }

        // the built-in sounds by family (and group inside a family), then your own file
        void soundMenu (juce::PopupMenu& m, int cur)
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
            m.addItem (kUserSample + 1, "YOUR FILE: " + (ctx.proc.hasSynthSample() ? ctx.proc.getSynthSampleName() : juce::String ("NONE")), ctx.proc.hasSynthSample(), cur == kUserSample);
            m.addItem (10001, "LOAD A FILE...");
            m.addItem (10002, "CLEAR YOUR FILE", ctx.proc.hasSynthSample());
        }

        void chooseFile()
        {
            chooser = std::make_unique<juce::FileChooser> ("Load a sample into the sampler", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf");
            juce::Component::SafePointer<FileDrop> alive (&drop);     // gone with the page
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [alive] (const juce::FileChooser& fc)
                                  {
                                      const auto f = fc.getResult();
                                      if (alive != nullptr && f.existsAsFile()) alive->ctx.proc.loadSynthSample (f);
                                  });
        }

        FileDrop drop;
        std::array<Osc, 3> osc;
        MenuParamButton sound;
        Knob smpLevel, smpRoot, smpSemi, smpFine, smpStart, noise, fm21, fm32, fmEnv, velo, tune, penv, ptime, volume, bend, unison, detune, spread, glide, analog;
        Switch loop, chords;
        Press load, clear;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<const std::vector<float>> shape, outline;
        uint64_t shapeKey = 0, outlineKey = 0;
    };
}

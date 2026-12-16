// Renders demo WAVs. HEARTBREAK build (-DACID_HEARTBREAK=1): kits. Synth build: the sampler played by the step sequencer.
// Build: g++ -std=c++17 -O2 [-DACID_HEARTBREAK=1] -I../Source/DSP render_demos.cpp
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "Presets.h"
#if ACID_HEARTBREAK
 #include "HbEngine.h"
#else
 #include "EngineGlue.h"
#endif

static void writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen (path.c_str(), "wb"); if (! f) return;
    const int n = (int) l.size(), sr = 44100, bytes = n * 4;
    auto w32 = [&] (int v) { std::fwrite (&v, 4, 1, f); }; auto w16 = [&] (short v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); w32 (16); w16 (1); w16 (2); w32 (sr); w32 (sr * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (bytes);
    for (int i = 0; i < n; ++i) { for (float x : { l[(size_t) i], r[(size_t) i] }) { x = std::max (-1.0f, std::min (1.0f, x * 0.9f)); short s = (short) (x * 32767.0f); std::fwrite (&s, 2, 1, f); } }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : ".";
    const double SR = 44100.0;
#if ACID_HEARTBREAK
    const std::vector<std::string> want = { "HOUSE/SOULFUL", "HOUSE/TOOLROOM", "HOUSE/AFRO HOUSE", "TECHNO/WAREHOUSE RAVE", "TECHNO/RUMBLE TUNNEL", "TECHNO/DUB TECHNO",
        "UKG/2-STEP CLASSIC", "UKG/BASSLINE", "JUNGLE/AMEN MENACE", "JUNGLE/LIQUID ROLL", "PERC/TRIBAL BONGOS", "PERC/LATIN HEAT", "METAL/METAL GARDEN", "METAL/BELL FACTORY", "WEIRD/DETUNED CIRCUS" };
    const auto& presets = factoryPresets();
    for (const auto& name : want)
    {
        for (const auto& p : presets)
        {
            if (p.category + "/" + p.name != name) continue;
            AtomicDrumPattern dp; for (int i = 0; i < kNumPads; ++i) { if (p.lane[i].empty()) dp.clearLane (i); else dp.setLane (i, p.lane[i]); }
            HbEngine e; e.prepare (SR, &dp);
            float v[P_COUNT]; presetToValues (p, v);
            const bool jungle = p.category == "JUNGLE";
            const double bpm = jungle ? 168.0 : (p.category == "UKG" ? 132.0 : (p.category == "TECHNO" ? 132.0 : 122.0));
            HbEngine::Transport tr; tr.bpm = bpm; tr.playing = true; tr.havePpq = true;
            const HbParams hp = makeHbParams (v);
            const int bars = 8, n = (int) (bars * 4 * 60.0 / bpm * SR);
            std::vector<float> L ((size_t) n), R ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                if (i % 128 == 0) { tr.ppq = i / SR * bpm / 60.0; e.beginBlock (hp, tr); }
                e.renderSample (L[(size_t) i], R[(size_t) i]);
            }
            std::string fn = name; for (auto& c : fn) if (c == ' ' || c == '/') c = '_';
            writeWav (out + "/HEARTBREAK_" + fn + ".wav", L, R);
            std::printf ("rendered %s at %.0f bpm\n", name.c_str(), bpm);
        }
    }
    // the library, one hit each for a few families: a quick listening reel (kicks by genre)
    {
        const double gap = 0.6; std::vector<float> L, R;
        for (const char* g : { "HOUSE", "TECHNO", "UKG", "JUNGLE" })
            for (int i = 0; i < kNumDrumSamples; ++i)
                if (drumSampleCategory (i) == "KICK" && drumSampleGroup (i) == g)
                {
                    const auto& d = DrumLibrary::get().data[(size_t) i]; const size_t len = (size_t) (gap * SR);
                    for (size_t k = 0; k < len; ++k) { const float x = k < d.size() ? d[k] : 0.0f; L.push_back (x); R.push_back (x); }
                }
        writeWav (out + "/HEARTBREAK_kick_reel_house_techno_ukg_jungle.wav", L, R);
    }
    {
        const double gap = 0.7; std::vector<float> L, R;
        for (const char* c : { "PERC", "METAL" })
            for (int i = 0; i < kNumDrumSamples; ++i)
                if (drumSampleCategory (i) == c)
                {
                    const auto& d = DrumLibrary::get().data[(size_t) i]; const size_t len = (size_t) (gap * SR);
                    for (size_t k = 0; k < len; ++k) { const float x = k < d.size() ? d[k] : 0.0f; L.push_back (x); R.push_back (x); }
                }
        writeWav (out + "/HEARTBREAK_perc_and_metal_reel.wav", L, R);
    }
#else
    // the sampler: a conga and a metal hit played by the step sequencer, with the acid line underneath
    AtomicPattern pat; pat.assign (factoryPattern (0));
    AcidEngine e; e.prepare (SR, &pat);
    float v[P_COUNT]; defaultValues (v);
    v[O1_WAVE] = 0; v[O1_LEVEL] = 0.8f; v[CUTOFF] = 700; v[RESO] = 0.6f; v[ENV_AMT] = 0.6f; v[VOLUME] = 0.5f; v[SEQ_ON] = 1;
    v[SMP_SND] = (float) drumSampleIndex ("CONGA OPEN"); v[SMP_LEVEL] = 0.8f; v[SMP_ROOT] = 60;
    v[DLY_MIX] = 0.25f; v[DLY_TIME] = 3; v[FX1_TYPE] = dsp::fx::EROSION; v[FX1_MIX] = 0.25f; v[FX1_P1] = 0.3f; v[FX1_P2] = 0.6f; v[FX1_P3] = 0.5f;
    AcidEngine::Transport tr; tr.bpm = 124; tr.playing = true; tr.havePpq = true;
    const int n = (int) (8 * 4 * 60.0 / 124.0 * SR);
    std::vector<float> L ((size_t) n), R ((size_t) n);
    e.noteOn (36, 100);
    for (int i = 0; i < n; ++i)
    {
        if (i % 128 == 0) { tr.ppq = i / SR * 124.0 / 60.0; const auto sp = buildSynthParams (v, v, 0.0f, v); e.beginBlock (sp, makeSeqParams (v), makeGenSettings (v), tr); }
        e.renderSample (L[(size_t) i], R[(size_t) i]);
    }
    writeWav (out + "/ACIDsquared_sampler_in_sequencer.wav", L, R);
#endif
    return 0;
}

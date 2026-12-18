// Offline tests for the drum machine and sampler. Build: g++ -std=c++17 -O2 -I../Source/DSP test_drums.cpp
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include "HbEngine.h"
#include "HbRandomizer.h"
#include "Presets.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (cond) std::printf ("ok:   " __VA_ARGS__), std::printf ("\n"); else { ++failures; std::printf ("FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

constexpr double SR = 44100.0, BPM = 120.0, QPS = BPM / 60.0;

struct Out { std::vector<float> l, r; };

// run the machine for `seconds`, starting at ppq 0, host playing or free run
static Out render (DrumMachine& m, double seconds, bool hostPlaying = true, double ppq0 = 0.0)
{
    Out o; const int n = (int) (seconds * SR);
    o.l.resize ((size_t) n); o.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) m.process (ppq0 + i / SR * QPS, QPS, hostPlaying, o.l[(size_t) i], o.r[(size_t) i]);
    return o;
}

static double rms (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < std::min (b, (int) v.size()); ++i) s += v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / std::max (1, b - a)); }

// sample positions where the signal jumps up from near-silence (hit onsets)
static std::vector<int> onsets (const std::vector<float>& v)
{
    std::vector<int> o; int quiet = 100000;
    for (int i = 0; i < (int) v.size(); ++i)
    {
        if (std::fabs (v[(size_t) i]) > 0.02f) { if (quiet > 2000) o.push_back (i); quiet = 0; }
        else ++quiet;
    }
    return o;
}

static DrumParams defaultParams()
{
    float vals[P_COUNT]; defaultValues (vals);
    return makeHbParams (vals).drums;
}

int main()
{
    // --- library
    CHECK (kNumDrumSamples >= 250, "library has %d sounds", kNumDrumSamples);
    bool namesOk = true;
    for (int i = 0; i < kNumPads; ++i) namesOk = namesOk && kDefaultPadSample[i] >= 0;
    CHECK (namesOk, "every default pad sound exists in the library");
    {
        bool unique = true;
        for (int i = 0; i < kNumDrumSamples; ++i) for (int j = i + 1; j < kNumDrumSamples; ++j) if (std::strcmp (drumSampleName (i), drumSampleName (j)) == 0) unique = false;
        CHECK (unique, "library names are unique");
        bool cats = true;
        for (int i = 0; i < kNumDrumSamples; ++i) { bool f = false; for (const char* c : kDrumCategories) f = f || drumSampleCategory (i) == c; cats = cats && f; }
        CHECK (cats, "every sound is in a known category");
    }

    // --- the parameter table lines up with the enums
    {
        bool ok = true;
        for (int i = 0; i < P_COUNT; ++i) ok = ok && kSpecs[i].index == i;
        CHECK (ok, "parameter table order matches the enum (%d params)", (int) P_COUNT);
        int total = 0; for (const auto& g : kMapGroups) total += g.count;
        CHECK (total == kMappableCount, "map groups add up to %d targets", kMappableCount);
        CHECK (countChoices (kSpecs[MX1_DST].choices) == kMappableCount + 1 && countChoices (kSpecs[MX1_SRC].choices) == kMappableCount + 1 + kNumMacros, "matrix menus list every target");
        bool mapOk = true;
        for (int k = 0; k < kMappableCount; ++k) mapOk = mapOk && (kSpecs[kMappable[k]].type == PType::Float);
        CHECK (mapOk, "every mappable parameter is continuous");
    }

    AtomicDrumPattern pat;
    DrumMachine m;
    m.prepare (SR, &pat);

    // --- sequencer timing: kick on every beat at 120 bpm = every 22050 samples
    {
        DrumParams p = defaultParams(); p.on = true; m.setParams (p); m.flush();
        pat.setLane (0, "x...x...x...x...");
        for (int i = 1; i < kNumPads; ++i) pat.clearLane (i);
        auto o = render (m, 2.3);
        auto on = onsets (o.l);
        std::printf ("      kick onsets at:"); for (int x : on) std::printf (" %d", x); std::printf ("\n");
        CHECK (on.size() >= 4 && std::abs (on[0] - 0) < 100 && std::abs (on[1] - 22050) < 100 && std::abs (on[2] - 44100) < 100, "four-on-the-floor kick lands exactly on the beat");
    }
    // --- lanes of different lengths run against each other (3-step lane at 1/16 repeats every 3 sixteenths)
    {
        DrumParams p = defaultParams(); p.on = true; m.setParams (p); m.flush();
        for (int i = 0; i < kNumPads; ++i) pat.clearLane (i);
        pat.setLane (1, "x..");
        auto o = render (m, 1.6);
        auto on = onsets (o.l);
        const int step = (int) std::lround (0.25 / QPS * SR);
        CHECK (on.size() >= 3 && std::abs ((on[1] - on[0]) - 3 * step) < 60, "a 3-step lane repeats every 3 steps (%d samples apart)", on.size() > 1 ? on[1] - on[0] : -1);
    }
    // --- free run vs host stopped
    {
        DrumParams p = defaultParams(); p.on = true; p.freeRun = false; m.setParams (p); m.flush();
        pat.setLane (0, "xxxxxxxxxxxxxxxx");
        auto stopped = render (m, 0.5, false);
        CHECK (rms (stopped.l, 0, (int) (0.5 * SR)) < 1.0e-6, "drums stay silent while the host is stopped");
        p.freeRun = true; m.setParams (p);
        auto freeRun = render (m, 0.5, false);
        CHECK (rms (freeRun.l, 0, (int) (0.5 * SR)) > 0.01, "free run plays without the host");
        p.on = false; m.setParams (p); m.flush();
        CHECK (rms (render (m, 0.5).l, 0, (int) (0.5 * SR)) < 1.0e-6, "drums off is silent");
    }
    // --- pad controls
    {
        DrumParams p = defaultParams(); p.on = true; m.setParams (p); m.flush();
        for (int i = 0; i < kNumPads; ++i) pat.clearLane (i);
        pat.setLane (0, "x...............");
        const int n = (int) (0.8 * SR);
        auto base = render (m, 0.8);

        p.pad[0].decay = 0.1f; m.setParams (p); m.flush();
        auto shortDecay = render (m, 0.8);
        CHECK (rms (shortDecay.l, (int) (0.3 * SR), n) < rms (base.l, (int) (0.3 * SR), n) * 0.2, "DECAY shortens the sound");

        p = defaultParams(); p.on = true; p.pad[0].pan = -1.0f; m.setParams (p); m.flush();
        auto left = render (m, 0.4);
        CHECK (rms (left.r, 0, (int) (0.3 * SR)) < 1.0e-4 && rms (left.l, 0, (int) (0.3 * SR)) > 0.01, "PAN hard left silences the right channel");

        p = defaultParams(); p.on = true; p.pad[0].mute = true; m.setParams (p); m.flush();
        CHECK (rms (render (m, 0.4).l, 0, (int) (0.3 * SR)) < 1.0e-6, "MUTE silences a pad");

        p = defaultParams(); p.on = true; p.pad[0].pitch = 12.0f; p.pad[0].sample = drumSampleIndex ("HAT 909"); m.setParams (p); m.flush();
        auto up = render (m, 0.4);
        p.pad[0].pitch = 0.0f; m.setParams (p); m.flush();
        auto flat = render (m, 0.4);
        int lenUp = 0, lenFlat = 0;
        for (int i = 0; i < (int) up.l.size(); ++i) if (std::fabs (up.l[(size_t) i]) > 0.003f) lenUp = i;
        for (int i = 0; i < (int) flat.l.size(); ++i) if (std::fabs (flat.l[(size_t) i]) > 0.003f) lenFlat = i;
        CHECK (lenUp < lenFlat * 0.7, "PITCH +12 plays the sound twice as fast (%d vs %d samples)", lenUp, lenFlat);

        p = defaultParams(); p.on = true; p.pad[0].sample = drumSampleIndex ("HAT 909"); p.pad[0].tone = 0.0f; m.setParams (p); m.flush();
        auto dark = render (m, 0.4);
        p.pad[0].tone = 1.0f; m.setParams (p); m.flush();
        auto bright = render (m, 0.4);
        CHECK (rms (dark.l, 0, 4000) < rms (bright.l, 0, 4000) * 0.3, "TONE at zero darkens a hat");
    }
    // --- choke: a closed hat cuts the open hat
    {
        DrumParams p = defaultParams(); p.on = true;
        p.pad[3].sample = drumSampleIndex ("OPEN LONG"); p.pad[3].choke = 1; p.pad[2].sample = drumSampleIndex ("HAT 909"); p.pad[2].choke = 1;
        m.setParams (p); m.flush();
        for (int i = 0; i < kNumPads; ++i) pat.clearLane (i);
        pat.setLane (3, "x...............");
        auto open = render (m, 1.0);
        pat.setLane (2, "..x.............");
        m.flush();
        auto chokedRun = render (m, 1.0);
        const int a = (int) (0.45 * SR), b = (int) (0.9 * SR);
        CHECK (rms (chokedRun.l, a, b) < rms (open.l, a, b) * 0.3, "a closed hat chokes the open hat");
    }
    // --- MIDI keys and the user sample
    {
        DrumParams p = defaultParams(); p.on = false; m.setParams (p); m.flush();
        CHECK (m.wantsKey (36) && m.wantsKey (43) && ! m.wantsKey (44) && ! m.wantsKey (35), "keys C1..G1 are the pads");
        m.keyOn (37, 100);
        CHECK (rms (render (m, 0.3).l, 0, 5000) > 0.01, "a MIDI key plays its pad");

        static UserSample us; us.sampleRate = 22050.0;
        for (int i = 0; i < 4000; ++i) us.l.push_back (0.5f * std::sin (i * 0.3f) * (1.0f - i / 4000.0f));
        us.r = us.l;
        m.setUserSample (4, &us);
        p.pad[4].sample = kUserSample; m.setParams (p); m.flush();
        m.keyOn (40, 127);
        auto o = render (m, 0.4);
        int last = 0; for (int i = 0; i < (int) o.l.size(); ++i) if (std::fabs (o.l[(size_t) i]) > 0.003f) last = i;
        CHECK (rms (o.l, 0, 2000) > 0.05 && std::abs (last - 8000) < 600, "your own sample plays, resampled to the host rate (%d samples)", last);
        p.pad[5].sample = kUserSample; m.setParams (p); m.flush();
        m.keyOn (41, 127);
        CHECK (rms (render (m, 0.2).l, 0, 5000) < 1.0e-6, "an empty user slot stays silent");
    }
    // --- generator
    {
        std::mt19937 rng (5);
        std::array<uint8_t, kDrumSteps> lane {};
        int kickBeat = 0, snareBack = 0, hatOff = 0;
        for (int t = 0; t < 200; ++t)
        {
            generateDrumLane (rng, "KICK", lane, 0.5f); kickBeat += lane[0] > 0 && lane[8] > 0;
            generateDrumLane (rng, "SNARE", lane, 0.5f); snareBack += lane[4] > 0 && lane[12] > 0;
            generateDrumLane (rng, "HAT", lane, 0.5f); hatOff += lane[2] > 0 && lane[6] > 0;
        }
        CHECK (kickBeat > 150 && snareBack > 140 && hatOff > 100, "generated lanes follow the genre (kick %d, snare %d, hat %d of 200)", kickBeat, snareBack, hatOff);
    }
    // --- the new synthesised kicks: right pitch region and a sane tail
    {
        int kicks = 0; bool ok = true;
        for (int i = 0; i < kNumDrumSamples; ++i)
        {
            if (drumSampleCategory (i) != "KICK" || drumSampleGroup (i).empty()) continue;
            ++kicks;
            const auto& d = DrumLibrary::get().data[(size_t) i];
            // dominant frequency 60..160 ms after the start: a kick body lives between 35 and 100 Hz
            const int a = (int) (0.06 * SR), n = std::min ((int) d.size() - a, (int) (0.1 * SR));
            if (n < 1000) { ok = false; continue; }
            double best = 0, bf = 0;
            for (double f = 30; f <= 120; f += 1.5)
            {
                double re = 0, im = 0;
                for (int k = 0; k < n; ++k) { const double w = 0.5 - 0.5 * std::cos (6.2831853 * k / n), ph = 6.2831853 * f * (a + k) / SR; re += d[(size_t) (a + k)] * w * std::cos (ph); im += d[(size_t) (a + k)] * w * std::sin (ph); }
                const double m = re * re + im * im; if (m > best) { best = m; bf = f; }
            }
            if (bf < 33 || bf > 100) { ok = false; std::printf ("      kick %s settles at %.0f Hz\n", drumSampleName (i), bf); }
            if (d.size() > (size_t) (2.4 * SR)) { ok = false; std::printf ("      kick %s is too long\n", drumSampleName (i)); }
        }
        CHECK (kicks >= 35 && ok, "%d synthesised kicks settle in the sub range with sane lengths", kicks);
        for (const char* g : { "HOUSE", "TECHNO", "UKG", "JUNGLE" })
        {
            int c = 0; for (int i = 0; i < kNumDrumSamples; ++i) c += drumSampleCategory (i) == "KICK" && drumSampleGroup (i) == g;
            CHECK (c >= 9, "kick group %s has %d kicks", g, c);
        }
        int bongo = 0, conga = 0, metal = 0;
        for (int i = 0; i < kNumDrumSamples; ++i) { bongo += drumSampleGroup (i) == "BONGO"; conga += drumSampleGroup (i) == "CONGA"; metal += drumSampleCategory (i) == "METAL"; }
        CHECK (bongo >= 5 && conga >= 5 && metal >= 15, "percussion families: %d bongos, %d congas, %d metal sounds", bongo, conga, metal);
    }
    // --- every factory kit parses, plays, and has two named, connected macros
    {
        const auto& kits = factoryPresets();
        CHECK (presetdata::errors().empty(), "all %d kits parse without errors", (int) kits.size());
        int noMacros = 0, noDrums = 0;
        for (const auto& k : kits)
        {
            if (k.name == "INIT") continue;
            if (! k.hasDrums) ++noDrums;
            int connected[kNumMacros] = {};
            for (const auto& v : k.values) if (v.idx >= MX1_SRC && v.idx < MX1_SRC + 3 * kNumMatrixSlots && (v.idx - MX1_SRC) % 3 == 0) { const int s2 = (int) v.value; if (s2 >= 1 && s2 <= kNumMacros) connected[s2 - 1]++; }
            for (int i = 0; i < 2; ++i) if (k.macroName[i].empty() || connected[i] == 0) { ++noMacros; break; }
        }
        CHECK (noMacros == 0 && noDrums == 0, "every kit has a drum pattern and two named, connected macros (%d without)", noMacros);
        bool loud = true; int tried = 0;
        for (size_t idx = 1; idx < kits.size(); idx += 3)
        {
            const auto& k = kits[idx];
            AtomicDrumPattern dp; for (int i = 0; i < kNumPads; ++i) { if (k.lane[i].empty()) dp.clearLane (i); else dp.setLane (i, k.lane[i]); }
            HbEngine e; e.prepare (SR, &dp);
            float vals[P_COUNT]; presetToValues (k, vals);
            HbEngine::Transport tr; tr.playing = true; tr.havePpq = true; tr.bpm = 120.0;
            const HbParams hp = makeHbParams (vals);
            double en = 0; float pk = 0; bool fin = true;
            for (int b = 0; b < 700; ++b)
            {
                tr.ppq = b * 128 / SR * QPS; e.beginBlock (hp, tr);
                for (int i = 0; i < 128; ++i) { float l, r; e.renderSample (l, r); fin = fin && std::isfinite (l) && std::isfinite (r); en += l * l; pk = std::max (pk, std::fabs (l)); }
            }
            ++tried;
            if (! fin || en < 1.0 || pk > 1.05f) { loud = false; std::printf ("      kit %s/%s: finite %d energy %.1f peak %.2f\n", k.category.c_str(), k.name.c_str(), fin, en, pk); }
        }
        CHECK (loud && tried > 20, "sampled kits (%d) play, stay finite and stay below clipping", tried);
    }
    // --- every kit macro audibly changes its kit
    {
        const auto& kits = factoryPresets(); int tested = 0, flat = 0;
        for (size_t idx = 1; idx < kits.size(); ++idx)
        {
            const auto& k = kits[idx];
            for (int m = 0; m < 2; ++m)
            {
                std::vector<float> out[2];
                for (int hi = 0; hi < 2; ++hi)
                {
                    AtomicDrumPattern dp; for (int i = 0; i < kNumPads; ++i) { if (k.lane[i].empty()) dp.clearLane (i); else dp.setLane (i, k.lane[i]); }
                    HbEngine e; e.prepare (SR, &dp);
                    float vals[P_COUNT]; presetToValues (k, vals);
                    float live[P_COUNT]; for (int i = 0; i < P_COUNT; ++i) live[i] = vals[i];
                    for (int q = 0; q < kNumMacros; ++q) live[MACRO1 + q] = 0.0f;
                    live[MACRO1 + m] = hi ? 1.0f : 0.0f;
                    const HbParams hp = buildHbParams (vals, vals, 0.0f, live);
                    HbEngine::Transport tr; tr.playing = true; tr.havePpq = true; tr.bpm = 120.0;
                    for (int b = 0; b < 520; ++b)
                    {
                        tr.ppq = b * 128 / SR * QPS; e.beginBlock (hp, tr);
                        for (int i = 0; i < 128; ++i) { float l, r; e.renderSample (l, r); out[hi].push_back (l); }
                    }
                }
                double d = 0, en = 1e-9;
                for (size_t i = 0; i < out[0].size(); ++i) { const double x = out[1][i] - out[0][i]; d += x * x; en += (double) out[0][i] * out[0][i]; }
                ++tested;
                if (std::sqrt (d / en) < 0.02) { ++flat; std::printf ("      %s/%s macro %d (%s) barely changes the kit (%.3f)\n", k.category.c_str(), k.name.c_str(), m + 1, k.macroName[m].c_str(), std::sqrt (d / en)); }
            }
        }
        CHECK (flat == 0, "every kit macro audibly changes the sound (%d tested, %d flat)", tested, flat);
    }
    // --- velocity: a soft step is quieter and duller than a hard one; old 0/1/2 patterns map onto velocities
    {
        auto hit = [&] (int vel, float& peak, float& bright)
        {
            AtomicDrumPattern dp; for (int i = 0; i < kNumPads; ++i) dp.clearLane (i); dp.set (0, 0, vel); dp.setLength (0, 16);
            HbEngine e; e.prepare (SR, &dp);
            float vals[P_COUNT]; defaultValues (vals);
            vals[PAD1_SMP] = (float) drumSampleIndex ("TICK"); vals[PAD1_LVL] = 1.0f;
            vals[FX1_TYPE] = 0; vals[FX2_TYPE] = 0; vals[FX3_TYPE] = 0; vals[FX4_TYPE] = 0; vals[DLY_MIX] = 0; vals[D_TYPE] = 0;
            const HbParams hp = makeHbParams (vals);
            HbEngine::Transport tr; tr.bpm = 120.0; tr.havePpq = true; tr.playing = true; tr.ppq = 0.0;
            peak = 0.0f; double hf = 0.0, all = 1e-12; float prev = 0.0f;
            for (int b = 0; b < 40; ++b)
            {
                tr.ppq = b * 256 / SR * QPS;
                e.beginBlock (hp, tr);
                for (int i = 0; i < 256; ++i) { float l, r; e.renderSample (l, r); peak = std::max (peak, std::fabs (l)); const float d = l - prev; hf += d * d; all += l * l; prev = l; }
            }
            bright = (float) (hf / all);
        };
        float pHi, bHi, pLo, bLo;
        hit (127, pHi, bHi); hit (40, pLo, bLo);
        CHECK (pHi > 0.01f && pLo > 0.0005f, "velocity: both hits are audible (%.3f / %.3f)", pHi, pLo);
        CHECK (pLo < pHi * 0.6f, "velocity: a soft hit is clearly quieter (%.3f vs %.3f)", pLo, pHi);
        CHECK (bLo < bHi, "velocity: a soft hit is duller (%.4f vs %.4f)", bLo, bHi);
        CHECK (velFromLegacy (0) == 0 && velFromLegacy (1) == kVelHit && velFromLegacy (2) == kVelAccent, "velocity: old 0 / 1 / 2 patterns map to off / hit / accent");
        std::mt19937 rng (3); std::array<uint8_t, kDrumSteps> lane; int ghost = 0, loud = 0, bad = 0;
        for (int k = 0; k < 200; ++k) { generateDrumLane (rng, "HAT", lane, 0.6f); for (auto v : lane) { if (v > 0 && v < 75) ++ghost; if (v >= 110) ++loud; if (v > 127) ++bad; } }
        CHECK (ghost > 50 && loud > 50 && bad == 0, "velocity: generated lanes mix ghost notes (%d) and strong hits (%d)", ghost, loud);
    }
    // --- the doubled, off-beat first hit: replay a host that wobbles
    {
        // hits on steps 1 and 16 of a 16-step lane (two hits per bar). A well-behaved clock gives exactly two onsets per bar (a doubled, off-beat first hit would be a third),
        // whatever the host's playhead does in the first blocks after Play and at block boundaries.
        auto run = [&] (int scenario, int bars, std::vector<int>& onsetPos)
        {
            AtomicDrumPattern dp; for (int i = 0; i < kNumPads; ++i) dp.clearLane (i); dp.setLane (0, "X..............."); dp.setLane (1, "...............x");
            HbEngine e; e.prepare (SR, &dp);
            float vals[P_COUNT]; defaultValues (vals);
            vals[PAD1_SMP] = (float) drumSampleIndex ("909"); vals[PAD1_LVL] = 1.0f; vals[PAD2_SMP] = (float) drumSampleIndex ("TICK"); vals[PAD2_LVL] = 1.0f; vals[PAD2_DEC] = 0.3f; vals[FX1_TYPE] = 0; vals[FX2_TYPE] = 0; vals[FX3_TYPE] = 0; vals[FX4_TYPE] = 0; vals[DLY_MIX] = 0; vals[D_TYPE] = 0;
            const HbParams hp = makeHbParams (vals);
            HbEngine::Transport tr; tr.bpm = 120.0; tr.havePpq = true;
            std::mt19937 rng (7 + (unsigned) scenario);
            const int block = 256, blocks = (int) (bars * 2.0 * SR / block);
            std::vector<float> out;
            for (int b = -2; b < blocks; ++b)
            {
                const double truePpq = std::max (0, b) * block / SR * QPS;
                tr.playing = b >= 0;
                double ppq = truePpq;
                if (b == 0 && scenario >= 1) ppq = -0.004;                       // the host reports a hair before zero on the first block
                if (b == 1 && scenario >= 1) ppq = 0.0;                          // ... then slips back to exactly zero (a step backwards)
                if (b >= 2 && scenario == 2) ppq += std::uniform_real_distribution<double> (-0.005, 0.005) (rng);       // block-to-block jitter
                if (b >= 2 && scenario == 3 && b % 7 == 0) ppq -= 0.02;          // an occasional larger slip backwards
                if (b == 1 && scenario == 4) ppq = -0.0005;                      // the playhead steps back across the start right after Play (the reported glitch)
                if (b == 2 && scenario == 4) ppq = truePpq - 0.0004;
                tr.ppq = ppq;
                e.beginBlock (hp, tr);
                for (int i = 0; i < block; ++i) { float l, r; e.renderSample (l, r); out.push_back (l); }
            }
            onsetPos = onsets (out);
        };
        for (int sc = 0; sc <= 4; ++sc)
        {
            std::vector<int> on; run (sc, 4, on);
            const int bar = (int) (2.0 * SR);
            // expect 4 onsets (one per bar, offset by the two idle blocks); allow +-30 samples around each bar start
            const int idle = 2 * 256;
            const int last = (int) (3.75 / QPS * SR);                      // step 16 of 16 sits at 3.75 quarters
            bool good = on.size() == 8;
            for (size_t i = 0; i < on.size() && i < 8; ++i) good = good && std::abs (on[i] - (idle + (int) (i / 2) * bar + (i % 2 ? last : 0))) < (i == 0 ? 160 : 70);   // the first hit may follow the host's own -4 ms report
            std::printf ("      scenario %d: onsets", sc); for (int x : on) std::printf (" %d", x - idle); std::printf ("\n");
            CHECK (good, "host scenario %d: no doubled or off-beat hits, every hit on its step (%d onsets)", sc, (int) on.size());
        }
    }
    // --- the kit randomiser gives playable, in-range kits
    {
        std::mt19937 rng (11); float v[P_COUNT]; defaultValues (v); bool ok = true;
        for (int t = 0; t < 100; ++t)
        {
            randomizeKit (rng, v, 1.0f);
            for (int i = 0; i < P_COUNT; ++i) ok = ok && v[i] >= kSpecs[i].min - 1e-4f && v[i] <= kSpecs[i].max + 1e-4f;
            ok = ok && drumSampleCategory ((int) v[PAD1_SMP]) == "KICK";
        }
        CHECK (ok, "randomiser keeps values in range and always puts a kick on pad 1");
    }

    // --- stems: each pad rendered alone through the whole bus, as a seamless loop (the same procedure the plugin's DRAG STEMS uses)
    {
        auto stem = [&] (AtomicDrumPattern& p, int solo)
        {
            float vals[P_COUNT]; defaultValues (vals);
            HbParams hb = buildHbParams (vals, vals, 0.0f, vals);
            hb.drums.on = true; hb.drums.freeRun = false;
            if (solo >= 0) for (int k = 0; k < kNumPads; ++k) if (k != solo) hb.drums.pad[k].mute = true;
            const double loopQ = 16 * seqRateQuarters (0);
            const int len = (int) std::lround (loopQ * 60.0 / BPM * SR);
            auto eng = std::make_unique<HbEngine>();
            eng->prepare (SR, &p);
            HbEngine::Transport tr; tr.bpm = BPM; tr.playing = true; tr.havePpq = true;
            std::vector<float> out ((size_t) len);
            for (int c = 0; c < 3; ++c)
                for (int i = 0; i < len; ++i)
                {
                    if (i % 256 == 0) { tr.ppq = c * loopQ + i / SR * QPS; eng->beginBlock (hb, tr); }
                    float l, r; eng->renderSample (l, r);
                    if (c == 2) out[(size_t) i] = l;
                }
            return out;
        };
        AtomicDrumPattern sp;
        for (int i = 0; i < kNumPads; ++i) sp.clearLane (i);
        sp.setLane (0, "x...x...x...x...");
        sp.setLane (1, "....x.......x...");
        sp.setLane (2, "..x...x...x...x.");
        const auto mix = stem (sp, -1), kick = stem (sp, 0), snare = stem (sp, 1), hat = stem (sp, 2), none = stem (sp, 5);
        std::vector<float> sum (mix.size());
        for (size_t i = 0; i < mix.size(); ++i) sum[i] = kick[i] + snare[i] + hat[i];
        double err = 0, ref = 0;
        for (size_t i = 0; i < mix.size(); ++i) { err += (double) (mix[i] - sum[i]) * (mix[i] - sum[i]); ref += (double) mix[i] * mix[i]; }
        std::printf ("      stems vs mix: error %.4f of %.4f\n", std::sqrt (err / mix.size()), std::sqrt (ref / mix.size()));
        CHECK (rms (kick, 0, (int) kick.size()) > 0.01 && rms (snare, 0, (int) snare.size()) > 0.01, "a stem has the pad's hits in it");
        CHECK (rms (none, 0, (int) none.size()) < 1.0e-6, "a pad with no hits gives a silent stem");
        CHECK (std::sqrt (err / ref) < 0.12, "the stems add up to the full mix");
        CHECK (std::fabs (kick[0]) > 0.001f || std::fabs (kick[40]) > 0.001f, "the hit on step 1 sits right at the start of the loop");
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}

// Offline tests for the drum machine and sampler. Build: g++ -std=c++17 -O2 -I../Source/DSP test_drums.cpp
#include <cstdio>
#include "EngineGlue.h"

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
    return makeSynthParams (vals).drums;
}

int main()
{
    // --- library
    CHECK (kNumDrumSamples >= 100, "library has %d sounds", kNumDrumSamples);
    bool namesOk = true;
    for (int i = 0; i < kNumPads; ++i) namesOk = namesOk && kDefaultPadSample[i] >= 0;
    CHECK (namesOk, "every default pad sound exists in the library");
    {
        bool unique = true;
        for (int i = 0; i < kNumDrumSamples; ++i) for (int j = i + 1; j < kNumDrumSamples; ++j) if (std::strcmp (drumSampleName (i), drumSampleName (j)) == 0) unique = false;
        CHECK (unique, "library names are unique");
        bool cats = true;
        for (int i = 0; i < kNumDrumSamples; ++i) { bool f = false; for (const char* c : kDrumCategories) f = f || std::strcmp (c, drumSampleCategory (i)) == 0; cats = cats && f; }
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
        DrumParams p = defaultParams(); p.on = false; p.midiPads = true; m.setParams (p); m.flush();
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
    // --- engine: drums THRU the effects, MIDI keys do not reach the synth
    {
        AtomicPattern sp; sp.assign (defaultPattern());
        AtomicDrumPattern dp; for (int i = 1; i < kNumPads; ++i) dp.clearLane (i); dp.setLane (0, "x...x...x...x...");
        AcidEngine eng; eng.prepare (SR, &sp, &dp);
        float vals[P_COUNT]; defaultValues (vals);
        vals[DR_ON] = 1; vals[DR_FREE] = 1; vals[DR_MIDI] = 1; vals[FX1_TYPE] = dsp::fx::REVERB; vals[FX1_MIX] = 0.5f; vals[FX1_P1] = 0.8f;
        const SynthParams synth = makeSynthParams (vals);
        AcidEngine::Transport tr; tr.playing = false;
        eng.beginBlock (synth, makeSeqParams (vals), makeGenSettings (vals), tr);
        eng.noteOn (36, 100);          // a pad key, not a synth note
        double e = 0; bool fin = true;
        for (int i = 0; i < (int) (SR * 2); ++i) { float l, r; eng.renderSample (l, r); e += l * l; fin = fin && std::isfinite (l) && std::isfinite (r); }
        CHECK (fin && e > 1.0, "engine plays drums through the effects rack (energy %.1f)", e);
        vals[DR_ROUTE] = 1; const SynthParams dry = makeSynthParams (vals);
        eng.flush(); eng.beginBlock (dry, makeSeqParams (vals), makeGenSettings (vals), tr);
        double e2 = 0; for (int i = 0; i < (int) (SR * 2); ++i) { float l, r; eng.renderSample (l, r); e2 += l * l; }
        CHECK (e2 > 1.0, "DRY routing also plays");
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}

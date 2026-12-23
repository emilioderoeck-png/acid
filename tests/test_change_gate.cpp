// A whole new sound must reach the audio thread as one step (DSP/ChangeGate.h), and the sample library must never be
// built, or waited for, by a caller that only asks whether it is ready.
//   c++ -std=c++17 -O2 -pthread -I../Source/DSP test_change_gate.cpp -o t && ./t
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>
#include "ChangeGate.h"
#include "EngineGlue.h"

static int fails = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; }

int main()
{
    // ---- writers on two threads (nested too) fill 180 values one at a time; the reader must only ever see whole sets
    {
        constexpr int N = 180;
        ChangeGate gate;
        std::array<std::atomic<float>, N> v {};
        std::atomic<bool> run { true };
        std::atomic<int> torn { 0 }, accepted { 0 };
        std::thread reader ([&]
        {
            uint32_t last = 0;
            while (run)
            {
                float got[N]; uint32_t n = 0;
                if (gate.tryRead ([&] { for (int i = 0; i < N; ++i) got[i] = v[(size_t) i].load(); }, n))
                {
                    ++accepted;
                    for (int i = 1; i < N; ++i) if (got[i] != got[0]) { ++torn; break; }
                    if (n < last) ++torn;
                    last = n;
                }
            }
        });
        std::atomic<int> turn { 0 };                        // (the writers take turns: each set is one value throughout)
        auto writer = [&] (int me)
        {
            for (int k = 0; k < 4000; ++k)
            {
                while (turn.load() % 2 != me) std::this_thread::yield();
                gate.begin(); gate.begin();
                for (int i = 0; i < N; ++i) v[(size_t) i].store ((float) (k * 2 + me));
                gate.end (false); gate.end (true);
                ++turn;
                if (k % 16 == 0) std::this_thread::sleep_for (std::chrono::microseconds (50));
            }
        };
        std::thread a (writer, 0), b (writer, 1);
        a.join(); b.join();
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
        run = false; reader.join();
        uint32_t n = 0;
        check (torn == 0 && accepted > 0, "no half-written set was ever accepted");
        check (gate.tryRead ([] {}, n) && n == 8000, "the gate opens again after the last nested change, and counted every clean switch");
    }

    // ---- a scope that is left by an exception still opens the gate
    {
        ChangeGate gate;
        struct Scope { ChangeGate& g; explicit Scope (ChangeGate& x) : g (x) { g.begin(); } ~Scope() { g.end (true); } };
        try { Scope s (gate); uint32_t n; check (! gate.tryRead ([] {}, n), "shut while a change is being made"); throw 1; }
        catch (int) {}
        uint32_t n = 0;
        check (gate.tryRead ([] {}, n) && n == 1, "open again after an exception");
    }

    // ---- the fade: down to nothing, switch, back to full, and untouched when there is nothing to do
    {
        CleanSwitch s;
        s.prepare (48000.0);
        check (s.idle() && ! s.pending(), "idle to begin with");
        s.request();
        int down = 0; float last = 1.0f; bool smooth = true;
        while (! s.fadedOut() && down < 10000) { const float g = s.next(); smooth &= g <= last && last - g < 0.01f; last = g; ++down; }
        s.switched();
        int up = 0;
        while (! s.idle() && up < 10000) { const float g = s.next(); smooth &= g >= last && g - last < 0.01f; last = g; ++up; }
        check (smooth && down >= 190 && down <= 196 && up >= 190 && up <= 196, "a few milliseconds out and back, no jumps");
    }

    // ---- a live engine never builds the sampler library; it plays as soon as somebody else has
    {
        float v[P_COUNT]; defaultValues (v); v[SMP_LEVEL] = 1.0f; v[SMP_SND] = 0.0f; v[SEQ_ON] = 0.0f;
        v[O1_LEVEL] = v[O2_LEVEL] = v[O3_LEVEL] = v[NOISE] = 0.0f;
        auto pat = std::make_unique<AtomicPattern>(); pat->assignAll (defaultPattern());
        auto e = std::make_unique<AcidEngine>(); wt::prepare(); e->prepare (44100.0, pat.get()); e->setMayWaitForLibrary (false);
        AcidEngine::Transport t;
        auto block = [&] { e->beginBlock (buildSynthParams (v, v, 0, v), makeSeqParams (v), makeGenSettings (v), t); float peak = 0;
                           for (int i = 0; i < 512; ++i) { float l, r; e->renderSample (l, r); peak = std::max (peak, std::fabs (l)); } return peak; };
        block(); e->noteOn (48, 100);
        const float before = block();
        check (DrumLibrary::ready() == nullptr, "the audio side did not build the library");
        check (before < 1.0e-4f, "library sounds are silent until it is there");
        DrumLibrary::get();
        e->noteOff (48); block(); e->noteOn (48, 100);
        check (DrumLibrary::ready() != nullptr && std::max (block(), block()) > 0.01f, "and sound once it is");
    }

    std::printf (fails == 0 ? "\nAll change-gate tests passed.\n" : "\n%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}

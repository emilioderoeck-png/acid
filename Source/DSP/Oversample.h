#pragma once
// 2x oversampling for the synth voice's nonlinear stages. No JUCE dependency.
//
// A linear-phase halfband FIR goes up and comes down again, so one stage delays by exactly kOsDelay samples of the base rate.
// A stage that does not need oversampling is delayed by the same amount, so switching it in or out never moves the signal,
// and paths that are mixed with it can be delayed to match (no comb filtering).

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp
{
    constexpr int kOsK     = 8;
    constexpr int kOsDelay = 2 * kOsK - 1;          // 15 samples (the filter has 4 K - 1 = 31 taps)
    constexpr int kOsTaps  = 2 * kOsK;              // the taps at even positions; of the odd ones only the centre (0.5) is not zero

    inline const std::array<float, kOsTaps>& halfbandTaps()
    {
        static const std::array<float, kOsTaps> taps = []
        {
            const auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int i = 1; i < 30; ++i) { term *= (x / (2.0 * i)) * (x / (2.0 * i)); sum += term; } return sum; };
            constexpr double beta = 7.0, pi = 3.14159265358979323846;
            std::array<double, kOsTaps> h {};
            double sum = 0.0;
            for (int j = 0; j < kOsTaps; ++j)
            {
                const double n = 2 * j - kOsDelay, w = n / (double) (kOsDelay + 1);       // odd offset from the centre
                h[(size_t) j] = std::sin (pi * n / 2.0) / (pi * n) * bessel (beta * std::sqrt (1.0 - w * w)) / bessel (beta);
                sum += h[(size_t) j];
            }
            std::array<float, kOsTaps> out {};
            for (int j = 0; j < kOsTaps; ++j) out[(size_t) j] = (float) (h[(size_t) j] * 0.5 / sum);      // unity gain at DC
            return out;
        }();
        return taps;
    }

    // a plain delay of kOsDelay samples
    struct OsDelay
    {
        std::array<float, kOsDelay> buf {};
        int pos = 0;
        void reset() { buf.fill (0.0f); pos = 0; }
        float process (float x)
        {
            const float y = buf[(size_t) pos];
            buf[(size_t) pos] = x;
            if (++pos >= kOsDelay) pos = 0;
            return y;
        }
    };

    // a history that can be read back as one contiguous run: at (0) is the newest sample
    struct OsHistory
    {
        std::array<float, 2 * kOsTaps> buf {};
        int pos = 0;
        void reset() { buf.fill (0.0f); pos = 0; }
        void push (float x) { pos = pos == 0 ? kOsTaps - 1 : pos - 1; buf[(size_t) pos] = buf[(size_t) (pos + kOsTaps)] = x; }
        float at (int i) const { return buf[(size_t) (pos + i)]; }
    };

    // one channel: up to two samples, and back down
    struct Halfband
    {
        OsHistory in, even, odd;

        void reset() { in.reset(); even.reset(); odd.reset(); }

        void up (float x, float& a, float& b)
        {
            const auto& h = halfbandTaps();
            in.push (x);
            float sum = 0.0f;
            for (int j = 0; j < kOsTaps; ++j) sum += h[(size_t) j] * in.at (j);
            a = 2.0f * sum;
            b = in.at (kOsK - 1);
        }

        float down (float a, float b)
        {
            const auto& h = halfbandTaps();
            even.push (a);
            odd.push (b);
            float sum = 0.0f;
            for (int j = 0; j < kOsTaps; ++j) sum += h[(size_t) j] * even.at (j);
            return sum + 0.5f * odd.at (kOsK);
        }
    };

    // one stereo stage of the voice
    struct OsStage
    {
        Halfband hbL, hbR;
        OsDelay  dlL, dlR;
        bool wasOver = false;

        void reset() { hbL.reset(); hbR.reset(); dlL.reset(); dlR.reset(); }

        // fn (l, r) processes one sample in place: called twice at double rate, or once at the base rate
        template <typename F>
        void process (float& l, float& r, bool oversample, F&& fn)
        {
            if (oversample != wasOver) { reset(); wasOver = oversample; }
            if (oversample)
            {
                float l0, l1, r0, r1;
                hbL.up (l, l0, l1);
                hbR.up (r, r0, r1);
                fn (l0, r0);
                fn (l1, r1);
                l = hbL.down (l0, l1);
                r = hbR.down (r0, r1);
            }
            else
            {
                fn (l, r);
                l = dlL.process (l);
                r = dlR.process (r);
            }
        }
    };
}

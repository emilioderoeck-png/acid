#pragma once
// The filter library: 30 filter types behind one stereo unit. No JUCE dependency.
//
//   0-3   303 ladder family (the original sound): LP18, LP24, BP, HP
//   4-11  state-variable family: LP12, LP36, MS-20 style LP, LP6, HP12, HP24, BP12, BP24
//   12-17 notch / peak / shelves / DJ sweep
//   18-19 phasers (4 and 8 stage, resonance = feedback)
//   20-24 comb filters: comb +, comb -, flanger +, flanger -, damped string resonator
//   25    vowel (formant) filter: the cutoff sweeps A-E-I-O-U
//   26    ring modulator (cutoff = carrier frequency)
//   27    scream (hard-driven resonant LP)
//   28-29 frequency shifter up / down (cutoff = shift amount)
//
// Every type is driven by the same two controls: cutoff (Hz) and resonance (0..1).

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace dsp
{
    namespace FT
    {
        constexpr int LP18 = 0, LP24 = 1, BP_LADDER = 2, HP_LADDER = 3, LP12 = 4, LP36 = 5, LP_MS20 = 6, LP6 = 7,
                      HP12 = 8, HP24 = 9, BP12 = 10, BP24 = 11, NOTCH = 12, NOTCH2 = 13, PEAK = 14, LSHELF = 15,
                      HSHELF = 16, DJ = 17, PHASER4 = 18, PHASER8 = 19, COMB_P = 20, COMB_N = 21, FLANGE_P = 22,
                      FLANGE_N = 23, STRING = 24, VOWEL = 25, RINGMOD = 26, SCREAM = 27, SHIFT_UP = 28, SHIFT_DN = 29,
                      COUNT = 30;
    }

    constexpr float kFilterPi = 3.14159265358979f;

    // ------------------------------------------------------------------ the 303-style ladder
    // 4 one-pole stages with tanh in every stage and resonance feedback.
    struct Ladder
    {
        float s[4]  = { 0.0f, 0.0f, 0.0f, 0.0f };
        float th[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        float process (float in, float g, float k, int type)
        {
            const float u = std::tanh (in - k * s[3]);
            s[0] += g * (u     - th[0]); th[0] = std::tanh (s[0]);
            s[1] += g * (th[0] - th[1]); th[1] = std::tanh (s[1]);
            s[2] += g * (th[1] - th[2]); th[2] = std::tanh (s[2]);
            s[3] += g * (th[2] - th[3]); th[3] = std::tanh (s[3]);

            switch (type)
            {
                case FT::LP24:      return s[3];
                case FT::BP_LADDER: return s[1] - 2.0f * s[2] + s[3];
                case FT::HP_LADDER: return u - 4.0f * s[0] + 6.0f * s[1] - 4.0f * s[2] + s[3];
                default:            return s[2];
            }
        }
    };

    // ------------------------------------------------------------------ state-variable filter (trapezoidal, always stable)
    struct SvfCoef
    {
        float k = 1.4142f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

        void set (float fc, float damping, float invSr)
        {
            const float g = std::tan (kFilterPi * std::min (fc * invSr, 0.45f));
            k  = damping;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }
    };

    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;

        inline void run (float v0, const SvfCoef& c, float& lp, float& bp, float& hp)
        {
            const float v3 = v0 - ic2;
            const float v1 = c.a1 * ic1 + c.a2 * v3;
            const float v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            lp = v2; bp = v1; hp = v0 - c.k * v1 - v2;
        }
    };

    // second-order allpass section for the Hilbert network: y[n] = a2 * (x[n] + y[n-2]) - x[n-2]
    struct Ap2
    {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        inline float run (float x, float a2)
        {
            const float y = a2 * (x + y2) - x2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
    };

    // ------------------------------------------------------------------ the unit
    class FilterUnit
    {
    public:
        void prepare (double sr)
        {
            sampleRate = (float) sr;
            invSr = 1.0f / sampleRate;
            delaySize = (int) (sampleRate / 15.0f) + 8;
            for (auto& b : delay) b.assign ((size_t) delaySize, 0.0f);
            reset();
        }

        void reset()
        {
            for (auto& c : ch) c = Chan();
            for (auto& b : delay) std::fill (b.begin(), b.end(), 0.0f);
            writePos = 0;
            carrier = 0.0f;
            lfo = 0.0f;
        }

        // one stereo sample in place. fc in Hz, res 0..1
        void process (float& l, float& r, int type, float fc, float res)
        {
            fc = std::clamp (fc, 20.0f, 0.45f * sampleRate);
            res = std::clamp (res, 0.0f, 1.0f);

            if (type <= FT::HP_LADDER)
            {
                const float g = 1.0f - std::exp (-2.0f * kFilterPi * fc * invSr);
                // low cutoffs: ease the resonance feedback and its make-up gain, so the bass does not boom or bite
                const float lowAmt = 1.0f - std::clamp ((fc - 60.0f) / 340.0f, 0.0f, 1.0f);
                const float eased = lowAmt * lowAmt * (3.0f - 2.0f * lowAmt);                 // smoothstep: 1 at 60 Hz and below, 0 from 400 Hz up
                const float k = res * 3.9f * (1.0f - 0.22f * eased);
                const float makeup = (1.0f + res * 1.5f * (1.0f - 0.4f * eased)) * (type == FT::BP_LADDER ? 3.0f : 1.0f);
                l = ch[0].ladder.process (l, g, k, type) * makeup;
                r = ch[1].ladder.process (r, g, k, type) * makeup;
                if (type <= FT::LP24)                                                          // the two ladder lowpasses
                {
                    const float tc = tameCoef (fc);
                    l = tameRun (ch[0].tame, l, tc);
                    r = tameRun (ch[1].tame, r, tc);
                }
                return;
            }

            // how "low" the cutoff is: 1 at 60 Hz and below, 0 from 400 Hz up (smooth in between)
            const float lowEase = [&] { const float t = 1.0f - std::clamp ((fc - 60.0f) / 340.0f, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }();
            // the resonant peak of a lowpass at a low cutoff lands on a single loud partial: pull the level back harder there
            const float lpComp = 1.0f + 0.6f * res + 1.4f * res * res * (0.3f + 0.7f * lowEase);

            // shared coefficients
            const float kRes = 1.4142f * std::pow (0.03f, res);            // damping: 1.41 (no peak) down to about 0.04 (Q 24)
            const float kHard = 1.4142f * std::pow (0.012f, res);          // for the aggressive types
            SvfCoef pri, soft, aux1, aux2;
            pri.set (fc, kRes, invSr);
            soft.set (fc, 1.4142f, invSr);

            float in[2] = { l, r }, out[2];

            if (type == FT::NOTCH2)  { aux1.set (fc * 0.8f, 0.9f + 0.5f * (1.0f - res), invSr); aux2.set (fc * 1.25f, 0.9f + 0.5f * (1.0f - res), invSr); }
            if (type == FT::DJ)
            {
                const float pos = std::clamp (std::log (fc / 20.0f) / std::log (1000.0f), 0.0f, 1.0f);   // 0..1 across the cutoff range
                const float f = 20.0f * std::pow (1000.0f, pos < 0.5f ? pos * 2.0f : (pos - 0.5f) * 2.0f);
                pri.set (std::clamp (f, 20.0f, 0.45f * sampleRate), kRes, invSr);
            }

            // formant filter: 3 band-passes whose centre frequencies glide between vowels
            SvfCoef f1c, f2c, f3c;
            if (type == FT::VOWEL)
            {
                static const float table[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                const float pos = std::clamp (std::log2 (fc / 100.0f) / std::log2 (80.0f) * 4.0f, 0.0f, 3.999f);
                const int i = (int) pos;
                const float fr = pos - (float) i;
                const float damp = 0.5f - 0.42f * res;
                f1c.set (table[i][0] * std::pow (table[i + 1][0] / table[i][0], fr), damp, invSr);
                f2c.set (table[i][1] * std::pow (table[i + 1][1] / table[i][1], fr), damp, invSr);
                f3c.set (table[i][2] * std::pow (table[i + 1][2] / table[i][2], fr), damp, invSr);
            }

            // time-based types
            const bool isPhaser = type == FT::PHASER4 || type == FT::PHASER8;
            float apCoef[8] = {};
            const int nAp = type == FT::PHASER8 ? 8 : 4;
            if (isPhaser)
                for (int i = 0; i < nAp; ++i)
                {
                    const float f = std::clamp (fc * std::pow (1.38f, (float) i - 0.5f * (float) (nAp - 1)), 20.0f, 0.45f * sampleRate);
                    const float t = std::tan (kFilterPi * f * invSr);
                    apCoef[i] = (t - 1.0f) / (t + 1.0f);
                }

            const bool isComb = type >= FT::COMB_P && type <= FT::STRING;
            float delaySamples = 0.0f, fb = 0.0f;
            if (isComb)
            {
                lfo += 0.4f * invSr; if (lfo >= 1.0f) lfo -= 1.0f;
                const float wobble = (type == FT::FLANGE_P || type == FT::FLANGE_N) ? 1.0f + 0.22f * std::sin (2.0f * kFilterPi * lfo) : 1.0f;
                delaySamples = std::clamp (sampleRate / fc * wobble, 2.0f, (float) (delaySize - 3));
                switch (type)
                {
                    case FT::COMB_P: case FT::FLANGE_P: fb = 0.96f * res; break;
                    case FT::COMB_N: case FT::FLANGE_N: fb = -0.96f * res; break;
                    default:         fb = 0.74f + 0.255f * res; break;       // string
                }
            }

            const float carrierInc = fc * invSr * (type == FT::SHIFT_UP || type == FT::SHIFT_DN ? 0.25f : 1.0f);
            const float cs = std::sin (2.0f * kFilterPi * carrier), cc = std::cos (2.0f * kFilterPi * carrier);

            for (int c = 0; c < 2; ++c)
            {
                Chan& s = ch[c];
                const float x = in[c];
                float y = x;
                float lp, bp, hp, lp2, bp2, hp2;

                switch (type)
                {
                    case FT::LP12:
                        s.svf[0].run (x, pri, lp, bp, hp);
                        y = lp / lpComp;
                        break;

                    case FT::LP36:
                        s.svf[0].run (x, soft, lp, bp, hp);
                        s.svf[1].run (lp, soft, lp2, bp2, hp2);
                        s.svf[2].run (lp2, pri, lp, bp, hp);
                        y = lp / lpComp;
                        break;

                    case FT::LP_MS20:
                    {
                        SvfCoef c2; c2.set (fc, kHard, invSr);
                        s.svf[0].run (std::tanh (1.6f * x), c2, lp, bp, hp);
                        s.svf[0].ic1 = std::tanh (s.svf[0].ic1);               // the band state saturates: resonance screams instead of exploding
                        y = lp * 0.8f;
                        break;
                    }

                    case FT::SCREAM:
                    {
                        SvfCoef c2; c2.set (fc, kHard, invSr);
                        s.svf[0].run (std::tanh (5.0f * x), c2, lp, bp, hp);
                        s.svf[0].ic1 = std::tanh (1.5f * s.svf[0].ic1);
                        y = std::tanh (1.8f * (lp + 0.25f * bp)) * 0.5f;
                        break;
                    }

                    case FT::LP6:
                    {
                        const float g1 = std::tan (kFilterPi * std::min (fc * invSr, 0.45f));
                        const float gg = g1 / (1.0f + g1);
                        const float v = (x - s.onePole) * gg;
                        y = v + s.onePole;
                        s.onePole = y + v;
                        break;
                    }

                    case FT::HP12:
                        s.svf[0].run (x, pri, lp, bp, hp);
                        y = hp / (1.0f + 0.6f * res);
                        break;

                    case FT::HP24:
                        s.svf[0].run (x, soft, lp, bp, hp);
                        s.svf[1].run (hp, pri, lp2, bp2, hp2);
                        y = hp2 / (1.0f + 0.6f * res);
                        break;

                    case FT::BP12:
                        s.svf[0].run (x, pri, lp, bp, hp);
                        y = pri.k * bp * (1.0f + 0.5f * res);
                        break;

                    case FT::BP24:
                    {
                        s.svf[0].run (x, pri, lp, bp, hp);
                        s.svf[1].run (pri.k * bp, pri, lp2, bp2, hp2);
                        y = pri.k * bp2 * (1.0f + 0.8f * res);
                        break;
                    }

                    case FT::NOTCH:
                        s.svf[0].run (x, pri, lp, bp, hp);
                        y = lp + hp;
                        break;

                    case FT::NOTCH2:
                        s.svf[0].run (x, aux1, lp, bp, hp);
                        s.svf[1].run (lp + hp, aux2, lp2, bp2, hp2);
                        y = lp2 + hp2;
                        break;

                    case FT::PEAK:
                    {
                        SvfCoef c2; c2.set (fc, 0.5f, invSr);
                        s.svf[0].run (x, c2, lp, bp, hp);
                        const float gain = std::pow (10.0f, res * 18.0f / 20.0f);
                        y = x + (gain - 1.0f) * 0.5f * bp;
                        y /= (1.0f + 0.12f * (gain - 1.0f));
                        break;
                    }

                    case FT::LSHELF:
                    {
                        SvfCoef c2; c2.set (fc, 1.4142f, invSr);
                        s.svf[0].run (x, c2, lp, bp, hp);
                        const float gain = std::pow (10.0f, (res - 0.5f) * 24.0f / 20.0f);
                        y = x + (gain - 1.0f) * lp;
                        break;
                    }

                    case FT::HSHELF:
                    {
                        SvfCoef c2; c2.set (fc, 1.4142f, invSr);
                        s.svf[0].run (x, c2, lp, bp, hp);
                        const float gain = std::pow (10.0f, (res - 0.5f) * 24.0f / 20.0f);
                        y = x + (gain - 1.0f) * hp;
                        break;
                    }

                    case FT::DJ:
                    {
                        const float pos = std::clamp (std::log (std::clamp (fc, 20.0f, 20000.0f) / 20.0f) / std::log (1000.0f), 0.0f, 1.0f);
                        s.svf[0].run (x, pri, lp, bp, hp);
                        y = (pos < 0.5f ? lp : hp) / (1.0f + 0.6f * res);
                        break;
                    }

                    case FT::PHASER4: case FT::PHASER8:
                    {
                        // the allpass states can grow when the cutoff is modulated hard with feedback on, so every stage is bounded
                        float v = std::clamp (x + s.phaseFb * (res * 0.9f), -6.0f, 6.0f);
                        for (int i = 0; i < nAp; ++i)
                        {
                            const float o = std::clamp (apCoef[i] * v + s.apZ[(size_t) i], -6.0f, 6.0f);
                            s.apZ[(size_t) i] = std::clamp (v - apCoef[i] * o, -6.0f, 6.0f);
                            v = o;
                        }
                        s.phaseFb = v;
                        y = 0.5f * (x + v) / (1.0f + 1.2f * res);
                        break;
                    }

                    case FT::COMB_P: case FT::COMB_N: case FT::FLANGE_P: case FT::FLANGE_N: case FT::STRING:
                    {
                        auto& buf = delay[(size_t) c];
                        float rp = (float) writePos - delaySamples;
                        if (rp < 0.0f) rp += (float) delaySize;
                        const int i0 = (int) rp;
                        const int i1 = i0 + 1 >= delaySize ? 0 : i0 + 1;
                        const float fr = rp - (float) i0;
                        float d = buf[(size_t) i0] + fr * (buf[(size_t) i1] - buf[(size_t) i0]);

                        if (type == FT::STRING)
                        {
                            s.damp += (d - s.damp) * 0.55f;      // each trip round the loop loses some highs
                            d = s.damp;
                        }

                        const float w = x + fb * d;
                        buf[(size_t) writePos] = std::clamp (w, -8.0f, 8.0f);

                        if (type == FT::FLANGE_P || type == FT::FLANGE_N) y = 0.5f * (x + d);
                        else if (type == FT::STRING)                      y = w * (1.0f - fb) * 2.6f;
                        else                                              y = w * (1.0f - std::fabs (fb) * 0.75f);
                        break;
                    }

                    case FT::VOWEL:
                    {
                        float a, b2, c3, dummy1, dummy2, dummy3;
                        s.svf[0].run (x, f1c, a, b2, dummy1);
                        const float p1 = f1c.k * b2;
                        s.svf[1].run (x, f2c, a, b2, dummy2);
                        const float p2 = f2c.k * b2;
                        s.svf[2].run (x, f3c, a, c3, dummy3);
                        const float p3 = f3c.k * c3;
                        y = (1.0f * p1 + 0.75f * p2 + 0.5f * p3) * 1.9f;
                        break;
                    }

                    case FT::RINGMOD:
                    {
                        const float amount = 0.35f + 0.65f * res;
                        y = x * (1.0f - amount) + amount * x * cs * 1.15f;
                        break;
                    }

                    case FT::SHIFT_UP: case FT::SHIFT_DN:
                    {
                        // Hilbert pair (Niemitalo's 8th-order allpass network): the signal and a copy rotated by 90 degrees
                        static const float a1sq[4] = { 0.6923878f * 0.6923878f, 0.9360654322959f * 0.9360654322959f, 0.9882295226860f * 0.9882295226860f, 0.9987488452737f * 0.9987488452737f };
                        static const float a2sq[4] = { 0.4021921162426f * 0.4021921162426f, 0.8561710882420f * 0.8561710882420f, 0.9722909545651f * 0.9722909545651f, 0.9952884791278f * 0.9952884791278f };
                        float p1 = x, p2 = s.hilbertDelay;
                        s.hilbertDelay = x;
                        for (int i = 0; i < 4; ++i) { p1 = s.hA[(size_t) i].run (p1, a1sq[i]); p2 = s.hB[(size_t) i].run (p2, a2sq[i]); }
                        const float sign = type == FT::SHIFT_UP ? -1.0f : 1.0f;     // sign checked against the measured spectrum in test_filters.cpp
                        const float shifted = p1 * cc - sign * p2 * cs;
                        const float amount = 0.5f + 0.5f * res;
                        y = x * (1.0f - amount) + shifted * amount;
                        break;
                    }

                    default: break;
                }

                if (type == FT::LP12 || type == FT::LP36 || type == FT::LP_MS20 || type == FT::LP6 || type == FT::SCREAM)
                    y = tameRun (s.tame, y, tameCoef (fc));
                out[c] = y;
            }

            if (isComb) { if (++writePos >= delaySize) writePos = 0; }
            if (type == FT::RINGMOD || type == FT::SHIFT_UP || type == FT::SHIFT_DN)
            {
                carrier += carrierInc;
                if (carrier >= 1.0f) carrier -= 1.0f;
            }

            l = out[0];
            r = out[1];
        }

    private:
        struct Chan
        {
            Ladder ladder;
            Svf svf[3];
            float onePole = 0.0f, phaseFb = 0.0f, damp = 0.0f, hilbertDelay = 0.0f;
            float tame = 0.0f;                 // state of the low-cutoff top-end rounding
            std::array<float, 8> apZ {};
            std::array<Ap2, 4> hA {}, hB {};
        };

        // Low-cutoff softening. A low, resonant filter on a bright oscillator leaves a fizzy, hard edge (saturation inside the filter, the fast
        // envelope sweep, anything the resonance excites). A one-pole lowpass about two and a half octaves above the cutoff (never below 1.8 kHz)
        // rounds that off. Once the cutoff is up around 4 kHz it sits near Nyquist and does nothing.
        inline float tameCoef (float fc) const
        {
            const float fp = std::clamp (fc * 5.5f, 1800.0f, 0.45f * sampleRate);
            return 1.0f - std::exp (-2.0f * kFilterPi * fp * invSr);
        }
        static inline float tameRun (float& state, float x, float coef) { state += coef * (x - state); return state; }

        float sampleRate = 44100.0f, invSr = 1.0f / 44100.0f;
        int delaySize = 3000, writePos = 0;
        float carrier = 0.0f, lfo = 0.0f;
        std::array<Chan, 2> ch;
        std::array<std::vector<float>, 2> delay;
    };

    // ------------------------------------------------------------------ frequency response for the display
    // Magnitude of the filter at frequency f (Hz) for a given cutoff and resonance. Exact for the linear types,
    // a faithful sketch for the comb, phaser and vowel types. Returns a negative number for types that
    // have no fixed frequency response (ring modulator, frequency shifter).
    inline float filterResponse (int type, float f, float fc, float res, float sr = 48000.0f)
    {
        using C = std::complex<float>;
        const C one (1.0f, 0.0f), j (0.0f, 1.0f);
        const float w = 2.0f * kFilterPi * f / sr;
        const C z1 = std::exp (-j * w);   // z^-1
        const float kRes = 1.4142f * std::pow (0.03f, res);

        // the digital filters are pre-warped, so the analog prototype is evaluated at tan(pi f / sr) / tan(pi fc / sr)
        const float tf = std::tan (kFilterPi * std::min (f / sr, 0.499f));
        auto ratio = [&] (float cut) { return tf / std::tan (kFilterPi * std::min (cut / sr, 0.45f)); };
        auto lpS = [&] (float cut, float k) { const C s = j * ratio (cut); return one / (s * s + k * s + one); };
        auto hpS = [&] (float cut, float k) { const C s = j * ratio (cut); return (s * s) / (s * s + k * s + one); };
        auto bpS = [&] (float cut, float k) { const C s = j * ratio (cut); return (k * s) / (s * s + k * s + one); };

        switch (type)
        {
            case FT::LP18: case FT::LP24: case FT::BP_LADDER: case FT::HP_LADDER:
            {
                const C s = j * (f / fc);
                const C G = one / (one + s), G2 = G * G, G3 = G2 * G, G4 = G3 * G;
                const float k = res * 3.9f;
                const C u = one / (one + k * G4);
                const C hp = (one - G) * (one - G);
                C y;
                if (type == FT::LP18) y = G3 * u;
                else if (type == FT::LP24) y = G4 * u;
                else if (type == FT::BP_LADDER) y = 3.0f * G2 * hp * u;
                else y = hp * hp * u;
                return std::abs (y) * (1.0f + res * 1.5f);
            }
            case FT::LP12:   return std::abs (lpS (fc, kRes)) / (1.0f + 0.6f * res);
            case FT::LP36:   { const C a = lpS (fc, 1.4142f); return std::abs (a * a * lpS (fc, kRes)) / (1.0f + 0.6f * res); }
            case FT::LP_MS20: case FT::SCREAM: return std::abs (lpS (fc, 1.4142f * std::pow (0.012f, res))) * 0.8f;
            case FT::LP6:    { const float r = ratio (fc); return 1.0f / std::sqrt (1.0f + r * r); }
            case FT::HP12:   return std::abs (hpS (fc, kRes)) / (1.0f + 0.6f * res);
            case FT::HP24:   return std::abs (hpS (fc, 1.4142f) * hpS (fc, kRes)) / (1.0f + 0.6f * res);
            case FT::BP12:   return std::abs (bpS (fc, kRes)) * (1.0f + 0.5f * res);
            case FT::BP24:   { const C b = bpS (fc, kRes); return std::abs (b * b) * (1.0f + 0.8f * res); }
            case FT::NOTCH:  { const C s = j * ratio (fc); return std::abs ((s * s + one) / (s * s + kRes * s + one)); }
            case FT::NOTCH2:
            {
                const float k2 = 0.9f + 0.5f * (1.0f - res);
                const C s1 = j * ratio (fc * 0.8f), s2 = j * ratio (fc * 1.25f);
                return std::abs ((s1 * s1 + one) / (s1 * s1 + k2 * s1 + one) * (s2 * s2 + one) / (s2 * s2 + k2 * s2 + one));
            }
            case FT::PEAK:
            {
                const float gain = std::pow (10.0f, res * 18.0f / 20.0f);
                return std::abs (one + (gain - 1.0f) * bpS (fc, 0.5f)) / (1.0f + 0.12f * (gain - 1.0f));
            }
            case FT::LSHELF: { const float g = std::pow (10.0f, (res - 0.5f) * 24.0f / 20.0f); return std::abs (one + (g - 1.0f) * lpS (fc, 1.4142f)); }
            case FT::HSHELF: { const float g = std::pow (10.0f, (res - 0.5f) * 24.0f / 20.0f); return std::abs (one + (g - 1.0f) * hpS (fc, 1.4142f)); }
            case FT::DJ:
            {
                const float pos = std::clamp (std::log (std::clamp (fc, 20.0f, 20000.0f) / 20.0f) / std::log (1000.0f), 0.0f, 1.0f);
                const float cut = 20.0f * std::pow (1000.0f, pos < 0.5f ? pos * 2.0f : (pos - 0.5f) * 2.0f);
                return std::abs (pos < 0.5f ? lpS (cut, kRes) : hpS (cut, kRes)) / (1.0f + 0.6f * res);
            }
            case FT::PHASER4: case FT::PHASER8:
            {
                const int n = type == FT::PHASER8 ? 8 : 4;
                C a = one;
                for (int i = 0; i < n; ++i)
                {
                    const float fi = std::clamp (fc * std::pow (1.38f, (float) i - 0.5f * (float) (n - 1)), 20.0f, 0.45f * sr);
                    const float t = std::tan (kFilterPi * fi / sr);
                    const float c = (t - 1.0f) / (t + 1.0f);
                    a *= (c + z1) / (one + c * z1);
                }
                const float fb = res * 0.9f;
                return std::abs (0.5f * (one + a / (one - fb * a))) / (1.0f + 1.2f * res);
            }
            case FT::COMB_P: case FT::COMB_N: case FT::FLANGE_P: case FT::FLANGE_N: case FT::STRING:
            {
                const float D = sr / std::clamp (fc, 20.0f, 0.45f * sr);
                const C zd = std::exp (-j * (w * D));
                float fb;
                if (type == FT::COMB_P || type == FT::FLANGE_P) fb = 0.96f * res;
                else if (type == FT::COMB_N || type == FT::FLANGE_N) fb = -0.96f * res;
                else fb = 0.74f + 0.255f * res;
                const C loop = one / (one - fb * zd);
                if (type == FT::FLANGE_P || type == FT::FLANGE_N) return std::abs (0.5f * (one + zd * loop));
                if (type == FT::STRING) return std::abs (loop) * (1.0f - fb) * 2.6f;
                return std::abs (loop) * (1.0f - std::fabs (fb) * 0.75f);
            }
            case FT::VOWEL:
            {
                static const float table[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
                const float pos = std::clamp (std::log2 (fc / 100.0f) / std::log2 (80.0f) * 4.0f, 0.0f, 3.999f);
                const int i = (int) pos;
                const float fr = pos - (float) i;
                const float damp = 0.5f - 0.42f * res;
                const float wt[3] = { 1.0f, 0.75f, 0.5f };
                C sum (0.0f, 0.0f);
                for (int m = 0; m < 3; ++m)
                    sum += wt[m] * bpS (table[i][m] * std::pow (table[i + 1][m] / table[i][m], fr), damp);
                return std::abs (sum) * 1.9f;
            }
            default: return -1.0f;
        }
    }
}

#pragma once
// Heat (ADAA tanh), ensemble, FDN reverb, limiter.
#include "VisorUtil.h"

namespace vsr {

struct Shaper {   // first-order antiderivative anti-aliased asymmetric tanh
  float x1 = 0, f1 = 0; bool init = false;
  static constexpr float bias = 0.22f;
  static float F(float x) { const float a = std::fabs(x + bias); return a + std::log1p(std::exp(-2.f * a)) - 0.69314718f; }
  void reset() { x1 = 0; init = false; }
  inline float tick(float x) {
    const float f = F(x);
    if (!init) { init = true; x1 = x; f1 = f; }
    const float dx = x - x1;
    float y = std::fabs(dx) > 2e-2f ? (f - f1) / dx : std::tanh(0.5f * (x + x1) + bias);
    x1 = x; f1 = f;
    return y - 0.21652f;   // tanh(bias)
  }
};

template <int Size> struct Delay {
  float buf[Size] = {}; int w = 0;
  void reset() { std::memset(buf, 0, sizeof(buf)); w = 0; }
  inline void write(float x) { buf[w] = x; w = (w + 1) & (Size - 1); }
  inline float read(int d) const { return buf[(w - d) & (Size - 1)]; }
  inline float readf(float d) const { const int i = (int)d; const float f = d - (float)i; return read(i) * (1 - f) + read(i + 1) * f; }
};

class Space {
public:
  void prepare(double sr) {
    fs = sr;
    static const double ms[8] = {29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.1};
    for (int i = 0; i < 8; ++i) {
      len[i] = clampi((int)(ms[i] * 0.001 * sr), 8, 16383);
      fbg[i] = (float)std::pow(10.0, -3.0 * len[i] / (sr * 1.7));   // RT60 1.7 s
    }
    pre = clampi((int)(0.020 * sr), 1, 8191);
    damp = (float)(1.0 - std::exp(-2.0 * 3.14159265 * 5200.0 / sr));
    sendHp.highpass(sr, 180.0); ensHp.highpass(sr, 180.0); sideHp.highpass(sr, 180.0);
    reset();
  }
  void reset() {
    for (auto& d : line) d.reset();
    predelay.reset(); ensemble.reset(); std::memset(lp, 0, sizeof(lp));
    sendHp.reset(); ensHp.reset(); sideHp.reset(); p1 = 0; p2 = 0.33f; space = -1;
  }
  void process(float* L, float* R, int n, float targetSpace) {
    if (space < 0) space = targetSpace;
    const float sc = onepole(0.03, fs);
    const float base = (float)(0.0072 * fs), d1 = (float)(0.0021 * fs), d2 = (float)(0.00022 * fs);
    for (int s = 0; s < n; ++s) {
      space += sc * (targetSpace - space);
      const float ens = smoothstep(0.f, 0.4f, space), rv = smoothstep(0.12f, 1.f, space);
      // Juno-style ensemble: two modulated taps, opposite phase left and right
      const float mono = 0.5f * (L[s] + R[s]);
      ensemble.write(ensHp.tick(mono));
      p1 += (float)(0.55 / fs); if (p1 >= 1) p1 -= 1;
      p2 += (float)(5.6 / fs); if (p2 >= 1) p2 -= 1;
      const float tri = 4.f * std::fabs(p1 - 0.5f) - 1.f, fast = std::sin(2 * kPi * p2);
      const float a = ensemble.readf(base + d1 * tri + d2 * fast), b = ensemble.readf(base * 1.13f - d1 * tri - d2 * fast);
      const float wet = 0.62f * ens, comp = 1.f / std::sqrt(1.f + 0.8f * wet * wet);
      float l = (L[s] + wet * (a - 0.35f * b)) * comp, r = (R[s] + wet * (b - 0.35f * a)) * comp;
      // reverb
      predelay.write(sendHp.tick(mono));
      const float in = predelay.read(pre);
      float v[8];
      for (int i = 0; i < 8; ++i) { const float o = line[i].read(len[i]); lp[i] += damp * (o - lp[i]); v[i] = lp[i] * fbg[i]; }
      const float wl = v[0] - v[1] + v[2] - v[3] + v[4] - v[5] + v[6] - v[7];
      const float wr = v[0] + v[1] - v[2] - v[3] + v[4] + v[5] - v[6] - v[7];
      for (int step = 1; step < 8; step <<= 1)
        for (int i = 0; i < 8; i += step << 1)
          for (int j = i; j < i + step; ++j) { const float x = v[j], y = v[j + step]; v[j] = x + y; v[j + step] = x - y; }
      for (int i = 0; i < 8; ++i) line[i].write(v[i] * 0.35355339f + ((i & 1) ? -in : in) * 0.35f);
      const float rg = 0.36f * rv, dg = 1.f - 0.18f * rv;
      l = l * dg + wl * rg; r = r * dg + wr * rg;
      // keep the low end mono
      const float mid = 0.5f * (l + r), side = sideHp.tick(0.5f * (l - r));
      L[s] = mid + side; R[s] = mid - side;
    }
  }
private:
  double fs = 48000;
  Delay<16384> line[8];
  Delay<8192> predelay;
  Delay<4096> ensemble;
  Biquad sendHp, ensHp, sideHp;
  float lp[8] = {}, fbg[8] = {}, damp = 0.5f, p1 = 0, p2 = 0.33f, space = -1;
  int len[8] = {}, pre = 960;
};

struct Limiter {   // instant attack, soft knee, ceiling -0.5 dBFS, no latency
  static constexpr float thr = 0.72f, ceil_ = 0.944f;
  float g = 1, rel = 0.001f;
  void prepare(double fs) { rel = onepole(0.06, fs); g = 1; }
  inline void tick(float& l, float& r) {
    const float pk = std::fmax(std::fabs(l), std::fabs(r));
    float want = 1.f;
    if (pk > thr) { const float room = ceil_ - thr; want = (thr + room * std::tanh((pk - thr) / room)) / pk; }
    if (want < g) g = want; else g += rel * (want - g);
    l *= g; r *= g;
  }
};

} // namespace vsr

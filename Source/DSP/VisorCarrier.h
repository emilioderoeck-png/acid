#pragma once
// PolyBLEP carrier: 8 voices x 5 unison, four oscillators at a time.
#include "VisorParams.h"
#include "VisorUtil.h"

namespace vsr {

inline v4f blepSaw(v4f p, v4f dt, v4f idt) {
  v4f a = p * idt, b = (p - 1.f) * idt;
  v4f corr = sel(p < dt, a + a - a * a - 1.f, splat(0.f));
  corr = sel(p > 1.f - dt, b * b + b + b + 1.f, corr);
  return p + p - 1.f - corr;
}
inline v4f wrap01(v4f p) { return p - sel(p >= splat(1.f), splat(1.f), splat(0.f)); }

class Carrier {
public:
  static constexpr int kUni = 5;
  void prepare(double sr) {
    fs = sr;
    reset();
  }
  void reset() {
    Noise rn; rn.s = 0x1234567u;
    for (int u = 0; u < kUni; ++u) for (int g = 0; g < 2; ++g) for (int l = 0; l < 4; ++l) phase[u][g][l] = 0.5f * (rn.next() + 1.f) * 0.999f;
    for (int i = 0; i < 8; ++i) { env[i] = 0; pitch[i] = 60; target[i] = -1; }
    subPhase = 0; norm = 0; lfo = 0; first = true; subPitch = 36; subGain = 0;
  }
  // called once per control tick
  void control(const float* notes, const VisorParams& p, float waveSmooth) {
    int active = 0;
    float lowest = 1e9f;
    const float glideSec = 0.002f + p.glide * p.glide * 0.4f / 3.f;
    const float gk = onepole(glideSec, fs / kTick);
    for (int i = 0; i < 8; ++i) {
      if (notes[i] >= 0) {
        if (env[i] < 0.001f && target[i] < 0) pitch[i] = notes[i];
        target[i] = notes[i]; ++active; if (notes[i] < lowest) lowest = notes[i];
      } else target[i] = -1;
      if (target[i] >= 0) pitch[i] += gk * (target[i] - pitch[i]);
      else if (env[i] < 1e-5f) env[i] = 0;          // done releasing (only here, so block size cannot matter)
    }
    if (active > 0) {
      float t = 1.f / std::sqrt((float)active);
      norm += onepole(0.01, fs / kTick) * (t - norm);
      float sp = lowest - 12.f;
      if (subGain < 1e-4f) subPitch = sp; else subPitch += gk * (sp - subPitch);
    }
    subOn = active > 0;
    // waveform morph targets
    static const float ug[4][kUni] = {{0.36f,0,0.82f,0,0.36f},{0.24f,0.3f,0.72f,0.3f,0.24f},{0.3f,0,0.75f,0,0.3f},{0.22f,0,0.55f,0,0.22f}};
    static const float uo[4][kUni] = {{-0.55f,-0.4f,0,0.4f,0.55f},{-1.f,-0.52f,0,0.49f,0.97f},{-0.6f,-0.3f,0,0.3f,0.6f},{-0.5f,-0.25f,0,0.25f,0.5f}};
    const int w = clampi(p.wave, 0, 3);
    const float k = first ? 1.f : waveSmooth;
    for (int u = 0; u < kUni; ++u) { gain[u] += k * (ug[w][u] - gain[u]); offs[u] += k * (uo[w][u] - offs[u]); }
    pulseAmt += k * ((w >= 2 ? 1.f : 0.f) - pulseAmt);
    width += k * ((w == 2 ? 0.22f : 0.5f) - width);
    detune += k * (p.detune - detune);
    sub += k * (p.sub - sub);
    first = false;
    lfo += (float)(0.31 * kTick / fs); if (lfo >= 1.f) lfo -= 1.f;
    const float pwm = std::sin(2 * kPi * lfo) * 0.045f;
    curWidth = width + (w == 2 ? pwm : 0.f) * pulseAmt;
    for (int u = 0; u < kUni; ++u) {
      const float det = std::exp2(offs[u] * detune * 30.f / 1200.f);
      for (int i = 0; i < 8; ++i) {
        float f = midiToHz(clampf(pitch[i], 0.f, 127.f)) * det;
        inc[u][i / 4][i % 4] = clampf((float)(f / fs), 1e-5f, 0.45f);
      }
    }
    subInc = clampf(midiToHz(clampf(subPitch, 12.f, 120.f)) / (float)fs, 1e-5f, 0.2f);
  }

  void render(float* L, float* R, int n) {
    float vl[kTick] = {}, vr[kTick] = {};
    std::memset(vl, 0, sizeof(vl)); std::memset(vr, 0, sizeof(vr));
    const float att = onepole(0.0013, fs), rel = onepole(0.022, fs);   // ~4 ms / ~80 ms to settle
    // voice envelopes for this run
    v4f ev[2][kTick];
    bool live[2] = {false, false};
    for (int i = 0; i < 8; ++i) {
      float e = env[i]; const float tg = target[i] >= 0 ? 1.f : 0.f; const float c = tg > 0 ? att : rel;
      for (int s = 0; s < n; ++s) { e += c * (tg - e); ev[i / 4][s][i % 4] = e; }
      if (e > 0 || tg > 0) live[i / 4] = true;
      env[i] = e;
    }
    static const float pan[kUni] = {-0.85f, 0.45f, 0.f, -0.45f, 0.85f};
    for (int u = 0; u < kUni; ++u) {
      if (gain[u] < 0.002f) continue;
      const float gl = gain[u] * std::sqrt(0.5f * (1.f - pan[u])), gr = gain[u] * std::sqrt(0.5f * (1.f + pan[u]));
      for (int g = 0; g < 2; ++g) {
        if (!live[g]) continue;
        v4f p = phase[u][g]; const v4f dt = inc[u][g], idt = 1.f / dt;
        const float pa = pulseAmt, w = curWidth;
        for (int s = 0; s < n; ++s) {
          v4f a = blepSaw(p, dt, idt);
          if (pa > 0.001f) a -= pa * blepSaw(wrap01(p + w), dt, idt);
          float x = hsum(a * ev[g][s]);
          vl[s] += x * gl; vr[s] += x * gr;
          p = wrap01(p + dt);
        }
        phase[u][g] = p;
      }
    }
    // sub: sine plus a little rounded square
    const float sg = subOn ? sub * 0.9f : 0.f, sc = onepole(0.01, fs);
    for (int s = 0; s < n; ++s) {
      subGain += sc * (sg - subGain);
      float sn = std::sin(2 * kPi * subPhase);
      float x = (sn * 0.8f + clampf(sn * 4.f, -1.f, 1.f) * 0.35f) * subGain;
      subPhase += subInc; if (subPhase >= 1.f) subPhase -= 1.f;
      L[s] = vl[s] * norm + x; R[s] = vr[s] * norm + x;
    }
  }
  float env[8] = {}, pitch[8] = {}, target[8] = {};
private:
  double fs = 48000;
  v4f phase[kUni][2] = {}, inc[kUni][2] = {};
  float gain[kUni] = {}, offs[kUni] = {};
  float pulseAmt = 0, width = 0.5f, curWidth = 0.5f, detune = 0, sub = 0, norm = 0, lfo = 0, subPhase = 0, subInc = 0.001f, subPitch = 36, subGain = 0;
  bool first = true, subOn = false;
};

} // namespace vsr

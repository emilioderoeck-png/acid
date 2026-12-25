#pragma once
// Talkbox: LPC all-pole (lattice) driven by the carrier. Runs near 48 kHz (decimated above 50 kHz).
#include "VisorUtil.h"

namespace vsr {

class Talkbox {
public:
  static constexpr int kMaxOrder = 40, kRing = 8192, kMaxWin = 1536;
  void prepare(double sr) {
    dec = 1; while (sr / dec > 50000.0 && dec < 8) dec *= 2;
    fs = sr / dec;
    order = clampi((int)std::lround(fs / 1333.0), 16, kMaxOrder);
    win = clampi((int)(fs * 0.028), 128, kMaxWin);
    hop = (int)(fs * 0.005);
    for (int i = 0; i < win; ++i) hann[i] = 0.5f - 0.5f * std::cos(2 * kPi * (float)(i + 0.5f) / (float)win);
    for (int i = 0; i <= order; ++i) { float w = 2 * kPi * 60.f * (float)i / (float)fs; lag[i] = std::exp(-0.5f * w * w); }
    lag[0] = 1.0001f;
    for (int i = 0; i < 2; ++i) {
      for (int c = 0; c < 3; ++c) dlp[c][i].lowpass(sr, 0.42 * fs, i == 0 ? 0.5412 : 1.3066);
      for (int c = 0; c < 2; ++c) ulp[c][i].lowpass(sr, 0.42 * fs, i == 0 ? 0.5412 : 1.3066);
    }
    reset();
  }
  void reset() {
    std::memset(ring, 0, sizeof(ring)); std::memset(k, 0, sizeof(k)); std::memset(ki, 0, sizeof(ki));
    std::memset(b, 0, sizeof(b));
    wr = count = phase = 0; gain = gainI = 0; exPow = 0.05f; held[0] = held[1] = 0;
    for (auto& a : dlp) for (auto& q : a) q.reset();
    for (auto& a : ulp) for (auto& q : a) q.reset();
    ramp = 0;
  }
  void process(const float* voice, const float* cl, const float* cr, float* outL, float* outR, int n, float formantSemis) {
    for (int s = 0; s < n; ++s) {
      float v = voice[s], xl = cl[s], xr = cr[s];
      if (dec > 1) {
        v = dlp[0][1].tick(dlp[0][0].tick(v)); xl = dlp[1][1].tick(dlp[1][0].tick(xl)); xr = dlp[2][1].tick(dlp[2][0].tick(xr));
      }
      if (phase == 0) core(v, xl, xr, formantSemis);
      if (++phase >= dec) phase = 0;
      float yl = held[0], yr = held[1];
      if (dec > 1) { yl = ulp[0][1].tick(ulp[0][0].tick(yl)); yr = ulp[1][1].tick(ulp[1][0].tick(yr)); }
      outL[s] = yl; outR[s] = yr;
    }
  }
private:
  void core(float v, float xl, float xr, float formantSemis) {
    ring[wr] = v; wr = (wr + 1) & (kRing - 1);
    if (++count >= hop) { count = 0; analyse(std::exp2(formantSemis / 12.f)); }
    if (ramp > 0) { for (int i = 0; i < order; ++i) k[i] += ki[i]; gain += gainI; --ramp; }
    exPow += 0.002f * (0.5f * (xl * xl + xr * xr) - exPow);
    const float g = gain / std::sqrt(exPow + 1e-4f);
    v4f f = {xl * g, xr * g, 0.f, 0.f};   // left and right share one pass through the lattice
    for (int m = order - 1; m >= 0; --m) { const v4f km = splat(k[m]); f -= km * b[m]; b[m + 1] = b[m] + km * f; }
    b[0] = f;
    if (!(std::fabs(f[0]) < 1e4f && std::fabs(f[1]) < 1e4f)) { std::memset(b, 0, sizeof(b)); f = splat(0.f); }
    held[0] = f[0]; held[1] = f[1];
  }
  void analyse(float ratio) {
    float x[kMaxWin];
    const float span = (float)win * ratio + 4.f;
    const float start = (float)wr - span + (float)kRing;
    float prev;
    { int i0 = (int)start; float fr = start - (float)i0; prev = ring[(i0 - 1) & (kRing - 1)] * (1 - fr) + ring[i0 & (kRing - 1)] * fr; }
    for (int i = 0; i < win; ++i) {
      const float pos = start + (float)i * ratio; const int i0 = (int)pos; const float fr = pos - (float)i0;
      const float s = ring[i0 & (kRing - 1)] * (1 - fr) + ring[(i0 + 1) & (kRing - 1)] * fr;
      x[i] = (s - 0.97f * prev) * hann[i]; prev = s;
    }
    double r[kMaxOrder + 1] = {};
    for (int l = 0; l <= order; ++l) {
      v4f acc = splat(0); int i = l;
      for (; i + 4 <= win; i += 4) { v4f p, q; std::memcpy(&p, x + i, 16); std::memcpy(&q, x + i - l, 16); acc += p * q; }
      float sum = hsum(acc); for (; i < win; ++i) sum += x[i] * x[i - l];
      r[l] = (double)sum * lag[l];
    }
    double a[kMaxOrder + 1] = {1.0}, err = r[0];
    float gainT = 0;
    float nk[kMaxOrder] = {};
    if (r[0] > 1e-9) {
      for (int m = 1; m <= order; ++m) {
        double acc = r[m]; for (int i = 1; i < m; ++i) acc += a[i] * r[m - i];
        double km = -acc / err;
        if (!(std::fabs(km) < 0.999)) break;
        double tmp[kMaxOrder + 1];
        for (int i = 1; i < m; ++i) tmp[i] = a[i] + km * a[m - i];
        for (int i = 1; i < m; ++i) a[i] = tmp[i];
        a[m] = km; nk[m - 1] = (float)km; err *= 1.0 - km * km;
        if (err <= 0) break;
      }
      gainT = (float)std::sqrt(std::fmax(err, 0.0) / (0.375 * win));   // residual rms (Hann power = 0.375)
    }
    ramp = hop;
    for (int i = 0; i < order; ++i) ki[i] = (nk[i] - k[i]) / (float)hop;
    gainI = (gainT - gain) / (float)hop;
  }
  Biquad dlp[3][2], ulp[2][2];
  float ring[kRing] = {}, hann[kMaxWin] = {}, lag[kMaxOrder + 1] = {};
  float k[kMaxOrder] = {}, ki[kMaxOrder] = {};
  v4f b[kMaxOrder + 1] = {};
  float held[2] = {}, gain = 0, gainI = 0, exPow = 0.05f;
  double fs = 48000;
  int order = 36, win = 1344, hop = 240, dec = 1, wr = 0, count = 0, phase = 0, ramp = 0;
};

} // namespace vsr

#pragma once
// McLeod (NSDF) pitch tracker on a ~12 kHz decimated copy, plus the key finder.
#include "VisorUtil.h"

namespace vsr {

class PitchTracker {
public:
  static constexpr int kMaxWin = 512, kRing = 1024;
  void prepare(double fs) {
    dec = clampi((int)std::lround(fs / 12000.0), 1, 32);
    dfs = fs / dec;
    lp1.lowpass(fs, 1800.0, 0.5412); lp2.lowpass(fs, 1800.0, 1.3066);
    win = clampi((int)(dfs * 0.036), 64, kMaxWin);
    hop = clampi((int)(dfs * 0.008), 8, kRing);
    minLag = (int)(dfs / 1000.0); if (minLag < 2) minLag = 2;
    maxLag = (int)(dfs / 70.0) + 2; if (maxLag > win - 16) maxLag = win - 16;
    reset();
  }
  void reset() {
    lp1.reset(); lp2.reset(); std::memset(ring, 0, sizeof(ring)); wr = decCount = hopCount = 0;
    pitch = 0; clarity = 0; histN = 0; jumpCount = 0; jumpPitch = 0;
  }
  // returns true when a new analysis frame has been produced
  bool push(float x, bool gateOpen) {
    float y = lp2.tick(lp1.tick(x));
    if (++decCount < dec) return false;
    decCount = 0;
    ring[wr] = y; wr = (wr + 1) & (kRing - 1);
    if (++hopCount < hop) return false;
    hopCount = 0;
    analyse(gateOpen);
    return true;
  }
  float pitch = 0;     // MIDI note, 0 until something voiced was found; holds through unvoiced
  float clarity = 0;   // NSDF peak of last frame

private:
  void analyse(bool gateOpen) {
    if (!gateOpen) { clarity = 0; histN = 0; return; }
    float b[kMaxWin];
    for (int i = 0; i < win; ++i) b[i] = ring[(wr - win + i) & (kRing - 1)];
    float nsdf[kMaxWin];
    float sq0 = 0; for (int i = 0; i < win; ++i) sq0 += b[i] * b[i];
    if (sq0 < 1e-9f) { clarity = 0; histN = 0; return; }
    float m = 2 * sq0;
    nsdf[0] = 1;
    for (int tau = 1; tau <= maxLag; ++tau) {
      m -= b[tau - 1] * b[tau - 1] + b[win - tau] * b[win - tau];
      // four-wide dot product
      v4f acc = splat(0.f); int n = win - tau, i = 0;
      for (; i + 4 <= n; i += 4) { v4f p, q; std::memcpy(&p, b + i, 16); std::memcpy(&q, b + i + tau, 16); acc += p * q; }
      float r = hsum(acc); for (; i < n; ++i) r += b[i] * b[i + tau];
      nsdf[tau] = m > 1e-12f ? 2 * r / m : 0;
    }
    // key maxima: highest point of each positive lobe after the first zero crossing
    int cand[64]; int nc = 0; float best = 0;
    int t = 1; while (t < maxLag && nsdf[t] > 0) ++t;
    while (t < maxLag && nc < 64) {
      while (t < maxLag && nsdf[t] <= 0) ++t;
      int peak = -1;
      while (t < maxLag && nsdf[t] > 0) { if (peak < 0 || nsdf[t] > nsdf[peak]) peak = t; ++t; }
      if (peak > 0 && peak < maxLag && peak >= minLag && nsdf[peak] >= nsdf[peak - 1] && nsdf[peak] >= nsdf[peak + 1]) {
        cand[nc++] = peak; if (nsdf[peak] > best) best = nsdf[peak];
      }
    }
    if (nc == 0) { clarity = 0; return; }
    int pk = cand[0];
    for (int i = 0; i < nc; ++i) if (nsdf[cand[i]] >= 0.9f * best) { pk = cand[i]; break; }
    float a = nsdf[pk - 1], c = nsdf[pk + 1], bb = nsdf[pk];
    float den = a - 2 * bb + c, d = std::fabs(den) > 1e-9f ? 0.5f * (a - c) / den : 0;
    clarity = clampf(bb - 0.25f * (a - c) * d, 0.f, 1.f);
    if (clarity < 0.6f) return;
    float p = hzToMidi((float)(dfs / (pk + d)));
    // octave-jump guard: a jump near a whole octave must persist for 5 frames
    if (pitch > 0) {
      float diff = std::fabs(p - pitch);
      if (diff > 10.5f && std::fabs(diff - 12.f * std::round(diff / 12.f)) < 1.2f) {
        if (std::fabs(p - jumpPitch) < 1.f) ++jumpCount; else { jumpCount = 1; jumpPitch = p; }
        if (jumpCount < 5) return;
        histN = 0;
      }
    }
    jumpCount = 0;
    // median of 5
    if (histN < 5) hist[histN++] = p; else { for (int i = 0; i < 4; ++i) hist[i] = hist[i + 1]; hist[4] = p; }
    float s[5]; for (int i = 0; i < histN; ++i) { float v = hist[i]; int j = i; while (j > 0 && s[j - 1] > v) { s[j] = s[j - 1]; --j; } s[j] = v; }
    pitch = s[histN / 2];
  }
  Biquad lp1, lp2;
  float ring[kRing] = {};
  float hist[5] = {};
  double dfs = 12000;
  int dec = 4, win = 432, hop = 96, minLag = 12, maxLag = 173, wr = 0, decCount = 0, hopCount = 0, histN = 0, jumpCount = 0;
  float jumpPitch = 0;
};

// Krumhansl-Schmuckler key finder over a clarity-weighted pitch-class histogram.
class KeyFinder {
public:
  void reset() { std::memset(h, 0, sizeof(h)); voicedSec = 0; since = 0; key = scale = -1; conf = 0; }
  void add(float midi, float weight, float dt) {
    int pc = ((int)std::lround(midi) % 12 + 12) % 12;
    const float decay = 1.f - dt / 40.f;
    for (float& v : h) v *= decay;
    h[pc] += weight * dt; voicedSec += dt; since += dt;
    if (voicedSec >= 4.f && since >= 0.5f) { since = 0; solve(); }
  }
  int key = -1, scale = -1; float conf = 0;
private:
  void solve() {
    static const float major[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
    static const float minor[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};
    float best = -2, second = -2; int bk = 0, bs = 1;
    float mh = 0; for (float v : h) mh += v; mh /= 12;
    for (int s = 0; s < 2; ++s) {
      const float* p = s == 0 ? major : minor;
      float mp = 0; for (int i = 0; i < 12; ++i) mp += p[i]; mp /= 12;
      for (int k = 0; k < 12; ++k) {
        float sxy = 0, sx = 0, sy = 0;
        for (int i = 0; i < 12; ++i) { float x = h[(i + k) % 12] - mh, y = p[i] - mp; sxy += x * y; sx += x * x; sy += y * y; }
        float r = sxy / std::sqrt(sx * sy + 1e-12f);
        if (r > best) { second = best; best = r; bk = k; bs = s + 1; } else if (r > second) second = r;
      }
    }
    conf = clampf(0.5f * (best - 0.4f) / 0.4f + 0.5f * (best - second) / 0.1f, 0.f, 1.f);
    if (conf >= 0.2f) { key = bk; scale = bs; } else { key = scale = -1; }
  }
  float h[12] = {}, voicedSec = 0, since = 0;
};

} // namespace vsr

#pragma once
// Vocoder filter bank: 4th-order TPT SVF band-passes, four bands per SIMD lane group.
#include "VisorUtil.h"

namespace vsr {

struct SvfCoef { v4f a1, a2, a3; };
struct SvfState { v4f s1, s2; };
inline v4f svfBP(const SvfCoef& c, SvfState& s, v4f x) {
  v4f v3 = x - s.s2, v1 = c.a1 * s.s1 + c.a2 * v3, v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
  s.s1 = v1 + v1 - s.s1; s.s2 = v2 + v2 - s.s2;
  return v1;
}

class Bank {
public:
  static constexpr int kMax = 32, kGroups = 8;
  void prepare(double sr, int bands) {
    fs = sr; n = bands; groups = (n + 3) / 4;
    const float lo = 110.f, hi = 9500.f;
    ratio = std::pow(hi / lo, 1.f / (float)(n - 1));
    const float qTotal = 1.f / (std::sqrt(ratio) - 1.f / std::sqrt(ratio));
    q = (n <= 10 ? 1.0f : n <= 16 ? 0.9f : n <= 24 ? 0.72f : 0.644f) * qTotal;   // sparse banks get wider bands so no gaps open up if (q < 0.7f) q = 0.7f;
    for (int i = 0; i < kMax; ++i) fc[i] = lo * std::pow(ratio, (float)(i < n ? i : n - 1));
    for (int i = 0; i < kMax; ++i) setCoef(ana[i / 4], i % 4, fc[i]);
    // static brightness: lift the upper bands so vowel formants cut through like a hardware vocoder
    for (int i = 0; i < kMax; ++i) emph[i] = clampf(std::pow(fc[i] / 600.f, n <= 10 ? 0.4f : 0.62f), 0.7f, 5.f);
    lastShift = 1e9f; lastSmear = -1; lastClarity = -1;
    reset();
  }
  void reset() {
    for (int g = 0; g < kGroups; ++g) {
      as[g][0] = as[g][1] = SvfState{splat(0), splat(0)};
      for (int c = 0; c < 2; ++c) ss[g][c][0] = ss[g][c][1] = SvfState{splat(0), splat(0)};
      env[g] = env2[g] = cEnv[g] = gainNow[g] = gainInc[g] = splat(0);
    }
  }
  void control(float formantSemis, float smear, float clarity) {
    if (std::fabs(formantSemis - lastShift) > 1e-3f) {
      lastShift = formantSemis;
      const float r = std::exp2(formantSemis / 12.f);
      for (int i = 0; i < kMax; ++i) setCoef(syn[i / 4], i % 4, clampf(fc[i] * r, 40.f, (float)(0.44 * fs)));
    }
    if (std::fabs(smear - lastSmear) > 1e-4f || std::fabs(clarity - lastClarity) > 1e-4f) {
      lastSmear = smear; lastClarity = clarity;
      const float relSec = 0.008f * std::pow(50.f, smear) * (1.35f - 0.6f * clarity);
            const float attSec = (0.004f - 0.003f * clarity);
      for (int i = 0; i < kMax; ++i) {
        const float r = std::fmax(relSec, 2.2f / fc[i]) * 0.6f;
        att[i / 4][i % 4] = onepole(attSec, fs);
        rel[i / 4][i % 4] = onepole(r, fs);
                sm[i / 4][i % 4] = onepole(std::fmin(0.006f, std::fmax(0.0007f, 0.5f / fc[i])) + (smear * 0.01f), fs);
      }
    }
  }
  // once per control tick: new whitening gains, ramped over the next tick
  void updateGains() {
    for (int g = 0; g < groups; ++g) {
      v4f target;
      for (int l = 0; l < 4; ++l) {
        float w = std::pow(kRef / (cEnv[g][l] + kRef * 0.004f), 0.72f);
        const float e2 = cEnv[g][l] * cEnv[g][l], gate = kRef * 0.03f;
        w = std::fmin(w, 7.9f) * e2 / (e2 + gate * gate) * kOut;   // boost capped at +18 dB, closed with no carrier
        w = std::fmin(w, gainNow[g][l] * 1.08f + 0.04f * kOut);      // may fall at once, rises gently: no bursts
        target[l] = (g * 4 + l < n) ? w * emph[g * 4 + l] : 0.f;
      }
            gainInc[g] = (target - gainNow[g]) * (1.f / (float)kTick);
    }
  }
  // voice: analysis input; cl/cr: carrier; outL/outR are overwritten
  void process(const float* voice, const float* cl, const float* cr, float* outL, float* outR, int len) {
    v4f accL[kTick], accR[kTick];
    for (int s = 0; s < len; ++s) accL[s] = accR[s] = splat(0);
    const float ccUp = onepole(0.0007, fs), ccDn = onepole(0.06, fs);   // carrier follower used for whitening
    for (int g = 0; g < groups; ++g) {
      v4f gn = gainNow[g]; const v4f gi = gainInc[g];
      const SvfCoef a = ana[g], sc = syn[g];
      SvfState a0 = as[g][0], a1 = as[g][1], l0 = ss[g][0][0], l1 = ss[g][0][1], r0 = ss[g][1][0], r1 = ss[g][1][1];
      v4f e = env[g], e2 = env2[g], ce = cEnv[g];
      const v4f at = att[g], rl = rel[g], s2 = sm[g], k = splat(1.f / q);
      for (int s = 0; s < len; ++s) {
        v4f x = splat(voice[s] + 1e-18f);
        v4f b = svfBP(a, a1, svfBP(a, a0, x) * k) * k;
        v4f m = vabs(b);
        e += sel(m > e, at, rl) * (m - e);
        e2 += s2 * (e - e2);
        v4f yl = svfBP(sc, l1, svfBP(sc, l0, splat(cl[s])) * k) * k;
        v4f yr = svfBP(sc, r1, svfBP(sc, r0, splat(cr[s])) * k) * k;
        const v4f mc = (vabs(yl) + vabs(yr)) * 0.5f;
        ce += sel(mc > ce * 3.f, splat(ccUp), splat(ccDn)) * (mc - ce);   // fast only on onsets: no burst after silence
        gn += gi;
        v4f amp = e2 * gn;
        accL[s] += yl * amp; accR[s] += yr * amp;
      }
      as[g][0] = a0; as[g][1] = a1; ss[g][0][0] = l0; ss[g][0][1] = l1; ss[g][1][0] = r0; ss[g][1][1] = r1;
      env[g] = e; env2[g] = e2; cEnv[g] = ce; gainNow[g] = gn;
    }
    for (int s = 0; s < len; ++s) { outL[s] = hsum(accL[s]); outR[s] = hsum(accR[s]); }
  }
  float envelope(int i) const { return env2[i / 4][i % 4]; }
  int size() const { return n; }
private:
    static constexpr float kOut = 24.f;      // fixed make-up so the loudness matcher works near unity
  static constexpr float kRef = 0.012f;   // carrier band level that gets unity whitening gain
  void setCoef(SvfCoef& c, int lane, float f) {
    const float g = std::tan(kPi * std::fmin(f, (float)(0.45 * fs)) / (float)fs), k = 1.f / q;
    const float a1 = 1.f / (1.f + g * (g + k));
    c.a1[lane] = a1; c.a2[lane] = g * a1; c.a3[lane] = g * g * a1;
  }
  double fs = 48000;
  int n = 24, groups = 6;
  float ratio = 1.2f, q = 4, lastShift = 1e9f, lastSmear = -1, lastClarity = -1;
  float fc[kMax] = {}, emph[kMax] = {};
  SvfCoef ana[kGroups] = {}, syn[kGroups] = {};
  SvfState as[kGroups][2] = {}, ss[kGroups][2][2] = {};
  v4f env[kGroups] = {}, env2[kGroups] = {}, cEnv[kGroups] = {}, gainNow[kGroups] = {}, gainInc[kGroups] = {};
  v4f att[kGroups] = {}, rel[kGroups] = {}, sm[kGroups] = {};
};

} // namespace vsr

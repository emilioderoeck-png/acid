#pragma once
// Note brain: turns tracked pitch / chord pads / held keys into up to 8 target notes.
#include "VisorParams.h"
#include "VisorUtil.h"
#include <cstdlib>

namespace vsr {

struct ScaleDef { int n; int pc[7]; };
inline const ScaleDef& scaleDef(int s) {
  static const ScaleDef d[6] = {
    {7, {0, 2, 4, 5, 7, 9, 11}}, {7, {0, 2, 4, 5, 7, 9, 11}}, {7, {0, 2, 3, 5, 7, 8, 10}},
    {7, {0, 2, 3, 5, 7, 9, 10}}, {7, {0, 2, 3, 5, 7, 8, 11}}, {5, {0, 3, 5, 7, 10, 0, 0}}};
  return d[clampi(s, 0, 5)];
}

class NoteBrain {
public:
  void reset() { followNote = -1; std::memset(prevUpper, 0, sizeof(prevUpper)); prevCount = 0; chordId = -1; }

  void noteOn(int note, float vel) {
    if (note < 0 || note > 127) return;
    if (vel <= 0) { noteOff(note); return; }
    int slot = -1;
    for (int i = 0; i < 8; ++i) if (held[i] == note) { slot = i; break; }
    if (slot < 0) for (int i = 0; i < 8; ++i) if (held[i] < 0) { slot = i; break; }
    if (slot < 0) { slot = 0; for (int i = 1; i < 8; ++i) if (age[i] < age[slot]) slot = i; }
    held[slot] = note; age[slot] = ++clock;
  }
  void noteOff(int note) { for (int i = 0; i < 8; ++i) if (held[i] == note) held[i] = -1; }
  void allNotesOff() { for (int& h : held) h = -1; }

  // out[8]: target MIDI pitch per voice slot, < 0 means off
  void follow(const VisorParams& p, float tracked, float* out) {
    for (int i = 0; i < 8; ++i) out[i] = -1;
    const bool any = p.scale == 0;
    float pitch = tracked > 0 ? tracked : (float)(48 + p.key);   // whisper / no pitch yet: still sound
    int nearest = snap(p, pitch);
    if (followNote < 0 || !inScale(p, followNote) || std::fabs(pitch - (float)followNote) - std::fabs(pitch - (float)nearest) > 0.3f)
      followNote = nearest;
    const float natural = (1.f - clampf(p.snap, 0.f, 1.f)) * (pitch - (float)followNote);
    int n[6]; int c = 0;
    const int m = followNote;
    switch (p.stack) {
      case 0: n[c++] = m; break;
      case 1: n[c++] = m; n[c++] = m - 12; break;
      case 2: n[c++] = m; n[c++] = any ? m + 7 : step(p, m, 4); n[c++] = m - 12; break;
      case 3:
        if (any) { n[c++] = m; n[c++] = m - 5; n[c++] = m - 12; }
        else { n[c++] = m; n[c++] = step(p, m, -2); n[c++] = step(p, m, -4); n[c++] = m - 12; }
        break;
      default:
        if (any) { n[c++] = m + 12; n[c++] = m; n[c++] = m - 5; n[c++] = m - 12; n[c++] = m - 24; }
        else { n[c++] = m; n[c++] = step(p, m, -2); n[c++] = step(p, m, -4); n[c++] = m - 12; n[c++] = m + 12; n[c++] = m - 24; }
        break;
    }
    for (int i = 0; i < c; ++i) {
      int v = n[i];
      if (p.stack == 4 && v == m - 24) while (v < 28) v += 12;
      out[i] = (float)(v + 12 * p.octave) + natural;
    }
  }

  void chords(const VisorParams& p, int pad, float* out) {
    for (int i = 0; i < 8; ++i) out[i] = -1;
    static const int iv[8][5] = {{0,4,7,-1,-1},{0,3,7,-1,-1},{0,4,7,10,-1},{0,4,7,11,-1},{0,3,7,10,-1},{0,5,7,-1,-1},{0,7,12,-1,-1},{0,3,7,10,14}};
    const int root = ((p.padRoot[pad] % 12) + 12) % 12, type = clampi(p.padType[pad], 0, 7);
    int pcs[5]; int k = 0;
    for (int i = 0; i < 5; ++i) if (iv[type][i] >= 0) pcs[k++] = (root + iv[type][i]) % 12;
    if (type == 6) k = 2;                       // power chord: root and fifth only
    const int id = root * 8 + type;
    if (id != chordId) {                        // voice-lead: smallest movement from the previous voicing
      chordId = id;
      int sorted[5]; for (int i = 0; i < k; ++i) sorted[i] = pcs[i];
      float bestCost = 1e9f; int best[5] = {60, 64, 67, 0, 0};
      for (int low = 50; low <= 64; ++low) {
        bool ok = false; for (int i = 0; i < k; ++i) if (low % 12 == sorted[i]) ok = true;
        if (!ok) continue;
        int v[5]; v[0] = low; bool used[5] = {};
        for (int i = 0; i < k; ++i) if (low % 12 == sorted[i]) { used[i] = true; break; }
        for (int j = 1; j < k; ++j) {
          int bestN = 999, bi = -1;
          for (int i = 0; i < k; ++i) if (!used[i]) { int n = v[j - 1] + 1; while (n % 12 != sorted[i]) ++n; if (n < bestN) { bestN = n; bi = i; } }
          v[j] = bestN; used[bi] = true;
        }
        float cost = 0, mean = 0; for (int i = 0; i < k; ++i) mean += (float)v[i]; mean /= (float)k;
        for (int i = 0; i < k && prevCount > 0; ++i) {
          int d = 999; for (int j = 0; j < prevCount; ++j) d = std::abs(v[i] - prevUpper[j]) < d ? std::abs(v[i] - prevUpper[j]) : d;
          cost += (float)d;
        }
        cost += 0.6f * std::fabs(mean - 61.f);
        if (v[k - 1] > 72) cost += 6;
        if (cost < bestCost) { bestCost = cost; for (int i = 0; i < k; ++i) best[i] = v[i]; }
      }
      for (int i = 0; i < k; ++i) prevUpper[i] = best[i];
      prevCount = k;
    }
    const int bass = 36 + root;
    int n[8]; int c = 0;
    switch (p.stack) {
      case 0: n[c++] = bass + 12; break;
      case 1: n[c++] = bass + 12; n[c++] = bass + 24; break;
      case 2: n[c++] = bass + 12; n[c++] = bass + 19; n[c++] = bass + 24; break;
      case 3: n[c++] = bass; for (int i = 0; i < prevCount; ++i) n[c++] = prevUpper[i]; break;
      default:
        n[c++] = bass;
        for (int i = 0; i < prevCount; ++i) n[c++] = prevUpper[i] + (i == 1 ? 12 : 0);
        n[c++] = prevUpper[0] + 12;
        break;
    }
    for (int i = 0; i < c && i < 8; ++i) out[i] = (float)(n[i] + 12 * p.octave);
  }

  void keys(const VisorParams& p, float bend, float* out) const {
    for (int i = 0; i < 8; ++i) out[i] = held[i] >= 0 ? (float)(held[i] + 12 * p.octave) + bend : -1.f;
    if (p.stack == 1) {   // add the octave below in the free slots
      for (int i = 0; i < 8; ++i) if (held[i] >= 0) {
        int lo = held[i] - 12; bool have = false;
        for (int h : held) if (h == lo) have = true;
        if (have) continue;
        for (int s = 7; s >= 0; --s) if (out[s] < 0) { out[s] = (float)(lo + 12 * p.octave) + bend; break; }
      }
    }
  }

private:
  static bool inScale(const VisorParams& p, int note) {
    if (p.scale == 0) return true;
    const ScaleDef& s = scaleDef(p.scale); int pc = ((note - p.key) % 12 + 12) % 12;
    for (int i = 0; i < s.n; ++i) if (s.pc[i] == pc) return true;
    return false;
  }
  static int snap(const VisorParams& p, float pitch) {
    if (p.scale == 0) return (int)std::lround(pitch);
    int c = (int)std::floor(pitch), best = c; float bd = 1e9f;
    for (int n = c - 3; n <= c + 4; ++n) if (inScale(p, n) && std::fabs(pitch - (float)n) < bd) { bd = std::fabs(pitch - (float)n); best = n; }
    return best;
  }
  // move by scale degrees (pentatonic harmonies use natural minor)
  static int step(const VisorParams& p, int note, int degrees) {
    const ScaleDef& s = scaleDef(p.scale == 5 ? 2 : p.scale);
    int rel = note - p.key; int oct = (int)std::floor(rel / 12.f); int pc = rel - 12 * oct;
    int deg = 0; for (int i = 0; i < 7; ++i) if (s.pc[i] <= pc) deg = i;
    int d = deg + degrees; int o = (int)std::floor(d / 7.f); d -= 7 * o;
    return p.key + 12 * (oct + o) + s.pc[d];
  }
  int held[8] = {-1,-1,-1,-1,-1,-1,-1,-1};
  unsigned long age[8] = {}; unsigned long clock = 0;
  int followNote = -1, prevUpper[5] = {}, prevCount = 0, chordId = -1;
};

} // namespace vsr

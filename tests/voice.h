#pragma once
// Test material: a small formant speech synthesiser, a held vowel, the looped JUCE vocal and WAV output.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace tv {
typedef std::vector<float> Buf;
const double PI = 3.141592653589793;

struct Res {   // Klatt resonator, unity gain at DC
  double y1 = 0, y2 = 0;
  double tick(double x, double f, double bw, double fs) {
    const double C = -std::exp(-2 * PI * bw / fs), B = 2 * std::exp(-PI * bw / fs) * std::cos(2 * PI * f / fs), A = 1 - B - C;
    const double y = A * x + B * y1 + C * y2; y2 = y1; y1 = y; return y;
  }
};
struct BQ {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  double tick(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
  static BQ make(int type, double f, double q, double fs) {   // 0 lp 1 hp 2 bp
    const double w = 2 * PI * std::min(f, 0.45 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
    BQ r;
    if (type == 0) { r.b0 = (1 - c) / 2; r.b1 = 1 - c; r.b2 = r.b0; }
    else if (type == 1) { r.b0 = (1 + c) / 2; r.b1 = -(1 + c); r.b2 = r.b0; }
    else { r.b0 = al; r.b1 = 0; r.b2 = -al; }
    r.b0 /= a0; r.b1 /= a0; r.b2 /= a0; r.a1 = -2 * c / a0; r.a2 = (1 - al) / a0;
    return r;
  }
};

inline float activeRms(const Buf& x, double fs) {   // RMS over 20 ms frames within 35 dB of the loudest
  const size_t h = (size_t)(0.02 * fs); std::vector<double> e; double mx = 0;
  for (size_t i = 0; i + h <= x.size(); i += h) { double s = 0; for (size_t j = 0; j < h; ++j) s += x[i + j] * x[i + j]; e.push_back(s / h); mx = std::max(mx, s / h); }
  double s = 0; int n = 0; for (double v : e) if (v > mx * 3.2e-4) { s += v; ++n; }
  return (float)std::sqrt(s / std::max(n, 1));
}
inline void normalise(Buf& x, double fs, float db) { const float g = std::pow(10.f, db / 20.f) / (activeRms(x, fs) + 1e-12f); for (float& v : x) v *= g; }

struct Seg { char kind; char vowel; double dur; };   // kind: v vowel, s S f fricative, t k plosive, p pause, m nasal

inline Buf speech(double fs) {
  // formants: a i u e o
  static const double F[5][5] = {{730,1090,2440,3400,4500},{280,2250,2950,3500,4600},{310,870,2250,3300,4300},{530,1840,2480,3450,4500},{570,840,2410,3300,4400}};
  auto vi = [](char c) { return c == 'a' ? 0 : c == 'i' ? 1 : c == 'u' ? 2 : c == 'e' ? 3 : 4; };
  static const Seg script[] = {
    {'p',0,.20},{'s','a',.14},{'v','a',.30},{'v','i',.22},{'t','a',.10},{'v','e',.24},{'S','o',.15},{'v','o',.30},{'p',0,.18},
    {'k','a',.11},{'v','a',.20},{'v','u',.22},{'s','i',.13},{'v','i',.26},{'m','i',.09},{'v','o',.24},{'f','e',.12},{'v','e',.28},{'t','u',.10},{'v','u',.30},{'p',0,.30},
    {'S','a',.14},{'v','a',.18},{'v','e',.20},{'v','i',.24},{'k','o',.11},{'v','o',.20},{'s','o',.12},{'p',0,.12},{'t','i',.10},{'v','i',.18},{'v','a',.36},{'p',0,.25},
    {'m','a',.10},{'v','a',.24},{'v','o',.22},{'v','u',.24},{'S','i',.14},{'v','e',.22},{'t','a',.09},{'v','a',.20},{'s','e',.14},{'v','i',.22},{'k','u',.11},{'v','u',.26},{'s','a',.18},{'p',0,.40}};
  Buf out; uint32_t seed = 7;
  auto rnd = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (double)(int32_t)seed / 2147483648.0; };
  Res res[5]; double cf[5]; for (int i = 0; i < 5; ++i) cf[i] = F[0][i];
  double phase = 0, t = 0, amp = 0, jit = 0, prevFlow = 0;
  BQ sHp = BQ::make(1, 4500, 0.8, fs), sPk = BQ::make(2, 6500, 2.0, fs), shA = BQ::make(2, 2900, 1.6, fs), shB = BQ::make(2, 3800, 2.0, fs),
     fHp = BQ::make(1, 1500, 0.6, fs), tHp = BQ::make(1, 3500, 0.8, fs), kBp = BQ::make(2, 1800, 3.0, fs);
  double total = 0; for (const Seg& s : script) total += s.dur;
  for (const Seg& sg : script) {
    const int n = (int)(sg.dur * fs); const int v = sg.vowel ? vi(sg.vowel) : 0;
    for (int i = 0; i < n; ++i, t += 1 / fs) {
      const double pos = (double)i / n, ts = (double)i / fs;
      const bool voiced = sg.kind == 'v' || sg.kind == 'm';
      for (int k = 0; k < 5; ++k) cf[k] += (F[v][k] - cf[k]) / (0.035 * fs);
      // pitch: declination, accents, vibrato, jitter
      const double ph = std::fmod(t, 2.7) / 2.7;
      double f0 = 150 - 38 * ph + 22 * std::sin(2 * PI * 0.9 * t) + 3.0 * std::sin(2 * PI * 5.3 * t);
      jit += 0.002 * (rnd() - jit); f0 *= 1 + 0.15 * jit;
      amp += ((voiced ? (sg.kind == 'm' ? 0.35 : 1.0) : 0.0) - amp) / (0.008 * fs);
      phase += f0 / fs; if (phase >= 1) phase -= 1;
      double flow = phase < 0.4 ? 0.5 * (1 - std::cos(PI * phase / 0.4)) : phase < 0.56 ? std::cos(PI * (phase - 0.4) / 0.32) : 0.0;
      double src = (flow - prevFlow) * fs / f0 * 0.12; prevFlow = flow;
      src = src * amp + 0.006 * rnd() * amp * (phase < 0.5);
      double y = src;
      for (int k = 0; k < 5; ++k) y = res[k].tick(y, (sg.kind == 'm' && k == 0) ? 260 : cf[k], 60 + 0.04 * cf[k] + (sg.kind == 'm' ? 120 : 0), fs);
      const double w = rnd();
      const double env = std::min(1.0, std::min(ts / 0.015, (sg.dur - ts) / 0.02));
      double c = 0;
      const double s1 = sPk.tick(sHp.tick(w)), sh = shA.tick(w) + shB.tick(w), ff = fHp.tick(w), th = tHp.tick(w), kk = kBp.tick(w);
      if (sg.kind == 's') c = s1 * 0.22 * env;
      else if (sg.kind == 'S') c = sh * 0.20 * env;
      else if (sg.kind == 'f') c = ff * 0.035 * env;
      else if (sg.kind == 't' || sg.kind == 'k') {
        const double a = ts - (sg.dur - 0.05);   // closure, then burst and aspiration
        if (a >= 0) { const double e = a < 0.001 ? a / 0.001 : std::exp(-(a - 0.001) / 0.012); c = (sg.kind == 't' ? th * 0.30 : kk * 0.55) * (e + 0.12 * (1 - pos)); }
      }
      out.push_back((float)(y * 0.5 + c * 0.5));
    }
  }
  normalise(out, fs, -20.f);
  return out;
}

inline Buf vowel(double fs, double f0, double secs, float db = -20.f) {
  Buf out; Res r[5]; const double F[5] = {730, 1090, 2440, 3400, 4500}; double phase = 0, prev = 0;
  for (int i = 0; i < (int)(secs * fs); ++i) {
    phase += f0 / fs; if (phase >= 1) phase -= 1;
    const double flow = phase < 0.4 ? 0.5 * (1 - std::cos(PI * phase / 0.4)) : phase < 0.56 ? std::cos(PI * (phase - 0.4) / 0.32) : 0.0;
    double y = (flow - prev) * fs / f0 * 0.12; prev = flow;
    for (int k = 0; k < 5; ++k) y = r[k].tick(y, F[k], 60 + 0.04 * F[k], fs);
    out.push_back((float)y);
  }
  normalise(out, fs, db);
  return out;
}

inline Buf singing(double secs) {   // 48 kHz; the source is short so it is looped with a 10 ms fade at the joins
  Buf x;
  FILE* p = popen("ffmpeg -v error -i /home/claude/JUCE/examples/Assets/singing.ogg -ac 1 -ar 48000 -f f32le -", "r");
  if (p) { float v; while (std::fread(&v, 4, 1, p) == 1) x.push_back(v); pclose(p); }
  if (x.empty()) { std::fprintf(stderr, "could not decode singing.ogg\n"); std::exit(2); }
  for (int i = 0; i < 480 && i < (int)x.size(); ++i) { x[i] *= i / 480.f; x[x.size() - 1 - i] *= i / 480.f; }
  Buf out; for (size_t i = 0; i < (size_t)(secs * 48000); ++i) out.push_back(x[i % x.size()]);
  normalise(out, 48000, -20.f);
  return out;
}

inline void writeWav(const std::string& path, const Buf& l, const Buf& r, int fs) {
  FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
  const uint32_t n = (uint32_t)l.size(), data = n * 4;
  auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32((uint32_t)fs); u32((uint32_t)fs * 4); u16(4); u16(16);
  std::fwrite("data", 1, 4, f); u32(data);
  for (uint32_t i = 0; i < n; ++i) for (float v : {l[i], r[i]}) u16((uint16_t)(int16_t)std::lround(std::max(-1.f, std::min(1.f, v)) * 32767));
  std::fclose(f);
}
} // namespace tv

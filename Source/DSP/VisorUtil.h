#pragma once
// Small header-only DSP helpers. No JUCE, no allocation.
#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__SSE2__)
#include <xmmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace vsr {

constexpr float kPi = 3.14159265358979f;
constexpr int kTick = 32;   // control-rate block

typedef float v4f __attribute__((vector_size(16)));
typedef int32_t v4i __attribute__((vector_size(16)));

inline v4f splat(float x) { return v4f{x, x, x, x}; }
inline v4f sel(v4i m, v4f a, v4f b) { return (v4f)(((v4i)a & m) | ((v4i)b & ~m)); }
inline v4f vabs(v4f a) { return (v4f)((v4i)a & v4i{0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff}); }
inline v4f vsqrt(v4f a) {
#if defined(__SSE2__)
  return (v4f)_mm_sqrt_ps((__m128)a);
#elif defined(__aarch64__)
  return (v4f)vsqrtq_f32((float32x4_t)a);
#else
  return v4f{std::sqrt(a[0]), std::sqrt(a[1]), std::sqrt(a[2]), std::sqrt(a[3])};
#endif
}
inline float hsum(v4f a) { return (a[0] + a[1]) + (a[2] + a[3]); }

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float dbToLin(float db) { return std::pow(10.f, db * 0.05f); }
inline float linToDb(float x) { return 20.f * std::log10(x + 1e-12f); }
inline float midiToHz(float m) { return 440.f * std::exp2((m - 69.f) / 12.f); }
inline float hzToMidi(float f) { return 69.f + 12.f * std::log2(f / 440.f); }
// one-pole coefficient: y += c * (x - y), time constant in seconds at rate fs
inline float onepole(double seconds, double fs) { return (float)(1.0 - std::exp(-1.0 / (seconds * fs + 1e-9))); }
inline float smoothstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }

// Flush-to-zero for the duration of process().
struct NoDenormals {
#if defined(__SSE2__)
  unsigned int old; NoDenormals() : old(_mm_getcsr()) { _mm_setcsr(old | 0x8040u); } ~NoDenormals() { _mm_setcsr(old); }
#elif defined(__aarch64__)
  uint64_t old;
  NoDenormals() { __asm__ __volatile__("mrs %0, fpcr" : "=r"(old)); uint64_t v = old | (1ull << 24); __asm__ __volatile__("msr fpcr, %0" : : "r"(v)); }
  ~NoDenormals() { __asm__ __volatile__("msr fpcr, %0" : : "r"(old)); }
#else
  NoDenormals() {}
#endif
};

struct Noise {
  uint32_t s = 0x9e3779b9u;
  inline float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * (1.f / 2147483648.f); }
};

// RBJ biquad, transposed direct form II.
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  void reset() { z1 = z2 = 0; }
  inline float tick(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
  void set(double B0, double B1, double B2, double A0, double A1, double A2) {
    b0 = (float)(B0 / A0); b1 = (float)(B1 / A0); b2 = (float)(B2 / A0); a1 = (float)(A1 / A0); a2 = (float)(A2 / A0);
  }
  void lowpass(double fs, double f, double q = 0.7071) {
    double w = 2 * 3.141592653589793 * std::fmin(f, 0.45 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
    set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
  }
  void highpass(double fs, double f, double q = 0.7071) {
    double w = 2 * 3.141592653589793 * std::fmin(f, 0.45 * fs) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
    set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
  }
  void highshelf(double fs, double f, double db) {
    double A = std::pow(10.0, db / 40.0), w = 2 * 3.141592653589793 * std::fmin(f, 0.45 * fs) / fs, c = std::cos(w);
    double al = std::sin(w) / 2 * std::sqrt(2.0), sA = 2 * std::sqrt(A) * al;
    set(A * ((A + 1) + (A - 1) * c + sA), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sA),
        (A + 1) - (A - 1) * c + sA, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sA);
  }
};

} // namespace vsr

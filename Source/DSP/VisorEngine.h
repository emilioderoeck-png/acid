#pragma once
// VISOR engine: header-only C++17, no JUCE, no allocation or locks in process(), zero latency.
#include "VisorBank.h"
#include "VisorCarrier.h"
#include "VisorFx.h"
#include "VisorNotes.h"
#include "VisorParams.h"
#include "VisorTalkbox.h"
#include "VisorTracker.h"

class VisorEngine {
public:
  VisorEngine() { prepare(48000.0, 512); }

  void prepare(double sampleRate, int /*maxBlock: any block size works*/) {
    fs = (sampleRate >= 8000.0 && sampleRate <= 768000.0) ? sampleRate : 48000.0;
    tracker.prepare(fs); carrier.prepare(fs); talkbox.prepare(fs); space.prepare(fs); limiter.prepare(fs);
    hp.highpass(fs, 80.0);
    for (int i = 0; i < 2; ++i) {
      const double q = i == 0 ? 0.5412 : 1.3066;
      detHi[i].highpass(fs, 3000.0, q); detLo[i].lowpass(fs, 1500.0, q); conHp[i].highpass(fs, 4500.0, q); nzHp[i].highpass(fs, 2000.0);
    }
    reset();
  }

  void reset() {
    clearState();
    notes.reset(); notes.allNotesOff(); keyFinder.reset(); bend = 0; snapParams = true;
    meters.clear();
  }

  void setParams(const VisorParams& in) {
    VisorParams p = in, d;
    auto fix = [](float v, float lo, float hi, float def) { return std::isfinite(v) ? vsr::clampf(v, lo, hi) : def; };
    p.talk = fix(p.talk, 0, 1, d.talk); p.formant = fix(p.formant, -12, 12, 0); p.clarity = fix(p.clarity, 0, 1, d.clarity);
    p.heat = fix(p.heat, 0, 1, d.heat); p.space = fix(p.space, 0, 1, d.space); p.mix = fix(p.mix, 0, 1, 1); p.outDb = fix(p.outDb, -24, 12, 0);
    p.detune = fix(p.detune, 0, 1, d.detune); p.sub = fix(p.sub, 0, 1, d.sub); p.glide = fix(p.glide, 0, 1, d.glide);
    p.smear = fix(p.smear, 0, 1, d.smear); p.snap = fix(p.snap, 0, 1, 1); p.inDb = fix(p.inDb, -24, 24, 0);
    p.wave = vsr::clampi(p.wave, 0, 3); p.octave = vsr::clampi(p.octave, -2, 2); p.stack = vsr::clampi(p.stack, 0, 4);
    p.bands = vsr::clampi(p.bands, 0, 3); p.chop = vsr::clampi(p.chop, 0, 4); p.noteMode = vsr::clampi(p.noteMode, 0, 2);
    p.key = vsr::clampi(p.key, 0, 11); p.scale = vsr::clampi(p.scale, 0, 5); p.padLen = vsr::clampi(p.padLen, 0, 3); p.pad = vsr::clampi(p.pad, 0, 3);
    target = p;
  }

  void setTransport(bool isPlaying, double ppqPos, double tempo, double barBeats) {
    playing = isPlaying;
    ppq = std::isfinite(ppqPos) && std::fabs(ppqPos) < 1e12 ? ppqPos : 0.0;
    bpm = std::isfinite(tempo) && tempo > 1.0 && tempo < 1000.0 ? tempo : 120.0;
    beatsPerBar = std::isfinite(barBeats) && barBeats >= 0.5 && barBeats <= 64.0 ? barBeats : 4.0;
  }

  void noteOn(int note, float vel) { notes.noteOn(note, vel); }
  void noteOff(int note) { notes.noteOff(note); }
  void allNotesOff() { notes.allNotesOff(); }
  void setPitchBend(float semis) { bend = std::isfinite(semis) ? vsr::clampf(semis, -24.f, 24.f) : 0.f; }
  // safe to call from the message thread: the audio thread does the reset at its next control tick
  void resetKeyDetection() { keyReset.store(true); meters.detectedKey.store(-1); meters.detectedScale.store(-1); meters.keyConfidence.store(0.f); }

  void process(const float* inL, const float* inR, float* outL, float* outR, int n) {
    vsr::NoDenormals noDenormals;
    int i = 0;
    while (i < n) {
      if (tickPos == 0) controlTick();
      const int len = n - i < vsr::kTick - tickPos ? n - i : vsr::kTick - tickPos;
      chunk(inL + i, inR + i, outL + i, outR + i, len);
      i += len; tickPos = (tickPos + len) % vsr::kTick;
      ppq += (double)len * bpm / (60.0 * fs);
    }
  }

  VisorMeters meters;

private:
  static constexpr float kTargetRms = 0.126f;     // -18 dBFS
  static constexpr float kStartLevel = 0.002f;   // assume a -27 dBFS voice until heard, so a leading "s" is not blown up
  static constexpr float kMakeup = 1.4f;          // +3 dB: brings the finished wet signal to a mix-ready level

  void clearState() {
    tracker.reset(); carrier.reset(); talkbox.reset(); space.reset(); limiter.g = 1;
    hp.reset(); presence.reset(); tilt.reset();
    for (int i = 0; i < 2; ++i) { detHi[i].reset(); detLo[i].reset(); conHp[i].reset(); nzHp[i].reset(); shaper[i].reset(); dcX[i] = dcY[i] = 0; }
    bankIdx = 0; bankN = -1; xfade = 1;
    tickPos = 0;
    gatePow = 0; gateOpen = false; gateHold = 0; gateGain = 0;
    level = kStartLevel; autoGain = 1; compEnv = 0; compGain = 1; compInc = 0;
    eHi = eLo = 0; unv = 0; tbPow = bkPow = 0; tbMatch = tbMatchTarget = 1; lowClar = 0; carrierOn = false;
    pv = 0; pw = 0; agcSeen = agcCount = 0; agc = 1.f; agcNow = 1.f; agcInc = 0;
    pin = 0; pout = 0; heatCompNow = 1; heatInc = 0;
    deEss = 0; chopGain = 1; inPk = outPk = 0; presDb = -100; tiltDb = -100;
  }

  void controlTick() {
    using namespace vsr;
    if (keyReset.exchange(false)) { keyFinder.reset(); meters.detectedKey.store(-1); meters.detectedScale.store(-1); meters.keyConfidence.store(0.f); }
    const float k = snapParams ? 1.f : onepole(0.02, fs / kTick);
    auto sm = [k](float& v, float t) { v += k * (t - v); };
    sm(cur.talk, target.talk); sm(cur.formant, target.formant); sm(cur.clarity, target.clarity); sm(cur.heat, target.heat);
    sm(cur.space, target.space); sm(cur.mix, target.mix); sm(cur.outDb, target.outDb); sm(cur.detune, target.detune);
    sm(cur.sub, target.sub); sm(cur.smear, target.smear); sm(cur.inDb, target.inDb);
    cur.wave = target.wave; cur.octave = target.octave; cur.stack = target.stack; cur.bands = target.bands; cur.chop = target.chop;
    cur.noteMode = target.noteMode; cur.key = target.key; cur.scale = target.scale; cur.padLen = target.padLen; cur.pad = target.pad;
    cur.glide = target.glide; cur.snap = target.snap;
    for (int i = 0; i < 4; ++i) { cur.padRoot[i] = target.padRoot[i]; cur.padType[i] = target.padType[i]; }

    // filter bank (crossfaded when the band count changes)
    static const int counts[4] = {10, 16, 24, 32};
    const int want = counts[cur.bands];
    if (bankN < 0) { bankN = want; bank[bankIdx].prepare(fs, want); xfade = 1; }
    else if (want != bankN && xfade >= 1.f) { bankIdx ^= 1; bankN = want; bank[bankIdx].prepare(fs, want); xfade = 0; }
    for (int b = 0; b < 2; ++b) if (b == bankIdx || xfade < 1.f) { bank[b].control(cur.formant, cur.smear, cur.clarity); bank[b].updateGains(); }
    carrierOn = false;
    for (int i = 0; i < 8; ++i) if (carrier.env[i] > 0.5f) carrierOn = true;
    lowClar = smoothstep(0.75f, 0.45f, tracker.clarity) * 0.45f;
    tbMatchTarget = tbPow > 1e-12f ? clampf(std::sqrt(bkPow / tbPow), 0.03f, 20.f) : 1.f;

    // notes
    int activePad = cur.pad;
    if (playing && cur.padLen > 0) {
      const double beats = cur.padLen == 1 ? beatsPerBar * 0.5 : cur.padLen == 2 ? beatsPerBar : beatsPerBar * 2.0;
      const long long idx = (long long)std::floor(ppq / beats + 1e-9);
      activePad = (int)(((idx % 4) + 4) % 4);
    }
    float out[8];
    if (cur.noteMode == 1) notes.chords(cur, activePad, out);
    else if (cur.noteMode == 2) notes.keys(cur, bend, out);
    else notes.follow(cur, tracker.pitch, out);
    carrier.control(out, cur, snapParams ? 1.f : onepole(0.02, fs / kTick));

    // gains that follow slow detectors, ramped across the tick
    const float ct = compEnv > 0.03f ? std::pow(compEnv / 0.03f, -1.f / 3.f) : 1.f;
    compInc = (ct - compGain) / (float)kTick;
    float at = pw > 1e-12f ? clampf(std::sqrt(pv / pw), 0.02f, 60.f) : agc;
    at = std::fmin(at, agc * 1.01f + 0.002f);      // may fall at once, rises gently: no bursts
    agc = at; agcInc = (agc - agcNow) / (float)kTick;
    const float ht = pout > 1e-12f ? clampf(std::sqrt(pin / pout), 0.5f, 8.f) : 1.f;
    heatInc = (ht - heatCompNow) / (float)kTick;

    const float pd = cur.clarity * 5.f, td = 3.f + cur.heat * 3.f;
    if (std::fabs(pd - presDb) > 0.02f) { presDb = pd; presence.highshelf(fs, 3000.0, pd); }
    if (std::fabs(td - tiltDb) > 0.02f) { tiltDb = td; tilt.highshelf(fs, 2500.0, td); }
    snapParams = false;
    publishMeters(out, activePad);
  }

  void chunk(const float* inL, const float* inR, float* outL, float* outR, int len) {
    using namespace vsr;
    float dryL[kTick], dryR[kTick], v[kTick] = {}, cl[kTick] = {}, cr[kTick] = {};
    const float trim = dbToLin(cur.inDb);
    const float gAtt = onepole(0.002, fs), gRel = onepole(0.012, fs);
    const float openT = 6.31e-6f, closeT = 1.58e-6f;     // -52 / -58 dBFS as power
    const float fadeUp = onepole(0.002, fs), fadeDn = onepole(0.015, fs);
    const float lvA = onepole(0.03, fs), lvR = onepole(0.3, fs);
    const float cA = onepole(0.005, fs), cR = onepole(0.1, fs);
    const float det = onepole(0.005, fs);
    const int holdN = (int)(0.08 * fs);

    bool open[kTick] = {};
    for (int s = 0; s < len; ++s) {
      float l = inL[s], r = inR[s];
      if (!(std::fabs(l) < 64.f)) l = 0;
      if (!(std::fabs(r) < 64.f)) r = 0;
      dryL[s] = l; dryR[s] = r;
      const float mono = 0.5f * (l + r);
      const float pk = std::fabs(mono); inPk += (pk > inPk ? 0.05f : 0.0002f) * (pk - inPk);
      const float x = hp.tick(mono * trim);
      // gate, measured before any gain
      const float px = x * x;
      gatePow += (px > gatePow ? gAtt : gRel) * (px - gatePow);
      if (gatePow > openT) { gateOpen = true; gateHold = holdN; }
      else if (gateOpen && gatePow < closeT) { if (gateHold > 0) --gateHold; else gateOpen = false; }
      else if (gateOpen) gateHold = holdN;
      gateGain += (gateOpen ? fadeUp : fadeDn) * ((gateOpen ? 1.f : 0.f) - gateGain);
      if (!gateOpen && gateGain < 1e-4f) gateGain = 0;
      tracker.push(x, gateOpen) ? onPitchFrame() : void();
      // auto level
      if (gateOpen) {
        level += (px > level ? lvA : lvR) * (px - level);
        autoGain = clampf(kTargetRms / std::sqrt(level + 1e-12f), 0.02f, 15.85f);
      }
      float y = x * autoGain * gateGain;
      const float py = y * y;
      compEnv += (py > compEnv ? cA : cR) * (py - compEnv);
      compGain += compInc;
            y *= compGain;
      v[s] = y;
      open[s] = gateOpen;
    }

    // voiced / unvoiced
    float uv[kTick];
    const float uAtt = onepole(0.0008, fs), eK = onepole(0.002, fs);
    for (int s = 0; s < len; ++s) {
      const float h = detHi[1].tick(detHi[0].tick(v[s] + 1e-18f)), lo = detLo[1].tick(detLo[0].tick(v[s] + 1e-18f));
      eHi += eK * (h * h - eHi); eLo += eK * (lo * lo - eLo);
      const float ratio = eHi / (eHi + eLo + 1e-10f);
      const float u = open[s] ? std::fmax(smoothstep(0.2f, 0.62f, ratio), lowClar) : 0.f;
      unv += (u > unv ? uAtt : det) * (u - unv); uv[s] = unv;     // fast rise: t and k bursts are only ~10 ms
    }

    carrier.render(cl, cr, len);
    const float nzAmt = 0.25f + 0.6f * cur.clarity;
    for (int s = 0; s < len; ++s) {
            const float g = uv[s] * nzAmt;
      const float a = nzHp[0].tick(noiseL.next()), b = nzHp[1].tick(noiseR.next());
      const float duck = 1.f - 0.5f * uv[s];
      cl[s] = cl[s] * duck + a * g; cr[s] = cr[s] * duck + b * g;
    }

    float wl[kTick], wr[kTick];
    bank[bankIdx].process(v, cl, cr, wl, wr, len);
    if (xfade < 1.f) {
      float ol[kTick], orr[kTick];
      bank[bankIdx ^ 1].process(v, cl, cr, ol, orr, len);
      const float inc = 1.f / (float)(0.04 * fs);
      for (int s = 0; s < len; ++s) {
        xfade = std::fmin(1.f, xfade + inc);
        const float a = smoothstep(0.f, 1.f, xfade);
        wl[s] = wl[s] * a + ol[s] * (1 - a); wr[s] = wr[s] * a + orr[s] * (1 - a);
      }
    }

    float tl[kTick], tr[kTick];
    talkbox.process(v, cl, cr, tl, tr, len, cur.formant);
    const float ga = std::cos(cur.talk * 0.5f * kPi), gb = std::sin(cur.talk * 0.5f * kPi);
    const float mc = onepole(0.06, fs);
    const float tmK = onepole(0.01, fs);
    for (int s = 0; s < len; ++s) {
      bkPow += mc * (0.5f * (wl[s] * wl[s] + wr[s] * wr[s]) - bkPow);
      tbPow += mc * (0.5f * (tl[s] * tl[s] + tr[s] * tr[s]) - tbPow);
      tbMatch += tmK * (tbMatchTarget - tbMatch);
      wl[s] = wl[s] * ga + tl[s] * tbMatch * gb; wr[s] = wr[s] * ga + tr[s] * tbMatch * gb;
    }

    // auto loudness: wet follows the levelled voice
        const float ac = onepole(0.5, fs);
    const int warm = (int)(0.025 * fs), agcLong = (int)(0.5 * fs);
    const float conAmt = cur.clarity * 2.6f;
    const float esA = onepole(0.001, fs), esR = onepole(0.04, fs);
    const float pre = 1.8f * dbToLin(cur.heat * 18.f), invPre = 1.f / pre;
    const float hc = onepole(0.1, fs);
    const float dcR = 1.f - (float)(2.0 * 3.14159265 * 15.0 / fs);
    for (int s = 0; s < len; ++s) {
      if (open[s] && carrierOn) {
        // skip the first 25 ms while the bank fills, then average from scratch until the 0.5 s follower takes over
        if (agcSeen < warm) ++agcSeen;
        else {
          if (agcCount < agcLong) ++agcCount;
          const float c = std::fmax(ac, 1.f / (float)agcCount);
          pv += c * (v[s] * v[s] - pv);
          pw += c * (0.5f * (wl[s] * wl[s] + wr[s] * wr[s]) - pw);
        }
      }
      agcNow += agcInc;
      float l = wl[s] * agcNow, r = wr[s] * agcNow;
      // original consonants, de-essed, only while unvoiced
      float c = conHp[1].tick(conHp[0].tick(v[s]));
      const float ac2 = std::fabs(c);
      deEss += (ac2 > deEss ? esA : esR) * (ac2 - deEss);
      if (deEss > 0.08f) c *= std::sqrt(0.08f / deEss);
      float gate = uv[s] * conAmt; if (cur.noteMode == 2 && !carrierOn) gate = 0;
      l += c * gate; r += c * gate;
      // heat
      const float inP = 0.5f * (l * l + r * r);
      float hl = shaper[0].tick(l * pre) * invPre, hr = shaper[1].tick(r * pre) * invPre;
      float dl = hl - dcX[0] + dcR * dcY[0]; dcX[0] = hl; dcY[0] = dl;
      float dr = hr - dcX[1] + dcR * dcY[1]; dcX[1] = hr; dcY[1] = dr;
      // presence and tilt sit inside the loudness compensation, so brightness never changes the level
      dl = tilt.tickL(presence.tickL(dl)); dr = tilt.tickR(presence.tickR(dr));
      pin += hc * (inP - pin); pout += hc * (0.5f * (dl * dl + dr * dr) - pout);
      heatCompNow += heatInc;
      wl[s] = dl * heatCompNow; wr[s] = dr * heatCompNow;
    }
    // chop
    static const double div[5] = {1, 1, 0.5, 1.0 / 3.0, 0.25};
    const float slew = 1.f / (float)(0.003 * fs);
    const bool chopping = cur.chop > 0 && playing;
    const double ppqInc = bpm / (60.0 * fs);
    for (int s = 0; s < len; ++s) {
      float tg = 1.f;
      if (chopping) {
        const double ph = (ppq + (double)s * ppqInc) / div[cur.chop];
        tg = (ph - std::floor(ph)) < 0.55 ? 1.3f : 0.f;
      }
      chopGain += vsr::clampf(tg - chopGain, -slew, slew);
      wl[s] *= chopGain; wr[s] *= chopGain;
    }

    // space, static loudness trim
    space.process(wl, wr, len, cur.space);

    const float ma = std::cos(cur.mix * 0.5f * kPi), mb = std::sin(cur.mix * 0.5f * kPi) * kMakeup;
    const float og = dbToLin(cur.outDb);
    float check = 0;
    for (int s = 0; s < len; ++s) {
      float l = (dryL[s] * ma + wl[s] * mb) * og, r = (dryR[s] * ma + wr[s] * mb) * og;
      limiter.tick(l, r);
      check += l + r;
      outL[s] = l; outR[s] = r;
      const float pk = std::fmax(std::fabs(l), std::fabs(r)); outPk += (pk > outPk ? 0.05f : 0.0002f) * (pk - outPk);
    }
    if (!std::isfinite(check)) {           // never let a bad value out or stay inside
      for (int s = 0; s < len; ++s) outL[s] = outR[s] = 0;
      const int tp = tickPos; clearState(); tickPos = tp; snapParams = true; if (tp != 0) controlTick();
    }
  }

  void onPitchFrame() {
    if (gateOpen && tracker.clarity > 0.8f && tracker.pitch > 0 && unv < 0.3f) {
      keyFinder.add(tracker.pitch, tracker.clarity, 0.008f);
      meters.detectedKey.store(keyFinder.key, std::memory_order_relaxed);
      meters.detectedScale.store(keyFinder.scale, std::memory_order_relaxed);
      meters.keyConfidence.store(keyFinder.conf, std::memory_order_relaxed);
    }
  }

  void publishMeters(const float* out, int activePad) {
    using namespace vsr;
    const auto mo = std::memory_order_relaxed;
    auto lvl = [](float a) { return clampf((linToDb(a) + 60.f) / 60.f, 0.f, 1.f); };
    meters.inLevel.store(lvl(inPk), mo); meters.outLevel.store(lvl(outPk), mo);
    meters.voiced.store(gateOpen ? clampf(1.f - unv, 0.f, 1.f) : 0.f, mo);
    meters.pitchMidi.store(gateOpen ? tracker.pitch : 0.f, mo);
    for (int i = 0; i < 8; ++i) meters.notes[i].store(out[i] >= 0 ? (int)std::lround(out[i]) : -1, mo);
    meters.activePad.store(activePad, mo);
    if (++meterDiv < 8) return;          // bands about every 5 ms
    meterDiv = 0;
    const Bank& b = bank[bankIdx];
    const int n = b.size();
    for (int i = 0; i < 32; ++i) {
      const float pos = (float)i * (float)(n - 1) / 31.f; const int j = (int)pos; const float f = pos - (float)j;
      const float e = b.envelope(j) * (1 - f) + b.envelope(j + 1 < n ? j + 1 : j) * f;
      meters.band[i].store(clampf((linToDb(e) + 54.f) / 40.f, 0.f, 1.f), mo);
    }
  }

  struct Stereo {   // one coefficient set, two states
    vsr::Biquad a, b;
    void reset() { a.reset(); b.reset(); }
    void highshelf(double fs, double f, double db) { a.highshelf(fs, f, db); const float z1 = b.z1, z2 = b.z2; b = a; b.z1 = z1; b.z2 = z2; }
    float tickL(float x) { return a.tick(x); }
    float tickR(float x) { return b.tick(x); }
  };

  double fs = 48000, ppq = 0, bpm = 120, beatsPerBar = 4;
  bool playing = false, snapParams = true;
  float bend = 0;
  VisorParams target, cur;
  vsr::PitchTracker tracker; vsr::KeyFinder keyFinder; vsr::NoteBrain notes; vsr::Carrier carrier;
  vsr::Bank bank[2]; vsr::Talkbox talkbox; vsr::Space space; vsr::Limiter limiter; vsr::Shaper shaper[2];
  vsr::Biquad hp, detHi[2], detLo[2], conHp[2], nzHp[2];
  Stereo presence, tilt;
  vsr::Noise noiseL{0x2545F491u}, noiseR{0x8F1BBCDCu};
  int bankIdx = 0, bankN = -1, tickPos = 0, gateHold = 0, meterDiv = 0, agcSeen = 0, agcCount = 0;
  float xfade = 1, gatePow = 0, gateGain = 0, level = 0, autoGain = 1, compEnv = 0, compGain = 1, compInc = 0;
  float eHi = 0, eLo = 0, unv = 0, tbPow = 0, bkPow = 0, tbMatch = 1;
  float pv = 0, pw = 0, agc = 1, agcNow = 1, agcInc = 0, pin = 0, pout = 0, heatCompNow = 1, heatInc = 0;
  float lowClar = 0, tbMatchTarget = 1;
  bool carrierOn = false;
  float deEss = 0, chopGain = 1, inPk = 0, outPk = 0, presDb = -100, tiltDb = -100, dcX[2] = {}, dcY[2] = {};
  bool gateOpen = false;
  std::atomic<bool> keyReset{false};
};

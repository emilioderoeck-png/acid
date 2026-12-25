#pragma once
// VISOR shared parameter / meter contract (no JUCE).
#include <atomic>

struct VisorParams {
  // front macros
  float talk = 0.35f;      // 0 = filter-bank vocoder, 1 = talkbox (LPC)
  float formant = 0.f;     // -12..12 semitones
  float clarity = 0.6f;    // 0..1 consonants, presence, envelope speed
  float heat = 0.3f;       // 0..1 drive and brightness
  float space = 0.3f;      // 0..1 ensemble width, then reverb
  float mix = 1.f;         // 0..1 dry/wet
  float outDb = 0.f;       // -24..12
  // details
  int   wave = 1;          // 0 Saw 1 Super 2 Pulse 3 Hollow
  float detune = 0.35f;    // 0..1 -> 0..30 cents
  float sub = 0.2f;        // 0..1 sub oscillator an octave down
  int   octave = 0;        // -2..2
  float glide = 0.05f;     // 0..1 -> 0..400 ms (squared)
  int   stack = 3;         // 0 Solo 1 Octaves 2 Fifths 3 Chord 4 Wide
  int   bands = 2;         // 0:10 1:16 2:24 3:32
  float smear = 0.15f;     // 0..1 envelope release 8..400 ms
  float snap = 1.f;        // 1 = hard robot pitch, 0 = natural pitch
  int   chop = 0;          // 0 Off 1 1/4 2 1/8 3 1/8T 4 1/16
  float inDb = 0.f;        // -24..24 input trim
  // notes (belong to the user's song: presets NEVER touch these)
  int   noteMode = 0;      // 0 Follow voice, 1 Chords, 2 Keys (MIDI; only in VISOR Keys, where it is the default)
  int   key = 0;           // 0..11 C..B
  int   scale = 0;         // 0 Any note 1 Major 2 Minor 3 Dorian 4 Harmonic minor 5 Minor pentatonic
  int   padRoot[4] = {9,5,0,7};       // Am F C G
  int   padType[4] = {1,0,0,0};       // 0 maj 1 min 2 7 3 maj7 4 min7 5 sus4 6 power 7 min9
  int   padLen = 2;        // 0 Hold (manual) 1 half bar 2 one bar 3 two bars
  int   pad = 0;           // selected pad when Hold or when the song is stopped
};

struct VisorMeters {       // written by audio thread, read by UI
  std::atomic<float> band[32];   // 0..1 perceptual level per band, low to high (always 32, interpolated)
  std::atomic<float> inLevel, outLevel;       // 0..1
  std::atomic<float> voiced;                  // 0..1
  std::atomic<float> pitchMidi;               // tracked voice pitch, 0 if none
  std::atomic<int>   notes[8];                // sounding MIDI notes, -1 = off
  std::atomic<int>   activePad;               // 0..3
  std::atomic<int>   detectedKey, detectedScale; // -1 while unsure; scale 1 or 2
  std::atomic<float> keyConfidence;           // 0..1

  VisorMeters() { clear(); }
  void clear() {
    for (auto& b : band) b.store(0.f);
    inLevel.store(0.f); outLevel.store(0.f); voiced.store(0.f); pitchMidi.store(0.f);
    for (auto& n : notes) n.store(-1);
    activePad.store(0); detectedKey.store(-1); detectedScale.store(-1); keyConfidence.store(0.f);
  }
};

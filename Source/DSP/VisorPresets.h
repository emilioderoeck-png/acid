#pragma once
#include "VisorParams.h"

// Presets never touch the note fields (noteMode, key, scale, padRoot, padType, padLen, pad) or inDb / mix.

struct VisorPreset { const char* name; const char* group; const char* blurb; VisorParams p; };

namespace visor_detail {
template <class F> inline VisorParams make(F f) { VisorParams p; f(p); return p; }
}

inline const VisorPreset visorPresets[] = {
  {"Chrome Choir", "Chords", "Big bright super-saw chords.", visor_detail::make([](VisorParams& p){ p.talk=0.25f; p.clarity=0.65f; p.heat=0.35f; p.space=0.45f; p.wave=1; p.detune=0.45f; p.sub=0.25f; p.stack=4; p.bands=3; p.smear=0.12f; })},
  {"Talking Metal", "Lead", "Hot, dry talkbox, one note.", visor_detail::make([](VisorParams& p){ p.talk=1.f; p.clarity=0.65f; p.heat=0.65f; p.space=0.06f; p.wave=0; p.detune=0.15f; p.sub=0.15f; p.stack=0; p.glide=0.18f; p.bands=2; p.smear=0.08f; })},
  {"Steel Throat", "Lead", "Hard snapped robot lead.", visor_detail::make([](VisorParams& p){ p.talk=0.55f; p.clarity=0.7f; p.heat=0.5f; p.space=0.18f; p.wave=0; p.detune=0.25f; p.sub=0.2f; p.stack=1; p.glide=0.f; p.snap=1.f; p.smear=0.06f; })},
  {"Night Drive", "Chords", "Warm pulse chords with wide ensemble.", visor_detail::make([](VisorParams& p){ p.talk=0.2f; p.clarity=0.65f; p.heat=0.35f; p.space=0.4f; p.wave=2; p.detune=0.4f; p.sub=0.3f; p.stack=3; p.smear=0.2f; })},
  {"Mirror Ball", "Rhythm", "Bright eighth-note pulse for the floor.", visor_detail::make([](VisorParams& p){ p.talk=0.2f; p.clarity=0.65f; p.heat=0.4f; p.space=0.35f; p.wave=1; p.detune=0.4f; p.sub=0.2f; p.stack=4; p.chop=2; p.bands=2; })},
  {"Low Voltage", "Bass", "An octave down with a deep sub.", visor_detail::make([](VisorParams& p){ p.talk=0.3f; p.clarity=0.6f; p.heat=0.45f; p.space=0.1f; p.wave=0; p.detune=0.15f; p.sub=0.7f; p.octave=-1; p.stack=0; p.bands=1; p.glide=0.12f; })},
  {"Two Machines", "Lead", "Robot duet in fifths.", visor_detail::make([](VisorParams& p){ p.talk=0.5f; p.clarity=0.65f; p.heat=0.35f; p.space=0.3f; p.wave=0; p.detune=0.35f; p.sub=0.15f; p.stack=2; p.bands=2; })},
  {"Human Error", "Strange", "Ten bands, hot and broken.", visor_detail::make([](VisorParams& p){ p.talk=0.f; p.clarity=0.65f; p.heat=0.85f; p.space=0.15f; p.wave=3; p.detune=0.3f; p.sub=0.2f; p.stack=1; p.bands=0; p.smear=0.1f; })},
  {"Glass Android", "Space", "High formant in a clear, open room.", visor_detail::make([](VisorParams& p){ p.talk=0.25f; p.clarity=0.7f; p.heat=0.2f; p.space=0.45f; p.formant=2.5f; p.wave=1; p.detune=0.3f; p.sub=0.f; p.stack=3; p.bands=3; p.smear=0.12f; })},
  {"Slow Orbit", "Space", "Long smeared tails, very wide.", visor_detail::make([](VisorParams& p){ p.talk=0.1f; p.clarity=0.45f; p.heat=0.2f; p.space=0.85f; p.wave=1; p.detune=0.6f; p.sub=0.25f; p.stack=4; p.bands=2; p.smear=0.65f; p.glide=0.3f; })},
  {"Factory Line", "Rhythm", "Hard sixteenth-note machine gate.", visor_detail::make([](VisorParams& p){ p.talk=0.35f; p.clarity=0.65f; p.heat=0.65f; p.space=0.12f; p.wave=2; p.detune=0.2f; p.sub=0.35f; p.stack=1; p.chop=4; p.smear=0.04f; })},
  {"Soft Circuit", "Chords", "Gentle, hollow and calm.", visor_detail::make([](VisorParams& p){ p.talk=0.15f; p.clarity=0.55f; p.heat=0.08f; p.space=0.4f; p.wave=3; p.detune=0.25f; p.sub=0.15f; p.stack=3; p.smear=0.25f; p.bands=2; })},
  {"Giant", "Bass", "Huge low voice, formant and pitch down.", visor_detail::make([](VisorParams& p){ p.talk=0.15f; p.formant=-3.f; p.clarity=0.65f; p.heat=0.45f; p.space=0.3f; p.wave=0; p.detune=0.3f; p.sub=0.55f; p.octave=-1; p.stack=1; p.bands=2; })},
  {"Pocket Robot", "Strange", "Small, high and chirpy.", visor_detail::make([](VisorParams& p){ p.talk=0.25f; p.formant=2.5f; p.clarity=0.75f; p.heat=0.3f; p.space=0.08f; p.wave=2; p.detune=0.1f; p.sub=0.f; p.octave=1; p.stack=3; p.bands=1; })},
  {"Radio Ghost", "Strange", "Thin voice from a far-off receiver.", visor_detail::make([](VisorParams& p){ p.talk=0.1f; p.clarity=0.65f; p.heat=0.55f; p.space=0.35f; p.wave=2; p.detune=0.5f; p.sub=0.f; p.stack=2; p.bands=1; p.smear=0.12f; p.formant=1.5f; })},
  {"Almost Human", "Strange", "Talkbox that keeps some of your pitch.", visor_detail::make([](VisorParams& p){ p.talk=0.8f; p.clarity=0.8f; p.heat=0.35f; p.space=0.2f; p.wave=0; p.detune=0.2f; p.sub=0.1f; p.stack=0; p.snap=0.35f; p.glide=0.1f; p.bands=3; })},
};

inline const int numVisorPresets = (int)(sizeof(visorPresets) / sizeof(visorPresets[0]));

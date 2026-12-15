# AcidSynth v2

A 303-rooted acid synth that grew up: 3 oscillators with FM and unison, 4 filter modes, drawable envelopes,
2 LFOs, 5 distortions, a tempo-synced ping-pong delay, a 16-step sequencer with a generator, 20 factory presets,
a sound randomiser, A/B **MORPH**, 4 **macro knobs** and a **mapping matrix** where any knob can drive any other knob.
Builds as **Audio Unit (for Logic Pro)**, VST3 and a standalone app. Look: Teenage Engineering-inspired.

## Updating from v1 (GitHub)

1. Open your repository on github.com. Delete the old `Source` and `tests` folders (open each, click the three dots, Delete directory).
2. *Add file > Upload files*: drag in the **contents** of this folder (`Source`, `tests`, `CMakeLists.txt`, `README.md`, and the hidden `.github` folder, or see the note below). Commit.
3. Open the **Actions** tab. A build starts by itself (about 10-15 minutes). When it is green, download the **AcidSynth-macOS** artifact.
4. Unzip it (it is zipped twice), then in Terminal:

   ```bash
   xattr -cr ~/Downloads/AcidSynth.component
   cp -R ~/Downloads/AcidSynth.component ~/Library/Audio/Plug-Ins/Components/
   killall -9 AudioComponentRegistrar
   ```
5. Restart Logic. Instrument slot: *AU Instruments > AcidLab > AcidSynth*.

The `.github/workflows/build.yml` from your first upload keeps working; `build-workflow.yml` here is a spare copy.
If the build fails, open the failing step in the Actions log and paste me the lines containing `error:`.

**Important:** parameter names changed in v2, so Logic projects saved with v1 will not restore their knob settings.

## The interface

* **Header:** `<` `>` browse the 20 factory presets (they also appear in Logic's preset menu). `RANDOM SOUND` makes a new patch;
  `AMT` sets how far it drifts from the current sound (100% = brand new).
* **Scenes + MORPH:** `A` and `B` are two sounds. The knobs always edit the selected scene. The MORPH slider blends A into B
  (automate it for evolving sounds). Cutoff and times blend evenly by ear; menus and switches flip at the halfway point.
* **Macros 1-4:** performance knobs, automatable. They do nothing until you assign them in the matrix.
* **Pages:** `OSC` (3 oscillators, mix, FM, unison, pitch envelope), `FILTER` (response display, draggable ADSRs with a live level bar),
  `MOD` (2 LFOs with live phase dot, the matrix), `FX` (distortion curve, delay), `SEQ` (sequencer, generator, pattern grid).

## Sound

* **Oscillators:** SINE / TRI / SAW / SQR per oscillator, with level, octave, semitone, fine and pulse width. All three play at once.
* **FM:** `FM 3>2` and `FM 2>1` modulate phase (the modulating oscillator does not have to be audible). `FM ENV` makes the FM amount follow the filter envelope, which gives bell and pluck attacks.
* **Unison:** up to 7 voices per oscillator with detune and stereo spread (level is normalised).
* **Filter:** LP18 (closest to the 303), LP24, BP, HP, all with the saturating ladder and resonance. Accent makes steps louder, brighter and shorter.
* **Pitch envelope:** `P.ENV` amount and `P.TIME`, for kicks, zaps and hoover swoops.
* **Distortion:** SOFT, HARD, FOLD (wavefolder), TUBE (asymmetric), CRUSH (bit and sample-rate reduction), with DRIVE and MIX. The FX page shows the transfer curve.
* **LFOs:** SINE / TRI / SAW / SQR / S&H, free (Hz) or tempo-synced, with a target each: CUTOFF, PITCH, RESO, AMP, PW, FM, DRIVE.
* **Delay:** ping-pong, synced to the host tempo (1/16 to 1/2, dotted options), feedback and tone.

## Mapping knobs (the matrix)

Eight slots on the MOD page. Each slot = **source** > **target** x **amount** (-100% to +100%).
The source is Macro 1-4 **or any other knob**; the target is any continuous knob. The target moves in its own knob travel,
so a cutoff mapping sweeps evenly by ear. Several slots can drive the same target (they add). Sources are read before any slot is applied, so two knobs can drive each other without feedback or runaway.
Example: Macro 1 > CUTOFF +60%, Macro 1 > RESO +25%, Macro 1 > DRIVE +40% turns one knob into a "more acid" control.
Matrix assignments are part of the sound (saved with scenes and morphed). Macro positions are global.

## Sequencer and generator

* **SEQ ON:** the key you hold is the root note; the pattern plays as offsets above it, locked to Logic's tempo. `LATCH` keeps it running after you let go; `RETRIG` restarts from step 1 on a new key.
* **Steps:** note offset (drag, double-click to reset), `GATE`, `ACC`, `SLIDE`, `TIE`.
* **Cutoff locks:** the slider lane under each step offsets the filter cutoff for that step (quarter octaves). Hardware-style parameter locks.
* **EVOLVE:** each cycle the pattern has this chance of mutating a step or two. Turn it up and the line develops by itself. Hold a key and walk away.
* **Generator:** `RANDOM` (density, accents, slides, locks, scale, range) or `EUCLID` (HITS spread over LENGTH steps, ROTATE shifts it). `MUTATE` makes small changes.

## Layout

```
Source/DSP/ParamSpec.h     every parameter, one table (JUCE-free)
Source/DSP/DspUtil.h       waves, ADSR, LFO, distortion, delay
Source/DSP/AcidVoice.h     the voice: oscillators, FM, unison, filter, envelopes
Source/DSP/AcidEngine.h    MIDI, sequencer, LFO routing, delay
Source/DSP/MacroMatrix.h   macros and the knob-to-knob matrix
Source/DSP/Morph.h         scene blending
Source/DSP/Presets.h       20 factory presets
Source/DSP/Randomizer.h    sound randomiser
Source/DSP/Pattern.h       pattern model, generator, euclid, evolve
Source/DSP/EngineGlue.h    parameter values -> engine settings
Source/Parameters.h        host parameter layout
Source/UI/                 look and feel, widgets, live displays, pages
tests/test_engine.cpp      offline DSP tests (no JUCE needed), run by the build
```

## Honest status

The DSP (everything under `Source/DSP`) is tested offline: waveforms, FM sidebands, detune, unison stereo, filter types, envelopes,
LFO rate and sync, distortion, delay, matrix, morph, evolve, euclid, all presets and 300 random patches (finite, audible, not clipping).
The plugin shell and interface (`Source/*.cpp`, `Source/UI`) have never been compiled or looked at in a real host, and nobody has
listened to the sound. Expect to iterate: send build errors, and tell me what sounds or feels off.

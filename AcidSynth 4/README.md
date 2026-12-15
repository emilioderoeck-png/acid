# AcidSynth v5

A 303-rooted acid synth that grew up into a small groovebox: 3 oscillators with FM and unison, **two filters with 30 types each**,
drawable envelopes, 2 LFOs, 5 distortions, a tempo-synced ping-pong delay, a **4-slot effects rack with 23 effects**,
a 16-step sequencer with a generator, an **8-pad sampler and drum sequencer with 112 built-in sounds (and your own samples)**,
**176 categorised factory presets** with **named, preset-specific macros**, a sound randomiser, A/B **MORPH**, a **mapping matrix**
where any knob can drive any other knob, and a **colour wheel** to set the two colours of the interface (remembered).
Builds as **Audio Unit (for Logic Pro)**, VST3 and a standalone app.

## Updating (GitHub)

1. Open your repository on github.com. **Delete the old `Source` and `tests` folders** (open each, click the three dots, Delete directory). Keep only one copy of the project in the repository.
2. *Add file > Upload files*: drag in the **contents** of this folder (`Source`, `tests`, `CMakeLists.txt`, `README.md`, and the hidden `.github` folder, or see the note below). Commit.
3. Open the **Actions** tab. A build starts by itself (about 10-15 minutes). When it is green, download the **AcidSynth-macOS** artifact.
4. Unzip it (it is zipped twice), then in Terminal (use your own folder path instead of `<folder>`):

   ```bash
   xattr -cr <folder>/AcidSynth.component
   rm -rf ~/Library/Audio/Plug-Ins/Components/AcidSynth.component
   cp -R <folder>/AcidSynth.component ~/Library/Audio/Plug-Ins/Components/
   killall -9 AudioComponentRegistrar
   defaults read ~/Library/Audio/Plug-Ins/Components/AcidSynth.component/Contents/Info CFBundleShortVersionString
   ```
   The last line should print `0.4.0`.
5. Restart Logic. Instrument slot: *AU Instruments > AcidLab > AcidSynth*. Remove the old AcidSynth from the track and add it again.

The `.github/workflows/build.yml` from your first upload keeps working; `build-workflow.yml` here is a spare copy.
If the build fails, open the failing step in the Actions log and paste me the lines containing `error:`.

**Important:** parameters were added in v5 (effects rack, drums), so Logic projects saved with an older version may not restore every knob.

## The interface

* **Header:** **click the preset name** to open the preset menu (one submenu per category: ACID, BASS, LEAD, PAD, PLUCK, STAB, FX, PERC, SEQ, then the drum kits HOUSE, TECHNO, ELECTRO, BREAKS, DUB, HIPHOP, WORLD, WEIRD, and GROOVE for acid lines with drums). `<` `>` step through them. The presets also appear in Logic's own preset menu, named `CATEGORY / NAME`. `RANDOM SOUND` makes a new patch (it also picks effects in slots 1 and 2); `AMT` sets how far it drifts from the current sound.
* **THEME:** opens two colour wheels, **BODY** (the background) and **INK** (text, keys, panels). Drag on the disc for hue and saturation, on the bar under it for brightness, or type a hex code. There are twelve ready-made pairs, `SWAP` and `RESET`. The colours are saved in a small settings file and used every time the plugin opens.
* **Scenes + MORPH:** `A` and `B` are two sounds. The knobs always edit the selected scene. The MORPH slider blends A into B (automate it for evolving sounds).
* **Macros 1-4:** performance knobs, automatable. **Double-click a macro's name to rename it.** Every factory preset wires its four macros to useful things and names them (BITE, ZAP, WOBBLE, SWELL, WIDE, DUB, TIGHT, ROOM ...). Loading a preset resets the macros to zero and shows its names.
* **Pages:** `OSC`, `FILTER`, `MOD` (2 LFOs and the matrix), `FX` (distortion, delay, the effects rack), `DRUMS` (the sampler and drum sequencer), `SEQ` (the acid sequencer and generator).

## Effects rack

Four slots in series (1 > 2 > 3 > 4) after the distortion and delay. Each slot has an effect, a `MIX` and three knobs that are named after the effect you pick:
CHORUS, FLANGER, PHASER, TREMOLO, AUTOPAN, REVERB, BITCRUSH, COMPRESS, EQ (3-band), DJ FILTER, RINGMOD, FREQ SHIFT, WIDENER, STUTTER (beat-synced repeats),
TRANCE GATE (rhythmic gate patterns), TAPE (wow, saturation), DUB ECHO, PITCH (shifter with feedback), WAVESHAPE, LO-FI (band-limit, noise, wobble), TRANSIENT (attack/sustain shaper), COMB, PUMP (sidechain-style ducking synced to the tempo).
All slot parameters are automatable and can be targets in the matrix.

## Drums and the sampler

* **8 pads.** Each pad has a sound, `LVL`, `PIT`, `DEC`, `PAN`, `TONE`, a choke group (`CHK`, e.g. closed hat chokes open hat), mute, and its own 16-step lane with its own **length** (`LEN`), so you can run 5 against 7 against 16.
* **Steps:** click for a hit, click again for an accent, again to clear. Right-click clears. Drag to paint.
* **Sounds:** the pad's sound menu has **112 built-in sounds** in 10 categories (kicks, snares, claps, rims, hats, cymbals, toms, percussion, FX, synth hits), all synthesised by the plugin.
* **Your own samples:** in the sound menu choose `LOAD A FILE...`, or **drop an audio file on a row**. WAV, AIFF, FLAC and (on a Mac) MP3/M4A work, up to 20 seconds. The file's path is saved with the project; if you move the file the pad stays empty until it is found again.
* **Timing:** the drums play while the host transport runs, locked to the tempo. `FREE RUN` lets them play without the transport (handy in the standalone app). `RATE` is 1/16, 1/8, 1/16T or 1/32, with `SWING`.
* **Keys:** with `KEYS C1-G1` on, MIDI notes 36-43 play pads 1-8 live (they don't play the synth then). The `>` button next to each pad auditions it.
* **Routing:** `THRU FX` sends the drums through the effects rack; `DRY` adds them after it. `RANDOM` writes a believable lane for each pad's sound, `CLEAR` empties them.
* Drum presets bring their own lanes and sounds. Loading a synth-only preset keeps the lanes you have but switches the drums off.

## Sound

* **Oscillators:** SINE / TRI / SAW / SQR per oscillator, with level, octave, semitone, fine and pulse width. All three play at once.
* **FM:** `FM 3>2` and `FM 2>1` modulate phase (the modulating oscillator does not have to be audible). `FM ENV` makes the FM amount follow the filter envelope, which gives bell and pluck attacks.
* **Unison:** up to 7 voices per oscillator with detune and stereo spread (level is normalised).
* **Filters:** two of them, 30 types each. `LP18 303`, `LP24`, `BP`, `HP` are the saturating ladder; then `LP12`, `LP36`, `LP MS20` (screaming), `LP6`, `HP12`, `HP24`, `BP12`, `BP24`, `NOTCH`, `NOTCH 2`, `PEAK`, `LSHELF`, `HSHELF`, `DJ` (one knob: low-pass below the middle, high-pass above), `PHASER 4/8`, `COMB +/-`, `FLANGE +/-`, `STRING` (a plucked-string resonator), `VOWEL` (the cutoff sweeps A-E-I-O-U), `RINGMOD`, `SCREAM`, `SHIFT +/-` (frequency shifter). On the comb, flange, string, ring mod and shift types the cutoff is the pitch of the effect.
  Filter 2 runs `SERIAL` (it eats filter 1) or `PARALLEL` (both eat the oscillators); `MIX` at zero bypasses it. Filter 2 follows the filter envelope by its own `ENV AMT`. Accent makes steps louder, brighter and shorter.
* **Pitch envelope:** `P.ENV` amount and `P.TIME`, for kicks, zaps and hoover swoops.
* **Distortion:** SOFT, HARD, FOLD (wavefolder), TUBE (asymmetric), CRUSH (bit and sample-rate reduction), with DRIVE and MIX. The FX page shows the transfer curve.
* **LFOs:** SINE / TRI / SAW / SQR / S&H, free (Hz) or tempo-synced, with a target each: CUTOFF, PITCH, RESO, AMP, PW, FM, DRIVE.
* **Delay:** ping-pong, synced to the host tempo (1/16 to 1/2, dotted options), feedback and tone.

## Mapping knobs (the matrix)

Eight slots on the MOD page. Each slot = **source** > **target** x **amount** (-100% to +100%).
The source is Macro 1-4 **or any other knob**; the target is any continuous knob. The target moves in its own knob travel,
so a cutoff mapping sweeps evenly by ear. Several slots can drive the same target (they add). Sources are read before any slot is applied, so two knobs can drive each other without feedback or runaway.
Example: Macro 1 > CUTOFF +60%, Macro 1 > RESO +25%, Macro 1 > DRIVE +40% turns one knob into a "more acid" control.
Matrix assignments are part of the sound (saved with scenes and morphed). Macro positions and names are global. The source and target pickers are grouped menus (FILTER, ENVELOPE, OSC, LFO, FX, DRUMS), and a macro source shows the macro's current name. The factory presets connect their macros through these same slots, so a preset's four macros can use up to 8 targets between them.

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
Source/DSP/Filters.h       the 30 filter types and their display response
Source/DSP/Presets.h       176 factory presets, written as readable text lines (macros, effects and drum lanes included)
Source/DSP/Fx.h            the 23 effects and the 4-slot rack
Source/DSP/Drums.h         drum machine, lanes, generator, sample playback
Source/DSP/DrumLibrary.h   the 112 synthesised percussion sounds
Source/DSP/Randomizer.h    sound randomiser
Source/DSP/Pattern.h       pattern model, generator, euclid, evolve
Source/DSP/EngineGlue.h    parameter values -> engine settings
Source/Parameters.h        host parameter layout
Source/UI/ThemePanel.h     the colour wheels
Source/UI/DrumsPage.h      the DRUMS page
Source/UI/                 look and feel, widgets, live displays, pages
tests/test_engine.cpp      offline DSP tests (no JUCE needed), run by the build
tests/test_filters.cpp     offline tests of every filter type
```

## Honest status

The DSP (everything under `Source/DSP`) is tested offline: waveforms, FM sidebands, detune, unison stereo, filter types, envelopes,
LFO rate and sync, distortion, delay, matrix, morph, evolve, euclid, all 30 filter types (stable, correct response, level), all presets (parse, level-balanced, distinct) and 300 random patches (finite, audible, not clipping).
The plugin shell and interface (`Source/*.cpp`, `Source/UI`) have never been compiled or looked at in a real host, and nobody has
listened to the sound. Expect to iterate: send build errors, and tell me what sounds or feels off.


## Writing your own presets

Open `Source/DSP/Presets.h`. A preset is one line: `CATEGORY/NAME/PATTERN/id=value id=value ...`. Ids are the parameter ids in `ParamSpec.h`
(`cutoff`, `resonance`, `f2type`, ...), values are numbers or choice names (`SAW`, `COMB_+`, `1/8D`). Unnamed parameters stay at their default.
The offline test reports any line it cannot read.

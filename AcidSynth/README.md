# AcidSynth

A monophonic 303-style acid bass synth with a built-in 16-step pattern sequencer and pattern generator.
Builds as **Audio Unit (for Logic Pro)**, VST3 and a standalone app. Look: Teenage Engineering-inspired
(warm off-white, black ink, one orange accent, monospaced caps).

## Get the plugin without installing Xcode or JUCE (GitHub Actions)

1. Make a free account at github.com and create a **new repository** (private is fine).
2. Upload the *contents* of this folder to it (keep the `.github` folder, which is hidden on macOS:
   press Cmd+Shift+. in Finder to show hidden files; or drag the whole folder in the GitHub web uploader).
   If the hidden `.github` folder did not upload: in GitHub choose *Add file > Create new file*, type the name
   `.github/workflows/build.yml`, and paste in the contents of `build-workflow.yml` from this folder.
3. Open the repository's **Actions** tab. The *Build AcidSynth (macOS)* workflow starts by itself
   (or press *Run workflow*). It takes roughly 10-15 minutes the first time.
4. When it is green, open the run and download the **AcidSynth-macOS** artifact (a zip).
5. Unzip it, then in Terminal:

   ```bash
   # remove the macOS quarantine flag from the downloaded plugin
   xattr -cr ~/Downloads/AcidSynth.component

   # install for Logic
   cp -R ~/Downloads/AcidSynth.component ~/Library/Audio/Plug-Ins/Components/
   ```

6. Open Logic Pro. If it does not appear, quit Logic and run `killall -9 AudioComponentRegistrar`, then reopen.
   You can check the plugin with `auval -v aumu Acs1 Acdl`.
7. In Logic: create a **Software Instrument** track, click the instrument slot, choose
   *AU Instruments > AcidLab > AcidSynth*.

If the build fails, open the failing step in the Actions log and send me the error text.

## How it works

* **Sequencer OFF:** normal monophonic synth. Play MIDI; overlapping (legato) notes slide; velocity 100+ is an accent.
* **Sequencer ON:** the key you hold is the **root note**. The pattern plays as semitone offsets above it, locked to
  Logic's tempo and transport. Hold C2 for the pattern as written, hold F2 for the same line a fourth higher.
  * `LATCH`: keep playing after the key is released (otherwise the pattern stops when you let go).
  * `RETRIG`: a new root note restarts the pattern from step 1 (otherwise it keeps its place and only changes key).
* **Steps:** each column has a note offset (drag the vertical slider, double-click to reset to 0), and keys for
  `GATE` (step plays), `ACC` (accent), `SLIDE` (glide into the next step's note), `TIE` (hold the previous note, no retrigger).
* **Generator:** `RANDOM` writes a new pattern using DENSITY / ACCENTS / SLIDES / SCALE / RANGE; `MUTATE` makes a few small
  changes to the current one.
* **Automation:** every knob, switch and menu is a normal host parameter, so it is automatable in Logic. The step data
  itself is saved with the project but is not an automatable parameter.

## Project layout

```
Source/DSP/AcidVoice.h     oscillator, ladder filter, envelopes, accent, slide
Source/DSP/AcidEngine.h    MIDI handling + step sequencer (host-synced)
Source/DSP/Pattern.h       pattern data model, generator, mutate
Source/Parameters.h        all automatable parameters
Source/UI/TELookAndFeel.h  the Teenage Engineering look
Source/PluginProcessor.*   JUCE processor
Source/PluginEditor.*      UI layout
tests/test_engine.cpp      offline DSP tests (no JUCE needed)
```

Run the DSP tests anywhere with a C++ compiler:

```bash
c++ -std=c++17 -O2 -ISource/DSP tests/test_engine.cpp -o test_engine && ./test_engine
```

## Licensing note

JUCE is free for personal use under its free tier; selling the plugin commercially may require a JUCE licence
(check juce.com). The plugin code itself is yours.

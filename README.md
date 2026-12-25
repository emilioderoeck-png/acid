# VISOR

A robot-voice vocoder for Logic Pro. Put it on a vocal, press play, and it already sounds finished.

| Plugin | Where it goes in Logic | Use it for |
|---|---|---|
| **VISOR** | Audio FX slot on the vocal track | Notes follow your voice, or four chord pads that move with the song. |
| **VISOR Keys** | Instrument slot of a software instrument track (AU MIDI-controlled Effects) | Play the chords on your keyboard. Pick the vocal track in the **Side Chain** menu at the top of the plugin window. |

## Install

From the unzipped `VISOR-macOS` folder, in Terminal:

```sh
mkdir -p ~/Library/Audio/Plug-Ins/Components
cp -R VISOR*.component ~/Library/Audio/Plug-Ins/Components/
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/VISOR*.component
killall -9 AudioComponentRegistrar
```

Then reopen Logic Pro. The `.vst3` files are for other hosts and go in `~/Library/Audio/Plug-Ins/VST3/`.

The plugins are signed ad hoc (no Apple developer account), which is why the quarantine flag has to be removed once.

## Quick start

1. Insert **VISOR** on a vocal. The first preset is ready to go.
2. Browse presets by clicking the preset name. Presets change the sound only, never your key, chords or input trim.
3. For harmonies in your song's key, press **Find key** after a few seconds of singing.
4. For fixed chords, switch to **Chords** and edit the four pads.

## Build

GitHub Actions (`.github/workflows/build.yml`) builds universal AU and VST3 bundles, validates both Audio Units
with `auval` and uploads `VISOR-macOS`. It runs on pushes to `visor-vocoder` and by hand.

On a Mac:

```sh
cmake -B build -G Xcode
cmake --build build --config Release
```

JUCE 8.0.4 is downloaded automatically; pass `-DVISOR_JUCE_PATH=/path/to/JUCE` to use a local copy.

On Linux (tests and screenshots, needs ffmpeg):

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DVISOR_SHOTS=ON
cmake --build build --target host_test host_test_keys shot
./build/host_test_artefacts/Release/host_test
./build/shot_artefacts/Release/shot --preset 0 --mode chords shot.png
```

Fonts: Archivo, SIL Open Font License (`Assets/OFL.txt`).

# ACIDsquared + HEARTBREAK (v6)

Two Audio Unit / VST3 / standalone plugins built from one code base, with the same look.

* **ACIDsquared** is the acid synth: 3 oscillators **plus a sampler** (a built-in sound or your own file, in the same row of controls),
  FM and unison, two filters with 30 types each, drawable envelopes, 2 LFOs, 5 distortions, a tempo-synced delay, a 4-slot effects rack
  (now with **EROSION**), a 16-step sequencer with generator, 128 factory presets with named macros, scenes A/B and MORPH, a mapping matrix.
* **HEARTBREAK** is the drum machine: 8 pads, **280+ built-in sounds** (synthesised house, techno, UK garage and jungle kicks, snares, claps, hats,
  toms, congas, bongos, djembe, tabla, shakers, latin and house percussion, **metal, bells and experimental hits**), your own samples,
  a 16-step lane per pad with its own length, and everything the synth has that makes sense on drums: two bus filters (30 types), 2 LFOs,
  distortion, delay, the 4-slot effects rack, macros, the mapping matrix, scenes A/B + MORPH, randomise kit, **88 factory kits** with four named macros each.

Both: colour wheels (THEME), remembered, shared by the two plugins. The effects rack can be **reordered by dragging the grip** on the left of each slot.

## Install (GitHub, as before)

1. In your repository **delete the old `Source`, `tests` folders and the old `CMakeLists.txt`** (keep only ONE copy of the project in the repo).
2. Upload the contents of this folder (`Source`, `tests`, `CMakeLists.txt`, `README.md`, `.github`). Commit.
3. **Actions** tab: the build starts by itself (about 15-20 minutes, it now builds two plugins). Download the **AcidLab-macOS** artifact and unzip it (it is zipped twice). You get `ACIDsquared.component` and `HEARTBREAK.component` (plus VST3 and standalone apps).
4. In Terminal, with your own folder path instead of `<folder>`:

   ```bash
   xattr -cr <folder>/ACIDsquared.component <folder>/HEARTBREAK.component
   rm -rf ~/Library/Audio/Plug-Ins/Components/AcidSynth.component
   cp -R <folder>/ACIDsquared.component <folder>/HEARTBREAK.component ~/Library/Audio/Plug-Ins/Components/
   killall -9 AudioComponentRegistrar
   defaults read ~/Library/Audio/Plug-Ins/Components/ACIDsquared.component/Contents/Info CFBundleShortVersionString
   defaults read ~/Library/Audio/Plug-Ins/Components/HEARTBREAK.component/Contents/Info CFBundleShortVersionString
   ```
   Both should print `0.27.0`. In Logic: *AU Instruments > AcidLab > ACIDsquared* and *HEARTBREAK*. If they do not appear, use *Plug-in Manager > Reset & Rescan Selection*.

**Important:** these are new plugins (new names and IDs). Old projects that contain "AcidSynth" will not open them; the old plugin can stay installed or be removed.
If the build fails, open the failing step in the Actions log and paste me the lines containing `error:`.

## ACIDsquared: the sampler

It sits under the three oscillators. Pick a built-in sound from the menu (grouped by family) or `LOAD` your own file (or drop one on the page; WAV, AIFF, FLAC, MP3, M4A, up to 20 s).
The sample plays at pitch from the keyboard or the sequencer: `ROOT` is the note at which it plays unchanged, `SEMI` and `FINE` retune it, `START` moves where it begins,
`LOOP` keeps it going while a key is held. It goes through the same filters, envelopes, LFOs and effects as the oscillators, and pitch envelope and glide apply to it.

## HEARTBREAK: the pads

* Each pad: sound, `LVL`, `PIT`, `DEC`, `PAN`, `TONE`, `DRV` (drive), choke group, mute, and its own lane and lane length (5 against 7 against 16).
* Click a step: hit, then accent, then off. Right-click clears. Drag paints. Click a pad number to see its waveform at the top.
* MIDI keys C1-G1 play pads 1-8 live. `FREE RUN` plays without the host transport. `RATE` and `SWING` set the grid.
* The sound menu is grouped: KICK > HOUSE / TECHNO / UKG / JUNGLE, PERC > CONGA / BONGO / WORLD / LATIN / SHAKER / HOUSE, METAL > CLANG / BELL / EXPERIMENT.
* Presets (kits) bring their own sounds, lanes and four connected, named macros. Categories: HOUSE, TECHNO, UKG, JUNGLE, ELECTRO, BREAKS, DUB, HIPHOP, WORLD, PERC, METAL, WEIRD, ACID DRUMS.

## The doubled first beat (fixed in v6)

The sequencers used to re-read the host's playhead every block and treated any small backwards wobble as a new step, which could fire a step twice.
Both plugins now run their own continuous clock that only follows the host on Play, on a locate or loop, or when it drifts by more than about 4 ms, and the drum sequencer ignores tiny backwards moves.
`tests/test_drums.cpp` replays jittery host positions and checks that every hit lands once, on its step.

## Effects rack

Four slots in series (1 > 2 > 3 > 4): CHORUS, FLANGER, PHASER, TREMOLO, AUTOPAN, REVERB, BITCRUSH, COMPRESS, EQ, DJ FILTER, RINGMOD, FREQ SHIFT, WIDENER, STUTTER, TRANCE GATE, TAPE, DUB ECHO, PITCH, WAVESHAPE, LO-FI, TRANSIENT, COMB, PUMP, **EROSION**.
EROSION (after Ableton's): a very short delay modulated by band-passed noise or a sine, read without interpolation for digital grit. `AMOUNT`, `FREQ`, `WIDTH` (0 = sine, higher = broader noise).
Drag the grip left of a slot up or down to move the effect. (Macros and matrix links follow the slot position, not the effect.)

## Honest status

Tested offline (no JUCE needed): the DSP of both plugins, all 30 filters, all effects, all presets of both plugins (parse, level, macros named and connected), the sampler, the library (281 sounds: finite, level, distinct, kick pitches), 300 random kits, and the host-wobble regression.
The JUCE shell and the interface (`Source/*.cpp`, `Source/UI`) have never been compiled or looked at in a real host, and nobody has listened to the sound. Expect a round of build errors and "this looks or sounds off" notes.

## Layout

```
Source/DSP/SpecCommon.h, SynthSpec.h, HbSpec.h, ParamSpec.h   parameter tables (ParamSpec picks one: -DACID_HEARTBREAK=1 = HEARTBREAK)
Source/DSP/AcidEngine.h, AcidVoice.h        ACIDsquared engine and voice (with the sampler source)
Source/DSP/HbEngine.h, Drums.h              HEARTBREAK engine and the drum machine
Source/DSP/DrumLibrary.h                    the 281 synthesised sounds
Source/DSP/HostClock.h                      the steady clock behind both sequencers
Source/DSP/Fx.h, Filters.h, DspUtil.h       effects rack, 30 filters, helpers
Source/DSP/Presets.h + SynthPresetData.h / HbPresetData.h   the presets, as readable text lines
Source/DSP/Randomizer.h, HbRandomizer.h     randomisers
Source/UI, Source/Plugin*.{h,cpp}            interface and plugin shell (shared; #if ACID_HEARTBREAK switches the differences)
tests/                                       offline tests: test_engine (synth), test_drums (HEARTBREAK, build with -DACID_HEARTBREAK=1), test_filters, test_fx, render_demos
```

## Writing your own presets

`Source/DSP/SynthPresetData.h` / `HbPresetData.h`: one preset per line, `CATEGORY/NAME/PATTERN/id=value ...` (ids are in the spec tables; values are numbers or choice names; `_` is a space).
HEARTBREAK adds `padNsmp=SOUND_NAME` and `dN=x..X...` lanes. `mNname=NAME mN=TARGET:amount,...` names and connects a macro. The offline tests report any line they cannot read.


## What changed in 0.27.0: getting out again

- PLEASE LET ME OUT: the character tears itself out of the picture, leaves a hole and plays with the knobs, as before. KRAKEN is too big, so he reaches in with three arms. MEGALODON and OUROBOROS stay where they are.
- The critters are back, drawn like the rest. FLY, SHAKE and BG in the picker work again: SHAKE kicks the picture on hits, BG off holds the rays and the floor still.

## What changed in 0.26.0: the new look

- ACIDsquared is drawn anew: nine characters, each with its own colours, on all five pages. The top edge of every panel and the floor show the sound itself: the filter, the waves, the LFOs, the pattern, the distortion.
- A new character picker (THEME).
- The delays never read one sample past the end of their memory when the time glides.
- Getting out, the critters and their switches were left out of this one.

## What changed in 0.25.1: stability

- Closing the plugin window with a menu open no longer crashes the host.
- The sampler's sounds are built in the background, not on the audio thread (no dropout on the first sampler preset).
- Changing preset, undo, RANDOM SOUND and loading a project while playing switch in one step, with a few milliseconds of fade.
- LO-FI's hiss and crackle fade out after a few seconds with nothing playing, and the sound recovers by itself if anything ever goes non-finite.
- Knobs point where they are set, and values and hints are readable from the start in every theme.

## What changed in 0.25.0 (ACIDsquared only): a new 303 core

* **LP18 303 is now a diode ladder** with the saturation inside the feedback loop. The resonance keeps its height as CUTOFF opens and the peak stays on the knob. At low resonance it opens up like a plain lowpass. Saved sounds that use it will sound different.
* **New waves:** ACID SAW and ACID SQR (6 of each, gentle to extreme), at the end of the wave list.
* **Accents build:** consecutive accents charge up and open the filter further; the charge drains over a fraction of a second. ACCENT at 0 means no accent effect.
* **ANALOG** (OSC page, default 25%): oscillators run free, drift slightly, and every note differs a little. At 0 notes repeat as before. PERC presets use 0.
* **Cleaner top end:** the nonlinear filters and the SOFT / HARD / FOLD / TUBE distortions run at twice the sample rate, and SAW and SQR alias far less (they are also a little softer above 9 kHz). The synth now reports 45 samples of latency to the host.
* Fixed: the short filter decay of accented notes was being undone at the next audio block.
* **150 new presets replace the old 469.** Each one is written by hand (`tools/presets/*.txt`; `tools/calibrate.py` balances the loudness and builds the bank). Macros 1 and 2 are set up, 3 and 4 are free.
* **48 new patterns** of 1, 2 or 4 bars, with octave drops, slides into accents and accent runs. RANDOM writes phrases instead of rolling every step.
* **Playing:** VELO (how much velocity matters), pitch bend with a BEND range, mod wheel (opens the cutoff until you route it) and aftertouch.
* **Live matrix sources:** LFO 1, LFO 2, both envelopes, velocity, note, wheel, aftertouch and a random value per note can move any knob.
* `tools/build_on_mac.sh` builds and installs both plugins on your own Mac when GitHub's queue is stuck.

## What changed in 0.24.0: meaner gremlins

They use their special moves about twice as often now, and the big ones really get in your way: goo, tape, snow, paint and slime **block the mouse** over what they cover. Click it a few times (or drag over it) to scrub it off; it also goes away by itself after a few seconds.

* **SKRIM:** *Riot* (his helpers each wreck a part of the window), *Stage dive* (smashes a row of switches), *Spray lockdown* (paints over a group of controls).
* **STATIC:** *Connected* is longer and wilder and flips the page under you; *Signal jam* (snow over where you were working), *Channel flood* (5 tab flips, values shuffled), *TV off*, plus vertical hold and the test card.
* **MAW:** *Slime flood* (the lower half of the window fills with slime), *Goo bombs* (6 knobs stuck and scrambled), *Blob swarm* (little slimes sit on knobs and turn them; click one to squash it), *Eat*.
* **RAZOR:** *Heist* (steals a control: taped, changed, locked), *Photobomb* (keeps teleporting onto your cursor and poking what is under it), a bigger *blink barrage*.
* **AGENT:** *Lockdown* (tape over a whole area), *Audit* (DENIED on five switches), *Confiscate* (for 12 s whatever you touch gets taken), *Scan* with six targets.
* **LUNA:** *Biker gang* (five variants of her ride across and wreck sections), *Drive-by* (everything on one row is hit), *Donuts*, a stunt jump that lands on a group of switches.

## What changed in 0.23.0: more moves, a new CONNECTED look, per-drum drag

* **HEARTBREAK:** every pad row has two drag handles: **LOOP** drags that pad's pattern as an audio loop, **HIT** drags the single drum sound as a one-shot.
* **STATIC's CONNECTED** is now a circuit: a bus under the header, right-angle traces with data packets running to every control he takes over, corner brackets and CH tags on the controls, a slow scanline, and a CRT switch-on.
* **New moves**, each character has three:
  * SKRIM: spray-paint **graffiti**, a **mosh pit** with his helpers (collisions shove knobs), **crowd surfing** to a button.
  * STATIC: **channel surf** (snow, then another tab), **vertical hold** (the picture rolls), a **test card** that runs away from your mouse.
  * MAW: **eats a knob** and spits it out at a new value, leaves a **slime trail**, a **mega burp**.
  * RAZOR: **mime in an invisible box**, a **baguette duel** with a knob (the baguette loses), a **blink barrage** across your controls.
  * AGENT: **scans** the page with a laser and adjusts the targets, **stamps DENIED** on a switch, **radios HQ** (who says no).
  * LUNA: **donuts** around a knob (and the knob turns), a **ramp jump with a backflip** onto a switch, **flicks her cigarette** at a switch and lights another.

## What changed in 0.22.0: every character has its own thing

The little gremlin that breaks out of the glass now behaves like its character:

* **SKRIM** (punk) summons **two extra SKRIMs** that mess up your setup with him. They vanish after ~25 s.
* **STATIC** (TV) **merges with the logo**: the sign glitches, says CONNECTED, and lightning links to dozens of controls that he moves all at once for ~13 s (one undo step).
* **MAW** speaks nonsense, makes noises and **throws up green goo** on the knob he is about to twist (the splats drip and dry).
* **RAZOR** is French and **teleports** from place to place.
* **AGENT** takes everything very seriously: formal lines, straight right-angle legs, careful tidy values.
* **LUNA** **rides her motorbike** (curves, skids, wheelies) and **smokes a cigarette**.

Everyone has their own set of one-liners.

## What changed in 0.21.0 (HEARTBREAK only): audio stems
- **DRAG STEMS** (next to DRAG MIDI): drag it onto Logic's track area and every pad that has hits arrives as its own audio loop, one track each. A click saves them in a folder instead.
- **One pad only**: drag a pad's `>` button (a click still plays the pad).
- Each stem is that pad's lane run on its own through the whole bus (filters, distortion, delay, effects rack), 24-bit stereo WAV at the project sample rate and the tempo the host last told the plugin. The length is the time the lanes take to line up again (at least one bar, at most four) and the tail of the last hit wraps round, so it loops seamlessly. The stems add up to the full mix.

## What changed in 0.20.0 (ACIDsquared only): SHIFT
- New **SHIFT** bar under the pattern grid (SEQ page). Drag it right to push the whole pattern later, left to push it earlier (-15 to +15 steps, wrapping round inside the bar LENGTH). Double-click puts it back to 0. The grid moves with it, so what you see is what plays, the playing-step light follows, and the MIDI drag-out uses the shifted pattern. It is a normal parameter: it can be automated and is saved with the project. Loading a preset sets it back to 0.

## What changed in 0.19.0 (ACIDsquared only): the gremlin
- The ASSISTANT button is now **PLEASE LET ME OUT** / **YOU LIL' FUCKER** (in the character picker).
- The glass is back, redrawn in pixel art: chunky frame with bolts, a sheen that sweeps over it, blocky cracks, a "POW!", "WHAM!", "BAM!" at every punch (the pane shakes), a neon hit flash and square pixel shards. It grows back in blocks when he goes home.
- He is solid now (he was drawn 22% see-through).
- He is a gremlin: he sprints, stops, zigzags and leaps instead of walking in straight lines, yanks knobs to the far ends (past the target and back), stomps on buttons (sometimes twice), changes pages, runs to your cursor and dances on it, and talks in pixel speech bubbles. When you let go of a control he goes to it and messes it up, and he does the same if you hover over one for a while. Pitch, volume, chord, sequencer, generator and randomiser stay off-limits.
- **Pick him up** with the mouse (he kicks and complains) and drop him anywhere: he lands and carries on. Drop him in his room (it lights up) and he goes home, puts every knob back and the glass grows again.
- Knob bubbles and menus open inside the plugin window (crash hardening, 0.18.1).

## What changed in 0.18.0 (ACIDsquared only): ASSISTANT mode

- New switch in the character picker (THEME): `ASSISTANT: ON`. The character of the chosen theme punches through the glass of its stage, climbs out and walks about the synth. It turns knobs, stomps on buttons and sliders, switches pages and dances to the notes. It is not available for the three titans.
- It moves the real parameters, with host gestures, so the knobs, the sound and Logic follow. It stays out of your way: if you grab a control it stops and steps aside.
- It never touches anything that changes the pitch (octave, semitone, fine, tuning, pitch envelope, a matrix slot or macro routed into pitch, the pitch LFO), the output level, the chord switch, the sequencer or the generator.
- Switching it off (or closing the window) puts every knob it turned back, then it walks home and the glass grows back. A knob you or a preset changed in the meantime is left alone.

## What changed in 0.17.2 (ACIDsquared only)

- Cables always fade out smoothly. The old limit of 8 deleted the oldest cable instantly, and a brightness floor made every fade end with a pop. Now nothing is cut off: when there is too much light, the oldest cables simply fade out faster, and the fade itself is a little longer.

## What changed in 0.17.1 (ACIDsquared only)

- **New cables, a new route for every note.** There are no fixed cables any more and nothing is drawn when nothing plays. Each note finds a fresh route from one edge of the window to the other, running horizontally or vertically with 90 degree turns through the gaps between the controls (also between the knobs), away from routes that are still glowing, and sometimes with a branch. The light is a smooth gradient, brightest at the front; harder notes are faster and fatter and leave a longer tail.

## What changed in 0.17.0 (ACIDsquared only)

- **The macros hit much harder.** Every macro amount in the factory presets is roughly doubled (the cutoff macro now sweeps the filter fully open), so turning a macro changes the sound drastically.
- **No more wide-open filters.** Every factory preset whose cutoff was set very high now starts lower (at most about 3 kHz), so the cutoff macro has room to open it. Loudness was re-balanced.
- **The ACID2 logo is a neon sign:** glowing tubes on a dark plate with a tube frame and bolts, an occasional flickering letter, and a glow that follows the sound.
- **ORI is now RAZOR, a cyberpunk tiger** (magenta mohawk, glowing visor, chrome jaw plate, neon-trimmed jacket), with a new room (server rack and a rainy neon skyline). The name BRASS is gone.
- **OUROBOROS is much bigger and about three times as long.** It follows a big lazy orbit round the window, so the long body never crosses itself (it often bites round towards its own tail). The body swims with a travelling wave, a pulse of light runs down the joints, it snaps its jaw now and then, and it shakes less with the sound.
- **Cables fill the top left too:** the logo no longer blocks them and they run between the macro knobs.

## What changed in 0.16.0 (ACIDsquared only)

- **Chord mode.** OSC page: the CHORDS switch lets you hold several keys and hear them all (up to 6 voices). It only works with the sequencer OFF; with the sequencer on the synth stays mono. It is a global setting and is not stored in presets.
- **~84 new presets:** 48 more STAB presets (house organ, hoover, brass, Detroit strings, dub chords, trance supersaw, keys, acid chords) and 36 progressive-house and trance BASS presets (rolling offbeats, uplifting supersaw, sidechained subs, gated pulses, plucks). Four new factory patterns go with them: TRANCE ROLL, PROG PULSE, UPLIFT, PROG BOUNCE.
- **More scales for the sequencer's generator:** MAJOR, DORIAN, LYDIAN, MIXOLYD, HARM MIN, MEL MIN, PHRYG DOM, HUNGARIAN, ARABIC, JAPANESE, WHOLE TONE, MAJ PENTA, LOCRIAN and DIMINISHED (the old five keep their places).
- **CLEAR** (SEQ page, next to COPY TO ALL) empties the bar you are looking at: every step off, semitones at 0, no accent, slide or tie.
- **More cables, turning more often:** seven main cables instead of five (four across, three down) and more bends, spread out evenly but still random, routed through the gaps between the controls so they stay clear of the knobs and buttons, and every cable runs off the edge of the window at both ends. The light is a smooth gradient that is brightest at the front, without the leading dots.
- **Two new characters:** ORI became a tiger (now RAZOR, see 0.17.0), and SHADE became AGENT, a black-and-white cat special agent in a black suit and red tie, with shades, an earpiece and a pistol.
- **Every character has a room:** props at both ends of the stage (an amp, a stack of TVs, a fridge, meshing cogs and a pressure gauge, blinds and a filing cabinet, a moon and tyres, a porthole, seaweed, a rune circle...) that react to the sound.
- **Eyes light up with the audio:** every character's eyes glow brighter and flare on hits (the ones that already glowed get a bigger halo and a hotter core), the giants' eyes too.
- **The critters crawl:** the flying bugs are now crawling ones (a ladybug, an ant, a caterpillar and an eyeball on spider legs); the bat and the firefly keep flying.
- **A new character picker:** three rows of three, DARK, LIGHT and TITANS, all symmetrical, with room for the long names.

## What changed in 0.15.3 (ACIDsquared only)

- **OUROBOROS is now a metallic, robotic serpent**: a chain of steel armour plates with glowing red joints and rivets, blade fins down its back, a steel tail blade, and an angular head with heavy brows, a visor slit, metal fangs, a hinged jaw and a jointed antenna with a red lamp.
- **It no longer makes sharp turns or clips through itself.** It now swims at a steady speed on wide, smooth arcs (it can't turn tighter than its own body allows), and it is free to swim right out of the window and come back round. Up close it slows down so it can still turn in time.

## What changed in 0.15.2 (ACIDsquared only)

- **The cables are now circuit traces**, in the same hard-edged pixel style as the rest of the interface. They only run horizontally or vertically and bend through 90 degrees, in different thicknesses and lengths, and there are fewer of them (five long ones plus two short stubs that split off at a T-junction and end in a pad).
- **The light is a bolt of lit pixels.** It eases up to speed, surges and slows as it goes, leaves a trail of pixels that fade in steps, ends in a white-hot head, splits where there is a junction and flashes the pad at the end. A harder note is faster with a longer trail. The cables now update 30 times a second so the light flows.

## What changed in 0.15.1 (ACIDsquared only)

- **The tile background is gone, replaced by patch cables** for the six small characters. Eight chains of curvy, slightly messy cables run across the whole window (five left to right, three top to bottom), joined by plugs. Every note sends a pulse of light along a chain, always in the same direction, and when it reaches a plug it carries on into the next cable, so they look really connected. Which chain lights up follows a fixed pattern (the pitch does not matter); a harder note sends the light faster and sometimes two chains at once. The BG switch in the picker still turns it off.

## What changed in 0.15.0 (ACIDsquared only)

- **A tile background for the six small characters.** The window is a wall of tiles in random shapes (squares, circles, diamonds, triangles, crosses). Each note lights up tiles somewhere on the whole window: the note name picks the column (C at the left edge, B at the right) and the octave picks the row (low at the bottom, high at the top). Harder notes light a bigger, scattered cluster and the lights fade in steps.
- **Every giant has its own kind of blast**: KRAKEN sends spirals that turn as they grow, MEGALODON sends turning triangles, and the serpent keeps its circles (and beams of light).
- **SERPENT is now called OUROBOROS.**
- **The background can be switched off** (picker: BG: ON / BG: OFF) to save processor time. It switches off the tiles and the giants' note blasts; the giants themselves still swim.

## What changed in 0.14.1 (ACIDsquared only)

- **MEGALODON really swims now**: it crosses the whole window and leaves the screen, turns round out of sight and comes back the other way at a new height and distance, instead of mirroring in place.
- **The note background is spread over the whole window**: the note name picks the column (C at the left edge, B at the right) and the octave picks the row (low at the bottom, high at the top), so neighbouring notes land far apart.
- **Velocity sets how fast the blast travels**: soft notes make slow, lingering rings; hard notes make fast, far-reaching ones.

## What changed in 0.14.0 (ACIDsquared only)

- **Nine characters now.** TANGLE, MOLAR and CRATE are gone. The picker has SKRIM, STATIC, MAW, ORI, SHADE and LUNA in the first row and the three giants (KRAKEN, MEGALODON, SERPENT) in the second. Because the list changed, a theme saved by an older version may come back as a different character.
- **MEGALODON replaces CTHULHU**: a dark purple giant shark in profile with a pale belly, glowing green gills and back markings, a huge dorsal fin, a jaw full of triangular teeth and a narrow green blade eye. It patrols the window, turns round at each end and comes close and enormous like the others.
- **The giants themselves no longer move with the music** (KRAKEN and MEGALODON just swim; SERPENT keeps its reactions). The window shake is unchanged.
- **The background is audio-reactive.** Every note sends a dithered ripple and a beam of light across the window. The pitch decides where it starts (low notes bottom left, high notes top right), how big and fast it is (low is wide and slow, high is small and quick) and its colour (accent for low, neon for high); how hard the note was played decides how bright and thick it is. A glow rises from the floor with the level, and a loud drum hit with no note sends a ripple too.
- Under the hood: the engine now reports the last note, its velocity and a trigger counter for the interface.

## What changed in 0.13.0 (ACIDsquared only)

- **KRAKEN and CTHULHU are redrawn from scratch**, evil instead of goofy. KRAKEN is now blue and gold: a hooded, arrow-finned mantle with glowing gold markings, a hard-browed face with burning slit eyes and a toothed beak, ten hooked arms and two huge clubbed tentacles. CTHULHU rises with torn bat wings, a clawed body gripping the bottom of the window, a horned brow, burning green slit eyes and a thick beard of tentacles.
- **SERPENT is now green and red** (it keeps the movement you liked).
- **They come at you.** All three also move in depth now: they drift far away, mostly stay at a medium size and every so often lunge close until they are enormous and fill the window. The sound pushes them a little closer.
- **Sharper eyes.** All the giants have narrow, angular, glowing blade eyes with a swept-back spike, a white-hot core and a dark socket under a heavy brow (KRAKEN also has a second, smaller pair below, like a spider).
- **Arcade pixels.** The giants are drawn on a coarse 163 x 123 grid shown at 6x (big chunky pixels), shaded with checkerboard dithering instead of smooth blends, outlined in thick dark pixels, with faint scanlines.
- **Calmer with the music.** KRAKEN's markings light up with the level and its arms snap on each hit; CTHULHU's wings flare, its claws close and its tentacles whip on a hit, and it only trembles with the level.

## What changed in 0.12.0 (ACIDsquared only)

- **Three giants** with warm, saturated colours, and they use the whole window: **KRAKEN** (a squid with eight arms and two huge feeding tentacles that drifts about), **CTHULHU** (rises from the bottom edge with its wings spread and a beard of tentacles) and **SERPENT** (an original sea serpent that snakes right across the window with a glowing lure). They are drawn in pixels behind the controls, in tones of the theme's body colour, with glowing neon eyes; they thrash with the level of the sound and flare when a note hits. Each also has a small icon in the picker and on the stage strip. The picker now shows twelve characters.
- **New electric knobs.** The lightning now comes out of the *lit* part of the knob's ring: the more the knob is opened, the more charge it lets out. It only crackles while you move the knob (faster = wilder), settles to a calm fizz while you hold it still, and fades away a moment after you let go.
- Every character has a critter again; the three giants borrow existing ones.

## What changed in 0.11.0 (ACIDsquared only)

- **Nine characters.** NIMBUS, SPROUT and DIAL are gone. LUNA is now a cool biker bunny (goggles pushed up, bandana, leather jacket) who sometimes hops on her chopper and rides across the stage, with exhaust puffs and turning wheels.
- **A different critter for every character**, not only the fly: SKRIM a bat, STATIC a firefly with a glowing tail, TANGLE a salamander, MAW the winged eyeball, MOLAR a beetle, CRATE a parrot, ORI a butterfly, SHADE a dragonfly, LUNA a bee. Your character's own animal shows up most of the time, but any of them can turn up. Two can be in the window at once; the second one takes a while to arrive, and a replacement comes a few seconds after you swat one. The crawlers (salamander, beetle) run along the window and turn to face where they are going. They run away a little slower than before.
- **Blood obeys what it lands on.** A critter swatted over a knob bleeds into the knob: the splat is clipped to the round cap, the blood spreads to the rim, runs round to the bottom and drips off. Over a button, a menu or a slider it runs down the face and drips off the bottom. Fireflies bleed neon.
- **Electric knobs.** Turning a knob makes it crackle: a neon ring and pixel lightning jump off the rim, and the faster you pull, the bigger it gets.
- **Retro pixel controls.** Knobs are an LED ring around a chunky pixel cap with a hard shadow, sliders have a dashed track and a blocky thumb, buttons are notched keys that sink when pressed (lit keys fill with the accent colour), and the combo box and preset menu get pixel borders and stepped arrows. The page tabs (FILTER, MOD, FX, SEQ ...) are now real keys with an arrow, so it is clear where to press.

## What changed in 0.10.0 (ACIDsquared only)

- **Six light themes**, cute and cool instead of monstrous: NIMBUS (a sleepy cloud), ORI (a paper crane), SHADE (a cat in sunglasses), SPROUT (a seedling in a pot), DIAL (a retro radio) and LUNA (an astronaut bunny). They have a pastel body with dark ink; the displays stay dark so the scopes and curves keep their glow. Each has its own walk, idle gag and dance, and its own accent and neon colour.
- **The fly now lives its own life.** It flies about on its own, loops and perches, and when the pointer comes near it freezes for a beat, shows a "!" and bolts away, fast and zig-zagging. Click on it and you swat it: it dies and leaves a blood splatter that stays for a while and then fades. A new fly comes in from the edge a few seconds later.
- **The sound shakes the synth.** Every hit knocks the header buttons, macros, tabs and pages about by a pixel or two, each in its own direction, and the logo and the dotted corner get a bigger knock with a split-colour ghost. Whole pixels only, so everything stays sharp and clickable. SHAKE ON/OFF is in the picker.
- The picker shows the characters, dark ones on top and light ones below (0.11.0 trimmed the light ones to three).

## What changed in 0.9.0 (ACIDsquared only)

A new look: punk and zine-like instead of Teenage Engineering. HEARTBREAK keeps its own look and colour wheels.

- **Monster themes.** THEME (or a click on the stage) opens a picker with six original monsters: SKRIM, STATIC, TANGLE, MAW, MOLAR and CRATE. Each one sets the whole palette: a near-black body, paper-coloured text, one flat accent colour and one neon colour. The neon is only used for the monster's eyes, the playing step in the sequencer, the stage corners and the glow round the chosen theme.
- **The stage** sits in the macro strip. The monster walks around it in its own way, plays its own idle gag when it stands still (a blink, a glance, a channel flip, a yawn, chattering teeth, a peek), and reacts to the sound: every note you play and every jump in the output level is a hit, and the level meter behind it follows the output.
- **The flyer:** a small winged eyeball that flies after the mouse pointer inside the plugin window. It never takes a click. Switch it off in the picker (FLYER: ON/OFF).
- The ACID-squared logo is drawn in pixel letters. Corners are square everywhere.
- The macro hint line is gone: macros 1 and 2 are set up by presets, macros 3 and 4 are always free, double-click a macro name to rename it.

## What changed in 0.8.0

- **New ACIDsquared presets: 385 sounds** in 11 categories (ACID, BASS, LEAD, PAD, AMBIENT, PLUCK, KEYS, STAB, SEQ, PERC, FX), rebuilt around the wavetable library and the 16-slot matrix. Every sound moves: LFOs on the cutoff or the wave warp, filter envelopes, slow envelopes, detuned unison, modulated effects, and evolving sequences in the SEQ and AMBIENT sets. Distortion is much gentler (the factory sounds use a small fraction of the old drive; the default drive is lower too). Loudness is balanced across the bank. (Replaced in 0.25.0.)
- **Four macros again**: presets set up macros 1 and 2 (macro 1 is the CUTOFF in the factory presets, but that is only a preset choice) and leave macros 3 and 4 free, so you can connect your own without touching the preset's.
- **Wave arrows**: each oscillator has `<` `>` buttons to step through the whole wave list and a RND button for a random wave.

## What changed in 0.7.0

- **Wavetable library.** Each oscillator now offers 882 waves instead of 4: the classic SINE / TRI / SAW / SQR, then 878 more in 56 families (pulses and morphs, resonant "acid" saws, organs and additive spectra, vowels and brass, FM, hard sync, wavefolders, phase distortion, ring mods, bells, random spectra, plucks ...). The WAVE menu is grouped into submenus. Every wave is band-limited per octave, so high notes do not alias. On a library wave the **PW/WARP** knob bends the phase of the cycle (50% = untouched); it can be modulated in the matrix like any knob. The list is generated by `tools/gen_wavenames.py`; `tests/test_wavetables.cpp` checks it.
- **Drag the pattern into Logic.** The SEQ page (and the HEARTBREAK drum page) has a **DRAG MIDI** button: drag it onto a software-instrument track in Logic to drop the pattern as a MIDI region, or click it to save the `.mid` file. ACIDsquared exports root note 36 (C1 in Logic's numbering of this plugin) with accents, slides and ties as legato; HEARTBREAK exports pad 1..8 on notes 36..43 with each step's velocity.
- **Softer low filter.** Low-pass filters now round off the top end when the cutoff is low (a smooth roll-off that follows the cutoff and opens with it), and the resonance feedback and level are eased at low cutoffs, so low, resonant settings no longer sound harsh.
- **Modulation matrix doubled** to 16 slots; **two macros** (macro 1 is the CUTOFF in every preset, macro 2 is free to use); the A/B scenes and the morph control are gone; **the two plugins keep separate themes**.

## What changed in 0.6.0

- **HEARTBREAK**: no reverb unless you bring it in (every kit starts with the reverb mix at 0; the ROOM macro still opens it). Drum steps are velocity bars: click or drag a step to set its height, right-click clears, Cmd-click flips a step on or off. Soft hits are quieter and duller. Kicks show their key (for example `HOUSE ROUND (G0)`), and the pad header follows the pitch knob. New retro look: paper grain, hairline frame, scanline displays, neon accent (pick the colour in THEME).
- **ACIDsquared**: BARS (1, 2, 4 or 8) on the SEQ page, with bar tabs. RANDOM makes the same pattern in every bar; pick a bar and change a step in that bar only. COPY TO ALL copies the bar you are looking at into the others.
- **Both**: UNDO and REDO in the header (also Cmd+Z and Cmd+Shift+Z when the host passes the keys on). One knob drag, one random sound, one preset load, or one pattern edit is one step.
- Sessions saved with 0.5.0 still open: old patterns load as one bar repeated, and old drum steps become normal hits and accents.

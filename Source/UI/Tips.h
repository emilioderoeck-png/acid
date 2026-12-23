#pragma once
// Hover help: one plain line for every control, saying what it does to the sound.
#include <juce_core/juce_core.h>

namespace Tips
{
#if ! ACID_HEARTBREAK
    inline juce::String forParam (int i)
    {
        if (i >= O1_WAVE && i <= O3_PW)
        {
            static const char* const osc[] = {
                "The raw shape this oscillator plays. Sets its basic tone.",
                "How loud this oscillator is. At zero it is silent.",
                "Moves this oscillator up or down in octaves.",
                "Moves this oscillator in semitones. Try 7 for a fifth.",
                "Detunes this oscillator slightly. Small amounts make it beat.",
                "Reshapes the wave: pulse width, or a warp of the table." };
            return osc[(i - O1_WAVE) % (O2_WAVE - O1_WAVE)];
        }
        if (i >= FX1_TYPE && i <= FX4_P3)
        {
            const int j = (i - FX1_TYPE) % kFxStride;
            return j == 0 ? "Effect in this slot. Chorus, reverb, bitcrush, pump and more."
                 : j == 1 ? "How much of this effect you hear against the dry sound."
                          : "A setting of the effect in this slot. Named above.";
        }
        if (i >= MX1_SRC && i <= MX16_AMT)
        {
            const int j = (i - MX1_SRC) % 3;
            return j == 0 ? "What moves: a macro, any knob, or a live source."
                 : j == 1 ? "The knob that gets moved."
                          : "How far the target moves. Left of centre moves it backwards.";
        }
        switch (i)
        {
            case SMP_SND:       return "Which sample plays beside the oscillators.";
            case SMP_LEVEL:     return "How loud the sampler is.";
            case SMP_ROOT:      return "The key at which the sample plays at its own pitch.";
            case SMP_SEMI:      return "Moves the sample in semitones.";
            case SMP_FINE:      return "Fine tuning of the sample.";
            case SMP_START:     return "Where in the sample each note begins.";
            case SMP_LOOP:      return "Repeats the sample for as long as the note is held.";
            case NOISE:         return "Adds hiss to the mix before the filter.";
            case FM21:          return "Oscillator 2 shakes the pitch of 1. Metallic, harsh.";
            case FM32:          return "Oscillator 3 shakes the pitch of 2. Adds more grime.";
            case FM_ENV:        return "Makes the FM follow the filter envelope, biting then easing.";
            case UNISON:        return "Stacks copies of each oscillator for a thicker sound.";
            case UNI_DETUNE:    return "How far apart in pitch the unison copies are.";
            case UNI_SPREAD:    return "Spreads the unison copies across left and right.";
            case TUNING:        return "Tunes the whole synth up or down.";
            case GLIDE:         return "Time the pitch takes to slide between notes.";
            case VOLUME:        return "Output level of the whole synth.";
            case PENV_AMT:      return "Pitch jumps at the start of each note by this much.";
            case PENV_TIME:     return "How long the pitch jump takes to settle.";
            case ANALOG:        return "Drift and small differences from note to note.";
            case VELO:          return "How much playing harder raises level and filter bite.";
            case F_TYPE:        return "Kind of filter. LP18 303 is the acid one.";
            case CUTOFF:        return "Opens or closes the filter. Left is dark, right is bright.";
            case RESO:          return "Sharpens the filter at the cutoff. High values squelch and scream.";
            case ENV_AMT:       return "How far each note kicks the cutoff open.";
            case KEY_TRACK:     return "Higher notes open the filter more.";
            case ACCENT:        return "How much harder accented steps hit.";
            case F2_TYPE:       return "Kind of second filter. Comb and vowel: cutoff is their pitch.";
            case F2_CUTOFF:     return "Second filter's frequency, or the pitch of its effect.";
            case F2_RESO:       return "Sharpness of the second filter.";
            case F2_ENV:        return "How far each note kicks the second filter open.";
            case F2_MIX:        return "How much of the second filter you hear. Zero bypasses it.";
            case F2_ROUTE:      return "Serial: filter 2 eats filter 1. Parallel: both eat the oscillators.";
            case FE_A:          return "Time the filter takes to open at the start of a note.";
            case FE_D:          return "Time the filter takes to close again. Short is snappy.";
            case FE_S:          return "Where the filter rests while a note is held.";
            case FE_R:          return "Time the filter takes to close after the note ends.";
            case AE_A:          return "Time a note takes to reach full volume.";
            case AE_D:          return "Time the volume takes to fall to its held level.";
            case AE_S:          return "Volume while a note is held.";
            case AE_R:          return "Time a note takes to die away after release.";
            case L1_SHAPE: case L2_SHAPE:   return "Shape of the slow movement this LFO makes.";
            case L1_RATE:  case L2_RATE:    return "Speed of the LFO.";
            case L1_SYNC:  case L2_SYNC:    return "Locks the LFO speed to the song tempo.";
            case L1_DIV:   case L2_DIV:     return "Length of one LFO cycle in beats, when synced.";
            case L1_DEPTH: case L2_DEPTH:   return "How strongly the LFO moves its target.";
            case L1_DEST:  case L2_DEST:    return "What the LFO moves.";
            case D_TYPE:        return "Kind of distortion.";
            case D_DRIVE:       return "How hard the distortion is pushed. LFO and accents add to it.";
            case D_MIX:         return "Distorted against clean sound.";
            case DLY_MIX:       return "How loud the echoes are.";
            case DLY_TIME:      return "Time between echoes, locked to the song tempo.";
            case DLY_FB:        return "How many times the echo repeats.";
            case DLY_TONE:      return "Darkens or brightens the echoes.";
            case SEQ_ON:        return "Runs the sequencer. The key you hold sets the root note.";
            case SEQ_LATCH:     return "Keeps the pattern playing after you let go.";
            case SEQ_RETRIG:    return "Restarts the pattern from step one on each new key.";
            case SEQ_LENGTH:    return "Steps per bar.";
            case SEQ_BARS:      return "Pattern length in bars. Pick a bar below to edit it.";
            case SEQ_RATE:      return "How long one step lasts.";
            case SEQ_SWING:     return "Delays every other step for a looser groove.";
            case SEQ_GATE:      return "How long each note is held within its step.";
            case SEQ_EVOLVE:    return "The pattern mutates itself a little every cycle.";
            case SEQ_SHIFT:     return "Pushes notes later (right) or earlier (left). Double-click for zero.";
            case GEN_MODE:      return "How the generator writes a pattern.";
            case GEN_HITS:      return "Number of notes the generator spreads over the bar.";
            case GEN_ROT:       return "Turns the generated rhythm round by steps.";
            case GEN_DENSITY:   return "How full the generated pattern is.";
            case GEN_ACCENT:    return "How many generated notes are accented.";
            case GEN_SLIDE:     return "How many generated notes slide into the next.";
            case GEN_LOCKS:     return "How many steps get their own cutoff offset.";
            case GEN_SCALE:     return "Notes the generator may use.";
            case GEN_RANGE:     return "How many octaves the generator may cover.";
            case RAND_AMT:      return "How far Random Sound strays from the current sound.";
            case MACRO1: case MACRO2: case MACRO3: case MACRO4:
                                return "One knob for several sounds. Double-click its name to rename.";
            case POLY:          return "Plays chords: hold several keys with the sequencer off.";
            case BEND:          return "Range of your pitch wheel, in semitones.";
            default:            return {};
        }
    }
#else
    inline juce::String forParam (int) { return {}; }
#endif
}

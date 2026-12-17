#pragma once
#include <array>
#include <juce_audio_utils/juce_audio_utils.h>

// ACIDsquared's themes are monsters. Each one is a near-black background tinted towards its accent, a flat punk
// accent colour used for knobs, sliders and the level meter, and a neon colour that is used sparingly: the creature's
// eyes, the sequencer's playing step, the stage corners and the glow round the chosen theme.
namespace Monsters
{
    struct Theme
    {
        const char* name;
        juce::uint32 accent, neon, bg;
    };

    inline constexpr int kCount = 6;

    inline const std::array<Theme, kCount> kThemes { {
        { "SKRIM",  0xffff2d7a, 0xff00ffd5, 0xff100b0e },
        { "STATIC", 0xff25e0ff, 0xffff2bd6, 0xff090e10 },
        { "TANGLE", 0xffffd400, 0xff39ff14, 0xff110f08 },
        { "MAW",    0xffb6ff2e, 0xffff1744, 0xff0b100a },
        { "MOLAR",  0xffa96bff, 0xffffe600, 0xff0d0a12 },
        { "CRATE",  0xffff7a1a, 0xff00e1ff, 0xff110c08 } } };
}

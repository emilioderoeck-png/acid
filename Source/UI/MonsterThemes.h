#pragma once
#include <array>
#include <juce_audio_utils/juce_audio_utils.h>

// ACIDsquared's themes are little characters. Each one is a body colour, an ink colour for text, a flat accent colour
// used for knobs, sliders and the level meter, and a neon colour that is used sparingly: the creature's eyes, the
// sequencer's playing step, the stage corners and the glow round the chosen theme.
//   DARK themes (the monsters): a near-black body with paper-coloured ink.
//   LIGHT themes (the cool ones): a pastel body with dark ink; the display panels stay dark.
//   GIANTS: warm, saturated bodies; a huge creature swims about behind the whole window.
namespace Monsters
{
    struct Theme
    {
        const char* name;
        juce::uint32 accent, neon, bg, ink;
        bool light;
    };

    inline constexpr int kCount = 12;
    inline constexpr int kFirstGiant = 9;                    // KRAKEN, CTHULHU and SERPENT fill the whole window
    inline constexpr int kFirstLight = 6;
    inline constexpr juce::uint32 kDarkInk = 0xffe9e4d8;

    inline const std::array<Theme, kCount> kThemes { {
        // dark: the monsters
        { "SKRIM",  0xffff2d7a, 0xff00ffd5, 0xff100b0e, kDarkInk, false },
        { "STATIC", 0xff25e0ff, 0xffff2bd6, 0xff090e10, kDarkInk, false },
        { "TANGLE", 0xffffd400, 0xff39ff14, 0xff110f08, kDarkInk, false },
        { "MAW",    0xffb6ff2e, 0xffff1744, 0xff0b100a, kDarkInk, false },
        { "MOLAR",  0xffa96bff, 0xffffe600, 0xff0d0a12, kDarkInk, false },
        { "CRATE",  0xffff7a1a, 0xff00e1ff, 0xff110c08, kDarkInk, false },
        // light: cute and cool
        { "ORI",    0xffe63b2e, 0xff00b3a4, 0xfff6ecdc, 0xff2a1d1d, true },
        { "SHADE",  0xff7a3cff, 0xffff2e93, 0xfff9e1ea, 0xff2b1b36, true },
        { "LUNA",   0xff5b4bff, 0xff00d1ff, 0xffe9e2ff, 0xff241a4a, true },
        // giants: warm and saturated, they swim about behind the whole window
        { "KRAKEN",  0xffffb81c, 0xffffdc5a, 0xff123fb0, 0xfffff2d0, false },
        { "CTHULHU", 0xffff9a1f, 0xff7dff3a, 0xff9e1456, 0xffffe9f2, false },
        { "SERPENT", 0xffff3d2e, 0xffff3030, 0xff0c6b2e, 0xfff4ffe8, false } } };
}

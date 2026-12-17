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

    inline constexpr int kCount = 9;
    inline constexpr int kFirstGiant = 6;                    // KRAKEN, MEGALODON and OUROBOROS fill the whole window
    inline constexpr juce::uint32 kDarkInk = 0xffe9e4d8;

    inline const std::array<Theme, kCount> kThemes { {
        // dark: the monsters
        { "SKRIM",  0xffff2d7a, 0xff00ffd5, 0xff100b0e, kDarkInk, false },
        { "STATIC", 0xff25e0ff, 0xffff2bd6, 0xff090e10, kDarkInk, false },
        { "MAW",    0xffb6ff2e, 0xffff1744, 0xff0b100a, kDarkInk, false },
        // light: cute and cool
        { "BRASS",  0xffd9791c, 0xff00b3a4, 0xfff3e6cc, 0xff2d1e12, true },
        { "AGENT",  0xff2b2b33, 0xffff2e43, 0xffeceef0, 0xff15151b, true },
        { "LUNA",   0xff5b4bff, 0xff00d1ff, 0xffe9e2ff, 0xff241a4a, true },
        // giants: saturated, they swim about behind the whole window
        { "KRAKEN",    0xffffb81c, 0xffffdc5a, 0xff123fb0, 0xfffff2d0, false },
        { "MEGALODON", 0xff39ff7a, 0xff6bff4a, 0xff2a0f4d, 0xfff0e6ff, false },
        { "OUROBOROS", 0xffff3d2e, 0xffff3030, 0xff0c6b2e, 0xfff4ffe8, false } } };
}

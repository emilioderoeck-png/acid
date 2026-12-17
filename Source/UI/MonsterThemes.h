#pragma once
#include <array>
#include <juce_audio_utils/juce_audio_utils.h>

// ACIDsquared's themes are little characters. Each one is a body colour, an ink colour for text, a flat accent colour
// used for knobs, sliders and the level meter, and a neon colour that is used sparingly: the creature's eyes, the
// sequencer's playing step, the stage corners and the glow round the chosen theme.
//   DARK themes (the monsters): a near-black body with paper-coloured ink.
//   LIGHT themes (the cute and cool ones): a pastel body with dark ink; the display panels stay dark.
namespace Monsters
{
    struct Theme
    {
        const char* name;
        juce::uint32 accent, neon, bg, ink;
        bool light;
    };

    inline constexpr int kCount = 12;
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
        { "NIMBUS", 0xffff5c93, 0xff2b7bff, 0xffdcecfb, 0xff1b2547, true },
        { "ORI",    0xffe63b2e, 0xff00b3a4, 0xfff6ecdc, 0xff2a1d1d, true },
        { "SHADE",  0xff7a3cff, 0xffff2e93, 0xfff9e1ea, 0xff2b1b36, true },
        { "SPROUT", 0xff2fa84f, 0xffff4fa0, 0xffe2f3d8, 0xff1f3326, true },
        { "DIAL",   0xff1fb5a0, 0xffff3b6b, 0xfffbe9b8, 0xff2b2417, true },
        { "LUNA",   0xff5b4bff, 0xff00d1ff, 0xffe9e2ff, 0xff241a4a, true } } };
}

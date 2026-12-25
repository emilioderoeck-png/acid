// The wordmark, "latitude": five letters of five parallel lines that fill with heat as the voice sings.
// Letters run bass to treble from left to right; each fills from the inside of its stroke to the outside.
//
// Line data are centre lines in logo units, stroked kLineWidth wide with butt ends and mitred joins and
// clipped to clipTop <= y <= clipBottom. Angles are in degrees, y points down, 0 = +x, positive towards +y.
// A segment continues from the previous point; an Arc starts exactly there.
// canvas = kOrigin + (logo units + letter shift) * kScale, on the 1200 x 760 canvas.
#pragma once
#include "Theme.h"
#include "Controls.h"

namespace visor
{
namespace latitude
{
inline constexpr float kLineWidth = 5.2f;
inline constexpr float kScale = 1.026f;
inline constexpr float kOriginX = 40.0f, kOriginY = 24.052f;

enum class Op { Move, Line, Arc };
struct Seg  { Op op; float x, y, radius, a0, a1; };   // Move/Line: (x, y) = end point. Arc: (x, y) = centre
struct Sub  { float clipTop, clipBottom; const Seg* segs; int numSegs; };
struct Line { int ring; const Sub* subs; int numSubs; };
struct Letter { char name; const Line* lines; int numLines; };

inline constexpr Seg V0_0[] = { { Op::Move, 40.119f, -10.4f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 84.0f, 70.049f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 127.881f, -10.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub VSubs0[] = { { 0.0f, 1000.0f, V0_0, 3 } };
inline constexpr Seg V1_0[] = { { Op::Move, 29.411f, -10.4f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 84.0f, 89.68f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 138.589f, -10.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub VSubs1[] = { { 0.0f, 1000.0f, V1_0, 3 } };
inline constexpr Seg V2_0[] = { { Op::Move, 18.704f, -10.4f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 84.0f, 109.31f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 149.296f, -10.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub VSubs2[] = { { 0.0f, 1000.0f, V2_0, 3 } };
inline constexpr Seg V3_0[] = { { Op::Move, 7.996f, -10.4f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 84.0f, 128.94f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 160.004f, -10.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub VSubs3[] = { { 0.0f, 1000.0f, V3_0, 3 } };
inline constexpr Seg V4_0[] = { { Op::Move, -2.711f, -10.4f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 84.0f, 148.57f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 170.711f, -10.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub VSubs4[] = { { 0.0f, 1000.0f, V4_0, 3 } };
inline constexpr Line VLines[] = { { 2, VSubs0, 1 }, { 1, VSubs1, 1 }, { 0, VSubs2, 1 }, { 1, VSubs3, 1 }, { 2, VSubs4, 1 } };

inline constexpr Seg I0_0[] = { { Op::Move, 181.0f, 0.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 181.0f, 150.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub ISubs0[] = { { -1000.0f, 1000.0f, I0_0, 2 } };
inline constexpr Seg I1_0[] = { { Op::Move, 190.4f, 0.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 190.4f, 150.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub ISubs1[] = { { -1000.0f, 1000.0f, I1_0, 2 } };
inline constexpr Seg I2_0[] = { { Op::Move, 199.8f, 0.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 199.8f, 150.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub ISubs2[] = { { -1000.0f, 1000.0f, I2_0, 2 } };
inline constexpr Seg I3_0[] = { { Op::Move, 209.2f, 0.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 209.2f, 150.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub ISubs3[] = { { -1000.0f, 1000.0f, I3_0, 2 } };
inline constexpr Seg I4_0[] = { { Op::Move, 218.6f, 0.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 218.6f, 150.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub ISubs4[] = { { -1000.0f, 1000.0f, I4_0, 2 } };
inline constexpr Line ILines[] = { { 2, ISubs0, 1 }, { 1, ISubs1, 1 }, { 0, ISubs2, 1 }, { 1, ISubs3, 1 }, { 2, ISubs4, 1 } };

inline constexpr Seg S0_0[] = { { Op::Move, 372.241f, 41.403f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 365.955f, 45.97f, 7.77f, -36.0f, -90.0f },
    { Op::Line, 295.93f, 38.2f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 295.93f, 45.97f, 7.77f, -90.0f, -270.0f },
    { Op::Line, 367.455f, 53.74f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 367.455f, 101.57f, 47.83f, -90.0f, 90.0f },
    { Op::Line, 294.43f, 149.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 294.43f, 101.57f, 47.83f, 90.0f, 144.0f } };
inline constexpr Sub SSubs0[] = { { -1000.0f, 1000.0f, S0_0, 8 } };
inline constexpr Seg S1_0[] = { { Op::Move, 379.846f, 35.878f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 365.955f, 45.97f, 17.17f, -36.0f, -90.0f },
    { Op::Line, 295.93f, 28.8f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 295.93f, 45.97f, 17.17f, -90.0f, -270.0f },
    { Op::Line, 367.455f, 63.14f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 367.455f, 101.57f, 38.43f, -90.0f, 90.0f },
    { Op::Line, 294.43f, 140.0f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 294.43f, 101.57f, 38.43f, 90.0f, 144.0f } };
inline constexpr Sub SSubs1[] = { { -1000.0f, 1000.0f, S1_0, 8 } };
inline constexpr Seg S2_0[] = { { Op::Move, 387.45f, 30.353f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 365.955f, 45.97f, 26.57f, -36.0f, -90.0f },
    { Op::Line, 295.93f, 19.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 295.93f, 45.97f, 26.57f, -90.0f, -270.0f },
    { Op::Line, 367.455f, 72.54f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 367.455f, 101.57f, 29.03f, -90.0f, 90.0f },
    { Op::Line, 294.43f, 130.6f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 294.43f, 101.57f, 29.03f, 90.0f, 144.0f } };
inline constexpr Sub SSubs2[] = { { -1000.0f, 1000.0f, S2_0, 8 } };
inline constexpr Seg S3_0[] = { { Op::Move, 395.055f, 24.827f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 365.955f, 45.97f, 35.97f, -36.0f, -90.0f },
    { Op::Line, 295.93f, 10.0f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 295.93f, 45.97f, 35.97f, -90.0f, -270.0f },
    { Op::Line, 367.455f, 81.94f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 367.455f, 101.57f, 19.63f, -90.0f, 90.0f },
    { Op::Line, 294.43f, 121.2f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 294.43f, 101.57f, 19.63f, 90.0f, 144.0f } };
inline constexpr Sub SSubs3[] = { { -1000.0f, 1000.0f, S3_0, 8 } };
inline constexpr Seg S4_0[] = { { Op::Move, 402.66f, 19.302f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 365.955f, 45.97f, 45.37f, -36.0f, -90.0f },
    { Op::Line, 295.93f, 0.6f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 295.93f, 45.97f, 45.37f, -90.0f, -270.0f },
    { Op::Line, 367.455f, 91.34f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 367.455f, 101.57f, 10.23f, -90.0f, 90.0f },
    { Op::Line, 294.43f, 111.8f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 294.43f, 101.57f, 10.23f, 90.0f, 144.0f } };
inline constexpr Sub SSubs4[] = { { -1000.0f, 1000.0f, S4_0, 8 } };
inline constexpr Line SLines[] = { { 2, SSubs0, 1 }, { 1, SSubs1, 1 }, { 0, SSubs2, 1 }, { 1, SSubs3, 1 }, { 2, SSubs4, 1 } };

inline constexpr Seg O0_0[] = { { Op::Move, 514.485f, 38.2f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 514.485f, 75.0f, 36.8f, -90.0f, 270.0f } };
inline constexpr Sub OSubs0[] = { { -1000.0f, 1000.0f, O0_0, 2 } };
inline constexpr Seg O1_0[] = { { Op::Move, 514.485f, 28.8f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 514.485f, 75.0f, 46.2f, -90.0f, 270.0f } };
inline constexpr Sub OSubs1[] = { { -1000.0f, 1000.0f, O1_0, 2 } };
inline constexpr Seg O2_0[] = { { Op::Move, 514.485f, 19.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 514.485f, 75.0f, 55.6f, -90.0f, 270.0f } };
inline constexpr Sub OSubs2[] = { { -1000.0f, 1000.0f, O2_0, 2 } };
inline constexpr Seg O3_0[] = { { Op::Move, 514.485f, 10.0f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 514.485f, 75.0f, 65.0f, -90.0f, 270.0f } };
inline constexpr Sub OSubs3[] = { { -1000.0f, 1000.0f, O3_0, 2 } };
inline constexpr Seg O4_0[] = { { Op::Move, 514.485f, 0.6f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 514.485f, 75.0f, 74.4f, -90.0f, 270.0f } };
inline constexpr Sub OSubs4[] = { { -1000.0f, 1000.0f, O4_0, 2 } };
inline constexpr Line OLines[] = { { 2, OSubs0, 1 }, { 1, OSubs1, 1 }, { 0, OSubs2, 1 }, { 1, OSubs3, 1 }, { 2, OSubs4, 1 } };

inline constexpr Seg R0_0[] = { { Op::Move, 656.485f, 150.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 656.485f, 45.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 661.685f, 45.4f, 5.2f, 180.0f, 270.0f },
    { Op::Line, 756.31f, 40.2f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 756.31f, 51.0f, 10.8f, -90.0f, 90.0f },
    { Op::Line, 663.285f, 61.8f, 0.0f, 0.0f, 0.0f } };
inline constexpr Seg R0_1[] = { { Op::Move, 725.406f, 95.8f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 765.458f, 160.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub RSubs0[] = { { -1000.0f, 1000.0f, R0_0, 6 }, { 106.2f, 150.0f, R0_1, 2 } };
inline constexpr Seg R1_0[] = { { Op::Move, 647.085f, 150.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 647.085f, 45.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 661.685f, 45.4f, 14.6f, 180.0f, 270.0f },
    { Op::Line, 756.31f, 30.8f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 756.31f, 51.0f, 20.2f, -90.0f, 90.0f },
    { Op::Line, 663.285f, 71.2f, 0.0f, 0.0f, 0.0f } };
inline constexpr Seg R1_1[] = { { Op::Move, 736.466f, 95.8f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 776.518f, 160.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub RSubs1[] = { { -1000.0f, 1000.0f, R1_0, 6 }, { 106.2f, 150.0f, R1_1, 2 } };
inline constexpr Seg R2_0[] = { { Op::Move, 637.685f, 150.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 637.685f, 45.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 661.685f, 45.4f, 24.0f, 180.0f, 270.0f },
    { Op::Line, 756.31f, 21.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 756.31f, 51.0f, 29.6f, -90.0f, 90.0f },
    { Op::Line, 663.285f, 80.6f, 0.0f, 0.0f, 0.0f } };
inline constexpr Seg R2_1[] = { { Op::Move, 747.526f, 95.8f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 787.578f, 160.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub RSubs2[] = { { -1000.0f, 1000.0f, R2_0, 6 }, { 106.2f, 150.0f, R2_1, 2 } };
inline constexpr Seg R3_0[] = { { Op::Move, 628.285f, 150.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 628.285f, 45.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 661.685f, 45.4f, 33.4f, 180.0f, 270.0f },
    { Op::Line, 756.31f, 12.0f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 756.31f, 51.0f, 39.0f, -90.0f, 90.0f },
    { Op::Line, 663.285f, 90.0f, 0.0f, 0.0f, 0.0f } };
inline constexpr Seg R3_1[] = { { Op::Move, 758.586f, 95.8f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 798.638f, 160.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub RSubs3[] = { { -1000.0f, 1000.0f, R3_0, 6 }, { 106.2f, 150.0f, R3_1, 2 } };
inline constexpr Seg R4_0[] = { { Op::Move, 618.885f, 150.0f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 618.885f, 45.4f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 661.685f, 45.4f, 42.8f, 180.0f, 270.0f },
    { Op::Line, 756.31f, 2.6f, 0.0f, 0.0f, 0.0f },
    { Op::Arc, 756.31f, 51.0f, 48.4f, -90.0f, 90.0f },
    { Op::Line, 663.285f, 99.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Seg R4_1[] = { { Op::Move, 769.646f, 95.8f, 0.0f, 0.0f, 0.0f },
    { Op::Line, 809.698f, 160.4f, 0.0f, 0.0f, 0.0f } };
inline constexpr Sub RSubs4[] = { { -1000.0f, 1000.0f, R4_0, 6 }, { 106.2f, 150.0f, R4_1, 2 } };
inline constexpr Line RLines[] = { { 2, RSubs0, 2 }, { 1, RSubs1, 2 }, { 0, RSubs2, 2 }, { 1, RSubs3, 2 }, { 2, RSubs4, 2 } };

inline constexpr Letter kLetters[] = { { 'V', VLines, 5 }, { 'I', ILines, 5 }, { 'S', SLines, 5 }, { 'O', OLines, 5 }, { 'R', RLines, 5 } };
} // namespace latitude

class Logo : public juce::Component
{
public:
    static constexpr float feet = latitude::kOriginY + 150.f * latitude::kScale;   // lowest ink, canvas units

    Logo()
    {
        setInterceptsMouseClicks (false, false);
        setOpaque (true);
        setTitle ("VISOR");
        setBounds (32, 20, 828, 162);
        for (int i = 0; i < 5; ++i)
            for (int k = 0; k < 5; ++k)
                build (i, k);
    }

    void advance (const Live& live)
    {
        const float dt = (float) juce::jlimit (0.0, 0.1, live.time - lastTime);
        lastTime = live.time;
        bool changed = false;
        for (int i = 0; i < 5; ++i)
        {
            float level = 0.f;                                   // the strongest band in this letter's fifth
            for (int b = i * 32 / 5; b < (i + 1) * 32 / 5; ++b) level = juce::jmax (level, live.band[b]);
            // each letter is measured against its own recent peak, so quiet treble plays as much as loud bass
            peak[i] = juce::jmax (level, peak[i] * std::exp (-dt / 2.5f));
            level /= juce::jmax (0.45f, peak[i]);
            for (int k = 0; k < 5; ++k)
            {
                const bool on = level > 0.14f + 0.17f * (float) k;
                auto& v = lit[i][k];
                v = on ? juce::jmin (1.f, v + dt / 0.04f) : juce::jmax (0.f, v - dt / 0.3f);
                const int step = juce::roundToInt (v * 12.f);    // redraw only when a line's state changes
                changed = changed || step != shown[i][k];
                shown[i][k] = step;
            }
        }
        if (changed) repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::ground);
        for (int i = 0; i < 5; ++i)
        {
            const auto hot = heat (0.32f + 0.17f * (float) i);
            for (int k = 0; k < 5; ++k)
            {
                g.setColour (col::silver.interpolatedWith (hot, (float) shown[i][k] / 12.f));
                for (const auto& part : lines[i][k])
                {
                    juce::Graphics::ScopedSaveState state (g);
                    if (! part.clip.isEmpty()) g.reduceClipRegion (part.clip);
                    g.fillPath (part.shape);
                }
            }
        }
    }

private:
    struct Part { juce::Path shape, clip; };

    // optical spacing: round sides stand closer than straight ones
    static constexpr float shift[5] = { 0.f, 3.9f, -3.9f, -12.7f, -21.5f };

    void build (int i, int k)
    {
        const auto& line = latitude::kLetters[i].lines[k];
        const auto place = juce::AffineTransform::translation (shift[i], 0.f)
                               .scaled (latitude::kScale)
                               .translated (latitude::kOriginX - 32.f, latitude::kOriginY - 20.f);
        for (int s = 0; s < line.numSubs; ++s)
        {
            const auto& sub = line.subs[s];
            juce::Path centre;
            for (int n = 0; n < sub.numSegs; ++n)
            {
                const auto& q = sub.segs[n];
                if (q.op == latitude::Op::Move)      centre.startNewSubPath (q.x, q.y);
                else if (q.op == latitude::Op::Line) centre.lineTo (q.x, q.y);
                else                                 // JUCE measures arcs from 12 o'clock
                    centre.addCentredArc (q.x, q.y, q.radius, q.radius, 0.f,
                                          juce::degreesToRadians (q.a0 + 90.f), juce::degreesToRadians (q.a1 + 90.f), false);
            }
            Part part;
            juce::PathStrokeType (latitude::kLineWidth, juce::PathStrokeType::mitered, juce::PathStrokeType::butt)
                .createStrokedPath (part.shape, centre, {}, 4.f);
            part.shape.applyTransform (place);
            if (sub.clipTop > -500.f)
            {
                part.clip.addRectangle (-100.f, sub.clipTop, 1100.f, juce::jmin (sub.clipBottom, 500.f) - sub.clipTop);
                part.clip.applyTransform (place);
            }
            lines[i][k].push_back (std::move (part));
        }
    }

    std::vector<Part> lines[5][5];
    float lit[5][5] = {};
    int shown[5][5] = {};
    float peak[5] = {};
    double lastTime = 0.0;
};
} // namespace visor

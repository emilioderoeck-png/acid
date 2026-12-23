#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

// The critters of the new look: black shapes with a pale edge, only their eyes alive. Six shapes, each in two frames
// (wings up and down, legs one way and the other), facing right around (0, 0).
namespace Critters
{
    enum Shape { kBat = 0, kFly, kEye, kBug, kAnt, kWorm, kShapes };

    struct Layer
    {
        enum Kind { Body, Leg, Hair, Eye, Signal, Ring };
        Kind kind;
        juce::Path path;
        float width = 1.0f;
    };

    inline juce::Path svg (const char* d) { return juce::Drawable::parseSVGPath (d); }

    inline std::vector<Layer> build (int shape, int f)
    {
        std::vector<Layer> v;
        auto B = [&] (const char* d, float w = 1.5f) { v.push_back ({ Layer::Body, svg (d), w }); };
        auto L = [&] (const char* d, float w = 1.7f) { v.push_back ({ Layer::Leg, svg (d), w }); };
        auto H = [&] (const char* d) { v.push_back ({ Layer::Hair, svg (d), 1.0f }); };
        auto E = [&] (float x, float y, float r = 1.7f) { juce::Path p; p.addEllipse (x - r, y - r, 2 * r, 2 * r); v.push_back ({ Layer::Eye, p, 0.0f }); };

        switch (shape)
        {
            case kBat:
                if (f == 0) { B ("M0 -3L4 -9L6 -4L9 -4L11 -9L15 -3Q25 -14 40 -10L33 -3L36 4L27 1L24 8L17 3L7.5 14L-2 3L-9 8L-12 1L-21 4L-18 -3L-25 -10Q-10 -14 0 -3Z"); H ("M20 -3L30 -7M-5 -3L-15 -7M18 0L26 -2M-3 0L-11 -2"); }
                else        { B ("M0 -3L4 -9L6 -4L9 -4L11 -9L15 -3Q25 0 37 9L30 6L29 12L23 7L18 9L13 5L7.5 14L2 4L-3 9L-7 5L-13 11L-15 6L-22 9Q-10 -2 0 -3Z"); H ("M19 2L28 7M-4 1L-13 6"); }
                E (5.0f, 0.0f); E (10.5f, 0.0f);
                break;
            case kFly:
                if (f == 0) { B ("M-2 -2L-20 -13L-12 0Z", 1.2f); B ("M4 -2L-6 -18L-2 -2Z", 1.2f); }
                else        { B ("M-2 -2L-21 2L-11 1Z", 1.2f);   B ("M4 -2L-12 -9L-2 -2Z", 1.2f); }
                B ("M-16 -1L-4 -5L8 -4L14 0L8 5L-4 5Z");
                L ("M12 -3L18 -9M12 2L18 6", 1.0f);
                H ("M-9 -3L-6 4M-4 -4L-1 4");
                v.push_back ({ Layer::Signal, svg ("M-16 -1L-9 -3.5L-7 4L-9 4Z"), 0.0f });
                E (9.0f, 0.0f, 1.6f);
                break;
            case kEye:
                L (f == 0 ? "M-6 4L-16 -5L-22 12M-3 7L-11 1L-13 15M6 4L16 -5L22 12M3 7L11 1L13 15"
                          : "M-6 4L-17 -2L-20 15M-3 7L-10 -1L-16 11M6 4L15 -8L20 9M3 7L12 3L10 16");
                B ("M-10 -2L-6 -10L3 -12L10 -6L10 3L4 9L-5 8L-10 3Z");
                { juce::Path ring; ring.addEllipse (-4.5f, -7.5f, 12.0f, 12.0f); v.push_back ({ Layer::Ring, ring, 2.0f }); }
                v.push_back ({ Layer::Signal, svg ("M1.5 -6L3.5 -1.5L1.5 3L-0.5 -1.5Z"), 0.0f });
                break;
            case kBug:
                L (f == 0 ? "M-8 5L-12 11M0 6L0 12M8 5L12 11" : "M-8 5L-7 12M0 6L-4 11M8 5L8 12", 1.4f);
                B ("M-14 5L-12 -4L-4 -11L6 -10L12 -4L13 5Z");
                H ("M0 -11L-1 5M-9 -5L-7 0M6 -6L7 -1M-5 2L-3 4");
                B ("M12 5L11 -3L17 -3L20 2L18 5Z", 1.2f);
                E (16.5f, 0.0f, 1.5f);
                break;
            case kAnt:
                L (f == 0 ? "M-3 2L-9 10M1 2L2 10M4 1L11 9M11 -4L17 -12M13 -3L20 -9"
                          : "M-3 2L-4 11M1 2L-4 9M4 1L6 11M11 -4L19 -10M13 -3L21 -6", 1.3f);
                B ("M-20 1L-16 -6L-8 -5L-5 0L-9 5L-16 5Z"); B ("M-6 0L-1 -4L5 -3L6 1L0 4Z"); B ("M5 -1L9 -6L15 -4L16 1L10 4L6 3Z");
                H ("M-16 -5L-13 4M-12 -5L-9 4");
                E (12.5f, -1.5f, 1.5f);
                break;
            default:                                                       // the caterpillar
                for (int i = 0; i < 5; ++i)
                {
                    const float x = -22.0f + (float) i * 9.0f, y = -std::sin ((float) i / 4.0f * juce::MathConstants<float>::pi) * 7.0f;
                    const float step = ((i + f) & 1) == 0 ? -2.0f : 2.0f;
                    juce::Path legs;
                    legs.startNewSubPath (x + 2, y + 5); legs.lineTo (x + 2 + step, y + 10);
                    legs.startNewSubPath (x + 6, y + 5); legs.lineTo (x + 6 - step * 0.5f, y + 10);
                    v.push_back ({ Layer::Leg, legs, 1.2f });
                    juce::Path body;
                    body.startNewSubPath (x - 1, y + 3);
                    for (auto q : { juce::Point<float> (x, y - 4), juce::Point<float> (x + 4, y - 7), juce::Point<float> (x + 4.5f, y - 12),
                                    juce::Point<float> (x + 6, y - 6), juce::Point<float> (x + 9, y - 3), juce::Point<float> (x + 9, y + 4), juce::Point<float> (x + 4, y + 6) })
                        body.lineTo (q);
                    body.closeSubPath();
                    v.push_back ({ Layer::Body, body, 1.2f });
                }
                B ("M21 4L21 -5L27 -8L33 -4L33 3L27 6Z");
                L ("M25 -8L23 -15M29 -8L32 -14", 1.0f);
                E (29.0f, -2.0f);
                break;
        }
        return v;
    }

    inline const std::vector<Layer>& shape (int s, int f)          // message thread only
    {
        static std::array<std::array<std::vector<Layer>, 2>, kShapes> all;
        auto& v = all[(size_t) juce::jlimit (0, (int) kShapes - 1, s)][(size_t) (f & 1)];
        if (v.empty()) v = build (s, f & 1);
        return v;
    }

    inline void draw (juce::Graphics& g, int s, int f, const juce::AffineTransform& t, juce::Colour k, juce::Colour p, juce::Colour signal)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (t);
        auto stroke = [&g] (const juce::Path& path, float w, juce::Colour c)
        {
            g.setColour (c);
            g.strokePath (path, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        if (s == kWorm) g.addTransform (juce::AffineTransform::translation (-5.0f, 2.0f));
        if (s == kBat)  g.addTransform (juce::AffineTransform::translation (-6.0f, 0.0f));
        for (const auto& l : shape (s, f))
            switch (l.kind)
            {
                case Layer::Body:   g.setColour (k); g.fillPath (l.path); stroke (l.path, l.width, p); break;
                case Layer::Leg:    stroke (l.path, l.width + 2.2f, k); stroke (l.path, l.width, p); break;
                case Layer::Hair:   stroke (l.path, l.width, p); break;
                case Layer::Eye:
                case Layer::Signal: g.setColour (signal); g.fillPath (l.path); break;
                case Layer::Ring:   stroke (l.path, l.width, signal); break;
            }
    }
}

#pragma once
#include "Front.h"
#include "Head.h"

// What the loose character needs from the new look: its head drawn anywhere, the text letters, the palette, and the hole
// and the shake on the poster it came from.
namespace Look
{
    class PosterPainter : public Assistant::Poster
    {
    public:
        explicit PosterPainter (Front& f) : front (f) {}

        Colours colours (int theme) override
        {
            static const uint32_t c[9][4] { { 0xffbeff3c, 0xff2b3d08, 0xffecfabe, 0xffff5a1f }, { 0xff19cde4, 0xff06343b, 0xffcff7fc, 0xffff4f9e },
                                            { 0xffff7d1f, 0xff4a1f03, 0xffffe3c4, 0xffb9ff45 }, { 0xffff3d8f, 0xff4b0a28, 0xffffd5e5, 0xff3be6ee },
                                            { 0xff9fadb8, 0xff20272d, 0xffe6edf2, 0xffff3546 }, { 0xff5876ff, 0xff151f5c, 0xffd6e0ff, 0xffff5a5f },
                                            { 0xfff0382b, 0xff4a0d08, 0xffffd6ce, 0xffa9ebc8 }, { 0xff9a62ff, 0xff270d54, 0xffe8dcff, 0xff6bff9a },
                                            { 0xff17c877, 0xff05331f, 0xffcffbe2, 0xffff5a34 } };
            const auto& k = c[juce::jlimit (0, 8, theme)];
            return { k[0], k[1], k[2], k[3] };
        }

        void head (juce::Graphics& g, const HeadPose& p) override
        {
            if (p.alpha <= 0.01f || p.size <= 0.05f) return;
            Heads::Pose pose;
            pose.chin = p.chin; pose.size = p.size; pose.stretchX = p.stretchX; pose.stretchY = p.stretchY;
            pose.lookX = p.lookX; pose.mirrored = p.mirrored; pose.tint = p.tint;
            juce::Point<float> at;
            const auto& image = heads.picture (p.slot, p.theme, pose, at);
            if (! image.isValid()) return;

            const auto base = juce::AffineTransform::scale (0.5f).translated (at.x, at.y).rotated (p.rotation, p.chin.x, p.chin.y);
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            auto part = [&] (int y0, int y1, float dx, float dy)         // rows of the picture, moved
            {
                if (y1 <= y0) return;
                g.saveState();
                g.addTransform (base.translated (dx, dy));
                g.reduceClipRegion (juce::Rectangle<int> (0, y0, image.getWidth(), y1 - y0));
                g.setOpacity (p.alpha);
                g.drawImageAt (image, 0, 0);
                g.restoreState();
            };
            const int h = image.getHeight();
            const int mouth = juce::jlimit (0, h, juce::roundToInt ((p.chin.y - Heads::shape (p.theme).mouth * p.size * p.stretchY - at.y) * 2.0f));
            if (p.split > 0.02f)                                          // two slices sliding together
            {
                const int middle = juce::jlimit (0, h, juce::roundToInt ((p.chin.y - Heads::shape (p.theme).height * p.size * 0.55f - at.y) * 2.0f));
                part (0, middle, p.split * 70.0f, 0.0f);
                part (middle, h, -p.split * 70.0f, 0.0f);
            }
            else if (p.bite > 0.5f)
            {
                part (0, mouth, 0.0f, 0.0f);
                part (mouth, h, 0.0f, p.bite);
            }
            else
                part (0, h, 0.0f, 0.0f);
        }

        juce::Rectangle<float> headBox (int theme, juce::Point<float> chin, float size) override
        {
            const auto s = Heads::shape (theme);
            return { chin.x - s.width * 0.5f * size, chin.y - s.height * size, s.width * size, s.height * size };
        }

        float textWidth (const juce::String& s, float h) override { return Letters::get().textWidth (s, h); }

        void text (juce::Graphics& g, const juce::String& s, float x, float baseline, float h, juce::Colour colour) override
        {
            const float k = h / 100.0f;
            juce::Path pen;                                               // (the pen's width goes with the height)
            juce::PathStrokeType (16.5f * k, juce::PathStrokeType::curved, juce::PathStrokeType::butt)
                .createStrokedPath (pen, Letters::get().textSkeleton (s), juce::AffineTransform::scale (k).translated (x, baseline - h), 2.0f);
            g.setColour (colour);
            g.fillPath (pen);
        }

        void setHole (bool h) override { front.setHole (h); if (! h) heads.forget(); }
        void setShake (float a) override { front.setHeadShake (a); }

    private:
        Front& front;
        Heads heads;
    };
}

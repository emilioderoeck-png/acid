// The liquid chrome visor: live heat fluid under the rendered rim.
#pragma once
#include "Theme.h"
#include "Controls.h"
#include "HeatField.h"

namespace visor
{
/** A pre-rendered layer, resampled once for the physical pixel size it is shown at. */
class Layer
{
public:
    explicit Layer (const char* file) : source (image (file)) {}

    void draw (juce::Graphics& g, juce::Rectangle<float> area, float opacity = 1.f)
    {
        if (source.isNull() || opacity <= 0.004f) return;
        const float ps = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int w = juce::jmax (1, juce::roundToInt (area.getWidth() * ps)), h = juce::jmax (1, juce::roundToInt (area.getHeight() * ps));
        if (cache.getWidth() != w || cache.getHeight() != h)
        {
            auto src = source;
            while (src.getWidth() > w * 2 && src.getHeight() > h * 2)   // halve first so thin chrome does not sparkle
                src = src.rescaled (src.getWidth() / 2, src.getHeight() / 2, juce::Graphics::highResamplingQuality);
            cache = src.getWidth() == w && src.getHeight() == h ? src : src.rescaled (w, h, juce::Graphics::highResamplingQuality);
        }
        g.setOpacity (opacity);
        g.drawImageTransformed (cache, juce::AffineTransform::scale (area.getWidth() / (float) w, area.getHeight() / (float) h)
                                           .translated (area.getX(), area.getY()));
        g.setOpacity (1.f);
    }

    juce::Image source;

private:
    juce::Image cache;
};

class Hero : public juce::Component
{
public:
    // placed at (0, 134, 1200, 360): the crop rim.png was rendered in
    static constexpr int originY = 134;
    static constexpr int fx = 60, fy = 199, fw = 1040, fh = 225;   // fluid area in canvas units
    static constexpr int pw = 726, ph = 204;

    Hero() : rim ("rim.png"), glow ("rim_glow.png")
    {
        setInterceptsMouseClicks (false, false);
        setTitle ("Visor display");
        fluid = juce::Image (juce::Image::ARGB, pw, ph, true, juce::SoftwareImageType());
        auto holes = image ("hole_mask.png");
        mask.assign ((size_t) (pw * ph), 255);
        if (holes.isValid())
        {
            auto part = holes.getClippedImage ({ fx * 2, (fy - originY) * 2, fw * 2, fh * 2 })
                             .rescaled (pw, ph, juce::Graphics::highResamplingQuality);
            for (int y = 0; y < ph; ++y)
                for (int x = 0; x < pw; ++x)
                    mask[(size_t) (y * pw + x)] = part.getPixelAt (x, y).getAlpha();
            // the silhouette the bloom may light: chrome and glass together
            const auto small = holes.rescaled (bw, bh, juce::Graphics::highResamplingQuality);
            const auto chrome = rim.source.rescaled (bw, bh, juce::Graphics::highResamplingQuality);
            for (int y = 0; y < bh; ++y)
                for (int x = 0; x < bw; ++x)
                    body[(size_t) (y * bw + x)] = juce::jmax (small.getPixelAt (x, y).getFloatAlpha(), chrome.getPixelAt (x, y).getFloatAlpha());
        }
    }

    void advance (const Live& live)
    {
        // once the voice has gone and the heat has settled the picture holds still: no drawing at idle
        bool quiet = live.level < 0.01f;
        for (float b : live.band) quiet = quiet && b < 0.01f;
        quietFor = quiet ? quietFor + juce::jmax (0.0, live.time - lastTime) : 0.0;
        lastTime = live.time;
        if (quietFor > 3.0) return;
        level = live.level;
        message = juce::jlimit (0.f, 1.f, (float) (live.silentFor - 1.5) * 2.f);
        {
            juce::Image::BitmapData data (fluid, juce::Image::BitmapData::readWrite);
            field.render (data.getLinePointer (0), pw, ph, data.lineStride, live.band, live.time, true);
            for (int y = 0; y < ph; ++y)
            {
                auto* p = data.getLinePointer (y);
                const auto* m = mask.data() + (size_t) y * pw;
                for (int x = 0; x < pw; ++x, p += 4)
                {
                    const unsigned a = m[x];
                    p[0] = (uint8_t) ((p[0] * a + 127) / 255);   // premultiplied
                    p[1] = (uint8_t) ((p[1] * a + 127) / 255);
                    p[2] = (uint8_t) ((p[2] * a + 127) / 255);
                    p[3] = (uint8_t) a;
                }
            }
        }
        bakeBloom();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (fluid, juce::Rectangle<float> ((float) fx, (float) (fy - originY), (float) fw, (float) fh));
        const juce::Rectangle<float> all (0, 0, 1200, 360);
        rim.draw (g, all);
        glow.draw (g, all, juce::jlimit (0.f, 1.f, level * 1.2f));
        if (level > 0.01f)
        {
            g.setOpacity (juce::jlimit (0.f, 1.f, level * 1.4f));
            g.drawImage (bloom, all);
            g.setOpacity (1.f);
        }

        if (message > 0.f)
        {
            // centred in the glass, to the right of the lens
            const juce::Rectangle<float> r (240.f, 290.f - originY, 640.f, 56.f);
            text (g, "Play your vocal", r, display (40.f), col::bright.withAlpha (message), juce::Justification::horizontallyCentred);
        }
    }

private:
    static constexpr int bw = 200, bh = 60;   // 6 canvas units per pixel

    // Heat spilling from the glass onto the chrome around it: a tiny blurred copy of the fluid,
    // kept inside the silhouette of the visor.
    void bakeBloom()
    {
        float a[bw * bh] = {}, r[bw * bh] = {}, gr[bw * bh] = {}, b[bw * bh] = {};
        {
            juce::Image::BitmapData src (fluid, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < ph; y += 3)
                for (int x = 0; x < pw; x += 3)
                {
                    const auto* p = src.getPixelPointer (x, y);
                    const int bx = juce::jlimit (0, bw - 1, (fx + x * fw / pw) / 6);
                    const int by = juce::jlimit (0, bh - 1, (fy - originY + y * fh / ph) / 6);
                    const int i = by * bw + bx;
                    b[i] += p[0]; gr[i] += p[1]; r[i] += p[2]; a[i] += p[3];
                }
        }
        for (int pass = 0; pass < 2; ++pass)
            for (float* c : { a, r, gr, b }) blur (c);
        juce::Image::BitmapData dst (bloom, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                const int i = y * bw + x;
                const float cover = a[i] > 1.f ? juce::jmin (1.f, a[i] / 500.f) : 0.f;
                const float alpha = cover * 0.42f * body[(size_t) i];
                const float k = a[i] > 1.f ? alpha * 255.f / a[i] : 0.f;
                auto* p = dst.getPixelPointer (x, y);
                p[0] = (uint8_t) juce::jmin (255.f, b[i] * k);
                p[1] = (uint8_t) juce::jmin (255.f, gr[i] * k);
                p[2] = (uint8_t) juce::jmin (255.f, r[i] * k);
                p[3] = (uint8_t) (alpha * 255.f);
            }
    }

    static void blur (float* c)
    {
        float t[bw * bh];
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                float s = 0.f;
                for (int k = -2; k <= 2; ++k) s += c[y * bw + juce::jlimit (0, bw - 1, x + k)];
                t[y * bw + x] = s * 0.2f;
            }
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
            {
                float s = 0.f;
                for (int k = -2; k <= 2; ++k) s += t[juce::jlimit (0, bh - 1, y + k) * bw + x];
                c[y * bw + x] = s * 0.2f;
            }
    }

    Layer rim, glow;
    juce::Image bloom { juce::Image::ARGB, bw, bh, true, juce::SoftwareImageType() };
    std::vector<float> body = std::vector<float> ((size_t) (bw * bh), 0.f);
    double quietFor = 0.0, lastTime = 0.0;
    HeatField field;
    juce::Image fluid;
    std::vector<uint8_t> mask;
    float level = 0.f, message = 1.f;
};
} // namespace visor

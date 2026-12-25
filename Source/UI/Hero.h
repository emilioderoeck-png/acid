// The planet under the logo: it turns and rises with the voice, and rests as a silver globe in silence.
#pragma once
#include "Theme.h"
#include "Controls.h"
#include "Planet.h"

namespace visor
{
class Hero : public juce::Component
{
public:
    Hero()
    {
        setInterceptsMouseClicks (false, false);
        setOpaque (true);
        setTitle ("Visor display");
    }

    /** The editor passes what has to stay clear; the component places itself on the strip it draws. */
    void setScene (const Planet::Scene& s)
    {
        scene = s;
        setBounds (0, juce::roundToInt (s.top), juce::roundToInt (s.width), juce::roundToInt (s.bottom - s.top));
        picture = {};
    }

    void advance (const Live& live)
    {
        const float dt = (float) juce::jlimit (0.0, 0.1, live.time - lastTime);
        lastTime = live.time;

        bool quiet = live.level < 0.01f;
        for (float b : live.band) quiet = quiet && b < 0.01f;
        // the turn eases in with the signal and out to rest without it: one revolution in 90 s
        spin += ((quiet ? 0.f : 1.f) - spin) * (1.f - std::exp (-dt / 0.7f));
        if (quiet && spin < 0.04f) spin = 0.f;
        yaw = std::fmod (yaw + spin * dt * 4.f, 360.f);
        clock += spin * dt;

        // the skyline is as tall for a quiet singer as for a loud one: the strongest recent band reaches the top
        float loudest = 0.f, change = 0.f;
        for (float b : live.band) loudest = juce::jmax (loudest, b);
        peak = juce::jmax (loudest, peak * std::exp (-dt / 2.5f));
        const float gain = 0.95f / juce::jmax (0.6f, peak);
        float next[Planet::NB];
        for (int i = 0; i < Planet::NB; ++i)
        {
            next[i] = juce::jmin (1.f, live.band[i] * gain);
            change = juce::jmax (change, std::abs (next[i] - band[i]));
        }
        const float shownMessage = juce::jlimit (0.f, 1.f, (float) (live.silentFor - 1.5) * 2.f);
        const bool moved = spin > 0.f || change > 0.f;
        if (moved)
        {
            std::copy (std::begin (next), std::end (next), std::begin (band));
            dirty = true;
        }
        if (moved || ! juce::exactlyEqual (shownMessage, message))
        {
            message = shownMessage;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        // drawn at the size it is shown at, up to twice the base size
        const float ps = juce::jmin (2.f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int w = juce::roundToInt (scene.width * ps);
        if (picture.isNull() || picture.getWidth() != w)
        {
            planet.prepare (scene, ps);
            picture = juce::Image (juce::Image::ARGB, planet.pixelWidth(), planet.pixelHeight(), false, juce::SoftwareImageType());
            dirty = true;
        }
        if (dirty)
        {
            juce::Image::BitmapData data (picture, juce::Image::BitmapData::writeOnly);
            planet.render (data.getLinePointer (0), data.lineStride, band, yaw, clock);
            dirty = false;
        }
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (picture, juce::AffineTransform::scale (scene.width / (float) picture.getWidth(),
                                                                      (scene.bottom - scene.top) / (float) picture.getHeight()));
        if (message > 0.f)      // in the clear sky between the logo and the horizon
            text (g, "Play your vocal", { 40.f, 196.f - scene.top, scene.width - 80.f, 48.f }, display (38.f),
                  col::bright.withAlpha (message), juce::Justification::horizontallyCentred);
    }

private:
    Planet planet;
    Planet::Scene scene;
    juce::Image picture;
    float band[Planet::NB] = {};
    float peak = 0.f;
    float spin = 0.f, yaw = 0.f, message = 1.f;
    double clock = 0.0, lastTime = 0.0;
    bool dirty = true;
};
} // namespace visor

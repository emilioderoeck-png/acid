#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "TELookAndFeel.h"

// The electric knob effect. Turn a knob and it crackles: a neon ring and pixel lightning jump off the rim, and the faster
// you pull, the wilder it gets. The effect is drawn by one transparent layer over the whole editor (ElectricLayer); the
// knobs themselves are ElectricSliders, which only report how fast they are being dragged.

class ElectricLayer : public juce::Component, private juce::Timer
{
public:
    inline static ElectricLayer* current = nullptr;

    ElectricLayer()
    {
        setInterceptsMouseClicks (false, false);
        setOpaque (false);
        current = this;
    }

    ~ElectricLayer() override { if (current == this) current = nullptr; }

    // a knob that is being dragged calls this with how hard it is being pulled (0..1)
    void poke (juce::Slider& s, float energy)
    {
        for (auto& e : entries)
            if (e.slider.getComponent() == &s) { e.energy = juce::jmax (e.energy, energy); return; }
        entries.push_back ({ juce::Component::SafePointer<juce::Slider> (&s), energy, 0.0f });
        if (! isTimerRunning()) startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& e : entries)
        {
            if (e.slider == nullptr || e.energy < 0.02f) continue;
            const auto c = circleOf (*e.slider);
            drawElectric (g, c.first, c.second, e.energy, e.phase);
        }
    }

private:
    struct Entry { juce::Component::SafePointer<juce::Slider> slider; float energy; float phase; };

    // the knob's circle in our coordinates (we cover the whole editor)
    std::pair<juce::Point<float>, float> circleOf (juce::Slider& s) const
    {
        const auto b = s.getLookAndFeel().getSliderLayout (s).sliderBounds.toFloat();
        const auto tl = getLocalPoint (&s, b.getTopLeft()), br = getLocalPoint (&s, b.getBottomRight());
        const juce::Rectangle<float> r (tl, br);
        return { r.getCentre(), juce::jmax (8.0f, juce::jmin (r.getWidth(), r.getHeight()) * 0.5f - 3.0f) };
    }

    void timerCallback() override
    {
        constexpr float dt = 1.0f / 30.0f;
        for (auto& e : entries)
        {
            if (e.slider != nullptr && e.energy >= 0.02f)
            {
                const auto c = circleOf (*e.slider);
                const float reach = c.second + 60.0f;
                repaint (juce::Rectangle<float> (c.first.x - reach, c.first.y - reach, reach * 2.0f, reach * 2.0f).getSmallestIntegerContainer());
            }
            e.energy *= std::exp (-dt * 5.0f);                       // it dies away quickly once you stop pulling
            e.phase += dt;
        }
        entries.erase (std::remove_if (entries.begin(), entries.end(),
                                       [] (const Entry& e) { return e.slider == nullptr || e.energy < 0.02f; }), entries.end());
        if (entries.empty()) stopTimer();
    }

    void drawElectric (juce::Graphics& g, juce::Point<float> c, float r, float en, float phase)
    {
        const juce::Colour neon (TE::neon);
        const juce::Colour core = TE::bg.getBrightness() > 0.55f ? TE::ink : juce::Colour (0xfffff6e8);       // (white-hot on dark, dark on light)
        auto snap = [] (float v) { return std::floor (v / 2.0f) * 2.0f; };                  // everything sits on a 2 px grid

        // a faint field round the knob, and a flash on the cap when it is really going
        g.setColour (neon.withAlpha (0.10f + 0.16f * en));
        g.fillEllipse (c.x - r - 6.0f - 8.0f * en, c.y - r - 6.0f - 8.0f * en, (r + 6.0f + 8.0f * en) * 2.0f, (r + 6.0f + 8.0f * en) * 2.0f);
        if (en > 0.55f && rnd.nextFloat() < 0.6f)
        {
            g.setColour (core.withAlpha (0.25f * en));
            g.fillEllipse (c.x - r + 4.0f, c.y - r + 4.0f, (r - 4.0f) * 2.0f, (r - 4.0f) * 2.0f);
        }

        // a ring of pixels that flickers round the rim
        const int ring = 36;
        for (int i = 0; i < ring; ++i)
        {
            if (rnd.nextFloat() > 0.25f + 0.65f * en) continue;
            const float a = (float) i * juce::MathConstants<float>::twoPi / (float) ring + phase * 3.0f;
            const float rr = r + 3.0f + (rnd.nextFloat() < 0.3f ? 3.0f : 0.0f);
            const float x = snap (c.x + std::cos (a) * rr), y = snap (c.y + std::sin (a) * rr);
            g.setColour (neon.withAlpha (0.35f));
            g.fillRect (x - 2.0f, y - 2.0f, 6.0f, 6.0f);
            g.setColour (rnd.nextFloat() < 0.25f ? core : neon);
            g.fillRect (x, y, 2.0f, 2.0f);
        }

        // jagged pixel bolts leaping off the rim
        const int bolts = 1 + (int) (en * 5.0f);
        for (int b = 0; b < bolts; ++b)
        {
            float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
            float rad = r;
            const float length = 8.0f + en * 36.0f * (0.5f + rnd.nextFloat());
            juce::Point<float> p (c.x + std::cos (a) * rad, c.y + std::sin (a) * rad);
            while (rad < r + length)
            {
                rad += 4.0f + rnd.nextFloat() * 3.0f;
                a += (rnd.nextFloat() - 0.5f) * (0.9f - 0.4f * en) * 0.5f;                    // the zig-zag
                const juce::Point<float> q (c.x + std::cos (a) * rad, c.y + std::sin (a) * rad);
                const int n = 4;
                for (int s = 0; s <= n; ++s)
                {
                    const float x = snap (p.x + (q.x - p.x) * (float) s / (float) n), y = snap (p.y + (q.y - p.y) * (float) s / (float) n);
                    g.setColour (neon.withAlpha (0.30f));
                    g.fillRect (x - 2.0f, y - 2.0f, 6.0f, 6.0f);
                    g.setColour (core);
                    g.fillRect (x, y, 2.0f, 2.0f);
                }
                p = q;
                if (rnd.nextFloat() < 0.18f + 0.2f * en)                                      // a fork
                {
                    const float fa = a + (rnd.nextBool() ? 0.7f : -0.7f);
                    for (int s = 1; s <= 3; ++s)
                    {
                        g.setColour (neon);
                        g.fillRect (snap (p.x + std::cos (fa) * (float) s * 4.0f), snap (p.y + std::sin (fa) * (float) s * 4.0f), 2.0f, 2.0f);
                    }
                }
            }
        }

        // loose sparks
        const int sparks = (int) (en * 10.0f);
        for (int i = 0; i < sparks; ++i)
        {
            const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, d = r + 6.0f + rnd.nextFloat() * (10.0f + 34.0f * en);
            g.setColour (rnd.nextFloat() < 0.5f ? core : neon);
            g.fillRect (snap (c.x + std::cos (a) * d), snap (c.y + std::sin (a) * d), 2.0f, 2.0f);
        }
    }

    std::vector<Entry> entries;
    juce::Random rnd { 91 };
};

// A rotary slider that tells the electric layer how fast it is being dragged.
class ElectricSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void valueChanged() override
    {
        juce::Slider::valueChanged();
        if (! isMouseButtonDown()) { lastMs = 0.0; return; }                  // only your hand makes sparks, not automation

        const double now = juce::Time::getMillisecondCounterHiRes();
        const double prop = valueToProportionOfLength (getValue());
        if (lastMs > 0.0 && now - lastMs < 150.0)
        {
            const double dt = juce::jmax (0.004, (now - lastMs) / 1000.0);
            const float speed = (float) (std::abs (prop - lastProp) / dt);   // fractions of the whole range per second
            speed_ += (speed - speed_) * 0.5f;                               // (a little smoothing)
            if (auto* layer = ElectricLayer::current)
                layer->poke (*this, juce::jlimit (0.0f, 1.0f, 0.10f + speed_ * 0.45f));
        }
        lastMs = now;
        lastProp = prop;
    }

private:
    double lastMs = 0.0, lastProp = 0.0;
    float speed_ = 0.0f;
};

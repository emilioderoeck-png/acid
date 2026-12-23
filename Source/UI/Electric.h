#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>
#include "TELookAndFeel.h"

// The electric knob effect. The charge lives in the lit part of a knob's LED ring: the further the knob is opened, the
// more lit segments there are and the more lightning they let out. It only crackles while you are moving the knob; it
// calms to a gentle fizz while you hold it still, and fades away a moment after you let go. The faster you move it,
// the wilder it gets. The effect is drawn by one transparent layer over the whole editor (ElectricLayer); the knobs
// themselves are ElectricSliders, which only report how fast they are being dragged.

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

    // a knob that is being dragged calls this with how fast it is being moved (0..1)
    void poke (juce::Slider& s, float activity)
    {
        for (auto& e : entries)
            if (e.slider.getComponent() == &s) { e.activity = juce::jmax (e.activity, activity); return; }
        entries.push_back ({ juce::Component::SafePointer<juce::Slider> (&s), activity, 0.0f });
        if (! isTimerRunning()) startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& e : entries)
            if (e.slider != nullptr) drawKnob (g, *e.slider, e.activity);
    }

private:
    struct Entry { juce::Component::SafePointer<juce::Slider> slider; float activity; float phase; };

    // 0 = shut, 1 = wide open (bipolar knobs are open in both directions from the middle)
    static float openness (juce::Slider& s)
    {
        const float pos = (float) s.valueToProportionOfLength (s.getValue());
        return (bool) s.getProperties()["bipolar"] ? std::abs (pos - 0.5f) * 2.0f : pos;
    }

    std::pair<juce::Point<float>, float> circleOf (juce::Slider& s) const        // the knob's circle in our coordinates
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
            if (e.slider == nullptr) { e.activity = 0.0f; continue; }
            const auto c = circleOf (*e.slider);
            const float reach = c.second + 60.0f;
            if (e.activity >= 0.02f)
                repaint (juce::Rectangle<float> (c.first.x - reach, c.first.y - reach, reach * 2.0f, reach * 2.0f).getSmallestIntegerContainer());

            // while the knob is held it settles to a calm fizz; once let go it dies away in about half a second
            const bool held = e.slider->isMouseButtonDown();
            const float target = held ? 0.22f : 0.0f;
            e.activity = target + (e.activity - target) * std::exp (-dt * (held ? 5.0f : 4.0f));
            e.phase += dt;
        }
        entries.erase (std::remove_if (entries.begin(), entries.end(),
                                       [] (const Entry& e) { return e.slider == nullptr || e.activity < 0.02f; }), entries.end());
        if (entries.empty()) stopTimer();
    }

    void drawKnob (juce::Graphics& g, juce::Slider& s, float activity)
    {
        const float open = openness (s);
        const float charge = activity * open;
        if (charge < 0.015f) return;

        const auto circle = circleOf (s);
        const auto c = circle.first;
        const float r = circle.second;
        const juce::Colour neon (TE::neon);
        const juce::Colour core = TE::bg.getBrightness() > 0.55f ? TE::ink : juce::Colour (0xfffff6e8);     // white-hot on dark, dark on light
        auto snap = [] (float v) { return std::floor (v / 2.0f) * 2.0f; };                                  // everything sits on a 2 px grid

        // the lit part of the ring: the same 24 segments the knob draws
        const auto params = s.getRotaryParameters();
        const float start = params.startAngleRadians, end = params.endAngleRadians;
        const float pos = (float) s.valueToProportionOfLength (s.getValue());
        const bool bipolar = (bool) s.getProperties()["bipolar"];
        const float a = start + pos * (end - start);
        const float from = bipolar ? start + 0.5f * (end - start) : start;
        const float lo = juce::jmin (from, a), hi = juce::jmax (from, a);
        const int n = 24;
        const float step = (end - start) / (float) (n - 1);
        const float rr = r - 1.5f;

        std::vector<float> lit;
        for (int i = 0; i < n; ++i)
        {
            const float ang = start + (float) i * step;
            if (ang >= lo - step * 0.5f && ang <= hi + step * 0.5f && hi - lo > step * 0.4f)
                lit.push_back (ang);
        }
        if (lit.empty()) return;

        // the lit segments flare and flicker
        for (const float ang : lit)
        {
            if (rnd.nextFloat() > 0.25f + 0.7f * charge) continue;
            const float x = snap (c.x + std::sin (ang) * rr), y = snap (c.y - std::cos (ang) * rr);       // JUCE angles start at the top
            g.setColour (neon.withAlpha (0.30f + 0.2f * charge));
            g.fillRect (x - 3.0f, y - 3.0f, 8.0f, 8.0f);
            g.setColour (rnd.nextFloat() < 0.4f ? core : neon);
            g.fillRect (x - 1.0f, y - 1.0f, 3.0f, 3.0f);
        }

        // lightning leaping out of the lit segments; more open, more charge, more bolts
        const float litShare = (float) lit.size() / (float) n;
        const int bolts = juce::jlimit (1, 9, (int) std::lround (0.5f + charge * (2.0f + 10.0f * litShare)));
        for (int b = 0; b < bolts; ++b)
        {
            float ang = lit[(size_t) rnd.nextInt ((int) lit.size())] + (rnd.nextFloat() - 0.5f) * step * 0.6f;
            float rad = rr;
            const float length = 5.0f + (6.0f + 44.0f * open) * charge * (0.4f + rnd.nextFloat() * 0.8f);
            juce::Point<float> p = c.getPointOnCircumference (rad, ang);
            while (rad < rr + length)
            {
                rad += 4.0f + rnd.nextFloat() * 3.0f;
                ang += (rnd.nextFloat() - 0.5f) * 0.55f;                                  // the zig-zag
                const juce::Point<float> q = c.getPointOnCircumference (rad, ang);
                for (int k = 0; k <= 4; ++k)
                {
                    const float x = snap (p.x + (q.x - p.x) * (float) k / 4.0f), y = snap (p.y + (q.y - p.y) * (float) k / 4.0f);
                    g.setColour (neon.withAlpha (0.30f));
                    g.fillRect (x - 2.0f, y - 2.0f, 6.0f, 6.0f);
                    g.setColour (core);
                    g.fillRect (x, y, 2.0f, 2.0f);
                }
                p = q;
                if (rnd.nextFloat() < 0.12f + 0.2f * charge)                              // a fork
                {
                    const float fa = ang + (rnd.nextBool() ? 0.7f : -0.7f);
                    for (int k = 1; k <= 3; ++k)
                    {
                        g.setColour (neon);
                        g.fillRect (snap (p.x + std::sin (fa) * (float) k * 4.0f), snap (p.y - std::cos (fa) * (float) k * 4.0f), 2.0f, 2.0f);
                    }
                }
            }
        }

        // loose sparks
        const int sparks = (int) (charge * 8.0f);
        for (int i = 0; i < sparks; ++i)
        {
            const float ang = lit[(size_t) rnd.nextInt ((int) lit.size())] + (rnd.nextFloat() - 0.5f) * 0.3f;
            const float d = rr + 6.0f + rnd.nextFloat() * (8.0f + 30.0f * charge);
            g.setColour (rnd.nextFloat() < 0.5f ? core : neon);
            g.fillRect (snap (c.x + std::sin (ang) * d), snap (c.y - std::cos (ang) * d), 2.0f, 2.0f);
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
                layer->poke (*this, juce::jlimit (0.0f, 1.0f, 0.25f + speed_ * 0.5f));
        }
        lastMs = now;
        lastProp = prop;
    }

private:
    double lastMs = 0.0, lastProp = 0.0;
    float speed_ = 0.0f;
};

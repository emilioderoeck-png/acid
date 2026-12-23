#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include "../DSP/Filters.h"
#include "../PluginProcessor.h"
#include "TELookAndFeel.h"

// Live displays: envelopes (draggable), LFOs with a phase dot, oscillator mix, filter response, distortion curve.

namespace ViewUtil
{
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<int> b)
    {
        Skins::current().drawGraphFrame (g, b);
#if ACID_HEARTBREAK
        // a CRT-like screen: fine scanlines over the dark panel
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        for (int y = b.getY() + 2; y < b.getBottom() - 2; y += 3)
            g.fillRect ((float) b.getX() + 2.0f, (float) y, (float) b.getWidth() - 4.0f, 1.0f);
#endif
    }

    inline void drawTitle (juce::Graphics& g, juce::Rectangle<int> b, const juce::String& t)
    {
        g.setColour (Skins::current().graphColours().title);
        g.setFont (TE::mono (9.0f, true));
        g.drawText (t, b.reduced (8, 4).removeFromTop (12), juce::Justification::centredLeft, false);
    }
}

// ------------------------------------------------------------------ ADSR with draggable points and a live level bar
class EnvelopeView : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    EnvelopeView (AcidSynthAudioProcessor& p, int a, int d, int s, int r, const juce::String& t, std::function<float()> liveLevel)
        : proc (p), iA (a), iD (d), iS (s), iR (r), title (t), level (std::move (liveLevel))
    {
        if (TE::pixelUi) setTooltip ("Drag the square points to shape how this changes over each note.");
    }

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());
        ViewUtil::drawTitle (g, getLocalBounds(), ACID_HEARTBREAK ? title + "   DRAG THE POINTS" : title);

        const auto p = points();

        juce::Path line;
        line.startNewSubPath (p[0]);
        line.lineTo (p[1]);
        line.quadraticTo (juce::Point<float> (p[1].x + (p[2].x - p[1].x) * 0.25f, p[2].y), p[2]);
        line.lineTo (p[3]);
        line.quadraticTo (juce::Point<float> (p[3].x + (p[4].x - p[3].x) * 0.25f, p[4].y), p[4]);

        juce::Path fill (line);
        fill.closeSubPath();
        const auto cols = Skins::current().graphColours();
        g.setColour (cols.line.withAlpha (0.16f));
        g.fillPath (fill);

        Skins::current().strokeGraph (g, line, Skins::kMainLine, 1.6f);

        for (int i : { 1, 2, 4 })
            Skins::current().drawHandle (g, p[(size_t) i], i == dragging);

        // live level of the running envelope
        const auto b = plotArea();
        const float v = juce::jlimit (0.0f, 1.0f, level());
        g.setColour (cols.line);
        g.fillRect (juce::Rectangle<float> (b.getRight() + 3.0f, b.getBottom() - v * b.getHeight(), 4.0f, v * b.getHeight()));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto p = points();
        dragging = -1;
        float best = 14.0f;
        for (int i : { 1, 2, 4 })
        {
            const float d = p[(size_t) i].getDistanceFrom (e.position);
            if (d < best) { best = d; dragging = i; }
        }
        if (dragging < 0) return;

        if (dragging == 1) proc.beginGesture (iA);
        if (dragging == 2) { proc.beginGesture (iD); proc.beginGesture (iS); }
        if (dragging == 4) proc.beginGesture (iR);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging < 0) return;
        const auto b = plotArea();
        const auto p = points();
        const float W = b.getWidth();

        if (dragging == 1)
            proc.setParam (iA, normToParam (iA, (e.position.x - p[0].x - 4.0f) / (0.28f * W)));
        else if (dragging == 2)
        {
            proc.setParam (iD, normToParam (iD, (e.position.x - p[1].x - 4.0f) / (0.28f * W)));
            proc.setParam (iS, juce::jlimit (0.0f, 1.0f, (b.getBottom() - e.position.y) / b.getHeight()));
        }
        else if (dragging == 4)
            proc.setParam (iR, normToParam (iR, (e.position.x - p[3].x - 4.0f) / (0.28f * W)));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging == 1) proc.endGesture (iA);
        if (dragging == 2) { proc.endGesture (iD); proc.endGesture (iS); }
        if (dragging == 4) proc.endGesture (iR);
        dragging = -1;
        repaint();
    }

private:
    juce::Rectangle<float> plotArea() const
    {
        return getLocalBounds().toFloat().withTrimmedTop (16.0f).reduced (12.0f, 8.0f).withTrimmedRight (8.0f);
    }

    std::array<juce::Point<float>, 5> points() const
    {
        const auto b = plotArea();
        const float W = b.getWidth(), H = b.getHeight();
        const float nA = paramToNorm (iA, proc.getParam (iA));
        const float nD = paramToNorm (iD, proc.getParam (iD));
        const float nR = paramToNorm (iR, proc.getParam (iR));
        const float sus = juce::jlimit (0.0f, 1.0f, proc.getParam (iS));

        std::array<juce::Point<float>, 5> p;
        p[0] = { b.getX(), b.getBottom() };
        p[1] = { p[0].x + 4.0f + nA * 0.28f * W, b.getY() };
        p[2] = { p[1].x + 4.0f + nD * 0.28f * W, b.getBottom() - sus * H };
        p[3] = { p[2].x + 0.12f * W, p[2].y };
        p[4] = { p[3].x + 4.0f + nR * 0.28f * W, b.getBottom() };
        return p;
    }

    AcidSynthAudioProcessor& proc;
    int iA, iD, iS, iR;
    juce::String title;
    std::function<float()> level;
    int dragging = -1;
};

// ------------------------------------------------------------------ one LFO cycle with a moving dot
class LfoView : public juce::Component
{
public:
    LfoView (AcidSynthAudioProcessor& p, int lfoIndex) : proc (p), index (lfoIndex)
    {
        base = lfoIndex == 0 ? (int) L1_SHAPE : (int) L2_SHAPE;
        dests = juce::StringArray::fromTokens (kSpecs[L1_DEST].choices, "|", "");
    }

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());

        const int shape = juce::roundToInt (proc.getParam (base));
        const float depth = proc.getParam (base + (L1_DEPTH - L1_SHAPE));
        const int dest = juce::roundToInt (proc.getParam (base + (L1_DEST - L1_SHAPE)));
        ViewUtil::drawTitle (g, getLocalBounds(), "LFO " + juce::String (index + 1) + "  >  " + dests[juce::jlimit (0, dests.size() - 1, dest)]);

        const auto b = getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (10.0f, 8.0f);
        const float cy = b.getCentreY();

        const auto cols = Skins::current().graphColours();
        g.setColour (cols.grid);
        g.fillRect (juce::Rectangle<float> (b.getX(), cy - 0.5f, b.getWidth(), 1.0f));

        auto valueAt = [&] (float ph)
        {
            if (shape == 4)
            {
                static const float steps[8] = { 0.35f, -0.7f, 0.85f, -0.2f, 0.55f, -0.95f, 0.1f, 0.7f };
                return steps[juce::jlimit (0, 7, (int) (ph * 8.0f))];
            }
            return dsp::lfoShapeValue (shape, ph);
        };

        const float amp = (b.getHeight() * 0.5f) * juce::jlimit (0.05f, 1.0f, depth);
        const int n = juce::jmax (8, (int) b.getWidth());
        juce::Path path;
        for (int i = 0; i <= n; ++i)
        {
            const float ph = (float) i / (float) n;
            const juce::Point<float> pt (b.getX() + ph * b.getWidth(), cy - valueAt (ph) * amp);
            if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
        }
        if (dest == 0) { g.setColour (cols.title); g.strokePath (path, juce::PathStrokeType (1.6f)); }
        else           Skins::current().strokeGraph (g, path, Skins::kMainLine, 1.6f);

        if (dest != 0)
        {
            const float ph = index == 0 ? proc.engine.getUiLfoPhase (0) : proc.engine.getUiLfoPhase (1);
            const juce::Point<float> dot (b.getX() + ph * b.getWidth(), cy - valueAt (ph) * amp);
            g.setColour (cols.line);
            g.fillEllipse (dot.x - 4.0f, dot.y - 4.0f, 8.0f, 8.0f);
        }
    }

private:
    AcidSynthAudioProcessor& proc;
    int index, base;
    juce::StringArray dests;
};

#if ! ACID_HEARTBREAK
// ------------------------------------------------------------------ the combined oscillator output (3 oscillators + FM)
class WaveView : public juce::Component
{
public:
    explicit WaveView (AcidSynthAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());
        ViewUtil::drawTitle (g, getLocalBounds(), "OSCILLATOR MIX");

        const auto b = getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (10.0f, 8.0f);
        const int n = juce::jmax (16, (int) b.getWidth());

        int wave[3]; float level[3], pw[3], ratio[3];
        for (int k = 0; k < 3; ++k)
        {
            const int o = O1_WAVE + k * (O2_WAVE - O1_WAVE);
            wave[k]  = juce::roundToInt (proc.getParam (o));
            level[k] = proc.getParam (o + (O1_LEVEL - O1_WAVE));
            pw[k]    = proc.getParam (o + (O1_PW - O1_WAVE));
            const float st = proc.getParam (o + (O1_OCT - O1_WAVE)) * 12.0f + proc.getParam (o + (O1_SEMI - O1_WAVE))
                           + proc.getParam (o + (O1_FINE - O1_WAVE)) * 0.01f;
            ratio[k] = std::pow (2.0f, st / 12.0f);
        }
        const float fm21 = proc.getParam (FM21) * 1.3f, fm32 = proc.getParam (FM32) * 1.3f;

        auto wrap = [] (float x) { return x - std::floor (x); };

        std::vector<float> y ((size_t) n + 1);
        float peak = 0.001f;
        for (int i = 0; i <= n; ++i)
        {
            const float t = 2.0f * (float) i / (float) n;                      // two cycles of the base pitch
            const float s3 = dsp::naiveWave (wave[2], wrap (t * ratio[2] / ratio[0]), pw[2]);
            const float s2 = dsp::naiveWave (wave[1], wrap (t * ratio[1] / ratio[0] + fm32 * s3), pw[1]);
            const float s1 = dsp::naiveWave (wave[0], wrap (t + fm21 * s2), pw[0]);
            y[(size_t) i] = s1 * level[0] + s2 * level[1] + s3 * level[2];
            peak = juce::jmax (peak, std::abs (y[(size_t) i]));
        }

        const float cy = b.getCentreY();
        g.setColour (Skins::current().graphColours().grid);
        g.fillRect (juce::Rectangle<float> (b.getX(), cy - 0.5f, b.getWidth(), 1.0f));

        juce::Path path;
        for (int i = 0; i <= n; ++i)
        {
            const juce::Point<float> pt (b.getX() + b.getWidth() * (float) i / (float) n, cy - (y[(size_t) i] / peak) * b.getHeight() * 0.48f);
            if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
        }
        Skins::current().strokeGraph (g, path, Skins::kMainLine, 1.6f);
    }

private:
    AcidSynthAudioProcessor& proc;
};

#endif

// ------------------------------------------------------------------ filter frequency response (both filters, from the DSP's own model)
class FilterView : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    explicit FilterView (AcidSynthAudioProcessor& p) : proc (p)
    {
        if (TE::pixelUi) setTooltip ("What the filters let through. Dotted: cutoff at full envelope. Dim: filter 2.");
    }

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());
        ViewUtil::drawTitle (g, getLocalBounds(), ACID_HEARTBREAK ? "RESPONSE   DOTTED = CUTOFF AT FULL ENVELOPE   DIM = FILTER 2" : "RESPONSE");

        const auto b = getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (12.0f, 10.0f);
        const float dbMin = -48.0f, dbMax = 24.0f;

        auto yOf = [&] (float db) { return b.getBottom() - (juce::jlimit (dbMin, dbMax, db) - dbMin) / (dbMax - dbMin) * b.getHeight(); };
        auto xOf = [&] (float f) { return b.getX() + std::log (f / 20.0f) / std::log (1000.0f) * b.getWidth(); };

        const auto cols = Skins::current().graphColours();
        g.setColour (cols.grid);
        g.fillRect (juce::Rectangle<float> (b.getX(), yOf (0.0f) - 0.5f, b.getWidth(), 1.0f));
        g.setFont (TE::mono (9.0f, true));
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            g.setColour (cols.grid);
            g.fillRect (juce::Rectangle<float> (xOf (f) - 0.5f, b.getY(), 1.0f, b.getHeight()));
            g.setColour (cols.title);
            g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f), (int) xOf (f) + 2, (int) b.getBottom() - 11, 30, 11, juce::Justification::left, false);
        }

        const int type1 = juce::roundToInt (proc.getParam (F_TYPE)), type2 = juce::roundToInt (proc.getParam (F2_TYPE));
#if ACID_HEARTBREAK
        const float envAmt = 0.0f, mix1 = proc.getParam (F_MIX);          // the bus filter has no envelope, but a dry/wet mix
#else
        const float envAmt = proc.getParam (ENV_AMT), mix1 = 1.0f;
#endif
        const float cutoff = proc.getParam (CUTOFF), reso = proc.getParam (RESO);
        const float cutoff2 = proc.getParam (F2_CUTOFF), reso2 = proc.getParam (F2_RESO), mix = proc.getParam (F2_MIX);
        const bool parallel = juce::roundToInt (proc.getParam (F2_ROUTE)) == 1;
        const float peakCut = juce::jlimit (20.0f, 20000.0f, cutoff * std::pow (2.0f, envAmt * 5.0f));
        const bool f2on = mix > 0.02f;

        // ring modulator and frequency shifter have no fixed response: draw them as a flat line
        auto resp = [] (int type, float f, float fc, float res) { const float m = dsp::filterResponse (type, f, fc, res, 48000.0f, ! ACID_HEARTBREAK); return m < 0.0f ? 1.0f : m; };

        auto curve = [&] (std::function<float (float)> mag, int kind, float thickness)
        {
            juce::Path path;
            const int n = juce::jmax (32, (int) b.getWidth());
            for (int i = 0; i <= n; ++i)
            {
                const float f = 20.0f * std::pow (1000.0f, (float) i / (float) n);
                const float db = 20.0f * std::log10 (juce::jmax (1.0e-5f, mag (f)));
                const juce::Point<float> pt (b.getX() + b.getWidth() * (float) i / (float) n, yOf (db));
                if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
            }
            Skins::current().strokeGraph (g, path, kind, thickness);
        };

        auto f1 = [&] (float f) { return (1.0f - mix1) + mix1 * resp (type1, f, cutoff, reso); };
        auto f2 = [&] (float f) { return resp (type2, f, cutoff2, reso2); };
        auto total = [&] (float f)
        {
            const float a = f1 (f);
            return parallel ? (1.0f - mix) * a + mix * f2 (f) : a * ((1.0f - mix) + mix * f2 (f));
        };

        if (std::abs (envAmt) > 0.02f) curve ([&] (float f) { return resp (type1, f, peakCut, reso); }, Skins::kGhostLine, 1.2f);
        if (f2on) curve (f2, Skins::kSecondLine, 1.2f);
        curve (f2on ? std::function<float (float)> (total) : std::function<float (float)> (f1), Skins::kMainLine, 1.8f);

        if (type1 == dsp::FT::RINGMOD || type1 == dsp::FT::SHIFT_UP || type1 == dsp::FT::SHIFT_DN
            || (f2on && (type2 == dsp::FT::RINGMOD || type2 == dsp::FT::SHIFT_UP || type2 == dsp::FT::SHIFT_DN)))
        {
            g.setColour (cols.title);
            g.setFont (TE::mono (9.0f, true));
            g.drawText ("RING MOD / SHIFTER: NO FIXED CURVE", b.toNearestInt().removeFromTop (12), juce::Justification::centredRight, false);
        }
    }

private:
    AcidSynthAudioProcessor& proc;
};

// ------------------------------------------------------------------ distortion transfer curve
class DistortionView : public juce::Component
{
public:
    explicit DistortionView (AcidSynthAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());
        ViewUtil::drawTitle (g, getLocalBounds(), "TRANSFER CURVE   IN > OUT");

        const auto b = getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (14.0f, 10.0f);
        const int type = juce::roundToInt (proc.getParam (D_TYPE));
        const float drive = proc.getParam (D_DRIVE), mix = proc.getParam (D_MIX);

        const auto cols = Skins::current().graphColours();
        g.setColour (cols.grid);
        g.fillRect (juce::Rectangle<float> (b.getX(), b.getCentreY() - 0.5f, b.getWidth(), 1.0f));
        g.fillRect (juce::Rectangle<float> (b.getCentreX() - 0.5f, b.getY(), 1.0f, b.getHeight()));

        // the dry line, for reference
        juce::Path diag;
        diag.startNewSubPath (b.getX(), b.getBottom());
        diag.lineTo (b.getRight(), b.getY());
        g.setColour (cols.grid);
        g.strokePath (diag, juce::PathStrokeType (1.0f));

        juce::Path path;
        const int n = juce::jmax (32, (int) b.getWidth());
        for (int i = 0; i <= n; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / (float) n;
            const float wet = dsp::distortStatic (type, x, drive);
            const float y = juce::jlimit (-1.2f, 1.2f, x + mix * (wet - x));
            const juce::Point<float> pt (b.getX() + b.getWidth() * (float) i / (float) n, b.getCentreY() - y / 1.2f * b.getHeight() * 0.5f);
            if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
        }
        Skins::current().strokeGraph (g, path, Skins::kMainLine, 1.8f);
    }

private:
    AcidSynthAudioProcessor& proc;
};

// ------------------------------------------------------------------ a sample's waveform (a library sound or your own file), with an optional start marker
class SampleView : public juce::Component
{
public:
    struct Info { const float* data = nullptr; int length = 0; float start = 0.0f; juce::String label; };

    SampleView (std::function<Info()> provider, const juce::String& title) : get (std::move (provider)), caption (title) {}

    void paint (juce::Graphics& g) override
    {
        ViewUtil::drawPanel (g, getLocalBounds());
        ViewUtil::drawTitle (g, getLocalBounds(), caption);

        const auto info = get();
        const auto b = getLocalBounds().toFloat().withTrimmedTop (18.0f).reduced (10.0f, 8.0f);
        const float cy = b.getCentreY();
        g.setColour (Skins::current().graphColours().grid);
        g.fillRect (juce::Rectangle<float> (b.getX(), cy - 0.5f, b.getWidth(), 1.0f));

        if (info.data == nullptr || info.length < 2)
        {
            g.setColour (Skins::current().graphColours().title);
            g.setFont (TE::mono (10.0f, true));
            g.drawText ("NO SAMPLE LOADED", b.toNearestInt(), juce::Justification::centred, false);
            return;
        }

        // peak envelope: one min/max column per pixel
        const int cols = juce::jmax (8, (int) b.getWidth());
        g.setColour (Skins::current().graphColours().line);
        for (int x = 0; x < cols; ++x)
        {
            const int i0 = (int) ((double) x / cols * info.length), i1 = juce::jmin (info.length, juce::jmax (i0 + 1, (int) ((double) (x + 1) / cols * info.length)));
            float lo = 0.0f, hi = 0.0f;
            for (int i = i0; i < i1; ++i) { lo = juce::jmin (lo, info.data[i]); hi = juce::jmax (hi, info.data[i]); }
            const float y0 = cy - juce::jlimit (-1.0f, 1.0f, hi) * b.getHeight() * 0.5f, y1 = cy - juce::jlimit (-1.0f, 1.0f, lo) * b.getHeight() * 0.5f;
            g.fillRect (b.getX() + (float) x * b.getWidth() / (float) cols, y0, juce::jmax (1.0f, b.getWidth() / (float) cols), juce::jmax (1.0f, y1 - y0));
        }

        if (info.start > 0.001f)
        {
            const float sx = b.getX() + info.start * b.getWidth();
            g.setColour (Skins::current().graphColours().handle.withAlpha (0.55f));
            g.fillRect (juce::Rectangle<float> (b.getX(), b.getY(), sx - b.getX(), b.getHeight()));
            g.setColour (Skins::current().graphColours().line);
            g.fillRect (juce::Rectangle<float> (sx - 0.5f, b.getY(), 1.0f, b.getHeight()));
        }

        if (info.label.isNotEmpty())
        {
            g.setColour (Skins::current().graphColours().title);
            g.setFont (TE::mono (9.0f, true));
            g.drawText (info.label, getLocalBounds().reduced (8, 4).removeFromTop (12), juce::Justification::centredRight, false);
        }
    }

private:
    std::function<Info()> get;
    juce::String caption;
};

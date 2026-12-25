// Palette, type and drawing helpers shared by the whole interface.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"
#include <cmath>

namespace visor
{
namespace col
{
    const juce::Colour ground { 0xff0d0e0f }, plate { 0xff17191b }, line { 0xff5e6367 },
                       silver { 0xffd9dbdc }, bright { 0xfff4f5f5 }, dim { 0xff9a9fa3 };
}

constexpr float stroke = 2.0f;   // the one line weight

/** The heat ramp as used on controls: 0 blue, then pink, coral, orange, 1 yellow. */
inline juce::Colour heat (float t)
{
    static const juce::Colour c[] = { juce::Colour (0xff1f6e8c), juce::Colour (0xfff0467e), juce::Colour (0xffff6a4d),
                                      juce::Colour (0xffff9a3c), juce::Colour (0xffffd84a) };
    static const float at[] = { 0.0f, 0.32f, 0.55f, 0.76f, 1.0f };
    t = juce::jlimit (0.0f, 1.0f, t);
    int i = 1;
    while (i < 4 && t > at[i]) ++i;
    return c[i - 1].interpolatedWith (c[i], (t - at[i - 1]) / (at[i] - at[i - 1]));
}

/** Embedded file by its original name. */
inline const char* resource (const char* fileName, int& size)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == fileName)
            return BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

inline juce::Image image (const char* fileName)
{
    int size = 0;
    if (auto* data = resource (fileName, size))
        return juce::ImageFileFormat::loadFrom (data, (size_t) size);
    return {};
}

struct Faces
{
    Faces()
    {
        int n = 0;
        if (auto* d = resource ("VisorDisplay.ttf", n))               wide = juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
        if (auto* d = resource ("Archivo-Medium.ttf", n))            text = juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
    }
    juce::Typeface::Ptr wide, text;
};

/** Sizes are em sizes at the 1200 x 760 base size. */
inline juce::Font face (bool wide, float size)
{
    static juce::SharedResourcePointer<Faces> faces;
    auto ptr = wide ? faces->wide : faces->text;
    auto o = ptr != nullptr ? juce::FontOptions (ptr) : juce::FontOptions();
    return juce::Font (o.withPointHeight (size));
}
inline juce::Font display (float size) { return face (true, size); }    // names and values
inline juce::Font label (float size)   { return face (false, size); }   // everything small

inline float textWidth (const juce::Font& f, const juce::String& s)
{
    return juce::GlyphArrangement::getStringWidth (f, s);
}

/** The display face at the largest size up to maxSize that fits the width (never under 18). */
inline juce::Font fit (const juce::String& s, float maxSize, float width)
{
    const float w = textWidth (display (maxSize), s);
    return display (w <= width ? maxSize : juce::jmax (18.0f, maxSize * width / w));
}

inline void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, const juce::Font& f,
                  juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    juce::GlyphArrangement a;
    a.addLineOfText (f, s, 0.0f, 0.0f);
    const float w = a.getBoundingBox (0, -1, true).getWidth();
    float x = r.getX();
    if (j.testFlags (juce::Justification::horizontallyCentred)) x = r.getCentreX() - w * 0.5f;
    else if (j.testFlags (juce::Justification::right))          x = r.getRight() - w;
    // centre on the cap height so type of any size lines up optically
    const float baseline = r.getCentreY() + f.getHeightInPoints() * 0.35f;
    g.setColour (c);
    a.draw (g, juce::AffineTransform::translation (x, baseline));
}

/** Rectangle with 45 degree cuts: top-left, top-right, bottom-right, bottom-left. */
inline juce::Path cut (juce::Rectangle<float> r, float tl, float tr, float br, float bl)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + tl, r.getY());
    p.lineTo (r.getRight() - tr, r.getY());
    p.lineTo (r.getRight(), r.getY() + tr);
    p.lineTo (r.getRight(), r.getBottom() - br);
    p.lineTo (r.getRight() - br, r.getBottom());
    p.lineTo (r.getX() + bl, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - bl);
    p.lineTo (r.getX(), r.getY() + tl);
    p.closeSubPath();
    return p;
}

inline void strokePath (juce::Graphics& g, const juce::Path& p, float w = stroke)
{
    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
}

/** Popup menus in the same voice as the rest. */
struct MenuLook : juce::LookAndFeel_V4
{
    MenuLook()
    {
        setColour (juce::PopupMenu::backgroundColourId, col::plate);
        setColour (juce::PopupMenu::textColourId, col::silver);
    }
    juce::Font getPopupMenuFont() override { return label (15.0f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (col::plate);
        g.setColour (col::silver);
        g.drawRect (juce::Rectangle<float> (0, 0, (float) w, (float) h), stroke);
    }
    void getIdealPopupMenuItemSize (const juce::String&, bool sep, int, int& w, int& h) override
    {
        w = 140; h = sep ? 8 : 24;
    }
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& r, const juce::String& s) override
    {
        text (g, s, r.toFloat().withTrimmedLeft (12), label (12.0f), col::dim);
    }
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool highlighted,
                            bool ticked, bool, const juce::String& s, const juce::String&, const juce::Drawable*, const juce::Colour*) override
    {
        auto r = area.toFloat().reduced (4.0f, 1.0f);
        if (sep) { g.setColour (col::line); g.fillRect (r.withSizeKeepingCentre (r.getWidth(), 1.0f)); return; }
        if (highlighted && active) { g.setColour (col::bright); g.fillPath (cut (r, 0, 7, 0, 0)); }
        else if (ticked)           { g.setColour (col::bright); strokePath (g, cut (r.reduced (1.0f), 0, 7, 0, 0)); }
        text (g, s, r.withTrimmedLeft (8.0f), label (15.0f), highlighted && active ? col::ground : col::silver);
    }
};
} // namespace visor

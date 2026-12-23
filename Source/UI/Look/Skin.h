#pragma once
#include "../TELookAndFeel.h"
#include "Letters.h"
#include "Character.h"

// Menus, hover help and the in-place text field of the new look: black, a 2 px edge in the character's colour, the text cut
// in its pale tint. Everything else is drawn by the scene, so the controls themselves never paint.
namespace Look
{
    inline juce::Colour colourOf (uint32_t argb) { return juce::Colour (argb); }

    // a word in the text cut, for the few things the message thread draws itself
    inline void drawCut (juce::Graphics& g, const juce::String& s, float x, float baseline, float h, juce::Colour colour)
    {
        const float k = h / 100.0f;
        juce::Path pen;
        juce::PathStrokeType ((h < 9.0f ? 16.5f : 19.0f) * k, juce::PathStrokeType::curved, juce::PathStrokeType::butt)
            .createStrokedPath (pen, Letters::get().textSkeleton (s), juce::AffineTransform::scale (k).translated (x, baseline - h), 2.0f);
        g.setColour (colour);
        g.fillPath (pen);
    }

    class Skin : public TELookAndFeel
    {
    public:
        static constexpr float kText = 9.6f;
        static constexpr int kRow = 20, kPad = 12;

        void setPalette (const Palette& p)
        {
            pal = p;
            setColour (juce::PopupMenu::backgroundColourId, colourOf (kBlack));
            setColour (juce::TextEditor::backgroundColourId, colourOf (kBlack));
            setColour (juce::TextEditor::textColourId, colourOf (p.p));
            setColour (juce::TextEditor::highlightColourId, colourOf (p.c));
            setColour (juce::TextEditor::highlightedTextColourId, colourOf (kBlack));
            setColour (juce::TextEditor::outlineColourId, colourOf (p.c));
            setColour (juce::TextEditor::focusedOutlineColourId, colourOf (p.c));
            setColour (juce::CaretComponent::caretColourId, colourOf (p.s));
        }

        void drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&) override { menuGround (g, w, h); }
        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override { menuGround (g, w, h); }
        int getPopupMenuBorderSize() override { return 3; }
        int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return 3; }

        void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& idealWidth, int& idealHeight) override
        {
            idealWidth = isSeparator ? 40 : juce::roundToInt (Letters::get().textWidth (text, kText)) + 2 * kPad + 18;
            idealHeight = isSeparator ? 7 : kRow;
        }
        void getIdealPopupMenuItemSizeWithOptions (const juce::String& t, bool sep, int standard, int& w, int& h, const juce::PopupMenu::Options&) override
        {
            getIdealPopupMenuItemSize (t, sep, standard, w, h);
        }

        void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                bool hasSubMenu, const juce::String& text, const juce::String&, const juce::Drawable*, const juce::Colour*) override
        {
            if (isSeparator)
            {
                g.setColour (colourOf (pal.d));
                g.fillRect (area.getX() + kPad, area.getCentreY() - 1, area.getWidth() - 2 * kPad, 2);
                return;
            }
            const bool lit = isHighlighted && isActive;
            if (lit) { g.setColour (colourOf (pal.c)); g.fillRect (area); }
            const auto ink = lit ? colourOf (kBlack) : isTicked ? colourOf (pal.s) : colourOf (pal.p).withAlpha (isActive ? 1.0f : 0.35f);
            const auto shown = fitText (text, (float) area.getWidth() - 2.0f * kPad - 8.0f, [] (const juce::String& s) { return Letters::get().textWidth (s, kText); });
            drawCut (g, shown, (float) (area.getX() + kPad), (float) area.getCentreY() + kText * 0.5f, kText, ink);
            if (isTicked) { g.setColour (ink); g.fillRect (area.getX() + 3, area.getCentreY() - 2, 4, 4); }
            if (hasSubMenu)
            {
                juce::Path t;
                const float x = (float) area.getRight() - 12.0f, y = (float) area.getCentreY();
                t.addTriangle (x, y - 4.5f, x + 6.0f, y, x, y + 4.5f);
                g.setColour (ink);
                g.fillPath (t);
            }
        }
        void drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool highlighted, const juce::PopupMenu::Item& item,
                                           const juce::PopupMenu::Options&) override
        {
            drawPopupMenuItem (g, area, item.isSeparator, item.isEnabled, highlighted, item.isTicked, item.subMenu != nullptr, item.text, {}, nullptr, nullptr);
        }

        void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
        {
            drawCut (g, name, (float) (area.getX() + kPad), (float) area.getCentreY() + 4.0f, 8.0f, colourOf (pal.c));
        }
        void drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name, const juce::PopupMenu::Options&) override
        {
            drawPopupMenuSectionHeader (g, area, name);
        }

        void drawPopupMenuUpDownArrow (juce::Graphics& g, int w, int h, bool isScrollUp) override
        {
            g.setColour (colourOf (kBlack));
            g.fillRect (0, 0, w, h);
            juce::Path t;
            const float x = (float) w * 0.5f, y = (float) h * 0.5f, d = isScrollUp ? -1.0f : 1.0f;
            t.addTriangle (x - 6.0f, y - 3.0f * d, x + 6.0f, y - 3.0f * d, x, y + 4.0f * d);
            g.setColour (colourOf (pal.c));
            g.fillPath (t);
        }
        void drawPopupMenuUpDownArrowWithOptions (juce::Graphics& g, int w, int h, bool up, const juce::PopupMenu::Options&) override { drawPopupMenuUpDownArrow (g, w, h, up); }
        void drawPopupMenuColumnSeparatorWithOptions (juce::Graphics& g, const juce::Rectangle<int>& r, const juce::PopupMenu::Options&) override
        {
            g.setColour (colourOf (pal.d));
            g.fillRect (r.getCentreX(), r.getY() + 4, 1, r.getHeight() - 8);
        }
        int getPopupMenuColumnSeparatorWidthWithOptions (const juce::PopupMenu::Options&) override { return 5; }

        // ---- hover help: wrapped lines of the text cut
        static juce::StringArray wrap (const juce::String& text, float width)
        {
            juce::StringArray lines, words = juce::StringArray::fromTokens (text, " \n", "");
            juce::String line;
            for (const auto& word : words)
            {
                const auto longer = line.isEmpty() ? word : line + " " + word;
                if (line.isNotEmpty() && Letters::get().textWidth (longer, 8.6f) > width) { lines.add (line); line = word; }
                else line = longer;
            }
            if (line.isNotEmpty()) lines.add (line);
            return lines;
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            const auto lines = wrap (text, 250.0f);
            float w = 0;
            for (const auto& l : lines) w = juce::jmax (w, Letters::get().textWidth (l, 8.6f));
            const int width = juce::roundToInt (w) + 22, height = lines.size() * 15 + 13;
            return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - width - 12 : pos.x + 18,
                                         pos.y > parent.getCentreY() ? pos.y - height - 6 : pos.y + 22, width, height).constrainedWithin (parent);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
        {
            menuGround (g, w, h);
            float y = 17.0f;
            for (const auto& l : wrap (text, 250.0f)) { drawCut (g, l, 11.0f, y, 8.6f, colourOf (pal.p)); y += 15.0f; }
        }

        Palette pal;

    private:
        void menuGround (juce::Graphics& g, int w, int h)
        {
            g.fillAll (colourOf (kBlack));
            g.setColour (colourOf (pal.d));
            g.drawRect (0, 0, w, h, 1);
            g.setColour (colourOf (pal.c));
            g.fillRect (0, 0, w, 2);
        }
    };
}

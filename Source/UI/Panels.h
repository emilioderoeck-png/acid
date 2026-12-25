// Preset block, preset browser, notes plate and the details view.
#pragma once
#include "Theme.h"
#include "Controls.h"
#include "PluginProcessor.h"

namespace visor
{
/** A button that draws itself with a lambda. */
class Hit : public juce::Button
{
public:
    Hit() : juce::Button ({}) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void (juce::Graphics&, juce::Rectangle<float>, bool hot, bool down)> draw;
    std::function<void()> context;
    juce::String help;
    HelpFn showHelp;

    void name (const juce::String& title, const juce::String& helpText, HelpFn h)
    {
        setTitle (title); setName (title); setDescription (helpText); setHelpText (helpText);
        help = helpText; showHelp = std::move (h);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        if (draw) draw (g, getLocalBounds().toFloat(), over || hasKeyboardFocus (false), down);
    }
    void mouseEnter (const juce::MouseEvent& e) override { juce::Button::mouseEnter (e); if (showHelp) showHelp (help); }
    void mouseExit (const juce::MouseEvent& e) override  { juce::Button::mouseExit (e); if (showHelp) showHelp ({}); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && context) { context(); return; }
        juce::Button::mouseDown (e);
    }
};

inline const juce::String noteName (int pc)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((pc % 12) + 12) % 12];
}

inline void setChoice (juce::AudioProcessorValueTreeState& s, const juce::String& id, int index)
{
    if (auto* p = s.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        p->endChangeGesture();
    }
}
inline int getChoice (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    if (auto* p = s.getParameter (id)) return juce::roundToInt (p->convertFrom0to1 (p->getValue()));
    return 0;
}

// ================================================================ preset block
class PresetBlock : public juce::Component
{
public:
    // placed at (890, 14, 282, 172)
    PresetBlock (HelpFn h)
    {
        bar.name ("Sound list", "Click to see every sound.", h);
        prev.name ("Previous sound", "Previous sound.", h);
        next.name ("Next sound", "Next sound.", h);
        bar.draw = [this] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
        {
            g.setColour (hot ? juce::Colours::white : col::bright);
            g.fillPath (cut (r, 0, 0, 16, 0));
            const juce::String s (visorPresets[index].name);
            text (g, s, r.withTrimmedLeft (12), fit (s, 27.0f, r.getWidth() - 46.0f), col::ground);
            // chevron: points up while the list is open
            juce::Path c;
            const float x = r.getRight() - 18, y = r.getCentreY(), d = listOpen ? -1.f : 1.f;
            c.startNewSubPath (x - 7, y - 3.5f * d); c.lineTo (x, y + 3.5f * d); c.lineTo (x + 7, y - 3.5f * d);
            g.setColour (col::ground);
            strokePath (g, c, 3.0f);
        };
        auto arrow = [] (float dir)
        {
            return [dir] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool down)
            {
                const auto shape = cut (r.reduced (1.f), 0, dir > 0 ? 10.f : 0.f, dir < 0 ? 10.f : 0.f, 0);
                g.setColour (hot ? col::bright : col::line);
                if (down) g.fillPath (shape); else strokePath (g, shape);
                juce::Path p;
                const float x = r.getCentreX(), y = r.getCentreY();
                p.startNewSubPath (x - 7, y + 3.5f * dir); p.lineTo (x, y - 3.5f * dir); p.lineTo (x + 7, y + 3.5f * dir);
                g.setColour (down ? col::ground : col::bright);
                strokePath (g, p, 3.0f);
            };
        };
        // the list runs downwards: up goes back, down goes on
        prev.draw = arrow (1.f);
        next.draw = arrow (-1.f);
        for (auto* b : { &bar, &prev, &next }) addAndMakeVisible (b);
        prev.setBounds (240, 10, 40, 38);
        next.setBounds (240, 54, 40, 38);
        bar.setBounds (0, 104, 282, 46);
    }

    void update (int newIndex, bool newModified, bool open)
    {
        newIndex = juce::jlimit (0, numVisorPresets - 1, newIndex);
        if (newIndex != index || newModified != modified || open != listOpen)
        {
            index = newIndex; modified = newModified; listOpen = open;
            bar.setTitle ("Sound " + juce::String (index + 1) + ", " + visorPresets[index].name + ". Open sound list");
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto number = juce::String (index + 1).paddedLeft ('0', 2);
        text (g, number, { -3, 10, 236, 82 }, fit (number, 116.0f, 228.0f), col::bright);
        const juce::String blurb (modified ? "You have changed this sound." : visorPresets[index].blurb);
        text (g, blurb, { 0, 154, 282, 18 }, label (14.0f), col::silver);
    }

    Hit bar, prev, next;

private:
    int index = 0;
    bool modified = false, listOpen = false;
};

// ================================================================ preset browser
class Browser : public juce::Component
{
public:
    // placed at (24, 196, 1152, 450)
    Browser (HelpFn h)
    {
        setTitle ("Sound list");
        setWantsKeyboardFocus (true);
        static const char* order[] = { "Chords", "Lead", "Bass", "Rhythm", "Space", "Strange" };
        for (auto* o : order) groups.add (o);
        for (int i = 0; i < numVisorPresets; ++i) groups.addIfNotAlreadyThere (visorPresets[i].group);

        std::vector<int> rows ((size_t) groups.size(), 0);
        for (int i = 0; i < numVisorPresets; ++i)
        {
            const int gi = groups.indexOf (visorPresets[i].group);
            auto* b = items.add (new Hit());
            b->name (visorPresets[i].name, visorPresets[i].blurb, h);
            b->draw = [this, i] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
            {
                const bool on = i == current;
                if (on)       { g.setColour (col::bright); g.fillPath (cut (r, 0, 0, 14, 0)); }
                else if (hot) { g.setColour (col::bright); strokePath (g, cut (r.reduced (1.f), 0, 0, 14, 0)); }
                text (g, visorPresets[i].name, r.withTrimmedLeft (12), fit (visorPresets[i].name, 26.0f, 326.0f), on ? col::ground : hot ? col::bright : col::silver);
            };
            b->onClick = [this, i] { if (pick) pick (i); };
            b->setBounds (30 + (gi % 3) * 372, (gi < 3 ? 102 : 268) + rows[(size_t) gi]++ * 36, 348, 36);
            addAndMakeVisible (b);
        }
        closeButton.name ("Close sound list", "Close the list.", h);
        closeButton.draw = [] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
        {
            g.setColour (hot ? col::bright : col::line);
            if (hot) g.fillPath (cut (r, 0, 10, 0, 0)); else strokePath (g, cut (r.reduced (1.f), 0, 10, 0, 0));
            text (g, "Close", r, label (15.0f), hot ? col::ground : col::bright, juce::Justification::horizontallyCentred);
        };
        closeButton.onClick = [this] { if (close) close(); };
        closeButton.setBounds (1152 - 30 - 90, 18, 90, 32);
        addAndMakeVisible (closeButton);
    }

    std::function<void (int)> pick;
    std::function<void()> close;

    void setCurrent (int i) { if (i != current) { current = i; repaint(); } }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { if (close) close(); return true; }
        if (k == juce::KeyPress::downKey) { if (pick) pick ((current + 1) % numVisorPresets); return true; }
        if (k == juce::KeyPress::upKey)   { if (pick) pick ((current + numVisorPresets - 1) % numVisorPresets); return true; }
        return false;
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        const auto shape = cut (r, 0, 48, 0, 0);
        g.setColour (col::ground);
        g.fillPath (shape);
        g.setColour (col::silver);
        strokePath (g, shape);
        text (g, "Sounds", { 42, 14, 300, 44 }, display (40.0f), col::bright);
        text (g, "Click one to load it. Your key and chords stay as they are.", { 256, 20, 600, 34 }, label (15.0f), col::dim);

        for (int gi = 0; gi < groups.size(); ++gi)
        {
            const float x = 30.f + (float) (gi % 3) * 372.f, y = gi < 3 ? 70.f : 236.f;
            text (g, groups[gi], { x + 12, y, 250, 20 }, display (18.0f), col::dim);
            g.setColour (col::line);
            g.fillRect (x, y + 24.f, 348.f, stroke);
            g.fillEllipse (x + 344.f, y + 21.f, 8.f, 8.f);
        }
    }

private:
    juce::StringArray groups;
    juce::OwnedArray<Hit> items;
    Hit closeButton;
    int current = 0;
};

// ================================================================ notes plate
class NotesPlate : public juce::Component
{
public:
    // placed at (30, 650, 1140, 86)
    static constexpr float H = 86.f;

    NotesPlate (VisorProcessor& p, HelpFn h) : proc (p), state (p.apvts), showHelp (h)
    {
        static const char* modeText[] = { "Follow voice", "Chords", "Keys" };
        static const char* modeHelp[] = { "The robot sings the notes you sing, in your key.",
                                          "You talk or sing, the chord pads play the notes, in time with the song.",
                                          "Play the notes on your MIDI keyboard." };
        const int nModes = VisorProcessor::isKeys ? 3 : 2;
        for (int i = 0; i < nModes; ++i)
        {
            auto* b = modes.add (new Hit());
            b->name (modeText[i], modeHelp[i], h);
            const float mh = nModes == 3 ? 25.f : 34.f;
            b->setBounds (8, (int) (43.f - mh * (float) nModes / 2.f + (float) i * mh), 178, (int) mh);
            b->draw = [this, i, nModes] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
            {
                const bool on = mode == i;
                if (on) { g.setColour (col::bright); g.fillPath (juce::Path (pill (r.reduced (0, 1.f), i == 0, i == nModes - 1))); }
                text (g, modeText[i], r.withTrimmedLeft (22.f), fit (modeText[i], nModes == 3 ? 18.0f : 19.0f, 150.0f),
                      on ? col::ground : hot ? col::bright : col::dim);
            };
            b->onClick = [this, i] { setChoice (state, "noteMode", i); refresh (lastLive, true); };
            addAndMakeVisible (b);
        }

        // key and scale
        keyB.name ("Key", "The key of your song. Notes are kept inside it.", h);
        scaleB.name ("Scale", "Major, minor... Any note lets every semitone through.", h);
        auto word = [this] (bool isKey)
        {
            return [this, isKey] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
            {
                const auto s = isKey ? noteName (key) : state.getParameter ("scale")->getCurrentValueAsText();
                const auto f = isKey ? display (24.0f) : label (s.length() > 12 ? 14.0f : 16.0f);
                text (g, s, r, f, col::bright);
                g.setColour (hot ? col::bright : col::line);
                g.fillRect (r.getX(), r.getBottom() - 2.f, r.getWidth() - 4.f, stroke);
            };
        };
        keyB.draw = word (true);
        scaleB.draw = word (false);
        keyB.onClick = [this] { choiceMenu (keyB, "key", visorparams::keyNames()); };
        scaleB.onClick = [this] { choiceMenu (scaleB, "scale", visorparams::scaleNames()); };
        keyB.setBounds (216, 21, 52, 29);
        scaleB.setBounds (278, 21, 142, 29);
        addAndMakeVisible (keyB);
        addAndMakeVisible (scaleB);

        findB.name ("Find key", "Sing for a few seconds and VISOR works out your key. Click to use it.", h);
        findB.draw = [this] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
        {
            const auto shape = cut (r.reduced (1.f), 0, 10, 0, 0);
            const bool offer = detKey >= 0 && (detKey != key || detScale != scale);
            juce::String s = "Find key";
            if (offer) s = "Set " + noteName (detKey) + (detScale == 2 ? " minor" : " major");
            else if (detKey >= 0) s = "Key fits your voice";
            else if (listening) s = "Listening...";
            if (offer)
            {
                g.setGradientFill (juce::ColourGradient (heat (0.55f), r.getX(), 0, heat (1.f), r.getRight(), 0, false));
                g.fillPath (cut (r, 0, 10, 0, 0));
                if (hot) { g.setColour (col::bright); strokePath (g, shape); }
            }
            else
            {
                g.setColour (hot ? col::bright : col::line);
                strokePath (g, shape);
            }
            text (g, s, r, offer ? fit (s, 18.0f, r.getWidth() - 12.0f) : label (15.0f), offer ? col::ground : col::silver, juce::Justification::horizontallyCentred);
        };
        findB.onClick = [this]
        {
            if (detKey >= 0 && (detKey != key || detScale != scale))
            {
                setChoice (state, "scale", detScale);
                setChoice (state, "key", detKey);
            }
            else
            {
                proc.resetKeyDetection();
                listening = true;
            }
            refresh (lastLive, true);
        };
        findB.setBounds (216, 53, 204, 27);
        addAndMakeVisible (findB);

        // chord pads
        for (int i = 0; i < 4; ++i)
        {
            auto* b = pads.add (new Hit());
            auto* c = carets.add (new Hit());
            b->name ("Chord pad " + juce::String (i + 1), "Click to select this chord. Use the arrow to change it.", h);
            c->name ("Edit chord " + juce::String (i + 1), "Change this chord.", h);
            b->setBounds (444 + i * 118, 9, 112, 68);
            c->setBounds (444 + i * 118 + 82, 56, 28, 20);
            b->draw = [this, i] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
            {
                const bool playing = i == activePad;
                const auto shape = cut (r.reduced (1.f), 0, 14, 0, 0);
                if (playing) { g.setColour (col::bright); g.fillPath (cut (r, 0, 14, 0, 0)); }
                else
                {
                    g.setColour (col::ground); g.fillPath (shape);
                    g.setColour (hot ? col::bright : col::line); strokePath (g, shape);
                }
                const auto name = chordName (i);
                text (g, name, r.withTrimmedBottom (13), fit (name, 58.0f, 100.0f),
                      playing ? col::ground : col::bright, juce::Justification::horizontallyCentred);
            };
            c->draw = [this, i] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
            {
                juce::Path tri;
                const float x = r.getCentreX(), y = r.getCentreY();
                tri.addTriangle (x - 6, y - 3, x + 6, y - 3, x, y + 4);
                g.setColour (i == activePad ? col::ground.withAlpha (hot ? 1.f : 0.65f) : hot ? col::bright : col::dim);
                g.fillPath (tri);
            };
            b->onClick = [this, i] { setChoice (state, "pad", i); refresh (lastLive, true); };
            b->context = [this, i] { padMenu (i); };
            c->onClick = [this, i] { padMenu (i); };
            addAndMakeVisible (b);
            addAndMakeVisible (c);
        }
        lenB.name ("Chord length", "How long each chord lasts. Hold keeps the one you click.", h);
        lenB.draw = [this] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
        {
            text (g, "Change every", { r.getX() + 2, r.getY() + 6, 90, 18 }, label (13.0f), col::dim);
            const auto s = padLen == 0 ? juce::String ("Hold") : padLen == 1 ? juce::String ("Half bar")
                         : padLen == 2 ? juce::String ("One bar") : juce::String ("Two bars");
            text (g, s, { r.getX() + 2, r.getY() + 28, 94, 24 }, fit (s, 18.0f, 92.0f), col::bright);
            g.setColour (hot ? col::bright : col::line);
            g.fillRect (r.getX() + 2, r.getY() + 55, r.getWidth() - 8, stroke);
        };
        lenB.onClick = [this] { choiceMenu (lenB, "padLen", { "Hold", "Half bar", "One bar", "Two bars" }); };
        lenB.setBounds (916, 10, 96, 66);
        addAndMakeVisible (lenB);

        detailsB.name ("Details", "More controls: synth, robot and voice level.", h);
        detailsB.draw = [this] (juce::Graphics& g, juce::Rectangle<float> r, bool hot, bool)
        {
            const auto shape = cut (r.reduced (1.f), 0, 36, 0, 0);
            if (detailsOpen) { g.setColour (col::bright); g.fillPath (cut (r, 0, 37, 0, 0)); }
            else { g.setColour (hot ? col::bright : col::silver); strokePath (g, shape); }
            text (g, detailsOpen ? "Done" : "Details", r.withTrimmedTop (16), fit ("Details", 19.0f, r.getWidth() - 28.0f), detailsOpen ? col::ground : col::bright,
                  juce::Justification::horizontallyCentred);
        };
        detailsB.setBounds (1022, 12, 108, 62);
        addAndMakeVisible (detailsB);
    }

    Hit detailsB;
    bool detailsOpen = false;
    juce::Component* menuHost = nullptr;

    void refresh (const Live& live, bool force = false)
    {
        lastLive = live;
        const int m = getChoice (state, "noteMode"), k = getChoice (state, "key"), s = getChoice (state, "scale");
        const int len = getChoice (state, "padLen"), sel = getChoice (state, "pad");
        const int act = len == 0 ? sel : juce::jlimit (0, 3, live.activePad);
        juce::int64 sig = 17;
        auto mix = [&sig] (int v) { sig = sig * 131 + v + 2; };
        for (int v : { m, k, s, len, sel, act, live.detKey, live.detScale, (int) detailsOpen }) mix (v);
        for (int i = 0; i < 4; ++i) { mix (getChoice (state, "padRoot" + juce::String (i + 1))); mix (getChoice (state, "padType" + juce::String (i + 1))); }
        int held = -1;
        if (m != 1)
        {
            for (int n : live.notes) mix (n);
            const bool singing = live.pitch > 1.f && live.silentFor < 0.4;
            held = singing ? juce::roundToInt (live.pitch) : -1;
            mix (held);
        }
        if (live.detKey >= 0) listening = false;
        mix ((int) listening);
        if (sig == signature && ! force) return;
        signature = sig;
        mode = m; key = k; scale = s; padLen = len; activePad = act;
        detKey = live.detKey; detScale = live.detScale; sung = held;
        keyB.setVisible (scale != 0);
        scaleB.setBounds (scale == 0 ? 216 : 278, 21, scale == 0 ? 204 : 142, 29);
        for (auto* p : pads)   p->setVisible (mode == 1);
        for (auto* c : carets) c->setVisible (mode == 1);
        lenB.setVisible (mode == 1);
        for (int i = 0; i < 4; ++i) pads[i]->setTitle ("Chord pad " + juce::String (i + 1) + ", " + chordName (i));
        repaint();
        for (auto* c : getChildren()) c->repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // one plate: round at the left, sliced at 45 degrees at the right
        juce::Path p;
        const float r = (H - 2.f) * 0.5f, W = (float) getWidth();
        p.startNewSubPath (1 + r, 1);
        p.lineTo (W - 40, 1);
        p.lineTo (W - 1, 40);
        p.lineTo (W - 1, H - 1);
        p.lineTo (1 + r, H - 1);
        p.addCentredArc (1 + r, H * 0.5f, r, r, 0, juce::MathConstants<float>::pi, juce::MathConstants<float>::twoPi);
        p.closeSubPath();
        g.setColour (col::plate);
        g.fillPath (p);
        g.setColour (col::line);
        strokePath (g, p);

        // connector dividers
        for (float x : { 196.f, 431.f, 1014.f })
        {
            g.fillRect (x, 14.f, stroke, H - 28.f);
            g.fillEllipse (x - 2.f, 11.f, 6.f, 6.f);
            g.fillEllipse (x - 2.f, H - 17.f, 6.f, 6.f);
        }

        text (g, "Key", { 216, 6, 80, 16 }, label (13.0f), col::dim);

        if (mode == 0)
        {
            text (g, "You sing", { 448, 8, 110, 18 }, label (13.0f), col::dim);
            if (sung >= 0)
                text (g, noteName (sung) + juce::String (sung / 12 - 2), { 448, 32, 112, 44 }, display (40.0f), col::bright);
            else
            {
                g.setColour (col::line);
                g.fillRect (450.f, 56.f, 30.f, 5.f);
            }
            text (g, "Robot sings", { 560, 8, 110, 18 }, label (13.0f), col::dim);
            keyboard (g, { 562.f, 30.f, 440.f, 48.f });
        }
        else if (mode == 2)
        {
            text (g, "Choose your vocal in Logic's Side Chain menu", { 448, 8, 570, 18 }, label (14.0f), col::bright);
            keyboard (g, { 448.f, 30.f, 554.f, 48.f });
        }
    }

private:
    static juce::Path pill (juce::Rectangle<float> r, bool first, bool last)
    {
        // the selected segment follows the plate's round end
        juce::Path p;
        const float big = r.getHeight() * 0.5f, small = 3.f;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth() * 0.6f, r.getHeight(), first ? big : small, small,
                               true, false, true, false);
        juce::ignoreUnused (last);
        juce::Path q;
        q.startNewSubPath (r.getX() + big, r.getY());
        q.lineTo (r.getRight() - 10, r.getY());
        q.lineTo (r.getRight(), r.getY() + 10);
        q.lineTo (r.getRight(), r.getBottom());
        q.lineTo (r.getX() + big, r.getBottom());
        q.addCentredArc (r.getX() + big, r.getCentreY(), big, big, 0, juce::MathConstants<float>::pi, juce::MathConstants<float>::twoPi);
        q.closeSubPath();
        return q;
    }

    juce::String chordName (int i) const
    {
        static const char* suffix[] = { "", "m", "7", "maj7", "m7", "sus4", "5", "m9" };
        return noteName (getChoice (state, "padRoot" + juce::String (i + 1)))
             + suffix[juce::jlimit (0, 7, getChoice (state, "padType" + juce::String (i + 1)))];
    }

    void choiceMenu (juce::Component& target, const juce::String& id, const juce::StringArray& names)
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        const int current = getChoice (state, id);
        for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, i == current);
        juce::Component::SafePointer<NotesPlate> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target).withParentComponent (menuHost),
                         [safe, id] (int r) { if (safe != nullptr && r > 0) { setChoice (safe->state, id, r - 1); safe->refresh (safe->lastLive, true); } });
    }

    void padMenu (int pad)
    {
        const auto rootId = "padRoot" + juce::String (pad + 1), typeId = "padType" + juce::String (pad + 1);
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        m.addSectionHeader ("Root");
        const auto roots = visorparams::keyNames();
        for (int i = 0; i < 12; ++i) m.addItem (100 + i, roots[i], true, i == getChoice (state, rootId));
        m.addColumnBreak();
        m.addSectionHeader ("Chord");
        static const char* types[] = { "Major", "Minor", "7th", "Major 7th", "Minor 7th", "Sus 4", "Power", "Minor 9th" };
        for (int i = 0; i < 8; ++i) m.addItem (200 + i, types[i], true, i == getChoice (state, typeId));
        juce::Component::SafePointer<NotesPlate> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pads[pad]).withParentComponent (menuHost),
                         [safe, rootId, typeId] (int r)
                         {
                             if (safe == nullptr || r <= 0) return;
                             if (r >= 200) setChoice (safe->state, typeId, r - 200);
                             else          setChoice (safe->state, rootId, r - 100);
                             safe->refresh (safe->lastLive, true);
                         });
    }

    void keyboard (juce::Graphics& g, juce::Rectangle<float> area)
    {
        constexpr int low = 36, octaves = 4;   // C1 .. B4 in Logic's numbering
        bool on[octaves * 12] = {};
        if (lastLive.silentFor < 1.0 || mode == 2)
            for (int n : lastLive.notes)
                if (n >= 0)
                {
                    int m = n;
                    while (m < low) m += 12;
                    while (m >= low + octaves * 12) m -= 12;
                    on[m - low] = true;
                }
        const float ww = area.getWidth() / (7.f * octaves);
        static const int whiteStep[7] = { 0, 2, 4, 5, 7, 9, 11 };
        auto colourFor = [] (int i) { return heat (0.3f + 0.7f * (float) i / (octaves * 12 - 1)); };
        for (int o = 0; o < octaves; ++o)
            for (int w = 0; w < 7; ++w)
            {
                const int i = o * 12 + whiteStep[w];
                const juce::Rectangle<float> key_ (area.getX() + ww * (float) (o * 7 + w), area.getY(), ww - 2.f, area.getHeight());
                g.setColour (on[i] ? colourFor (i) : col::silver.withAlpha (0.82f));
                g.fillRect (key_);
            }
        for (int o = 0; o < octaves; ++o)
            for (int w : { 0, 1, 3, 4, 5 })
            {
                const int i = o * 12 + whiteStep[w] + 1;
                const juce::Rectangle<float> key_ (area.getX() + ww * (float) (o * 7 + w + 1) - ww * 0.36f - 1.f, area.getY(),
                                                   ww * 0.72f, area.getHeight() * 0.58f);
                g.setColour (col::plate);
                g.fillRect (key_.withTrimmedTop (0).expanded (2.f, 0).withTrimmedBottom (-2.f));
                g.setColour (on[i] ? colourFor (i) : col::ground);
                g.fillRect (key_);
            }
    }

    VisorProcessor& proc;
    juce::AudioProcessorValueTreeState& state;
    HelpFn showHelp;
    juce::OwnedArray<Hit> modes, pads, carets;
    Hit keyB, scaleB, findB, lenB;
    Live lastLive;
    juce::int64 signature = 0;
    int mode = 0, key = 0, scale = 0, padLen = 2, activePad = 0, detKey = -1, detScale = -1, sung = -1;
    bool listening = false;
};

// ================================================================ details: synth, robot, voice
class DetailsPanel : public juce::Component
{
public:
    // placed at (306, 492, 662, 154)
    DetailsPanel (juce::AudioProcessorValueTreeState& s, HelpFn h)
    {
        setTitle ("Details");
        struct Spec { const char* id; const char* name; const char* help; bool list; };
        static const Spec specs[] = {
            { "wave",   "Wave",   "The robot's raw tone.", true },
            { "detune", "Detune", "Spreads the oscillators apart for width.", false },
            { "sub",    "Sub",    "Adds a low note an octave down.", false },
            { "octave", "Octave", "Moves the robot up or down.", true },
            { "glide",  "Glide",  "Slides between notes instead of jumping.", false },
            { "stack",  "Stack",  "How many notes the robot sings at once.", true },
            { "bands",  "Bands",  "Fewer is grittier, more is clearer.", true },
            { "smear",  "Smear",  "Lets the words ring on and blur.", false },
            { "snap",   "Snap",   "100 is hard robot pitch, 0 keeps your own.", false },
            { "chop",   "Chop",   "Gates the voice in time while the song plays.", true },
            { "inDb",   "Input",  "Trim the voice coming in. VISOR already levels it.", false } };
        for (int i = 0; i < (int) juce::numElementsInArray (specs); ++i)
        {
            const auto& sp = specs[i];
            auto* param = s.getParameter (sp.id);
            auto* d = controls.add (new Detail (*param, sp.name, sp.help, h));
            if (sp.list)
            {
                const juce::String id (sp.id);
                if (id == "octave") d->choices = { "-2", "-1", "0", "+1", "+2" };
                else                d->choices = param->getAllValueStrings();
            }
            d->setBounds (102 + (i % 5) * 112, (i / 5) * 53, 108, 48);
            addAndMakeVisible (d);
        }
        auto* glide = controls[4];
        juce::ignoreUnused (glide);
        controls[1]->format = [] (float v) { return juce::String (juce::roundToInt (v * 30.f)) + " cents"; };
        controls[3]->format = [] (float v) { const int o = juce::roundToInt (v); return (o > 0 ? "+" : "") + juce::String (o); };
    }

    void poll (const Live& l) { for (auto* c : controls) c->poll (l); }

    void paint (juce::Graphics& g) override
    {
        static const char* rows[] = { "Synth", "Robot", "Voice" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = (float) i * 53.f;
            text (g, rows[i], { 0, y + 9, 92, 28 }, display (21.0f), col::bright);
            g.setColour (col::line);
            g.fillRect (0.f, y + 41.f, 82.f, stroke);
        }
        text (g, "VISOR levels your voice for you.", { 214, 126, 440, 18 }, label (14.0f), col::dim);
    }

    juce::OwnedArray<Detail> controls;
};
} // namespace visor

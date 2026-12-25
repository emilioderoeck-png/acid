// VISOR interface: a 1200 x 760 canvas scaled as one piece.
#include "PluginEditor.h"
#include "UI/Theme.h"
#include "UI/Controls.h"
#include "UI/Hero.h"
#include "UI/Logo.h"
#include "UI/Panels.h"

namespace
{
constexpr int baseW = 1200, baseH = 760;
}

struct VisorEditor::Impl
{
    struct Canvas : juce::Component
    {
        Canvas() { setOpaque (true); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (visor::col::ground);
            // the one fixed place for plain explanations
            visor::text (g, help.isNotEmpty() ? help : juce::String ("Drag up or down to change. Double-click to reset."),
                         { 40, 739, 1060, 20 }, visor::label (13.5f), help.isNotEmpty() ? visor::col::bright : visor::col::dim);
        }
        void mouseDown (const juce::MouseEvent&) override { if (clicked) clicked(); }
        void setHelp (const juce::String& s) { if (s != help) { help = s; repaint (0, 736, baseW, 24); } }
        juce::String help;
        std::function<void()> clicked;
    };

    Impl (VisorEditor& e, VisorProcessor& p)
        : editor (e), proc (p),
          helpFn ([this] (const juce::String& s) { canvas.setHelp (s); }),
          preset (helpFn), browser (helpFn), plate (p, helpFn), details (p.apvts, helpFn)
    {
        canvas.setLookAndFeel (&menus);
        canvas.setBounds (0, 0, baseW, baseH);
        editor.addAndMakeVisible (canvas);

        canvas.addAndMakeVisible (hero);
        canvas.addAndMakeVisible (logo);

        auto param = [this] (const char* id) -> juce::RangedAudioParameter& { return *proc.apvts.getParameter (id); };
        talk = std::make_unique<visor::TalkLens> (param ("talk"), "Talk",
                   "Left is a classic vocoder, right is a talkbox that sounds like a talking instrument.", helpFn);
        add (*talk, 28, 390, 260, 262);

        using E = visor::Emblem;
        emblems.add (new E (E::formant,  param ("formant"), "Formant", "Size of the robot's head: down is bigger, up is smaller.", helpFn));
        emblems.add (new E (E::clarity,  param ("clarity"), "Clarity", "Turn up to understand the words better.", helpFn));
        emblems.add (new E (E::heatDial, param ("heat"),    "Heat",    "Drive and brightness.", helpFn));
        emblems.add (new E (E::space,    param ("space"),   "Space",   "Makes it wider, then adds room.", helpFn));
        emblems[0]->format = [] (float v) { const int s = juce::roundToInt (v); return (s > 0 ? "+" : "") + juce::String (s) + " st"; };
        static const int centre[] = { 359, 515, 692, 871 };
        for (int i = 0; i < emblems.size(); ++i)
            add (*emblems[i], centre[i] - 85, 444, 170, 204);

        mix = std::make_unique<visor::Fader> (false, param ("mix"), "Mix", "Balance between your own voice and the robot.", helpFn);
        out = std::make_unique<visor::Fader> (true, param ("outDb"), "Output", "Final volume.", helpFn);
        add (*mix, 958, 424, 100, 224);
        add (*out, 1066, 424, 100, 224);
        out->format = [] (float v)
        {
            const bool whole = std::abs (v) >= 9.95f;
            const auto n = whole ? juce::String (juce::roundToInt (v)) : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1);
            return (v > 0.049f ? "+" : "") + n + " dB";
        };

        add (details, 306, 492, 662, 154);
        details.setVisible (false);
        for (auto* d : details.controls) d->menuHost = &canvas;

        add (preset, 888, 14, 282, 172);
        add (plate, 30, 650, 1140, 86);
        plate.menuHost = &canvas;
        add (browser, 24, 196, 1152, 450);
        browser.setVisible (false);

        preset.bar.onClick  = [this] { open (! browser.isVisible()); };
        preset.prev.onClick = [this] { load ((proc.currentPreset() + numVisorPresets - 1) % numVisorPresets); };
        preset.next.onClick = [this] { load ((proc.currentPreset() + 1) % numVisorPresets); };
        browser.pick  = [this] (int i) { load (i); };
        browser.close = [this] { open (false); };
        canvas.clicked = [this] { open (false); };
        plate.detailsB.onClick = [this] { showDetails (! details.isVisible()); };

        placeHero();

        for (auto& n : live.notes) n = -1;
        step (0.0);
    }

    ~Impl() { canvas.setLookAndFeel (nullptr); }

    void add (juce::Component& c, int x, int y, int w, int h)
    {
        c.setBounds (x, y, w, h);
        canvas.addAndMakeVisible (c);
    }

    /** The planet keeps clear of whatever is really there. */
    void placeHero()
    {
        visor::Planet::Scene s;
        s.width = (float) baseW;
        s.ceiling = juce::jmax ((float) preset.getBottom() + 5.f, visor::Logo::feet + 16.f);   // 14 clear under the letters
        s.top = s.ceiling - 3.f;
        s.lensX = (float) talk->getX() + visor::TalkLens::cx;
        s.lensY = (float) talk->getY() + visor::TalkLens::cy;
        s.lensR = visor::TalkLens::radius + 13.f;
        s.dialInk = (float) emblems[0]->getY() + visor::Emblem::inkTop + 6.f;
        s.faderInk = (float) mix->getY() + visor::Fader::inkTop;
        s.faderX = (float) mix->getX();
        s.bottom = std::ceil (s.dialInk);
        hero.setScene (s);
    }

    void open (bool o)
    {
        if (o == browser.isVisible()) return;
        browser.setVisible (o);
        // the controls the list covers step aside
        hero.setVisible (! o);
        talk->setVisible (! o);
        mix->setVisible (! o);
        out->setVisible (! o);
        for (auto* e : emblems) e->setVisible (! o && ! details.isVisible());
        if (o) details.setVisible (false);
        else   showDetails (plate.detailsOpen);
        if (o) browser.grabKeyboardFocus();
        step (0.0);
    }

    void showDetails (bool s)
    {
        plate.detailsOpen = s;
        details.setVisible (s && ! browser.isVisible());
        for (auto* e : emblems) e->setVisible (! s && ! browser.isVisible());
        step (0.0);
    }

    void load (int i)
    {
        proc.loadPreset (i);
        step (0.0);
    }

    void step (double seconds)
    {
        live.time += seconds;
        auto& m = proc.meters();
        const float dt = (float) seconds;
        const float up = seconds > 0 ? 1.f - std::exp (-dt / 0.03f) : 0.f, down = seconds > 0 ? 1.f - std::exp (-dt / 0.25f) : 0.f;
        auto follow = [up, down] (float& v, float t)
        {
            t = t >= 0.f ? juce::jmin (t, 1.f) : 0.f;
            v += (t - v) * (t > v ? up : down);
            if (v < 0.002f) v = 0.f;
        };
        for (int i = 0; i < 32; ++i) follow (live.band[i], m.band[i].load());
        const float in = m.inLevel.load();
        follow (live.level, in);
        follow (live.outLevel, m.outLevel.load());
        live.silentFor = in > 0.03f ? 0.0 : live.silentFor + seconds;
        for (int i = 0; i < 8; ++i) live.notes[i] = m.notes[i].load();
        live.pitch = m.pitchMidi.load();
        live.activePad = m.activePad.load();
        live.detKey = m.detectedKey.load();
        live.detScale = m.detectedScale.load();
        live.keyConfidence = m.keyConfidence.load();

        preset.update (proc.currentPreset(), proc.presetModified(), browser.isVisible());
        browser.setCurrent (proc.currentPreset());
        if (! browser.isVisible() && seconds > 0) hero.advance (live);
        logo.advance (live);
        talk->poll (live);
        for (auto* e : emblems) e->poll (live);
        mix->poll (live);
        out->poll (live);
        details.poll (live);
        plate.refresh (live);
    }

    VisorEditor& editor;
    VisorProcessor& proc;
    visor::MenuLook menus;
    Canvas canvas;
    visor::HelpFn helpFn;
    visor::Hero hero;
    visor::Logo logo;
    std::unique_ptr<visor::TalkLens> talk;
    juce::OwnedArray<visor::Emblem> emblems;
    std::unique_ptr<visor::Fader> mix, out;
    visor::PresetBlock preset;
    visor::Browser browser;
    visor::NotesPlate plate;
    visor::DetailsPanel details;
    visor::Live live;
    double lastTime = 0.0;
};

VisorEditor::VisorEditor (VisorProcessor& p) : juce::AudioProcessorEditor (p)
{
    const float scale = juce::jlimit (0.6f, 2.0f, p.uiScale);
    impl = std::make_unique<Impl> (*this, p);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setResizeLimits (baseW * 3 / 5, baseH * 3 / 5, baseW * 2, baseH * 2);
    setSize (juce::roundToInt (baseW * scale), juce::roundToInt (baseH * scale));
    startTimerHz (30);
}

VisorEditor::~VisorEditor() { stopTimer(); }

void VisorEditor::openPresetBrowser (bool o) { impl->open (o); }
void VisorEditor::showDetails (bool s)       { impl->showDetails (s); }
void VisorEditor::tick (double seconds)      { impl->step (seconds); }

void VisorEditor::paint (juce::Graphics& g) { g.fillAll (visor::col::ground); }

void VisorEditor::resized()
{
    if (impl == nullptr) return;
    const float s = (float) getWidth() / (float) baseW;
    impl->canvas.setTransform (juce::AffineTransform::scale (s));
    static_cast<VisorProcessor&> (processor).uiScale = juce::jlimit (0.6f, 2.0f, s);
}

void VisorEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double dt = impl->lastTime > 0 ? juce::jlimit (0.0, 0.1, now - impl->lastTime) : 1.0 / 30.0;
    impl->lastTime = now;
    if (isShowing())   // nothing moves while the window is hidden
        impl->step (dt);
}

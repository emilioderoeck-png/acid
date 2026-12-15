#include "PluginEditor.h"

AcidSynthAudioProcessorEditor::AcidSynthAudioProcessorEditor (AcidSynthAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    lengthParam = proc.apvts.getRawParameterValue (ParamID::seqLength);

    // voice
    setupChoice (waveform, "WAVE",    ParamID::waveform);
    setupKnob (tune,      "TUNE",     ParamID::tuning);
    setupKnob (cutoff,    "CUTOFF",   ParamID::cutoff);
    setupKnob (resonance, "RESO",     ParamID::resonance);
    setupKnob (envMod,    "ENV MOD",  ParamID::envMod);
    setupKnob (decay,     "DECAY",    ParamID::decay);
    setupKnob (accent,    "ACCENT",   ParamID::accent);
    setupKnob (glide,     "GLIDE",    ParamID::glide);
    setupKnob (drive,     "DRIVE",    ParamID::drive);
    setupKnob (level,     "LEVEL",    ParamID::volume);

    // sequencer
    setupToggle (seqOn,     "SEQ",    ParamID::seqOn);
    setupToggle (seqLatch,  "LATCH",  ParamID::seqLatch);
    setupToggle (seqRetrig, "RETRIG", ParamID::seqRetrig);
    setupChoice (seqRate,   "RATE",   ParamID::seqRate);
    setupKnob (seqLength,   "LENGTH", ParamID::seqLength);
    setupKnob (seqSwing,    "SWING",  ParamID::seqSwing);
    setupKnob (seqGate,     "GATE",   ParamID::seqGate);

    // generator
    setupKnob (genDensity, "DENSITY", ParamID::genDensity);
    setupKnob (genAccent,  "ACCENTS", ParamID::genAccent);
    setupKnob (genSlide,   "SLIDES",  ParamID::genSlide);
    setupChoice (genScale, "SCALE",   ParamID::genScale);
    setupChoice (genRange, "RANGE",   ParamID::genRange);

    randomBtn.onClick = [this] { proc.randomizePattern(); syncFromPattern(); };
    mutateBtn.onClick = [this] { proc.mutatePattern();    syncFromPattern(); };
    addAndMakeVisible (randomBtn);
    addAndMakeVisible (mutateBtn);

    for (int i = 0; i < kNumSteps; ++i)
        setupStepColumn (i);

    syncFromPattern();

    setResizable (false, false);
    setSize (900, 590);
    startTimerHz (30);
}

AcidSynthAudioProcessorEditor::~AcidSynthAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// ------------------------------------------------------------------ setup helpers

void AcidSynthAudioProcessorEditor::setupKnob (Knob& k, const juce::String& text, const char* id)
{
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 14);
    addAndMakeVisible (k.slider);

    k.caption.setText (text, juce::dontSendNotification);
    k.caption.setFont (TE::mono (10.0f, true));
    k.caption.setColour (juce::Label::textColourId, TE::grey);
    k.caption.setJustificationType (juce::Justification::centred);
    k.caption.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (k.caption);

    k.attachment = std::make_unique<APVTS::SliderAttachment> (proc.apvts, id, k.slider);
}

void AcidSynthAudioProcessorEditor::setupChoice (Choice& c, const juce::String& text, const char* id)
{
    c.box.addItemList (proc.apvts.getParameter (id)->getAllValueStrings(), 1);
    c.box.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (c.box);

    c.caption.setText (text, juce::dontSendNotification);
    c.caption.setFont (TE::mono (10.0f, true));
    c.caption.setColour (juce::Label::textColourId, TE::grey);
    c.caption.setJustificationType (juce::Justification::centred);
    c.caption.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (c.caption);

    c.attachment = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, c.box);
}

void AcidSynthAudioProcessorEditor::setupToggle (Toggle& t, const juce::String& text, const char* id)
{
    t.button.setButtonText (text);
    addAndMakeVisible (t.button);
    t.attachment = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, t.button);
}

void AcidSynthAudioProcessorEditor::setupStepColumn (int i)
{
    auto& c = columns[(size_t) i];

    c.offset.setRange (-12.0, 36.0, 1.0);
    c.offset.setDoubleClickReturnValue (true, 0.0);
    c.offset.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 44, 14);
    c.offset.textFromValueFunction = [] (double v) { return (v > 0.0 ? "+" : "") + juce::String ((int) v); };
    c.offset.valueFromTextFunction = [] (const juce::String& t) { return (double) t.getIntValue(); };
    c.offset.onValueChange = [this, i] { writeStep (i); };
    addAndMakeVisible (c.offset);

    // row labels only on the first column, to keep the grid clean
    const bool first = (i == 0);
    auto prep = [&] (juce::ToggleButton& b, const char* label, bool ink)
    {
        b.setButtonText (first ? label : "");
        b.getProperties().set ("ink", ink);
        b.onClick = [this, i] { writeStep (i); };
        addAndMakeVisible (b);
    };
    prep (c.gate,   "GATE",  false);
    prep (c.accent, "ACC",   true);
    prep (c.slide,  "SLIDE", true);
    prep (c.tie,    "TIE",   true);
}

// ------------------------------------------------------------------ pattern <-> UI

void AcidSynthAudioProcessorEditor::writeStep (int i)
{
    const auto& c = columns[(size_t) i];
    Step s;
    s.offset = juce::roundToInt (c.offset.getValue());
    s.gate   = c.gate.getToggleState();
    s.accent = c.accent.getToggleState();
    s.slide  = c.slide.getToggleState();
    s.tie    = c.tie.getToggleState();
    proc.pattern.set (i, s);
}

void AcidSynthAudioProcessorEditor::syncFromPattern()
{
    for (int i = 0; i < kNumSteps; ++i)
    {
        auto& c = columns[(size_t) i];
        const auto s = proc.pattern.get (i);

        if (! c.offset.isMouseButtonDown())
            c.offset.setValue ((double) s.offset, juce::dontSendNotification);

        c.gate.setToggleState   (s.gate,   juce::dontSendNotification);
        c.accent.setToggleState (s.accent, juce::dontSendNotification);
        c.slide.setToggleState  (s.slide,  juce::dontSendNotification);
        c.tie.setToggleState    (s.tie,    juce::dontSendNotification);
    }
}

void AcidSynthAudioProcessorEditor::timerCallback()
{
    syncFromPattern();      // picks up state loaded by the host
    repaint (ledStrip);     // step LEDs
}

// ------------------------------------------------------------------ layout

void AcidSynthAudioProcessorEditor::addLine (juce::Rectangle<int>& area)
{
    area.removeFromTop (8);
    lines.push_back (area.removeFromTop (1));
    area.removeFromTop (10);
}

void AcidSynthAudioProcessorEditor::placeKnob (Knob& k, juce::Rectangle<int> r)
{
    k.caption.setBounds (r.removeFromTop (14));
    k.slider.setBounds (r);
}

void AcidSynthAudioProcessorEditor::placeChoice (Choice& c, juce::Rectangle<int> r)
{
    c.caption.setBounds (r.removeFromTop (14));
    const int w = juce::jmin (r.getWidth() - 12, 76);
    c.box.setBounds (r.withSizeKeepingCentre (w, 26).translated (0, -7));
}

void AcidSynthAudioProcessorEditor::resized()
{
    lines.clear();
    auto area = getLocalBounds().reduced (28, 20);

    headerArea = area.removeFromTop (30);
    addLine (area);

    // ---- voice row: waveform + 9 knobs
    voiceCaption = area.removeFromTop (14);
    {
        auto row = area.removeFromTop (100);
        const int colW = row.getWidth() / 10;
        placeChoice (waveform, row.removeFromLeft (colW));
        for (auto* k : { &tune, &cutoff, &resonance, &envMod, &decay, &accent, &glide, &drive, &level })
            placeKnob (*k, row.removeFromLeft (colW));
    }
    addLine (area);

    // ---- sequencer + generator row
    {
        auto cap = area.removeFromTop (14);
        auto row = area.removeFromTop (96);

        seqCaption = cap.removeFromLeft (440);
        cap.removeFromLeft (28);
        genCaption = cap;

        auto seqBlock = row.removeFromLeft (440);
        row.removeFromLeft (28);
        auto genBlock = row;

        auto toggles = seqBlock.removeFromLeft (84);
        for (auto* t : { &seqOn, &seqLatch, &seqRetrig })
        {
            t->button.setBounds (toggles.removeFromTop (28).withTrimmedRight (12));
            toggles.removeFromTop (6);
        }
        placeChoice (seqRate, seqBlock.removeFromLeft (84));
        placeKnob (seqLength, seqBlock.removeFromLeft (90));
        placeKnob (seqSwing,  seqBlock.removeFromLeft (90));
        placeKnob (seqGate,   seqBlock.removeFromLeft (90));

        placeKnob (genDensity, genBlock.removeFromLeft (74));
        placeKnob (genAccent,  genBlock.removeFromLeft (74));
        placeKnob (genSlide,   genBlock.removeFromLeft (74));

        auto choices = genBlock.removeFromLeft (96);
        for (auto* c : { &genScale, &genRange })
        {
            auto slot = choices.removeFromTop (48);
            c->caption.setBounds (slot.removeFromTop (14));
            c->box.setBounds (slot.removeFromTop (26).reduced (6, 0));
        }

        auto buttons = genBlock;
        randomBtn.setBounds (buttons.removeFromTop (28).withTrimmedLeft (8));
        buttons.removeFromTop (8);
        mutateBtn.setBounds (buttons.removeFromTop (28).withTrimmedLeft (8));
    }
    addLine (area);

    // ---- pattern grid: 16 columns in 4 groups of 4
    patternCaption = area.removeFromTop (14);
    {
        const int gap = 12;
        const int cw  = (area.getWidth() - 3 * gap) / kNumSteps;
        int x = area.getX() + (area.getWidth() - (kNumSteps * cw + 3 * gap)) / 2;

        for (int i = 0; i < kNumSteps; ++i)
        {
            if (i > 0 && i % 4 == 0) x += gap;

            auto col = juce::Rectangle<int> (x, area.getY(), cw, area.getHeight());
            x += cw;

            ledBounds[(size_t) i] = col.removeFromTop (16);
            auto keys = col.removeFromBottom (108);

            auto& c = columns[(size_t) i];
            c.offset.setBounds (col.withTrimmedBottom (6).reduced (2, 0));

            c.gate.setBounds   (keys.removeFromTop (30).reduced (2, 0));
            keys.removeFromTop (4);
            c.accent.setBounds (keys.removeFromTop (22).reduced (2, 0));
            keys.removeFromTop (4);
            c.slide.setBounds  (keys.removeFromTop (22).reduced (2, 0));
            keys.removeFromTop (4);
            c.tie.setBounds    (keys.removeFromTop (22).reduced (2, 0));
        }

        ledStrip = ledBounds.front().getUnion (ledBounds.back()).expanded (0, 2);
    }
}

// ------------------------------------------------------------------ painting

void AcidSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (TE::bg);

    // header: orange square, name, hint
    {
        auto h = headerArea;
        auto logo = h.removeFromLeft (30).withSizeKeepingCentre (16, 16).toFloat();
        g.setColour (TE::orange);
        g.fillRoundedRectangle (logo, 3.0f);

        g.setColour (TE::ink);
        g.setFont (TE::mono (17.0f, true));
        g.drawText ("ACID", h.removeFromLeft (70), juce::Justification::centredLeft, false);

        g.setColour (TE::grey);
        g.setFont (TE::mono (10.0f));
        g.drawText ("MONO BASS SYNTH / 16 STEP", h.removeFromLeft (220), juce::Justification::centredLeft, false);
        g.drawText ("SEQ ON: HOLD A KEY TO SET THE ROOT NOTE", h, juce::Justification::centredRight, false);
    }

    g.setColour (TE::line);
    for (const auto& l : lines)
        g.fillRect (l);

    g.setColour (TE::grey);
    g.setFont (TE::mono (10.0f, true));
    g.drawText ("VOICE",     voiceCaption,   juce::Justification::centredLeft, false);
    g.drawText ("SEQUENCER", seqCaption,     juce::Justification::centredLeft, false);
    g.drawText ("GENERATOR", genCaption,     juce::Justification::centredLeft, false);
    g.drawText ("PATTERN",   patternCaption, juce::Justification::centredLeft, false);

    // step LEDs: orange = playing now, black = active step, hollow = beyond pattern length
    const int shownStep = proc.engine.getUiStep();
    const int len = juce::roundToInt (lengthParam->load());

    for (int i = 0; i < kNumSteps; ++i)
    {
        const auto c = ledBounds[(size_t) i].toFloat().getCentre();
        const float d = 7.0f;

        if (i >= len)
        {
            g.setColour (TE::line);
            g.drawEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d, 1.0f);
        }
        else if (i == shownStep)
        {
            g.setColour (TE::orange);
            g.fillEllipse (c.x - d * 0.5f - 1.5f, c.y - d * 0.5f - 1.5f, d + 3.0f, d + 3.0f);
        }
        else
        {
            g.setColour (proc.pattern.steps[(size_t) i].gate.load() ? TE::ink : TE::line);
            g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
        }
    }
}

#include "PluginEditor.h"

namespace
{
const juce::Colour kBgColor       { 0xff111317 };
const juce::Colour kPanelColor    { 0xff191d24 };
const juce::Colour kBorderColor   { 0xff2a303c };
const juce::Colour kAccentColor   { 0xffe08a2e }; // Cobre / ambar de cordas de guitarra
const juce::Colour kSafeGreen     { 0xff34c77b };
const juce::Colour kTextPrimary   { 0xfff1f3f7 };
const juce::Colour kTextSecondary { 0xff949eae };
}

ResonanzLookAndFeel::ResonanzLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff202630));
    setColour (juce::ComboBox::outlineColourId, kBorderColor);
    setColour (juce::ComboBox::textColourId, kTextPrimary);
    setColour (juce::ComboBox::arrowColourId, kAccentColor);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c212a));
    setColour (juce::PopupMenu::textColourId, kTextPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kAccentColor.withAlpha (0.28f));
    setColour (juce::Slider::textBoxTextColourId, kTextPrimary);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff14181f));
    setColour (juce::Slider::textBoxOutlineColourId, kBorderColor);
}

void ResonanzLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                            float sliderPosProportional, float rotaryStartAngle,
                                            float rotaryEndAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                static_cast<float> (width), static_cast<float> (height)).reduced (6.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // Arco de fundo
    juce::Path bgArc;
    bgArc.addCentredArc (cx, cy, radius - 2.0f, radius - 2.0f, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (kBorderColor);
    g.strokePath (bgArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Arco de valor ativo
    juce::Path valArc;
    valArc.addCentredArc (cx, cy, radius - 2.0f, radius - 2.0f, 0.0f, rotaryStartAngle, angle, true);
    g.setColour (kAccentColor);
    g.strokePath (valArc, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Corpo do knob
    const float knobR = radius * 0.72f;
    g.setColour (juce::Colour (0xff232833));
    g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);
    g.setColour (juce::Colour (0xff373f4f));
    g.drawEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.0f);

    // Ponteiro
    juce::Path pointer;
    const float pLen = knobR * 0.65f;
    pointer.addRoundedRectangle (-1.4f, -knobR + 3.0f, 2.8f, pLen, 1.2f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (kTextPrimary);
    g.fillPath (pointer);
}

ResonanzGuitarAudioProcessorEditor::ResonanzGuitarAudioProcessorEditor (ResonanzGuitarAudioProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (tabBar);
    addAndMakeVisible (settingsPanel);
    addAndMakeVisible (playSurface);
    tabBar.addTab ("Instrumento", kPanelColor, -1);
    tabBar.addTab (juce::String::fromUTF8 ("Efeitos"), kPanelColor, -1);
    tabBar.setCurrentTabIndex (0);
    tabBar.onTabChanged = [this] { updateTabVisibility(); };
    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, kTextSecondary);
    presetLabel.setFont (juce::Font (juce::FontOptions (12.0f)));
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    for (int i = 0; i < processorRef.getNumPrograms(); ++i)
        presetBox.addItem (processorRef.getProgramName (i), i + 1);
    presetBox.setSelectedId (processorRef.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        processorRef.setCurrentProgram (presetBox.getSelectedId() - 1);
    };
    playSurface.onPluck = [this] (int stringIndex, int midiNote, float velocity)
    {
        processorRef.queueUiNote (stringIndex, midiNote, velocity);
    };

    // Secao 1: Physical Modeling & Amp
    initKnob (pickPosKnob,    "pickPos",    "Pick Pos");
    initKnob (pickupPosKnob,  "pickupPos",  "Pickup");
    initKnob (brightnessKnob, "brightness", "Bright");
    initKnob (sustainKnob,    "sustain",    "Sustain");
    initKnob (dampingKnob,    "damping",    "Damping");
    initKnob (stiffnessKnob,  "stiffness",  "Stiff");
    initKnob (palmMuteKnob,   "palmMute",   "Palm Mute");
    initKnob (driveKnob,      "drive",      "Drive");
    initKnob (toneKnob,       "tone",       "Tone");

    // Secao 2: Strumming & Arpeggio
    initCombo (playModeBox, playModeLabel, playModeAtt, "playMode", "Play Mode", { "Poly", "Strum", "Arpeggio" });
    initCombo (strumDirBox, strumDirLabel, strumDirAtt, "strumDir", "Strum Dir", { "Down", "Up", "Alternate" });
    initKnob  (strumSpeedKnob,    "strumSpeed",    "Strum ms", " ms");
    initKnob  (strumHumanizeKnob, "strumHumanize", "Humanize");

    initCombo (arpPatternBox, arpPatternLabel, arpPatternAtt, "arpPattern", "Arp Pattern", { "Up", "Down", "Up-Down", "Random" });
    initCombo (arpRateBox, arpRateLabel, arpRateAtt, "arpRate", "Arp Sync", { "1/4", "1/8", "1/8T", "1/16", "1/32" });
    initKnob  (arpOctavesKnob, "arpOctaves", "Octaves");
    initKnob  (arpGateKnob,    "arpGate",    "Arp Gate");

    // Painel de amplificador: selecao visual do efeito ativo.
    const juce::StringArray effectNames { "CLEAN", "DRIVE", "FUZZ", "OVERDRIVE", "REVERB",
                                          "TREMOLO", "DELAY", "PHASER", "FLANGER", "CHORUS" };
    for (int i = 0; i < static_cast<int> (effectButtons.size()); ++i)
    {
        auto& button = effectButtons[static_cast<std::size_t> (i)];
        button.setButtonText (effectNames[i]);
        button.setClickingTogglesState (true);
        button.setRadioGroupId (7001);
        button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff252a31));
        button.setColour (juce::TextButton::buttonOnColourId, kAccentColor.darker (0.25f));
        button.setColour (juce::TextButton::textColourOffId, kTextSecondary);
        button.setColour (juce::TextButton::textColourOnId, kTextPrimary);
        settingsPanel.addAndMakeVisible (button);
        button.onClick = [this, i]
        {
            selectedEffect = i;
            if (auto* param = processorRef.getAPVTS().getParameter ("effectType"))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (i)));
            for (int j = 0; j < static_cast<int> (effectButtons.size()); ++j)
                effectButtons[static_cast<std::size_t> (j)].setToggleState (j == selectedEffect, juce::dontSendNotification);
            repaint();
        };
    }
    effectButtons[0].setToggleState (true, juce::dontSendNotification);

    initKnob (effectMixKnob, "effectMix", "MIX");
    initKnob (effectAmountKnob, "effectAmount", "DRIVE / DEPTH");
    initKnob (effectRateKnob, "effectRate", "RATE", " Hz");
    initKnob (effectTimeKnob, "effectTime", "TIME", " s");

    // Os controles da antiga pagina de configuracoes permanecem intactos no projeto,
    // mas ficam ocultos nesta aba que agora apresenta o painel de efeitos.
    auto hideKnob = [] (KnobControl& k) { k.slider.setVisible (false); k.label.setVisible (false); };
    hideKnob (pickPosKnob); hideKnob (pickupPosKnob); hideKnob (brightnessKnob);
    hideKnob (sustainKnob); hideKnob (dampingKnob); hideKnob (stiffnessKnob);
    hideKnob (palmMuteKnob); hideKnob (driveKnob); hideKnob (toneKnob);
    hideKnob (strumSpeedKnob); hideKnob (strumHumanizeKnob); hideKnob (arpOctavesKnob); hideKnob (arpGateKnob);
    hideKnob (outputGainKnob); hideKnob (limiterCeilingKnob);
    playModeBox.setVisible (false); playModeLabel.setVisible (false);
    strumDirBox.setVisible (false); strumDirLabel.setVisible (false);
    arpPatternBox.setVisible (false); arpPatternLabel.setVisible (false);
    arpRateBox.setVisible (false); arpRateLabel.setVisible (false);
    limiterModeBox.setVisible (false); limiterModeLabel.setVisible (false);

    updateTabVisibility();
    setSize (880, 578);
    startTimerHz (30);
}

ResonanzGuitarAudioProcessorEditor::~ResonanzGuitarAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ResonanzGuitarAudioProcessorEditor::initKnob (KnobControl& k, const juce::String& paramId, const juce::String& title, const juce::String& suffix)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    if (suffix.isNotEmpty())
        k.slider.setTextValueSuffix (suffix);
    settingsPanel.addAndMakeVisible (k.slider);

    k.label.setText (title, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, kTextSecondary);
    k.label.setFont (juce::Font (juce::FontOptions (12.0f)));
    settingsPanel.addAndMakeVisible (k.label);

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processorRef.getAPVTS(), paramId, k.slider);
}

void ResonanzGuitarAudioProcessorEditor::initCombo (juce::ComboBox& box, juce::Label& label,
                                                    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att,
                                                    const juce::String& paramId, const juce::String& title,
                                                    const juce::StringArray& items)
{
    box.addItemList (items, 1);
    settingsPanel.addAndMakeVisible (box);

    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::textColourId, kTextSecondary);
    label.setFont (juce::Font (juce::FontOptions (12.0f)));
    settingsPanel.addAndMakeVisible (label);

    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processorRef.getAPVTS(), paramId, box);
}

void ResonanzGuitarAudioProcessorEditor::updateTabVisibility()
{
    const bool showSettings = tabBar.getCurrentTabIndex() == 1;
    playSurface.setVisible (! showSettings);
    settingsPanel.setVisible (showSettings);
    repaint();
}

void ResonanzGuitarAudioProcessorEditor::timerCallback()
{
    presetBox.setSelectedId (processorRef.getCurrentProgram() + 1, juce::dontSendNotification);
    const float peak = processorRef.getOutputPeakLinear();
    const float grDb = processorRef.getLimiterGainReductionDb();
    smoothedPeak = (peak > smoothedPeak) ? peak : smoothedPeak * 0.86f;
    smoothedGrDb = (grDb > smoothedGrDb) ? grDb : smoothedGrDb * 0.85f;
    sanitizedCount = processorRef.getSanitizedFaultCount();
    activeVoices = processorRef.getActiveVoiceCount();
    const int effect = juce::jlimit (0, 9, static_cast<int> (std::round (
        processorRef.getAPVTS().getRawParameterValue ("effectType")->load())));
    if (effect != selectedEffect)
    {
        selectedEffect = effect;
        for (int i = 0; i < static_cast<int> (effectButtons.size()); ++i)
            effectButtons[static_cast<std::size_t> (i)].setToggleState (i == selectedEffect, juce::dontSendNotification);
        repaint();
    }
    repaint();
}

void ResonanzGuitarAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColor);

    // Cabecalho
    auto header = getLocalBounds().removeFromTop (58);
    g.setColour (juce::Colour (0xff151921));
    g.fillRect (header);
    g.setColour (kBorderColor);
    g.drawHorizontalLine (header.getBottom() - 1, 0.0f, static_cast<float> (getWidth()));

    g.setColour (kTextPrimary);
    g.setFont (juce::Font (juce::FontOptions{}.withHeight (22.0f).withStyle ("Bold")));
    g.drawText ("RESONANZ GUITAR", 20, 10, 260, 24, juce::Justification::centredLeft);

    g.setColour (kAccentColor);
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText ("PHYSICAL MODELING ELECTRIC GUITAR  |  VST3", 20, 34, 340, 16, juce::Justification::centredLeft);

    // Badge de seguranca NaN / Denormal no cabecalho
    const auto badgeRect = juce::Rectangle<int> (getWidth() - 330, 15, 310, 28);
    g.setColour (juce::Colour (0xff192622));
    g.fillRoundedRectangle (badgeRect.toFloat(), 6.0f);
    g.setColour (kSafeGreen.withAlpha (0.55f));
    g.drawRoundedRectangle (badgeRect.toFloat(), 6.0f, 1.0f);

    g.setColour (kSafeGreen);
    g.fillEllipse (static_cast<float> (badgeRect.getX() + 10), static_cast<float> (badgeRect.getCentreY() - 4), 8.0f, 8.0f);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText ("NaN/DENORMAL GUARD ON  |  VOICES: " + juce::String (activeVoices)
                + "  |  FAULTS: " + juce::String (static_cast<juce::int64> (sanitizedCount)),
                badgeRect.withTrimmedLeft (24), juce::Justification::centredLeft);

    // A aba do instrumento nao desenha os paineis de configuracoes.
    if (tabBar.getCurrentTabIndex() != 1)
        return;

    // Coordenadas originais dos paineis, agora abaixo da barra de abas.
    g.saveState();
    g.addTransform (juce::AffineTransform::translation (0.0f, 38.0f));

    // Faceplate de amplificador vintage.
    auto cabinet = juce::Rectangle<float> (16.0f, 72.0f, 848.0f, 452.0f);
    g.setColour (juce::Colour (0xff24211d));
    g.fillRoundedRectangle (cabinet, 12.0f);
    g.setColour (juce::Colour (0xff514638));
    g.drawRoundedRectangle (cabinet, 12.0f, 2.0f);

    auto grille = cabinet.reduced (12.0f);
    g.setColour (juce::Colour (0xff17191b));
    g.fillRoundedRectangle (grille, 8.0f);
    g.setColour (juce::Colour (0xff303338));
    for (int y = 0; y < 17; ++y)
        g.drawHorizontalLine (grille.getY() + 110 + y * 18, grille.getX() + 10, grille.getRight() - 10);

    auto plate = juce::Rectangle<float> (34.0f, 88.0f, 812.0f, 112.0f);
    g.setColour (juce::Colour (0xffb7a17a));
    g.fillRoundedRectangle (plate, 7.0f);
    g.setColour (juce::Colour (0xff554632));
    g.drawRoundedRectangle (plate, 7.0f, 1.5f);
    g.setColour (juce::Colour (0xff30271e));
    g.setFont (juce::Font (juce::FontOptions{}.withHeight (19.0f).withStyle ("Bold")));
    g.drawText ("RESONANZ  •  GUITAR AMPLIFIER", plate.toNearestInt().withHeight (30), juce::Justification::centred);
    g.setFont (juce::Font (juce::FontOptions (10.5f).withStyle ("Bold")));
    g.drawText ("EFFECT SELECTOR", 54, 164, 180, 18, juce::Justification::centredLeft);

    // Moldura inferior e parafusos do painel.
    g.setColour (juce::Colour (0xff8d7958));
    g.drawRoundedRectangle (juce::Rectangle<float> (46, 216, 788, 260), 8.0f, 1.2f);
    for (auto pt : { juce::Point<float> (58, 228), juce::Point<float> (822, 228),
                     juce::Point<float> (58, 464), juce::Point<float> (822, 464) })
    {
        g.setColour (juce::Colour (0xffb8a27e));
        g.fillEllipse (pt.x - 3.0f, pt.y - 3.0f, 6.0f, 6.0f);
    }
    g.setColour (juce::Colour (0xffd0b98e));
    g.setFont (juce::Font (juce::FontOptions (11.0f).withStyle ("Bold")));
    g.drawText ("SELECT A CHARACTER / EFFECT", 66, 238, 748, 18, juce::Justification::centred);
    g.restoreState();
}

void ResonanzGuitarAudioProcessorEditor::resized()
{
    // Os controles sao filhos do painel; seu topo local corresponde ao antigo y = 72.
    constexpr int controlsOffset = -72;
    tabBar.setBounds (16, 68, 430, 32);
    presetLabel.setBounds (502, 70, 60, 28);
    presetBox.setBounds (566, 70, 298, 28);
    settingsPanel.setBounds (0, 110, 880, 452);
    playSurface.setBounds (16, 110, 848, 382);
    for (int i = 0; i < static_cast<int> (effectButtons.size()); ++i)
    {
        const int col = i % 5;
        const int row = i / 5;
        effectButtons[static_cast<std::size_t> (i)].setBounds (64 + col * 154, 142 + row * 92, 138, 58);
    }
    auto placeEffectKnob = [] (KnobControl& k, int x)
    {
        k.label.setBounds (x, 310, 150, 18);
        k.slider.setBounds (x, 330, 150, 112);
    };
    placeEffectKnob (effectMixKnob, 100);
    placeEffectKnob (effectAmountKnob, 285);
    placeEffectKnob (effectRateKnob, 470);
    placeEffectKnob (effectTimeKnob, 655);

    auto placeKnob = [controlsOffset] (KnobControl& k, int x, int y, int w, int h)
    {
        k.label.setBounds (x, y + controlsOffset, w, 16);
        k.slider.setBounds (x, y + controlsOffset + 18, w, h - 18);
    };

    // Linha superior: 9 knobs do Physical Model & Tone
    KnobControl* topKnobs[9] = {
        &pickPosKnob, &pickupPosKnob, &brightnessKnob, &sustainKnob, &dampingKnob,
        &stiffnessKnob, &palmMuteKnob, &driveKnob, &toneKnob
    };

    const int topStartX = 28;
    const int knobW = 88;
    const int knobH = 112;
    const int gapX = 4;
    for (int i = 0; i < 9; ++i)
        placeKnob (*topKnobs[i], topStartX + i * (knobW + gapX), 110, knobW, knobH);

    // Painel 2: Strumming & Arpeggio
    playModeLabel.setBounds (32, 298 + controlsOffset, 120, 16);
    playModeBox.setBounds (32, 316 + controlsOffset, 152, 26);

    strumDirLabel.setBounds (200, 298 + controlsOffset, 120, 16);
    strumDirBox.setBounds (200, 316 + controlsOffset, 152, 26);

    arpPatternLabel.setBounds (32, 356 + controlsOffset, 120, 16);
    arpPatternBox.setBounds (32, 374 + controlsOffset, 152, 26);

    arpRateLabel.setBounds (200, 356 + controlsOffset, 120, 16);
    arpRateBox.setBounds (200, 374 + controlsOffset, 152, 26);

    placeKnob (strumSpeedKnob,    370, 296, 84, 102);
    placeKnob (strumHumanizeKnob, 460, 296, 84, 102);
    placeKnob (arpOctavesKnob,    370, 408, 84, 102);
    placeKnob (arpGateKnob,       460, 408, 84, 102);

    // Painel 3: Output & Safety Limiter
    limiterModeLabel.setBounds (588, 298 + controlsOffset, 200, 16);
    limiterModeBox.setBounds (588, 316 + controlsOffset, 258, 26);

    placeKnob (outputGainKnob,     598, 348, 110, 96);
    placeKnob (limiterCeilingKnob, 726, 348, 110, 96);
}

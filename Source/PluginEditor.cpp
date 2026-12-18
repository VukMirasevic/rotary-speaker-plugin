#include "PluginEditor.h"
#include <cmath>

void VintageRotaryLookAndFeel::drawRotarySlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPosProportional, float rotaryStartAngle,
    float rotaryEndAngle, juce::Slider&)
{
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height)).reduced(3.0f);
    const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    if (radius <= 4.0f) return;

    const auto centre = bounds.getCentre();
    const float knobRadius = radius * 0.72f;
    const float arcRadius = radius * 0.90f;
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    g.setColour(juce::Colour(0xa6090605));
    g.fillEllipse(centre.x - arcRadius - 2.0f, centre.y - arcRadius - 2.0f,
                  (arcRadius + 2.0f) * 2.0f, (arcRadius + 2.0f) * 2.0f);

    juce::Path trackArc;
    trackArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius,
                         0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0x66e6be8a));
    g.strokePath(trackArc, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (sliderPosProportional > 0.005f)
    {
        juce::Path valueArc;
        valueArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius,
                             0.0f, rotaryStartAngle, angle, true);
        g.setColour(juce::Colour(0xffffb74d));
        g.strokePath(valueArc, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour(juce::Colour(0xc8050302));
    g.fillEllipse(centre.x - knobRadius + 1.5f, centre.y - knobRadius + 5.0f,
                  knobRadius * 2.0f, knobRadius * 2.0f);

    juce::ColourGradient capGrad(juce::Colour(0xff52453a), centre.x - knobRadius * 0.45f, centre.y - knobRadius * 0.55f,
                              juce::Colour(0xff14100d), centre.x + knobRadius * 0.55f, centre.y + knobRadius * 0.65f, false);
    capGrad.addColour(0.45, juce::Colour(0xff2e251e));
    g.setGradientFill(capGrad);
    g.fillEllipse(centre.x - knobRadius, centre.y - knobRadius, knobRadius * 2.0f, knobRadius * 2.0f);

    g.setColour(juce::Colour(0x44ffe8c2));
    g.drawEllipse(centre.x - knobRadius * 0.80f, centre.y - knobRadius * 0.80f,
                  knobRadius * 1.60f, knobRadius * 1.60f, 1.0f);

    juce::ColourGradient rimGrad(juce::Colour(0xffffd17a), centre.x, centre.y - knobRadius,
                              juce::Colour(0xff8c5e32), centre.x, centre.y + knobRadius, false);
    g.setGradientFill(rimGrad);
    g.drawEllipse(centre.x - knobRadius + 0.5f, centre.y - knobRadius + 0.5f,
                  knobRadius * 2.0f - 1.0f, knobRadius * 2.0f - 1.0f, 1.7f);

    juce::Path pointer;
    const float innerR = knobRadius * 0.22f;
    const float outerR = knobRadius * 0.85f;
    pointer.startNewSubPath(centre.x + innerR * std::sin(angle), centre.y - innerR * std::cos(angle));
    pointer.lineTo(centre.x + outerR * std::sin(angle), centre.y - outerR * std::cos(angle));

    g.setColour(juce::Colour(0xfffff8eb));
    g.strokePath(pointer, juce::PathStrokeType(2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void VintageRotaryLookAndFeel::drawLinearSlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPos, float, float,
    juce::Slider::SliderStyle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height));
    const float trackX = bounds.getCentreX();
    const float topY = bounds.getY() + 8.0f;
    const float botY = bounds.getBottom() - 8.0f;
    const float span = std::max(12.0f, botY - topY);
    const float clampedY = juce::jlimit(topY, botY, sliderPos);

    // Wide recessed drawbar channel so dragging feels tactile and clear
    const float grooveW = std::min(14.0f, bounds.getWidth() * 0.44f);
    g.setColour(juce::Colour(0xd90b0806));
    g.fillRoundedRectangle(trackX - grooveW * 0.5f, topY, grooveW, span, 4.0f);
    g.setColour(juce::Colour(0x44e6be8a));
    g.drawRoundedRectangle(trackX - grooveW * 0.5f, topY, grooveW, span, 4.0f, 1.0f);

    // Subtle harmonic tick marks along the fader travel
    g.setColour(juce::Colour(0x38ffe8c2));
    for (int t = 1; t < 4; ++t)
    {
        const float ty = topY + span * (static_cast<float>(t) / 4.0f);
        g.drawHorizontalLine(static_cast<int>(ty), trackX - grooveW * 0.85f, trackX - grooveW * 0.55f);
        g.drawHorizontalLine(static_cast<int>(ty), trackX + grooveW * 0.55f, trackX + grooveW * 0.85f);
    }

    // Glowing drawbar column from current position down to bottom
    const juce::Colour capCol = slider.findColour(juce::Slider::thumbColourId);
    const float fillH = std::max(0.0f, botY - clampedY);
    if (fillH > 1.0f)
    {
        juce::ColourGradient fillGrad(capCol.withAlpha(0.72f), trackX, clampedY,
                                      capCol.withAlpha(0.22f), trackX, botY, false);
        g.setGradientFill(fillGrad);
        g.fillRoundedRectangle(trackX - (grooveW * 0.5f - 2.0f), clampedY,
                               std::max(4.0f, grooveW - 4.0f), fillH, 3.0f);
    }

    // Large chunky 3D drawbar handle cap
    const float capW = std::min(28.0f, bounds.getWidth() - 6.0f);
    const float capH = 14.0f;
    g.setColour(juce::Colour(0xc8000000));
    g.fillRoundedRectangle(trackX - capW * 0.5f, clampedY - capH * 0.5f + 2.5f, capW, capH, 3.0f);

    juce::ColourGradient paddleGrad(capCol.brighter(0.35f), trackX, clampedY - capH * 0.5f,
                                    capCol.darker(0.40f), trackX, clampedY + capH * 0.5f, false);
    g.setGradientFill(paddleGrad);
    g.fillRoundedRectangle(trackX - capW * 0.5f, clampedY - capH * 0.5f, capW, capH, 3.0f);

    // Center grip line on drawbar paddle
    g.setColour(juce::Colour(0xe6fff8eb));
    g.drawHorizontalLine(static_cast<int>(clampedY), trackX - capW * 0.34f, trackX + capW * 0.34f);

    g.setColour(juce::Colour(0x99ffe5b4));
    g.drawRoundedRectangle(trackX - capW * 0.5f + 0.5f, clampedY - capH * 0.5f + 0.5f,
                           capW - 1.0f, capH - 1.0f, 3.0f, 1.0f);
}

void VintageRotaryLookAndFeel::drawComboBox(
    juce::Graphics& g, int width, int height, bool,
    int, int, int, int, juce::ComboBox&)
{
    auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    juce::ColourGradient boxGrad(juce::Colour(0xff382d24), 0.0f, 0.0f,
                                 juce::Colour(0xff191410), 0.0f, bounds.getHeight(), false);
    g.setGradientFill(boxGrad);
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(juce::Colour(0x44fff0d4));
    g.drawHorizontalLine(1, 5.0f, bounds.getWidth() - 5.0f);

    g.setColour(juce::Colour(0xffd4a373));
    g.drawRoundedRectangle(bounds, 5.0f, 1.3f);

    const float arrowX = bounds.getRight() - 14.0f;
    const float arrowY = bounds.getCentreY();
    juce::Path chevron;
    chevron.startNewSubPath(arrowX - 4.0f, arrowY - 2.0f);
    chevron.lineTo(arrowX, arrowY + 2.5f);
    chevron.lineTo(arrowX + 4.0f, arrowY - 2.0f);
    g.setColour(juce::Colour(0xffffb74d));
    g.strokePath(chevron, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

RotarySpeakerAudioProcessorEditor::RotarySpeakerAudioProcessorEditor(RotarySpeakerAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&vintageLnf);

    // Row 1 (9 knobs)
    setupKnob(knobs[0],  "drive",      "TUBE DRIVE");
    setupKnob(knobs[1],  "dirt",       "DIRTY BIAS");
    setupKnob(knobs[2],  "slow_hz",    "HORN SLOW",  " Hz");
    setupKnob(knobs[3],  "fast_hz",    "HORN FAST",  " Hz");
    setupKnob(knobs[4],  "drum_speed", "DRUM SPEED", " Hz");
    setupKnob(knobs[17], "drum_slow",  "DRUM SLOW",  " Hz");
    setupKnob(knobs[5],  "horn_ramp",  "HORN RAMP",  " s");
    setupKnob(knobs[6],  "drum_ramp",  "DRUM RAMP",  " s");
    setupKnob(knobs[7],  "horn_mic",   "HORN MIC");
    setupKnob(knobs[8],  "drum_mic",   "DRUM MIC");

    // Row 2 (8 knobs) — knobs[9] is HAMMOND VOICE inside the separated Hammond section
    setupKnob(knobs[9],  "organ",      "HAMMOND VOICE");
    setupKnob(knobs[10], "xover",      "CROSSOVER",  " Hz");
    setupKnob(knobs[11], "doppler",    "DOPPLER");
    setupKnob(knobs[12], "spread",     "MIC SPREAD");
    setupKnob(knobs[13], "balance",    "HORN/DRUM");
    setupKnob(knobs[14], "cab_tone",   "CAB TONE",   " Hz");
    setupKnob(knobs[15], "mix",        "MIX");
    setupKnob(knobs[16], "level",      "OUTPUT");
    setupKnob(knobs[18], "demudder",   "DEMUDDER");
    setupKnob(knobs[19], "highs_tone", "HIGHS / TONE");

    // Hammond Drawbars (16', 8', 4', 2 2/3', 2')
    setupDrawbar(drawbars[0], "db_16",   "16'",  juce::Colour(0xffb56b2a));
    setupDrawbar(drawbars[1], "db_8",    "8'",   juce::Colour(0xffb56b2a));
    setupDrawbar(drawbars[2], "db_4",    "4'",   juce::Colour(0xfff7ebd7));
    setupDrawbar(drawbars[3], "db_2_23", "2⅔'",  juce::Colour(0xfff7ebd7));
    setupDrawbar(drawbars[4], "db_2",    "2'",   juce::Colour(0xff7cd4ff));

    placementLabel.setText("PLACEMENT", juce::dontSendNotification);
    placementLabel.setJustificationType(juce::Justification::centredLeft);
    placementLabel.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    placementLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff2e2c8));
    addAndMakeVisible(placementLabel);

    placementBox.addItemList({ "PRE AMP", "POST AMP" }, 1);
    placementBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xfffff6e5));
    addAndMakeVisible(placementBox);
    placementAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "placement", placementBox);

    speedLabel.setText("ROTOR MODE", juce::dontSendNotification);
    speedLabel.setJustificationType(juce::Justification::centredLeft);
    speedLabel.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    speedLabel.setColour(juce::Label::textColourId, juce::Colour(0xfff2e2c8));
    addAndMakeVisible(speedLabel);

    speedBox.addItemList({ "SLOW", "FAST", "BRAKE" }, 1);
    speedBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xfffff6e5));
    addAndMakeVisible(speedBox);
    speedAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "speed_mode", speedBox);

    setSize(1020, 730);
    startTimerHz(30);
}

RotarySpeakerAudioProcessorEditor::~RotarySpeakerAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void RotarySpeakerAudioProcessorEditor::timerCallback()
{
    animPhase += 0.035f;
    if (animPhase > 1000.0f) animPhase -= 1000.0f;

    for (size_t d = 0; d < drawbars.size(); ++d)
    {
        const int pct = static_cast<int>(std::round(drawbars[d].slider.getValue() * 100.0));
        drawbars[d].valueLabel.setText(juce::String(pct) + "%", juce::dontSendNotification);
    }

    repaint();
}

void RotarySpeakerAudioProcessorEditor::setupKnob(KnobSlot& slot, const juce::String& paramId,
                                                  const juce::String& text, const juce::String& suffix)
{
    slot.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slot.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 17);
    if (suffix.isNotEmpty())
        slot.slider.setTextValueSuffix(suffix);
    slot.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xfffff6e5));
    slot.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xd9120d0a));
    slot.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x77d4a373));
    addAndMakeVisible(slot.slider);

    slot.label.setText(text, juce::dontSendNotification);
    slot.label.setJustificationType(juce::Justification::centred);
    slot.label.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    slot.label.setColour(juce::Label::textColourId, juce::Colour(0xfff2e2c8));
    addAndMakeVisible(slot.label);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, paramId, slot.slider);
}

void RotarySpeakerAudioProcessorEditor::setupDrawbar(DrawbarSlot& slot, const juce::String& paramId,
                                                     const juce::String& text, juce::Colour capColour)
{
    slot.slider.setSliderStyle(juce::Slider::LinearVertical);
    slot.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slot.slider.setMouseDragSensitivity(130);
    slot.slider.setColour(juce::Slider::thumbColourId, capColour);
    addAndMakeVisible(slot.slider);

    slot.label.setText(text, juce::dontSendNotification);
    slot.label.setJustificationType(juce::Justification::centred);
    slot.label.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    slot.label.setColour(juce::Label::textColourId, juce::Colour(0xffffe2b5));
    addAndMakeVisible(slot.label);

    slot.valueLabel.setText("0%", juce::dontSendNotification);
    slot.valueLabel.setJustificationType(juce::Justification::centred);
    slot.valueLabel.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    slot.valueLabel.setColour(juce::Label::textColourId, capColour.brighter(0.25f));
    addAndMakeVisible(slot.valueLabel);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, paramId, slot.slider);
}

void RotarySpeakerAudioProcessorEditor::drawStageSmokeAndBeams(
    juce::Graphics& g, juce::Rectangle<float> area, float phase) const
{
    // Angled stage light beams from top-left (amber-gold) and top-right (stage crimson & cyan)
    juce::Path leftBeam;
    const float lStartX = area.getX() + area.getWidth() * 0.16f + std::sin(phase * 0.6f) * 18.0f;
    leftBeam.startNewSubPath(lStartX, area.getY());
    leftBeam.lineTo(lStartX + 44.0f, area.getY());
    leftBeam.lineTo(area.getX() + area.getWidth() * 0.48f, area.getBottom());
    leftBeam.lineTo(area.getX() + area.getWidth() * 0.05f, area.getBottom());
    leftBeam.closeSubPath();

    juce::ColourGradient leftBeamGrad(juce::Colour(0x34ffaa33), lStartX + 20.0f, area.getY(),
                                      juce::Colour(0x00ffaa33), area.getX() + area.getWidth() * 0.25f, area.getBottom(), false);
    g.setGradientFill(leftBeamGrad);
    g.fillPath(leftBeam);

    juce::Path rightBeam;
    const float rStartX = area.getX() + area.getWidth() * 0.78f + std::cos(phase * 0.5f) * 20.0f;
    rightBeam.startNewSubPath(rStartX - 24.0f, area.getY());
    rightBeam.lineTo(rStartX + 24.0f, area.getY());
    rightBeam.lineTo(area.getX() + area.getWidth() * 0.96f, area.getBottom());
    rightBeam.lineTo(area.getX() + area.getWidth() * 0.58f, area.getBottom());
    rightBeam.closeSubPath();

    juce::ColourGradient rightBeamGrad(juce::Colour(0x28ff4d6d), rStartX, area.getY(),
                                       juce::Colour(0x0038bdf8), area.getX() + area.getWidth() * 0.78f, area.getBottom(), false);
    g.setGradientFill(rightBeamGrad);
    g.fillPath(rightBeam);

    // Drifting stage smoke / haze puffs
    const float puffX1 = area.getX() + area.getWidth() * 0.28f + std::sin(phase * 0.8f) * 38.0f;
    const float puffY1 = area.getY() + area.getHeight() * 0.62f + std::cos(phase * 0.6f) * 10.0f;
    juce::ColourGradient smoke1(juce::Colour(0x24ead8c0), puffX1, puffY1,
                              juce::Colour(0x00ead8c0), puffX1 + 135.0f, puffY1, true);
    g.setGradientFill(smoke1);
    g.fillEllipse(puffX1 - 135.0f, puffY1 - 68.0f, 270.0f, 136.0f);

    const float puffX2 = area.getX() + area.getWidth() * 0.68f + std::cos(phase * 0.7f) * 42.0f;
    const float puffY2 = area.getY() + area.getHeight() * 0.54f + std::sin(phase * 0.9f) * 12.0f;
    juce::ColourGradient smoke2(juce::Colour(0x1fd8c3a5), puffX2, puffY2,
                              juce::Colour(0x00d8c3a5), puffX2 + 150.0f, puffY2, true);
    g.setGradientFill(smoke2);
    g.fillEllipse(puffX2 - 150.0f, puffY2 - 74.0f, 300.0f, 148.0f);
}

void RotarySpeakerAudioProcessorEditor::drawSpeakerCabinetMotif(
    juce::Graphics& g, juce::Rectangle<float> area, float pulse, juce::Colour coneAccent) const
{
    draw3DPanel(g, area, 8.0f, juce::Colour(0xff271f1a), juce::Colour(0xff14100d), juce::Colour(0x88d4a373));

    const float r = std::min(area.getWidth() * 0.34f, area.getHeight() * 0.38f);
    const float cx = area.getCentreX();
    const float cy = area.getCentreY() + 6.0f;

    // Speaker outer surround & ribs
    g.setColour(juce::Colour(0xff110d0b));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    for (int ring = 1; ring <= 3; ++ring)
    {
        const float rr = r * (0.32f + static_cast<float>(ring) * 0.21f);
        g.setColour(juce::Colour(0x38d4a373));
        g.drawEllipse(cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 1.0f);
    }

    // Pulsing speaker voice-coil / dust-cap glow
    const float capR = r * (0.28f + 0.04f * std::sin(pulse));
    juce::ColourGradient capGrad(coneAccent.brighter(0.35f), cx - capR * 0.3f, cy - capR * 0.3f,
                                 coneAccent.darker(0.45f), cx + capR * 0.4f, cy + capR * 0.4f, false);
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

    g.setColour(juce::Colour(0xffffcf87));
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText("ROTARY CABINET", static_cast<int>(area.getX() + 6.0f), static_cast<int>(area.getY() + 6.0f),
               static_cast<int>(area.getWidth() - 12.0f), 14, juce::Justification::centred);
}

void RotarySpeakerAudioProcessorEditor::draw3DPanel(
    juce::Graphics& g, juce::Rectangle<float> r, float corner,
    juce::Colour topCol, juce::Colour botCol, juce::Colour borderCol) const
{
    g.setColour(juce::Colour(0x99060403));
    g.fillRoundedRectangle(r.translated(0.0f, 3.0f), corner);

    juce::ColourGradient grad(topCol, r.getX(), r.getY(), botCol, r.getX(), r.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, corner);

    g.setColour(juce::Colour(0x38fff0d4));
    g.drawHorizontalLine(static_cast<int>(r.getY() + 1.5f), r.getX() + corner, r.getRight() - corner);

    g.setColour(borderCol);
    g.drawRoundedRectangle(r, corner, 1.3f);
}

void RotarySpeakerAudioProcessorEditor::drawJewelLight(
    juce::Graphics& g, float cx, float cy, float radius,
    juce::Colour glowColour, bool active) const
{
    if (active)
    {
        juce::ColourGradient halo(glowColour.withAlpha(0.60f), cx, cy,
                                glowColour.withAlpha(0.0f), cx + radius * 3.4f, cy, true);
        g.setGradientFill(halo);
        g.fillEllipse(cx - radius * 3.4f, cy - radius * 3.4f, radius * 6.8f, radius * 6.8f);
    }

    g.setColour(juce::Colour(0xff140f0c));
    g.fillEllipse(cx - radius - 1.5f, cy - radius - 1.5f, (radius + 1.5f) * 2.0f, (radius + 1.5f) * 2.0f);

    juce::ColourGradient jewel(active ? glowColour.brighter(0.45f) : glowColour.darker(0.65f),
                               cx - radius * 0.35f, cy - radius * 0.35f,
                               active ? glowColour.darker(0.25f) : juce::Colour(0xff1f1915),
                               cx + radius * 0.4f, cy + radius * 0.4f, false);
    g.setGradientFill(jewel);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colour(0x99ffffff));
    g.fillEllipse(cx - radius * 0.42f, cy - radius * 0.45f, radius * 0.45f, radius * 0.32f);
}

void RotarySpeakerAudioProcessorEditor::drawRotorMeter(
    juce::Graphics& g, juce::Rectangle<float> area, float angleRad,
    const juce::String& title, float hz, juce::Colour accent) const
{
    draw3DPanel(g, area, 8.0f, juce::Colour(0xff241c17), juce::Colour(0xff120e0b), juce::Colour(0x88d4a373));

    const float dialSize = area.getHeight() - 16.0f;
    const float cx = area.getX() + 10.0f + dialSize * 0.5f;
    const float cy = area.getCentreY();
    const float r = dialSize * 0.44f;

    juce::ColourGradient dialGrad(juce::Colour(0xff3d3025), cx - r * 0.4f, cy - r * 0.4f,
                                  juce::Colour(0xff17120e), cx + r * 0.4f, cy + r * 0.4f, false);
    g.setGradientFill(dialGrad);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(accent.withAlpha(0.85f));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.4f);

    const float dx = std::sin(angleRad) * (r * 0.85f);
    const float dy = -std::cos(angleRad) * (r * 0.85f);
    g.setColour(accent);
    g.drawLine(cx - dx, cy - dy, cx + dx, cy + dy, 2.8f);
    g.fillEllipse(cx + dx - 3.2f, cy + dy - 3.2f, 6.4f, 6.4f);

    auto textArea = area.withLeft(cx + r + 8.0f).reduced(2.0f, 8.0f);
    g.setColour(juce::Colour(0xfff2e2c8));
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText(title, textArea.removeFromTop(16.0f), juce::Justification::centredLeft);

    g.setColour(accent);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(juce::String(hz, 2) + " Hz", textArea, juce::Justification::centredLeft);
}

void RotarySpeakerAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Rich 3D dark stage backdrop
    juce::ColourGradient bgGrad(juce::Colour(0xff2b221b), bounds.getCentreX(), bounds.getY(),
                              juce::Colour(0xff120e0b), bounds.getCentreX(), bounds.getBottom(), true);
    g.setGradientFill(bgGrad);
    g.fillAll();

    // Stage lighting & smoke across the main interior
    drawStageSmokeAndBeams(g, bounds.reduced(34.0f, 8.0f), animPhase);

    const float cheekW = 32.0f;
    auto leftCheek = bounds.removeFromLeft(cheekW);
    auto rightCheek = bounds.removeFromRight(cheekW);

    auto drawWoodCheek = [&g](juce::Rectangle<float> c, bool isLeft)
    {
        juce::ColourGradient woodGrad(juce::Colour(0xff78492c), c.getX(), c.getY(),
                                      juce::Colour(0xff3b2011), c.getRight(), c.getY(), false);
        woodGrad.addColour(0.30, juce::Colour(0xff8e5836));
        woodGrad.addColour(0.72, juce::Colour(0xff4f2d19));
        g.setGradientFill(woodGrad);
        g.fillRect(c);

        g.setColour(juce::Colour(0x32140803));
        for (float gx = c.getX() + 4.0f; gx < c.getRight(); gx += 5.0f)
            g.drawVerticalLine(static_cast<int>(gx), c.getY(), c.getBottom());

        g.setColour(juce::Colour(0x55f5c78e));
        if (isLeft)
            g.drawVerticalLine(static_cast<int>(c.getRight() - 1.0f), c.getY(), c.getBottom());
        else
            g.drawVerticalLine(static_cast<int>(c.getX() + 1.0f), c.getY(), c.getBottom());
    };
    drawWoodCheek(leftCheek, true);
    drawWoodCheek(rightCheek, false);

    // Top vintage cloth grille header
    auto headerArea = bounds.removeFromTop(90.0f).reduced(10.0f, 8.0f);
    draw3DPanel(g, headerArea, 8.0f, juce::Colour(0xdd4a3c2f), juce::Colour(0xdd282018), juce::Colour(0xffd4a373));

    g.setColour(juce::Colour(0x24ebd5b3));
    for (float x = headerArea.getX() + 6.0f; x < headerArea.getRight() - 4.0f; x += 6.0f)
        g.drawVerticalLine(static_cast<int>(x), headerArea.getY() + 3.0f, headerArea.getBottom() - 3.0f);
    for (float y = headerArea.getY() + 6.0f; y < headerArea.getBottom() - 4.0f; y += 6.0f)
        g.drawHorizontalLine(static_cast<int>(y), headerArea.getX() + 3.0f, headerArea.getRight() - 3.0f);

    const int modeIdx = static_cast<int>(audioProcessor.apvts.getRawParameterValue("speed_mode")->load());
    const bool isPre = static_cast<int>(audioProcessor.apvts.getRawParameterValue("placement")->load()) == 0;
    drawJewelLight(g, 58.0f, 34.0f, 5.5f, juce::Colour(0xffff9f1c), modeIdx == 0);
    drawJewelLight(g, 58.0f, 56.0f, 5.5f, juce::Colour(0xffff4d29), modeIdx == 1);
    drawJewelLight(g, 76.0f, 56.0f, 5.5f, juce::Colour(0xff38b000), isPre);

    g.setColour(juce::Colour(0xffffbe55));
    g.setFont(juce::FontOptions(22.0f, juce::Font::bold));
    g.drawText("VINTAGE ROTARY", 74, 19, 270, 28, juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xffe6c295));
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.drawText("12AX7 TUBE  •  HAMMOND DRAWBARS  •  STAGE ROTOR", 74, 46, 360, 18, juce::Justification::centredLeft);

    drawRotorMeter(g, { 724.0f, 18.0f, 118.0f, 64.0f },
                   audioProcessor.uiHornAngle.load(), "HORN",
                   audioProcessor.uiHornSpeed.load(), juce::Colour(0xffffb347));
    drawRotorMeter(g, { 850.0f, 18.0f, 118.0f, 64.0f },
                   audioProcessor.uiDrumAngle.load(), "DRUM",
                   audioProcessor.uiDrumSpeed.load(), juce::Colour(0xff63d2ff));

    // Main control deck
    auto deckArea = bounds.reduced(10.0f, 4.0f);
    draw3DPanel(g, deckArea, 8.0f, juce::Colour(0xb82c251f), juce::Colour(0xd8181410), juce::Colour(0x77d4a373));

    // Separated Hammond Drawbar Section
    if (!hammondSectionBounds.isEmpty())
    {
        auto hRect = hammondSectionBounds.toFloat();
        draw3DPanel(g, hRect, 8.0f, juce::Colour(0xe63d2c1e), juce::Colour(0xf0211710), juce::Colour(0xffe0a96d));

        g.setColour(juce::Colour(0xffff9f1c));
        g.fillRoundedRectangle(hRect.getX() + 12.0f, hRect.getY() + 6.0f, hRect.getWidth() - 24.0f, 3.0f, 1.5f);

        g.setColour(juce::Colour(0xffffcf87));
        g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        g.drawText("HAMMOND DRAWBAR SECTION",
                   static_cast<int>(hRect.getX() + 10.0f),
                   static_cast<int>(hRect.getY() + 13.0f),
                   static_cast<int>(hRect.getWidth() - 20.0f), 16,
                   juce::Justification::centred);
    }

    // Speaker cabinet motif panel
    if (!speakerMotifBounds.isEmpty())
    {
        const float activeSpeed = std::max(audioProcessor.uiHornSpeed.load(), audioProcessor.uiDrumSpeed.load());
        drawSpeakerCabinetMotif(g, speakerMotifBounds.toFloat(),
                               animPhase * (1.0f + activeSpeed * 0.35f),
                               juce::Colour(0xffff9f1c));
    }
}

void RotarySpeakerAudioProcessorEditor::resized()
{
    placementLabel.setBounds(418, 24, 114, 14);
    placementBox.setBounds(418, 41, 114, 28);

    speedLabel.setBounds(540, 24, 114, 14);
    speedBox.setBounds(540, 41, 114, 28);

    auto area = getLocalBounds().reduced(28, 96);
    const int topOrder[10] = { 0, 1, 2, 3, 4, 17, 5, 6, 7, 8 };
    auto topRow = area.removeFromTop(110);
    auto lowerArea = area.reduced(0, 4);

    const int topW = topRow.getWidth() / 10;
    for (int idx : topOrder)
    {
        auto cell = topRow.removeFromLeft(topW).reduced(2);
        knobs[idx].label.setBounds(cell.removeFromTop(17));
        knobs[idx].slider.setBounds(cell);
    }

    // Generous Hammond Drawbar Section on the left with tall, easy-to-drag faders
    const int hammondWidth = 370;
    hammondSectionBounds = lowerArea.removeFromLeft(hammondWidth).reduced(2);
    lowerArea.removeFromLeft(10);

    auto hInner = hammondSectionBounds.reduced(10, 28);
    auto hKnobCell = hInner.removeFromTop(92);
    knobs[9].label.setBounds(hKnobCell.removeFromTop(16));
    knobs[9].slider.setBounds(hKnobCell);

    hInner.removeFromTop(6);
    const int dbW = hInner.getWidth() / static_cast<int>(drawbars.size());
    for (size_t d = 0; d < drawbars.size(); ++d)
    {
        auto slotArea = hInner.removeFromLeft(dbW).reduced(3, 0);
        drawbars[d].label.setBounds(slotArea.removeFromTop(17));
        drawbars[d].valueLabel.setBounds(slotArea.removeFromBottom(16));
        drawbars[d].slider.setBounds(slotArea);
    }

    // Right side: top 4 knobs (Crossover, Doppler, Mic Spread, Horn/Drum) with tight label-to-knob spacing
    auto rightTop = lowerArea.removeFromTop(126);
    lowerArea.removeFromTop(24); // Extra vertical separation before larger Cab Tone / Mix / Output knobs
    auto rightMidRow = lowerArea.removeFromTop(136);
    auto rightBot = lowerArea;

    const int rTopW = rightTop.getWidth() / 4;
    for (int i = 0; i < 4; ++i)
    {
        auto cell = rightTop.removeFromLeft(rTopW).reduced(4, 2);
        auto& slot = knobs[10 + static_cast<size_t>(i)];
        auto lblArea = cell.removeFromTop(15);
        slot.label.setBounds(lblArea);
        slot.slider.setBounds(cell.withTop(lblArea.getBottom() + 1));
    }

    const int rMidW = rightMidRow.getWidth() / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto cell = rightMidRow.removeFromLeft(rMidW).reduced(3, 0);
        auto& slot = knobs[14 + static_cast<size_t>(i)];
        auto lblArea = cell.removeFromTop(16);
        slot.label.setBounds(lblArea);
        slot.slider.setBounds(cell.withTop(lblArea.getBottom() + 2));
    }

    auto extraRow = rightBot.removeFromTop(104);
    const int extraIndices[2] = { 18, 19 };
    const int extraW = extraRow.getWidth() / 2;
    for (int idx : extraIndices)
    {
        auto cell = extraRow.removeFromLeft(extraW).reduced(6, 2);
        auto& slot = knobs[static_cast<size_t>(idx)];
        auto lblArea = cell.removeFromTop(15);
        slot.label.setBounds(lblArea);
        slot.slider.setBounds(cell.withTop(lblArea.getBottom() + 1));
    }

    speakerMotifBounds = rightBot.reduced(4, 4);
}

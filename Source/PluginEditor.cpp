#include "PluginEditor.h"
#include "BinaryData.h"
#include <cmath>

namespace
{
    // ---- Palette: midnight enamel, champagne gold, neon cyan --------------------------------
    const juce::Colour kInk     (0xff04061f);
    const juce::Colour kNavy    (0xff0a1146);
    const juce::Colour kIndigo  (0xff1a2a86);
    const juce::Colour kElectric(0xff3f7bff);
    const juce::Colour kCyan    (0xff62e8ff);
    const juce::Colour kIce     (0xffe3efff);
    const juce::Colour kGold    (0xffeccf94);
    const juce::Colour kGoldDeep(0xff8f6a3a);
    const juce::Colour kHot     (0xffff5fa2);

    constexpr float kPi = juce::MathConstants<float>::pi;

    juce::FontOptions spaced(float size, float kerning)
    {
        return juce::FontOptions(size, juce::Font::bold).withKerningFactor(kerning);
    }

    // soft neon stroke: wide faint halo + tight halo + crisp core
    void strokeGlow(juce::Graphics& g, const juce::Path& p, juce::Colour c, float w, float intensity)
    {
        using PST = juce::PathStrokeType;
        g.setColour(c.withAlpha(0.10f * intensity));
        g.strokePath(p, PST(w + 7.0f, PST::curved, PST::rounded));
        g.setColour(c.withAlpha(0.20f * intensity));
        g.strokePath(p, PST(w + 3.5f, PST::curved, PST::rounded));
        g.setColour(c);
        g.strokePath(p, PST(w, PST::curved, PST::rounded));
    }

    // concentric arcs (+ optional rays): the art-deco "fan" from the photo
    void drawDecoFan(juce::Graphics& g, juce::Point<float> c, float rInner, float rOuter, int arcs,
                     float a0, float a1, juce::Colour col, int rays = 0, float thick = 1.0f)
    {
        g.setColour(col);
        for (int i = 0; i < arcs; ++i)
        {
            const float r = rInner + (rOuter - rInner) * static_cast<float>(i) / static_cast<float>(std::max(1, arcs - 1));
            juce::Path p;
            p.addCentredArc(c.x, c.y, r, r, 0.0f, a0, a1, true);
            g.strokePath(p, juce::PathStrokeType(thick));
        }
        for (int k = 0; k < rays; ++k)
        {
            const float a = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(std::max(1, rays - 1));
            g.drawLine(c.x + rInner * std::sin(a), c.y - rInner * std::cos(a),
                       c.x + rOuter * std::sin(a), c.y - rOuter * std::cos(a), thick);
        }
    }
}

// ================================================================================================
//  Look & feel
// ================================================================================================
VintageRotaryLookAndFeel::VintageRotaryLookAndFeel()
{
    setColour(juce::ComboBox::textColourId, kIce);
    setColour(juce::ComboBox::arrowColourId, kCyan);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xf2070c3a));
    setColour(juce::PopupMenu::textColourId, kIce);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff2b44c9));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::Slider::textBoxHighlightColourId, kElectric.withAlpha(0.5f));
}

juce::Font VintageRotaryLookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return juce::Font(spaced(11.5f, 0.10f));
}

juce::Font VintageRotaryLookAndFeel::getPopupMenuFont()
{
    return juce::Font(spaced(12.0f, 0.08f));
}

void VintageRotaryLookAndFeel::drawRotarySlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float pos, float a0, float a1, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height)).reduced(2.0f);
    const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    if (radius <= 6.0f) return;

    const auto c = bounds.getCentre();
    const bool hot = slider.isMouseOverOrDragging();
    const float arcR  = radius * 0.78f;
    const float knobR = radius * 0.60f;
    const float angle = a0 + pos * (a1 - a0);

    // dark glass well
    {
        juce::ColourGradient well(kInk.withAlpha(0.15f), c.x, c.y, kInk.withAlpha(0.80f), c.x, c.y + radius, true);
        g.setGradientFill(well);
        g.fillEllipse(c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour(kIce.withAlpha(hot ? 0.22f : 0.10f));
        g.drawEllipse(c.x - radius + 0.5f, c.y - radius + 0.5f, radius * 2.0f - 1.0f, radius * 2.0f - 1.0f, 1.0f);
    }

    // deco tick crown
    constexpr int nTicks = 25;
    for (int i = 0; i < nTicks; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(nTicks - 1);
        const float ang = a0 + t * (a1 - a0);
        const bool major = (i % 6 == 0);
        const float r0 = arcR + 2.2f;
        const float r1 = r0 + radius * (major ? 0.11f : 0.06f);
        const bool lit = t <= pos + 0.001f && pos > 0.005f;
        g.setColour(lit ? kCyan.withAlpha(major ? 1.0f : 0.75f) : kIce.withAlpha(major ? 0.42f : 0.20f));
        g.drawLine(c.x + r0 * std::sin(ang), c.y - r0 * std::cos(ang),
                   c.x + r1 * std::sin(ang), c.y - r1 * std::cos(ang), major ? 1.5f : 1.0f);
    }

    // track + glowing value arc
    juce::Path track;
    track.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour(kIce.withAlpha(0.16f));
    g.strokePath(track, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (pos > 0.005f)
    {
        juce::Path val;
        val.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, a0, angle, true);
        strokeGlow(g, val, kCyan, 2.6f, hot ? 1.7f : 1.0f);
    }

    // cap: soft shadow, enamel body, brushed rings
    g.setColour(juce::Colours::black.withAlpha(0.28f));
    g.fillEllipse(c.x - knobR - 2.0f, c.y - knobR + 2.0f, (knobR + 2.0f) * 2.0f, (knobR + 2.0f) * 2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(c.x - knobR + 0.5f, c.y - knobR + 3.5f, knobR * 2.0f, knobR * 2.0f);

    juce::ColourGradient body(juce::Colour(0xff4d63d6), c.x - knobR * 0.40f, c.y - knobR * 0.55f,
                              juce::Colour(0xff050929), c.x + knobR * 0.45f, c.y + knobR * 0.85f, true);
    body.addColour(0.55, juce::Colour(0xff1b2a82));
    g.setGradientFill(body);
    g.fillEllipse(c.x - knobR, c.y - knobR, knobR * 2.0f, knobR * 2.0f);

    g.setColour(kIce.withAlpha(0.06f));
    for (int k = 1; k <= 5; ++k)
    {
        const float rr = knobR * (0.28f + 0.14f * static_cast<float>(k));
        g.drawEllipse(c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.8f);
    }

    // inner enamel face with a little deco fan engraved on it
    {
        const float fr = knobR * 0.60f;
        juce::ColourGradient face(juce::Colour(0xff10185a), c.x, c.y - fr, juce::Colour(0xff060a30), c.x, c.y + fr, false);
        g.setGradientFill(face);
        g.fillEllipse(c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f);
        g.setColour(kGold.withAlpha(0.35f));
        g.drawEllipse(c.x - fr, c.y - fr, fr * 2.0f, fr * 2.0f, 0.8f);
    }

    // champagne rim
    juce::ColourGradient rim(kGold, c.x, c.y - knobR, kGoldDeep, c.x, c.y + knobR, false);
    g.setGradientFill(rim);
    g.drawEllipse(c.x - knobR + 0.5f, c.y - knobR + 0.5f, knobR * 2.0f - 1.0f, knobR * 2.0f - 1.0f, 1.6f);

    // specular glint
    juce::Path spec;
    spec.addCentredArc(c.x, c.y, knobR * 0.86f, knobR * 0.86f, 0.0f, -2.1f, -0.7f, true);
    g.setColour(juce::Colours::white.withAlpha(0.30f));
    g.strokePath(spec, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // neon pointer
    juce::Path pointer;
    const float innerR = knobR * 0.26f;
    const float outerR = knobR * 0.86f;
    pointer.startNewSubPath(c.x + innerR * std::sin(angle), c.y - innerR * std::cos(angle));
    pointer.lineTo(c.x + outerR * std::sin(angle), c.y - outerR * std::cos(angle));
    g.setColour(kCyan.withAlpha(0.30f));
    g.strokePath(pointer, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xfff2fdff));
    g.strokePath(pointer, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void VintageRotaryLookAndFeel::drawLinearSlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPos, float, float,
    juce::Slider::SliderStyle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                        static_cast<float>(width), static_cast<float>(height));
    const bool hot = slider.isMouseOverOrDragging();
    const float trackX = bounds.getCentreX();
    const float topY = bounds.getY() + 8.0f;
    const float botY = bounds.getBottom() - 8.0f;
    const float span = std::max(12.0f, botY - topY);
    const float clampedY = juce::jlimit(topY, botY, sliderPos);
    const juce::Colour capCol = slider.findColour(juce::Slider::thumbColourId);

    // recessed glass channel
    const float grooveW = std::min(14.0f, bounds.getWidth() * 0.44f);
    juce::Rectangle<float> groove(trackX - grooveW * 0.5f, topY, grooveW, span);
    juce::ColourGradient chan(kInk.withAlpha(0.92f), groove.getX(), 0.0f, juce::Colour(0xff0c1550).withAlpha(0.85f), groove.getRight(), 0.0f, false);
    g.setGradientFill(chan);
    g.fillRoundedRectangle(groove, 5.0f);
    g.setColour(kIce.withAlpha(hot ? 0.40f : 0.22f));
    g.drawRoundedRectangle(groove, 5.0f, 1.0f);

    // tick marks
    for (int t = 0; t <= 4; ++t)
    {
        const float ty = topY + span * (static_cast<float>(t) / 4.0f);
        const bool major = (t == 0 || t == 4);
        g.setColour(kGold.withAlpha(major ? 0.65f : 0.35f));
        const float len = major ? grooveW * 0.50f : grooveW * 0.30f;
        g.drawHorizontalLine(static_cast<int>(ty), trackX - grooveW * 0.60f - len, trackX - grooveW * 0.60f);
        g.drawHorizontalLine(static_cast<int>(ty), trackX + grooveW * 0.60f, trackX + grooveW * 0.60f + len);
    }

    // glowing column from handle down
    const float fillH = std::max(0.0f, botY - clampedY);
    if (fillH > 1.0f)
    {
        juce::Rectangle<float> col(trackX - (grooveW * 0.5f - 2.0f), clampedY,
                                   std::max(4.0f, grooveW - 4.0f), fillH);
        g.setColour(capCol.withAlpha(0.14f));
        g.fillRoundedRectangle(col.expanded(3.0f, 0.0f), 5.0f);
        juce::ColourGradient fillGrad(capCol.withAlpha(0.95f), trackX, clampedY,
                                      capCol.withAlpha(0.18f), trackX, botY, false);
        g.setGradientFill(fillGrad);
        g.fillRoundedRectangle(col, 3.0f);
    }

    // enamel + champagne drawbar handle
    const float capW = std::min(30.0f, bounds.getWidth() - 6.0f);
    const float capH = 16.0f;
    juce::Rectangle<float> cap(trackX - capW * 0.5f, clampedY - capH * 0.5f, capW, capH);

    if (hot)
    {
        g.setColour(capCol.withAlpha(0.22f));
        g.fillRoundedRectangle(cap.expanded(4.0f), 6.0f);
    }
    g.setColour(juce::Colours::black.withAlpha(0.60f));
    g.fillRoundedRectangle(cap.translated(0.0f, 3.0f), 4.0f);

    juce::ColourGradient paddle(capCol.brighter(0.45f), 0.0f, cap.getY(), capCol.darker(0.55f), 0.0f, cap.getBottom(), false);
    g.setGradientFill(paddle);
    g.fillRoundedRectangle(cap, 4.0f);

    g.setColour(juce::Colours::black.withAlpha(0.35f));
    for (int k = -1; k <= 1; ++k)
        g.drawHorizontalLine(static_cast<int>(cap.getCentreY() + static_cast<float>(k) * 3.0f), cap.getX() + 6.0f, cap.getRight() - 6.0f);
    g.setColour(juce::Colours::white.withAlpha(0.45f));
    g.drawHorizontalLine(static_cast<int>(cap.getY() + 2.0f), cap.getX() + 5.0f, cap.getRight() - 5.0f);

    juce::ColourGradient edge(kGold, 0.0f, cap.getY(), kGoldDeep, 0.0f, cap.getBottom(), false);
    g.setGradientFill(edge);
    g.drawRoundedRectangle(cap.reduced(0.5f), 4.0f, 1.2f);
}

void VintageRotaryLookAndFeel::drawComboBox(
    juce::Graphics& g, int width, int height, bool isDown,
    int, int, int, int, juce::ComboBox& box)
{
    auto b = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    const float corner = b.getHeight() * 0.5f;
    const bool hot = box.isMouseOver(true) || isDown;

    juce::ColourGradient fill(juce::Colour(0xff25379f).withAlpha(0.85f), 0.0f, b.getY(),
                              juce::Colour(0xff070c3a).withAlpha(0.92f), 0.0f, b.getBottom(), false);
    g.setGradientFill(fill);
    g.fillRoundedRectangle(b, corner);

    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawHorizontalLine(2, b.getX() + corner * 0.8f, b.getRight() - corner * 0.8f);

    juce::ColourGradient edge(kGold, 0.0f, b.getY(), kGoldDeep, 0.0f, b.getBottom(), false);
    g.setGradientFill(edge);
    g.drawRoundedRectangle(b, corner, hot ? 1.8f : 1.2f);

    const float ax = b.getRight() - corner * 0.9f - 2.0f;
    const float ay = b.getCentreY();
    juce::Path chevron;
    chevron.startNewSubPath(ax - 4.0f, ay - 2.0f);
    chevron.lineTo(ax, ay + 2.5f);
    chevron.lineTo(ax + 4.0f, ay - 2.0f);
    strokeGlow(g, chevron, kCyan, 1.7f, hot ? 1.6f : 0.8f);
}

// ================================================================================================
//  Editor
// ================================================================================================
RotarySpeakerAudioProcessorEditor::RotarySpeakerAudioProcessorEditor(RotarySpeakerAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&vintageLnf);

    // Background photo + a soft pre-blurred copy used as the "frosted glass" behind panels
    bgImage = juce::ImageCache::getFromMemory(BinaryData::background_jpg, BinaryData::background_jpgSize);
    if (bgImage.isValid())
    {
        auto small = bgImage.rescaled(std::max(8, bgImage.getWidth() / 10), std::max(8, bgImage.getHeight() / 10),
                                      juce::Graphics::highResamplingQuality)
                            .convertedToFormat(juce::Image::ARGB);
        juce::Image blurred(juce::Image::ARGB, small.getWidth(), small.getHeight(), true);
        juce::ImageConvolutionKernel kernel(5);
        kernel.createGaussianBlur(1.8f);
        kernel.applyToImage(blurred, small, blurred.getBounds());
        bgBlur = blurred;
    }

    // Row 1 (10 knobs)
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

    // Row 2 — knobs[9] is HAMMOND VOICE inside the separated Hammond section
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

    // Tone focus knobs under Demudder and Highs
    setupKnob(knobs[20], "demud_freq", "FREQ", " Hz");
    setupKnob(knobs[21], "demud_q",    "Q");
    setupKnob(knobs[22], "highs_freq", "FREQ", " Hz");
    setupKnob(knobs[23], "highs_q",    "Q");
    for (size_t i = 20; i < 24; ++i)
    {
        knobs[i].slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 60, 14);
        knobs[i].label.setFont(spaced(8.5f, 0.08f));
    }

    presetLabel.setText("PRESET", juce::dontSendNotification);
    presetLabel.setFont(spaced(9.5f, 0.14f));
    presetLabel.setColour(juce::Label::textColourId, kGold);
    addAndMakeVisible(presetLabel);
    // Preset menu: the preset folder is only read when the menu is opened (never while the window is created)
    presetButton.setButtonText(audioProcessor.getPresetName());
    presetButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff16215f));
    presetButton.setColour(juce::TextButton::textColourOffId, kIce);
    addAndMakeVisible(presetButton);
    presetButton.onClick = [this]
    {
        refreshPresetList();
        juce::PopupMenu menu;
        menu.addItem(1, "Default");
        menu.addSeparator();
        for (int i = 0; i < presetFiles.size(); ++i)
            menu.addItem(i + 2, presetFiles[i].getFileNameWithoutExtension());

        juce::Component::SafePointer<RotarySpeakerAudioProcessorEditor> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&presetButton), [safe](int id)
        {
            if (safe == nullptr || id == 0)
                return;
            if (id == 1)
                safe->audioProcessor.resetToDefaults();
            else if (! safe->audioProcessor.loadPreset(safe->presetFiles[id - 2]))
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Preset",
                                                       "That file could not be loaded.");
            safe->shownPreset.clear();
        });
    };
    orderBox.addItemList({ "TUBE > ORGAN", "ORGAN > TUBE" }, 1);
    eqPosBox.addItemList({ "EQ: POST ROTARY", "EQ: PRE TUBE" }, 1);
    orderBox.setTooltip("Order of the Tube Drive and Hammond sections");
    eqPosBox.setTooltip("Demudder and Highs/Tone: after the rotary, or before the tube stage");
    for (auto* box : { &orderBox, &eqPosBox })
    {
        box->setColour(juce::ComboBox::textColourId, kIce);
        addAndMakeVisible(box);
    }
    orderAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "order", orderBox);
    eqPosAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(audioProcessor.apvts, "eq_pos", eqPosBox);

    for (auto* button : { &saveButton, &loadButton })
    {
        button->setColour(juce::TextButton::buttonColourId, juce::Colour(0xff16215f));
        button->setColour(juce::TextButton::textColourOffId, kIce);
        addAndMakeVisible(button);
    }
    saveButton.onClick = [this] { choosePresetFile(true); };
    loadButton.onClick = [this] { choosePresetFile(false); };

    // Hammond Drawbars
    const juce::Colour brown(0xffe3a94f), white(0xffe9f2ff);
    setupDrawbar(drawbars[0], "db_16",   "16'", brown);
    setupDrawbar(drawbars[1], "db_5_13", juce::String::fromUTF8("5\xe2\x85\x93'"), brown);
    setupDrawbar(drawbars[2], "db_8",    "8'", white);
    setupDrawbar(drawbars[3], "db_4",    "4'", white);
    setupDrawbar(drawbars[4], "db_2_23", juce::String::fromUTF8("2\xe2\x85\x94'"), kCyan);
    setupDrawbar(drawbars[5], "db_2",    "2'", white);
    setupDrawbar(drawbars[6], "db_1_35", juce::String::fromUTF8("1\xe2\x85\x97'"), kCyan);
    setupDrawbar(drawbars[7], "db_1_13", juce::String::fromUTF8("1\xe2\x85\x93'"), kCyan);
    setupDrawbar(drawbars[8], "db_1",    "1'", white);

    placementLabel.setText("PLACEMENT", juce::dontSendNotification);
    placementLabel.setJustificationType(juce::Justification::centredLeft);
    placementLabel.setFont(spaced(9.5f, 0.14f));
    placementLabel.setColour(juce::Label::textColourId, kGold);
    addAndMakeVisible(placementLabel);

    placementBox.addItemList({ "PRE AMP", "POST AMP" }, 1);
    placementBox.setColour(juce::ComboBox::textColourId, kIce);
    addAndMakeVisible(placementBox);
    placementAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "placement", placementBox);

    speedLabel.setText("ROTOR MODE", juce::dontSendNotification);
    speedLabel.setJustificationType(juce::Justification::centredLeft);
    speedLabel.setFont(spaced(9.5f, 0.14f));
    speedLabel.setColour(juce::Label::textColourId, kGold);
    addAndMakeVisible(speedLabel);

    speedBox.addItemList({ "SLOW", "FAST", "BRAKE" }, 1);
    speedBox.setColour(juce::ComboBox::textColourId, kIce);
    addAndMakeVisible(speedBox);
    speedAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.apvts, "speed_mode", speedBox);

    setSize(1020, 784);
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

    if (const auto name = audioProcessor.getPresetName(); name != shownPreset)
    {
        shownPreset = name;
        presetButton.setButtonText(name);
    }

    repaint();
}

void RotarySpeakerAudioProcessorEditor::refreshPresetList()
{
    presetFiles = RotarySpeakerAudioProcessor::getPresetFolder().findChildFiles(
        juce::File::findFiles, false, juce::String("*") + RotarySpeakerAudioProcessor::presetExtension);
    presetFiles.sort();
    shownPreset.clear();
}

void RotarySpeakerAudioProcessorEditor::choosePresetFile(bool saving)
{
    const auto folder = RotarySpeakerAudioProcessor::getPresetFolder();
    folder.createDirectory();
    const juce::String ext(RotarySpeakerAudioProcessor::presetExtension);

    fileChooser = std::make_unique<juce::FileChooser>(saving ? "Save preset" : "Load preset",
        saving ? folder.getChildFile("My Preset" + ext) : folder, "*" + ext);

    const int flags = juce::FileBrowserComponent::canSelectFiles
        | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                  : juce::FileBrowserComponent::openMode);

    juce::Component::SafePointer<RotarySpeakerAudioProcessorEditor> safe(this);
    fileChooser->launchAsync(flags, [safe, saving, ext](const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();
        if (safe == nullptr || file == juce::File())
            return;

        const bool ok = saving ? safe->audioProcessor.savePreset(file.withFileExtension(ext))
                               : safe->audioProcessor.loadPreset(file);
        if (! ok)
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Preset",
                saving ? "The preset could not be saved." : "That file could not be loaded.");
        safe->refreshPresetList();
    });
}

void RotarySpeakerAudioProcessorEditor::drawMicSpread(juce::Graphics& g, juce::Rectangle<float> area, float spread) const
{
    const float cx = area.getCentreX();
    const float sourceY = area.getBottom() - 5.0f;
    const float micY = area.getY() + 9.0f;
    const float offset = 7.0f + spread * (area.getWidth() * 0.5f - 22.0f);

    g.setColour(kInk.withAlpha(0.70f));
    g.fillRoundedRectangle(area, 8.0f);
    g.setColour(kGold.withAlpha(0.35f));
    g.drawRoundedRectangle(area, 8.0f, 1.0f);

    for (const float side : { -1.0f, 1.0f })
    {
        const juce::Point<float> mic(cx + side * offset, micY);
        g.setColour(kCyan.withAlpha(0.35f));
        g.drawLine(cx, sourceY, mic.x, mic.y, 1.0f);

        // handle points away from the source, round head faces it
        const auto dir = (mic - juce::Point<float>(cx, sourceY));
        const auto unit = dir / std::max(1.0f, dir.getDistanceFromOrigin());
        g.setColour(kIce);
        g.drawLine({ mic, mic + unit * 8.0f }, 2.6f);
        g.setColour(kCyan);
        g.fillEllipse(mic.x - 3.5f, mic.y - 3.5f, 7.0f, 7.0f);

        g.setColour(kGold);
        g.setFont(spaced(8.0f, 0.0f));
        g.drawText(side < 0.0f ? "L" : "R",
                   juce::Rectangle<float>(side < 0.0f ? area.getX() + 4.0f : area.getRight() - 14.0f,
                                          area.getBottom() - 13.0f, 10.0f, 10.0f),
                   juce::Justification::centred);
    }

    g.setColour(kGold);
    g.fillEllipse(cx - 4.0f, sourceY - 4.0f, 8.0f, 8.0f);
}

void RotarySpeakerAudioProcessorEditor::setupKnob(KnobSlot& slot, const juce::String& paramId,
                                                  const juce::String& text, const juce::String& suffix)
{
    slot.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slot.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 17);
    if (suffix.isNotEmpty())
        slot.slider.setTextValueSuffix(suffix);
    slot.slider.setColour(juce::Slider::textBoxTextColourId, kIce);
    slot.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xb3050a2c));
    slot.slider.setColour(juce::Slider::textBoxOutlineColourId, kCyan.withAlpha(0.28f));
    addAndMakeVisible(slot.slider);

    slot.label.setText(text, juce::dontSendNotification);
    slot.label.setJustificationType(juce::Justification::centred);
    slot.label.setFont(spaced(9.5f, 0.10f));
    slot.label.setColour(juce::Label::textColourId, kIce.withAlpha(0.92f));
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
    slot.label.setFont(spaced(11.0f, 0.06f));
    slot.label.setColour(juce::Label::textColourId, kGold);
    addAndMakeVisible(slot.label);

    slot.valueLabel.setText("0%", juce::dontSendNotification);
    slot.valueLabel.setJustificationType(juce::Justification::centred);
    slot.valueLabel.setFont(spaced(9.5f, 0.04f));
    slot.valueLabel.setColour(juce::Label::textColourId, capColour.brighter(0.25f));
    addAndMakeVisible(slot.valueLabel);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.apvts, paramId, slot.slider);
}

// ------------------------------------------------------------------------------------------------
//  Static artwork
// ------------------------------------------------------------------------------------------------
void RotarySpeakerAudioProcessorEditor::drawGlassPanel(
    juce::Graphics& g, juce::Rectangle<float> r, float corner,
    juce::Colour tint, float tintAlpha, juce::Colour border) const
{
    juce::Path p;
    p.addRoundedRectangle(r, corner);

    juce::DropShadow(juce::Colour(0xdd000010), 16, { 0, 6 }).drawForPath(g, p);

    {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(p);

        if (gradedBg.isValid())
        {
            // the graded photo, kept sharp so the deco pattern shows through the glass ...
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImage(gradedBg, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);
            // ... plus a soft frosted layer to calm it down behind the controls
            if (bgBlur.isValid())
            {
                g.setOpacity(0.22f);
                g.drawImage(bgBlur, getLocalBounds().toFloat(), juce::RectanglePlacement::fillDestination);
            }
        }
        g.setColour(tint.withAlpha(tintAlpha));
        g.fillRect(r);

        juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.10f), 0.0f, r.getY(),
                                   juce::Colours::white.withAlpha(0.0f), 0.0f, r.getY() + r.getHeight() * 0.45f, false);
        g.setGradientFill(sheen);
        g.fillRect(r);

        juce::ColourGradient shade(kInk.withAlpha(0.0f), 0.0f, r.getY() + r.getHeight() * 0.55f,
                                   kInk.withAlpha(0.38f), 0.0f, r.getBottom(), false);
        g.setGradientFill(shade);
        g.fillRect(r);
    }

    juce::ColourGradient edge(border.withAlpha(0.95f), 0.0f, r.getY(), border.withAlpha(0.28f), 0.0f, r.getBottom(), false);
    g.setGradientFill(edge);
    g.drawRoundedRectangle(r, corner, 1.3f);

    g.setColour(juce::Colours::white.withAlpha(0.09f));
    g.drawRoundedRectangle(r.reduced(2.0f), std::max(1.0f, corner - 2.0f), 1.0f);
}

void RotarySpeakerAudioProcessorEditor::drawDecoCheek(juce::Graphics& g, juce::Rectangle<float> c, bool isLeft) const
{
    juce::ColourGradient base(kNavy.withAlpha(0.88f), c.getX(), 0.0f, kInk.withAlpha(0.92f), c.getRight(), 0.0f, false);
    if (!isLeft) base = juce::ColourGradient(kInk.withAlpha(0.92f), c.getX(), 0.0f, kNavy.withAlpha(0.88f), c.getRight(), 0.0f, false);
    g.setGradientFill(base);
    g.fillRect(c);

    // stacked fans echo the scalloped pattern of the background photo
    {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(c.toNearestInt());
        const float step = 30.0f;
        for (float y = c.getY() + 6.0f; y < c.getBottom(); y += step)
        {
            drawDecoFan(g, { c.getCentreX(), y + step * 0.62f }, 4.0f, 14.0f, 4,
                        -kPi * 0.5f, kPi * 0.5f, kGold.withAlpha(0.30f), 0, 1.0f);
            g.setColour(kCyan.withAlpha(0.16f));
            g.drawVerticalLine(static_cast<int>(c.getCentreX()), y + step * 0.62f - 14.0f, y + step * 0.62f);
        }
    }

    g.setColour(kGold.withAlpha(0.55f));
    g.drawVerticalLine(static_cast<int>(isLeft ? c.getRight() - 1.0f : c.getX()), c.getY(), c.getBottom());
    g.setColour(kGold.withAlpha(0.18f));
    g.drawVerticalLine(static_cast<int>(isLeft ? c.getRight() - 4.0f : c.getX() + 3.0f), c.getY(), c.getBottom());
}

void RotarySpeakerAudioProcessorEditor::drawDivider(juce::Graphics& g, float y, float x0, float x1) const
{
    const float mid = (x0 + x1) * 0.5f;
    juce::ColourGradient lg(kGold.withAlpha(0.0f), x0, y, kGold.withAlpha(0.65f), mid - 14.0f, y, false);
    g.setGradientFill(lg);
    g.fillRect(x0, y, mid - 14.0f - x0, 1.0f);
    juce::ColourGradient rg(kGold.withAlpha(0.65f), mid + 14.0f, y, kGold.withAlpha(0.0f), x1, y, false);
    g.setGradientFill(rg);
    g.fillRect(mid + 14.0f, y, x1 - mid - 14.0f, 1.0f);

    juce::Path d;
    d.addQuadrilateral(mid - 6.0f, y + 0.5f, mid, y - 4.5f, mid + 6.0f, y + 0.5f, mid, y + 5.5f);
    g.setColour(kInk.withAlpha(0.9f));
    g.fillPath(d);
    g.setColour(kGold);
    g.strokePath(d, juce::PathStrokeType(1.1f));
    g.setColour(kCyan);
    g.fillEllipse(mid - 1.5f, y - 1.0f, 3.0f, 3.0f);
}

void RotarySpeakerAudioProcessorEditor::bakeStaticLayer(float scale)
{
    const int w = getWidth(), h = getHeight();
    if (w <= 0 || h <= 0) return;

    bakedScale = scale;
    staticLayer = juce::Image(juce::Image::ARGB, juce::roundToInt(static_cast<float>(w) * scale),
                              juce::roundToInt(static_cast<float>(h) * scale), true);
    juce::Graphics g(staticLayer);
    g.addTransform(juce::AffineTransform::scale(scale));

    const auto full = getLocalBounds().toFloat();

    // --- photographic backdrop ---------------------------------------------------------------
    if (bgImage.isValid())
    {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(bgImage, full, juce::RectanglePlacement::fillDestination);
    }
    else
    {
        g.setGradientFill(juce::ColourGradient(kIndigo, full.getCentreX(), 0.0f, kInk, full.getCentreX(), full.getBottom(), false));
        g.fillAll();
    }
    {
        juce::ColourGradient tone(kNavy.withAlpha(0.05f), 0.0f, 0.0f, kInk.withAlpha(0.42f), 0.0f, full.getBottom(), false);
        g.setGradientFill(tone);
        g.fillRect(full);

        juce::ColourGradient vig(kInk.withAlpha(0.0f), full.getCentreX(), full.getCentreY(),
                                 kInk.withAlpha(0.42f), full.getX(), full.getY(), true);
        g.setGradientFill(vig);
        g.fillRect(full);
    }

    gradedBg = staticLayer.createCopy();

    // --- side rails -------------------------------------------------------------------------
    const float cheekW = 32.0f;
    drawDecoCheek(g, { 0.0f, 0.0f, cheekW, full.getHeight() }, true);
    drawDecoCheek(g, { full.getWidth() - cheekW, 0.0f, cheekW, full.getHeight() }, false);

    // --- header ------------------------------------------------------------------------------
    const auto hdr = headerBounds.toFloat();
    drawGlassPanel(g, hdr, 10.0f, kNavy, 0.40f, kGold);
    g.setColour(kGold.withAlpha(0.22f));
    g.drawRoundedRectangle(hdr.reduced(5.0f), 7.0f, 1.0f);

    // title: "VINTAGE" in ice, "ROTARY" in champagne
    {
        const juce::Font tf(spaced(21.0f, 0.12f));
        juce::GlyphArrangement ga;
        ga.addLineOfText(tf, "HAMMOND ", 0.0f, 0.0f);
        const float vw = ga.getBoundingBox(0, -1, true).getWidth();

        const float tx = 170.0f, ty = 17.0f;
        g.setFont(tf);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawText("HAMMOND", juce::Rectangle<float>(tx + 1.5f, ty + 2.0f, 300.0f, 30.0f), juce::Justification::centredLeft);
        g.drawText("ROTARY",  juce::Rectangle<float>(tx + vw + 1.5f, ty + 2.0f, 300.0f, 30.0f), juce::Justification::centredLeft);
        g.setColour(kIce);
        g.drawText("HAMMOND", juce::Rectangle<float>(tx, ty, 300.0f, 30.0f), juce::Justification::centredLeft);
        g.setColour(kGold);
        g.drawText("ROTARY",  juce::Rectangle<float>(tx + vw, ty, 300.0f, 30.0f), juce::Justification::centredLeft);

        g.setFont(spaced(8.5f, 0.14f));
        g.setColour(kCyan.withAlpha(0.85f));
        g.drawText(juce::String::fromUTF8("VULE AUDIO  \xe2\x80\xa2  TUBE  \xe2\x80\xa2  ROTOR"), juce::Rectangle<float>(tx + 1.0f, 49.0f, 240.0f, 14.0f),
                   juce::Justification::centredLeft);
    }

    // jewel captions
    g.setFont(spaced(7.5f, 0.14f));
    g.setColour(kIce.withAlpha(0.65f));
    g.drawText("SLOW", juce::Rectangle<float>(64.0f - 20.0f, 52.0f, 40.0f, 11.0f), juce::Justification::centred);
    g.drawText("FAST", juce::Rectangle<float>(98.0f - 20.0f, 52.0f, 40.0f, 11.0f), juce::Justification::centred);
    g.drawText("PRE",  juce::Rectangle<float>(132.0f - 20.0f, 52.0f, 40.0f, 11.0f), juce::Justification::centred);

    // meter frames
    drawGlassPanel(g, hornMeterBounds.toFloat(), 9.0f, kInk, 0.40f, kGold);
    drawGlassPanel(g, drumMeterBounds.toFloat(), 9.0f, kInk, 0.40f, kCyan);

    // --- main deck ---------------------------------------------------------------------------
    drawGlassPanel(g, deckBounds.toFloat(), 12.0f, kNavy, 0.20f, kGold);
    drawDivider(g, 246.0f, static_cast<float>(deckBounds.getX()) + 14.0f, static_cast<float>(deckBounds.getRight()) - 14.0f);
    drawDivider(g, 700.0f, static_cast<float>(deckBounds.getX()) + 14.0f, static_cast<float>(deckBounds.getRight()) - 14.0f);

    // --- Hammond drawbar section ------------------------------------------------------------
    if (!hammondSectionBounds.isEmpty())
    {
        auto hRect = hammondSectionBounds.toFloat();
        drawGlassPanel(g, hRect, 10.0f, kInk, 0.36f, kGold);

        juce::ColourGradient bar(kGold, hRect.getX() + 12.0f, 0.0f, kCyan, hRect.getRight() - 12.0f, 0.0f, false);
        g.setGradientFill(bar);
        g.fillRoundedRectangle(hRect.getX() + 12.0f, hRect.getY() + 7.0f, hRect.getWidth() - 24.0f, 2.5f, 1.25f);

        g.setColour(kGold);
        g.setFont(spaced(10.0f, 0.22f));
        g.drawText("HAMMOND DRAWBARS", juce::Rectangle<float>(hRect.getX() + 10.0f, hRect.getY() + 12.0f, hRect.getWidth() - 20.0f, 16.0f),
                   juce::Justification::centred);
    }

    // --- rotary cabinet panel ---------------------------------------------------------------
    if (!speakerMotifBounds.isEmpty())
        drawGlassPanel(g, speakerMotifBounds.toFloat(), 10.0f, kInk, 0.42f, kGold);
}

// ------------------------------------------------------------------------------------------------
//  Animated artwork
// ------------------------------------------------------------------------------------------------
void RotarySpeakerAudioProcessorEditor::drawShimmer(juce::Graphics& g, juce::Rectangle<float> area, float phase) const
{
    // slow breathing glint, top-right (echoes the highlight in the photo)
    {
        const float breathe = 0.10f + 0.05f * std::sin(phase * 0.55f);
        juce::ColourGradient glint(kElectric.withAlpha(breathe), area.getRight() - 40.0f, area.getY() + 10.0f,
                                   kElectric.withAlpha(0.0f), area.getRight() - 420.0f, area.getY() + 240.0f, true);
        g.setGradientFill(glint);
        g.fillRect(area);
    }

    // diagonal light band gliding over the glass
    juce::Graphics::ScopedSaveState ss(g);
    const float t = std::fmod(phase * 0.085f, 1.0f);
    const float w = area.getWidth(), h = area.getHeight();
    g.addTransform(juce::AffineTransform::rotation(0.38f, area.getCentreX(), area.getCentreY()));
    const float bandW = w * 0.20f;
    const float bandX = area.getX() - w * 0.6f + t * w * 2.2f;
    juce::ColourGradient band(juce::Colours::white.withAlpha(0.0f), bandX, 0.0f,
                              juce::Colours::white.withAlpha(0.0f), bandX + bandW, 0.0f, false);
    band.addColour(0.5, juce::Colour(0xffcfe3ff).withAlpha(0.06f));
    g.setGradientFill(band);
    g.fillRect(bandX, -h, bandW, h * 3.0f);
}

void RotarySpeakerAudioProcessorEditor::drawJewelLight(
    juce::Graphics& g, float cx, float cy, float radius,
    juce::Colour glowColour, bool active) const
{
    if (active)
    {
        juce::ColourGradient halo(glowColour.withAlpha(0.55f), cx, cy, glowColour.withAlpha(0.0f), cx + radius * 3.6f, cy, true);
        g.setGradientFill(halo);
        g.fillEllipse(cx - radius * 3.6f, cy - radius * 3.6f, radius * 7.2f, radius * 7.2f);
    }

    // bezel
    juce::ColourGradient bez(kGold, cx, cy - radius, kGoldDeep, cx, cy + radius + 2.0f, false);
    g.setGradientFill(bez);
    g.fillEllipse(cx - radius - 2.0f, cy - radius - 2.0f, (radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f);
    g.setColour(kInk);
    g.fillEllipse(cx - radius - 0.8f, cy - radius - 0.8f, (radius + 0.8f) * 2.0f, (radius + 0.8f) * 2.0f);

    juce::ColourGradient jewel(active ? glowColour.brighter(0.55f) : glowColour.darker(0.80f), cx - radius * 0.35f, cy - radius * 0.35f,
                               active ? glowColour.darker(0.25f) : kInk, cx + radius * 0.45f, cy + radius * 0.45f, true);
    g.setGradientFill(jewel);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    g.setColour(juce::Colours::white.withAlpha(active ? 0.75f : 0.25f));
    g.fillEllipse(cx - radius * 0.46f, cy - radius * 0.52f, radius * 0.5f, radius * 0.34f);
}

void RotarySpeakerAudioProcessorEditor::drawRotorMeter(
    juce::Graphics& g, juce::Rectangle<float> area, float angleRad,
    const juce::String& title, float hz, juce::Colour accent) const
{
    const float dialSize = area.getHeight() - 14.0f;
    const float cx = area.getX() + 9.0f + dialSize * 0.5f;
    const float cy = area.getCentreY();
    const float r = dialSize * 0.5f;

    juce::ColourGradient dialGrad(juce::Colour(0xff25349a), cx - r * 0.4f, cy - r * 0.5f,
                                  juce::Colour(0xff040728), cx + r * 0.5f, cy + r * 0.6f, true);
    g.setGradientFill(dialGrad);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    // motion trail (fading sectors behind the needle)
    for (int j = 0; j < 8; ++j)
    {
        const float a1 = angleRad - 0.16f * static_cast<float>(j);
        const float a0 = a1 - 0.16f;
        juce::Path wedge;
        wedge.addPieSegment(cx - r * 0.9f, cy - r * 0.9f, r * 1.8f, r * 1.8f, a0, a1, 0.0f);
        g.setColour(accent.withAlpha(0.26f * (1.0f - static_cast<float>(j) / 8.0f)));
        g.fillPath(wedge);
    }

    // ticks
    for (int i = 0; i < 12; ++i)
    {
        const float a = static_cast<float>(i) * kPi / 6.0f;
        const float r0 = r * (i % 3 == 0 ? 0.74f : 0.84f);
        g.setColour(kIce.withAlpha(i % 3 == 0 ? 0.55f : 0.25f));
        g.drawLine(cx + r0 * std::sin(a), cy - r0 * std::cos(a), cx + r * 0.95f * std::sin(a), cy - r * 0.95f * std::cos(a), 1.0f);
    }

    juce::ColourGradient ring(accent, cx, cy - r, accent.darker(0.7f), cx, cy + r, false);
    g.setGradientFill(ring);
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.5f);

    // two-sided neon needle
    const float dx = std::sin(angleRad) * (r * 0.86f);
    const float dy = -std::cos(angleRad) * (r * 0.86f);
    juce::Path needle;
    needle.startNewSubPath(cx - dx, cy - dy);
    needle.lineTo(cx + dx, cy + dy);
    strokeGlow(g, needle, accent, 2.0f, 1.0f);
    g.setColour(juce::Colours::white);
    g.fillEllipse(cx + dx - 2.6f, cy + dy - 2.6f, 5.2f, 5.2f);
    g.setColour(kInk);
    g.fillEllipse(cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
    g.setColour(kGold);
    g.drawEllipse(cx - 3.0f, cy - 3.0f, 6.0f, 6.0f, 1.0f);

    auto textArea = area.withLeft(cx + r + 8.0f).reduced(2.0f, 10.0f);
    g.setColour(kIce.withAlpha(0.80f));
    g.setFont(spaced(9.0f, 0.22f));
    g.drawText(title, textArea.removeFromTop(15.0f), juce::Justification::centredLeft);

    g.setColour(accent);
    g.setFont(spaced(12.5f, 0.02f));
    g.drawText(juce::String(hz, 2) + " Hz", textArea, juce::Justification::centredLeft);
}

void RotarySpeakerAudioProcessorEditor::drawRotorDisc(
    juce::Graphics& g, juce::Point<float> c, float radius, float angleRad, juce::Colour accent) const
{
    // halo
    juce::ColourGradient halo(accent.withAlpha(0.28f), c.x, c.y, accent.withAlpha(0.0f), c.x + radius * 1.9f, c.y, true);
    g.setGradientFill(halo);
    g.fillEllipse(c.x - radius * 1.9f, c.y - radius * 1.9f, radius * 3.8f, radius * 3.8f);

    juce::ColourGradient disc(juce::Colour(0xff2b3dad), c.x - radius * 0.4f, c.y - radius * 0.5f,
                              juce::Colour(0xff03061f), c.x + radius * 0.6f, c.y + radius * 0.7f, true);
    g.setGradientFill(disc);
    g.fillEllipse(c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);

    // spinning deco blades
    for (int k = 0; k < 4; ++k)
    {
        const float a = angleRad + static_cast<float>(k) * kPi * 0.5f;
        juce::Path blade;
        blade.addPieSegment(c.x - radius * 0.92f, c.y - radius * 0.92f, radius * 1.84f, radius * 1.84f,
                            a - 0.38f, a + 0.38f, 0.22f);
        juce::ColourGradient bg(accent.withAlpha(0.15f), c.x, c.y, accent.withAlpha(0.78f), c.x + radius, c.y, false);
        g.setGradientFill(bg);
        g.fillPath(blade);
        g.setColour(accent.withAlpha(0.9f));
        g.strokePath(blade, juce::PathStrokeType(0.8f));
    }

    juce::ColourGradient rim(kGold, c.x, c.y - radius, kGoldDeep, c.x, c.y + radius, false);
    g.setGradientFill(rim);
    g.drawEllipse(c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, 1.6f);

    g.setColour(kInk);
    g.fillEllipse(c.x - radius * 0.2f, c.y - radius * 0.2f, radius * 0.4f, radius * 0.4f);
    g.setColour(kGold);
    g.drawEllipse(c.x - radius * 0.2f, c.y - radius * 0.2f, radius * 0.4f, radius * 0.4f, 1.0f);
}

void RotarySpeakerAudioProcessorEditor::drawSpeakerCabinetMotif(
    juce::Graphics& g, juce::Rectangle<float> area, float phase) const
{
    const float hornAngle = audioProcessor.uiHornAngle.load();
    const float drumAngle = audioProcessor.uiDrumAngle.load();
    const float hornSpeed = audioProcessor.uiHornSpeed.load();
    const float drumSpeed = audioProcessor.uiDrumSpeed.load();

    const float R = area.getHeight() * 0.34f;
    const juce::Point<float> hornC(area.getX() + 62.0f, area.getCentreY());
    const juce::Point<float> drumC(area.getRight() - 62.0f, area.getCentreY());

    {
        juce::Path clip;
        clip.addRoundedRectangle(area.reduced(1.5f), 9.0f);
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(clip);

        // expanding ripples from both rotors
        auto ripples = [&](juce::Point<float> c, float speed, juce::Colour col)
        {
            constexpr int n = 7;
            for (int i = 0; i < n; ++i)
            {
                const float t = std::fmod(phase * (0.09f + 0.05f * speed) + static_cast<float>(i) / static_cast<float>(n), 1.0f);
                const float rr = R * 1.25f + t * area.getWidth() * 0.46f;
                const float a = std::pow(1.0f - t, 2.0f) * 0.34f;
                g.setColour(col.withAlpha(a));
                g.drawEllipse(c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 1.2f);
            }
        };
        ripples(hornC, hornSpeed, kGold);
        ripples(drumC, drumSpeed, kCyan);

        // little deco fans in the middle
        const float mx = area.getCentreX();
        drawDecoFan(g, { mx, area.getBottom() + 4.0f }, 10.0f, 38.0f, 6, -kPi * 0.42f, kPi * 0.42f, kGold.withAlpha(0.22f), 9, 1.0f);
    }

    drawRotorDisc(g, hornC, R, hornAngle, kGold);
    drawRotorDisc(g, drumC, R, drumAngle, kCyan);

    // centre caption
    auto cap = juce::Rectangle<float>(area.getCentreX() - 92.0f, area.getCentreY() - 15.0f, 184.0f, 30.0f);
    g.setColour(kInk.withAlpha(0.68f));
    g.fillRoundedRectangle(cap, 15.0f);
    g.setColour(kGold.withAlpha(0.55f));
    g.drawRoundedRectangle(cap, 15.0f, 1.0f);
    g.setColour(kIce);
    g.setFont(spaced(10.5f, 0.28f));
    g.drawText("ROTARY CABINET", cap.removeFromTop(cap.getHeight() * 0.64f), juce::Justification::centred);
    g.setColour(kCyan.withAlpha(0.8f));
    g.setFont(spaced(7.0f, 0.22f));
    g.drawText(juce::String::fromUTF8("HORN  \xe2\x80\xa2  DRUM"), cap, juce::Justification::centredTop);
}

void RotarySpeakerAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float s = std::max(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (!staticLayer.isValid() || std::abs(s - bakedScale) > 0.01f)
        bakeStaticLayer(s);

    if (staticLayer.isValid())
    {
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::scale(1.0f / s));
        g.drawImageAt(staticLayer, 0, 0);
    }

    drawShimmer(g, getLocalBounds().toFloat(), animPhase);

    const int modeIdx = static_cast<int>(audioProcessor.apvts.getRawParameterValue("speed_mode")->load());
    const bool isPre = static_cast<int>(audioProcessor.apvts.getRawParameterValue("placement")->load()) == 0;
    drawJewelLight(g, 64.0f,  40.0f, 5.5f, kCyan, modeIdx == 0);
    drawJewelLight(g, 98.0f,  40.0f, 5.5f, kHot,  modeIdx == 1);
    drawJewelLight(g, 132.0f, 40.0f, 5.5f, juce::Colour(0xffffd166), isPre);

    drawRotorMeter(g, hornMeterBounds.toFloat(), audioProcessor.uiHornAngle.load(), "HORN",
                   audioProcessor.uiHornSpeed.load(), kGold);
    drawRotorMeter(g, drumMeterBounds.toFloat(), audioProcessor.uiDrumAngle.load(), "DRUM",
                   audioProcessor.uiDrumSpeed.load(), kCyan);

    drawMicSpread(g, micSpreadBounds.toFloat(), audioProcessor.apvts.getRawParameterValue("spread")->load());

    if (!speakerMotifBounds.isEmpty())
        drawSpeakerCabinetMotif(g, speakerMotifBounds.toFloat(), animPhase);
}

void RotarySpeakerAudioProcessorEditor::resized()
{
    staticLayer = juce::Image(); // re-bake at next paint

    headerBounds    = { 42, 8, 936, 74 };
    deckBounds      = { 42, 124, 936, 652 };

    presetLabel.setBounds(250, 89, 64, 28);
    presetButton.setBounds(318, 89, 230, 28);
    saveButton.setBounds(554, 89, 58, 28);
    loadButton.setBounds(618, 89, 58, 28);
    orderBox.setBounds(692, 89, 132, 28);
    eqPosBox.setBounds(830, 89, 148, 28);
    hornMeterBounds = { 724, 18, 118, 64 };
    drumMeterBounds = { 850, 18, 118, 64 };

    placementLabel.setBounds(418, 24, 114, 14);
    placementBox.setBounds(418, 41, 114, 28);

    speedLabel.setBounds(540, 24, 114, 14);
    speedBox.setBounds(540, 41, 114, 28);

    juce::Rectangle<int> area(52, 134, 916, 567);
    const int topOrder[10] = { 0, 1, 2, 3, 4, 17, 5, 6, 7, 8 };
    auto topRow = area.removeFromTop(110);
    auto lowerArea = area.withTrimmedTop(4);

    const int topW = topRow.getWidth() / 10;
    for (int idx : topOrder)
    {
        auto cell = topRow.removeFromLeft(topW).reduced(2);
        knobs[static_cast<size_t>(idx)].label.setBounds(cell.removeFromTop(17));
        knobs[static_cast<size_t>(idx)].slider.setBounds(cell);
    }

    // Hammond Drawbar Section on the left with tall, easy-to-drag faders
    const int hammondWidth = 370;
    hammondSectionBounds = lowerArea.removeFromLeft(hammondWidth).reduced(2);
    lowerArea.removeFromLeft(10);

    auto hInner = hammondSectionBounds.reduced(10, 0);
    hInner.removeFromTop(30);
    hInner.removeFromBottom(12);
    auto hKnobCell = hInner.removeFromTop(92);
    knobs[9].label.setBounds(hKnobCell.removeFromTop(16));
    knobs[9].slider.setBounds(hKnobCell);

    hInner.removeFromTop(6);
    const int dbW = hInner.getWidth() / static_cast<int>(drawbars.size());
    for (size_t d = 0; d < drawbars.size(); ++d)
    {
        auto slotArea = hInner.removeFromLeft(dbW).reduced(1, 0);
        drawbars[d].label.setBounds(slotArea.removeFromTop(17));
        drawbars[d].valueLabel.setBounds(slotArea.removeFromBottom(16));
        drawbars[d].slider.setBounds(slotArea);
    }

    // Right side: Crossover, Doppler, Mic Spread, Horn/Drum
    auto rightTop = lowerArea.removeFromTop(126);
    lowerArea.removeFromTop(32);
    auto rightMidRow = lowerArea.removeFromTop(120);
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

    const auto spreadKnob = knobs[12].slider.getBounds();
    micSpreadBounds = { spreadKnob.getX(), spreadKnob.getBottom() + 2, spreadKnob.getWidth(), 32 };

    const int rMidW = rightMidRow.getWidth() / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto cell = rightMidRow.removeFromLeft(rMidW).reduced(3, 0);
        auto& slot = knobs[14 + static_cast<size_t>(i)];
        auto lblArea = cell.removeFromTop(16);
        slot.label.setBounds(lblArea);
        slot.slider.setBounds(cell.withTop(lblArea.getBottom() + 2));
    }

    // Demudder | Highs: main knob with its Freq and Q knobs below
    const int extraW = rightBot.getWidth() / 2;
    for (size_t column = 0; column < 2; ++column)
    {
        auto cell = rightBot.removeFromLeft(extraW).reduced(2, 0);
        auto& main = knobs[18 + column];
        main.label.setBounds(cell.removeFromTop(14));
        main.slider.setBounds(cell.removeFromTop(80));

        cell.removeFromTop(2);
        const int halfW = cell.getWidth() / 2;
        for (size_t i = 0; i < 2; ++i)
        {
            auto half = cell.removeFromLeft(halfW);
            auto& slot = knobs[20 + column * 2 + i];
            slot.label.setBounds(half.removeFromTop(11));
            slot.slider.setBounds(half.removeFromTop(63));
        }
    }

    // Rotary-cabinet visualiser spans the bottom of the deck
    speakerMotifBounds = { 52, 706, 916, 64 };
}

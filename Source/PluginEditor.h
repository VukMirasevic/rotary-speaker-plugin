#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <array>
#include <memory>

// Art-deco "midnight enamel" look: embossed blue fan pattern, glass panels,
// champagne-gold hairlines and neon-cyan light.
class VintageRotaryLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VintageRotaryLookAndFeel();

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override;

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override;

    void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

class RotarySpeakerAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit RotarySpeakerAudioProcessorEditor(RotarySpeakerAudioProcessor&);
    ~RotarySpeakerAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    struct DrawbarSlot
    {
        juce::Slider slider;
        juce::Label label;
        juce::Label valueLabel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob(KnobSlot& slot, const juce::String& paramId, const juce::String& text,
                   const juce::String& suffix = {});
    void setupDrawbar(DrawbarSlot& slot, const juce::String& paramId, const juce::String& text,
                      juce::Colour capColour);

    // Static artwork (photo, glass panels, engraved text) is rendered once into an image
    void bakeStaticLayer(float scale);
    void drawGlassPanel(juce::Graphics& g, juce::Rectangle<float> r, float corner,
                        juce::Colour tint, float tintAlpha, juce::Colour border) const;
    void drawDecoCheek(juce::Graphics& g, juce::Rectangle<float> c, bool isLeft) const;
    void drawDivider(juce::Graphics& g, float y, float x0, float x1) const;

    // Animated artwork
    void drawShimmer(juce::Graphics& g, juce::Rectangle<float> area, float phase) const;
    void drawRotorDisc(juce::Graphics& g, juce::Point<float> centre, float radius,
                       float angleRad, juce::Colour accent) const;
    void drawSpeakerCabinetMotif(juce::Graphics& g, juce::Rectangle<float> area, float phase) const;
    void drawJewelLight(juce::Graphics& g, float cx, float cy, float radius,
                        juce::Colour glowColour, bool active) const;
    void drawRotorMeter(juce::Graphics& g, juce::Rectangle<float> area, float angleRad,
                        const juce::String& title, float hz, juce::Colour accent) const;

    void refreshPresetList();
    void choosePresetFile(bool saving);
    void drawMicSpread(juce::Graphics& g, juce::Rectangle<float> area, float spread) const;

    juce::Label presetLabel;
    juce::TextButton presetButton;
    juce::ComboBox orderBox, eqPosBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> orderAttachment, eqPosAttachment;
    juce::TextButton saveButton { "SAVE" }, loadButton { "LOAD" };
    juce::Array<juce::File> presetFiles;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::String shownPreset;
    juce::Rectangle<int> micSpreadBounds;

    RotarySpeakerAudioProcessor& audioProcessor;
    VintageRotaryLookAndFeel vintageLnf;

    std::array<KnobSlot, 24> knobs;
    std::array<DrawbarSlot, 9> drawbars;

    juce::Rectangle<int> headerBounds, deckBounds, hammondSectionBounds, speakerMotifBounds,
                         hornMeterBounds, drumMeterBounds;
    float animPhase = 0.0f;

    juce::Image bgImage, bgBlur, gradedBg, staticLayer;
    float bakedScale = 0.0f;

    juce::Label placementLabel;
    juce::ComboBox placementBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> placementAttachment;

    juce::Label speedLabel;
    juce::ComboBox speedBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> speedAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RotarySpeakerAudioProcessorEditor)
};

#include <atomic>
#include <map>
#include <vector>
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

class RotarySpeakerAudioProcessor : public juce::AudioProcessor
{
public:
    RotarySpeakerAudioProcessor();
    ~RotarySpeakerAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Presets (message thread only)
    static juce::File getPresetFolder();
    static constexpr const char* presetExtension = ".vulepreset";
    bool savePreset(const juce::File& file);
    bool loadPreset(const juce::File& file);
    void resetToDefaults();
    juce::String getPresetName() const;

    void armMidiLearn(const juce::String& paramId);
void cancelMidiLearn();
bool isMidiLearning() const { return midiLearnTarget.load() != nullptr; }
juce::String getMidiLearnParamId() const;
int getCcForParam(const juce::String& paramId) const;
void setCcForParam(const juce::String& paramId, int ccNumber);
static const std::vector<juce::String>& getAllControllableParamIds();

juce::AudioProcessorValueTreeState apvts;

    std::atomic<float> uiHornAngle { 0.0f };
    std::atomic<float> uiDrumAngle { 0.0f };
    std::atomic<float> uiHornSpeed { 0.0f };
    std::atomic<float> uiDrumSpeed { 0.0f };

private:
void applyMidiMessages(const juce::MidiBuffer& midiMessages);
std::atomic<juce::AudioProcessorParameter*> midiLearnTarget { nullptr };
mutable juce::SpinLock ccLock;
std::map<int, juce::String> ccToParam;
std::map<juce::String, int> paramToCc;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::dsp::Oversampling<float> oversampler { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };

    juce::dsp::LinkwitzRileyFilter<float> xoverLow;
    juce::dsp::LinkwitzRileyFilter<float> xoverHigh;

    juce::dsp::StateVariableTPTFilter<float> preHpf;
    juce::dsp::StateVariableTPTFilter<float> hammondBarkFilter;

    // Hammond section: nine drawbar bells + "bark" bell in series, then tonewheel-style saturation
    static constexpr size_t numDrawbars = 9;
    std::array<juce::dsp::IIR::Filter<float>, numDrawbars + 1> organEq;
    std::array<float, numDrawbars + 1> lastOrganEq {};
    juce::dsp::StateVariableTPTFilter<float> harmonicHpf;
    float processOrgan(float x, float organAmt, float satGain, float satBias, float comp);
    void updateOrganEq(const std::array<float, numDrawbars>& bars, float organAmt);
    void applyOrgan(juce::AudioBuffer<float>& buffer, const std::array<float, numDrawbars>& bars, float organAmt);
    void applyToneEq(juce::AudioBuffer<float>& buffer);
    std::array<float, 2> gritLp { 0.0f, 0.0f };
    juce::AudioBuffer<float> wetBuffer;
    juce::dsp::StateVariableTPTFilter<float> cabHpf;
    juce::dsp::StateVariableTPTFilter<float> cabLpf;

    std::array<juce::dsp::StateVariableTPTFilter<float>, 2> hornDirFilter;
    std::array<juce::dsp::StateVariableTPTFilter<float>, 2> drumDirFilter;

    struct DelayLine
    {
        std::vector<float> buf;
        int writePos = 0;

        void prepare(int maxSamples)
        {
            buf.assign(static_cast<size_t>(maxSamples), 0.0f);
            writePos = 0;
        }

        void push(float x)
        {
            buf[static_cast<size_t>(writePos)] = x;
            writePos = (writePos + 1) % static_cast<int>(buf.size());
        }

        float read(float delaySamples) const
        {
            const int size = static_cast<int>(buf.size());
            float readPos = static_cast<float>(writePos) - delaySamples;
            while (readPos < 0.0f) readPos += static_cast<float>(size);
            while (readPos >= static_cast<float>(size)) readPos -= static_cast<float>(size);

            const int i1 = static_cast<int>(readPos);
            const float frac = readPos - static_cast<float>(i1);
            const int i0 = (i1 - 1 + size) % size;
            const int i2 = (i1 + 1) % size;
            const int i3 = (i1 + 2) % size;

            const float y0 = buf[static_cast<size_t>(i0)];
            const float y1 = buf[static_cast<size_t>(i1)];
            const float y2 = buf[static_cast<size_t>(i2)];
            const float y3 = buf[static_cast<size_t>(i3)];

            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * frac + c2) * frac + c1) * frac + c0;
        }
    };

    std::array<DelayLine, 2> hornDelay;
    std::array<DelayLine, 2> drumDelay;

    double currentSampleRate = 44100.0;
    float hornPhase = 0.0f;
    float drumPhase = 0.0f;
    float currentHornHz = 0.82f;
    float currentDrumHz = 0.69f;
    float lastXoverHz = 800.0f;
    float sagEnv = 0.0f;

        void updateDemudderAndHighsFilters(float demudderAmt, float highsAmt, float envDb,
                                   float mudFreq, float mudQ, float highsFreq, float highsQ);
std::array<juce::dsp::IIR::Filter<float>, 2> demudderFilter;
std::array<juce::dsp::IIR::Filter<float>, 2> highsToneFilter;
std::array<juce::dsp::StateVariableTPTFilter<float>, 2> mudDetectorBand;
float mudEnvelope = 0.0f;
float lastDemudderVal = -1.0f;
float lastHighsVal = -1.0f;
float lastDynCutDb = -999.0f;
std::array<float, 4> lastToneShape { -1.0f, -1.0f, -1.0f, -1.0f };

JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RotarySpeakerAudioProcessor)
};

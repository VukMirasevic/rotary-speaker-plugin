#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
inline float triodeShape(float x, float driveGain, float biasOffset, float dirt)
{
    const float pre = x * driveGain + biasOffset;
    float out = 0.0f;

    if (pre >= 0.0f)
    {
        const float k = 1.0f + dirt * 2.4f;
        out = std::tanh(pre * k) / std::tanh(k);
    }
    else
    {
        const float negScale = std::max(0.38f, 0.72f - dirt * 0.28f);
        const float rawNeg = std::tanh(pre * (1.0f + dirt * 1.5f)) * negScale;
        if (dirt > 0.65f)
        {
            const float extra = (dirt - 0.65f) / 0.35f;
            const float thresh = 0.58f - extra * 0.22f;
            if (rawNeg < -thresh)
            {
                const float over = -rawNeg - thresh;
                out = -thresh - over * (0.35f - 0.2f * extra) + 0.08f * extra * std::sin(over * 18.0f);
                return out;
            }
        }
        out = rawNeg;
    }

    const float dc = std::tanh(biasOffset * (1.0f + dirt * 2.2f)) * 0.5f;
    return out - dc;
}

inline float applyHammondDrawbars(float x, float prevX, float& subFlip,
                                  float d16, float d8, float d4, float d2_23, float d2,
                                  float organAmt)
{
    // Zero-crossing flip-flop for 16' sub-harmonic drawbar
    if (prevX < 0.0f && x >= 0.0f)
        subFlip = -subFlip;

    const float h16 = subFlip * std::abs(x) * 0.9f;
    const float h8  = std::tanh(x * 1.35f);
    // 2nd harmonic / octave (4') via rectified odd-even asymmetry
    const float h4  = (2.0f * std::abs(x) - 1.0f) * 0.75f + 0.25f * std::sin(x * 6.2831853f);
    // 3rd / 12th harmonic (2 2/3') via cubic/sine overtone
    const float h2_23 = std::sin(x * 9.424778f) * 0.7f;
    // 4th harmonic / double octave (2')
    const float h2  = std::sin(x * 12.5663706f) * 0.65f;

    const float wSum = d16 + d8 + d4 + d2_23 + d2;
    const float norm = (wSum > 0.001f) ? (1.0f / std::max(1.0f, wSum * 0.55f)) : 1.0f;

    const float drawbarMix = (d16 * h16 + d8 * h8 + d4 * h4 + d2_23 * h2_23 + d2 * h2) * norm;
    const float blend = juce::jlimit(0.0f, 1.0f, organAmt);
    return x * (1.0f - blend * 0.55f) + drawbarMix * (blend * 0.85f + 0.15f * (wSum > 0.02f ? 1.0f : 0.0f));
}
}


const std::vector<juce::String>& RotarySpeakerAudioProcessor::getAllControllableParamIds()
{
static const std::vector<juce::String> ids = {
    "drive", "dirt", "placement", "speed_mode",
    "slow_hz", "fast_hz", "drum_slow", "drum_speed",
    "horn_ramp", "drum_ramp", "horn_mic", "drum_mic",
    "demudder", "highs_tone", "xover", "organ",
    "db_16", "db_8", "db_4", "db_2_23", "db_2",
    "doppler", "spread", "balance", "cab_tone", "mix", "level"
};
return ids;
}
void RotarySpeakerAudioProcessor::armMidiLearn(const juce::String& id) { midiLearnTarget.store(apvts.getParameter(id)); }
void RotarySpeakerAudioProcessor::cancelMidiLearn() { midiLearnTarget.store(nullptr); }
juce::String RotarySpeakerAudioProcessor::getMidiLearnParamId() const {
if (auto* p = midiLearnTarget.load()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p)) return rp->paramID;
return {};
}
int RotarySpeakerAudioProcessor::getCcForParam(const juce::String& id) const {
const juce::SpinLock::ScopedLockType sl(ccLock);
auto it = paramToCc.find(id); return it != paramToCc.end() ? it->second : -1;
}
void RotarySpeakerAudioProcessor::setCcForParam(const juce::String& id, int cc) {
const juce::SpinLock::ScopedLockType sl(ccLock);
if (auto old = paramToCc.find(id); old != paramToCc.end()) ccToParam.erase(old->second);
if (auto own = ccToParam.find(cc); own != ccToParam.end()) paramToCc.erase(own->second);
paramToCc[id] = cc; ccToParam[cc] = id;
}
void RotarySpeakerAudioProcessor::applyMidiMessages(const juce::MidiBuffer& midiMessages) {
for (const auto meta : midiMessages) {
    const auto m = meta.getMessage();
    if (!m.isController()) continue;
    const int cc = m.getControllerNumber();
    const float v = juce::jlimit(0.0f, 1.0f, static_cast<float>(m.getControllerValue()) / 127.0f);
    if (auto* lp = midiLearnTarget.exchange(nullptr)) {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(lp)) { setCcForParam(rp->paramID, cc); lp->setValueNotifyingHost(v); }
        continue;
    }
    juce::String target;
    { const juce::SpinLock::ScopedLockType sl(ccLock); if (auto it = ccToParam.find(cc); it != ccToParam.end()) target = it->second; }
    if (target.isNotEmpty()) if (auto* p = apvts.getParameter(target)) p->setValueNotifyingHost(v);
}
}


void RotarySpeakerAudioProcessor::updateDemudderAndHighsFilters(float demudderAmt, float highsAmt, float envDb)
{
    const float dynTrimDb = juce::jlimit(0.0f, 7.5f, envDb * 0.45f) * demudderAmt;
    const float totalCutDb = -(demudderAmt * 9.0f + dynTrimDb);
    const float cutLinear = juce::Decibels::decibelsToGain(totalCutDb);
    const float mudFreq = 310.0f - demudderAmt * 40.0f;

    const float coupledBoost = std::min(2.5f, demudderAmt * 1.8f);
    const float highsFreq = 2300.0f + highsAmt * 1700.0f;
    const float highsGain = juce::jlimit(0.4f, 2.8f, 0.75f + highsAmt * 1.35f + coupledBoost * highsAmt * 0.25f);

    if (std::abs(demudderAmt - lastDemudderVal) > 0.001f ||
        std::abs(highsAmt - lastHighsVal) > 0.001f ||
        std::abs(dynTrimDb - lastDynCutDb) > 0.08f)
    {
        auto mudCoeffs = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            currentSampleRate, mudFreq, 0.95f, cutLinear);
        auto highCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighShelf(
            currentSampleRate, highsFreq, 0.78f, highsGain);

        for (size_t ch = 0; ch < 2; ++ch)
        {
            demudderFilter[ch].coefficients = mudCoeffs;
            highsToneFilter[ch].coefficients = highCoeffs;
        }

        lastDemudderVal = demudderAmt;
        lastHighsVal = highsAmt;
        lastDynCutDb = dynTrimDb;
    }
}

RotarySpeakerAudioProcessor::RotarySpeakerAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", createParameterLayout())
{
}

RotarySpeakerAudioProcessor::~RotarySpeakerAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout RotarySpeakerAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    // 12AX7 Tube Drive Section
    p.push_back(std::make_unique<juce::AudioParameterFloat>("drive", "Tube Drive",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.35f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("dirt", "Dirty Bias",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.20f));

    // Placement & Rotor Speed Mode
    p.push_back(std::make_unique<juce::AudioParameterChoice>("placement", "Placement",
        juce::StringArray{ "PRE AMP", "POST AMP" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("speed_mode", "Speed Mode",
        juce::StringArray{ "SLOW", "FAST", "BRAKE" }, 0));

    // Horn & Drum Speeds (in Hz) + Ramp Inertia
    p.push_back(std::make_unique<juce::AudioParameterFloat>("slow_hz", "Horn Slow",
        juce::NormalisableRange<float>(0.20f, 2.50f, 0.01f), 0.82f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("fast_hz", "Horn Fast",
        juce::NormalisableRange<float>(3.50f, 10.50f, 0.01f), 6.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("drum_speed", "Drum Speed",
        juce::NormalisableRange<float>(0.20f, 6.00f, 0.01f), 0.69f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("horn_ramp", "Horn Ramp",
        juce::NormalisableRange<float>(0.15f, 4.00f, 0.01f), 0.85f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("drum_ramp", "Drum Ramp",
        juce::NormalisableRange<float>(0.25f, 8.00f, 0.01f), 2.80f));

    // Mic Distances, Hammond Voicing & Drawbars (16', 8', 4', 2 2/3', 2')
    p.push_back(std::make_unique<juce::AudioParameterFloat>("horn_mic", "Horn Mic",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.35f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("drum_mic", "Drum Mic",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("xover", "Crossover",
        juce::NormalisableRange<float>(400.0f, 1400.0f, 1.0f, 0.5f), 800.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("organ", "Hammond Voice",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.35f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>("db_16", "Drawbar 16'",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.70f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("db_8", "Drawbar 8'",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.85f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("db_4", "Drawbar 4'",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("db_2_23", "Drawbar 2 2/3'",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.40f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("db_2", "Drawbar 2'",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.30f));

    // Rotor Physics & Output
    p.push_back(std::make_unique<juce::AudioParameterFloat>("doppler", "Doppler Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.65f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("spread", "Mic Spread",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.82f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("balance", "Horn/Drum",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.08f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("cab_tone", "Cabinet Tone",
        juce::NormalisableRange<float>(2200.0f, 8500.0f, 10.0f, 0.5f), 5400.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("mix", "Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 1.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("level", "Output Level",
        juce::NormalisableRange<float>(0.0f, 2.5f, 0.001f), 1.0f));

    p.push_back(std::make_unique<juce::AudioParameterFloat>("drum_slow", "Drum Slow",
        juce::NormalisableRange<float>(0.20f, 2.50f, 0.01f), 0.69f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("demudder", "Demudder",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.20f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("highs_tone", "Highs / Tone",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.35f));

    return { p.begin(), p.end() };
}

const juce::String RotarySpeakerAudioProcessor::getName() const { return JucePlugin_Name; }
bool RotarySpeakerAudioProcessor::acceptsMidi() const { return true; }
bool RotarySpeakerAudioProcessor::producesMidi() const { return false; }
bool RotarySpeakerAudioProcessor::isMidiEffect() const { return false; }
double RotarySpeakerAudioProcessor::getTailLengthSeconds() const { return 0.25; }
int RotarySpeakerAudioProcessor::getNumPrograms() { return 1; }
int RotarySpeakerAudioProcessor::getCurrentProgram() { return 0; }
void RotarySpeakerAudioProcessor::setCurrentProgram(int) {}
const juce::String RotarySpeakerAudioProcessor::getProgramName(int) { return {}; }
void RotarySpeakerAudioProcessor::changeProgramName(int, const juce::String&) {}

void RotarySpeakerAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    subFlipState = 1.0f;
    prevMonoSample = 0.0f;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(samplesPerBlock);
    spec.numChannels = 2;

    oversampler.initProcessing(static_cast<size_t>(samplesPerBlock));

    xoverLow.prepare(spec);
    xoverHigh.prepare(spec);
    xoverLow.setType(juce::dsp::LinkwitzRileyFilterType::lowpass);
    xoverHigh.setType(juce::dsp::LinkwitzRileyFilterType::highpass);
    xoverLow.setCutoffFrequency(800.0f);
    xoverHigh.setCutoffFrequency(800.0f);

    preHpf.prepare(spec);
    preHpf.setType(juce::dsp::StateVariableTPTFilterType::highpass);
    preHpf.setCutoffFrequency(68.0f);

    hammondBarkFilter.prepare(spec);
    hammondBarkFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    hammondBarkFilter.setCutoffFrequency(3400.0f);

    cabHpf.prepare(spec);
    cabHpf.setType(juce::dsp::StateVariableTPTFilterType::highpass);
    cabHpf.setCutoffFrequency(75.0f);

    cabLpf.prepare(spec);
    cabLpf.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
    cabLpf.setCutoffFrequency(5400.0f);

    juce::dsp::ProcessSpec monoSpec { sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 };
    for (size_t ch = 0; ch < 2; ++ch)
    {
        mudDetectorBand[ch].prepare(monoSpec);
        mudDetectorBand[ch].setType(juce::dsp::StateVariableTPTFilterType::bandpass);
        mudDetectorBand[ch].setCutoffFrequency(320.0f);
        mudDetectorBand[ch].setResonance(0.75f);
        demudderFilter[ch].reset();
        highsToneFilter[ch].reset();
    }
    mudEnvelope = 0.0f;
    lastDemudderVal = -1.0f;
    lastHighsVal = -1.0f;
    lastDynCutDb = -999.0f;
    updateDemudderAndHighsFilters(0.20f, 0.35f, 0.0f);

    for (int ch = 0; ch < 2; ++ch)
    {
        hornDirFilter[ch].prepare(monoSpec);
        hornDirFilter[ch].setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        hornDirFilter[ch].setCutoffFrequency(3600.0f);

        drumDirFilter[ch].prepare(monoSpec);
        drumDirFilter[ch].setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        drumDirFilter[ch].setCutoffFrequency(950.0f);

        const int maxDelaySamples = static_cast<int>(sampleRate * 0.035) + 64;
        hornDelay[ch].prepare(maxDelaySamples);
        drumDelay[ch].prepare(maxDelaySamples);
    }
}

void RotarySpeakerAudioProcessor::releaseResources()
{
    oversampler.reset();
}

bool RotarySpeakerAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo();
}

void RotarySpeakerAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    applyMidiMessages(midiMessages);
    const int numSamples = buffer.getNumSamples();
    const int numInChannels = getTotalNumInputChannels();
    if (numSamples == 0) return;

    if (numInChannels == 1 && buffer.getNumChannels() >= 2)
        buffer.copyFrom(1, 0, buffer, 0, 0, numSamples);

    const float drive = apvts.getRawParameterValue("drive")->load();
    const float dirt = apvts.getRawParameterValue("dirt")->load();
    const int placement = static_cast<int>(apvts.getRawParameterValue("placement")->load());
    const int speedMode = static_cast<int>(apvts.getRawParameterValue("speed_mode")->load());
    const float slowHz = apvts.getRawParameterValue("slow_hz")->load();
    const float fastHz = apvts.getRawParameterValue("fast_hz")->load();
    const float drumSlowSetting = apvts.getRawParameterValue("drum_slow")->load();
    const float drumHzSetting = apvts.getRawParameterValue("drum_speed")->load();
    const float hornRamp = std::max(0.15f, apvts.getRawParameterValue("horn_ramp")->load());
    const float drumRamp = std::max(0.25f, apvts.getRawParameterValue("drum_ramp")->load());
    const float hornMic = apvts.getRawParameterValue("horn_mic")->load();
    const float drumMic = apvts.getRawParameterValue("drum_mic")->load();
    const float xoverHz = apvts.getRawParameterValue("xover")->load();
    const float organ = apvts.getRawParameterValue("organ")->load();

    const float d16 = apvts.getRawParameterValue("db_16")->load();
    const float d8 = apvts.getRawParameterValue("db_8")->load();
    const float d4 = apvts.getRawParameterValue("db_4")->load();
    const float d2_23 = apvts.getRawParameterValue("db_2_23")->load();
    const float d2 = apvts.getRawParameterValue("db_2")->load();

    const float doppler = apvts.getRawParameterValue("doppler")->load();
    const float spread = apvts.getRawParameterValue("spread")->load();
    const float balance = apvts.getRawParameterValue("balance")->load();
    const float cabTone = apvts.getRawParameterValue("cab_tone")->load();
    const float mix = apvts.getRawParameterValue("mix")->load();
    const float outLevel = apvts.getRawParameterValue("level")->load();

    const bool isPreAmp = (placement == 0);

    juce::AudioBuffer<float> dryBuffer;
    dryBuffer.makeCopyOf(buffer);

    preHpf.setCutoffFrequency(isPreAmp ? (76.0f - organ * 24.0f) : (48.0f - organ * 16.0f));
    // Hammond B3 / tonewheel contour: singing midrange bark while keeping drawbar top open
    hammondBarkFilter.setCutoffFrequency(5600.0f - organ * 1650.0f);
    cabHpf.setCutoffFrequency(isPreAmp ? 75.0f : 50.0f);
    cabLpf.setCutoffFrequency(cabTone * (1.0f - organ * 0.10f));

    juce::dsp::AudioBlock<float> mainBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> mainCtx(mainBlock);
    preHpf.process(mainCtx);

    // 1. 4x Oversampled 12AX7 Tube Stage
    if (drive > 0.002f || dirt > 0.002f)
    {
        auto osBlock = oversampler.processSamplesUp(mainBlock);
        const float driveGain = 1.0f + drive * 23.0f + dirt * 5.0f;
        const float baseBias = 0.10f + dirt * 0.85f;
        const float makeup = 1.0f / (1.0f + drive * 0.85f + dirt * 0.55f);

        const size_t osSamples = osBlock.getNumSamples();
        const size_t osChs = osBlock.getNumChannels();

        for (size_t i = 0; i < osSamples; ++i)
        {
            float peak = 0.0f;
            for (size_t ch = 0; ch < osChs; ++ch)
                peak = std::max(peak, std::abs(osBlock.getSample(static_cast<int>(ch), static_cast<int>(i))));

            const float coeff = (peak > sagEnv) ? 0.005f : 0.00022f;
            sagEnv += coeff * (peak - sagEnv);
            const float sagBias = baseBias + sagEnv * dirt * 0.65f;

            for (size_t ch = 0; ch < osChs; ++ch)
            {
                const float x = osBlock.getSample(static_cast<int>(ch), static_cast<int>(i));
                const float y = triodeShape(x, driveGain, sagBias, dirt) * makeup;
                osBlock.setSample(static_cast<int>(ch), static_cast<int>(i), y);
            }
        }
        oversampler.processSamplesDown(mainBlock);
    }

    // 2. Crossover & True Hz Rotor Speeds
    if (std::abs(xoverHz - lastXoverHz) > 0.5f)
    {
        xoverLow.setCutoffFrequency(xoverHz);
        xoverHigh.setCutoffFrequency(xoverHz);
        lastXoverHz = xoverHz;
    }

    const float targetHornHz = (speedMode == 1) ? fastHz : ((speedMode == 2) ? 0.0f : slowHz);
    const float fastDrumHz = juce::jlimit(1.20f, 7.50f, drumHzSetting * 2.85f);
    const float targetDrumHz = (speedMode == 1) ? fastDrumHz : ((speedMode == 1) ? drumHzSetting : ((speedMode == 2) ? 0.0f : drumSlowSetting));

    const float hornStepCoeff = 1.0f / static_cast<float>(currentSampleRate * hornRamp);
    const float drumStepCoeff = 1.0f / static_cast<float>(currentSampleRate * drumRamp);

    const float placementBoost = isPreAmp ? 1.38f : 1.0f;
    const float effectiveDoppler = juce::jlimit(0.0f, 1.0f, doppler * (isPreAmp ? 1.28f : 1.0f) + organ * 0.12f);

    const float hornCloseFactor = 1.25f - hornMic * 0.62f;
    const float drumCloseFactor = 1.25f - drumMic * 0.62f;

    const float avgMicDist = 0.5f * (hornMic + drumMic);
    const float effectiveSpread = juce::jlimit(0.0f, 1.0f, spread * (isPreAmp ? 1.15f : 1.0f) * (1.0f - avgMicDist * 0.22f));

    const float organBalanceShift = organ * 0.14f;
    const float hornMicLevelScale = 1.12f - hornMic * 0.26f;
    const float drumMicLevelScale = 1.12f - drumMic * 0.26f;
    const float hornGainTrim = juce::jlimit(0.0f, 1.7f, (1.0f + (balance - organBalanceShift) * 0.65f) * hornMicLevelScale);
    const float drumGainTrim = juce::jlimit(0.0f, 1.7f, (1.0f - (balance - organBalanceShift) * 0.65f + organ * 0.16f) * drumMicLevelScale);

    const float hornBaseDelayMs = 3.2f + hornMic * 4.2f;
    const float drumBaseDelayMs = 4.5f + drumMic * 4.8f;

    const float hornModMs = (2.35f + organ * 0.45f) * effectiveDoppler * (1.15f - hornMic * 0.40f);
    const float drumModMs = (1.15f + organ * 0.35f) * effectiveDoppler * (1.15f - drumMic * 0.40f);
    const float srMs = static_cast<float>(currentSampleRate) * 0.001f;

    auto* left = buffer.getWritePointer(0);
    auto* right = buffer.getWritePointer(1);
    const auto* dryL = dryBuffer.getReadPointer(0);
    const auto* dryR = dryBuffer.getReadPointer(1);

    for (int i = 0; i < numSamples; ++i)
    {
        currentHornHz += (targetHornHz - currentHornHz) * (hornStepCoeff * 3.2f);
        currentDrumHz += (targetDrumHz - currentDrumHz) * (drumStepCoeff * 3.2f);

        hornPhase += (juce::MathConstants<float>::twoPi * currentHornHz) / static_cast<float>(currentSampleRate);
        drumPhase += (juce::MathConstants<float>::twoPi * currentDrumHz) / static_cast<float>(currentSampleRate);
        if (hornPhase >= juce::MathConstants<float>::twoPi) hornPhase -= juce::MathConstants<float>::twoPi;
        if (drumPhase >= juce::MathConstants<float>::twoPi) drumPhase -= juce::MathConstants<float>::twoPi;

        float rawIn = 0.5f * (left[i] + right[i]);

        // Hammond tonewheel drawbar harmonic shaping + singing midrange contour
        if (organ > 0.005f || d16 > 0.01f || d4 > 0.01f || d2_23 > 0.01f || d2 > 0.01f)
        {
            const float drawn = applyHammondDrawbars(rawIn, prevMonoSample, subFlipState,
                                                     d16, d8, d4, d2_23, d2, organ);
            prevMonoSample = rawIn;
            const float barked = hammondBarkFilter.processSample(0, drawn);
            rawIn = drawn * (1.0f - organ * 0.45f) + barked * (organ * 0.45f);
        }
        else
        {
            prevMonoSample = rawIn;
        }

        const float drumIn = xoverLow.processSample(0, rawIn);
        const float hornIn = xoverHigh.processSample(0, rawIn);

        float chHorn[2] { 0.0f, 0.0f };
        float chDrum[2] { 0.0f, 0.0f };

        for (int ch = 0; ch < 2; ++ch)
        {
            const float micOffset = (ch == 0 ? -0.5f : 0.5f) * effectiveSpread * juce::MathConstants<float>::pi;
            const float hAngle = hornPhase + micOffset;
            const float dAngle = drumPhase - micOffset * 0.72f;

            hornDelay[ch].push(hornIn);
            drumDelay[ch].push(drumIn);

            const float hDelaySamples = (hornBaseDelayMs + hornModMs * std::sin(hAngle)) * srMs;
            const float dDelaySamples = (drumBaseDelayMs + drumModMs * std::sin(dAngle)) * srMs;

            float hSig = hornDelay[ch].read(hDelaySamples);
            float dSig = drumDelay[ch].read(dDelaySamples);

            const float hCos = std::cos(hAngle);
            const float dCos = std::cos(dAngle);

            const float lobeSharpness = (1.0f - organ * 0.35f) * placementBoost;
            const float modDepthH = juce::jlimit(0.08f, 0.75f, (0.42f - organ * 0.06f) * lobeSharpness * hornCloseFactor);
            const float modDepthD = juce::jlimit(0.08f, 0.62f, (0.32f - organ * 0.04f) * lobeSharpness * drumCloseFactor);

            const float hLobe = 0.65f * hCos + 0.35f * (hCos * std::abs(hCos));
            const float hAmp = (1.0f - modDepthH * 0.75f) + modDepthH * hLobe;
            const float dAmp = (1.0f - modDepthD * 0.75f) + modDepthD * dCos;

            const float hSweepSpan = (4800.0f - organ * 900.0f) * (1.15f - hornMic * 0.55f);
            const float dSweepSpan = (780.0f + organ * 160.0f) * (1.15f - drumMic * 0.55f);
            const float hCut = (1950.0f - organ * 250.0f + hornMic * 550.0f) + (0.5f + 0.5f * hCos) * hSweepSpan;
            const float dCut = (520.0f + organ * 120.0f + drumMic * 120.0f) + (0.5f + 0.5f * dCos) * dSweepSpan;

            hornDirFilter[ch].setCutoffFrequency(std::max(700.0f, hCut));
            drumDirFilter[ch].setCutoffFrequency(std::max(300.0f, dCut));

            chHorn[ch] = hornDirFilter[ch].processSample(0, hSig) * hAmp * hornGainTrim;
            chDrum[ch] = drumDirFilter[ch].processSample(0, dSig) * dAmp * drumGainTrim;
        }

        const float hDiffuse = hornMic * 0.16f;
        const float dDiffuse = drumMic * 0.14f;
        const float hL = chHorn[0] * (1.0f - hDiffuse) + chHorn[1] * hDiffuse;
        const float hR = chHorn[1] * (1.0f - hDiffuse) + chHorn[0] * hDiffuse;
        const float dL = chDrum[0] * (1.0f - dDiffuse) + chDrum[1] * dDiffuse;
        const float dR = chDrum[1] * (1.0f - dDiffuse) + chDrum[0] * dDiffuse;

        const float wetL = cabLpf.processSample(0, cabHpf.processSample(0, hL + dL));
        const float wetR = cabLpf.processSample(1, cabHpf.processSample(1, hR + dR));

        left[i] = (dryL[i] * (1.0f - mix) + wetL * mix) * outLevel;
        right[i] = (dryR[i] * (1.0f - mix) + wetR * mix) * outLevel;
    }

    uiHornAngle.store(hornPhase, std::memory_order_relaxed);
    uiDrumAngle.store(drumPhase, std::memory_order_relaxed);
    uiHornSpeed.store(currentHornHz, std::memory_order_relaxed);
    uiDrumSpeed.store(currentDrumHz, std::memory_order_relaxed);

    // Apply Demudder & Highs/Tone DSP before final output
    {
        const float demudderVal = apvts.getRawParameterValue("demudder")->load();
        const float highsVal    = apvts.getRawParameterValue("highs_tone")->load();
        const int numCh = std::min(2, buffer.getNumChannels());
        const int numSamples = buffer.getNumSamples();
        float peakMud = 0.0f;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* data = buffer.getReadPointer(ch);
            for (int n = 0; n < numSamples; ++n)
            {
                const float band = std::abs(mudDetectorBand[static_cast<size_t>(ch)].processSample(ch, data[n]));
                if (band > peakMud) peakMud = band;
            }
        }

        const float coeff = peakMud > mudEnvelope ? 0.25f : 0.03f;
        mudEnvelope += (peakMud - mudEnvelope) * coeff;
        const float envDb = juce::Decibels::gainToDecibels(std::max(mudEnvelope, 1.0e-5f), -80.0f) + 80.0f;
        updateDemudderAndHighsFilters(demudderVal, highsVal, envDb * 0.25f);

        for (int ch = 0; ch < numCh; ++ch)
        {
            juce::dsp::AudioBlock<float> chBlock(buffer);
            auto singleCh = chBlock.getSingleChannelBlock(static_cast<size_t>(ch));
            juce::dsp::ProcessContextReplacing<float> ctx(singleCh);
            demudderFilter[static_cast<size_t>(ch)].process(ctx);
            highsToneFilter[static_cast<size_t>(ch)].process(ctx);
        }
    }
}

bool RotarySpeakerAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* RotarySpeakerAudioProcessor::createEditor()
{
    return new RotarySpeakerAudioProcessorEditor(*this);
}

void RotarySpeakerAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (auto state = apvts.copyState(); state.isValid())
        copyXmlToBinary(*state.createXml(), destData);
}

void RotarySpeakerAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RotarySpeakerAudioProcessor();
}

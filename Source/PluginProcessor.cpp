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

// Second, harder gain stage that fades in with Tube Drive: bright, sharp-kneed, asymmetric = "hairy"
inline float gritStage(float x, float drive, float& lp)
{
    lp += 0.06f * (x - lp);                       // one-pole low-pass at the oversampled rate
    const float bright = x + (x - lp) * (0.9f + drive * 1.6f); // pre-emphasis: pushes upper mids into the clip
    const float g = 2.0f + drive * drive * 22.0f;
    float v = bright * g;
    v += 0.10f * drive;                           // slight asymmetry for even harmonics
    const float knee = v >= 0.0f ? 0.85f : 1.0f;
    const float a = std::abs(v) / knee;
    return (v >= 0.0f ? 1.0f : -1.0f) * knee * a / std::pow(1.0f + a * a * a * a, 0.25f);
}
}


const std::vector<juce::String>& RotarySpeakerAudioProcessor::getAllControllableParamIds()
{
static const std::vector<juce::String> ids = {
    "drive", "dirt", "placement", "speed_mode",
    "slow_hz", "fast_hz", "drum_slow", "drum_speed",
    "horn_ramp", "drum_ramp", "horn_mic", "drum_mic",
    "demudder", "highs_tone", "xover", "organ",
    "db_16", "db_5_13", "db_8", "db_4", "db_2_23", "db_2", "db_1_35", "db_1_13", "db_1",
    "demud_freq", "demud_q", "highs_freq", "highs_q",
    "doppler", "spread", "balance", "cab_tone", "mix", "level", "order", "eq_pos"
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


void RotarySpeakerAudioProcessor::updateDemudderAndHighsFilters(float demudderAmt, float highsAmt, float envDb,
                                                               float mudFreq, float mudQ,
                                                               float highsFreq, float highsQ)
{
    const float dynTrimDb = juce::jlimit(0.0f, 7.5f, envDb * 0.45f) * demudderAmt;
    const std::array<float, 4> shape { mudFreq, mudQ, highsFreq, highsQ };

    if (std::abs(demudderAmt - lastDemudderVal) <= 0.001f
        && std::abs(highsAmt - lastHighsVal) <= 0.001f
        && std::abs(dynTrimDb - lastDynCutDb) <= 0.08f
        && shape == lastToneShape)
        return;

    const float maxFreq = static_cast<float>(currentSampleRate) * 0.45f;
    const float cut = juce::Decibels::decibelsToGain(-(demudderAmt * 15.0f + dynTrimDb));
    const float boost = juce::Decibels::decibelsToGain(-3.0f + highsAmt * 18.0f);

    // ArrayCoefficients avoids allocating memory on the audio thread
    const auto mud = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter(currentSampleRate, mudFreq, mudQ, cut);
    const auto high = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter(
        currentSampleRate, std::min(highsFreq, maxFreq), highsQ, boost);

    for (size_t ch = 0; ch < 2; ++ch)
    {
        *demudderFilter[ch].coefficients = mud;
        *highsToneFilter[ch].coefficients = high;
        mudDetectorBand[ch].setCutoffFrequency(mudFreq);
    }

    lastDemudderVal = demudderAmt;
    lastHighsVal = highsAmt;
    lastDynCutDb = dynTrimDb;
    lastToneShape = shape;
}

// Bar order: 16', 5 1/3', 8', 4', 2 2/3', 2', 1 3/5', 1 1/3', 1'
void RotarySpeakerAudioProcessor::updateOrganEq(const std::array<float, numDrawbars>& bars, float organAmt)
{
    static constexpr std::array<float, numDrawbars + 1> centres { 110.0f, 330.0f, 500.0f, 900.0f, 1500.0f,
                                                                  2200.0f, 2900.0f, 3700.0f, 5000.0f, 1400.0f };
    static constexpr std::array<float, numDrawbars + 1> qs { 0.9f, 1.0f, 1.0f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.5f, 1.4f };

    static constexpr std::array<float, numDrawbars + 1> weights { 1.0f, 1.0f, 1.0f, 1.05f, 1.15f, 1.25f, 1.35f, 1.45f, 1.55f, 1.0f };

    // Voice makes every bar reach further: +9 dB at 0, +20 dB at 1 per full bar
    const float maxDb = 9.0f + 11.0f * organAmt;

    for (size_t i = 0; i < numDrawbars + 1; ++i)
    {
        const float gainDb = i < numDrawbars ? bars[i] * maxDb * weights[i] : organAmt * 6.0f; // last bell = mid "bark"
        if (std::abs(gainDb - lastOrganEq[i]) < 0.02f)
            continue;

        lastOrganEq[i] = gainDb;
        *organEq[i].coefficients = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter(
            currentSampleRate, centres[i], qs[i], juce::Decibels::decibelsToGain(gainDb));
    }
}

float RotarySpeakerAudioProcessor::processOrgan(float x, float organAmt, float satGain, float satBias, float comp)
{
    // 1) The guitar goes through every drawbar band in series (a real EQ, not an added layer)
    for (auto& f : organEq)
        x = f.processSample(x);

    // 2) Tonewheel-style saturation of that shaped signal: the louder/brighter you play, the more it bites
    const float sat = (std::tanh(x * satGain + satBias) - std::tanh(satBias)) * (0.25f / std::tanh(satGain * 0.25f));
    x += organAmt * (sat - x);

    // 3) Remove any DC from the asymmetry, then smooth the very top
    x = harmonicHpf.processSample(0, x);
    return hammondBarkFilter.processSample(0, x) * comp;
}

void RotarySpeakerAudioProcessor::applyOrgan(juce::AudioBuffer<float>& buffer, const std::array<float, numDrawbars>& bars,
                                             float organAmt)
{
    float total = 0.0f;
    for (auto b : bars)
        total += b;

    updateOrganEq(bars, organAmt);

    const float satGain = 1.0f + 17.0f * organAmt;
    const float satBias = 0.10f * organAmt * (bars[3] + bars[5] + 0.5f);
    const float comp = 1.0f / (1.0f + 0.006f * (9.0f + 11.0f * organAmt) * total);

    auto* l = buffer.getWritePointer(0);
    auto* r = buffer.getWritePointer(1);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float y = processOrgan(0.5f * (l[i] + r[i]), organAmt, satGain, satBias, comp);
        l[i] = r[i] = y;
    }
}

void RotarySpeakerAudioProcessor::applyToneEq(juce::AudioBuffer<float>& buffer)
{
    auto value = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    const float demudderVal = value("demudder");
    const float highsVal = value("highs_tone");
    const int numCh = std::min(2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    float peakMud = 0.0f;

    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* data = buffer.getReadPointer(ch);
        for (int i = 0; i < n; ++i)
            peakMud = std::max(peakMud, std::abs(mudDetectorBand[static_cast<size_t>(ch)].processSample(0, data[i])));
    }

    const float coeff = peakMud > mudEnvelope ? 0.25f : 0.03f;
    mudEnvelope += (peakMud - mudEnvelope) * coeff;
    const float envDb = juce::Decibels::gainToDecibels(std::max(mudEnvelope, 1.0e-5f), -80.0f) + 80.0f;
    updateDemudderAndHighsFilters(demudderVal, highsVal, envDb * 0.25f, value("demud_freq"),
                                  value("demud_q"), value("highs_freq"), value("highs_q"));

    for (int ch = 0; ch < numCh; ++ch)
    {
        juce::dsp::AudioBlock<float> chBlock(buffer);
        auto singleCh = chBlock.getSingleChannelBlock(static_cast<size_t>(ch));
        juce::dsp::ProcessContextReplacing<float> ctx(singleCh);
        demudderFilter[static_cast<size_t>(ch)].process(ctx);
        highsToneFilter[static_cast<size_t>(ch)].process(ctx);
    }
}

juce::File RotarySpeakerAudioProcessor::getPresetFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Vule Audio").getChildFile("Hammond Rotary Presets");
}

juce::String RotarySpeakerAudioProcessor::getPresetName() const
{
    return apvts.state.getProperty("presetName", "Default").toString();
}

bool RotarySpeakerAudioProcessor::savePreset(const juce::File& file)
{
    apvts.state.setProperty("presetName", file.getFileNameWithoutExtension(), nullptr);
    if (auto xml = apvts.copyState().createXml())
        return xml->writeTo(file);
    return false;
}

bool RotarySpeakerAudioProcessor::loadPreset(const juce::File& file)
{
    auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || ! xml->hasTagName(apvts.state.getType()))
        return false;

    resetToDefaults(); // anything missing from the file falls back to its default
    auto state = juce::ValueTree::fromXml(*xml);
    state.setProperty("presetName", file.getFileNameWithoutExtension(), nullptr);
    apvts.replaceState(state);
    return true;
}

void RotarySpeakerAudioProcessor::resetToDefaults()
{
    for (auto* p : getParameters())
        p->setValueNotifyingHost(p->getDefaultValue());
    apvts.state.setProperty("presetName", "Default", nullptr);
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
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.10f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("dirt", "Dirty Bias",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.10f));

    // Placement & Rotor Speed Mode
    p.push_back(std::make_unique<juce::AudioParameterChoice>("placement", "Placement",
        juce::StringArray{ "PRE AMP", "POST AMP" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>("speed_mode", "Speed Mode",
        juce::StringArray{ "SLOW", "FAST", "BRAKE" }, 1));

    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "order", 2 }, "Stage Order",
        juce::StringArray{ "TUBE > ORGAN", "ORGAN > TUBE" }, 1));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { "eq_pos", 2 }, "Tone EQ Position",
        juce::StringArray{ "POST ROTARY", "PRE TUBE" }, 0));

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
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.05f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("spread", "Mic Spread",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.50f));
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

    // New drawbars (default off) and tone focus controls
    for (auto [id, name] : { std::pair<const char*, const char*> { "db_5_13", "Drawbar 5 1/3'" },
                             { "db_1_35", "Drawbar 1 3/5'" }, { "db_1_13", "Drawbar 1 1/3'" }, { "db_1", "Drawbar 1'" } })
        p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, 2 }, name,
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    auto addShape = [&p](const char* id, const char* name, float lo, float hi, float step, float centre, float def)
    {
        juce::NormalisableRange<float> range(lo, hi, step);
        range.setSkewForCentre(centre);
        p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, 2 }, name, range, def));
    };
    addShape("demud_freq", "Demudder Freq", 40.0f, 400.0f, 1.0f, 140.0f, 140.0f);
    addShape("demud_q", "Demudder Q", 0.30f, 4.0f, 0.01f, 1.0f, 0.80f);
    addShape("highs_freq", "Highs Freq", 500.0f, 8000.0f, 1.0f, 2200.0f, 2200.0f);
    addShape("highs_q", "Highs Q", 0.30f, 4.0f, 0.01f, 1.0f, 0.80f);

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
    sagEnv = 0.0f;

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

    {
        const juce::dsp::ProcessSpec mono { sampleRate, static_cast<juce::uint32>(samplesPerBlock), 1 };
        for (auto& f : organEq)
        {
            f.coefficients = new juce::dsp::IIR::Coefficients<float>(1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
            f.reset();
        }
        lastOrganEq.fill(-1.0f);
        auto setup = [&mono](auto& f, juce::dsp::StateVariableTPTFilterType type, float hz)
        {
            f.prepare(mono);
            f.setType(type);
            f.setCutoffFrequency(hz);
        };
        setup(harmonicHpf, juce::dsp::StateVariableTPTFilterType::highpass, 25.0f);
    }

    gritLp = { 0.0f, 0.0f };
    wetBuffer.setSize(2, std::max(samplesPerBlock, 1));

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
    lastToneShape = { -1.0f, -1.0f, -1.0f, -1.0f };
    auto value = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    updateDemudderAndHighsFilters(value("demudder"), value("highs_tone"), 0.0f, value("demud_freq"),
                                  value("demud_q"), value("highs_freq"), value("highs_q"));
    for (size_t ch = 0; ch < 2; ++ch)
    {
        demudderFilter[ch].reset();
        highsToneFilter[ch].reset();
    }

    // Start the rotors already at the selected speed (no spin-up on load)
    const int mode = static_cast<int>(value("speed_mode"));
    currentHornHz = mode == 1 ? value("fast_hz") : (mode == 2 ? 0.0f : value("slow_hz"));
    currentDrumHz = mode == 1 ? juce::jlimit(1.20f, 7.50f, value("drum_speed") * 2.85f)
                              : (mode == 2 ? 0.0f : value("drum_slow"));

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

    static constexpr std::array<const char*, numDrawbars> barIds {
        "db_16", "db_5_13", "db_8", "db_4", "db_2_23", "db_2", "db_1_35", "db_1_13", "db_1" };
    std::array<float, numDrawbars> bars {};
    for (size_t i = 0; i < numDrawbars; ++i)
        bars[i] = apvts.getRawParameterValue(barIds[i])->load();

    const float doppler = apvts.getRawParameterValue("doppler")->load();
    const float spread = apvts.getRawParameterValue("spread")->load();
    const float balance = apvts.getRawParameterValue("balance")->load();
    const float cabTone = apvts.getRawParameterValue("cab_tone")->load();
    const float mix = apvts.getRawParameterValue("mix")->load();
    const float outLevel = apvts.getRawParameterValue("level")->load();

    const bool isPreAmp = (placement == 0);
    const bool organFirst = apvts.getRawParameterValue("order")->load() > 0.5f;
    const bool eqBeforeTube = apvts.getRawParameterValue("eq_pos")->load() > 0.5f;
    float barSum = organ;
    for (auto b : bars) barSum += b;
    const bool organActive = barSum > 0.003f;

    juce::AudioBuffer<float> dryBuffer;
    dryBuffer.makeCopyOf(buffer);

    preHpf.setCutoffFrequency(isPreAmp ? (76.0f - organ * 24.0f) : (48.0f - organ * 16.0f));
    // Hammond B3 / tonewheel contour: singing midrange bark while keeping drawbar top open
    hammondBarkFilter.setCutoffFrequency(8000.0f - organ * 2000.0f);
    cabHpf.setCutoffFrequency(isPreAmp ? 75.0f : 50.0f);
    cabLpf.setCutoffFrequency(cabTone * (1.0f - organ * 0.10f));

    juce::dsp::AudioBlock<float> mainBlock(buffer);
    juce::dsp::ProcessContextReplacing<float> mainCtx(mainBlock);
    preHpf.process(mainCtx);

    if (eqBeforeTube)
        applyToneEq(buffer);

    // Hammond section first (organ -> tube preamp -> rotary), or after the tube
    if (organFirst && organActive)
        applyOrgan(buffer, bars, organ);

    // 1. 4x Oversampled 12AX7 Tube Stage
    if (drive > 0.002f || dirt > 0.002f)
    {
        auto osBlock = oversampler.processSamplesUp(mainBlock);
        const float driveGain = 1.0f + drive * 23.0f + dirt * 5.0f;
        const float baseBias = 0.10f + dirt * 0.85f;
        const float makeup = 1.0f / (1.0f + drive * 0.85f + dirt * 0.55f);
        const float gritAmt = std::pow(juce::jlimit(0.0f, 1.0f, drive), 1.3f);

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
                float y = triodeShape(x, driveGain, sagBias, dirt);
                if (gritAmt > 0.001f)
                {
                    const float hard = gritStage(y, drive, gritLp[ch & 1]) * 0.8f;
                    y += gritAmt * (hard - y);
                }
                osBlock.setSample(static_cast<int>(ch), static_cast<int>(i), y * makeup);
            }
        }
        oversampler.processSamplesDown(mainBlock);
    }

    if (! organFirst && organActive)
        applyOrgan(buffer, bars, organ);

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
    if (wetBuffer.getNumSamples() < numSamples)
        wetBuffer.setSize(2, numSamples, false, false, true);
    auto* wetLp = wetBuffer.getWritePointer(0);
    auto* wetRp = wetBuffer.getWritePointer(1);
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

        wetLp[i] = wetL;
        wetRp[i] = wetR;
    }

    uiHornAngle.store(hornPhase, std::memory_order_relaxed);
    uiDrumAngle.store(drumPhase, std::memory_order_relaxed);
    uiHornSpeed.store(currentHornHz, std::memory_order_relaxed);
    uiDrumSpeed.store(currentDrumHz, std::memory_order_relaxed);

    // Tone EQ on the wet signal only (unless it was placed before the tube), then dry/wet mix
    if (! eqBeforeTube)
    {
        juce::AudioBuffer<float> wetView(wetBuffer.getArrayOfWritePointers(), 2, numSamples);
        applyToneEq(wetView);
    }

    for (int i = 0; i < numSamples; ++i)
    {
        left[i] = (dryL[i] * (1.0f - mix) + wetLp[i] * mix) * outLevel;
        right[i] = (dryR[i] * (1.0f - mix) + wetRp[i] * mix) * outLevel;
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

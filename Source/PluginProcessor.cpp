/*
  ==============================================================================
    BBD Dimension Plugin Processor
  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

BBDDimensionAudioProcessor::BBDDimensionAudioProcessor()
    : AudioProcessor(BusesProperties()
#if !JucePlugin_IsMidiEffect
#if !JucePlugin_IsSynth
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
#endif
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)
#endif
    ),
      parameters(*this, nullptr, "PARAMS", createParameterLayout())
{
    parameters.addParameterListener("mode", this);
    parameters.addParameterListener("mode1", this);
    parameters.addParameterListener("mode2", this);
    parameters.addParameterListener("mode3", this);
    parameters.addParameterListener("mode4", this);
    parameters.addParameterListener("vintage", this);
    parameters.addParameterListener("wet", this);
}

BBDDimensionAudioProcessor::~BBDDimensionAudioProcessor()
{
    parameters.removeParameterListener("mode", this);
    parameters.removeParameterListener("mode1", this);
    parameters.removeParameterListener("mode2", this);
    parameters.removeParameterListener("mode3", this);
    parameters.removeParameterListener("mode4", this);
    parameters.removeParameterListener("vintage", this);
    parameters.removeParameterListener("wet", this);
}

juce::AudioProcessorValueTreeState::ParameterLayout BBDDimensionAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        "wet", "Wet", 0.0f, 1.0f, 0.5f));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        "vintage", "Vintage", true));

    // Combinable hardware buttons (Mode 1..4; all off = Mode 0 / Off)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        "mode1", "Mode 1", true));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        "mode2", "Mode 2", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        "mode3", "Mode 3", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        "mode4", "Mode 4", false));

    // Legacy single-mode parameter retained for backward compatibility with old presets
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        "mode", "Mode", juce::StringArray("Mode 1", "Mode 2", "Mode 3", "Mode 4"), 0));

    return { params.begin(), params.end() };
}

int BBDDimensionAudioProcessor::getModeMaskFromParameters() const
{
    int mask = 0;
    if (parameters.getRawParameterValue("mode1")->load() > 0.5f) mask |= 0x01;
    if (parameters.getRawParameterValue("mode2")->load() > 0.5f) mask |= 0x02;
    if (parameters.getRawParameterValue("mode3")->load() > 0.5f) mask |= 0x04;
    if (parameters.getRawParameterValue("mode4")->load() > 0.5f) mask |= 0x08;
    return mask;
}

void BBDDimensionAudioProcessor::parameterChanged(const juce::String& parameterID, float newValue)
{
    if (parameterID == "mode1" || parameterID == "mode2" ||
        parameterID == "mode3" || parameterID == "mode4")
    {
        chorus.setModeMask(getModeMaskFromParameters());
    }
    else if (parameterID == "mode")
    {
        if (!syncingModeParameters)
        {
            syncingModeParameters = true;
            const int selected = juce::jlimit(0, 3, static_cast<int>(std::round(newValue)));
            const char* ids[4] = { "mode1", "mode2", "mode3", "mode4" };
            for (int i = 0; i < 4; ++i)
            {
                if (auto* p = parameters.getParameter(ids[i]))
                    p->setValueNotifyingHost(i == selected ? 1.0f : 0.0f);
            }
            chorus.setModeMask(1 << selected);
            syncingModeParameters = false;
        }
    }
    else if (parameterID == "vintage")
    {
        chorus.setVintage(newValue > 0.5f);
    }
    else if (parameterID == "wet")
    {
        chorus.setWet(newValue);
    }
}

const juce::String BBDDimensionAudioProcessor::getName() const { return JucePlugin_Name; }

bool BBDDimensionAudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}

bool BBDDimensionAudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}

bool BBDDimensionAudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}

double BBDDimensionAudioProcessor::getTailLengthSeconds() const { return 0.030; }
int BBDDimensionAudioProcessor::getNumPrograms() { return 1; }
int BBDDimensionAudioProcessor::getCurrentProgram() { return 0; }
void BBDDimensionAudioProcessor::setCurrentProgram(int) {}
const juce::String BBDDimensionAudioProcessor::getProgramName(int) { return {}; }
void BBDDimensionAudioProcessor::changeProgramName(int, const juce::String&) {}

void BBDDimensionAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    chorus.setModeMask(getModeMaskFromParameters());
    chorus.setVintage(parameters.getRawParameterValue("vintage")->load() > 0.5f);
    chorus.setWet(parameters.getRawParameterValue("wet")->load());
    chorus.prepare(sampleRate, samplesPerBlock);
}

void BBDDimensionAudioProcessor::releaseResources() {}

bool BBDDimensionAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    auto inLayout = layouts.getMainInputChannelSet();
    auto outLayout = layouts.getMainOutputChannelSet();

    if (inLayout != juce::AudioChannelSet::mono() &&
        inLayout != juce::AudioChannelSet::stereo())
        return false;

    if (outLayout != juce::AudioChannelSet::stereo())
        return false;

#if !JucePlugin_IsSynth
    if (inLayout.size() > outLayout.size())
        return false;
#endif

    return true;
}

void BBDDimensionAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInputChannels = getTotalNumInputChannels();
    const int numOutputChannels = getTotalNumOutputChannels();

    jassert(numOutputChannels >= 2);

    // Process full block (loads atomics once per block & uses compile-time specialized loop)
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getWritePointer(1);
    const float* inL = buffer.getReadPointer(0);
    const float* inR = (numInputChannels > 1) ? buffer.getReadPointer(1) : nullptr;

    chorus.processBlock(inL, inR, left, right, numSamples);

    for (int ch = 2; ch < numOutputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);
}

bool BBDDimensionAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* BBDDimensionAudioProcessor::createEditor()
{
    return new BBDDimensionAudioProcessorEditor(*this);
}

void BBDDimensionAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void BBDDimensionAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));

    if (xmlState != nullptr && xmlState->hasTagName(parameters.state.getType()))
    {
        parameters.replaceState(juce::ValueTree::fromXml(*xmlState));
        chorus.setModeMask(getModeMaskFromParameters());
        chorus.setVintage(parameters.getRawParameterValue("vintage")->load() > 0.5f);
        chorus.setWet(parameters.getRawParameterValue("wet")->load());
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BBDDimensionAudioProcessor();
}

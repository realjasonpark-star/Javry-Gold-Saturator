#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
JavryGoldAudioProcessor::createParameterLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttributes = AudioParameterFloatAttributes()
                            .withLabel ("dB")
                            .withStringFromValueFunction (
                                [] (float value, int)
                                {
                                    const float rounded = std::round (value * 10.0f) / 10.0f;
                                    return "+" + String (rounded, 1) + " dB";
                                });

    // Single control: SATURATION, 0.0 .. +12.0 dB (0.1 dB steps, default 0.0 dB)
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramSaturation, 1 },
        "Saturation",
        NormalisableRange<float> (0.0f, 12.0f, 0.1f),
        0.0f,
        dbAttributes));

    return layout;
}

//==============================================================================
JavryGoldAudioProcessor::JavryGoldAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    saturationParam = apvts.getRawParameterValue (paramSaturation);
}

JavryGoldAudioProcessor::~JavryGoldAudioProcessor() = default;

//==============================================================================
const juce::String JavryGoldAudioProcessor::getName() const
{
    return "Javry Gold Saturator";
}

bool JavryGoldAudioProcessor::acceptsMidi() const            { return false; }
bool JavryGoldAudioProcessor::producesMidi() const           { return false; }
bool JavryGoldAudioProcessor::isMidiEffect() const           { return false; }
double JavryGoldAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int JavryGoldAudioProcessor::getNumPrograms()                            { return 1; }
int JavryGoldAudioProcessor::getCurrentProgram()                         { return 0; }
void JavryGoldAudioProcessor::setCurrentProgram (int)                    {}
const juce::String JavryGoldAudioProcessor::getProgramName (int)         { return {}; }
void JavryGoldAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void JavryGoldAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double sr = (sampleRate > 0.0) ? sampleRate : 48000.0;
    currentSampleRate.store (sr, std::memory_order_relaxed);

    // Designs the half-band FIR, the emphasis pair, the ISO 226 loudness
    // weighting filters and sizes all scratch buffers (never allocates later).
    dsp.prepare (sr);

    // Exact oversampling chain latency for the DAW delay compensation
    // (224 / 192 / 128 / 0 host samples at 8x / 4x / 2x / 1x).
    setLatencySamples (dsp.getLatencySamples());

    juce::ignoreUnused (samplesPerBlock);
    prepared = true;
}

void JavryGoldAudioProcessor::releaseResources()
{
    prepared = false;
}

bool JavryGoldAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainInput  = layouts.getMainInputChannelSet();
    const auto& mainOutput = layouts.getMainOutputChannelSet();

    if (mainInput != mainOutput)
        return false;

    return mainOutput == juce::AudioChannelSet::mono()
        || mainOutput == juce::AudioChannelSet::stereo();
}

float JavryGoldAudioProcessor::getSaturationDb() const noexcept
{
    return (saturationParam != nullptr) ? saturationParam->load (std::memory_order_relaxed) : 0.0f;
}

//==============================================================================
void JavryGoldAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), maxChannels);

    // Any output channels without a matching input stay silent.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || numChannels <= 0 || ! prepared)
        return;

    jjavry::Parameters params;
    params.saturationDb = (saturationParam != nullptr)
                              ? (double) saturationParam->load (std::memory_order_relaxed)
                              : 0.0;
    dsp.setParameters (params);

    float* channelData[maxChannels] { nullptr, nullptr };
    for (int ch = 0; ch < numChannels; ++ch)
        channelData[ch] = buffer.getWritePointer (ch);

    dsp.processBlock (channelData, numChannels, numSamples);
}

//==============================================================================
juce::AudioProcessorEditor* JavryGoldAudioProcessor::createEditor()
{
    return new JavryGoldAudioProcessorEditor (*this);
}

bool JavryGoldAudioProcessor::hasEditor() const
{
    return true;
}

//==============================================================================
void JavryGoldAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    if (xml != nullptr)
        copyXmlToBinary (*xml, destData);
}

void JavryGoldAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));

    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    if (tree.isValid())
        apvts.replaceState (tree);
}

//==============================================================================
// Plugin factory used by the VST3 wrapper (and the Standalone target if built).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new JavryGoldAudioProcessor();
}

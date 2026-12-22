#pragma once

#include <atomic>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JavryGoldDsp.h"

//==============================================================================
/**
    Javry Gold Saturator - master analog saturation converter (VST3, stereo).

    A 1U gold rack faceplate in the spirit of the Lavry Gold AD122-96 MX:
    a single SATURATION rotary knob (0.0 .. +12.0 dB) on the right, a dual
    37-segment LED level meter on the left, a 6-LED status column and a green
    backlit dot-matrix LCD showing the saturation amount in dB.

    DSP (all in JavryGoldDsp.h, juce-free, 64-bit double precision):
      8x linear-phase half-band FIR oversampling (>= 100 dB aliasing
      suppression), exact-inverse pre/de-emphasis tilt pair, discrete
      Class-A asymmetric transconductance stage, transformer magnetic flux
      saturation, Javry Gold C^2/C^3 6-harmonic smooth-knee soft saturation
      (H2 > H3 > H4 > H5 > H6), 2.5 Hz DC blocker, ISO 226 equal-loudness
      matched auto-gain and a host-rate soft output ceiling.  No hard
      clipping, no NaN/Inf, no allocation or locking on the audio thread.

    Parameter (APVTS id):  saturationDb  (0.0 .. +12.0 dB, default 0.0)
*/
class JavryGoldAudioProcessor final : public juce::AudioProcessor
{
public:
    //==============================================================================
    JavryGoldAudioProcessor();
    ~JavryGoldAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    static constexpr const char* paramSaturation = "saturationDb";
    static constexpr int maxChannels = jjavry::JavryGoldDsp::kMaxChannels;

    /** Holds every parameter (automation + presets through the DAW state). */
    juce::AudioProcessorValueTreeState apvts;

    //==============================================================================
    // Live information for the editor (all safe to call from the message thread)
    float  getMeterLevelDb (int ch)    const noexcept { return dsp.getMeterLevelDb (ch); }
    float  getMeterPeakHoldDb (int ch) const noexcept { return dsp.getMeterPeakHoldDb (ch); }
    /** Reads and clears the no-missed-peak transient latch (atomic exchange). */
    float  takeTransientPeakDb (int ch)      noexcept { return dsp.takeTransientPeakDb (ch); }
    int    getOversamplingFactor()     const noexcept { return dsp.getOversamplingFactor(); }
    double getInternalSampleRate()     const noexcept { return dsp.getInternalSampleRate(); }
    int    getLatencySamplesDsp()      const noexcept { return dsp.getLatencySamples(); }
    bool   isDspPrepared()             const noexcept { return dsp.isPrepared(); }
    double getCurrentSampleRate()      const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }
    float  getSaturationDb()           const noexcept;

private:
    //==============================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    std::atomic<float>* saturationParam = nullptr;
    std::atomic<double> currentSampleRate { 48000.0 };
    bool prepared = false;

    jjavry::JavryGoldDsp dsp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryGoldAudioProcessor)
};

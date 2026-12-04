#pragma once
#include <JuceHeader.h>
#include "LineageLimiter.h"
#include <atomic>

class LineageAudioProcessor : public juce::AudioProcessor
{
public:
    LineageAudioProcessor();
    ~LineageAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Parameter Tree
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Lock-free UI metering readouts
    float getGainReductionDb() const noexcept { return currentGainReductionDb.load (std::memory_order_relaxed); }
    float getInputPeakDb() const noexcept     { return currentInputPeakDb.load (std::memory_order_relaxed); }
    float getOutputPeakDb() const noexcept    { return currentOutputPeakDb.load (std::memory_order_relaxed); }

private:
    lineage::LineageLimiter limiter;

    // Raw atomic parameter pointers for zero-overhead audio-thread access
    std::atomic<float>* inputGainParam        = nullptr;
    std::atomic<float>* ceilingParam          = nullptr;
    std::atomic<float>* transientSplitParam   = nullptr;
    std::atomic<float>* transientReleaseParam = nullptr;
    std::atomic<float>* programReleaseParam   = nullptr;

    // Atomic meters for UI thread
    std::atomic<float> currentGainReductionDb { 0.0f };
    std::atomic<float> currentInputPeakDb     { -100.0f };
    std::atomic<float> currentOutputPeakDb    { -100.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LineageAudioProcessor)
};
#pragma once
#include <JuceHeader.h>
#include "LineageLimiter.h"
#include "PresetManager.h"
#include "DitherProcessor.h"
#include "OpusCodecAuditor.h"
#include <atomic>
#include <array>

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

    // Parameter Tree & Preset Manager
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    lineage::PresetManager presetManager;

    // Lock-free UI metering readouts
    float getGainReductionDb() const noexcept { return currentGainReductionDb.load (std::memory_order_relaxed); }
    float getInputTruePeakDb() const noexcept { return currentInputTpDb.load (std::memory_order_relaxed); }
    float getOutputTruePeakDb() const noexcept{ return currentOutputTpDb.load (std::memory_order_relaxed); }
    float getMomentaryLufs() const noexcept   { return currentMomentaryLufs.load (std::memory_order_relaxed); }
    float getShortTermLufs() const noexcept   { return currentShortTermLufs.load (std::memory_order_relaxed); }

    // Lock-free GR trace ring buffer for 60 fps scrolling waveform
    static constexpr int grHistorySize = 512;
    struct GrTracePoint
    {
        float totalGrDb   = 0.0f;
        float sustainGrDb = 0.0f; // <-- Add this line
        float inputEnvDb  = -60.0f;
    };

    int pullGrHistory (GrTracePoint* dest, int maxPoints) noexcept
    {
        const int numReady = grFifo.getNumReady();
        const int toRead = std::min (numReady, maxPoints);
        if (toRead <= 0)
            return 0;

        int start1, size1, start2, size2;
        grFifo.prepareToRead (toRead, start1, size1, start2, size2);
        for (int i = 0; i < size1; ++i)
            dest[i] = grRing[start1 + i];
        for (int i = 0; i < size2; ++i)
            dest[size1 + i] = grRing[start2 + i];
        grFifo.finishedRead (size1 + size2);
        return size1 + size2;
    }

private:
    lineage::LineageLimiter limiter;

    // Raw atomic parameter pointers for zero-overhead audio-thread access
    std::atomic<float>* inputGainParam        = nullptr;
    std::atomic<float>* ceilingParam          = nullptr;
    std::atomic<float>* transientSplitParam   = nullptr;
    std::atomic<float>* transientReleaseParam = nullptr;
    std::atomic<float>* programReleaseParam   = nullptr;
    std::atomic<float>* transientSoloParam    = nullptr;
    std::atomic<float>* codecModeParam        = nullptr;
    std::atomic<float>* ditherModeParam       = nullptr;

    // Atomic meters for UI thread
    std::atomic<float> currentGainReductionDb { 0.0f };
    std::atomic<float> currentInputTpDb       { -100.0f };
    std::atomic<float> currentOutputTpDb      { -100.0f };
    std::atomic<float> currentMomentaryLufs   { -100.0f };
    std::atomic<float> currentShortTermLufs   { -100.0f };

    // K-weighted / RMS loudness integrators (400 ms Momentary, 3.0 s Short-Term)
    double currentSampleRate = 48000.0;
    float momentaryMeanSq = 0.0f;
    float shortTermMeanSq = 0.0f;

    juce::AbstractFifo grFifo { grHistorySize };
    std::array<GrTracePoint, grHistorySize> grRing {};
    int traceDecimationCounter = 0;
    int traceDecimationStep    = 256;
    float accumMaxGr           = 0.0f;
    float accumMaxSustGr       = 0.0f;
    float accumMaxInDb         = -60.0f;

    lineage::OpusCodecAuditor opusAuditor;
    lineage::DitherProcessor ditherProcessor;

    // ITU-R BS.1770-4 K-weighting filters (Stage 1: +4dB High Shelf, Stage 2: 38Hz High-Pass)
    juce::dsp::IIR::Filter<float> kwShelfL, kwShelfR;
    juce::dsp::IIR::Filter<float> kwHpfL, kwHpfR;

    // True rectangular sliding history (30 x 100ms blocks = 3.0s Short-Term, 4 blocks = 400ms Momentary)
    std::array<double, 30> lufsHopRing {};
    int lufsHopWriteIdx = 0;
    double lufsAccumEnergy = 0.0;
    int lufsAccumSamples = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LineageAudioProcessor)
};
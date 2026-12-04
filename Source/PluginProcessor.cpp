#include "PluginProcessor.h"
#include "PluginEditor.h"

LineageAudioProcessor::LineageAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout()),
      presetManager (apvts, "Hanging Puppet Audio", "Lineage")
{
    inputGainParam        = apvts.getRawParameterValue ("inputGain");
    ceilingParam          = apvts.getRawParameterValue ("ceiling");
    transientSplitParam   = apvts.getRawParameterValue ("transientSplit");
    transientReleaseParam = apvts.getRawParameterValue ("transientRelease");
    programReleaseParam   = apvts.getRawParameterValue ("programRelease");
    transientSoloParam    = apvts.getRawParameterValue ("transientSolo");
    codecModeParam        = apvts.getRawParameterValue ("codecMode");
}

juce::AudioProcessorValueTreeState::ParameterLayout LineageAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "inputGain", 1 },
        "Input Gain",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.01f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ceiling", 1 },
        "Ceiling",
        juce::NormalisableRange<float> (-3.0f, 0.0f, 0.01f),
        -0.2f,
        juce::AudioParameterFloatAttributes().withLabel ("dBTP")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "transientSplit", 1 },
        "Transient Split",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        65.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "transientRelease", 1 },
        "Transient Release",
        juce::NormalisableRange<float> (2.0f, 15.0f, 0.1f, 0.7f),
        5.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "programRelease", 1 },
        "Program Release",
        juce::NormalisableRange<float> (30.0f, 300.0f, 1.0f, 0.6f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "transientSolo", 1 },
        "Transient Solo",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "codecMode", 1 },
        "Codec Mode",
        false));

    return { params.begin(), params.end() };
}

void LineageAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    limiter.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (limiter.getLatencySamples());

    // ~150 Hz UI trace point update rate regardless of sample rate
    traceDecimationStep = std::max (64, static_cast<int> (std::round (sampleRate / 150.0)));
    traceDecimationCounter = 0;
    accumMaxGr      = 0.0f;
    accumMaxSustGr  = 0.0f;
    accumMaxInDb    = -60.0f;
    accumMaxInDb    = -60.0f;
    momentaryMeanSq = 0.0f;
    shortTermMeanSq = 0.0f;
}

void LineageAudioProcessor::releaseResources()
{
    limiter.reset();
}

bool LineageAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return true;
}

void LineageAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0 || buffer.getNumChannels() < 2)
        return;

    // Populate DSP parameter struct from lock-free atomics
    lineage::LineageLimiter::Parameters params;
    params.inputGainDb        = inputGainParam->load (std::memory_order_relaxed);
    params.ceilingDb          = ceilingParam->load (std::memory_order_relaxed);
    params.transientSplit     = transientSplitParam->load (std::memory_order_relaxed) * 0.01f;
    params.transientReleaseMs = transientReleaseParam->load (std::memory_order_relaxed);
    params.programReleaseMs   = programReleaseParam->load (std::memory_order_relaxed);
    params.transientSolo      = transientSoloParam->load (std::memory_order_relaxed) >= 0.5f;
    params.codecMode          = codecModeParam->load (std::memory_order_relaxed) >= 0.5f;

    // Measure raw pre-gain input peak before Input Gain trim is applied
    const float rawInL = buffer.getMagnitude (0, 0, numSamples);
    const float rawInR = buffer.getMagnitude (1, 0, numSamples);
    const float rawInPeakDb = juce::Decibels::gainToDecibels (std::max (rawInL, rawInR), -100.0f);
    currentInputTpDb.store (rawInPeakDb, std::memory_order_relaxed);

    // Process block
    limiter.processBlock (buffer, params);

    // Pull true-peak & GR telemetry from limiter
    const auto telem = limiter.getLastBlockTelemetry();
    currentOutputTpDb.store (telem.outputTpDb, std::memory_order_relaxed);
    currentGainReductionDb.store (telem.totalGrDb, std::memory_order_relaxed);

    // Compute stereo RMS power for Momentary (400 ms) & Short-Term (3.0 s) LUFS readouts
    const auto* outL = buffer.getReadPointer (0);
    const auto* outR = buffer.getReadPointer (1);
    double sumSq = 0.0;
    for (int i = 0; i < numSamples; ++i)
        sumSq += static_cast<double> (outL[i]) * outL[i] + static_cast<double> (outR[i]) * outR[i];

    const float blockPower = static_cast<float> (sumSq / static_cast<double> (numSamples));
    const float momAlpha   = std::exp (-static_cast<float> (numSamples) / (static_cast<float> (currentSampleRate) * 0.400f));
    const float stAlpha    = std::exp (-static_cast<float> (numSamples) / (static_cast<float> (currentSampleRate) * 3.000f));

    momentaryMeanSq = blockPower + momAlpha * (momentaryMeanSq - blockPower);
    shortTermMeanSq = blockPower + stAlpha  * (shortTermMeanSq - blockPower);

    const float momLufs = (momentaryMeanSq > 1.0e-12f)
        ? (-0.691f + 10.0f * std::log10 (momentaryMeanSq))
        : -100.0f;
    const float stLufs = (shortTermMeanSq > 1.0e-12f)
        ? (-0.691f + 10.0f * std::log10 (shortTermMeanSq))
        : -100.0f;

    currentMomentaryLufs.store (momLufs, std::memory_order_relaxed);
    currentShortTermLufs.store (stLufs, std::memory_order_relaxed);

    // Push decimated GR trace frame into lock-free FIFO for UI waveform
    accumMaxGr     = std::max (accumMaxGr, telem.totalGrDb);
    accumMaxSustGr = std::max (accumMaxSustGr, telem.sustainGrDb); // <-- Add this
    accumMaxInDb   = std::max (accumMaxInDb, telem.inputTpDb);
    traceDecimationCounter += numSamples;

    if (traceDecimationCounter >= traceDecimationStep)
    {
        int start1, size1, start2, size2;
        grFifo.prepareToWrite (1, start1, size1, start2, size2);
        if (size1 > 0)
            grRing[start1] = { accumMaxGr, accumMaxSustGr, accumMaxInDb }; // <-- Pass all 3 into the struct
        grFifo.finishedWrite (size1 + size2);

        traceDecimationCounter = 0;
        accumMaxGr     = 0.0f;
        accumMaxSustGr = 0.0f; // <-- Reset it here too
        accumMaxInDb   = -60.0f;
    }
}

juce::AudioProcessorEditor* LineageAudioProcessor::createEditor()
{
    return new LineageAudioProcessorEditor (*this);
}

void LineageAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void LineageAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr)
        presetManager.restoreStateFromXml (*xmlState);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LineageAudioProcessor();
}
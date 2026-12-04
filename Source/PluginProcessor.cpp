#include "PluginProcessor.h"
// #include "PluginEditor.h"

LineageAudioProcessor::LineageAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    inputGainParam        = apvts.getRawParameterValue ("inputGain");
    ceilingParam          = apvts.getRawParameterValue ("ceiling");
    transientSplitParam   = apvts.getRawParameterValue ("transientSplit");
    transientReleaseParam = apvts.getRawParameterValue ("transientRelease");
    programReleaseParam   = apvts.getRawParameterValue ("programRelease");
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
        -0.5f,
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

    return { params.begin(), params.end() };
}

void LineageAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    limiter.prepare (sampleRate, samplesPerBlock);

    // Report exact combined FIR + lookahead latency to the host for sample-accurate PDC
    setLatencySamples (limiter.getLatencySamples());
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

    // Measure input sample peak for metering before processing
    const float inMagL = buffer.getMagnitude (0, 0, numSamples);
    const float inMagR = buffer.getMagnitude (1, 0, numSamples);
    const float inPeakDb = juce::Decibels::gainToDecibels (std::max (inMagL, inMagR), -100.0f);
    currentInputPeakDb.store (inPeakDb, std::memory_order_relaxed);

    // Populate DSP parameter struct from lock-free atomics
    lineage::LineageLimiter::Parameters params;
    params.inputGainDb        = inputGainParam->load (std::memory_order_relaxed);
    params.ceilingDb          = ceilingParam->load (std::memory_order_relaxed);
    params.transientSplit     = transientSplitParam->load (std::memory_order_relaxed) * 0.01f;
    params.transientReleaseMs = transientReleaseParam->load (std::memory_order_relaxed);
    params.programReleaseMs   = programReleaseParam->load (std::memory_order_relaxed);

    // Process block
    limiter.processBlock (buffer, params);

    // Measure output sample peak and store gain reduction readout
    const float outMagL = buffer.getMagnitude (0, 0, numSamples);
    const float outMagR = buffer.getMagnitude (1, 0, numSamples);
    const float outPeakDb = juce::Decibels::gainToDecibels (std::max (outMagL, outMagR), -100.0f);
    currentOutputPeakDb.store (outPeakDb, std::memory_order_relaxed);

    currentGainReductionDb.store (limiter.getGainReductionDb(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* LineageAudioProcessor::createEditor()
{
    // GenericAudioProcessorEditor gives you instant functional sliders for v0.1 DSP testing
    // before building your custom UI + Tiny cat silhouette!
    return new juce::GenericAudioProcessorEditor (*this);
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
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LineageAudioProcessor();
}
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

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "ditherMode", 1 },
        "Dither",
        juce::StringArray { "Off", "24-Bit TPDF", "16-Bit TPDF", "16-Bit Shaped" },
        0));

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

    // ITU-R BS.1770-4 K-weighting biquad coefficients (exact bilinear transform for any sample rate)
    auto makeKWeightingShelf = [] (double fs)
    {
        const double db = 3.999843853973347;
        const double f0 = 1681.974450955533;
        const double Q  = 0.7071752369554196;
        const double K  = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double Vh = std::pow (10.0, db / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        return juce::dsp::IIR::Coefficients<float>::Ptr (new juce::dsp::IIR::Coefficients<float> (
            static_cast<float> ((Vh + Vb * K / Q + K * K) / a0),
            static_cast<float> (2.0 * (K * K - Vh) / a0),
            static_cast<float> ((Vh - Vb * K / Q + K * K) / a0),
            1.0f,
            static_cast<float> (2.0 * (K * K - 1.0) / a0),
            static_cast<float> ((1.0 - K / Q + K * K) / a0)));
    };

    auto makeKWeightingHpf = [] (double fs)
    {
        const double f0 = 38.13547087602444;
        const double Q  = 0.5003270373238773;
        const double K  = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        return juce::dsp::IIR::Coefficients<float>::Ptr (new juce::dsp::IIR::Coefficients<float> (
            1.0f, -2.0f, 1.0f,
            1.0f,
            static_cast<float> (2.0 * (K * K - 1.0) / a0),
            static_cast<float> ((1.0 - K / Q + K * K) / a0)));
    };

    kwShelfL.coefficients = kwShelfR.coefficients = makeKWeightingShelf (sampleRate);
    kwHpfL.coefficients   = kwHpfR.coefficients   = makeKWeightingHpf (sampleRate);
    kwShelfL.reset(); kwShelfR.reset();
    kwHpfL.reset();   kwHpfR.reset();
    lufsHopRing.fill (0.0);
    lufsHopWriteIdx = 0;
    lufsAccumEnergy = 0.0;
    lufsAccumSamples = 0;

    opusAuditor.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (limiter.getLatencySamples() + opusAuditor.getLatencySamples());
    ditherProcessor.reset();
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

    // Measure raw pre-gain input peak before Input Gain trim is applied
    const float rawInL = buffer.getMagnitude (0, 0, numSamples);
    const float rawInR = buffer.getMagnitude (1, 0, numSamples);
    const float rawInPeakDb = juce::Decibels::gainToDecibels (std::max (rawInL, rawInR), -100.0f);
    currentInputTpDb.store (rawInPeakDb, std::memory_order_relaxed);

    // Process block
    limiter.processBlock (buffer, params);

    const bool codecOn = codecModeParam->load (std::memory_order_relaxed) > 0.5f;
    opusAuditor.processBlock (buffer, codecOn);

    const auto telem = limiter.getLastBlockTelemetry();
    float measuredOutTpDb = telem.outputTpDb;

    if (codecOn && buffer.getNumChannels() >= 2)
    {
        const auto* postL = buffer.getReadPointer (0);
        const auto* postR = buffer.getReadPointer (1);
        float maxPostLinear = 0.0f;

        // 4x Catmull-Rom inter-sample true-peak check on the post-Opus buffer
        for (int i = 1; i < buffer.getNumSamples() - 2; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* p = (ch == 0) ? postL : postR;
                const float y0 = p[i - 1], y1 = p[i], y2 = p[i + 1], y3 = p[i + 2];
                maxPostLinear = std::max (maxPostLinear, std::abs (y1));

                for (int sub = 1; sub <= 3; ++sub)
                {
                    const float t  = 0.25f * static_cast<float> (sub);
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    const float interp = 0.5f * ((2.0f * y1)
                                               + (-y0 + y2) * t
                                               + (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2
                                               + (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
                    maxPostLinear = std::max (maxPostLinear, std::abs (interp));
                }
            }
        }

        const float postOpusTpDb = juce::Decibels::gainToDecibels (maxPostLinear, -100.0f);
        measuredOutTpDb = std::max (measuredOutTpDb, postOpusTpDb);
    }

    currentOutputTpDb.store (measuredOutTpDb, std::memory_order_relaxed);
    currentGainReductionDb.store (telem.totalGrDb, std::memory_order_relaxed);

    // Compute stereo RMS power for Momentary (400 ms) & Short-Term (3.0 s) LUFS readouts
    // Compute ITU-R BS.1770-4 K-weighted stereo power for Momentary (400 ms) & Short-Term (3.0 s) LUFS
    const auto* outL = buffer.getReadPointer (0);
    const auto* outR = buffer.getReadPointer (1);

    const int hopSamples = std::max (1, static_cast<int> (std::llround (currentSampleRate * 0.100)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float kwL = kwHpfL.processSample (kwShelfL.processSample (outL[i]));
        const float kwR = kwHpfR.processSample (kwShelfR.processSample (outR[i]));

        lufsAccumEnergy += static_cast<double> (kwL) * kwL + static_cast<double> (kwR) * kwR;
        ++lufsAccumSamples;

        if (lufsAccumSamples >= hopSamples)
        {
            lufsHopRing[static_cast<size_t> (lufsHopWriteIdx)] = lufsAccumEnergy / static_cast<double> (lufsAccumSamples);
            lufsHopWriteIdx = (lufsHopWriteIdx + 1) % 30;
            lufsAccumEnergy = 0.0;
            lufsAccumSamples = 0;

            // 400 ms Momentary = average of latest 4 x 100 ms hops
            double momSum = 0.0;
            for (int h = 0; h < 4; ++h)
            {
                const int idx = (lufsHopWriteIdx - 1 - h + 30) % 30;
                momSum += lufsHopRing[static_cast<size_t> (idx)];
            }

            // 3.0 s Short-Term = average of all 30 x 100 ms hops
            double stSum = 0.0;
            for (int h = 0; h < 30; ++h)
                stSum += lufsHopRing[static_cast<size_t> (h)];

            const float momMeanSq = static_cast<float> (momSum / 4.0);
            const float stMeanSq  = static_cast<float> (stSum / 30.0);

            const float momLufs = (momMeanSq > 1.0e-12f)
                ? (-0.691f + 10.0f * std::log10 (momMeanSq))
                : -100.0f;
            const float stLufs = (stMeanSq > 1.0e-12f)
                ? (-0.691f + 10.0f * std::log10 (stMeanSq))
                : -100.0f;

            currentMomentaryLufs.store (momLufs, std::memory_order_relaxed);
            currentShortTermLufs.store (stLufs, std::memory_order_relaxed);
        }
    }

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

    const int ditherIdx = static_cast<int> (apvts.getRawParameterValue ("ditherMode")->load());
    const auto ditherMode = static_cast<lineage::DitherMode> (juce::jlimit (0, 3, ditherIdx));

    if (ditherMode != lineage::DitherMode::Off && buffer.getNumChannels() >= 2)
    {
        auto* ditherL = buffer.getWritePointer (0);
        auto* ditherR = buffer.getWritePointer (1);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
            ditherProcessor.processStereoSample (ditherL[i], ditherR[i], ditherMode);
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
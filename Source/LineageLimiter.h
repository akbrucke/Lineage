#pragma once
#include <JuceHeader.h>
#include "TruePeakDetector.h"
#include "TransientAnalyzer.h"
#include "DualStageGainComputer.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace lineage
{

class LineageLimiter
{
public:
    struct Parameters
    {
        float inputGainDb        = 0.0f;   // 0.0 to +24.0 dB
        float ceilingDb          = -0.1f;  // -3.0 to 0.0 dBTP
        float transientSplit     = 0.65f;  // 0.0 to 1.0 (0% to 100%)
        float transientReleaseMs = 5.0f;   // 2.0 to 15.0 ms
        float programReleaseMs   = 100.0f; // 30.0 to 300.0 ms
    };

    LineageLimiter() = default;

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        detector.prepare (sampleRate);
        postDetector.prepare (sampleRate);
        transientAnalyzer.prepare (sampleRate);
        gainComputer.prepare (sampleRate);

        // Stage 1 latency = linear-phase FIR group delay + lookahead S-curve window
        stage1LatencySamples = detector.getLatencySamples() + gainComputer.getLookaheadSamples();

        // Stage 2 (closed-loop post-gain ISP trim) uses a 1.0 ms lookahead ramp + postDetector FIR delay
        postLookaheadSamples = std::max (1, static_cast<int> (std::round (0.001 * sampleRate)));
        verifyDelaySamples   = postDetector.getLatencySamples() + postLookaheadSamples;

        // Total reported plugin latency (~3.2 ms total)
        totalLatencySamples = stage1LatencySamples + verifyDelaySamples;

        delayBufferSize = stage1LatencySamples + 4;
        delayL.assign (delayBufferSize, 0.0f);
        delayR.assign (delayBufferSize, 0.0f);
        delayWriteIdx = 0;

        verifyBufSize = verifyDelaySamples + 4;
        verifyL.assign (verifyBufSize, 0.0f);
        verifyR.assign (verifyBufSize, 0.0f);
        verifyWriteIdx = 0;

        postOvershootRing.assign (postLookaheadSamples + 1, 0.0f);
        postRingWriteIdx = 0;

        postWeights.resize (postLookaheadSamples + 1);
        for (int k = 0; k <= postLookaheadSamples; ++k)
        {
            if (k <= 2)
            {
                postWeights[k] = 1.0f;
            }
            else
            {
                const double progress = 1.0 - (static_cast<double> (k - 2) / static_cast<double> (postLookaheadSamples - 2));
                postWeights[k] = static_cast<float> (0.5 * (1.0 - std::cos (juce::MathConstants<double>::pi * progress)));
            }
        }

        postTrimGrDb = 0.0f;
        postTrimRelCoeff = static_cast<float> (std::exp (-1.0 / (sampleRate * 0.012))); // 12 ms smooth release

        smoothedInputGain.reset (sampleRate, 0.015);
        smoothedInputGain.setCurrentAndTargetValue (1.0f);
    }

    void reset()
    {
        detector.reset();
        postDetector.reset();
        transientAnalyzer.reset();
        gainComputer.reset();

        std::fill (delayL.begin(), delayL.end(), 0.0f);
        std::fill (delayR.begin(), delayR.end(), 0.0f);
        delayWriteIdx = 0;

        std::fill (verifyL.begin(), verifyL.end(), 0.0f);
        std::fill (verifyR.begin(), verifyR.end(), 0.0f);
        verifyWriteIdx = 0;

        std::fill (postOvershootRing.begin(), postOvershootRing.end(), 0.0f);
        postRingWriteIdx = 0;

        postTrimGrDb = 0.0f;
    }

    int getLatencySamples() const noexcept
    {
        return totalLatencySamples;
    }

    float getGainReductionDb() const noexcept
    {
        return gainComputer.getLastGainReductionDb() + postTrimGrDb;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, const Parameters& params) noexcept
    {
        const int numSamples = buffer.getNumSamples();
        const int numChannels = buffer.getNumChannels();

        if (numChannels < 2 || numSamples == 0)
            return;

        smoothedInputGain.setTargetValue (juce::Decibels::decibelsToGain (params.inputGainDb));
        const float ceilingLinear = juce::Decibels::decibelsToGain (params.ceilingDb);
        const float strictCeiling = ceilingLinear * 0.9988f; // -0.01 dB precision margin

        auto* left  = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        for (int i = 0; i < numSamples; ++i)
        {
            const float inGain = smoothedInputGain.getNextValue();
            const float drivenL = left[i]  * inGain;
            const float drivenR = right[i] * inGain;

            // 1. Push driven 1x stereo audio into Stage 1 lookahead delay buffer
            delayL[delayWriteIdx] = drivenL;
            delayR[delayWriteIdx] = drivenR;

            // 2. Primary Sidechain: Continuous-time linked true peak + 3-band transient confidence
            const float truePeak = detector.processSample (drivenL, drivenR);
            const float alpha    = transientAnalyzer.processSample (drivenL, drivenR, params.transientSplit);

            // 3. Primary Gain Computer
            const float primaryGain = gainComputer.processSample (
                truePeak,
                alpha,
                ceilingLinear,
                params.transientReleaseMs,
                params.programReleaseMs
            );

            // 4. Read Stage 1 lookahead-aligned audio and apply primary envelope
            int delayReadIdx = delayWriteIdx - stage1LatencySamples;
            if (delayReadIdx < 0)
                delayReadIdx += delayBufferSize;

            const float stage1L = delayL[delayReadIdx] * primaryGain;
            const float stage1R = delayR[delayReadIdx] * primaryGain;

            // 5. Stage 2 Lookahead True-Peak Verification:
            //    Catches any residual post-modulation ISP with a 1.0 ms raised-cosine ramp
            verifyL[verifyWriteIdx] = stage1L;
            verifyR[verifyWriteIdx] = stage1R;

            const float postPeak = postDetector.processSample (stage1L, stage1R);
            float postExcessDb = 0.0f;
            if (postPeak > strictCeiling && strictCeiling > 1.0e-9f)
                postExcessDb = 20.0f * std::log10 (postPeak / strictCeiling);

            postOvershootRing[postRingWriteIdx] = postExcessDb;

            float rampedPostReqDb = 0.0f;
            const int postRingSize = static_cast<int> (postOvershootRing.size());
            int pReadIdx = postRingWriteIdx + 1;
            if (pReadIdx >= postRingSize)
                pReadIdx = 0;

            for (int k = 0; k < postRingSize; ++k)
            {
                rampedPostReqDb = std::max (rampedPostReqDb, postOvershootRing[pReadIdx] * postWeights[k]);
                if (++pReadIdx >= postRingSize)
                    pReadIdx = 0;
            }

            if (++postRingWriteIdx >= postRingSize)
                postRingWriteIdx = 0;

            if (rampedPostReqDb >= postTrimGrDb)
                postTrimGrDb = rampedPostReqDb;
            else
                postTrimGrDb *= postTrimRelCoeff;

            int verifyReadIdx = verifyWriteIdx - verifyDelaySamples;
            if (verifyReadIdx < 0)
                verifyReadIdx += verifyBufSize;

            const float postTrimGain = std::pow (10.0f, -postTrimGrDb / 20.0f);

            left[i]  = verifyL[verifyReadIdx] * postTrimGain;
            right[i] = verifyR[verifyReadIdx] * postTrimGain;

            if (++delayWriteIdx >= delayBufferSize)
                delayWriteIdx = 0;

            if (++verifyWriteIdx >= verifyBufSize)
                verifyWriteIdx = 0;
        }
    }

private:
    TruePeakDetector detector;
    TruePeakDetector postDetector;
    TransientAnalyzer transientAnalyzer;
    DualStageGainComputer gainComputer;

    int stage1LatencySamples = 0;
    int postLookaheadSamples = 0;
    int verifyDelaySamples   = 0;
    int totalLatencySamples  = 0;

    int delayBufferSize = 0;
    int delayWriteIdx   = 0;

    int verifyBufSize   = 0;
    int verifyWriteIdx  = 0;

    std::vector<float> delayL;
    std::vector<float> delayR;
    std::vector<float> verifyL;
    std::vector<float> verifyR;

    std::vector<float> postOvershootRing;
    std::vector<float> postWeights;
    int postRingWriteIdx = 0;

    float postTrimGrDb = 0.0f;
    float postTrimRelCoeff = 0.998f;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smoothedInputGain;
};

} // namespace lineage
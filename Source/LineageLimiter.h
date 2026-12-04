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
        float ceilingDb          = -0.2f;  // -3.0 to 0.0 dBTP
        float transientSplit     = 0.65f;  // 0.0 to 1.0 (0% to 100%)
        float transientReleaseMs = 5.0f;   // 2.0 to 15.0 ms
        float programReleaseMs   = 100.0f; // 30.0 to 300.0 ms
        bool  transientSolo      = false;  // Auditions isolated transient reduction delta
        bool  codecMode          = false;  // Auto -1.0 dBTP ceiling + lossy codec audition
    };

    struct TelemetrySample
    {
        float totalGrDb     = 0.0f;
        float transientGrDb = 0.0f;
        float sustainGrDb   = 0.0f;
        float inputTpDb     = -100.0f;
        float outputTpDb    = -100.0f;
    };

    LineageLimiter() = default;

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        fs = sampleRate;
        detector.prepare (sampleRate);
        postDetector.prepare (sampleRate);
        transientAnalyzer.prepare (sampleRate);
        gainComputer.prepare (sampleRate);

        stage1LatencySamples = detector.getLatencySamples() + gainComputer.getLookaheadSamples();

        postLookaheadSamples = std::max (1, static_cast<int> (std::round (0.001 * sampleRate)));
        verifyDelaySamples   = postDetector.getLatencySamples() + postLookaheadSamples;

        totalLatencySamples = stage1LatencySamples + verifyDelaySamples;

        delayBufferSize = stage1LatencySamples + 4;
        delayL.assign (delayBufferSize, 0.0f);
        delayR.assign (delayBufferSize, 0.0f);
        delayWriteIdx = 0;

        verifyBufSize = verifyDelaySamples + 4;
        verifyL.assign (verifyBufSize, 0.0f);
        verifyR.assign (verifyBufSize, 0.0f);
        dryAlignL.assign (verifyBufSize, 0.0f);
        dryAlignR.assign (verifyBufSize, 0.0f);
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
        postTrimRelCoeff = static_cast<float> (std::exp (-1.0 / (sampleRate * 0.012)));

        // Codec audition filters (~17.5 kHz AAC/MP3 psychoacoustic low-pass + pre-echo transient ring)
        const double codecCutoff = std::min (17500.0, sampleRate * 0.45);
        codecLpCoeff = static_cast<float> (std::exp (-2.0 * juce::MathConstants<double>::pi * codecCutoff / sampleRate));
        codecLpStateL = 0.0f;
        codecLpStateR = 0.0f;
        codecPrevL    = 0.0f;
        codecPrevR    = 0.0f;

        smoothedInputGain.reset (sampleRate, 0.015);
        smoothedInputGain.setCurrentAndTargetValue (1.0f);

        smoothedSoloMix.reset (sampleRate, 0.015);
        smoothedSoloMix.setCurrentAndTargetValue (0.0f);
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
        std::fill (dryAlignL.begin(), dryAlignL.end(), 0.0f);
        std::fill (dryAlignR.begin(), dryAlignR.end(), 0.0f);
        verifyWriteIdx = 0;

        std::fill (postOvershootRing.begin(), postOvershootRing.end(), 0.0f);
        postRingWriteIdx = 0;

        postTrimGrDb = 0.0f;
        codecLpStateL = 0.0f;
        codecLpStateR = 0.0f;
        codecPrevL    = 0.0f;
        codecPrevR    = 0.0f;
    }

    int getLatencySamples() const noexcept
    {
        return totalLatencySamples;
    }

    float getGainReductionDb() const noexcept
    {
        return gainComputer.getLastGainReductionDb() + postTrimGrDb;
    }

    TelemetrySample getLastBlockTelemetry() const noexcept
    {
        return lastTelemetry;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, const Parameters& params) noexcept
    {
        const int numSamples = buffer.getNumSamples();
        const int numChannels = buffer.getNumChannels();

        if (numChannels < 2 || numSamples == 0)
            return;

        smoothedInputGain.setTargetValue (juce::Decibels::decibelsToGain (params.inputGainDb));
        smoothedSoloMix.setTargetValue (params.transientSolo ? 1.0f : 0.0f);

        // When Codec Mode is active, auto-lower ceiling to at least -1.0 dBTP and boost transient relief slightly
        const float activeCeilingDb = params.codecMode
            ? std::min (params.ceilingDb, -1.0f)
            : params.ceilingDb;

        const float activeSplit = params.codecMode
            ? juce::jlimit (0.0f, 1.0f, params.transientSplit + 0.10f)
            : params.transientSplit;

        const float ceilingLinear = juce::Decibels::decibelsToGain (activeCeilingDb);
        const float strictCeiling = ceilingLinear * 0.9988f;

        auto* left  = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        float blockMaxInTp    = 0.0f;
        float blockMaxOutTp   = 0.0f;
        float blockMaxTotalGr = 0.0f;
        float blockMaxTransGr = 0.0f;
        float blockMaxSustGr  = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inGain  = smoothedInputGain.getNextValue();
            const float soloMix = smoothedSoloMix.getNextValue();

            const float drivenL = left[i]  * inGain;
            const float drivenR = right[i] * inGain;

            // 1. Push driven 1x stereo audio into Stage 1 lookahead delay buffer
            delayL[delayWriteIdx] = drivenL;
            delayR[delayWriteIdx] = drivenR;

            // 2. Primary Sidechain: Continuous-time linked true peak + 3-band transient confidence
            const float truePeak = detector.processSample (drivenL, drivenR);
            const float preGainTruePeak = truePeak / std::max (inGain, 1.0e-6f);
            blockMaxInTp = std::max (blockMaxInTp, preGainTruePeak);
            const float alpha    = transientAnalyzer.processSample (drivenL, drivenR, activeSplit);

            blockMaxInTp = std::max (blockMaxInTp, truePeak);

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

            const float dryDelayedL = delayL[delayReadIdx];
            const float dryDelayedR = delayR[delayReadIdx];

            const float stage1L = dryDelayedL * primaryGain;
            const float stage1R = dryDelayedR * primaryGain;

            // 5. Stage 2 Lookahead True-Peak Verification
            verifyL[verifyWriteIdx]   = stage1L;
            verifyR[verifyWriteIdx]   = stage1R;
            dryAlignL[verifyWriteIdx] = dryDelayedL;
            dryAlignR[verifyWriteIdx] = dryDelayedR;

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

            float outL = verifyL[verifyReadIdx] * postTrimGain;
            float outR = verifyR[verifyReadIdx] * postTrimGain;

            // Track true-peak output and per-stage gain reduction telemetry
            blockMaxOutTp   = std::max (blockMaxOutTp, postPeak * postTrimGain);
            const float totalGrNow = gainComputer.getLastGainReductionDb() + postTrimGrDb;
            blockMaxTotalGr = std::max (blockMaxTotalGr, totalGrNow);

            // Optional Lossy Codec Audition (AAC/Vorbis perceptual bandlimit + M/S quantization + transient edge)
            if (params.codecMode)
            {
                // 1. Psychoacoustic HF roll-off (~17.5 kHz)
                codecLpStateL = outL + codecLpCoeff * (codecLpStateL - outL);
                codecLpStateR = outR + codecLpCoeff * (codecLpStateR - outR);

                // 2. Perceptual M/S subband quantization (simulates 192-256 kbps AAC bit-pool allocation)
                float mid  = 0.5f * (codecLpStateL + codecLpStateR);
                float side = 0.5f * (codecLpStateL - codecLpStateR);

                constexpr float midStep  = 1.0f / 2048.0f;
                constexpr float sideStep = 1.0f / 768.0f;
                mid  = std::round (mid  / midStep)  * midStep;
                side = std::round (side / sideStep) * sideStep;

                // 3. Subtle MDCT pre-echo dispersion on sharp edges
                const float encL = (mid + side) * 0.96f + codecPrevL * 0.04f;
                const float encR = (mid - side) * 0.96f + codecPrevR * 0.04f;
                codecPrevL = mid + side;
                codecPrevR = mid - side;

                outL = encL;
                outR = encR;
            }

            // Optional Transient Signal Solo (auditions isolated transient reduction delta)
            if (soloMix > 0.0001f)
            {
                const float deltaL = dryAlignL[verifyReadIdx] - outL;
                const float deltaR = dryAlignR[verifyReadIdx] - outR;
                outL = outL + soloMix * (deltaL - outL);
                outR = outR + soloMix * (deltaR - outR);
            }

            left[i]  = outL;
            right[i] = outR;

            if (++delayWriteIdx >= delayBufferSize)
                delayWriteIdx = 0;

            if (++verifyWriteIdx >= verifyBufSize)
                verifyWriteIdx = 0;

            blockMaxTransGr = std::max (blockMaxTransGr, gainComputer.getLastTransientGrDb());
            blockMaxSustGr  = std::max (blockMaxSustGr,  gainComputer.getLastSustainGrDb());
        }

        lastTelemetry.totalGrDb     = blockMaxTotalGr;
        lastTelemetry.transientGrDb = blockMaxTransGr;
        lastTelemetry.sustainGrDb   = blockMaxSustGr;
        lastTelemetry.inputTpDb     = juce::Decibels::gainToDecibels (blockMaxInTp, -100.0f);
        lastTelemetry.outputTpDb    = juce::Decibels::gainToDecibels (blockMaxOutTp, -100.0f);
    }

private:
    double fs = 48000.0;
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
    std::vector<float> dryAlignL;
    std::vector<float> dryAlignR;

    std::vector<float> postOvershootRing;
    std::vector<float> postWeights;
    int postRingWriteIdx = 0;

    float postTrimGrDb = 0.0f;
    float postTrimRelCoeff = 0.998f;

    float codecLpCoeff  = 0.1f;
    float codecLpStateL = 0.0f;
    float codecLpStateR = 0.0f;
    float codecPrevL    = 0.0f;
    float codecPrevR    = 0.0f;

    TelemetrySample lastTelemetry;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smoothedInputGain;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoothedSoloMix;
};

} // namespace lineage
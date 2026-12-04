#pragma once
#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>

namespace lineage
{

class DualStageGainComputer
{
public:
    DualStageGainComputer() = default;

    void prepare (double sampleRate)
    {
        fs = sampleRate;

        // 2.0 ms lookahead attack window for raised-cosine S-curve gain reduction ramp
        lookaheadSamples = std::max (1, static_cast<int> (std::round (0.002 * fs)));

        // ~0.75 ms minimum hold window on the transient/ISP path before release begins
        minHoldSamples = std::max (1, static_cast<int> (std::round (0.00075 * fs)));

        overshootRing.assign (lookaheadSamples + 1, 0.0f);
        alphaRing.assign (lookaheadSamples + 1, 0.0f);

        // Precompute raised-cosine lookahead weights w[k] in [0, 1]
        // k = 0 is oldest sample (exiting lookahead now -> weight 1.0)
        // k = lookaheadSamples is newest sample (entering lookahead -> weight 0.0)
        attackWeights.resize (lookaheadSamples + 1);
        const int flatTopSamples = std::max (3, static_cast<int> (std::round (0.0001 * fs))); // ~0.1 ms (4-5 samples) flat crest

        for (int k = 0; k <= lookaheadSamples; ++k)
        {
            if (k <= flatTopSamples)
            {
                attackWeights[k] = 1.0f;
            }
            else
            {
                const double progress = 1.0 - (static_cast<double> (k - flatTopSamples) / static_cast<double> (lookaheadSamples - flatTopSamples));
                attackWeights[k] = static_cast<float> (0.5 * (1.0 - std::cos (juce::MathConstants<double>::pi * progress)));
            }
        }

        reset();
    }

    void reset()
    {
        std::fill (overshootRing.begin(), overshootRing.end(), 0.0f);
        std::fill (alphaRing.begin(), alphaRing.end(), 0.0f);
        ringWriteIdx = 0;

        sustainGrDb = 0.0f;
        transientGrDb = 0.0f;
        holdCounter = 0;
        lastTotalGrDb = 0.0f;
    }

    int getLookaheadSamples() const noexcept
    {
        return lookaheadSamples;
    }

    float getLastGainReductionDb() const noexcept
    {
        return lastTotalGrDb;
    }

    // Feeds current detected true-peak (linear) and transient confidence alpha [0, 1],
    // returns linear gain multiplier g_total[n] <= 1.0 aligned to the lookahead output.
    float processSample (float truePeakLinear,
                         float alpha,
                         float ceilingLinear,
                         float transientReleaseMs,
                         float programReleaseMs) noexcept
    {
        // 1. Compute raw overshoot in dB with a 0.02 dB safety margin for passband/modulation accuracy
        const float safeCeiling = ceilingLinear * 0.9977f; // ~ -0.02 dB margin
        float rawOvershootDb = 0.0f;
        if (truePeakLinear > safeCeiling && safeCeiling > 1.0e-9f)
            rawOvershootDb = 20.0f * std::log10 (truePeakLinear / safeCeiling);

        overshootRing[ringWriteIdx] = rawOvershootDb;
        alphaRing[ringWriteIdx] = alpha;

        // 2. Scan lookahead window with raised-cosine S-curve ramp so gain reaches full depth
        //    smoothly right as the peak exits the delay line.
        float rampedTotalReqDb = 0.0f;
        float rampedSustainReqDb = 0.0f;

        const int ringSize = static_cast<int> (overshootRing.size());
        int readIdx = ringWriteIdx + 1;
        if (readIdx >= ringSize)
            readIdx = 0;

        for (int k = 0; k < ringSize; ++k)
        {
            const float ov = overshootRing[readIdx];
            const float a  = alphaRing[readIdx];
            const float w  = attackWeights[k];

            const float weightedOv = ov * w;
            rampedTotalReqDb = std::max (rampedTotalReqDb, weightedOv);

            // Sustain path ignores pure transient spikes proportionally to (1 - alpha)
            const float sustainShare = weightedOv * (1.0f - a);
            rampedSustainReqDb = std::max (rampedSustainReqDb, sustainShare);

            if (++readIdx >= ringSize)
                readIdx = 0;
        }

        // Advance ring write pointer
        if (++ringWriteIdx >= ringSize)
            ringWriteIdx = 0;

        // 3. Update Sustain / Program Envelope (slow, smooth recovery)
        const float progRelSec = std::max (0.010f, programReleaseMs * 0.001f);
        const float progRelCoeff = std::exp (-1.0f / (static_cast<float> (fs) * progRelSec));

        if (rampedSustainReqDb >= sustainGrDb)
            sustainGrDb = rampedSustainReqDb;
        else
            sustainGrDb = rampedSustainReqDb + progRelCoeff * (sustainGrDb - rampedSustainReqDb);

        // 4. Residual Routing: Transient / ISP path catches only what Sustain left unattenuated
        const float residualReqDb = std::max (0.0f, rampedTotalReqDb - sustainGrDb);

        const float transRelSec = std::max (0.002f, transientReleaseMs * 0.001f);
        const float transRelCoeff = std::exp (-1.0f / (static_cast<float> (fs) * transRelSec));

        if (residualReqDb >= transientGrDb)
        {
            transientGrDb = residualReqDb;
            holdCounter = minHoldSamples; // Reset minimum hold timer on new peak
        }
        else if (holdCounter > 0)
        {
            --holdCounter; // Hold flat briefly to prevent intermodulation sideband grit
        }
        else
        {
            transientGrDb = residualReqDb + transRelCoeff * (transientGrDb - residualReqDb);
        }

        // 5. Sum both paths in dB and convert to linear gain
        const float totalGrDb = sustainGrDb + transientGrDb;
        lastTotalGrDb = totalGrDb;

        return std::pow (10.0f, -totalGrDb / 20.0f);
    }

private:
    double fs = 44100.0;
    int lookaheadSamples = 88;
    int minHoldSamples = 33;
    int ringWriteIdx = 0;
    int holdCounter = 0;

    std::vector<float> overshootRing;
    std::vector<float> alphaRing;
    std::vector<float> attackWeights;

    float sustainGrDb = 0.0f;
    float transientGrDb = 0.0f;
    float lastTotalGrDb = 0.0f;
};

} // namespace lineage
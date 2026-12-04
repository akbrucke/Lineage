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
        const int flatTopSamples = std::max (3, static_cast<int> (std::round (0.0001 * fs)));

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

        // Program-dependent release integrator (~65 ms attack / ~180 ms decay)
        stressAttackCoeff = static_cast<float> (std::exp (-1.0 / (fs * 0.065)));
        stressDecayCoeff  = static_cast<float> (std::exp (-1.0 / (fs * 0.180)));

        reset();
    }

    void reset()
    {
        std::fill (overshootRing.begin(), overshootRing.end(), 0.0f);
        std::fill (alphaRing.begin(), alphaRing.end(), 0.0f);
        ringWriteIdx = 0;

        sustainGrDb = 0.0f;
        transientGrDb = 0.0f;
        sustainStress = 0.0f;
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

    float getLastSustainGrDb() const noexcept   { return sustainGrDb; }
    float getLastTransientGrDb() const noexcept { return transientGrDb; }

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

            // Power-curved sustain share keeps moderate crests in the fast transient path
            // so lowering the ceiling by 0.9-1.0 dB doesn't pin down the slow sustain floor.
            const float sustainWeight = std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - a), 1.4f);
            const float sustainShare  = weightedOv * sustainWeight;
            rampedSustainReqDb = std::max (rampedSustainReqDb, sustainShare);

            if (++readIdx >= ringSize)
                readIdx = 0;
        }

        // Advance ring write pointer
        if (++ringWriteIdx >= ringSize)
            ringWriteIdx = 0;

        // 3. Program-dependent adaptive release on Sustain / Program envelope:
        //    Fast recovery (0.40x) on brief ceiling touches; slower (up to 1.45x) under continuous overload.
        const float activeDemand = juce::jlimit (0.0f, 1.0f, rampedSustainReqDb / 3.0f);
        if (activeDemand > sustainStress)
            sustainStress = activeDemand + stressAttackCoeff * (sustainStress - activeDemand);
        else
            sustainStress = activeDemand + stressDecayCoeff * (sustainStress - activeDemand);

        const float adaptiveScale = 0.40f + 1.05f * sustainStress;
        const float effectiveProgRelMs = programReleaseMs * adaptiveScale;
        const float progRelSec = std::max (0.008f, effectiveProgRelMs * 0.001f);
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
    float sustainStress = 0.0f;
    float stressAttackCoeff = 0.999f;
    float stressDecayCoeff = 0.9995f;
    float lastTotalGrDb = 0.0f;
};

} // namespace lineage
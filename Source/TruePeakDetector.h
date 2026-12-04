#pragma once
#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>

namespace lineage
{

class TruePeakDetector
{
public:
    TruePeakDetector() = default;

    void prepare (double sampleRate)
    {
        if (sampleRate <= 50000.0)
            osFactor = 8;
        else if (sampleRate <= 100000.0)
            osFactor = 4;
        else
            osFactor = 2;

        tapsPerPhase = 16;
        buildPolyphaseFilter (osFactor);
        reset();
    }

    void reset()
    {
        std::fill (historyL.begin(), historyL.end(), 0.0f);
        std::fill (historyR.begin(), historyR.end(), 0.0f);
        writeIndex = 0;

        prevOsSample = 0.0f;
        currOsSample = 0.0f;
    }

    int getLatencySamples() const noexcept
    {
        return (tapsPerPhase / 2) - 1;
    }

    // Processes one stereo base-rate sample pair and returns the continuous-time linked peak
    float processSample (float inL, float inR) noexcept
    {
        // Push exact audio waveform into circular history (no sidechain HPF/DC shift!)
        historyL[writeIndex] = inL;
        historyR[writeIndex] = inR;

        float maxContinuousPeak = 0.0f;

        for (int phase = 0; phase < osFactor; ++phase)
        {
            float sumL = 0.0f;
            float sumR = 0.0f;

            const auto& coeffs = polyphaseCoeffs[phase];
            int idx = writeIndex;

            for (int tap = 0; tap < tapsPerPhase; ++tap)
            {
                const float c = coeffs[tap];
                sumL += historyL[idx] * c;
                sumR += historyR[idx] * c;

                if (--idx < 0)
                    idx = tapsPerPhase - 1;
            }

            const float nextOsSample = std::max (std::abs (sumL), std::abs (sumR));

            if (currOsSample > prevOsSample && currOsSample >= nextOsSample)
            {
                const float denom = prevOsSample - 2.0f * currOsSample + nextOsSample;
                float vertex = currOsSample;

                if (std::abs (denom) > 1.0e-12f)
                {
                    const float delta = 0.5f * (prevOsSample - nextOsSample) / denom;
                    const float clampedDelta = juce::jlimit (-0.5f, 0.5f, delta);
                    vertex = currOsSample - 0.25f * (prevOsSample - nextOsSample) * clampedDelta;
                }

                maxContinuousPeak = std::max (maxContinuousPeak, vertex);
            }
            else
            {
                maxContinuousPeak = std::max (maxContinuousPeak, currOsSample);
            }

            prevOsSample = currOsSample;
            currOsSample = nextOsSample;
        }

        if (++writeIndex >= tapsPerPhase)
            writeIndex = 0;

        return maxContinuousPeak;
    }

private:
    static double besselI0 (double x) noexcept
    {
        double sum = 1.0;
        double term = 1.0;
        const double halfX = 0.5 * x;

        for (int k = 1; k < 25; ++k)
        {
            const double t = halfX / static_cast<double> (k);
            term *= t * t;
            sum += term;
            if (term < 1.0e-15 * sum)
                break;
        }
        return sum;
    }

    void buildPolyphaseFilter (int factor)
    {
        polyphaseCoeffs.assign (factor, std::vector<float> (tapsPerPhase, 0.0f));
        historyL.assign (tapsPerPhase, 0.0f);
        historyR.assign (tapsPerPhase, 0.0f);

        // Exact Nyquist sinc (fc = 0.5) windowed with Kaiser beta = 9.5
        // Guarantees exact sample reconstruction at mu = 0 and true-peak accuracy across sub-samples
        const double fc = 0.5;
        const double beta = 9.5;
        const double invI0Beta = 1.0 / besselI0 (beta);
        const int centerTap = (tapsPerPhase / 2) - 1; // 7
        const double halfSpan = 0.5 * static_cast<double> (tapsPerPhase); // 8.0

        for (int phase = 0; phase < factor; ++phase)
        {
            const double mu = static_cast<double> (phase) / static_cast<double> (factor);
            double phaseSum = 0.0;
            std::vector<double> temp (tapsPerPhase, 0.0);

            for (int tap = 0; tap < tapsPerPhase; ++tap)
            {
                const double d = static_cast<double> (tap - centerTap) - mu;

                const double sincVal = (std::abs (d) < 1.0e-9)
                    ? (2.0 * fc)
                    : (std::sin (2.0 * juce::MathConstants<double>::pi * fc * d) / (juce::MathConstants<double>::pi * d));

                const double ratio = d / halfSpan;
                const double arg = std::max (0.0, 1.0 - ratio * ratio);
                const double window = besselI0 (beta * std::sqrt (arg)) * invI0Beta;

                temp[tap] = sincVal * window;
                phaseSum += temp[tap];
            }

            const double norm = (phaseSum > 0.0) ? (1.0 / phaseSum) : 1.0;
            for (int tap = 0; tap < tapsPerPhase; ++tap)
                polyphaseCoeffs[phase][tap] = static_cast<float> (temp[tap] * norm);
        }
    }

    int osFactor = 8;
    int tapsPerPhase = 16;
    int writeIndex = 0;

    std::vector<std::vector<float>> polyphaseCoeffs;
    std::vector<float> historyL;
    std::vector<float> historyR;

    float prevOsSample = 0.0f;
    float currOsSample = 0.0f;
};

} // namespace lineage
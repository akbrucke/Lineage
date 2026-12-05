#pragma once
#include <JuceHeader.h>
#include <cmath>
#include <algorithm>

namespace lineage
{

class TransientAnalyzer
{
public:
    TransientAnalyzer() = default;

    void prepare (double sampleRate)
    {
        fs = sampleRate;

        juce::dsp::ProcessSpec spec { sampleRate, 1, 1 };

        lowPass250.prepare (spec);
        lowPass250.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        lowPass250.setCutoffFrequency (250.0f);

        highPass250.prepare (spec);
        highPass250.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        highPass250.setCutoffFrequency (250.0f);

        lowPass4k.prepare (spec);
        lowPass4k.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        lowPass4k.setCutoffFrequency (4000.0f);

        highPass4k.prepare (spec);
        highPass4k.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        highPass4k.setCutoffFrequency (4000.0f);

        // Band-tuned envelope time constants (in seconds)
        // Low band: tuned for kick/bass attack (~8 ms) vs body (~120 ms)
        lowBand.setTimeConstants (fs, 0.008, 0.035, 0.045, 0.160);

        // Mid band: tuned for snare crack / vocal consonants (~1.5 ms) vs sustain (~90 ms)
        midBand.setTimeConstants (fs, 0.0015, 0.020, 0.025, 0.110);

        // High band: tuned for hi-hats / transient spikes (~0.25 ms) vs wash (~60 ms)
        highBand.setTimeConstants (fs, 0.00025, 0.012, 0.015, 0.080);

        reset();
    }

    void reset()
    {
        lowPass250.reset();
        highPass250.reset();
        lowPass4k.reset();
        highPass4k.reset();

        lowBand.reset();
        midBand.reset();
        highBand.reset();
    }

    // Returns transient confidence alpha in [0.0, 1.0]
    // sensitivity in [0.0, 1.0] scales the dB slope threshold
    float processSample (float inL, float inR, float sensitivity) noexcept
    {
        // Sum to mono energy for sidechain structural analysis
        const float mono = 0.5f * (std::abs (inL) + std::abs (inR));
        
        const float low     = lowPass250.processSample (0, mono);
        const float midHigh = highPass250.processSample (0, mono);
        const float mid     = lowPass4k.processSample (0, midHigh);
        const float high    = highPass4k.processSample (0, midHigh);

        const float confLow  = lowBand.process (std::abs (low));
        const float confMid  = midBand.process (std::abs (mid));
        const float confHigh = highBand.process (std::abs (high));

        // Weighted combination favoring Mid/High articulation while respecting punchy Low transients
        const float rawConfidence = std::max ({ confLow * 0.85f, confMid, confHigh });

        // Scale by user sensitivity (0% = purely sustain/program mode, 100% = full transient split)
        return juce::jlimit (0.0f, 1.0f, rawConfidence * sensitivity);
    }

private:
    struct BandEnvelope
    {
        float fastAtt = 0.0f, fastRel = 0.0f;
        float slowAtt = 0.0f, slowRel = 0.0f;
        float fastDb = -120.0f;
        float slowDb = -120.0f;

        static float calcCoeff (double sampleRate, double timeSec) noexcept
        {
            if (timeSec <= 0.0)
                return 0.0f;
            return static_cast<float> (std::exp (-1.0 / (sampleRate * timeSec)));
        }

        void setTimeConstants (double sampleRate, double fAtt, double fRel, double sAtt, double sRel) noexcept
        {
            fastAtt = calcCoeff (sampleRate, fAtt);
            fastRel = calcCoeff (sampleRate, fRel);
            slowAtt = calcCoeff (sampleRate, sAtt);
            slowRel = calcCoeff (sampleRate, sRel);
        }

        void reset() noexcept
        {
            fastDb = -120.0f;
            slowDb = -120.0f;
        }

        float process (float absSample) noexcept
        {
            // Log-domain conversion with -120 dB floor
            const float instDb = 20.0f * std::log10 (std::max (absSample, 1.0e-6f));

            // Fast envelope
            const float fCoeff = (instDb > fastDb) ? fastAtt : fastRel;
            fastDb = instDb + fCoeff * (fastDb - instDb);

            // Slow structural envelope
            const float sCoeff = (instDb > slowDb) ? slowAtt : slowRel;
            slowDb = instDb + sCoeff * (slowDb - instDb);

            // Level-invariant transient excess in dB
            const float deltaDb = std::max (0.0f, fastDb - slowDb);

            // Smooth S-curve mapping: ~1.5 dB jump begins engaging, >= 6.0 dB reaches full confidence
            const float normalized = juce::jlimit (0.0f, 1.0f, (deltaDb - 1.0f) / 5.5f);
            return normalized * normalized * (3.0f - 2.0f * normalized);
        }
    };

    double fs = 44100.0;

    juce::dsp::LinkwitzRileyFilter<float> lowPass250;
    juce::dsp::LinkwitzRileyFilter<float> highPass250;
    juce::dsp::LinkwitzRileyFilter<float> lowPass4k;
    juce::dsp::LinkwitzRileyFilter<float> highPass4k;

    BandEnvelope lowBand;
    BandEnvelope midBand;
    BandEnvelope highBand;
};

} // namespace lineage
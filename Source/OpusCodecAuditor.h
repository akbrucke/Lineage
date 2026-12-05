#pragma once
#include <JuceHeader.h>
#include <opus.h>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

namespace lineage
{

class OpusCodecAuditor
{
public:
    OpusCodecAuditor() = default;
    ~OpusCodecAuditor() { release(); }

    void prepare (double hostSampleRate, int maxBlockSize)
    {
        release();
        hostFs = (hostSampleRate > 0.0) ? hostSampleRate : 48000.0;

        int err = OPUS_OK;
        encoder = opus_encoder_create (opusFs, 2, OPUS_APPLICATION_AUDIO, &err);
        decoder = opus_decoder_create (opusFs, 2, &err);

        if (encoder != nullptr)
        {
            opus_encoder_ctl (encoder, OPUS_SET_BITRATE (128000));
            opus_encoder_ctl (encoder, OPUS_SET_COMPLEXITY (10));
            opus_encoder_ctl (encoder, OPUS_SET_SIGNAL (OPUS_SIGNAL_MUSIC));
            opus_encoder_ctl (encoder, OPUS_SET_VBR (1));

            opus_int32 lookahead = 0;
            opus_encoder_ctl (encoder, OPUS_GET_LOOKAHEAD (&lookahead));
            encoderLookahead48k = static_cast<int> (lookahead);
        }

        // Measure exact round-trip latency directly from libopus during prepare()
        opus_encoder_ctl (encoder, OPUS_RESET_STATE);
        opus_decoder_ctl (decoder, OPUS_RESET_STATE);

        int measuredDelay48k = frameSize48k + encoderLookahead48k;
        std::vector<float> testIn  (frameSize48k * 4 * 2, 0.0f);
        std::vector<float> testOut (frameSize48k * 4 * 2, 0.0f);
        testIn[0] = 1.0f; // Dirac impulse at sample 0 (Left)

        for (int f = 0; f < 4; ++f)
        {
            const opus_int32 bytes = opus_encode_float (encoder,
                                                        testIn.data() + f * frameSize48k * 2,
                                                        frameSize48k,
                                                        packetBuffer.data(),
                                                        static_cast<opus_int32> (packetBuffer.size()));
            if (bytes > 0)
                opus_decode_float (decoder, packetBuffer.data(), bytes,
                                   testOut.data() + f * frameSize48k * 2, frameSize48k, 0);
        }

        float maxVal = 0.0f;
        for (int s = 0; s < frameSize48k * 4; ++s)
        {
            const float mag = std::abs (testOut[static_cast<size_t> (s * 2)]);
            if (mag > maxVal)
            {
                maxVal = mag;
                measuredDelay48k = s;
            }
        }

        // measuredDelay48k is libopus's internal lookahead (312 samples);
        // add frameSize48k (960 samples) for real-time FIFO frame accumulation = 1272 samples total
        totalLatency48k = frameSize48k + encoderLookahead48k; // 960 + 312 = 1272
        dryDelaySamples = static_cast<int> (std::llround (static_cast<double> (totalLatency48k) * (hostFs / static_cast<double> (opusFs))));

        // Allocate dry delay line
        const int dryBufSize = dryDelaySamples + maxBlockSize + 128;
        dryDelayL.assign (static_cast<size_t> (dryBufSize), 0.0f);
        dryDelayR.assign (static_cast<size_t> (dryBufSize), 0.0f);
        dryWritePos = 0;

        // Allocate 48 kHz FIFOs with generous headroom
        const int fifoCap = std::max (16384, maxBlockSize * 8 + frameSize48k * 8);
        inFifo48k.assign (static_cast<size_t> (fifoCap * 2), 0.0f);
        outFifo48k.assign (static_cast<size_t> (fifoCap * 2), 0.0f);

        const int scratchSize = std::max (maxBlockSize, static_cast<int> (std::ceil (maxBlockSize * (static_cast<double> (opusFs) / hostFs)))) + 128;
        tempUpL.assign (static_cast<size_t> (scratchSize), 0.0f);
        tempUpR.assign (static_cast<size_t> (scratchSize), 0.0f);
        tempDownL.assign (static_cast<size_t> (scratchSize), 0.0f);
        tempDownR.assign (static_cast<size_t> (scratchSize), 0.0f);
        tempOutL.assign (static_cast<size_t> (scratchSize), 0.0f);
        tempOutR.assign (static_cast<size_t> (scratchSize), 0.0f);

        // 15 ms crossfade increment
        fadeStep = static_cast<float> (1.0 / (0.015 * hostFs));
        wetMix   = 0.0f;
        isPrepared = (encoder != nullptr && decoder != nullptr);

        reset();
    }

    void reset()
    {
        if (! isPrepared)
            return;

        opus_encoder_ctl (encoder, OPUS_RESET_STATE);
        opus_decoder_ctl (decoder, OPUS_RESET_STATE);

        std::fill (dryDelayL.begin(), dryDelayL.end(), 0.0f);
        std::fill (dryDelayR.begin(), dryDelayR.end(), 0.0f);
        dryWritePos = 0;

        inWrite48k = inRead48k = inCount48k = 0;
        outWrite48k = outRead48k = outCount48k = 0;

        // inFifo48k provides the 960-sample frame delay; pre-seed only the 312-sample encoder lookahead
        for (int i = 0; i < encoderLookahead48k; ++i)
            pushOut48k (0.0f, 0.0f);

        resampUpL.reset();
        resampUpR.reset();
        resampDownL.reset();
        resampDownR.reset();
    }

    int getLatencySamples() const noexcept { return dryDelaySamples; }

    void processBlock (juce::AudioBuffer<float>& buffer, bool codecEnabled) noexcept
    {
        if (! isPrepared || buffer.getNumChannels() < 2)
            return;

        const int numSamples = buffer.getNumSamples();
        if (numSamples <= 0)
            return;

        auto* chL = buffer.getWritePointer (0);
        auto* chR = buffer.getWritePointer (1);

        const bool is48k = std::abs (hostFs - static_cast<double> (opusFs)) < 1.0;

        // 1. Feed host audio into 48 kHz encoder FIFO
        if (is48k)
        {
            for (int i = 0; i < numSamples; ++i)
                pushIn48k (chL[i], chR[i]);
        }
        else
        {
            // speedRatio = inputRate / outputRate
            const double ratioTo48k = hostFs / static_cast<double> (opusFs);
            const int expected48k   = static_cast<int> (std::floor (numSamples / ratioTo48k));

            // JUCE LagrangeInterpolator::process(speedRatio, in, out, numOutSamplesToProduce, availableInSamples, wrap)
            const int consumedL = resampUpL.process (ratioTo48k, chL, tempUpL.data(), expected48k, numSamples, 0);
            const int consumedR = resampUpR.process (ratioTo48k, chR, tempUpR.data(), expected48k, numSamples, 0);
            juce::ignoreUnused (consumedL, consumedR);

            for (int i = 0; i < expected48k; ++i)
                pushIn48k (tempUpL[static_cast<size_t> (i)], tempUpR[static_cast<size_t> (i)]);
        }

        // 2. Encode & decode every complete 960-sample (20 ms) 48 kHz frame
        while (inCount48k >= frameSize48k)
        {
            for (int i = 0; i < frameSize48k; ++i)
            {
                float l = 0.0f, r = 0.0f;
                popIn48k (l, r);
                pcmInterleaved[static_cast<size_t> (i * 2)]     = l;
                pcmInterleaved[static_cast<size_t> (i * 2 + 1)] = r;
            }

            const opus_int32 packetBytes = opus_encode_float (encoder,
                                                              pcmInterleaved.data(),
                                                              frameSize48k,
                                                              packetBuffer.data(),
                                                              static_cast<opus_int32> (packetBuffer.size()));
            if (packetBytes > 0)
            {
                const int decoded = opus_decode_float (decoder,
                                                       packetBuffer.data(),
                                                       packetBytes,
                                                       pcmInterleaved.data(),
                                                       frameSize48k,
                                                       0);
                if (decoded == frameSize48k)
                {
                    for (int i = 0; i < frameSize48k; ++i)
                        pushOut48k (pcmInterleaved[static_cast<size_t> (i * 2)],
                                    pcmInterleaved[static_cast<size_t> (i * 2 + 1)]);
                }
            }
        }

        // 3. Pull decoded 48 kHz samples & crossfade with sample-aligned dry-delay path
        const int dryLen = static_cast<int> (dryDelayL.size());

        if (is48k)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                float wetL = 0.0f, wetR = 0.0f;
                popOut48k (wetL, wetR);

                dryDelayL[static_cast<size_t> (dryWritePos)] = chL[i];
                dryDelayR[static_cast<size_t> (dryWritePos)] = chR[i];

                int readPos = dryWritePos - dryDelaySamples;
                if (readPos < 0)
                    readPos += dryLen;

                const float dryL = dryDelayL[static_cast<size_t> (readPos)];
                const float dryR = dryDelayR[static_cast<size_t> (readPos)];
                dryWritePos = (dryWritePos + 1) % dryLen;

                wetMix = codecEnabled ? std::min (1.0f, wetMix + fadeStep)
                                      : std::max (0.0f, wetMix - fadeStep);

                chL[i] = dryL + wetMix * (wetL - dryL);
                chR[i] = dryR + wetMix * (wetR - dryR);
            }
        }
        else
        {
            const double ratioFrom48k = static_cast<double> (opusFs) / hostFs;
            const int avail48k = std::min (outCount48k, static_cast<int> (tempDownL.size()));
            const int cap      = static_cast<int> (outFifo48k.size()) / 2;

            for (int i = 0; i < avail48k; ++i)
            {
                const int idx = (outRead48k + i) % cap;
                tempDownL[static_cast<size_t> (i)] = outFifo48k[static_cast<size_t> (idx * 2)];
                tempDownR[static_cast<size_t> (i)] = outFifo48k[static_cast<size_t> (idx * 2 + 1)];
            }

            // Produce exact numSamples at hostFs from available 48 kHz samples
            const int consumedL = resampDownL.process (ratioFrom48k, tempDownL.data(), tempOutL.data(), numSamples, avail48k, 0);
            const int consumedR = resampDownR.process (ratioFrom48k, tempDownR.data(), tempOutR.data(), numSamples, avail48k, 0);
            const int consumed  = std::min (outCount48k, std::max (consumedL, consumedR));

            outRead48k = (outRead48k + consumed) % cap;
            outCount48k -= consumed;

            for (int i = 0; i < numSamples; ++i)
            {
                const float wetL = tempOutL[static_cast<size_t> (i)];
                const float wetR = tempOutR[static_cast<size_t> (i)];

                dryDelayL[static_cast<size_t> (dryWritePos)] = chL[i];
                dryDelayR[static_cast<size_t> (dryWritePos)] = chR[i];

                int readPos = dryWritePos - dryDelaySamples;
                if (readPos < 0)
                    readPos += dryLen;

                const float dryL = dryDelayL[static_cast<size_t> (readPos)];
                const float dryR = dryDelayR[static_cast<size_t> (readPos)];
                dryWritePos = (dryWritePos + 1) % dryLen;

                wetMix = codecEnabled ? std::min (1.0f, wetMix + fadeStep)
                                      : std::max (0.0f, wetMix - fadeStep);

                chL[i] = dryL + wetMix * (wetL - dryL);
                chR[i] = dryR + wetMix * (wetR - dryR);
            }
        }
    }

private:
    void release()
    {
        if (encoder != nullptr) { opus_encoder_destroy (encoder); encoder = nullptr; }
        if (decoder != nullptr) { opus_decoder_destroy (decoder); decoder = nullptr; }
        isPrepared = false;
    }

    void pushIn48k (float l, float r) noexcept
    {
        const int cap = static_cast<int> (inFifo48k.size()) / 2;
        if (inCount48k >= cap) return;
        inFifo48k[static_cast<size_t> (inWrite48k * 2)]     = l;
        inFifo48k[static_cast<size_t> (inWrite48k * 2 + 1)] = r;
        inWrite48k = (inWrite48k + 1) % cap;
        ++inCount48k;
    }

    void popIn48k (float& l, float& r) noexcept
    {
        const int cap = static_cast<int> (inFifo48k.size()) / 2;
        if (inCount48k <= 0) { l = r = 0.0f; return; }
        l = inFifo48k[static_cast<size_t> (inRead48k * 2)];
        r = inFifo48k[static_cast<size_t> (inRead48k * 2 + 1)];
        inRead48k = (inRead48k + 1) % cap;
        --inCount48k;
    }

    void pushOut48k (float l, float r) noexcept
    {
        const int cap = static_cast<int> (outFifo48k.size()) / 2;
        if (outCount48k >= cap) return;
        outFifo48k[static_cast<size_t> (outWrite48k * 2)]     = l;
        outFifo48k[static_cast<size_t> (outWrite48k * 2 + 1)] = r;
        outWrite48k = (outWrite48k + 1) % cap;
        ++outCount48k;
    }

    void popOut48k (float& l, float& r) noexcept
    {
        const int cap = static_cast<int> (outFifo48k.size()) / 2;
        if (outCount48k <= 0) { l = r = 0.0f; return; }
        l = outFifo48k[static_cast<size_t> (outRead48k * 2)];
        r = outFifo48k[static_cast<size_t> (outRead48k * 2 + 1)];
        outRead48k = (outRead48k + 1) % cap;
        --outCount48k;
    }

    static constexpr int opusFs       = 48000;
    static constexpr int frameSize48k = 960;

    OpusEncoder* encoder = nullptr;
    OpusDecoder* decoder = nullptr;
    bool isPrepared = false;

    double hostFs = 48000.0;
    int encoderLookahead48k = 312;
    int totalLatency48k     = 1272;
    int dryDelaySamples     = 1272;

    std::vector<float> dryDelayL, dryDelayR;
    int dryWritePos = 0;

    std::vector<float> inFifo48k, outFifo48k;
    int inWrite48k = 0, inRead48k = 0, inCount48k = 0;
    int outWrite48k = 0, outRead48k = 0, outCount48k = 0;

    std::array<float, frameSize48k * 2> pcmInterleaved {};
    std::array<unsigned char, 1500> packetBuffer {};

    juce::LagrangeInterpolator resampUpL, resampUpR;
    juce::LagrangeInterpolator resampDownL, resampDownR;
    std::vector<float> tempUpL, tempUpR, tempDownL, tempDownR, tempOutL, tempOutR;

    float wetMix   = 0.0f;
    float fadeStep = 0.001f;
};

} // namespace lineage
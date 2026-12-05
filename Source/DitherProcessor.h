#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace lineage
{

enum class DitherMode : int
{
    Off = 0,
    Bit24,
    Bit16,
    Bit16Shaped
};

class DitherProcessor
{
public:
    DitherProcessor() = default;

    void reset() noexcept
    {
        err1L = err2L = 0.0;
        err1R = err2R = 0.0;
    }

    void processStereoSample (float& left, float& right, DitherMode mode) noexcept
    {
        if (mode == DitherMode::Off)
            return;

        if (mode == DitherMode::Bit24)
        {
            // 24-bit signed LSB = 1 / 2^23
            constexpr double scale24 = 8388608.0;
            constexpr double inv24   = 1.0 / scale24;

            const double tpdfL = nextTpdf (seedL);
            const double tpdfR = nextTpdf (seedR);

            left  = static_cast<float> (std::round (static_cast<double> (left)  * scale24 + tpdfL) * inv24);
            right = static_cast<float> (std::round (static_cast<double> (right) * scale24 + tpdfR) * inv24);
            return;
        }

        // 16-bit signed LSB = 1 / 2^15
        constexpr double scale16 = 32768.0;
        constexpr double inv16   = 1.0 / scale16;

        const double tpdfL = nextTpdf (seedL);
        const double tpdfR = nextTpdf (seedR);

        if (mode == DitherMode::Bit16)
        {
            left  = static_cast<float> (std::round (static_cast<double> (left)  * scale16 + tpdfL) * inv16);
            right = static_cast<float> (std::round (static_cast<double> (right) * scale16 + tpdfR) * inv16);
            return;
        }

        // 16-Bit 2nd-Order Noise Shaping (shifts quantization noise above 14 kHz)
        constexpr double c1 = 1.50;
        constexpr double c2 = -0.62;

        // Left channel
        {
            const double inScaled = static_cast<double> (left) * scale16;
            const double shaped   = inScaled + (c1 * err1L + c2 * err2L);
            const double quant    = std::round (shaped + tpdfL);
            const double err      = shaped - quant;
            err2L = err1L;
            err1L = std::clamp (err, -2.0, 2.0);
            left  = static_cast<float> (quant * inv16);
        }

        // Right channel
        {
            const double inScaled = static_cast<double> (right) * scale16;
            const double shaped   = inScaled + (c1 * err1R + c2 * err2R);
            const double quant    = std::round (shaped + tpdfR);
            const double err      = shaped - quant;
            err2R = err1R;
            err1R = std::clamp (err, -2.0, 2.0);
            right = static_cast<float> (quant * inv16);
        }
    }

private:
    // Lock-free Xorshift64 uniform [0, 1) -> TPDF [-1.0, +1.0] LSB
    static double nextUniform (uint64_t& state) noexcept
    {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return static_cast<double> (state >> 11) * (1.0 / 9007199254740992.0);
    }

    static double nextTpdf (uint64_t& state) noexcept
    {
        return nextUniform (state) - nextUniform (state);
    }

    uint64_t seedL = 0x9E3779B97F4A7C15ULL;
    uint64_t seedR = 0xBF58476D1CE4E5B9ULL;

    double err1L = 0.0, err2L = 0.0;
    double err1R = 0.0, err2R = 0.0;
};

} // namespace lineage
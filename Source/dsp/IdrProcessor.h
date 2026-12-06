#pragma once

#include "DenormalNanGuard.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace resonanz::dsp
{

enum class QuantizeBits : int
{
    Off = 0,
    Bits24 = 1,
    Bits20 = 2,
    Bits18 = 3,
    Bits16 = 4
};

enum class DitherType : int
{
    None = 0,
    Type1 = 1,
    Type2 = 2
};

enum class ShapingMode : int
{
    None = 0,
    Moderate = 1,
    Normal = 2,
    Ultra = 3
};

/**
 * IDR (Increased Digital Resolution) Mastering Output Conditioner.
 * Implements word-length quantization (24/20/18/16-bit/Off),
 * uncorrelated stereo TPDF/HP-TPDF dithering (Type1 / Type2 / None),
 * and stable psychoacoustic error-feedback noise shaping (None / Moderate / Normal / Ultra).
 */
class IdrProcessor
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
    }

    void reset() noexcept
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            errorHistory[static_cast<size_t>(ch)].fill(0.0);
            prevRand[static_cast<size_t>(ch)] = 0.0;
        }
        // Distinct decorrelated stereo PRNG seeds
        rngState[0] = 0x9E3779B97F4A7C15ULL;
        rngState[1] = 0xD1B54A32D192ED03ULL;
    }

    void setParameters(QuantizeBits bits, DitherType dither, ShapingMode shaping) noexcept
    {
        quantizeBits = bits;
        ditherType = dither;
        shapingMode = shaping;
    }

    float processSample(int channel, float sample) noexcept
    {
        if (quantizeBits == QuantizeBits::Off)
            return sample;

        const int ch = (channel == 0) ? 0 : 1;
        const double lsbScale = getLsbScale(quantizeBits);
        const double invLsbScale = 1.0 / lsbScale;

        // 1. Error-feedback psychoacoustic noise shaping filter
        const double feedback = computeNoiseShapingFeedback(ch);

        // 2. Dither noise generation (in LSB units)
        double ditherLsb = 0.0;
        if (ditherType == DitherType::Type1)
        {
            // Classic uncorrelated TPDF dither: [-1.0, +1.0] LSB triangular distribution
            ditherLsb = (nextUniform(ch) - nextUniform(ch));
        }
        else if (ditherType == DitherType::Type2)
        {
            // High-pass shaped lower-energy TPDF dither (less audible midrange floor)
            const double r = nextUniform(ch);
            ditherLsb = 0.72 * (r - prevRand[static_cast<size_t>(ch)]);
            prevRand[static_cast<size_t>(ch)] = r;
        }

        // 3. Scale into integer bit grid, apply error feedback and dither, then round
        const double scaledInput = static_cast<double>(sample) * lsbScale;
        const double shapedTarget = scaledInput - feedback;
        const double quantized = std::floor(shapedTarget + ditherLsb + 0.5);

        // 4. Update quantization error history with strict stability clamping
        double quantError = quantized - shapedTarget;
        quantError = std::clamp(DenormalNanGuard::sanitizeDouble(quantError), -2.5, 2.5);

        auto& hist = errorHistory[static_cast<size_t>(ch)];
        hist[4] = hist[3];
        hist[3] = hist[2];
        hist[2] = hist[1];
        hist[1] = hist[0];
        hist[0] = quantError;

        return static_cast<float>(quantized * invLsbScale);
    }

private:
    static inline double getLsbScale(QuantizeBits bits) noexcept
    {
        switch (bits)
        {
            case QuantizeBits::Bits24: return 8388608.0; // 2^23
            case QuantizeBits::Bits20: return 524288.0;  // 2^19
            case QuantizeBits::Bits18: return 131072.0;  // 2^17
            case QuantizeBits::Bits16: return 32768.0;   // 2^15
            case QuantizeBits::Off:
            default:                   return 8388608.0;
        }
    }

    double computeNoiseShapingFeedback(int ch) const noexcept
    {
        if (shapingMode == ShapingMode::None)
            return 0.0;

        const auto& e = errorHistory[static_cast<size_t>(ch)];

        // Attenuate aggressive shaping smoothly at high sample rates (>= 88.2 kHz)
        // where Nyquist is already well above audible frequencies.
        const double srScale = (sampleRate > 64000.0) ? 0.55 : 1.0;

        switch (shapingMode)
        {
            case ShapingMode::Moderate:
                // 2nd-order gentle high-frequency tilt
                return srScale * (0.95 * e[0] - 0.25 * e[1]);

            case ShapingMode::Normal:
                // 3rd-order psychoacoustic curve (Fletcher-Munson dipped midrange)
                return srScale * (1.52 * e[0] - 0.92 * e[1] + 0.22 * e[2]);

            case ShapingMode::Ultra:
                // 5th-order high-order ultrasonic shaping (guaranteed stable roots inside unit circle)
                return srScale * (1.92 * e[0] - 1.56 * e[1] + 0.78 * e[2] - 0.24 * e[3] + 0.04 * e[4]);

            case ShapingMode::None:
            default:
                return 0.0;
        }
    }

    // Fast, deterministic xorshift64* PRNG returning [0.0, 1.0)
    double nextUniform(int ch) noexcept
    {
        uint64_t& s = rngState[static_cast<size_t>(ch)];
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        const uint64_t val = s * 0x2545F4914F6CDD1DULL;
        return static_cast<double>(val >> 11) * (1.0 / 9007199254740992.0);
    }

    double sampleRate = 48000.0;
    QuantizeBits quantizeBits = QuantizeBits::Bits24;
    DitherType ditherType = DitherType::Type1;
    ShapingMode shapingMode = ShapingMode::Normal;

    std::array<std::array<double, 5>, 2> errorHistory {};
    std::array<double, 2> prevRand { 0.0, 0.0 };
    std::array<uint64_t, 2> rngState { 0x9E3779B97F4A7C15ULL, 0xD1B54A32D192ED03ULL };
};

} // namespace resonanz::dsp

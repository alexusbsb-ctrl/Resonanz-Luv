#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    #include <immintrin.h>
    #include <xmmintrin.h>
    #include <pmmintrin.h>
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__SSE__) || defined(__x86_64__))
    #include <xmmintrin.h>
    #include <pmmintrin.h>
#endif

namespace resonanz::dsp
{

/**
 * Hardware-level FTZ (Flush-To-Zero) and DAZ (Denormals-Are-Zero) RAII guard
 * for x86/x64 CPUs, complementing explicit per-sample output sanitization.
 */
class ScopedDenormalProtection
{
public:
    ScopedDenormalProtection() noexcept
    {
       #if (defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))) || \
           ((defined(__GNUC__) || defined(__clang__)) && (defined(__SSE__) || defined(__x86_64__)))
        previousMxcsr = _mm_getcsr();
        // Bit 15: FTZ (Flush-To-Zero), Bit 6: DAZ (Denormals-Are-Zero)
        _mm_setcsr(previousMxcsr | 0x8040u);
       #endif
    }

    ~ScopedDenormalProtection() noexcept
    {
       #if (defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))) || \
           ((defined(__GNUC__) || defined(__clang__)) && (defined(__SSE__) || defined(__x86_64__)))
        _mm_setcsr(previousMxcsr);
       #endif
    }

    ScopedDenormalProtection(const ScopedDenormalProtection&) = delete;
    ScopedDenormalProtection& operator=(const ScopedDenormalProtection&) = delete;

private:
    unsigned int previousMxcsr = 0;
};

/**
 * Explicit denormal / NaN / Inf sanitizer utilities.
 * Always executed on processBlock input and output so no invalid float can
 * propagate to the DAW mixer or audio hardware.
 */
struct DenormalNanGuard
{
    static constexpr float kDenormalThreshold = 1.0e-15f;
    static constexpr float kAbsoluteSafetyRail = 1.0f; // 0.0 dBFS absolute hard guard

    static inline bool isSubnormalOrTiny(float x) noexcept
    {
        return std::fabs(x) < kDenormalThreshold;
    }

    static inline float sanitizeSample(float x, float maxAbsRail = kAbsoluteSafetyRail) noexcept
    {
        if (!std::isfinite(x))
            return 0.0f;

        if (std::fabs(x) < kDenormalThreshold)
            return 0.0f;

        return std::clamp(x, -maxAbsRail, maxAbsRail);
    }

    static inline double sanitizeDouble(double x) noexcept
    {
        if (!std::isfinite(x))
            return 0.0;

        if (std::fabs(x) < 1.0e-24)
            return 0.0;

        return x;
    }

    static inline float sanitizeInputSample(float x) noexcept
    {
        if (!std::isfinite(x))
            return 0.0f;

        if (std::fabs(x) < kDenormalThreshold)
            return 0.0f;

        // Guard internal DSP against pathological +120 dB impulses
        return std::clamp(x, -1.0e6f, 1.0e6f);
    }

    /**
     * Final safety pass run at the very end of processBlock().
     * Guarantees zero NaN, zero Inf, zero denormal samples, and hard rail compliance.
     */
    static inline void sanitizeOutputBuffer(float* const* channels,
                                            int numChannels,
                                            int numSamples,
                                            float maxAbsRail = kAbsoluteSafetyRail) noexcept
    {
        const float safeRail = std::isfinite(maxAbsRail)
                                   ? std::clamp(maxAbsRail, 0.001f, kAbsoluteSafetyRail)
                                   : kAbsoluteSafetyRail;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = channels[ch];
            if (data == nullptr)
                continue;

            for (int i = 0; i < numSamples; ++i)
                data[i] = sanitizeSample(data[i], safeRail);
        }
    }
};

} // namespace resonanz::dsp

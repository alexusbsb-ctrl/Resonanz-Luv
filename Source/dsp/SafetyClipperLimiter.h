#pragma once

#include "DenormalNanGuard.h"
#include <algorithm>
#include <cmath>

namespace resonanz::dsp
{

/**
 * Dedicated Output Safety Limiter / Soft-to-Hard Brickwall Clipper.
 *
 * Sits immediately after the IDR stage and right before DenormalNanGuard at the
 * output of processBlock(). Catches any residual inter-sample overshoot,
 * noise-shaping peak, or sudden parameter jump with:
 * 1. Ultra-fast zero-latency protective gain clamp.
 * 2. Smooth asymptotic soft-clip knee in the top 0.08 dB before ceiling.
 * 3. Absolute brickwall safety rail (never exceeds selected ceiling or 0.0 dBFS).
 */
class SafetyClipperLimiter
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        // Very fast protective recovery (12 ms) so normal program material stays untouched
        recoveryCoeff = std::exp(-1.0 / (0.012 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        safetyGain = 1.0f;
    }

    void setCeilingLinear(float ceilingLin) noexcept
    {
        // Absolute hard safety ceiling cannot exceed 0.9999f (-0.00087 dBFS)
        ceilingLinear = std::clamp(ceilingLin, 0.001f, 0.9999f);
        // Soft hyperbolic knee engages cleanly 0.9% (~0.08 dB) below ceiling
        kneeThreshold = ceilingLinear * 0.991f;
    }

    void processStereoSample(float& left, float& right) noexcept
    {
        // Guard against invalid floats before protection math
        if (!std::isfinite(left))  left = 0.0f;
        if (!std::isfinite(right)) right = 0.0f;

        const float peak = std::max(std::fabs(left), std::fabs(right));

        // 1. Instantaneous safety limiter catches sudden jumps > 1.05x ceiling
        const float triggerLevel = ceilingLinear * 1.02f;
        float desiredGain = 1.0f;
        if (peak > triggerLevel)
            desiredGain = triggerLevel / peak;

        if (desiredGain < safetyGain)
            safetyGain = desiredGain;
        else
            safetyGain = desiredGain + (safetyGain - desiredGain) * static_cast<float>(recoveryCoeff);

        if (std::fabs(safetyGain - 1.0f) < 1.0e-7f)
            safetyGain = 1.0f;

        left *= safetyGain;
        right *= safetyGain;

        // 2. Smooth asymptotic soft clipper in the upper 0.08 dB safety band + hard rail
        left = softClipToCeiling(left);
        right = softClipToCeiling(right);
    }

    float getCeilingLinear() const noexcept { return ceilingLinear; }

private:
    inline float softClipToCeiling(float x) const noexcept
    {
        const float ax = std::fabs(x);
        if (ax <= kneeThreshold)
            return x;

        const float headroom = std::max(1.0e-6f, ceilingLinear - kneeThreshold);
        const float excess = (ax - kneeThreshold) / headroom;
        const float shaped = kneeThreshold + headroom * std::tanh(excess);
        const float clamped = std::min(shaped, ceilingLinear);
        return (x >= 0.0f) ? clamped : -clamped;
    }

    double sampleRate = 48000.0;
    double recoveryCoeff = 0.998;
    float safetyGain = 1.0f;
    float ceilingLinear = 0.97723722f;
    float kneeThreshold = 0.968442f;
};

} // namespace resonanz::dsp

#pragma once

#include "AutoReleaseModel.h"
#include "DenormalNanGuard.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace resonanz::dsp
{

/**
 * Resonanz LUV Physical Modeling Loudness Limiter Core.
 *
 * Physical Architecture:
 * 1. 4x Catmull-Rom cubic true-peak sidechain estimator detects inter-sample peaks (ISP).
 * 2. 1.5 ms lookahead acoustic propagation line (reported for DAW PDC).
 * 3. Sliding-window peak anticipation + damped spring-inertia actuator smooths gain
 *    reduction across the lookahead window without transient clicks.
 * 4. Magnetic flux micro-saturation model (soft Langevin-inspired hysteresis curvature)
 *    adds subtle, transparent analog loudness density proportional to attenuation depth.
 * 5. Automatic loudness makeup maps Threshold -> Out Ceiling (L-series loudness law).
 */
class PhysicalModelingLimiter
{
public:
    static constexpr double kLookaheadMs = 1.5;

    void prepare(double newSampleRate, int numChannels)
    {
        sampleRate = std::max(8000.0, newSampleRate);
        channels = std::clamp(numChannels, 1, 2);

        lookaheadSamples = std::max(16, static_cast<int>(std::round(sampleRate * (kLookaheadMs * 0.001))));
        delayBufferSize = lookaheadSamples + 8;

        for (auto& buf : delayLines)
            buf.assign(static_cast<size_t>(delayBufferSize), 0.0f);

        peakRing.assign(static_cast<size_t>(lookaheadSamples), 0.0f);
        gainRampWindow.assign(static_cast<size_t>(lookaheadSamples), 1.0f);

        arcModel.prepare(sampleRate);

        // Spring-mass-damper actuator coefficients for smooth physical gain transitions
        const double smoothTau = std::max(4.0, static_cast<double>(lookaheadSamples) * 0.42);
        actuatorCoeff = std::exp(-1.0 / smoothTau);

        // Magnetic hysteresis memory filter (~35 Hz low-frequency flux bias tracking)
        fluxCoeff = std::exp(-2.0 * 3.14159265358979323846 * 35.0 / sampleRate);

        reset();
    }

    void reset() noexcept
    {
        for (auto& buf : delayLines)
            std::fill(buf.begin(), buf.end(), 0.0f);

        std::fill(peakRing.begin(), peakRing.end(), 0.0f);
        std::fill(gainRampWindow.begin(), gainRampWindow.end(), 1.0f);

        delayWritePos = 0;
        peakRingPos = 0;
        smoothedGain = 1.0;
        actuatorVelocity = 0.0;
        currentAttenDb = 0.0f;

        for (int ch = 0; ch < 2; ++ch)
        {
            ispHistory[static_cast<size_t>(ch)] = { 0.0f, 0.0f, 0.0f, 0.0f };
            fluxState[static_cast<size_t>(ch)] = 0.0;
        }

        arcModel.reset();
    }

    int getLatencySamples() const noexcept
    {
        return lookaheadSamples;
    }

    void setParameters(float thresholdDbIn,
                       float outCeilingDbIn,
                       float releaseMsIn,
                       bool arcEnabledIn) noexcept
    {
        thresholdDb = std::clamp(thresholdDbIn, -30.0f, 0.0f);
        outCeilingDb = std::clamp(outCeilingDbIn, -30.0f, 0.0f);
        thresholdLinear = dbToLinear(thresholdDb);
        outCeilingLinear = dbToLinear(outCeilingDb);

        // Classic loudness maximizer law:
        // Limiting happens at thresholdLinear, and makeup restores thresholdLinear -> outCeilingLinear.
        makeupGainLinear = outCeilingLinear / std::max(1.0e-6f, thresholdLinear);

        arcModel.setParameters(releaseMsIn, arcEnabledIn);
    }

    struct ProcessResult
    {
        float left = 0.0f;
        float right = 0.0f;
        float attenuationDb = 0.0f; // Positive magnitude in dB (0..30+)
    };

    ProcessResult processStereoSample(float inL, float inR) noexcept
    {
        // 1. True-peak 4x cubic inter-sample estimation across linked stereo detector
        const float tpL = estimateTruePeak(0, inL);
        const float tpR = estimateTruePeak(1, inR);
        const float linkedPeak = std::max(tpL, tpR);

        // 2. Write incoming audio into lookahead propagation delay line
        const int readPos = (delayWritePos + delayBufferSize - lookaheadSamples) % delayBufferSize;
        const float delayedL = delayLines[0][static_cast<size_t>(readPos)];
        const float delayedR = delayLines[1][static_cast<size_t>(readPos)];

        delayLines[0][static_cast<size_t>(delayWritePos)] = inL;
        delayLines[1][static_cast<size_t>(delayWritePos)] = inR;
        delayWritePos = (delayWritePos + 1) % delayBufferSize;

        // 3. Sliding-window lookahead peak anticipation
        peakRing[static_cast<size_t>(peakRingPos)] = linkedPeak;
        peakRingPos = (peakRingPos + 1) % lookaheadSamples;

        float windowMaxPeak = 0.0f;
        for (float p : peakRing)
            windowMaxPeak = std::max(windowMaxPeak, p);

        // Ensure current delayed sample itself cannot exceed threshold even on step changes
        const float delayedPeak = std::max(std::fabs(delayedL), std::fabs(delayedR));
        const float effectivePeak = std::max(windowMaxPeak, delayedPeak);

        // 4. Required instantaneous attenuation in dB (above Threshold)
        float requiredAttenDb = 0.0f;
        if (effectivePeak > thresholdLinear)
        {
            const float overshootRatio = effectivePeak / std::max(1.0e-6f, thresholdLinear);
            requiredAttenDb = 20.0f * std::log10(overshootRatio);
        }

        // 5. Physical viscoelastic ARC release model
        const float relaxedAttenDb = arcModel.processAttenuationDb(requiredAttenDb);

        // 6. Spring-damper physical actuator for silky attack across lookahead window
        const double targetGain = static_cast<double>(dbToLinear(-relaxedAttenDb));
        const double instantRequiredGain = (delayedPeak > thresholdLinear)
                                               ? static_cast<double>(thresholdLinear / std::max(1.0e-6f, delayedPeak))
                                               : 1.0;

        // Critically damped approach toward targetGain, clamped so delayed sample never overshoots
        const double force = (targetGain - smoothedGain) * (1.0 - actuatorCoeff);
        actuatorVelocity = actuatorVelocity * 0.35 + force;
        smoothedGain = smoothedGain + actuatorVelocity;
        smoothedGain = std::min(smoothedGain, instantRequiredGain);
        smoothedGain = std::clamp(DenormalNanGuard::sanitizeDouble(smoothedGain), 1.0e-5, 1.0);
        actuatorVelocity = DenormalNanGuard::sanitizeDouble(actuatorVelocity);

        const float appliedGain = static_cast<float>(smoothedGain);
        currentAttenDb = (appliedGain < 0.99999f)
                             ? std::max(0.0f, -20.0f * std::log10(std::max(1.0e-6f, appliedGain)))
                             : 0.0f;

        // 7. Apply gain reduction + loudness makeup + subtle physical magnetic micro-saturation
        const float totalGain = appliedGain * makeupGainLinear;
        float outL = delayedL * totalGain;
        float outR = delayedR * totalGain;

        // Physical magnetic flux micro-saturation engaged gently only when limiting is active
        const float grWeight = std::clamp(currentAttenDb / 18.0f, 0.0f, 1.0f);
        if (grWeight > 0.001f && outCeilingLinear > 1.0e-5f)
        {
            outL = applyMagneticFluxModel(0, outL, outCeilingLinear, grWeight);
            outR = applyMagneticFluxModel(1, outR, outCeilingLinear, grWeight);
        }

        return { outL, outR, currentAttenDb };
    }

    float getOutCeilingLinear() const noexcept { return outCeilingLinear; }
    float getCurrentAttenDb() const noexcept { return currentAttenDb; }

    static inline float dbToLinear(float db) noexcept
    {
        return std::pow(10.0f, db * 0.05f);
    }

    static inline float linearToDb(float lin) noexcept
    {
        return 20.0f * std::log10(std::max(1.0e-6f, std::fabs(lin)));
    }

private:
    /**
     * 4x Catmull-Rom cubic polynomial interpolation to detect inter-sample true peaks.
     */
    float estimateTruePeak(int ch, float x) noexcept
    {
        auto& h = ispHistory[static_cast<size_t>(ch)];
        const float y0 = h[0];
        const float y1 = h[1];
        const float y2 = h[2];
        const float y3 = h[3];

        // Shift delay register
        h[0] = y1;
        h[1] = y2;
        h[2] = y3;
        h[3] = x;

        float peak = std::max(std::fabs(y1), std::fabs(y2));

        // Evaluate 3 fractional inter-sample points (t = 0.25, 0.50, 0.75)
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c = -0.5f * y0 + 0.5f * y2;
        const float d = y1;

        constexpr float ts[3] = { 0.25f, 0.50f, 0.75f };
        for (float t : ts)
        {
            const float val = ((a * t + b) * t + c) * t + d;
            peak = std::max(peak, std::fabs(val));
        }

        return peak;
    }

    /**
     * Subtle physical magnetic core hysteresis & flux compression model.
     * Normalized to outCeilingLinear so output never exceeds the selected ceiling.
     */
    float applyMagneticFluxModel(int ch, float sample, float ceilingLin, float grWeight) noexcept
    {
        const double norm = static_cast<double>(sample) / static_cast<double>(ceilingLin);

        // Low-frequency magnetic core memory (subtle asymmetric hysteresis)
        auto& flux = fluxState[static_cast<size_t>(ch)];
        flux = flux * fluxCoeff + norm * (1.0 - fluxCoeff);
        flux = DenormalNanGuard::sanitizeDouble(flux);

        // Gentle physical magnetic curvature (blend up to 14% at heavy limiting)
        const double drive = 1.0 + 0.28 * static_cast<double>(grWeight);
        const double bias = 0.015 * flux * static_cast<double>(grWeight);
        const double saturated = std::tanh(drive * (norm + bias)) / std::tanh(drive);

        // Preserve unity linear transparency at low levels, enrich crest density near ceiling
        const double blend = 0.14 * static_cast<double>(grWeight);
        const double shaped = norm * (1.0 - blend) + saturated * blend;

        return static_cast<float>(std::clamp(shaped, -1.0, 1.0) * static_cast<double>(ceilingLin));
    }

    double sampleRate = 48000.0;
    int channels = 2;
    int lookaheadSamples = 72;
    int delayBufferSize = 80;

    std::array<std::vector<float>, 2> delayLines;
    std::vector<float> peakRing;
    std::vector<float> gainRampWindow;

    int delayWritePos = 0;
    int peakRingPos = 0;

    float thresholdDb = -10.0f;
    float outCeilingDb = -0.2f;
    float thresholdLinear = 0.31622776f;
    float outCeilingLinear = 0.97723722f;
    float makeupGainLinear = 3.0902954f;

    double smoothedGain = 1.0;
    double actuatorVelocity = 0.0;
    double actuatorCoeff = 0.95;
    double fluxCoeff = 0.995;
    float currentAttenDb = 0.0f;

    std::array<std::array<float, 4>, 2> ispHistory {};
    std::array<double, 2> fluxState { 0.0, 0.0 };

    AutoReleaseModel arcModel;
};

} // namespace resonanz::dsp

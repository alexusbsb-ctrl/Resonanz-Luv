#pragma once

#include "DenormalNanGuard.h"
#include <algorithm>
#include <cmath>

namespace resonanz::dsp
{

/**
 * Physical-modeling Auto Release Control (ARC).
 *
 * Models a coupled dual-reservoir viscoelastic damping mechanism:
 * - Fast micro-suspension responds immediately to sharp transients so snare/kick
 *   peaks recover cleanly without pumping.
 * - Slow inertial reservoir accumulates sustained loudness energy so dense
 *   program material relaxes smoothly without low-frequency intermodulation.
 */
class AutoReleaseModel
{
public:
    void prepare(double newSampleRate) noexcept
    {
        sampleRate = std::max(8000.0, newSampleRate);
        reset();
    }

    void reset() noexcept
    {
        fastAttenDb = 0.0;
        slowAttenDb = 0.0;
        densityState = 0.0;
    }

    void setParameters(float releaseMs, bool arcActive) noexcept
    {
        manualReleaseMs = std::clamp(releaseMs, 0.01f, 1000.0f);
        arcEnabled = arcActive;
    }

    /**
     * Updates the viscoelastic release envelope given the current instantaneous
     * required attenuation in dB (>= 0.0 dB) and returns the smoothed attenuation in dB.
     */
    float processAttenuationDb(float targetAttenDb) noexcept
    {
        const double target = std::max(0.0, static_cast<double>(targetAttenDb));

        if (!arcEnabled)
        {
            // Manual single-stage physical damper following exact releaseMs
            const double releaseCoeff = computeDecayCoeff(static_cast<double>(manualReleaseMs));
            if (target > fastAttenDb)
                fastAttenDb = target; // Instantaneous engagement (lookahead smooths attack)
            else
                fastAttenDb = target + (fastAttenDb - target) * releaseCoeff;

            fastAttenDb = DenormalNanGuard::sanitizeDouble(fastAttenDb);
            slowAttenDb = fastAttenDb;
            return static_cast<float>(fastAttenDb);
        }

        // ARC Physical Model:
        // Track sustained energy density (how continuously the limiter is working)
        const double densityAttack = computeDecayCoeff(35.0);
        const double densityRelease = computeDecayCoeff(420.0);
        const double activeDrive = std::clamp(target / 12.0, 0.0, 1.0);
        const double dCoeff = (activeDrive > densityState) ? densityAttack : densityRelease;
        densityState = activeDrive + (densityState - activeDrive) * dCoeff;
        densityState = DenormalNanGuard::sanitizeDouble(densityState);

        // User's release knob scales the ARC time window organically around nominal 100 ms
        const double userScale = std::clamp(std::pow(static_cast<double>(manualReleaseMs) / 100.0, 0.35), 0.25, 3.0);

        // Fast viscoelastic filament: 8 ms - 45 ms (handles transient spikes transparently)
        const double fastReleaseMs = (12.0 + 32.0 * densityState) * userScale;
        // Slow inertial damper: 120 ms - 780 ms (prevents bass ripple & pumping)
        const double slowReleaseMs = (140.0 + 620.0 * densityState) * userScale;

        const double fastCoeff = computeDecayCoeff(fastReleaseMs);
        const double slowCoeff = computeDecayCoeff(slowReleaseMs);

        if (target > fastAttenDb)
            fastAttenDb = target;
        else
            fastAttenDb = target + (fastAttenDb - target) * fastCoeff;

        // Slow reservoir charges progressively under sustained load (viscous coupling)
        const double slowChargeCoeff = computeDecayCoeff(45.0);
        if (target > slowAttenDb)
            slowAttenDb = target + (slowAttenDb - target) * slowChargeCoeff;
        else
            slowAttenDb = target + (slowAttenDb - target) * slowCoeff;

        fastAttenDb = DenormalNanGuard::sanitizeDouble(fastAttenDb);
        slowAttenDb = DenormalNanGuard::sanitizeDouble(slowAttenDb);

        // Coupled output takes the maximum mechanical displacement of both dampers
        return static_cast<float>(std::max(fastAttenDb, slowAttenDb));
    }

private:
    double computeDecayCoeff(double timeMs) const noexcept
    {
        const double safeMs = std::max(0.01, timeMs);
        const double tauSamples = (safeMs * 0.001) * sampleRate;
        return std::exp(-1.0 / std::max(1.0, tauSamples));
    }

    double sampleRate = 48000.0;
    float manualReleaseMs = 100.0f;
    bool arcEnabled = true;

    double fastAttenDb = 0.0;
    double slowAttenDb = 0.0;
    double densityState = 0.0;
};

} // namespace resonanz::dsp

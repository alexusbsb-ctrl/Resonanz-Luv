#pragma once

#include "DenormalNanGuard.h"
#include "IdrProcessor.h"
#include "PhysicalModelingLimiter.h"
#include "SafetyClipperLimiter.h"
#include <algorithm>
#include <cmath>

namespace resonanz::dsp
{

struct EngineParameters
{
    float thresholdDb = -10.0f;
    float outCeilingDb = -0.2f;
    float releaseMs = 100.0f;
    bool arcEnabled = true;
    QuantizeBits quantize = QuantizeBits::Bits24;
    DitherType dither = DitherType::Type1;
    ShapingMode shaping = ShapingMode::Normal;
};

struct BlockMeterSnapshot
{
    float inputPeakL = 0.0f;
    float inputPeakR = 0.0f;
    float outputPeakL = 0.0f;
    float outputPeakR = 0.0f;
    float maxAttenDb = 0.0f;
};

/**
 * Complete Resonanz LUV stereo/mono DSP engine.
 * Pure C++20 with zero external framework dependencies so it can be unit-tested
 * natively and embedded cleanly inside the JUCE VST3 AudioProcessor.
 */
class ResonanzLuvEngine
{
public:
    void prepare(double sampleRate, int numChannels)
    {
        limiter.prepare(sampleRate, numChannels);
        idr.prepare(sampleRate);
        safetyStage.prepare(sampleRate);
        updateParameters(params);
    }

    void reset() noexcept
    {
        limiter.reset();
        idr.reset();
        safetyStage.reset();
    }

    int getLatencySamples() const noexcept
    {
        return limiter.getLatencySamples();
    }

    void updateParameters(const EngineParameters& newParams) noexcept
    {
        params = newParams;
        limiter.setParameters(params.thresholdDb, params.outCeilingDb, params.releaseMs, params.arcEnabled);
        idr.setParameters(params.quantize, params.dither, params.shaping);
        safetyStage.setCeilingLinear(limiter.getOutCeilingLinear());
    }

    BlockMeterSnapshot processBlock(float* const* channelData, int numChannels, int numSamples) noexcept
    {
        ScopedDenormalProtection hardwareNoDenormals;

        BlockMeterSnapshot meters {};
        if (channelData == nullptr || numChannels <= 0 || numSamples <= 0)
            return meters;

        float* chL = channelData[0];
        float* chR = (numChannels > 1) ? channelData[1] : nullptr;

        if (chL == nullptr)
            return meters;

        for (int i = 0; i < numSamples; ++i)
        {
            // 1. Sanitize incoming audio so DAW NaN/Inf/denormals cannot corrupt internal filters
            const float inL = DenormalNanGuard::sanitizeInputSample(chL[i]);
            const float inR = (chR != nullptr) ? DenormalNanGuard::sanitizeInputSample(chR[i]) : inL;

            meters.inputPeakL = std::max(meters.inputPeakL, std::fabs(inL));
            meters.inputPeakR = std::max(meters.inputPeakR, std::fabs(inR));

            // 2. Physical Modeling Lookahead Loudness Limiter + ARC
            const auto limited = limiter.processStereoSample(inL, inR);
            meters.maxAttenDb = std::max(meters.maxAttenDb, limited.attenuationDb);

            // 3. IDR Output Resolution Conditioning (Quantize + Dither + Noise Shaping)
            float outL = idr.processSample(0, limited.left);
            float outR = (chR != nullptr) ? idr.processSample(1, limited.right) : outL;

            // 4. Final Output Safety Limiter / Soft-to-Hard Brickwall Clipper
            safetyStage.processStereoSample(outL, outR);

            // 5. Write processed audio back
            chL[i] = outL;
            if (chR != nullptr)
                chR[i] = outR;
        }

        // Clear any extra channels beyond stereo safely
        for (int ch = 2; ch < numChannels; ++ch)
        {
            if (channelData[ch] != nullptr)
                std::fill_n(channelData[ch], numSamples, 0.0f);
        }

        // 6. Mandatory final denormal / NaN / Inf & hard-rail protection pass at output of processBlock
        const float hardRail = std::min(safetyStage.getCeilingLinear(), DenormalNanGuard::kAbsoluteSafetyRail);
        DenormalNanGuard::sanitizeOutputBuffer(channelData, std::min(numChannels, 2), numSamples, hardRail);

        // 7. Measure guaranteed-clean final output peaks
        for (int i = 0; i < numSamples; ++i)
        {
            meters.outputPeakL = std::max(meters.outputPeakL, std::fabs(chL[i]));
            if (chR != nullptr)
                meters.outputPeakR = std::max(meters.outputPeakR, std::fabs(chR[i]));
            else
                meters.outputPeakR = meters.outputPeakL;
        }

        return meters;
    }

private:
    EngineParameters params {};
    PhysicalModelingLimiter limiter;
    IdrProcessor idr;
    SafetyClipperLimiter safetyStage;
};

} // namespace resonanz::dsp

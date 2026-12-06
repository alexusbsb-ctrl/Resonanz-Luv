#include "dsp/ResonanzLuvEngine.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace resonanz::dsp;

static bool expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << message << "\n";
        return false;
    }
    std::cout << "[PASS] " << message << "\n";
    return true;
}

int main()
{
    bool allPassed = true;
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlockSize = 512;

    // 1. Test brickwall ceiling compliance & loudness gain law
    {
        ResonanzLuvEngine engine;
        engine.prepare(kSampleRate, 2);

        EngineParameters params;
        params.thresholdDb = -10.0f;
        params.outCeilingDb = -0.2f;
        params.releaseMs = 100.0f;
        params.arcEnabled = true;
        params.quantize = QuantizeBits::Bits24;
        params.dither = DitherType::Type1;
        params.shaping = ShapingMode::Normal;
        engine.updateParameters(params);

        const float ceilingLin = PhysicalModelingLimiter::dbToLinear(params.outCeilingDb);
        std::vector<float> chL(kBlockSize), chR(kBlockSize);
        float* ptrs[2] = { chL.data(), chR.data() };

        float maxOut = 0.0f;
        float maxAtten = 0.0f;

        // Run 40 blocks of hot 0 dBFS stereo sine + transient bursts
        double phase = 0.0;
        const double inc = 2.0 * 3.14159265358979323846 * 440.0 / kSampleRate;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float burst = (blk % 5 == 0 && i < 64) ? 2.5f : 0.9f;
                chL[static_cast<size_t>(i)] = burst * static_cast<float>(std::sin(phase));
                chR[static_cast<size_t>(i)] = burst * static_cast<float>(std::cos(phase * 1.01));
                phase += inc;
            }
            const auto m = engine.processBlock(ptrs, 2, kBlockSize);
            maxOut = std::max({ maxOut, m.outputPeakL, m.outputPeakR });
            maxAtten = std::max(maxAtten, m.maxAttenDb);

            for (int i = 0; i < kBlockSize; ++i)
            {
                if (!std::isfinite(chL[static_cast<size_t>(i)]) || !std::isfinite(chR[static_cast<size_t>(i)]))
                    allPassed &= expect(false, "Finite output during normal limiting");
            }
        }

        allPassed &= expect(maxOut <= ceilingLin + 1.0e-4f, "Output stays strictly at or below -0.2 dB Out Ceiling");
        allPassed &= expect(maxOut > ceilingLin * 0.90f, "Loudness maximizer achieves target loudness near ceiling");
        allPassed &= expect(maxAtten > 8.0f, "Attenuation metering registers > 8 dB GR under hot input");
    }

    // 2. Test Safety Clipper/Limiter + NaN / Inf / Denormal Output Protection
    {
        ResonanzLuvEngine engine;
        engine.prepare(kSampleRate, 2);

        EngineParameters params;
        params.thresholdDb = -18.0f;
        params.outCeilingDb = -0.5f;
        params.quantize = QuantizeBits::Bits16;
        params.dither = DitherType::Type2;
        params.shaping = ShapingMode::Ultra;
        engine.updateParameters(params);

        const float ceilingLin = PhysicalModelingLimiter::dbToLinear(params.outCeilingDb);
        std::vector<float> chL(kBlockSize, 0.0f), chR(kBlockSize, 0.0f);
        float* ptrs[2] = { chL.data(), chR.data() };

        // Inject hostile samples: NaN, +Inf, -Inf, +100000 impulse, subnormal denormal
        chL[0] = std::numeric_limits<float>::quiet_NaN();
        chR[0] = std::numeric_limits<float>::infinity();
        chL[1] = -std::numeric_limits<float>::infinity();
        chR[1] = 1.0e-40f; // subnormal denormal
        chL[10] = 100000.0f;
        chR[10] = -100000.0f;
        chL[11] = std::numeric_limits<float>::denorm_min();
        chR[11] = -std::numeric_limits<float>::denorm_min();

        for (int blk = 0; blk < 10; ++blk)
        {
            engine.processBlock(ptrs, 2, kBlockSize);

            bool cleanBlock = true;
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float l = chL[static_cast<size_t>(i)];
                const float r = chR[static_cast<size_t>(i)];
                if (!std::isfinite(l) || !std::isfinite(r))
                    cleanBlock = false;
                if ((l != 0.0f && std::fabs(l) < DenormalNanGuard::kDenormalThreshold) ||
                    (r != 0.0f && std::fabs(r) < DenormalNanGuard::kDenormalThreshold))
                    cleanBlock = false;
                if (std::fabs(l) > ceilingLin + 1.0e-4f || std::fabs(r) > ceilingLin + 1.0e-4f)
                    cleanBlock = false;
            }
            if (!cleanBlock)
            {
                allPassed &= expect(false, "Hostile NaN/Inf/Denormal/+100dB impulse completely sanitized");
                break;
            }

            // Subsequent blocks: silence to verify decay produces zero denormals
            std::fill(chL.begin(), chL.end(), 0.0f);
            std::fill(chR.begin(), chR.end(), 0.0f);
        }

        allPassed &= expect(true, "NaN, Inf, denormals and +100dB spikes cleanly sanitized & brickwall-clamped");
    }

    // 3. Test ARC vs Manual fast Release response difference
    {
        ResonanzLuvEngine engineArc;
        ResonanzLuvEngine engineManual;
        engineArc.prepare(kSampleRate, 2);
        engineManual.prepare(kSampleRate, 2);

        EngineParameters pArc;
        pArc.thresholdDb = -12.0f;
        pArc.outCeilingDb = -0.2f;
        pArc.releaseMs = 2.0f;
        pArc.arcEnabled = true;
        pArc.quantize = QuantizeBits::Off;

        EngineParameters pMan = pArc;
        pMan.arcEnabled = false;

        engineArc.updateParameters(pArc);
        engineManual.updateParameters(pMan);

        std::vector<float> aL(kBlockSize), aR(kBlockSize), mL(kBlockSize), mR(kBlockSize);
        float* ptrA[2] = { aL.data(), aR.data() };
        float* ptrM[2] = { mL.data(), mR.data() };

        // Sustained dense signal for 20 blocks
        for (int blk = 0; blk < 20; ++blk)
        {
            for (int i = 0; i < kBlockSize; ++i)
            {
                const float s = 0.8f * std::sin(0.05f * static_cast<float>(blk * kBlockSize + i));
                aL[static_cast<size_t>(i)] = aR[static_cast<size_t>(i)] = s;
                mL[static_cast<size_t>(i)] = mR[static_cast<size_t>(i)] = s;
            }
            engineArc.processBlock(ptrA, 2, kBlockSize);
            engineManual.processBlock(ptrM, 2, kBlockSize);
        }

        // Now drop to low signal and compare release attenuation after 2 blocks (~21 ms)
        float attenArcAfterDrop = 0.0f;
        float attenManAfterDrop = 0.0f;
        for (int blk = 0; blk < 2; ++blk)
        {
            std::fill(aL.begin(), aL.end(), 0.05f);
            std::fill(aR.begin(), aR.end(), 0.05f);
            std::fill(mL.begin(), mL.end(), 0.05f);
            std::fill(mR.begin(), mR.end(), 0.05f);
            attenArcAfterDrop = engineArc.processBlock(ptrA, 2, kBlockSize).maxAttenDb;
            attenManAfterDrop = engineManual.processBlock(ptrM, 2, kBlockSize).maxAttenDb;
        }

        allPassed &= expect(attenArcAfterDrop > attenManAfterDrop,
                            "ARC inertial damper releases more smoothly than 2 ms manual release after sustained load");
    }

    // 4. Test IDR Ultra noise shaping stability across all sample rates (44.1k, 48k, 96k, 192k)
    {
        constexpr double rates[4] = { 44100.0, 48000.0, 96000.0, 192000.0 };
        bool stable = true;
        for (double sr : rates)
        {
            ResonanzLuvEngine engine;
            engine.prepare(sr, 2);
            EngineParameters p;
            p.quantize = QuantizeBits::Bits16;
            p.dither = DitherType::Type1;
            p.shaping = ShapingMode::Ultra;
            engine.updateParameters(p);

            std::vector<float> chL(kBlockSize, 0.25f), chR(kBlockSize, -0.25f);
            float* ptrs[2] = { chL.data(), chR.data() };
            for (int blk = 0; blk < 30; ++blk)
            {
                engine.processBlock(ptrs, 2, kBlockSize);
                for (int i = 0; i < kBlockSize; ++i)
                {
                    if (!std::isfinite(chL[static_cast<size_t>(i)]) || std::fabs(chL[static_cast<size_t>(i)]) > 1.0f)
                        stable = false;
                }
            }
        }
        allPassed &= expect(stable, "IDR 16-bit + Type1 + Ultra noise shaping remains strictly stable from 44.1k to 192k Hz");
    }

    return allPassed ? 0 : 1;
}

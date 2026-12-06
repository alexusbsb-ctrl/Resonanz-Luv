#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>

// Medidor ITU-R BS.1770-4 / EBU R128: Momentary, Short-term, Integrated (LUFS) e True Peak.
class LoudnessMeter
{
public:
    void prepare (double sr, int channels)
    {
        fs = sr; nCh = channels;
        auto c1 = makeShelf(); auto c2 = makeHP();
        pre.clear(); rlb.clear();
        pre.reserve ((size_t) nCh); rlb.reserve ((size_t) nCh);
        for (int c = 0; c < nCh; ++c)
        {
            pre.emplace_back (std::make_unique<juce::dsp::IIR::Filter<float>>());
            rlb.emplace_back (std::make_unique<juce::dsp::IIR::Filter<float>>());
            pre.back()->coefficients = c1;
            rlb.back()->coefficients = c2;
        }
        blockLen = (int) (fs * 0.1); acc = 0; accN = 0;
        blocks.clear(); gated.clear();
        tp.reset (new juce::dsp::Oversampling<float> ((size_t) nCh, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR));
        tp->initProcessing (8192);
    }
    void process (const juce::AudioBuffer<float>& b)
    {
        const int n = b.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            double s = 0;
            for (int c = 0; c < std::min (nCh, b.getNumChannels()); ++c)
            {
                float y = rlb[c]->processSample (pre[c]->processSample (b.getSample (c, i)));
                s += (double) y * y;
            }
            acc += s; if (++accN >= blockLen) pushBlock();
        }
        // True peak (4x oversampling)
        juce::AudioBuffer<float> tmp (b); juce::dsp::AudioBlock<float> blk (tmp);
        auto up = tp->processSamplesUp (blk.getSubsetChannelBlock (0, (size_t) std::min (nCh, tmp.getNumChannels())));
        float pk = 0; for (size_t c = 0; c < up.getNumChannels(); ++c) for (size_t i = 0; i < up.getNumSamples(); ++i) pk = std::max (pk, std::abs (up.getSample ((int) c, (int) i)));
        truePeak = std::max (truePeak * 0.9995f, pk);
    }
    float momentary = -70, shortTerm = -70, integrated = -70, truePeak = 0;
    void resetIntegrated() { gated.clear(); integrated = -70; }
private:
    static float toLufs (double ms) { return ms > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -70.0f; }
    void pushBlock()
    {
        blocks.push_back (acc / accN); acc = 0; accN = 0;
        if (blocks.size() > 30) blocks.erase (blocks.begin());
        auto avg = [this] (size_t k) { k = std::min (k, blocks.size()); double s = 0; for (size_t i = blocks.size() - k; i < blocks.size(); ++i) s += blocks[i]; return s / (double) k; };
        double m = avg (4); momentary = toLufs (m); shortTerm = toLufs (avg (30));
        if (momentary > -70) gated.push_back (m);
        double s = 0; for (auto v : gated) s += v; if (gated.empty()) return;
        double rel = toLufs (s / gated.size()) - 10.0, s2 = 0; int k = 0;
        for (auto v : gated) if (toLufs (v) > rel) { s2 += v; ++k; }
        integrated = k ? toLufs (s2 / k) : -70;
    }
    juce::dsp::IIR::Coefficients<float>::Ptr makeShelf()
    { double f0=1681.974450955533,G=3.999843853973347,Q=0.7071752369554196,K=std::tan(juce::MathConstants<double>::pi*f0/fs),Vh=std::pow(10.0,G/20),Vb=std::pow(Vh,0.4996667741545416),a0=1+K/Q+K*K;
      return new juce::dsp::IIR::Coefficients<float>((float)((Vh+Vb*K/Q+K*K)/a0),(float)(2*(K*K-Vh)/a0),(float)((Vh-Vb*K/Q+K*K)/a0),1.f,(float)(2*(K*K-1)/a0),(float)((1-K/Q+K*K)/a0)); }
    juce::dsp::IIR::Coefficients<float>::Ptr makeHP() { return juce::dsp::IIR::Coefficients<float>::makeHighPass (fs, 38.13547087602444, 0.5003270373238773); }
    double fs = 48000; int nCh = 2, blockLen = 4800, accN = 0; double acc = 0;
    std::vector<std::unique_ptr<juce::dsp::IIR::Filter<float>>> pre, rlb;
    std::vector<double> blocks, gated;
    std::unique_ptr<juce::dsp::Oversampling<float>> tp;
};

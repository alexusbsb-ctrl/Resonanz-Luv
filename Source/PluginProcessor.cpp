#include "PluginProcessor.h"
#include "PluginEditor.h"

using P = juce::AudioParameterFloat;
juce::AudioProcessorValueTreeState::ParameterLayout ResonanzLUVProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back (std::make_unique<P> (juce::ParameterID{"input",1}, "Input", -24.f, 24.f, 0.f));
    p.push_back (std::make_unique<P> (juce::ParameterID{"target",1}, "Target LUFS", -36.f, -6.f, -14.f));
    p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID{"autogain",1}, "Auto Loudness", false));
    p.push_back (std::make_unique<P> (juce::ParameterID{"ceiling",1}, "Ceiling dBTP", -6.f, 0.f, -1.f));
    p.push_back (std::make_unique<P> (juce::ParameterID{"release",1}, "Release ms", 10.f, 1000.f, 120.f));
    p.push_back (std::make_unique<P> (juce::ParameterID{"clip",1}, "Clip Mix", 0.f, 1.f, 0.3f));
    p.push_back (std::make_unique<P> (juce::ParameterID{"physical",1}, "Physical Model", 0.f, 1.f, 0.25f));
    p.push_back (std::make_unique<P> (juce::ParameterID{"output",1}, "Output", -24.f, 6.f, 0.f));
    return { p.begin(), p.end() };
}

ResonanzLUVProcessor::ResonanzLUVProcessor()
    : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout()) {}

bool ResonanzLUVProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && o == l.getMainInputChannelSet();
}

void ResonanzLUVProcessor::prepareToPlay (double rate, int block)
{
    sr = rate; const int ch = getTotalNumOutputChannels();
    os.reset (new juce::dsp::Oversampling<float> ((size_t) ch, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true));
    os->initProcessing ((size_t) block);
    xfmr.assign ((size_t) ch, {});
    lookLen = (int) (rate * 4 * 0.0015); // 1.5 ms lookahead a 4x
    lookBuf.setSize (ch, lookLen + 1); lookBuf.clear(); lookPos = 0;
    setLatencySamples ((int) os->getLatencyInSamples() + lookLen / 4);
    smoothGain.reset (rate * 4, 0.002); smoothGain.setCurrentAndTargetValue (1.f);
    smoothAuto.reset (rate, 0.5); smoothAuto.setCurrentAndTargetValue (1.f);
    meter.prepare (rate, ch);
}

void ResonanzLUVProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int nCh = buffer.getNumChannels(), n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);

    const float inG = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load());
    const float ceil = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("ceiling")->load());
    const float clipMix = apvts.getRawParameterValue ("clip")->load();
    const float phys = apvts.getRawParameterValue ("physical")->load();
    const float outG = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load());
    const bool autoOn = apvts.getRawParameterValue ("autogain")->load() > 0.5f;
    const float target = apvts.getRawParameterValue ("target")->load();
    envelope.setup (sr * 4, 0.5f, apvts.getRawParameterValue ("release")->load());

    // Auto-loudness (LUV): aproxima o short-term LUFS do alvo
    float ag = 0.f;
    if (autoOn && meter.shortTerm > -60.f) ag = juce::jlimit (-12.f, 12.f, target - meter.shortTerm + autoGainDb.load());
    autoGainDb = ag; smoothAuto.setTargetValue (juce::Decibels::decibelsToGain (ag));

    for (int i = 0; i < n; ++i) { const float g = inG * smoothAuto.getNextValue(); for (int c = 0; c < nCh; ++c) buffer.getWritePointer (c)[i] *= g; }

    juce::dsp::AudioBlock<float> block (buffer);
    auto up = os->processSamplesUp (block);
    const int un = (int) up.getNumSamples(); float minGain = 1.f;
    for (size_t c = 0; c < up.getNumChannels(); ++c) xfmr[c].amount = phys, xfmr[c].drive = 1.f + 3.f * phys;

    for (int i = 0; i < un; ++i)
    {
        float peak = 0.f;
        for (int c = 0; c < (int) up.getNumChannels(); ++c)
        {
            float x = xfmr[(size_t) c].process (up.getSample (c, i));
            lookBuf.setSample (c, lookPos, x); peak = std::max (peak, std::abs (x));
        }
        const float need = peak > ceil ? 1.f - ceil / peak : 0.f;
        const float gr = envelope.process (need);
        smoothGain.setTargetValue (1.f - gr);
        const float g = smoothGain.getNextValue(); minGain = std::min (minGain, g);
        const int rp = (lookPos + 1) % (lookLen + 1);
        for (int c = 0; c < (int) up.getNumChannels(); ++c)
        {
            float y = lookBuf.getSample (c, rp) * g;
            y = (1.f - clipMix) * y + clipMix * rz::diodeClip (y, ceil);
            up.setSample (c, i, rz::sanitize (y));
        }
        lookPos = rp;
    }
    os->processSamplesDown (block);
    gainReduction = juce::Decibels::gainToDecibels (minGain);

    // Saida: ganho + limiter/clipper de seguranca + protecao NaN/Inf/denormal
    float pk = 0.f;
    for (int c = 0; c < nCh; ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
        {
            float y = rz::sanitize (d[i] * outG);
            if (std::abs (y) > 0.9f) y = std::copysign (0.9f + 0.1f * std::tanh ((std::abs (y) - 0.9f) / 0.1f), y);
            y = juce::jlimit (-1.0f, 1.0f, y);
            d[i] = y; pk = std::max (pk, std::abs (y));
        }
    }
    outPeakDb = juce::Decibels::gainToDecibels (pk, -100.f);
    meter.process (buffer);
}

juce::AudioProcessorEditor* ResonanzLUVProcessor::createEditor() { return new ResonanzLUVEditor (*this); }
void ResonanzLUVProcessor::getStateInformation (juce::MemoryBlock& d)
{ if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, d); }
void ResonanzLUVProcessor::setStateInformation (const void* data, int size)
{ if (auto x = getXmlFromBinary (data, size)) apvts.replaceState (juce::ValueTree::fromXml (*x)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ResonanzLUVProcessor(); }

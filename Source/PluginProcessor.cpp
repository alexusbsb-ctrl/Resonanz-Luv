#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

ResonanzLuvAudioProcessor::ResonanzLuvAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "RESONANZ_LUV_STATE", createParameterLayout())
{
    thresholdParam  = apvts.getRawParameterValue("threshold");
    outCeilingParam = apvts.getRawParameterValue("outCeiling");
    releaseParam    = apvts.getRawParameterValue("release");
    arcParam        = apvts.getRawParameterValue("arc");
    quantizeParam   = apvts.getRawParameterValue("quantize");
    ditherParam     = apvts.getRawParameterValue("dither");
    shapingParam    = apvts.getRawParameterValue("shaping");
}

juce::AudioProcessorValueTreeState::ParameterLayout ResonanzLuvAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "threshold", 1 },
        "Threshold",
        juce::NormalisableRange<float>(-30.0f, 0.0f, 0.1f),
        -10.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "outCeiling", 1 },
        "Out Ceiling",
        juce::NormalisableRange<float>(-30.0f, 0.0f, 0.1f),
        -0.2f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "link", 1 },
        "Link Threshold & Ceiling",
        false));

    // Exact 5-decade logarithmic range: 0.01, 0.1, 1.0, 10.0, 100, 1000 ms
    juce::NormalisableRange<float> releaseRange(
        0.01f,
        1000.0f,
        [](float, float, float proportion) {
            return std::pow(10.0f, -2.0f + std::clamp(proportion, 0.0f, 1.0f) * 5.0f);
        },
        [](float, float, float value) {
            const float clamped = std::clamp(value, 0.01f, 1000.0f);
            return (std::log10(clamped) + 2.0f) / 5.0f;
        },
        [](float, float, float value) {
            return std::clamp(value, 0.01f, 1000.0f);
        });

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "release", 1 },
        "Release",
        releaseRange,
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "arc", 1 },
        "ARC (Auto Release Control)",
        true));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "quantize", 1 },
        "IDR Quantize",
        juce::StringArray{ "Off", "24 Bits", "20 Bits", "18 Bits", "16 Bits" },
        1)); // Default: 24 Bits

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "dither", 1 },
        "IDR Dither",
        juce::StringArray{ "None", "Type1", "Type2" },
        1)); // Default: Type1

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "shaping", 1 },
        "IDR Shaping",
        juce::StringArray{ "None", "Moderate", "Normal", "Ultra" },
        2)); // Default: Normal

    return { params.begin(), params.end() };
}

void ResonanzLuvAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    const int numChannels = std::max(1, getTotalNumOutputChannels());
    engine.prepare(sampleRate, numChannels);
    setLatencySamples(engine.getLatencySamples());
    resetInputPeaks();
    resetOutputPeaks();
    resetAttenPeak();
}

void ResonanzLuvAudioProcessor::releaseResources()
{
    engine.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool ResonanzLuvAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    if (outSet != layouts.getMainInputChannelSet())
        return false;

    return true;
}
#endif

void ResonanzLuvAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);

    // Hardware FTZ/DAZ protection (JUCE + explicit x86 MXCSR guard inside engine)
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = std::min(getTotalNumInputChannels(), buffer.getNumChannels());
    const int totalNumOutputChannels = std::min(getTotalNumOutputChannels(), buffer.getNumChannels());
    const int numSamples             = buffer.getNumSamples();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0 || totalNumOutputChannels <= 0)
        return;

    resonanz::dsp::EngineParameters params;
    params.thresholdDb  = thresholdParam  != nullptr ? thresholdParam->load(std::memory_order_relaxed)  : -10.0f;
    params.outCeilingDb = outCeilingParam != nullptr ? outCeilingParam->load(std::memory_order_relaxed) : -0.2f;
    params.releaseMs    = releaseParam    != nullptr ? releaseParam->load(std::memory_order_relaxed)    : 100.0f;
    params.arcEnabled   = arcParam        != nullptr ? (arcParam->load(std::memory_order_relaxed) > 0.5f) : true;

    const int qIdx = quantizeParam != nullptr ? static_cast<int>(std::lround(quantizeParam->load(std::memory_order_relaxed))) : 1;
    const int dIdx = ditherParam   != nullptr ? static_cast<int>(std::lround(ditherParam->load(std::memory_order_relaxed)))   : 1;
    const int sIdx = shapingParam  != nullptr ? static_cast<int>(std::lround(shapingParam->load(std::memory_order_relaxed)))  : 2;

    params.quantize = static_cast<resonanz::dsp::QuantizeBits>(std::clamp(qIdx, 0, 4));
    params.dither   = static_cast<resonanz::dsp::DitherType>(std::clamp(dIdx, 0, 2));
    params.shaping  = static_cast<resonanz::dsp::ShapingMode>(std::clamp(sIdx, 0, 3));

    engine.updateParameters(params);

    const auto meters = engine.processBlock(buffer.getArrayOfWritePointers(),
                                            totalNumOutputChannels,
                                            numSamples);

    // Final unconditional output sanitization guard at processBlock exit:
    // strictly prevents NaN, Inf, denormals, or >0 dBFS overshoots from reaching the DAW.
    const float safetyRail = std::min(resonanz::dsp::PhysicalModelingLimiter::dbToLinear(params.outCeilingDb),
                                      resonanz::dsp::DenormalNanGuard::kAbsoluteSafetyRail);
    resonanz::dsp::DenormalNanGuard::sanitizeOutputBuffer(buffer.getArrayOfWritePointers(),
                                                          totalNumOutputChannels,
                                                          numSamples,
                                                          safetyRail);

    // Update lock-free UI meters
    const float inDbL  = linearToMeterDb(meters.inputPeakL);
    const float inDbR  = linearToMeterDb(meters.inputPeakR);
    const float outDbL = linearToMeterDb(meters.outputPeakL);
    const float outDbR = linearToMeterDb(meters.outputPeakR);
    const float grDb   = std::clamp(meters.maxAttenDb, 0.0f, 30.0f);

    inputLevelDbL.store(inDbL, std::memory_order_relaxed);
    inputLevelDbR.store(inDbR, std::memory_order_relaxed);
    outputLevelDbL.store(outDbL, std::memory_order_relaxed);
    outputLevelDbR.store(outDbR, std::memory_order_relaxed);
    attenDb.store(grDb, std::memory_order_relaxed);

    updateAtomicMax(inputPeakHoldDbL, inDbL);
    updateAtomicMax(inputPeakHoldDbR, inDbR);
    updateAtomicMax(outputPeakHoldDbL, outDbL);
    updateAtomicMax(outputPeakHoldDbR, outDbR);
    updateAtomicMax(attenPeakHoldDb, grDb);
}

void ResonanzLuvAudioProcessor::updateAtomicMax(std::atomic<float>& target, float candidate) noexcept
{
    float prev = target.load(std::memory_order_relaxed);
    while (candidate > prev && !target.compare_exchange_weak(prev, candidate, std::memory_order_relaxed))
    {
    }
}

float ResonanzLuvAudioProcessor::linearToMeterDb(float lin) noexcept
{
    if (!std::isfinite(lin) || lin <= 1.0e-5f)
        return -60.0f;
    return std::clamp(20.0f * std::log10(lin), -60.0f, 0.0f);
}

juce::AudioProcessorEditor* ResonanzLuvAudioProcessor::createEditor()
{
    return new ResonanzLuvAudioProcessorEditor(*this);
}

void ResonanzLuvAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void ResonanzLuvAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto xmlState = getXmlFromBinary(data, sizeInBytes))
    {
        if (xmlState->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ResonanzLuvAudioProcessor();
}

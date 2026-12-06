#pragma once

#include <JuceHeader.h>
#include "dsp/ResonanzLuvEngine.h"
#include <atomic>

class ResonanzLuvAudioProcessor final : public juce::AudioProcessor
{
public:
    ResonanzLuvAudioProcessor();
    ~ResonanzLuvAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.15; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Lock-free atomic metering for the 30 Hz UI editor
    float getInputLevelDbL() const noexcept  { return inputLevelDbL.load(std::memory_order_relaxed); }
    float getInputLevelDbR() const noexcept  { return inputLevelDbR.load(std::memory_order_relaxed); }
    float getOutputLevelDbL() const noexcept { return outputLevelDbL.load(std::memory_order_relaxed); }
    float getOutputLevelDbR() const noexcept { return outputLevelDbR.load(std::memory_order_relaxed); }
    float getAttenDb() const noexcept        { return attenDb.load(std::memory_order_relaxed); }

    float getInputPeakHoldDbL() const noexcept  { return inputPeakHoldDbL.load(std::memory_order_relaxed); }
    float getInputPeakHoldDbR() const noexcept  { return inputPeakHoldDbR.load(std::memory_order_relaxed); }
    float getOutputPeakHoldDbL() const noexcept { return outputPeakHoldDbL.load(std::memory_order_relaxed); }
    float getOutputPeakHoldDbR() const noexcept { return outputPeakHoldDbR.load(std::memory_order_relaxed); }
    float getAttenPeakHoldDb() const noexcept   { return attenPeakHoldDb.load(std::memory_order_relaxed); }

    void resetInputPeaks() noexcept
    {
        inputPeakHoldDbL.store(-60.0f, std::memory_order_relaxed);
        inputPeakHoldDbR.store(-60.0f, std::memory_order_relaxed);
    }

    void resetOutputPeaks() noexcept
    {
        outputPeakHoldDbL.store(-60.0f, std::memory_order_relaxed);
        outputPeakHoldDbR.store(-60.0f, std::memory_order_relaxed);
    }

    void resetAttenPeak() noexcept
    {
        attenPeakHoldDb.store(0.0f, std::memory_order_relaxed);
    }

private:
    static void updateAtomicMax(std::atomic<float>& target, float candidate) noexcept;
    static float linearToMeterDb(float lin) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    resonanz::dsp::ResonanzLuvEngine engine;

    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* outCeilingParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* arcParam = nullptr;
    std::atomic<float>* quantizeParam = nullptr;
    std::atomic<float>* ditherParam = nullptr;
    std::atomic<float>* shapingParam = nullptr;

    std::atomic<float> inputLevelDbL  { -60.0f };
    std::atomic<float> inputLevelDbR  { -60.0f };
    std::atomic<float> outputLevelDbL { -60.0f };
    std::atomic<float> outputLevelDbR { -60.0f };
    std::atomic<float> attenDb        { 0.0f };

    std::atomic<float> inputPeakHoldDbL  { -60.0f };
    std::atomic<float> inputPeakHoldDbR  { -60.0f };
    std::atomic<float> outputPeakHoldDbL { -60.0f };
    std::atomic<float> outputPeakHoldDbR { -60.0f };
    std::atomic<float> attenPeakHoldDb   { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonanzLuvAudioProcessor)
};

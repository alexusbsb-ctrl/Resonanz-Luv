#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "LoudnessMeter.h"
#include "PhysicalModel.h"

class ResonanzLUVProcessor : public juce::AudioProcessor
{
public:
    ResonanzLUVProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Resonanz LUV"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    LoudnessMeter meter;
    std::atomic<float> gainReduction { 0.0f }, autoGainDb { 0.0f }, outPeakDb { -100.0f };
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    std::vector<rz::TransformerModel> xfmr;
    rz::OptoEnvelope envelope;
    juce::AudioBuffer<float> lookBuf; int lookPos = 0, lookLen = 0;
    juce::SmoothedValue<float> smoothGain, smoothAuto;
    double sr = 48000;
};

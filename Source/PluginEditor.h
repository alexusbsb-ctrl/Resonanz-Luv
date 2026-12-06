#pragma once
#include "PluginProcessor.h"

class ResonanzLUVEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ResonanzLUVEditor (ResonanzLUVProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { repaint(); }
    ResonanzLUVProcessor& proc;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    juce::OwnedArray<juce::Slider> knobs; juce::OwnedArray<juce::Label> labels; juce::OwnedArray<SA> atts;
    juce::ToggleButton autoBtn { "Auto LUV" }; juce::TextButton resetBtn { "Reset LUFS-I" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
};

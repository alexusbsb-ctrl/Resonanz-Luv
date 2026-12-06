#include "PluginEditor.h"

ResonanzLUVEditor::ResonanzLUVEditor (ResonanzLUVProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    const char* ids[] = { "input", "target", "ceiling", "release", "clip", "physical", "output" };
    const char* names[] = { "INPUT", "TARGET", "CEILING", "RELEASE", "CLIP", "PHYSICAL", "OUTPUT" };
    for (int i = 0; i < 7; ++i)
    {
        auto* s = knobs.add (new juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::TextBoxBelow));
        s->setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffff8a3d));
        addAndMakeVisible (s); atts.add (new SA (proc.apvts, ids[i], *s));
        auto* l = labels.add (new juce::Label ({}, names[i])); l->setJustificationType (juce::Justification::centred); addAndMakeVisible (l);
    }
    addAndMakeVisible (autoBtn); addAndMakeVisible (resetBtn);
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "autogain", autoBtn);
    resetBtn.onClick = [this] { proc.meter.resetIntegrated(); };
    setSize (760, 360); startTimerHz (30);
}

void ResonanzLUVEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121216));
    g.setColour (juce::Colour (0xffff8a3d)); g.setFont (juce::FontOptions (26.f, juce::Font::bold));
    g.drawText ("RESONANZ LUV", 20, 10, 400, 34, juce::Justification::left);
    g.setColour (juce::Colours::grey); g.setFont (juce::FontOptions (12.f));
    g.drawText ("Physical-Modeling Loudness Limiter", 20, 40, 400, 16, juce::Justification::left);
    auto& m = proc.meter;
    juce::String t[] = { "M " + juce::String (m.momentary, 1), "S " + juce::String (m.shortTerm, 1), "I " + juce::String (m.integrated, 1) + " LUFS",
                         "TP " + juce::String (juce::Decibels::gainToDecibels (m.truePeak, -100.f), 1) + " dBTP",
                         "GR " + juce::String (proc.gainReduction.load(), 1) + " dB", "LUV " + juce::String (proc.autoGainDb.load(), 1) + " dB" };
    g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (16.f));
    for (int i = 0; i < 6; ++i) g.drawText (t[i], 20 + i * 122, 70, 120, 24, juce::Justification::centred);
    float gr = juce::jlimit (0.f, 1.f, -proc.gainReduction.load() / 12.f);
    g.setColour (juce::Colour (0xff2a2a30)); g.fillRect (20, 100, 720, 8);
    g.setColour (juce::Colour (0xffff3d6e)); g.fillRect (20.f, 100.f, 720.f * gr, 8.f);
}

void ResonanzLUVEditor::resized()
{
    for (int i = 0; i < 7; ++i) { labels[i]->setBounds (20 + i * 104, 130, 100, 20); knobs[i]->setBounds (20 + i * 104, 150, 100, 120); }
    autoBtn.setBounds (20, 300, 120, 30); resetBtn.setBounds (160, 300, 130, 30);
}

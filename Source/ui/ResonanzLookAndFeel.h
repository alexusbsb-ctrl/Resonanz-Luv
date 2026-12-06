#pragma once

#include <JuceHeader.h>

namespace resonanz::ui
{

struct Palette
{
    static inline const juce::Colour chassisLight  { 0xffc6baa5 };
    static inline const juce::Colour chassisMid    { 0xffb3a68f };
    static inline const juce::Colour chassisDark   { 0xff978a75 };
    static inline const juce::Colour bevelLight    { 0xffe4dac8 };
    static inline const juce::Colour bevelDark     { 0xff463f35 };
    static inline const juce::Colour lcdBg         { 0xff2b2620 };
    static inline const juce::Colour lcdBgTop      { 0xff1e1a16 };
    static inline const juce::Colour lcdTextWhite  { 0xfff5f1e8 };
    static inline const juce::Colour lcdTextAmber  { 0xfff0a22e };
    static inline const juce::Colour meterWell     { 0xff2c2720 };
    static inline const juce::Colour meterYellow   { 0xfff5cc18 };
    static inline const juce::Colour meterOrange   { 0xfff27b10 };
    static inline const juce::Colour meterRed      { 0xffde240c };
    static inline const juce::Colour idrRed        { 0xffd9231a };
    static inline const juce::Colour labelDark     { 0xff221e19 };
    static inline const juce::Colour labelHighlight{ 0xffeae2d3 };
    static inline const juce::Colour buttonMetalTop{ 0xffd0c7b7 };
    static inline const juce::Colour buttonMetalBot{ 0xff8b8171 };
    static inline const juce::Colour arcActive     { 0xff8598a6 };
};

class ResonanzLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ResonanzLookAndFeel() = default;
    ~ResonanzLookAndFeel() override = default;

    static void drawBrushedChassis(juce::Graphics& g, juce::Rectangle<float> area);
    static void drawBevelFrame(juce::Graphics& g, juce::Rectangle<float> r, bool recessed, float thickness = 1.5f);
    static void drawLcdBox(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text,
                           juce::Colour textColour, float fontSize = 13.0f);
    static void drawVerticalLevelMeter(juce::Graphics& g, juce::Rectangle<float> r,
                                       float levelDb, bool isAttenuation = false);
    static void drawEngravedLabel(juce::Graphics& g, juce::Rectangle<float> r,
                                  const juce::String& text, float fontSize = 13.5f,
                                  juce::Justification just = juce::Justification::centred);

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawButtonText(juce::Graphics& g, juce::TextButton& button,
                        bool shouldDrawButtonAsHighlighted,
                        bool shouldDrawButtonAsDown) override;

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          juce::Slider::SliderStyle style, juce::Slider& slider) override;
};

} // namespace resonanz::ui

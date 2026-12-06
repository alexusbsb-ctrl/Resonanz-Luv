#pragma once

#include <JuceHeader.h>
#include <functional>
#include "PluginProcessor.h"
#include "ui/ResonanzLookAndFeel.h"

/**
 * Dual-stereo-meter + centered floating LCD value fader matching the reference
 * THRESHOLD and OUT CEILING columns (with left/right pointer arrows and clickable peak LCDs).
 */
class MeterFaderColumn final : public juce::Component
{
public:
    MeterFaderColumn(juce::RangedAudioParameter& parameter,
                     juce::String titleText,
                     std::function<void(float deltaDb)> onDeltaDragged,
                     std::function<void()> onResetPeaks);

    void setLevels(float dbL, float dbR, float peakHoldL, float peakHoldR) noexcept;
    void syncFromParameter() noexcept;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;

private:
    juce::Rectangle<float> getTrackBounds() const noexcept;
    juce::Rectangle<float> getThumbBounds() const noexcept;
    juce::Rectangle<float> getPeakReadoutArea() const noexcept;

    float dbToY(float db) const noexcept;
    float yToDb(float y) const noexcept;

    juce::RangedAudioParameter& param;
    juce::String title;
    std::function<void(float)> deltaCallback;
    std::function<void()> resetPeaksCallback;

    float currentDb = -10.0f;
    float meterL = -60.0f;
    float meterR = -60.0f;
    float peakL = -60.0f;
    float peakR = -60.0f;

    bool dragging = false;
    float dragStartY = 0.0f;
    float dragStartDb = 0.0f;
    float lastAppliedDb = 0.0f;
};

/**
 * Downward-moving Attenuation (GR) meter column with 0..30 dB scale ticks and max-hold LCD.
 */
class AttenuationColumn final : public juce::Component
{
public:
    explicit AttenuationColumn(std::function<void()> onResetPeak);

    void setAttenuation(float currentGrDb, float peakHoldGrDb) noexcept;
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    std::function<void()> resetCallback;
    float attenDb = 0.0f;
    float peakAttenDb = 0.0f;
};

class ResonanzLuvAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit ResonanzLuvAudioProcessorEditor(ResonanzLuvAudioProcessor&);
    ~ResonanzLuvAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void handleLinkedDelta(const juce::String& sourceParamId, float deltaDb);
    void cycleChoiceParameter(const juce::String& paramId);
    void updateChoiceButtonTexts();
    static juce::String formatReleaseMs(float ms);

    ResonanzLuvAudioProcessor& audioProcessor;
    resonanz::ui::ResonanzLookAndFeel lookAndFeel;

    std::unique_ptr<MeterFaderColumn> thresholdColumn;
    std::unique_ptr<MeterFaderColumn> outCeilingColumn;
    std::unique_ptr<AttenuationColumn> attenColumn;

    juce::TextButton linkButton;
    juce::Slider releaseSlider;
    juce::TextButton arcButton;

    juce::TextButton quantizeButton;
    juce::TextButton ditherButton;
    juce::TextButton shapingButton;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> releaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> arcAttachment;

    // Smoothed UI ballistics for fluid 30 Hz display
    float uiInL = -60.0f;
    float uiInR = -60.0f;
    float uiOutL = -60.0f;
    float uiOutR = -60.0f;
    float uiAtten = 0.0f;

    bool isApplyingLinkedDelta = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ResonanzLuvAudioProcessorEditor)
};

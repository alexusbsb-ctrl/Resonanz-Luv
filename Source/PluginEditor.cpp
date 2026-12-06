#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

using namespace resonanz::ui;

//==============================================================================
// MeterFaderColumn (THRESHOLD & OUT CEILING)
//==============================================================================
MeterFaderColumn::MeterFaderColumn(juce::RangedAudioParameter& parameter,
                                   juce::String titleText,
                                   std::function<void(float deltaDb)> onDeltaDragged,
                                   std::function<void()> onResetPeaks)
    : param(parameter),
      title(std::move(titleText)),
      deltaCallback(std::move(onDeltaDragged)),
      resetPeaksCallback(std::move(onResetPeaks))
{
    syncFromParameter();
}

void MeterFaderColumn::setLevels(float dbL, float dbR, float peakHoldL, float peakHoldR) noexcept
{
    meterL = dbL;
    meterR = dbR;
    peakL = peakHoldL;
    peakR = peakHoldR;
    repaint();
}

void MeterFaderColumn::syncFromParameter() noexcept
{
    currentDb = param.convertFrom0to1(param.getValue());
}

juce::Rectangle<float> MeterFaderColumn::getTrackBounds() const noexcept
{
    auto b = getLocalBounds().toFloat();
    return { b.getX() + 6.0f, b.getY() + 28.0f, b.getWidth() - 12.0f, b.getHeight() - 68.0f };
}

juce::Rectangle<float> MeterFaderColumn::getPeakReadoutArea() const noexcept
{
    auto b = getLocalBounds().toFloat();
    return { b.getX() + 4.0f, b.getBottom() - 30.0f, b.getWidth() - 8.0f, 24.0f };
}

float MeterFaderColumn::dbToY(float db) const noexcept
{
    auto track = getTrackBounds();
    const float clamped = std::clamp(db, -30.0f, 0.0f);
    const float norm = (clamped + 30.0f) / 30.0f; // 0 at -30 dB, 1 at 0 dB
    return track.getBottom() - norm * track.getHeight();
}

float MeterFaderColumn::yToDb(float y) const noexcept
{
    auto track = getTrackBounds();
    const float norm = std::clamp((track.getBottom() - y) / std::max(1.0f, track.getHeight()), 0.0f, 1.0f);
    return -30.0f + norm * 30.0f;
}

juce::Rectangle<float> MeterFaderColumn::getThumbBounds() const noexcept
{
    auto track = getTrackBounds();
    const float y = dbToY(currentDb);
    const float thumbW = 60.0f;
    const float thumbH = 24.0f;
    return { track.getCentreX() - thumbW * 0.5f, y - thumbH * 0.5f, thumbW, thumbH };
}

void MeterFaderColumn::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Column heading (THRESHOLD / OUT CEILING)
    ResonanzLookAndFeel::drawEngravedLabel(g, bounds.withHeight(22.0f), title, 13.5f);

    auto track = getTrackBounds();
    const float meterW = 18.0f;
    juce::Rectangle<float> leftMeter(track.getX(), track.getY(), meterW, track.getHeight());
    juce::Rectangle<float> rightMeter(track.getRight() - meterW, track.getY(), meterW, track.getHeight());

    ResonanzLookAndFeel::drawVerticalLevelMeter(g, leftMeter, meterL, false);
    ResonanzLookAndFeel::drawVerticalLevelMeter(g, rightMeter, meterR, false);

    // Tick marks flanking the fader track (-3, -6, -9, -12, -15, -18, -21, -24, -27 dB)
    g.setColour(Palette::bevelDark.withAlpha(0.75f));
    for (int db = -3; db >= -27; db -= 3)
    {
        const float ty = dbToY(static_cast<float>(db));
        g.drawHorizontalLine(static_cast<int>(ty), leftMeter.getRight() + 8.0f, leftMeter.getRight() + 18.0f);
        g.drawHorizontalLine(static_cast<int>(ty), rightMeter.getX() - 18.0f, rightMeter.getX() - 8.0f);
    }

    // Floating metallic-beveled dark LCD thumb with opposing pointer arrows (< [ -10.0 ] >)
    auto thumb = getThumbBounds();

    // Soft shadow under thumb
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.fillRect(thumb.translated(2.0f, 3.0f));

    // Side metallic pointer triangles pointing to L and R meters
    const float arrowW = 7.0f;
    const float arrowH = 6.0f;
    juce::Path leftArrow;
    leftArrow.addTriangle(thumb.getX(), thumb.getCentreY() - arrowH,
                          thumb.getX(), thumb.getCentreY() + arrowH,
                          thumb.getX() - arrowW, thumb.getCentreY());
    juce::Path rightArrow;
    rightArrow.addTriangle(thumb.getRight(), thumb.getCentreY() - arrowH,
                           thumb.getRight(), thumb.getCentreY() + arrowH,
                           thumb.getRight() + arrowW, thumb.getCentreY());

    g.setColour(Palette::bevelLight);
    g.fillPath(leftArrow);
    g.fillPath(rightArrow);
    g.setColour(Palette::bevelDark);
    g.strokePath(leftArrow, juce::PathStrokeType(1.0f));
    g.strokePath(rightArrow, juce::PathStrokeType(1.0f));

    // Metallic outer frame of thumb
    juce::ColourGradient frameGrad(Palette::bevelLight, thumb.getTopLeft(),
                                   Palette::buttonMetalBot, thumb.getBottomLeft(), false);
    g.setGradientFill(frameGrad);
    g.fillRect(thumb);
    ResonanzLookAndFeel::drawBevelFrame(g, thumb, false, 1.5f);

    // Inner dark LCD numeric value readout
    const juce::String valStr = juce::String(currentDb, 1);
    ResonanzLookAndFeel::drawLcdBox(g, thumb.reduced(3.0f), valStr, Palette::lcdTextWhite, 13.0f);

    // Bottom L / R peak hold LCD boxes (clickable to reset)
    auto peakArea = getPeakReadoutArea();
    const float boxW = (peakArea.getWidth() - 10.0f) * 0.5f;
    auto boxL = peakArea.withWidth(boxW);
    auto boxR = peakArea.withX(peakArea.getRight() - boxW).withWidth(boxW);

    const auto fmtPeak = [](float p) -> juce::String {
        if (p <= -59.5f)
            return "-inf";
        return juce::String(p, 1);
    };

    ResonanzLookAndFeel::drawLcdBox(g, boxL, fmtPeak(peakL), Palette::lcdTextAmber, 12.0f);
    ResonanzLookAndFeel::drawLcdBox(g, boxR, fmtPeak(peakR), Palette::lcdTextAmber, 12.0f);
}

void MeterFaderColumn::mouseDown(const juce::MouseEvent& e)
{
    if (getPeakReadoutArea().contains(e.position))
    {
        if (resetPeaksCallback)
            resetPeaksCallback();
        return;
    }

    auto track = getTrackBounds();
    if (track.expanded(4.0f, 12.0f).contains(e.position))
    {
        dragging = true;
        param.beginChangeGesture();

        if (!getThumbBounds().expanded(10.0f, 6.0f).contains(e.position))
        {
            const float clickedDb = std::round(yToDb(e.position.y) * 10.0f) * 0.1f;
            const float delta = clickedDb - currentDb;
            currentDb = std::clamp(clickedDb, -30.0f, 0.0f);
            param.setValueNotifyingHost(param.convertTo0to1(currentDb));
            if (deltaCallback && std::fabs(delta) > 1.0e-4f)
                deltaCallback(delta);
            repaint();
        }

        dragStartY = e.position.y;
        dragStartDb = currentDb;
        lastAppliedDb = currentDb;
    }
}

void MeterFaderColumn::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragging)
        return;

    auto track = getTrackBounds();
    const float sensitivity = (e.mods.isShiftDown() || e.mods.isCtrlDown()) ? 0.2f : 1.0f;
    const float dy = (dragStartY - e.position.y) * sensitivity;
    const float dBPerPixel = 30.0f / std::max(1.0f, track.getHeight());

    const float rawDb = std::clamp(dragStartDb + dy * dBPerPixel, -30.0f, 0.0f);
    const float quantizedDb = std::round(rawDb * 10.0f) * 0.1f;
    const float delta = quantizedDb - lastAppliedDb;

    if (std::fabs(delta) > 1.0e-4f)
    {
        currentDb = quantizedDb;
        lastAppliedDb = quantizedDb;
        param.setValueNotifyingHost(param.convertTo0to1(currentDb));
        if (deltaCallback)
            deltaCallback(delta);
        repaint();
    }
}

void MeterFaderColumn::mouseUp(const juce::MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        param.endChangeGesture();
    }
}

void MeterFaderColumn::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (getTrackBounds().expanded(4.0f, 12.0f).contains(e.position))
    {
        param.beginChangeGesture();
        const float defDb = param.convertFrom0to1(param.getDefaultValue());
        const float delta = defDb - currentDb;
        currentDb = defDb;
        param.setValueNotifyingHost(param.getDefaultValue());
        param.endChangeGesture();
        if (deltaCallback && std::fabs(delta) > 1.0e-4f)
            deltaCallback(delta);
        repaint();
    }
}

//==============================================================================
// AttenuationColumn (ATTEN)
//==============================================================================
AttenuationColumn::AttenuationColumn(std::function<void()> onResetPeak)
    : resetCallback(std::move(onResetPeak))
{
}

void AttenuationColumn::setAttenuation(float currentGrDb, float peakHoldGrDb) noexcept
{
    attenDb = currentGrDb;
    peakAttenDb = peakHoldGrDb;
    repaint();
}

void AttenuationColumn::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    ResonanzLookAndFeel::drawEngravedLabel(g, bounds.withHeight(22.0f), "ATTEN", 13.5f);

    const float meterX = bounds.getX() + 34.0f;
    const float meterW = 20.0f;
    juce::Rectangle<float> meterRect(meterX, bounds.getY() + 28.0f, meterW, bounds.getHeight() - 68.0f);

    ResonanzLookAndFeel::drawVerticalLevelMeter(g, meterRect, attenDb, true);

    // Scale labels 0, 3, 6, ..., 30 on left side of ATTEN meter
    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    for (int db = 0; db <= 30; db += 3)
    {
        const float ratio = static_cast<float>(db) / 30.0f;
        const float y = meterRect.getY() + ratio * meterRect.getHeight();

        g.setColour(Palette::bevelDark);
        g.drawHorizontalLine(static_cast<int>(y), meterX - 9.0f, meterX - 3.0f);

        g.setColour(Palette::labelDark);
        g.drawText(juce::String(db),
                   juce::Rectangle<float>(bounds.getX(), y - 7.0f, meterX - 11.0f, 14.0f),
                   juce::Justification::centredRight, false);
    }

    // Bottom max attenuation peak readout (-9.9)
    juce::Rectangle<float> lcdRect(bounds.getX() + 14.0f, bounds.getBottom() - 30.0f, bounds.getWidth() - 20.0f, 24.0f);
    const juce::String peakStr = (peakAttenDb > 0.05f) ? ("-" + juce::String(peakAttenDb, 1)) : "0.0";
    ResonanzLookAndFeel::drawLcdBox(g, lcdRect, peakStr, Palette::lcdTextAmber, 12.0f);
}

void AttenuationColumn::mouseDown(const juce::MouseEvent& e)
{
    if (e.position.y >= static_cast<float>(getHeight()) - 34.0f && resetCallback)
        resetCallback();
}

//==============================================================================
// ResonanzLuvAudioProcessorEditor
//==============================================================================
ResonanzLuvAudioProcessorEditor::ResonanzLuvAudioProcessorEditor(ResonanzLuvAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setLookAndFeel(&lookAndFeel);

    auto& apvts = audioProcessor.getAPVTS();

    if (auto* threshParam = apvts.getParameter("threshold"))
    {
        thresholdColumn = std::make_unique<MeterFaderColumn>(
            *threshParam,
            "THRESHOLD",
            [this](float delta) { handleLinkedDelta("threshold", delta); },
            [this]() { audioProcessor.resetInputPeaks(); });
        addAndMakeVisible(*thresholdColumn);
    }

    if (auto* ceilParam = apvts.getParameter("outCeiling"))
    {
        outCeilingColumn = std::make_unique<MeterFaderColumn>(
            *ceilParam,
            "OUT CEILING",
            [this](float delta) { handleLinkedDelta("outCeiling", delta); },
            [this]() { audioProcessor.resetOutputPeaks(); });
        addAndMakeVisible(*outCeilingColumn);
    }

    attenColumn = std::make_unique<AttenuationColumn>([this]() { audioProcessor.resetAttenPeak(); });
    addAndMakeVisible(*attenColumn);

    // Link button between Threshold and Out Ceiling
    linkButton.setClickingTogglesState(true);
    linkButton.getProperties().set("style", "link");
    linkButton.setTooltip("Link Threshold and Out Ceiling faders");
    addAndMakeVisible(linkButton);
    linkAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, "link", linkButton);

    // Release fader (logarithmic 0.01 .. 1000 ms)
    releaseSlider.setSliderStyle(juce::Slider::LinearVertical);
    releaseSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    addAndMakeVisible(releaseSlider);
    releaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, "release", releaseSlider);

    // ARC toggle button
    arcButton.setButtonText("ARC");
    arcButton.setClickingTogglesState(true);
    arcButton.getProperties().set("style", "arc");
    arcButton.setTooltip("Auto Release Control (Physical Viscoelastic Model)");
    addAndMakeVisible(arcButton);
    arcAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, "arc", arcButton);

    // IDR section selector buttons (QUANTIZE / DITHER / SHAPING)
    auto setupIdrButton = [this](juce::TextButton& btn, const juce::String& paramId) {
        btn.getProperties().set("style", "idr");
        btn.onClick = [this, paramId]() { cycleChoiceParameter(paramId); };
        addAndMakeVisible(btn);
    };

    setupIdrButton(quantizeButton, "quantize");
    setupIdrButton(ditherButton, "dither");
    setupIdrButton(shapingButton, "shaping");
    updateChoiceButtonTexts();

    setSize(700, 348);
    startTimerHz(30);
}

ResonanzLuvAudioProcessorEditor::~ResonanzLuvAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void ResonanzLuvAudioProcessorEditor::handleLinkedDelta(const juce::String& sourceParamId, float deltaDb)
{
    if (isApplyingLinkedDelta || !linkButton.getToggleState())
        return;

    const juce::String targetId = (sourceParamId == "threshold") ? "outCeiling" : "threshold";
    if (auto* targetParam = audioProcessor.getAPVTS().getParameter(targetId))
    {
        isApplyingLinkedDelta = true;
        const float currentVal = targetParam->convertFrom0to1(targetParam->getValue());
        const float nextVal = std::clamp(std::round((currentVal + deltaDb) * 10.0f) * 0.1f, -30.0f, 0.0f);
        targetParam->beginChangeGesture();
        targetParam->setValueNotifyingHost(targetParam->convertTo0to1(nextVal));
        targetParam->endChangeGesture();
        isApplyingLinkedDelta = false;
    }
}

void ResonanzLuvAudioProcessorEditor::cycleChoiceParameter(const juce::String& paramId)
{
    if (auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*>(audioProcessor.getAPVTS().getParameter(paramId)))
    {
        const int numChoices = choiceParam->choices.size();
        if (numChoices > 0)
        {
            const int nextIndex = (choiceParam->getIndex() + 1) % numChoices;
            choiceParam->beginChangeGesture();
            choiceParam->setValueNotifyingHost(choiceParam->convertTo0to1(static_cast<float>(nextIndex)));
            choiceParam->endChangeGesture();
            updateChoiceButtonTexts();
        }
    }
}

void ResonanzLuvAudioProcessorEditor::updateChoiceButtonTexts()
{
    auto readChoiceText = [this](const juce::String& paramId, const juce::String& fallback) -> juce::String {
        if (auto* cp = dynamic_cast<juce::AudioParameterChoice*>(audioProcessor.getAPVTS().getParameter(paramId)))
            return cp->getCurrentChoiceName();
        return fallback;
    };

    quantizeButton.setButtonText(readChoiceText("quantize", "24 Bits"));
    ditherButton.setButtonText(readChoiceText("dither", "Type1"));
    shapingButton.setButtonText(readChoiceText("shaping", "Normal"));
}

juce::String ResonanzLuvAudioProcessorEditor::formatReleaseMs(float ms)
{
    return juce::String(std::clamp(ms, 0.01f, 1000.0f), 2);
}

void ResonanzLuvAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    ResonanzLookAndFeel::drawBrushedChassis(g, bounds);

    // Top engraved metallic header banner: RESONANZ LUV
    auto titleRect = bounds.withHeight(34.0f).translated(0.0f, 4.0f);
    g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
    g.setColour(Palette::labelHighlight.withAlpha(0.75f));
    g.drawText("RESONANZ LUV", titleRect.translated(1.0f, 1.0f), juce::Justification::centred, false);
    g.setColour(Palette::labelDark);
    g.drawText("RESONANZ LUV", titleRect, juce::Justification::centred, false);

    // RELEASE column title, numeric LCD readout, and logarithmic scale markings
    const float relColX = 356.0f;
    ResonanzLookAndFeel::drawEngravedLabel(g, { relColX, 38.0f, 94.0f, 22.0f }, "RELEASE", 13.5f);

    const float relVal = static_cast<float>(releaseSlider.getValue());
    ResonanzLookAndFeel::drawLcdBox(g, { relColX + 10.0f, 70.0f, 74.0f, 24.0f },
                                    formatReleaseMs(relVal), Palette::lcdTextWhite, 12.5f);

    // Logarithmic decade ticks beside Release fader (1000, 100, 10.0, 1.0, 0.1, 0.01)
    const auto sliderBounds = releaseSlider.getBounds().toFloat();
    const float trackTop = sliderBounds.getY() + 14.0f;
    const float trackBot = sliderBounds.getBottom() - 14.0f;
    const char* labels[6] = { "1000", "100", "10.0", "1.0", "0.1", "0.01" };

    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    for (int i = 0; i < 6; ++i)
    {
        const float norm = static_cast<float>(i) / 5.0f;
        const float y = trackTop + norm * (trackBot - trackTop);

        g.setColour(Palette::bevelDark);
        g.drawHorizontalLine(static_cast<int>(y), sliderBounds.getRight() - 4.0f, sliderBounds.getRight() + 5.0f);

        g.setColour(Palette::labelDark);
        g.drawText(labels[i],
                   juce::Rectangle<float>(sliderBounds.getRight() + 7.0f, y - 7.0f, 38.0f, 14.0f),
                   juce::Justification::centredLeft, false);
    }

    // Right IDR Section: iconic pill badge + section headings
    const float idrX = 568.0f;
    const float idrW = 114.0f;

    juce::Rectangle<float> idrPill(idrX + 12.0f, 54.0f, 90.0f, 38.0f);
    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(idrPill, 19.0f);
    g.setColour(Palette::bevelLight.withAlpha(0.5f));
    g.drawRoundedRectangle(idrPill.expanded(0.8f), 19.5f, 1.2f);

    g.setColour(Palette::idrRed);
    g.setFont(juce::Font(juce::FontOptions(25.0f, juce::Font::bold)));
    g.drawText("IDR", idrPill, juce::Justification::centred, false);

    ResonanzLookAndFeel::drawEngravedLabel(g, { idrX, 112.0f, idrW, 20.0f }, "QUANTIZE", 12.5f);
    ResonanzLookAndFeel::drawEngravedLabel(g, { idrX, 188.0f, idrW, 20.0f }, "DITHER", 12.5f);
    ResonanzLookAndFeel::drawEngravedLabel(g, { idrX, 264.0f, idrW, 20.0f }, "SHAPING", 12.5f);
}

void ResonanzLuvAudioProcessorEditor::resized()
{
    if (thresholdColumn != nullptr)
        thresholdColumn->setBounds(14, 38, 140, 298);

    linkButton.setBounds(160, 174, 30, 28);

    if (outCeilingColumn != nullptr)
        outCeilingColumn->setBounds(198, 38, 140, 298);

    releaseSlider.setBounds(368, 104, 42, 186);
    arcButton.setBounds(376, 300, 56, 30);

    if (attenColumn != nullptr)
        attenColumn->setBounds(474, 38, 80, 298);

    quantizeButton.setBounds(580, 136, 92, 34);
    ditherButton.setBounds(580, 212, 92, 34);
    shapingButton.setBounds(580, 288, 92, 34);
}

void ResonanzLuvAudioProcessorEditor::timerCallback()
{
    const auto smoothBallistic = [](float current, float target, float decayPerTick) {
        if (target >= current)
            return target;
        return std::max(target, current - decayPerTick);
    };

    uiInL   = smoothBallistic(uiInL,   audioProcessor.getInputLevelDbL(),  1.8f);
    uiInR   = smoothBallistic(uiInR,   audioProcessor.getInputLevelDbR(),  1.8f);
    uiOutL  = smoothBallistic(uiOutL,  audioProcessor.getOutputLevelDbL(), 1.8f);
    uiOutR  = smoothBallistic(uiOutR,  audioProcessor.getOutputLevelDbR(), 1.8f);
    uiAtten = smoothBallistic(uiAtten, audioProcessor.getAttenDb(),        1.4f);

    if (thresholdColumn != nullptr)
    {
        thresholdColumn->syncFromParameter();
        thresholdColumn->setLevels(uiInL, uiInR,
                                   audioProcessor.getInputPeakHoldDbL(),
                                   audioProcessor.getInputPeakHoldDbR());
    }

    if (outCeilingColumn != nullptr)
    {
        outCeilingColumn->syncFromParameter();
        outCeilingColumn->setLevels(uiOutL, uiOutR,
                                    audioProcessor.getOutputPeakHoldDbL(),
                                    audioProcessor.getOutputPeakHoldDbR());
    }

    if (attenColumn != nullptr)
        attenColumn->setAttenuation(uiAtten, audioProcessor.getAttenPeakHoldDb());

    updateChoiceButtonTexts();
    repaint(356, 66, 96, 32); // Keep Release LCD synced with automation
}

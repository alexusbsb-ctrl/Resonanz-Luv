#include "ResonanzLookAndFeel.h"
#include <algorithm>
#include <cmath>

namespace resonanz::ui
{

void ResonanzLookAndFeel::drawBrushedChassis(juce::Graphics& g, juce::Rectangle<float> area)
{
    // Base brushed warm metallic champagne-titanium gradient
    juce::ColourGradient bgGrad(Palette::chassisLight, area.getTopLeft(),
                                Palette::chassisDark, area.getBottomRight(), false);
    bgGrad.addColour(0.32, Palette::chassisMid);
    bgGrad.addColour(0.68, Palette::chassisLight.darker(0.06f));
    g.setGradientFill(bgGrad);
    g.fillRect(area);

    // Subtle horizontal brushed-metal micro-grain
    for (int y = static_cast<int>(area.getY()); y < static_cast<int>(area.getBottom()); y += 2)
    {
        const float wave = std::sin(static_cast<float>(y) * 0.37f) * 0.5f + 0.5f;
        const float alpha = 0.025f + 0.03f * wave;
        g.setColour((y % 4 == 0) ? juce::Colours::white.withAlpha(alpha)
                                 : juce::Colours::black.withAlpha(alpha * 0.85f));
        g.drawHorizontalLine(y, area.getX(), area.getRight());
    }

    // Outer chassis metallic bevel
    drawBevelFrame(g, area.reduced(1.0f), false, 2.0f);
}

void ResonanzLookAndFeel::drawBevelFrame(juce::Graphics& g, juce::Rectangle<float> r,
                                         bool recessed, float thickness)
{
    const auto topLeftCol     = recessed ? Palette::bevelDark : Palette::bevelLight;
    const auto bottomRightCol = recessed ? Palette::bevelLight : Palette::bevelDark;

    g.setColour(topLeftCol);
    g.fillRect(r.getX(), r.getY(), r.getWidth(), thickness);
    g.fillRect(r.getX(), r.getY(), thickness, r.getHeight());

    g.setColour(bottomRightCol);
    g.fillRect(r.getX(), r.getBottom() - thickness, r.getWidth(), thickness);
    g.fillRect(r.getRight() - thickness, r.getY(), thickness, r.getHeight());
}

void ResonanzLookAndFeel::drawLcdBox(juce::Graphics& g, juce::Rectangle<float> r,
                                     const juce::String& text, juce::Colour textColour, float fontSize)
{
    juce::ColourGradient grad(Palette::lcdBgTop, r.getTopLeft(),
                              Palette::lcdBg.brighter(0.12f), r.getBottomLeft(), false);
    g.setGradientFill(grad);
    g.fillRect(r);

    drawBevelFrame(g, r, true, 1.5f);

    g.setColour(textColour);
    g.setFont(juce::Font(juce::FontOptions(fontSize, juce::Font::bold)));
    g.drawText(text, r.reduced(2.0f, 1.0f), juce::Justification::centred, false);
}

void ResonanzLookAndFeel::drawVerticalLevelMeter(juce::Graphics& g, juce::Rectangle<float> r,
                                                 float levelDb, bool isAttenuation)
{
    // Recessed dark meter well
    g.setColour(Palette::meterWell);
    g.fillRect(r);

    auto inner = r.reduced(2.0f);

    if (isAttenuation)
    {
        // Downward-moving gain reduction meter: 0 dB at top -> 30 dB at bottom
        const float clamped = std::clamp(levelDb, 0.0f, 30.0f);
        const float ratio = clamped / 30.0f;
        const float barH = inner.getHeight() * ratio;

        if (barH > 0.5f)
        {
            auto barRect = inner.withHeight(barH);
            juce::ColourGradient grGrad(Palette::meterOrange.brighter(0.12f), inner.getTopLeft(),
                                        Palette::meterRed, inner.getBottomLeft(), false);
            g.setGradientFill(grGrad);
            g.fillRect(barRect);
        }
    }
    else
    {
        // Upward-moving level meter: -30 dB at bottom -> 0 dB at top
        const float clamped = std::clamp(levelDb, -30.0f, 0.0f);
        const float ratio = (clamped + 30.0f) / 30.0f;
        const float barH = inner.getHeight() * ratio;

        if (barH > 0.5f)
        {
            auto barRect = inner.withY(inner.getBottom() - barH).withHeight(barH);
            juce::ColourGradient lvlGrad(Palette::meterRed, inner.getTopLeft(),
                                         Palette::meterYellow, inner.getBottomLeft(), false);
            lvlGrad.addColour(0.18, Palette::meterOrange);
            lvlGrad.addColour(0.65, Palette::meterOrange.interpolatedWith(Palette::meterYellow, 0.5f));
            g.setGradientFill(lvlGrad);
            g.fillRect(barRect);
        }
    }

    drawBevelFrame(g, r, true, 1.5f);
}

void ResonanzLookAndFeel::drawEngravedLabel(juce::Graphics& g, juce::Rectangle<float> r,
                                            const juce::String& text, float fontSize,
                                            juce::Justification just)
{
    g.setFont(juce::Font(juce::FontOptions(fontSize, juce::Font::bold)));
    g.setColour(Palette::labelHighlight.withAlpha(0.75f));
    g.drawText(text, r.translated(0.8f, 0.8f), just, false);
    g.setColour(Palette::labelDark);
    g.drawText(text, r, just, false);
}

void ResonanzLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& /*backgroundColour*/,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat();
    const bool isIdrSelector = button.getProperties().getWithDefault("style", juce::String()) == "idr";
    const bool isArcButton   = button.getProperties().getWithDefault("style", juce::String()) == "arc";
    const bool isLinkButton  = button.getProperties().getWithDefault("style", juce::String()) == "link";

    if (isIdrSelector)
    {
        // Dark metallic recessed selector button matching QUANTIZE / DITHER / SHAPING
        juce::Colour topCol = shouldDrawButtonAsDown ? Palette::lcdBgTop.darker(0.2f) : Palette::lcdBgTop;
        juce::Colour botCol = shouldDrawButtonAsHighlighted ? Palette::lcdBg.brighter(0.18f) : Palette::lcdBg.brighter(0.08f);

        juce::ColourGradient grad(topCol, bounds.getTopLeft(), botCol, bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
        g.fillRect(bounds);

        // Outer raised bevel + inner dark rim
        drawBevelFrame(g, bounds, shouldDrawButtonAsDown, 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.drawRect(bounds.reduced(2.0f), 1.0f);
        return;
    }

    if (isArcButton)
    {
        const bool active = button.getToggleState();
        const juce::Colour topCol = active ? Palette::arcActive.brighter(0.18f) : Palette::buttonMetalTop;
        const juce::Colour botCol = active ? Palette::arcActive.darker(0.22f)   : Palette::buttonMetalBot;

        juce::ColourGradient grad(topCol, bounds.getTopLeft(), botCol, bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
        g.fillRect(bounds);

        drawBevelFrame(g, bounds, active || shouldDrawButtonAsDown, 2.0f);
        g.setColour(juce::Colours::black.withAlpha(0.8f));
        g.drawRect(bounds, 1.0f);
        return;
    }

    if (isLinkButton)
    {
        const bool active = button.getToggleState();
        const juce::Colour topCol = active ? Palette::lcdTextAmber.brighter(0.15f) : Palette::buttonMetalTop;
        const juce::Colour botCol = active ? Palette::lcdTextAmber.darker(0.35f)   : Palette::buttonMetalBot;

        juce::ColourGradient grad(topCol, bounds.getTopLeft(), botCol, bounds.getBottomLeft(), false);
        g.setGradientFill(grad);
        g.fillRect(bounds);
        drawBevelFrame(g, bounds, active || shouldDrawButtonAsDown, 1.8f);
        g.setColour(juce::Colours::black.withAlpha(0.85f));
        g.drawRect(bounds, 1.0f);

        // Draw opposing link triangles < | >
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float triW = bounds.getWidth() * 0.24f;
        const float triH = bounds.getHeight() * 0.30f;

        juce::Path leftTri;
        leftTri.addTriangle(cx - 2.0f, cy - triH, cx - 2.0f, cy + triH, cx - 2.0f - triW, cy);

        juce::Path rightTri;
        rightTri.addTriangle(cx + 2.0f, cy - triH, cx + 2.0f, cy + triH, cx + 2.0f + triW, cy);

        g.setColour(Palette::labelDark);
        g.fillPath(leftTri);
        g.fillPath(rightTri);
        return;
    }

    LookAndFeel_V4::drawButtonBackground(g, button, Palette::buttonMetalTop,
                                         shouldDrawButtonAsHighlighted, shouldDrawButtonAsDown);
}

void ResonanzLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button,
                                         bool /*shouldDrawButtonAsHighlighted*/,
                                         bool /*shouldDrawButtonAsDown*/)
{
    const auto style = button.getProperties().getWithDefault("style", juce::String()).toString();
    if (style == "link")
        return; // Icon-only button

    auto bounds = button.getLocalBounds().toFloat();
    if (style == "idr")
    {
        g.setColour(Palette::lcdTextWhite);
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.drawText(button.getButtonText(), bounds, juce::Justification::centred, false);
        return;
    }

    if (style == "arc")
    {
        g.setColour(Palette::labelDark);
        g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
        g.drawText(button.getButtonText(), bounds, juce::Justification::centred, false);
        return;
    }

    g.setColour(Palette::labelDark);
    g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
    g.drawText(button.getButtonText(), bounds, juce::Justification::centred, false);
}

void ResonanzLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                                           juce::Slider::SliderStyle style, juce::Slider& /*slider*/)
{
    if (style != juce::Slider::LinearVertical)
        return;

    const float trackX = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float trackTop = static_cast<float>(y);
    const float trackH = static_cast<float>(height);

    // Recessed narrow vertical fader slot
    juce::Rectangle<float> slot(trackX - 2.0f, trackTop, 4.0f, trackH);
    g.setColour(Palette::bevelDark.darker(0.35f));
    g.fillRect(slot);
    g.setColour(Palette::bevelLight.withAlpha(0.55f));
    g.drawVerticalLine(static_cast<int>(slot.getRight()), trackTop, trackTop + trackH);

    // Brushed metallic fader cap with center groove (matching Release fader in reference)
    const float capW = 30.0f;
    const float capH = 34.0f;
    juce::Rectangle<float> cap(trackX - capW * 0.5f, sliderPos - capH * 0.5f, capW, capH);

    // Subtle drop shadow
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillRect(cap.translated(2.0f, 3.0f));

    // Metallic contoured gradient (convex top/bottom bevel)
    juce::ColourGradient capGrad(Palette::chassisDark, cap.getTopLeft(),
                                 Palette::chassisDark, cap.getBottomLeft(), false);
    capGrad.addColour(0.28, Palette::bevelLight);
    capGrad.addColour(0.50, Palette::chassisMid);
    capGrad.addColour(0.72, Palette::bevelLight.darker(0.08f));
    g.setGradientFill(capGrad);
    g.fillRect(cap);

    drawBevelFrame(g, cap, false, 1.4f);

    // Center hairline indicator line across fader cap
    const float midY = cap.getCentreY();
    g.setColour(Palette::bevelDark);
    g.drawHorizontalLine(static_cast<int>(midY), cap.getX() + 1.0f, cap.getRight() - 1.0f);
    g.setColour(Palette::bevelLight.withAlpha(0.7f));
    g.drawHorizontalLine(static_cast<int>(midY) + 1, cap.getX() + 1.0f, cap.getRight() - 1.0f);
}

} // namespace resonanz::ui

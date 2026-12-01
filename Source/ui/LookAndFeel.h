#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace duckstart::ui
{

struct Palette
{
    static inline const juce::Colour bgDark        {0xff0e1117};
    static inline const juce::Colour panelBg       {0xff161b24};
    static inline const juce::Colour panelElevated {0xff1e2532};
    static inline const juce::Colour border        {0xff283142};
    static inline const juce::Colour textPrimary   {0xfff1f5f9};
    static inline const juce::Colour textMuted     {0xff8b97ab};
    static inline const juce::Colour accentCyan    {0xff22d3ee};
    static inline const juce::Colour accentCyanDim {0xff0e7490};
    static inline const juce::Colour accentOrange  {0xfffb923c};
    static inline const juce::Colour dryWave       {0xff475569};
    static inline const juce::Colour gridLine      {0xff222a38};
};

class DuckLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    DuckLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, Palette::bgDark);
        setColour(juce::Label::textColourId, Palette::textPrimary);
        setColour(juce::TextButton::buttonColourId, Palette::panelElevated);
        setColour(juce::TextButton::buttonOnColourId, Palette::accentCyan);
        setColour(juce::TextButton::textColourOffId, Palette::textMuted);
        setColour(juce::TextButton::textColourOnId, Palette::bgDark);
    }

    void drawRotarySlider(juce::Graphics& g,
                          int x,
                          int y,
                          int width,
                          int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x),
                                                   static_cast<float>(y),
                                                   static_cast<float>(width),
                                                   static_cast<float>(height)).reduced(6.0f);

        const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const bool isOrange = slider.getProperties().getWithDefault("accentOrange", false);
        const auto accent = isOrange ? Palette::accentOrange : Palette::accentCyan;

        // Track background arc
        const float trackThickness = std::max(3.5f, radius * 0.13f);
        const float arcRadius = radius - trackThickness * 0.5f;

        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(Palette::border);
        g.strokePath(bgArc, juce::PathStrokeType(trackThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Active value arc
        const bool isBipolar = slider.getProperties().getWithDefault("bipolar", false);
        const float startArcAngle = isBipolar
                                        ? (rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle))
                                        : rotaryStartAngle;

        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startArcAngle, angle, true);
        g.setColour(slider.isEnabled() ? accent : Palette::textMuted.withAlpha(0.4f));
        g.strokePath(valArc, juce::PathStrokeType(trackThickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Inner dial body
        const float bodyRadius = radius - trackThickness * 1.55f;
        juce::ColourGradient grad(Palette::panelElevated.brighter(0.08f), centre.x, centre.y - bodyRadius,
                                  Palette::panelBg.darker(0.25f), centre.x, centre.y + bodyRadius, false);
        g.setGradientFill(grad);
        g.fillEllipse(centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);

        g.setColour(Palette::border.brighter(0.15f));
        g.drawEllipse(centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f, 1.0f);

        // Pointer tick
        const float tickLen = bodyRadius * 0.42f;
        const float tickStart = bodyRadius * 0.38f;
        const float sinA = std::sin(angle);
        const float cosA = -std::cos(angle);

        juce::Point<float> p1(centre.x + sinA * tickStart, centre.y + cosA * tickStart);
        juce::Point<float> p2(centre.x + sinA * (tickStart + tickLen), centre.y + cosA * (tickStart + tickLen));
        g.setColour(slider.isEnabled() ? Palette::textPrimary : Palette::textMuted);
        g.drawLine({p1, p2}, std::max(2.0f, radius * 0.06f));
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool isMouseOver,
                              bool isButtonDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        const bool toggled = button.getToggleState();
        const bool isOrange = button.getProperties().getWithDefault("accentOrange", false);
        const auto activeCol = isOrange ? Palette::accentOrange : Palette::accentCyan;

        juce::Colour fill = toggled ? activeCol : Palette::panelElevated;
        if (isButtonDown)
            fill = fill.darker(0.15f);
        else if (isMouseOver)
            fill = toggled ? fill.brighter(0.1f) : Palette::panelElevated.brighter(0.15f);

        g.setColour(fill);
        g.fillRoundedRectangle(bounds, 6.0f);

        g.setColour(toggled ? activeCol : Palette::border);
        g.drawRoundedRectangle(bounds, 6.0f, 1.0f);
    }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override
    {
        return juce::Font(juce::FontOptions(std::min(13.0f, static_cast<float>(buttonHeight) * 0.55f)).withStyle("Bold"));
    }
};

} // namespace duckstart::ui

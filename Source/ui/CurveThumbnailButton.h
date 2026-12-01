#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../dsp/DuckCurve.h"
#include "LookAndFeel.h"

#include <functional>

namespace duckstart::ui
{

class CurveThumbnailButton final : public juce::Button
{
public:
    explicit CurveThumbnailButton(int presetIdx)
        : juce::Button(juce::String(kCurvePresets[static_cast<std::size_t>(presetIdx)].name.data(),
                                    kCurvePresets[static_cast<std::size_t>(presetIdx)].name.size())),
          presetIndex(presetIdx)
    {
        setClickingTogglesState(false);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    explicit CurveThumbnailButton(std::function<CurveData()> customCurveProvider)
        : juce::Button("Custom"),
          presetIndex(kCustomCurveIndex),
          customProvider(std::move(customCurveProvider))
    {
        setClickingTogglesState(false);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    int getPresetIndex() const noexcept { return presetIndex; }

    void paintButton(juce::Graphics& g, bool isMouseOver, bool /*isButtonDown*/) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        const bool selected = getToggleState();
        const bool isCustom = (presetIndex == kCustomCurveIndex);
        const auto accent = isCustom ? Palette::accentOrange : Palette::accentCyan;

        g.setColour(selected ? Palette::panelElevated.brighter(0.12f)
                             : (isMouseOver ? Palette::panelElevated : Palette::panelBg));
        g.fillRoundedRectangle(bounds, 7.0f);

        g.setColour(selected ? accent : (isMouseOver ? Palette::border.brighter(0.3f) : Palette::border));
        g.drawRoundedRectangle(bounds, 7.0f, selected ? 1.6f : 1.0f);

        // Mini curve drawing region
        auto curveArea = bounds.reduced(6.0f, 6.0f);
        auto labelArea = curveArea.removeFromBottom(14.0f);
        curveArea.removeFromBottom(2.0f);

        const CurveData customData = (isCustom && customProvider) ? customProvider() : CurveData{};

        constexpr int kSteps = 48;
        juce::Path strokePath;
        juce::Path fillPath;

        for (int i = 0; i <= kSteps; ++i)
        {
            const float normX = static_cast<float>(i) / static_cast<float>(kSteps);
            const float gain = (isCustom && customData.numNodes >= 2)
                                   ? evaluateCurveData(customData, normX)
                                   : evaluateCurve(presetIndex, normX);
            const float px = curveArea.getX() + normX * curveArea.getWidth();
            const float py = curveArea.getBottom() - gain * curveArea.getHeight();

            if (i == 0)
            {
                strokePath.startNewSubPath(px, py);
                fillPath.startNewSubPath(px, curveArea.getBottom());
                fillPath.lineTo(px, py);
            }
            else
            {
                strokePath.lineTo(px, py);
                fillPath.lineTo(px, py);
            }
        }
        fillPath.lineTo(curveArea.getRight(), curveArea.getBottom());
        fillPath.closeSubPath();

        g.setColour((selected ? accent : Palette::textMuted).withAlpha(selected ? 0.22f : 0.10f));
        g.fillPath(fillPath);

        g.setColour(selected ? accent : Palette::textMuted.brighter(0.2f));
        g.strokePath(strokePath, juce::PathStrokeType(selected ? 2.0f : 1.4f,
                                                      juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

        // Preset name
        g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle(selected ? "Bold" : "Plain")));
        g.setColour(selected ? Palette::textPrimary : Palette::textMuted);
        g.drawFittedText(getName(), labelArea.toNearestInt(), juce::Justification::centred, 1);
    }

private:
    int presetIndex = 0;
    std::function<CurveData()> customProvider;
};

} // namespace duckstart::ui

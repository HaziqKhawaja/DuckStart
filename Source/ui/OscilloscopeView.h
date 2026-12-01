#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"
#include "../dsp/DuckCurve.h"
#include "LookAndFeel.h"

namespace duckstart::ui
{

class OscilloscopeView final : public juce::Component,
                               private juce::Timer
{
public:
    explicit OscilloscopeView(DuckStartAudioProcessor& processor)
        : proc(processor)
    {
        setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        startTimerHz(60);
    }

    ~OscilloscopeView() override
    {
        stopTimer();
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto inner = bounds.reduced(1.0f);

        // Panel background
        g.setColour(Palette::panelBg);
        g.fillRoundedRectangle(inner, 10.0f);

        const auto plot = inner.reduced(12.0f, 12.0f);

        // Read current parameter values
        auto& apvts = proc.getAPVTS();
        const float mix = apvts.getRawParameterValue(ParamIDs::mix)->load() * 0.01f;
        const int curveIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::curve)->load()));
        const int triggerMode = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::triggerMode)->load()));
        const float phaseOffset = apvts.getRawParameterValue(ParamIDs::phaseOffset)->load() * 0.01f;
        const float scThreshDb = apvts.getRawParameterValue(ParamIDs::audioThreshold)->load();
        const bool showKickGhost = apvts.getRawParameterValue(ParamIDs::showKickGhost)->load() > 0.5f;

        // 1. Subtle beat grid (4x4 subdivisions)
        g.setColour(Palette::gridLine);
        for (int i = 1; i < 4; ++i)
        {
            const float gx = plot.getX() + (static_cast<float>(i) / 4.0f) * plot.getWidth();
            g.drawVerticalLine(static_cast<int>(gx), plot.getY(), plot.getBottom());
        }
        for (int i = 1; i < 4; ++i)
        {
            const float gy = plot.getY() + (static_cast<float>(i) / 4.0f) * plot.getHeight();
            g.drawHorizontalLine(static_cast<int>(gy), plot.getX(), plot.getRight());
        }

        // Helper to build bottom-up amplitude waveform path
        auto buildWavePath = [&plot](const std::array<float, OscilloscopeBuffer::kNumBins>& bins) -> juce::Path
        {
            juce::Path p;
            p.startNewSubPath(plot.getX(), plot.getBottom());
            for (int i = 0; i < OscilloscopeBuffer::kNumBins; ++i)
            {
                const float normX = static_cast<float>(i) / static_cast<float>(OscilloscopeBuffer::kNumBins - 1);
                const float amp = std::clamp(bins[static_cast<std::size_t>(i)], 0.0f, 1.0f);
                const float px = plot.getX() + normX * plot.getWidth();
                const float py = plot.getBottom() - amp * plot.getHeight();
                p.lineTo(px, py);
            }
            p.lineTo(plot.getRight(), plot.getBottom());
            p.closeSubPath();
            return p;
        };

        // 2. Dry input waveform (subtle background so gain reduction is visually obvious)
        {
            const auto dryPath = buildWavePath(snapshot.dryPeaks);
            g.setColour(Palette::dryWave.withAlpha(0.28f));
            g.fillPath(dryPath);
        }

        // 3. Ducked (wet) output waveform
        {
            const auto wetPath = buildWavePath(snapshot.wetPeaks);
            juce::ColourGradient wetGrad(Palette::accentCyan.withAlpha(0.45f), plot.getX(), plot.getY(),
                                         Palette::accentCyanDim.withAlpha(0.12f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill(wetGrad);
            g.fillPath(wetPath);

            g.setColour(Palette::accentCyan.withAlpha(0.65f));
            g.strokePath(wetPath, juce::PathStrokeType(1.0f));
        }

        // 4. Sidechain Kick Ghost Overlay (orange/coral)
        if (showKickGhost)
        {
            const auto scPath = buildWavePath(snapshot.sidechainPeaks);
            g.setColour(Palette::accentOrange.withAlpha(0.24f));
            g.fillPath(scPath);

            juce::Path scTopStroke;
            for (int i = 0; i < OscilloscopeBuffer::kNumBins; ++i)
            {
                const float normX = static_cast<float>(i) / static_cast<float>(OscilloscopeBuffer::kNumBins - 1);
                const float amp = std::clamp(snapshot.sidechainPeaks[static_cast<std::size_t>(i)], 0.0f, 1.0f);
                const float px = plot.getX() + normX * plot.getWidth();
                const float py = plot.getBottom() - amp * plot.getHeight();
                if (i == 0)
                    scTopStroke.startNewSubPath(px, py);
                else
                    scTopStroke.lineTo(px, py);
            }
            g.setColour(Palette::accentOrange.withAlpha(0.85f));
            g.strokePath(scTopStroke, juce::PathStrokeType(1.4f));
        }

        // 5. Audio Sidechain Threshold Line (shown when in Audio trigger mode)
        if (triggerMode == 2)
        {
            const float threshLin = std::clamp(std::pow(10.0f, scThreshDb * 0.05f), 0.0f, 1.0f);
            const float ty = plot.getBottom() - threshLin * plot.getHeight();
            const float dashes[2] = {5.0f, 4.0f};
            g.setColour(Palette::accentOrange.withAlpha(0.85f));
            g.drawDashedLine({plot.getX(), ty, plot.getRight(), ty}, dashes, 2, 1.2f);

            g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
            g.drawText("THRESH " + juce::String(scThreshDb, 1) + " dB",
                       static_cast<int>(plot.getX() + 6.0f),
                       static_cast<int>(std::max(plot.getY(), ty - 16.0f)),
                       120, 14, juce::Justification::left);
        }

        // 6. Ducking Curve Overlay (effective gain curve with Mix and Phase Offset applied)
        {
            constexpr int kCurveSteps = 256;
            juce::Path curveStroke;
            juce::Path duckShade;
            duckShade.startNewSubPath(plot.getX(), plot.getY());

            for (int i = 0; i <= kCurveSteps; ++i)
            {
                const float normX = static_cast<float>(i) / static_cast<float>(kCurveSteps);
                const float evalPhase = wrapPhase01(normX + phaseOffset);
                const float rawGain = evaluateCurve(curveIdx, evalPhase);
                const float effGain = 1.0f - mix * (1.0f - rawGain);

                const float px = plot.getX() + normX * plot.getWidth();
                const float py = plot.getBottom() - effGain * plot.getHeight();

                if (i == 0)
                    curveStroke.startNewSubPath(px, py);
                else
                    curveStroke.lineTo(px, py);

                duckShade.lineTo(px, py);
            }
            duckShade.lineTo(plot.getRight(), plot.getY());
            duckShade.closeSubPath();

            // Subtle dark shade above curve indicating attenuated region
            g.setColour(juce::Colours::black.withAlpha(0.24f));
            g.fillPath(duckShade);

            // Outer glow + crisp curve line
            g.setColour(Palette::accentCyan.withAlpha(0.22f));
            g.strokePath(curveStroke, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour(Palette::textPrimary);
            g.strokePath(curveStroke, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 7. Live Playhead Vertical Line & Glowing Dot on Curve
        {
            const float ph = std::clamp(snapshot.playheadPhase, 0.0f, 1.0f);
            const float px = plot.getX() + ph * plot.getWidth();

            g.setColour(Palette::textPrimary.withAlpha(snapshot.envelopeActive ? 0.45f : 0.18f));
            g.drawLine(px, plot.getY(), px, plot.getBottom(), 1.2f);

            const float evalPhase = wrapPhase01(ph + phaseOffset);
            const float rawGain = evaluateCurve(curveIdx, evalPhase);
            const float effGain = snapshot.envelopeActive ? (1.0f - mix * (1.0f - rawGain)) : 1.0f;
            const float py = plot.getBottom() - effGain * plot.getHeight();

            const auto dotColor = snapshot.envelopeActive ? Palette::accentCyan : Palette::textMuted;
            g.setColour(dotColor.withAlpha(0.32f));
            g.fillEllipse(px - 8.5f, py - 8.5f, 17.0f, 17.0f);
            g.setColour(dotColor);
            g.fillEllipse(px - 4.0f, py - 4.0f, 8.0f, 8.0f);
        }

        // 8. Corner Telemetry & Hint
        g.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
        g.setColour(Palette::textMuted);
        g.drawText(juce::String(snapshot.bpm, 1) + " BPM",
                   static_cast<int>(plot.getRight() - 95.0f),
                   static_cast<int>(plot.getY() + 2.0f),
                   90, 16, juce::Justification::right);

        if (triggerFlashAlpha > 0.01f)
        {
            g.setColour(Palette::accentOrange.withAlpha(triggerFlashAlpha));
            g.fillEllipse(plot.getRight() - 110.0f, plot.getY() + 6.0f, 8.0f, 8.0f);
        }

        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.setColour(Palette::textMuted.withAlpha(0.65f));
        g.drawText("Drag horizontally to shift phase  |  Double-click to reset",
                   static_cast<int>(plot.getX() + 4.0f),
                   static_cast<int>(plot.getY() + 2.0f),
                   300, 14, juce::Justification::left);

        // Border frame
        g.setColour(Palette::border);
        g.drawRoundedRectangle(inner, 10.0f, 1.2f);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
        {
            dragStartX = e.position.x;
            dragStartPhase = param->convertFrom0to1(param->getValue());
            param->beginChangeGesture();
            isDraggingPhase = true;
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!isDraggingPhase)
            return;

        if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
        {
            const float deltaNorm = (e.position.x - dragStartX) / std::max(100.0f, static_cast<float>(getWidth()));
            // Dragging right shifts curve right -> subtract from lookup phase offset
            const float newPhase = std::clamp(dragStartPhase - deltaNorm * 100.0f, -50.0f, 50.0f);
            param->setValueNotifyingHost(param->convertTo0to1(newPhase));
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (isDraggingPhase)
        {
            if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
                param->endChangeGesture();
            isDraggingPhase = false;
        }
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(0.0f));
            param->endChangeGesture();
        }
    }

private:
    void timerCallback() override
    {
        snapshot = proc.getOscilloscopeBuffer().takeSnapshot();

        if (snapshot.triggerCounter != lastTriggerCounter)
        {
            lastTriggerCounter = snapshot.triggerCounter;
            triggerFlashAlpha = 1.0f;
        }
        else
        {
            triggerFlashAlpha *= 0.85f;
        }

        repaint();
    }

    DuckStartAudioProcessor& proc;
    OscilloscopeBuffer::Snapshot snapshot{};
    uint32_t lastTriggerCounter = 0;
    float triggerFlashAlpha = 0.0f;

    bool isDraggingPhase = false;
    float dragStartX = 0.0f;
    float dragStartPhase = 0.0f;
};

} // namespace duckstart::ui

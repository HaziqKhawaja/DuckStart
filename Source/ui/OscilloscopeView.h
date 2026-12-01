#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "../PluginProcessor.h"
#include "../dsp/DuckCurve.h"
#include "LookAndFeel.h"

#include <cmath>
#include <functional>

namespace duckstart::ui
{

class OscilloscopeView final : public juce::Component,
                               private juce::Timer
{
public:
    explicit OscilloscopeView(DuckStartAudioProcessor& processor)
        : proc(processor)
    {
        setMouseCursor(juce::MouseCursor::NormalCursor);
        startTimerHz(60);
    }

    ~OscilloscopeView() override
    {
        stopTimer();
    }

    /** Optional callback fired whenever custom curve nodes are edited so thumbnails can repaint. */
    std::function<void()> onCustomCurveEdited;

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto inner = bounds.reduced(1.0f);

        // Panel background
        g.setColour(Palette::panelBg);
        g.fillRoundedRectangle(inner, 10.0f);

        const auto plot = getPlotArea();

        // Read current parameter values
        auto& apvts = proc.getAPVTS();
        const float mix = apvts.getRawParameterValue(ParamIDs::mix)->load() * 0.01f;
        const int curveIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::curve)->load()));
        const int triggerMode = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::triggerMode)->load()));
        const float phaseOffset = apvts.getRawParameterValue(ParamIDs::phaseOffset)->load() * 0.01f;
        const float scThreshDb = apvts.getRawParameterValue(ParamIDs::audioThreshold)->load();
        const bool showKickGhost = apvts.getRawParameterValue(ParamIDs::showKickGhost)->load() > 0.5f;
        const int bandSplitMode = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::bandSplitMode)->load()));
        const float bandSplitFreq = apvts.getRawParameterValue(ParamIDs::bandSplitFreq)->load();

        const CurveData activeCurve = (dragMode == DragMode::Node || dragMode == DragMode::Tension)
                                          ? editingCurve
                                          : proc.getActiveCurveSnapshot();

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

        // 6. Ducking Curve Overlay (raw shape guide + effective gain curve with Mix & Phase Offset)
        {
            constexpr int kCurveSteps = 256;
            juce::Path rawStroke;
            juce::Path curveStroke;
            juce::Path duckShade;
            duckShade.startNewSubPath(plot.getX(), plot.getY());

            for (int i = 0; i <= kCurveSteps; ++i)
            {
                const float normX = static_cast<float>(i) / static_cast<float>(kCurveSteps);
                const float evalPhase = wrapPhase01(normX + phaseOffset);
                const float rawGain = evaluateCurveData(activeCurve, evalPhase);
                const float effGain = 1.0f - mix * (1.0f - rawGain);

                const float px = plot.getX() + normX * plot.getWidth();
                const float pyRaw = plot.getBottom() - rawGain * plot.getHeight();
                const float pyEff = plot.getBottom() - effGain * plot.getHeight();

                if (i == 0)
                {
                    rawStroke.startNewSubPath(px, pyRaw);
                    curveStroke.startNewSubPath(px, pyEff);
                }
                else
                {
                    rawStroke.lineTo(px, pyRaw);
                    curveStroke.lineTo(px, pyEff);
                }

                duckShade.lineTo(px, pyEff);
            }
            duckShade.lineTo(plot.getRight(), plot.getY());
            duckShade.closeSubPath();

            // Subtle dark shade above effective curve indicating attenuated region
            g.setColour(juce::Colours::black.withAlpha(0.24f));
            g.fillPath(duckShade);

            // Faint raw curve guide when Mix < 98% so editable node positions clearly match the shape
            if (mix < 0.98f)
            {
                juce::Path dashedRaw;
                const float dashLengths[2] = {4.0f, 4.0f};
                juce::PathStrokeType(1.2f).createDashedStroke(dashedRaw, rawStroke, dashLengths, 2);
                g.setColour(Palette::accentCyan.withAlpha(0.35f));
                g.fillPath(dashedRaw);
            }

            // Outer glow + crisp effective curve line
            const auto glowCol = (curveIdx == kCustomCurveIndex) ? Palette::accentOrange : Palette::accentCyan;
            g.setColour(glowCol.withAlpha(0.22f));
            g.strokePath(curveStroke, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour(Palette::textPrimary);
            g.strokePath(curveStroke, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 7. Interactive Curve Control Nodes & Midpoint Tension Handles
        const bool isCustom = (curveIdx == kCustomCurveIndex);
        const auto handleAccent = isCustom ? Palette::accentOrange : Palette::accentCyan;

        // 7a. Tension handles (drawn behind nodes)
        for (std::size_t seg = 0; seg + 1 < activeCurve.numNodes; ++seg)
        {
            const auto& a = activeCurve.nodes[seg];
            const auto& b = activeCurve.nodes[seg + 1];
            if (!segmentHasTensionHandle(a, b))
                continue;

            const auto pt = tensionHandleToScreen(plot, a, b, phaseOffset);
            const bool active = (dragMode == DragMode::Tension && activeIndex == static_cast<int>(seg))
                                || (hoverKind == HoverKind::Tension && hoverIndex == static_cast<int>(seg));

            const float r = active ? 5.2f : 3.8f;
            juce::Path diamond;
            diamond.startNewSubPath(pt.x, pt.y - r);
            diamond.lineTo(pt.x + r, pt.y);
            diamond.lineTo(pt.x, pt.y + r);
            diamond.lineTo(pt.x - r, pt.y);
            diamond.closeSubPath();

            g.setColour(active ? handleAccent : Palette::panelBg);
            g.fillPath(diamond);
            g.setColour(active ? Palette::textPrimary : handleAccent.withAlpha(0.85f));
            g.strokePath(diamond, juce::PathStrokeType(1.4f));
        }

        // 7b. Curve nodes
        for (std::size_t i = 0; i < activeCurve.numNodes; ++i)
        {
            const auto pt = nodeToScreen(plot, activeCurve, i, phaseOffset);
            const bool active = (dragMode == DragMode::Node && activeIndex == static_cast<int>(i))
                                || (hoverKind == HoverKind::Node && hoverIndex == static_cast<int>(i));

            const float radius = active ? 6.0f : 4.6f;

            if (active)
            {
                g.setColour(handleAccent.withAlpha(0.28f));
                g.fillEllipse(pt.x - 10.5f, pt.y - 10.5f, 21.0f, 21.0f);
            }

            g.setColour(active ? handleAccent : Palette::panelBg);
            g.fillEllipse(pt.x - radius, pt.y - radius, radius * 2.0f, radius * 2.0f);

            g.setColour(active ? Palette::textPrimary : handleAccent);
            g.drawEllipse(pt.x - radius, pt.y - radius, radius * 2.0f, radius * 2.0f, active ? 2.0f : 1.6f);
        }

        // 7c. Floating readout while dragging a node or tension handle
        if ((dragMode == DragMode::Node || dragMode == DragMode::Tension) && activeIndex >= 0)
        {
            juce::String readout;
            juce::Point<float> anchor;
            if (dragMode == DragMode::Node && static_cast<std::size_t>(activeIndex) < activeCurve.numNodes)
            {
                const auto& n = activeCurve.nodes[static_cast<std::size_t>(activeIndex)];
                anchor = nodeToScreen(plot, activeCurve, static_cast<std::size_t>(activeIndex), phaseOffset);
                readout = juce::String(static_cast<int>(std::lround(n.x * 100.0f))) + "%  |  "
                          + juce::String(static_cast<int>(std::lround(n.y * 100.0f))) + "%";
            }
            else if (dragMode == DragMode::Tension && static_cast<std::size_t>(activeIndex + 1) < activeCurve.numNodes)
            {
                const auto& a = activeCurve.nodes[static_cast<std::size_t>(activeIndex)];
                const auto& b = activeCurve.nodes[static_cast<std::size_t>(activeIndex + 1)];
                anchor = tensionHandleToScreen(plot, a, b, phaseOffset);
                readout = "CURVE " + juce::String(b.tension, 2);
            }

            if (readout.isNotEmpty())
            {
                const float boxW = 92.0f;
                const float boxH = 20.0f;
                const float bx = std::clamp(anchor.x - boxW * 0.5f, plot.getX() + 4.0f, plot.getRight() - boxW - 4.0f);
                const float by = (anchor.y - boxH - 12.0f >= plot.getY()) ? (anchor.y - boxH - 12.0f) : (anchor.y + 12.0f);

                const juce::Rectangle<float> pill(bx, by, boxW, boxH);
                g.setColour(Palette::bgDark.withAlpha(0.88f));
                g.fillRoundedRectangle(pill, 5.0f);
                g.setColour(handleAccent.withAlpha(0.8f));
                g.drawRoundedRectangle(pill, 5.0f, 1.0f);
                g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
                g.setColour(Palette::textPrimary);
                g.drawText(readout, pill.toNearestInt(), juce::Justification::centred);
            }
        }

        // 8. Live Playhead Vertical Line & Glowing Dot on Curve
        {
            const float ph = std::clamp(snapshot.playheadPhase, 0.0f, 1.0f);
            const float px = plot.getX() + ph * plot.getWidth();

            g.setColour(Palette::textPrimary.withAlpha(snapshot.envelopeActive ? 0.45f : 0.18f));
            g.drawLine(px, plot.getY(), px, plot.getBottom(), 1.2f);

            const float evalPhase = wrapPhase01(ph + phaseOffset);
            const float rawGain = evaluateCurveData(activeCurve, evalPhase);
            const float effGain = snapshot.envelopeActive ? (1.0f - mix * (1.0f - rawGain)) : 1.0f;
            const float py = plot.getBottom() - effGain * plot.getHeight();

            const auto dotColor = snapshot.envelopeActive ? Palette::accentCyan : Palette::textMuted;
            g.setColour(dotColor.withAlpha(0.32f));
            g.fillEllipse(px - 8.5f, py - 8.5f, 17.0f, 17.0f);
            g.setColour(dotColor);
            g.fillEllipse(px - 4.0f, py - 4.0f, 8.0f, 8.0f);
        }

        // 9. Corner Telemetry, Band Split Badge & Hint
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
        g.setColour(Palette::textMuted.withAlpha(0.68f));
        g.drawText("Drag nodes/handles  |  Dbl-click add  |  Right-click delete  |  Drag bg phase",
                   static_cast<int>(plot.getX() + 4.0f),
                   static_cast<int>(plot.getY() + 2.0f),
                   static_cast<int>(plot.getWidth() - 120.0f), 14, juce::Justification::left);

        if (bandSplitMode != 0)
        {
            const juce::String freqStr = (bandSplitFreq >= 1000.0f)
                                             ? (juce::String(bandSplitFreq / 1000.0f, 2) + " kHz")
                                             : (juce::String(static_cast<int>(std::lround(bandSplitFreq))) + " Hz");
            const juce::String badge = (bandSplitMode == 1)
                                           ? ("BAND SPLIT: LOW < " + freqStr)
                                           : ("BAND SPLIT: HIGH > " + freqStr);

            const juce::Rectangle<float> badgeRect(plot.getX() + 4.0f, plot.getBottom() - 22.0f, 168.0f, 18.0f);
            g.setColour(Palette::bgDark.withAlpha(0.78f));
            g.fillRoundedRectangle(badgeRect, 4.0f);
            g.setColour(Palette::accentCyan.withAlpha(0.6f));
            g.drawRoundedRectangle(badgeRect, 4.0f, 1.0f);
            g.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
            g.setColour(Palette::accentCyan);
            g.drawText(badge, badgeRect.toNearestInt(), juce::Justification::centred);
        }

        // Border frame
        g.setColour(Palette::border);
        g.drawRoundedRectangle(inner, 10.0f, 1.2f);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        updateHover(e.position);
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        hoverKind = HoverKind::None;
        hoverIndex = -1;
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto plot = getPlotArea();
        const float phaseOffset = proc.getAPVTS().getRawParameterValue(ParamIDs::phaseOffset)->load() * 0.01f;
        const CurveData current = proc.getActiveCurveSnapshot();

        const int hitNode = findHitNode(plot, current, phaseOffset, e.position);
        const int hitTension = (hitNode < 0) ? findHitTension(plot, current, phaseOffset, e.position) : -1;

        if (e.mods.isPopupMenu() || e.mods.isRightButtonDown())
        {
            if (hitNode > 0 && static_cast<std::size_t>(hitNode) + 1 < current.numNodes && current.numNodes > 2)
            {
                deleteNodeAt(current, static_cast<std::size_t>(hitNode));
                return;
            }
            if (hitTension >= 0 && static_cast<std::size_t>(hitTension + 1) < current.numNodes)
            {
                CurveData next = current;
                next.nodes[static_cast<std::size_t>(hitTension + 1)].tension = 0.0f;
                commitCustomCurve(next);
                return;
            }
            return;
        }

        if (hitNode >= 0)
        {
            editingCurve = current;
            dragMode = DragMode::Node;
            activeIndex = hitNode;
            dragStartPos = e.position;
            dragStartNodeX = editingCurve.nodes[static_cast<std::size_t>(hitNode)].x;
            dragStartNodeY = editingCurve.nodes[static_cast<std::size_t>(hitNode)].y;
            commitCustomCurve(editingCurve);
            setMouseCursor(juce::MouseCursor::DraggingHandCursor);
            return;
        }

        if (hitTension >= 0)
        {
            editingCurve = current;
            dragMode = DragMode::Tension;
            activeIndex = hitTension;
            dragStartPos = e.position;
            dragStartTension = editingCurve.nodes[static_cast<std::size_t>(hitTension + 1)].tension;
            commitCustomCurve(editingCurve);
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return;
        }

        // Dragging empty background shifts Phase Offset horizontally
        if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
        {
            dragStartPos = e.position;
            dragStartPhase = param->convertFrom0to1(param->getValue());
            param->beginChangeGesture();
            dragMode = DragMode::Phase;
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        const auto plot = getPlotArea();

        if (dragMode == DragMode::Node && activeIndex >= 0
            && static_cast<std::size_t>(activeIndex) < editingCurve.numNodes)
        {
            const std::size_t idx = static_cast<std::size_t>(activeIndex);
            const float dxNorm = (e.position.x - dragStartPos.x) / std::max(1.0f, plot.getWidth());
            const float dyNorm = (dragStartPos.y - e.position.y) / std::max(1.0f, plot.getHeight());

            // Endpoints stay locked to x = 0.0 and x = 1.0; interior nodes stay between neighbors
            if (idx == 0)
            {
                editingCurve.nodes[idx].x = 0.0f;
            }
            else if (idx + 1 == editingCurve.numNodes)
            {
                editingCurve.nodes[idx].x = 1.0f;
            }
            else
            {
                const float minX = editingCurve.nodes[idx - 1].x + 0.01f;
                const float maxX = editingCurve.nodes[idx + 1].x - 0.01f;
                editingCurve.nodes[idx].x = std::clamp(dragStartNodeX + dxNorm, minX, std::max(minX, maxX));
            }

            editingCurve.nodes[idx].y = std::clamp(dragStartNodeY + dyNorm, 0.0f, 1.0f);
            commitCustomCurve(editingCurve);
            repaint();
            return;
        }

        if (dragMode == DragMode::Tension && activeIndex >= 0
            && static_cast<std::size_t>(activeIndex + 1) < editingCurve.numNodes)
        {
            const std::size_t idx = static_cast<std::size_t>(activeIndex);
            const auto& a = editingCurve.nodes[idx];
            const auto& b = editingCurve.nodes[idx + 1];

            // Match visual drag direction: dragging downward bends the segment downward
            const float dir = (b.y >= a.y) ? 1.0f : -1.0f;
            const float deltaScreenY = (e.position.y - dragStartPos.y) / std::max(60.0f, plot.getHeight() * 0.45f);
            const float newTension = std::clamp(dragStartTension + deltaScreenY * 3.5f * dir, -5.5f, 5.5f);

            editingCurve.nodes[idx + 1].tension = newTension;
            commitCustomCurve(editingCurve);
            repaint();
            return;
        }

        if (dragMode == DragMode::Phase)
        {
            if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
            {
                const float deltaNorm = (e.position.x - dragStartPos.x) / std::max(100.0f, static_cast<float>(getWidth()));
                const float newPhase = std::clamp(dragStartPhase - deltaNorm * 100.0f, -50.0f, 50.0f);
                param->setValueNotifyingHost(param->convertTo0to1(newPhase));
            }
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (dragMode == DragMode::Phase)
        {
            if (auto* param = proc.getAPVTS().getParameter(ParamIDs::phaseOffset))
                param->endChangeGesture();
        }
        dragMode = DragMode::None;
        activeIndex = -1;
        updateHover(e.position);
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        const auto plot = getPlotArea();
        const float phaseOffset = proc.getAPVTS().getRawParameterValue(ParamIDs::phaseOffset)->load() * 0.01f;
        const CurveData current = proc.getActiveCurveSnapshot();

        // Double-click interior node -> delete it
        const int hitNode = findHitNode(plot, current, phaseOffset, e.position);
        if (hitNode > 0 && static_cast<std::size_t>(hitNode) + 1 < current.numNodes && current.numNodes > 2)
        {
            deleteNodeAt(current, static_cast<std::size_t>(hitNode));
            return;
        }

        // Double-click tension handle -> reset to linear
        const int hitTension = findHitTension(plot, current, phaseOffset, e.position);
        if (hitTension >= 0 && static_cast<std::size_t>(hitTension + 1) < current.numNodes)
        {
            CurveData next = current;
            next.nodes[static_cast<std::size_t>(hitTension + 1)].tension = 0.0f;
            commitCustomCurve(next);
            return;
        }

        // Double-click empty plot area -> insert a new node
        if (plot.contains(e.position) && current.numNodes < kMaxCurveNodes)
        {
            const float screenNormX = std::clamp((e.position.x - plot.getX()) / std::max(1.0f, plot.getWidth()), 0.01f, 0.99f);
            const float phaseX = (std::abs(phaseOffset) < 1e-4f)
                                     ? screenNormX
                                     : std::clamp(wrapPhase01(screenNormX + phaseOffset), 0.01f, 0.99f);
            const float gainY = std::clamp((plot.getBottom() - e.position.y) / std::max(1.0f, plot.getHeight()), 0.0f, 1.0f);

            // Prevent stacking two nodes on top of each other
            for (std::size_t i = 0; i < current.numNodes; ++i)
            {
                if (std::abs(current.nodes[i].x - phaseX) < 0.015f)
                    return;
            }

            CurveData next = current;
            next.nodes[next.numNodes++] = CurveNode{phaseX, gainY, 0.0f};
            sanitizeCurveData(next);
            commitCustomCurve(next);
        }
    }

private:
    enum class DragMode
    {
        None,
        Node,
        Tension,
        Phase
    };

    enum class HoverKind
    {
        None,
        Node,
        Tension
    };

    juce::Rectangle<float> getPlotArea() const noexcept
    {
        return getLocalBounds().toFloat().reduced(13.0f, 13.0f);
    }

    static bool segmentHasTensionHandle(const CurveNode& a, const CurveNode& b) noexcept
    {
        return (b.x - a.x) >= 0.045f && std::abs(b.y - a.y) >= 0.03f;
    }

    static float mapCurvePhaseToScreenX(float curvePhase, bool isLastEndpoint, float phaseOffset) noexcept
    {
        if (std::abs(phaseOffset) < 1e-4f)
            return std::clamp(curvePhase, 0.0f, 1.0f);

        const float shifted = wrapPhase01(curvePhase - phaseOffset);
        if (isLastEndpoint && shifted < 1e-4f)
            return 1.0f;
        return shifted;
    }

    static juce::Point<float> nodeToScreen(const juce::Rectangle<float>& plot,
                                           const CurveData& curve,
                                           std::size_t idx,
                                           float phaseOffset) noexcept
    {
        const auto& n = curve.nodes[idx];
        const bool isLast = (idx + 1 == curve.numNodes);
        const float sx = mapCurvePhaseToScreenX(n.x, isLast, phaseOffset);
        return {
            plot.getX() + sx * plot.getWidth(),
            plot.getBottom() - std::clamp(n.y, 0.0f, 1.0f) * plot.getHeight()
        };
    }

    static juce::Point<float> tensionHandleToScreen(const juce::Rectangle<float>& plot,
                                                    const CurveNode& a,
                                                    const CurveNode& b,
                                                    float phaseOffset) noexcept
    {
        const float midX = 0.5f * (a.x + b.x);
        const float midY = evaluateSegment(a, b, midX);
        const float sx = mapCurvePhaseToScreenX(midX, false, phaseOffset);
        return {
            plot.getX() + sx * plot.getWidth(),
            plot.getBottom() - std::clamp(midY, 0.0f, 1.0f) * plot.getHeight()
        };
    }

    static int findHitNode(const juce::Rectangle<float>& plot,
                           const CurveData& curve,
                           float phaseOffset,
                           juce::Point<float> mousePos) noexcept
    {
        constexpr float kHitRadius = 11.0f;
        int bestIdx = -1;
        float bestDist = kHitRadius;

        for (std::size_t i = 0; i < curve.numNodes; ++i)
        {
            const float d = nodeToScreen(plot, curve, i, phaseOffset).getDistanceFrom(mousePos);
            if (d <= bestDist)
            {
                bestDist = d;
                bestIdx = static_cast<int>(i);
            }
        }
        return bestIdx;
    }

    static int findHitTension(const juce::Rectangle<float>& plot,
                              const CurveData& curve,
                              float phaseOffset,
                              juce::Point<float> mousePos) noexcept
    {
        constexpr float kHitRadius = 10.0f;
        int bestSeg = -1;
        float bestDist = kHitRadius;

        for (std::size_t seg = 0; seg + 1 < curve.numNodes; ++seg)
        {
            const auto& a = curve.nodes[seg];
            const auto& b = curve.nodes[seg + 1];
            if (!segmentHasTensionHandle(a, b))
                continue;

            const float d = tensionHandleToScreen(plot, a, b, phaseOffset).getDistanceFrom(mousePos);
            if (d <= bestDist)
            {
                bestDist = d;
                bestSeg = static_cast<int>(seg);
            }
        }
        return bestSeg;
    }

    void updateHover(juce::Point<float> mousePos)
    {
        if (dragMode != DragMode::None)
            return;

        const auto plot = getPlotArea();
        const float phaseOffset = proc.getAPVTS().getRawParameterValue(ParamIDs::phaseOffset)->load() * 0.01f;
        const CurveData current = proc.getActiveCurveSnapshot();

        const int hitNode = findHitNode(plot, current, phaseOffset, mousePos);
        if (hitNode >= 0)
        {
            hoverKind = HoverKind::Node;
            hoverIndex = hitNode;
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            return;
        }

        const int hitTension = findHitTension(plot, current, phaseOffset, mousePos);
        if (hitTension >= 0)
        {
            hoverKind = HoverKind::Tension;
            hoverIndex = hitTension;
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            return;
        }

        hoverKind = HoverKind::None;
        hoverIndex = -1;
        setMouseCursor(plot.contains(mousePos) ? juce::MouseCursor::LeftRightResizeCursor
                                               : juce::MouseCursor::NormalCursor);
    }

    void deleteNodeAt(const CurveData& current, std::size_t idxToRemove)
    {
        CurveData next{};
        next.numNodes = 0;
        for (std::size_t i = 0; i < current.numNodes; ++i)
        {
            if (i != idxToRemove)
                next.nodes[next.numNodes++] = current.nodes[i];
        }
        sanitizeCurveData(next);
        commitCustomCurve(next);
    }

    void commitCustomCurve(const CurveData& data)
    {
        proc.setCustomCurve(data);

        // Automatically switch curve parameter to "Custom" if currently on a factory preset
        if (auto* param = proc.getAPVTS().getParameter(ParamIDs::curve))
        {
            const int curIdx = static_cast<int>(std::lround(
                proc.getAPVTS().getRawParameterValue(ParamIDs::curve)->load()));
            if (curIdx != kCustomCurveIndex)
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(kCustomCurveIndex)));
                param->endChangeGesture();
            }
        }

        if (onCustomCurveEdited)
            onCustomCurveEdited();
    }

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

    DragMode dragMode = DragMode::None;
    HoverKind hoverKind = HoverKind::None;
    int activeIndex = -1;
    int hoverIndex = -1;

    CurveData editingCurve{};
    juce::Point<float> dragStartPos{};
    float dragStartNodeX = 0.0f;
    float dragStartNodeY = 0.0f;
    float dragStartTension = 0.0f;
    float dragStartPhase = 0.0f;
};

} // namespace duckstart::ui

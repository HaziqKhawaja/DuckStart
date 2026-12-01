#include "PluginEditor.h"

namespace
{
void configureRotaryKnob(juce::Slider& slider,
                         juce::Label& label,
                         const juce::String& suffix,
                         bool bipolar = false,
                         bool accentOrange = false)
{
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
    slider.setTextValueSuffix(suffix);
    slider.setColour(juce::Slider::textBoxTextColourId, duckstart::ui::Palette::textPrimary);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.getProperties().set("bipolar", bipolar);
    slider.getProperties().set("accentOrange", accentOrange);

    label.setJustificationType(juce::Justification::centred);
    label.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    label.setColour(juce::Label::textColourId, duckstart::ui::Palette::textMuted);
}
} // namespace

DuckStartAudioProcessorEditor::DuckStartAudioProcessorEditor(DuckStartAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      oscilloscope(p)
{
    setLookAndFeel(&lookAndFeel);

    oscilloscope.onCustomCurveEdited = [this]
    {
        if (auto& customBtn = curveButtons[static_cast<std::size_t>(duckstart::kCustomCurveIndex)])
            customBtn->repaint();
    };
    addAndMakeVisible(oscilloscope);

    auto& apvts = audioProcessor.getAPVTS();

    // Trigger mode buttons
    const std::array<const char*, 3> trigLabels = {"SYNC", "MIDI", "AUDIO"};
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = triggerButtons[static_cast<std::size_t>(i)];
        btn.setButtonText(trigLabels[static_cast<std::size_t>(i)]);
        btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        if (i == 2)
            btn.getProperties().set("accentOrange", true);
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter(ParamIDs::triggerMode))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible(btn);
    }

    // Loop length buttons
    const std::array<const char*, 4> loopLabels = {"1/8", "1/4", "1/2", "1 BAR"};
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = loopButtons[static_cast<std::size_t>(i)];
        btn.setButtonText(loopLabels[static_cast<std::size_t>(i)]);
        btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter(ParamIDs::loopLength))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible(btn);
    }

    // Kick Ghost toggle
    kickGhostButton.setClickingTogglesState(true);
    kickGhostButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    kickGhostButton.getProperties().set("accentOrange", true);
    addAndMakeVisible(kickGhostButton);
    kickGhostAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, ParamIDs::showKickGhost, kickGhostButton);

    // Big Mix knob
    configureRotaryKnob(mixSlider, mixLabel, "%", false, false);
    mixLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    mixLabel.setColour(juce::Label::textColourId, duckstart::ui::Palette::textPrimary);
    addAndMakeVisible(mixSlider);
    addAndMakeVisible(mixLabel);
    mixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::mix, mixSlider);

    // Band Split card controls
    bandSplitTitle.setJustificationType(juce::Justification::centredLeft);
    bandSplitTitle.setFont(juce::Font(juce::FontOptions(10.0f).withStyle("Bold")));
    bandSplitTitle.setColour(juce::Label::textColourId, duckstart::ui::Palette::textMuted);
    addAndMakeVisible(bandSplitTitle);

    const std::array<const char*, 3> splitLabels = {"OFF", "LOW", "HIGH"};
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = bandSplitButtons[static_cast<std::size_t>(i)];
        btn.setButtonText(splitLabels[static_cast<std::size_t>(i)]);
        btn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter(ParamIDs::bandSplitMode))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible(btn);
    }

    configureRotaryKnob(splitFreqSlider, splitFreqLabel, " Hz", false, false);
    splitFreqSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 68, 16);
    splitFreqSlider.setNumDecimalPlacesToDisplay(0);
    addAndMakeVisible(splitFreqSlider);
    addAndMakeVisible(splitFreqLabel);
    splitFreqAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::bandSplitFreq, splitFreqSlider);

    // Secondary knobs
    configureRotaryKnob(phaseSlider, phaseLabel, "%", true, false);
    addAndMakeVisible(phaseSlider);
    addAndMakeVisible(phaseLabel);
    phaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::phaseOffset, phaseSlider);

    configureRotaryKnob(thresholdSlider, thresholdLabel, " dB", false, true);
    addAndMakeVisible(thresholdSlider);
    addAndMakeVisible(thresholdLabel);
    thresholdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::audioThreshold, thresholdSlider);

    configureRotaryKnob(outputSlider, outputLabel, " dB", true, false);
    addAndMakeVisible(outputSlider);
    addAndMakeVisible(outputLabel);
    outputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::outputGain, outputSlider);

    // Bottom curve thumbnails: 8 factory presets + 9th Custom curve
    for (int i = 0; i < duckstart::kTotalCurveChoices; ++i)
    {
        std::unique_ptr<duckstart::ui::CurveThumbnailButton> btn;
        if (i < duckstart::kNumCurvePresets)
        {
            btn = std::make_unique<duckstart::ui::CurveThumbnailButton>(i);
        }
        else
        {
            btn = std::make_unique<duckstart::ui::CurveThumbnailButton>([this]
            {
                return audioProcessor.getCustomCurveSnapshot();
            });
        }

        btn->onClick = [this, i]
        {
            if (auto* param = audioProcessor.getAPVTS().getParameter(ParamIDs::curve))
            {
                param->beginChangeGesture();
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(i)));
                param->endChangeGesture();
            }
        };
        addAndMakeVisible(*btn);
        curveButtons[static_cast<std::size_t>(i)] = std::move(btn);
    }

    apvts.addParameterListener(ParamIDs::triggerMode, this);
    apvts.addParameterListener(ParamIDs::loopLength, this);
    apvts.addParameterListener(ParamIDs::curve, this);
    apvts.addParameterListener(ParamIDs::bandSplitMode, this);

    syncSegmentedButtonsFromState();
    updateContextualStates();

    // Must be called after all child components are initialized
    setResizable(true, true);
    setResizeLimits(760, 480, 1280, 800);
    setSize(860, 540);
}

DuckStartAudioProcessorEditor::~DuckStartAudioProcessorEditor()
{
    auto& apvts = audioProcessor.getAPVTS();
    apvts.removeParameterListener(ParamIDs::triggerMode, this);
    apvts.removeParameterListener(ParamIDs::loopLength, this);
    apvts.removeParameterListener(ParamIDs::curve, this);
    apvts.removeParameterListener(ParamIDs::bandSplitMode, this);
    setLookAndFeel(nullptr);
}

void DuckStartAudioProcessorEditor::parameterChanged(const juce::String&, float)
{
    juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<DuckStartAudioProcessorEditor>(this)]
    {
        if (safeThis != nullptr)
        {
            safeThis->syncSegmentedButtonsFromState();
            safeThis->updateContextualStates();
        }
    });
}

void DuckStartAudioProcessorEditor::syncSegmentedButtonsFromState()
{
    auto& apvts = audioProcessor.getAPVTS();

    const int trigIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::triggerMode)->load()));
    for (int i = 0; i < 3; ++i)
        triggerButtons[static_cast<std::size_t>(i)].setToggleState(i == trigIdx, juce::dontSendNotification);

    const int loopIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::loopLength)->load()));
    for (int i = 0; i < 4; ++i)
        loopButtons[static_cast<std::size_t>(i)].setToggleState(i == loopIdx, juce::dontSendNotification);

    const int splitIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::bandSplitMode)->load()));
    for (int i = 0; i < 3; ++i)
        bandSplitButtons[static_cast<std::size_t>(i)].setToggleState(i == splitIdx, juce::dontSendNotification);

    const int curveIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::curve)->load()));
    for (int i = 0; i < duckstart::kTotalCurveChoices; ++i)
    {
        if (auto& btn = curveButtons[static_cast<std::size_t>(i)])
            btn->setToggleState(i == curveIdx, juce::dontSendNotification);
    }
}

void DuckStartAudioProcessorEditor::updateContextualStates()
{
    auto& apvts = audioProcessor.getAPVTS();

    const int trigIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::triggerMode)->load()));
    const bool audioMode = (trigIdx == 2);
    thresholdSlider.setEnabled(audioMode);
    thresholdSlider.setAlpha(audioMode ? 1.0f : 0.42f);
    thresholdLabel.setAlpha(audioMode ? 1.0f : 0.45f);

    const int splitIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::bandSplitMode)->load()));
    const bool splitActive = (splitIdx != 0);
    splitFreqSlider.setEnabled(splitActive);
    splitFreqSlider.setAlpha(splitActive ? 1.0f : 0.42f);
    splitFreqLabel.setAlpha(splitActive ? 1.0f : 0.45f);
}

void DuckStartAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(duckstart::ui::Palette::bgDark);

    // Header bar background
    const auto headerArea = getLocalBounds().removeFromTop(54).toFloat();
    g.setColour(duckstart::ui::Palette::panelBg);
    g.fillRect(headerArea);
    g.setColour(duckstart::ui::Palette::border);
    g.drawHorizontalLine(static_cast<int>(headerArea.getBottom()), 0.0f, static_cast<float>(getWidth()));

    // Brand mark
    g.setFont(juce::Font(juce::FontOptions(19.0f).withStyle("Bold")));
    g.setColour(duckstart::ui::Palette::textPrimary);
    g.drawText("DUCK", 18, 12, 62, 30, juce::Justification::left);

    g.setColour(duckstart::ui::Palette::accentCyan);
    g.drawText("START", 73, 12, 74, 30, juce::Justification::left);

    // Band Split card container
    if (!bandSplitCardBounds.isEmpty())
    {
        const auto card = bandSplitCardBounds.toFloat();
        g.setColour(duckstart::ui::Palette::panelBg);
        g.fillRoundedRectangle(card, 8.0f);
        g.setColour(duckstart::ui::Palette::border);
        g.drawRoundedRectangle(card, 8.0f, 1.0f);
    }
}

void DuckStartAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    // 1. Header bar (54px)
    auto header = area.removeFromTop(54).reduced(14, 11);
    header.removeFromLeft(148); // brand space

    // Trigger mode group
    auto trigGroup = header.removeFromLeft(184);
    const int trigW = (trigGroup.getWidth() - 8) / 3;
    for (int i = 0; i < 3; ++i)
    {
        triggerButtons[static_cast<std::size_t>(i)].setBounds(trigGroup.removeFromLeft(trigW));
        trigGroup.removeFromLeft(4);
    }

    header.removeFromLeft(14);

    // Loop length group
    auto loopGroup = header.removeFromLeft(228);
    const int loopW = (loopGroup.getWidth() - 12) / 4;
    for (int i = 0; i < 4; ++i)
    {
        loopButtons[static_cast<std::size_t>(i)].setBounds(loopGroup.removeFromLeft(loopW));
        loopGroup.removeFromLeft(4);
    }

    // Kick ghost toggle aligned right
    kickGhostButton.setBounds(header.removeFromRight(106));

    // 2. Main content area
    area.reduce(14, 12);

    // Bottom preset + Custom curve strip (82px)
    auto bottomBar = area.removeFromBottom(82);
    area.removeFromBottom(10);

    const int gap = 6;
    const int thumbW = (bottomBar.getWidth() - gap * (duckstart::kTotalCurveChoices - 1)) / duckstart::kTotalCurveChoices;
    for (int i = 0; i < duckstart::kTotalCurveChoices; ++i)
    {
        auto cell = bottomBar.removeFromLeft(thumbW);
        if (auto& btn = curveButtons[static_cast<std::size_t>(i)])
            btn->setBounds(cell);
        bottomBar.removeFromLeft(gap);
    }

    // Right control column (236px)
    auto rightCol = area.removeFromRight(236);
    area.removeFromRight(12);

    // Center oscilloscope
    oscilloscope.setBounds(area);

    // Big Mix knob on top (~42% of right column height)
    const int totalRightH = rightCol.getHeight();
    auto mixArea = rightCol.removeFromTop(static_cast<int>(static_cast<float>(totalRightH) * 0.42f));
    mixLabel.setBounds(mixArea.removeFromTop(18));
    mixSlider.setBounds(mixArea.reduced(24, 0));

    rightCol.removeFromTop(6);

    // Middle Band Split card (~27% of right column height, minimum 90px)
    const int splitCardH = std::max(88, static_cast<int>(static_cast<float>(totalRightH) * 0.27f));
    bandSplitCardBounds = rightCol.removeFromTop(splitCardH);
    auto splitInner = bandSplitCardBounds.reduced(8, 6);

    auto freqBox = splitInner.removeFromRight(84);
    splitInner.removeFromRight(6);

    splitFreqLabel.setBounds(freqBox.removeFromTop(14));
    splitFreqSlider.setBounds(freqBox);

    bandSplitTitle.setBounds(splitInner.removeFromTop(16));
    splitInner.removeFromTop(6);

    auto splitBtnRow = splitInner.removeFromTop(26);
    const int splitBtnW = (splitBtnRow.getWidth() - 8) / 3;
    for (int i = 0; i < 3; ++i)
    {
        bandSplitButtons[static_cast<std::size_t>(i)].setBounds(splitBtnRow.removeFromLeft(splitBtnW));
        splitBtnRow.removeFromLeft(4);
    }

    rightCol.removeFromTop(8);

    // Bottom three secondary knobs across bottom of right column
    const int subKnobW = rightCol.getWidth() / 3;
    auto placeSmallKnob = [](juce::Rectangle<int> box, juce::Label& lbl, juce::Slider& sld)
    {
        lbl.setBounds(box.removeFromTop(16));
        sld.setBounds(box);
    };

    placeSmallKnob(rightCol.removeFromLeft(subKnobW), phaseLabel, phaseSlider);
    placeSmallKnob(rightCol.removeFromLeft(subKnobW), thresholdLabel, thresholdSlider);
    placeSmallKnob(rightCol, outputLabel, outputSlider);
}

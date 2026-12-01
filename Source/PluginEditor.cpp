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
    label.setFont(juce::Font(juce::FontOptions(11.0f).withStyle("Bold")));
    label.setColour(juce::Label::textColourId, duckstart::ui::Palette::textMuted);
}
} // namespace

DuckStartAudioProcessorEditor::DuckStartAudioProcessorEditor(DuckStartAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      oscilloscope(p)
{
    setLookAndFeel(&lookAndFeel);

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

    // Rotary knobs
    configureRotaryKnob(mixSlider, mixLabel, "%", false, false);
    mixLabel.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    mixLabel.setColour(juce::Label::textColourId, duckstart::ui::Palette::textPrimary);
    addAndMakeVisible(mixSlider);
    addAndMakeVisible(mixLabel);
    mixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, ParamIDs::mix, mixSlider);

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

    // Preset curve thumbnails
    for (int i = 0; i < duckstart::kNumCurvePresets; ++i)
    {
        auto btn = std::make_unique<duckstart::ui::CurveThumbnailButton>(i);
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

    syncSegmentedButtonsFromState();
    updateThresholdState();

    // Must be called after all child components are initialized
    setResizable(true, true);
    setResizeLimits(700, 440, 1200, 760);
    setSize(800, 500);
}

DuckStartAudioProcessorEditor::~DuckStartAudioProcessorEditor()
{
    auto& apvts = audioProcessor.getAPVTS();
    apvts.removeParameterListener(ParamIDs::triggerMode, this);
    apvts.removeParameterListener(ParamIDs::loopLength, this);
    apvts.removeParameterListener(ParamIDs::curve, this);
    setLookAndFeel(nullptr);
}

void DuckStartAudioProcessorEditor::parameterChanged(const juce::String&, float)
{
    juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<DuckStartAudioProcessorEditor>(this)]
    {
        if (safeThis != nullptr)
        {
            safeThis->syncSegmentedButtonsFromState();
            safeThis->updateThresholdState();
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

    const int curveIdx = static_cast<int>(std::lround(apvts.getRawParameterValue(ParamIDs::curve)->load()));
    for (int i = 0; i < duckstart::kNumCurvePresets; ++i)
        curveButtons[static_cast<std::size_t>(i)]->setToggleState(i == curveIdx, juce::dontSendNotification);
}

void DuckStartAudioProcessorEditor::updateThresholdState()
{
    const int trigIdx = static_cast<int>(std::lround(
        audioProcessor.getAPVTS().getRawParameterValue(ParamIDs::triggerMode)->load()));
    const bool audioMode = (trigIdx == 2);
    thresholdSlider.setEnabled(audioMode);
    thresholdSlider.setAlpha(audioMode ? 1.0f : 0.42f);
    thresholdLabel.setAlpha(audioMode ? 1.0f : 0.45f);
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
    kickGhostButton.setBounds(header.removeFromRight(104));

    // 2. Main content area
    area.reduce(14, 12);

    // Bottom preset curve strip (80px)
    auto bottomBar = area.removeFromBottom(82);
    area.removeFromBottom(10);

    const int gap = 6;
    const int thumbW = (bottomBar.getWidth() - gap * (duckstart::kNumCurvePresets - 1)) / duckstart::kNumCurvePresets;
    for (int i = 0; i < duckstart::kNumCurvePresets; ++i)
    {
        auto cell = bottomBar.removeFromLeft(thumbW);
        if (auto& btn = curveButtons[static_cast<std::size_t>(i)])
            btn->setBounds(cell);
        bottomBar.removeFromLeft(gap);
    }

    // Right control column (210px)
    auto rightCol = area.removeFromRight(216);
    area.removeFromRight(12);

    // Center oscilloscope
    oscilloscope.setBounds(area);

    // Big Mix knob on top of right column
    auto mixArea = rightCol.removeFromTop(static_cast<int>(static_cast<float>(rightCol.getHeight()) * 0.56f));
    mixLabel.setBounds(mixArea.removeFromTop(18));
    mixSlider.setBounds(mixArea.reduced(18, 0));

    rightCol.removeFromTop(6);

    // Three secondary knobs across bottom of right column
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

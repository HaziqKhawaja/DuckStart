#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "ui/CurveThumbnailButton.h"
#include "ui/LookAndFeel.h"
#include "ui/OscilloscopeView.h"

#include <array>
#include <memory>

class DuckStartAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit DuckStartAudioProcessorEditor(DuckStartAudioProcessor&);
    ~DuckStartAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void syncSegmentedButtonsFromState();
    void updateContextualStates();

    DuckStartAudioProcessor& audioProcessor;
    duckstart::ui::DuckLookAndFeel lookAndFeel;

    // Oscilloscope centerpiece (with interactive draggable curve nodes & tension handles)
    duckstart::ui::OscilloscopeView oscilloscope;

    // Trigger mode selector (Sync | MIDI | Audio)
    std::array<juce::TextButton, 3> triggerButtons;

    // Loop length selector (1/8 | 1/4 | 1/2 | 1 Bar)
    std::array<juce::TextButton, 4> loopButtons;

    // Kick Ghost overlay toggle
    juce::TextButton kickGhostButton{"KICK GHOST"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> kickGhostAttachment;

    // Right-column Big Mix knob
    juce::Slider mixSlider;
    juce::Label mixLabel{"", "MIX"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAttachment;

    // Right-column Band Split card (Off | Low | High + Crossover Frequency knob)
    juce::Rectangle<int> bandSplitCardBounds;
    juce::Label bandSplitTitle{"", "BAND SPLIT (24 dB/OCT)"};
    std::array<juce::TextButton, 3> bandSplitButtons;
    juce::Slider splitFreqSlider;
    juce::Label splitFreqLabel{"", "CROSSOVER"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> splitFreqAttachment;

    // Right-column secondary knobs (Phase Offset + SC Threshold + Output Gain)
    juce::Slider phaseSlider;
    juce::Label phaseLabel{"", "PHASE"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> phaseAttachment;

    juce::Slider thresholdSlider;
    juce::Label thresholdLabel{"", "SC THRESH"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thresholdAttachment;

    juce::Slider outputSlider;
    juce::Label outputLabel{"", "OUTPUT"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment;

    // Bottom 8 preset curves + 9th live Custom curve thumbnail
    std::array<std::unique_ptr<duckstart::ui::CurveThumbnailButton>, duckstart::kTotalCurveChoices> curveButtons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DuckStartAudioProcessorEditor)
};

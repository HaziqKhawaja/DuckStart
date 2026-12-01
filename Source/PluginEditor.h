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
    void updateThresholdState();

    DuckStartAudioProcessor& audioProcessor;
    duckstart::ui::DuckLookAndFeel lookAndFeel;

    // Oscilloscope centerpiece
    duckstart::ui::OscilloscopeView oscilloscope;

    // Trigger mode selector (Sync | MIDI | Audio)
    std::array<juce::TextButton, 3> triggerButtons;

    // Loop length selector (1/8 | 1/4 | 1/2 | 1 Bar)
    std::array<juce::TextButton, 4> loopButtons;

    // Kick Ghost overlay toggle
    juce::TextButton kickGhostButton{"KICK GHOST"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> kickGhostAttachment;

    // Right-column knobs (Big Mix + Phase Offset + SC Threshold + Output Gain)
    juce::Slider mixSlider;
    juce::Label mixLabel{"", "MIX"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAttachment;

    juce::Slider phaseSlider;
    juce::Label phaseLabel{"", "PHASE"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> phaseAttachment;

    juce::Slider thresholdSlider;
    juce::Label thresholdLabel{"", "SC THRESH"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thresholdAttachment;

    juce::Slider outputSlider;
    juce::Label outputLabel{"", "OUTPUT"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment;

    // Bottom 8 visual preset curve thumbnails
    std::array<std::unique_ptr<duckstart::ui::CurveThumbnailButton>, duckstart::kNumCurvePresets> curveButtons;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DuckStartAudioProcessorEditor)
};

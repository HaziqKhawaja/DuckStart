#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/DuckCurve.h"
#include "dsp/DuckEngine.h"
#include "dsp/OscilloscopeBuffer.h"

namespace ParamIDs
{
inline constexpr const char* mix            = "mix";
inline constexpr const char* curve          = "curve";
inline constexpr const char* triggerMode    = "triggerMode";
inline constexpr const char* loopLength     = "loopLength";
inline constexpr const char* phaseOffset    = "phaseOffset";
inline constexpr const char* audioThreshold = "audioThreshold";
inline constexpr const char* outputGain     = "outputGain";
inline constexpr const char* showKickGhost  = "showKickGhost";
inline constexpr const char* bandSplitMode  = "bandSplitMode";
inline constexpr const char* bandSplitFreq  = "bandSplitFreq";
} // namespace ParamIDs

class DuckStartAudioProcessor final : public juce::AudioProcessor
{
public:
    DuckStartAudioProcessor();
    ~DuckStartAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    const duckstart::OscilloscopeBuffer& getOscilloscopeBuffer() const noexcept { return scopeBuffer; }

    // Thread-safe custom curve access for UI & persistence
    duckstart::CurveData getCustomCurveSnapshot() const noexcept { return customCurveStore.loadSnapshot(); }
    uint32_t getCustomCurveVersion() const noexcept { return customCurveStore.getVersion(); }
    void setCustomCurve(const duckstart::CurveData& data);

    /** Returns the active curve's nodes (either the selected preset or the live custom curve). */
    duckstart::CurveData getActiveCurveSnapshot() const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts;
    duckstart::DuckEngine engine;
    duckstart::OscilloscopeBuffer scopeBuffer;

    // Lock-free custom curve transfer from UI/state thread to audio thread
    duckstart::AtomicCurveStore customCurveStore;
    duckstart::CurveData audioThreadCustomCurve = duckstart::makePresetCurve(0);
    uint32_t audioThreadCustomCurveSeq = 0;

    // Cached atomic parameter pointers (safe to read on audio thread)
    std::atomic<float>* mixParam            = nullptr;
    std::atomic<float>* curveParam          = nullptr;
    std::atomic<float>* triggerModeParam    = nullptr;
    std::atomic<float>* loopLengthParam     = nullptr;
    std::atomic<float>* phaseOffsetParam    = nullptr;
    std::atomic<float>* audioThresholdParam = nullptr;
    std::atomic<float>* outputGainParam     = nullptr;
    std::atomic<float>* bandSplitModeParam  = nullptr;
    std::atomic<float>* bandSplitFreqParam  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DuckStartAudioProcessor)
};

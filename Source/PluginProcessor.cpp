#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <array>

DuckStartAudioProcessor::DuckStartAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "DuckStartState", createParameterLayout())
{
    mixParam            = apvts.getRawParameterValue(ParamIDs::mix);
    curveParam          = apvts.getRawParameterValue(ParamIDs::curve);
    triggerModeParam    = apvts.getRawParameterValue(ParamIDs::triggerMode);
    loopLengthParam     = apvts.getRawParameterValue(ParamIDs::loopLength);
    phaseOffsetParam    = apvts.getRawParameterValue(ParamIDs::phaseOffset);
    audioThresholdParam = apvts.getRawParameterValue(ParamIDs::audioThreshold);
    outputGainParam     = apvts.getRawParameterValue(ParamIDs::outputGain);
    bandSplitModeParam  = apvts.getRawParameterValue(ParamIDs::bandSplitMode);
    bandSplitFreqParam  = apvts.getRawParameterValue(ParamIDs::bandSplitFreq);

    customCurveStore.tryLoadIfNewer(audioThreadCustomCurve, audioThreadCustomCurveSeq);
}

juce::AudioProcessorValueTreeState::ParameterLayout DuckStartAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIDs::mix, 1},
        "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        75.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    juce::StringArray curveNames;
    for (int i = 0; i < duckstart::kNumCurvePresets; ++i)
        curveNames.add(juce::String(duckstart::kCurvePresets[static_cast<std::size_t>(i)].name.data(),
                                    duckstart::kCurvePresets[static_cast<std::size_t>(i)].name.size()));
    curveNames.add("Custom");

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIDs::curve, 1},
        "Curve",
        curveNames,
        0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIDs::triggerMode, 1},
        "Trigger Mode",
        juce::StringArray{"Sync", "MIDI", "Audio"},
        0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIDs::loopLength, 1},
        "Loop Length",
        juce::StringArray{"1/8", "1/4", "1/2", "1 Bar"},
        1));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIDs::phaseOffset, 1},
        "Phase Offset",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIDs::audioThreshold, 1},
        "SC Threshold",
        juce::NormalisableRange<float>(-48.0f, 0.0f, 0.1f),
        -18.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIDs::outputGain, 1},
        "Output Gain",
        juce::NormalisableRange<float>(-12.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ParamIDs::showKickGhost, 1},
        "Kick Ghost",
        true));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ParamIDs::bandSplitMode, 1},
        "Band Split",
        juce::StringArray{"Off", "Low", "High"},
        0));

    juce::NormalisableRange<float> splitFreqRange(40.0f, 4000.0f, 1.0f);
    splitFreqRange.setSkewForCentre(250.0f);
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ParamIDs::bandSplitFreq, 1},
        "Split Freq",
        splitFreqRange,
        200.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    return {params.begin(), params.end()};
}

void DuckStartAudioProcessor::setCustomCurve(const duckstart::CurveData& data)
{
    customCurveStore.store(data);
}

duckstart::CurveData DuckStartAudioProcessor::getActiveCurveSnapshot() const noexcept
{
    const int idx = static_cast<int>(std::lround(curveParam->load(std::memory_order_relaxed)));
    if (idx == duckstart::kCustomCurveIndex)
        return customCurveStore.loadSnapshot();
    return duckstart::makePresetCurve(idx);
}

void DuckStartAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engine.prepare(sampleRate, samplesPerBlock);
    scopeBuffer.clear();
}

void DuckStartAudioProcessor::releaseResources()
{
    engine.reset();
}

bool DuckStartAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != mainOut)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto scIn = layouts.getChannelSet(true, 1);
        if (!scIn.isDisabled()
            && scIn != juce::AudioChannelSet::mono()
            && scIn != juce::AudioChannelSet::stereo())
        {
            return false;
        }
    }

    return true;
}

void DuckStartAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    auto mainOutBus = getBusBuffer(buffer, false, 0);

    // Clear any extra output channels beyond input channels
    for (int ch = mainBus.getNumChannels(); ch < mainOutBus.getNumChannels(); ++ch)
        mainOutBus.clear(ch, 0, numSamples);

    // Gather main audio channel pointers (stack-allocated, zero heap allocations)
    constexpr int kMaxChannels = 8;
    std::array<float*, kMaxChannels> mainPtrs{};
    const int numMainChannels = std::min(mainOutBus.getNumChannels(), kMaxChannels);
    for (int ch = 0; ch < numMainChannels; ++ch)
        mainPtrs[static_cast<std::size_t>(ch)] = mainOutBus.getWritePointer(ch);

    // Gather optional sidechain channel pointers
    std::array<const float*, kMaxChannels> scPtrs{};
    int numScChannels = 0;
    if (getBusCount(true) > 1)
    {
        if (auto* scBusObj = getBus(true, 1); scBusObj != nullptr && scBusObj->isEnabled())
        {
            auto scBus = getBusBuffer(buffer, true, 1);
            numScChannels = std::min(scBus.getNumChannels(), kMaxChannels);
            for (int ch = 0; ch < numScChannels; ++ch)
                scPtrs[static_cast<std::size_t>(ch)] = scBus.getReadPointer(ch);
        }
    }

    // Gather MIDI trigger events (stack-allocated, zero heap allocations)
    constexpr std::size_t kMaxMidiEvents = 256;
    std::array<duckstart::MidiTriggerEvent, kMaxMidiEvents> midiEvents{};
    std::size_t numMidiEvents = 0;
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn() && numMidiEvents < kMaxMidiEvents)
        {
            midiEvents[numMidiEvents++] = duckstart::MidiTriggerEvent{
                std::clamp(metadata.samplePosition, 0, numSamples - 1),
                true
            };
        }
    }

    // Read host transport / tempo
    duckstart::HostTiming timing;
    if (auto* playHead = getPlayHead())
    {
        if (const auto pos = playHead->getPosition())
        {
            if (const auto bpmOpt = pos->getBpm(); bpmOpt.hasValue() && *bpmOpt > 1.0)
                timing.bpm = *bpmOpt;
            timing.isPlaying = pos->getIsPlaying();
            if (const auto ppqOpt = pos->getPpqPosition(); ppqOpt.hasValue())
            {
                timing.ppqPosition = *ppqOpt;
                timing.hasPpq = true;
            }
        }
    }

    // Refresh custom curve snapshot lock-free when updated on UI/state thread
    customCurveStore.tryLoadIfNewer(audioThreadCustomCurve, audioThreadCustomCurveSeq);

    // Build engine parameter snapshot
    duckstart::EngineParams params;
    params.mix = mixParam->load(std::memory_order_relaxed) * 0.01f;
    params.curveIndex = static_cast<int>(std::lround(curveParam->load(std::memory_order_relaxed)));
    params.triggerMode = static_cast<duckstart::TriggerMode>(
        static_cast<int>(std::lround(triggerModeParam->load(std::memory_order_relaxed))));
    params.loopLength = static_cast<duckstart::LoopLength>(
        static_cast<int>(std::lround(loopLengthParam->load(std::memory_order_relaxed))));
    params.phaseOffset = phaseOffsetParam->load(std::memory_order_relaxed) * 0.01f;
    params.audioThresholdDb = audioThresholdParam->load(std::memory_order_relaxed);
    params.outputGainDb = outputGainParam->load(std::memory_order_relaxed);
    params.bandSplitMode = static_cast<duckstart::BandSplitMode>(
        static_cast<int>(std::lround(bandSplitModeParam->load(std::memory_order_relaxed))));
    params.bandSplitFreqHz = bandSplitFreqParam->load(std::memory_order_relaxed);

    engine.process(mainPtrs.data(),
                   numMainChannels,
                   numScChannels > 0 ? scPtrs.data() : nullptr,
                   numScChannels,
                   numSamples,
                   params,
                   timing,
                   midiEvents.data(),
                   numMidiEvents,
                   &scopeBuffer,
                   &audioThreadCustomCurve);
}

juce::AudioProcessorEditor* DuckStartAudioProcessor::createEditor()
{
    return new DuckStartAudioProcessorEditor(*this);
}

void DuckStartAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        const auto customCurve = customCurveStore.loadSnapshot();
        auto* curveEl = xml->createNewChildElement("CustomCurve");
        for (std::size_t i = 0; i < customCurve.numNodes; ++i)
        {
            auto* nodeEl = curveEl->createNewChildElement("Node");
            nodeEl->setAttribute("x", static_cast<double>(customCurve.nodes[i].x));
            nodeEl->setAttribute("y", static_cast<double>(customCurve.nodes[i].y));
            nodeEl->setAttribute("tension", static_cast<double>(customCurve.nodes[i].tension));
        }

        copyXmlToBinary(*xml, destData);
    }
}

void DuckStartAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName(apvts.state.getType()))
        {
            if (const auto* curveEl = xml->getChildByName("CustomCurve"))
            {
                duckstart::CurveData loaded{};
                loaded.numNodes = 0;
                for (const auto* nodeEl : curveEl->getChildWithTagNameIterator("Node"))
                {
                    if (loaded.numNodes >= duckstart::kMaxCurveNodes)
                        break;
                    duckstart::CurveNode n{};
                    n.x = static_cast<float>(nodeEl->getDoubleAttribute("x", 0.0));
                    n.y = static_cast<float>(nodeEl->getDoubleAttribute("y", 1.0));
                    n.tension = static_cast<float>(nodeEl->getDoubleAttribute("tension", 0.0));
                    loaded.nodes[loaded.numNodes++] = n;
                }
                if (loaded.numNodes >= 2)
                    customCurveStore.store(loaded);
            }

            // Strip CustomCurve before handing XML to APVTS ValueTree so APVTS state stays clean
            auto apvtsXml = std::make_unique<juce::XmlElement>(*xml);
            if (auto* curveChild = apvtsXml->getChildByName("CustomCurve"))
                apvtsXml->removeChildElement(curveChild, true);

            apvts.replaceState(juce::ValueTree::fromXml(*apvtsXml));
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DuckStartAudioProcessor();
}

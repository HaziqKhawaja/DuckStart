#include "DuckEngine.h"

#include <algorithm>
#include <cmath>

namespace duckstart
{

float DuckEngine::dbToLinear(float db) noexcept
{
    return std::pow(10.0f, db * 0.05f);
}

float DuckEngine::computeOnePoleCoeff(double sr, double timeMs) noexcept
{
    if (sr <= 0.0 || timeMs <= 0.0)
        return 1.0f;
    const double tauSamples = (timeMs * 0.001) * sr;
    return static_cast<float>(1.0 - std::exp(-1.0 / std::max(1.0, tauSamples)));
}

void DuckEngine::prepare(double newSampleRate, int /*maxBlockSize*/) noexcept
{
    sampleRate = (newSampleRate > 0.0) ? newSampleRate : 48000.0;

    paramSmoothCoeff = computeOnePoleCoeff(sampleRate, 8.0);
    // Fast anti-click gain smoothing (~1.2 ms down prevents pops on beat wrap/retrigger;
    // ~0.4 ms up keeps snappy attack curves crisp)
    gainDownSmoothCoeff = computeOnePoleCoeff(sampleRate, 1.2);
    gainUpSmoothCoeff = computeOnePoleCoeff(sampleRate, 0.4);
    scReleaseCoeff = computeOnePoleCoeff(sampleRate, 18.0);
    retriggerHoldoffSamples = std::max(1, static_cast<int>(sampleRate * 0.035)); // 35 ms holdoff

    crossover.prepare(sampleRate);
    reset();
}

void DuckEngine::reset() noexcept
{
    freeRunningPhase = 0.0;
    oneShotPhase = 0.0;
    lastCyclePhase = 0.0;
    oneShotActive = false;

    scEnvelope = 0.0f;
    retriggerCooldownSamples = 0;
    audioTriggerArmed = true;

    crossover.reset();
    smoothedSplitActive = 0.0f;
    smoothedDuckLow = 1.0f;
    smoothedDuckHigh = 0.0f;
    crossoverWasBypassed = true;

    smoothedGain = 1.0f;
    triggerCount = 0;
}

void DuckEngine::process(float* const* mainChannels,
                         int numMainChannels,
                         const float* const* sidechainChannels,
                         int numSidechainChannels,
                         int numSamples,
                         const EngineParams& params,
                         const HostTiming& timing,
                         const MidiTriggerEvent* midiEvents,
                         std::size_t numMidiEvents,
                         OscilloscopeBuffer* scope,
                         const CurveData* customCurve) noexcept
{
    if (numSamples <= 0)
        return;

    const double bpm = std::clamp((std::isfinite(timing.bpm) && timing.bpm > 1.0) ? timing.bpm : 128.0,
                                  20.0, 400.0);
    const double beatsPerSecond = bpm / 60.0;
    const double beatsPerCycle = loopLengthToBeats(params.loopLength);
    const double cyclesPerSample = beatsPerSecond / (sampleRate * beatsPerCycle);

    const float targetMix = std::clamp(params.mix, 0.0f, 1.0f);
    const float targetPhaseOffset = std::clamp(params.phaseOffset, -0.5f, 0.5f);
    const float targetOutputGain = dbToLinear(std::clamp(params.outputGainDb, -12.0f, 6.0f));
    const float audioThreshLinear = dbToLinear(std::clamp(params.audioThresholdDb, -48.0f, 0.0f));
    const float audioRearmLinear = audioThreshLinear * 0.5f;

    const bool useCustom = (params.curveIndex == kCustomCurveIndex && customCurve != nullptr && customCurve->numNodes >= 2);

    const float targetSplitActive = (params.bandSplitMode != BandSplitMode::Off) ? 1.0f : 0.0f;
    const float targetDuckLow = (params.bandSplitMode == BandSplitMode::DuckLow) ? 1.0f : 0.0f;
    const float targetDuckHigh = (params.bandSplitMode == BandSplitMode::DuckHigh) ? 1.0f : 0.0f;

    if (params.bandSplitMode != BandSplitMode::Off && crossoverWasBypassed)
    {
        crossover.reset();
        crossover.snapFrequency(params.bandSplitFreqHz);
        smoothedDuckLow = targetDuckLow;
        smoothedDuckHigh = targetDuckHigh;
        crossoverWasBypassed = false;
    }
    else
    {
        crossover.setTargetFrequency(params.bandSplitFreqHz);
    }

    if (params.triggerMode != lastTriggerMode)
    {
        oneShotActive = false;
        oneShotPhase = 0.0;
        retriggerCooldownSamples = 0;
        audioTriggerArmed = true;
        lastTriggerMode = params.triggerMode;
    }

    const int maxHoldoffForCycle = std::max(1, static_cast<int>(0.25 / std::max(1e-9, cyclesPerSample)));
    const int effectiveHoldoff = std::min(retriggerHoldoffSamples, maxHoldoffForCycle);

    const bool hasSidechain = (sidechainChannels != nullptr && numSidechainChannels > 0);
    std::size_t midiIdx = 0;
    float blockScPeak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        // Smooth parameters per sample
        smoothedMix += paramSmoothCoeff * (targetMix - smoothedMix);
        smoothedPhaseOffset += paramSmoothCoeff * (targetPhaseOffset - smoothedPhaseOffset);
        smoothedOutputGain += paramSmoothCoeff * (targetOutputGain - smoothedOutputGain);
        smoothedSplitActive += paramSmoothCoeff * (targetSplitActive - smoothedSplitActive);
        if (params.bandSplitMode != BandSplitMode::Off)
        {
            smoothedDuckLow += paramSmoothCoeff * (targetDuckLow - smoothedDuckLow);
            smoothedDuckHigh += paramSmoothCoeff * (targetDuckHigh - smoothedDuckHigh);
        }

        const bool runCrossover = (params.bandSplitMode != BandSplitMode::Off) || (smoothedSplitActive > 1e-4f);
        if (runCrossover)
            crossover.advanceSample();
        else
            crossoverWasBypassed = true;

        // Compute sidechain peak for this sample (used for Audio trigger AND kick ghost scope)
        float scAbs = 0.0f;
        if (hasSidechain)
        {
            for (int ch = 0; ch < numSidechainChannels; ++ch)
            {
                if (sidechainChannels[ch] != nullptr)
                {
                    const float s = std::abs(sidechainChannels[ch][i]);
                    if (std::isfinite(s) && s > scAbs)
                        scAbs = s;
                }
            }
        }
        blockScPeak = std::max(blockScPeak, scAbs);

        // Fast-attack, smooth-release sidechain envelope
        if (scAbs > scEnvelope)
            scEnvelope = scAbs;
        else
            scEnvelope += scReleaseCoeff * (scAbs - scEnvelope);

        // Consume MIDI events at this exact sample offset
        bool midiNoteTriggered = false;
        while (midiEvents != nullptr && midiIdx < numMidiEvents && midiEvents[midiIdx].sampleOffset <= i)
        {
            if (midiEvents[midiIdx].isNoteOn)
                midiNoteTriggered = true;
            ++midiIdx;
        }

        // Determine cycle phase and whether ducking envelope is active
        double cyclePhase = 0.0;
        bool envActive = false;

        if (params.triggerMode == TriggerMode::Sync)
        {
            envActive = true;
            if (timing.isPlaying && timing.hasPpq && std::isfinite(timing.ppqPosition))
            {
                const double samplePpq = timing.ppqPosition + static_cast<double>(i) * (beatsPerSecond / sampleRate);
                cyclePhase = static_cast<double>(wrapPhase01(static_cast<float>(samplePpq / beatsPerCycle)));
                freeRunningPhase = cyclePhase;
            }
            else
            {
                cyclePhase = freeRunningPhase;
                freeRunningPhase += cyclesPerSample;
                if (freeRunningPhase >= 1.0)
                    freeRunningPhase -= std::floor(freeRunningPhase);
            }
        }
        else if (params.triggerMode == TriggerMode::Midi)
        {
            if (midiNoteTriggered)
            {
                oneShotActive = true;
                oneShotPhase = 0.0;
                ++triggerCount;
                if (scope != nullptr)
                    scope->notifyTriggered();
            }

            if (oneShotActive)
            {
                envActive = true;
                cyclePhase = oneShotPhase;
                oneShotPhase += cyclesPerSample;
                if (oneShotPhase >= 1.0)
                {
                    oneShotActive = false;
                    oneShotPhase = 0.0;
                }
            }
            else
            {
                cyclePhase = freeRunningPhase;
                freeRunningPhase += cyclesPerSample;
                if (freeRunningPhase >= 1.0)
                    freeRunningPhase -= std::floor(freeRunningPhase);
            }
        }
        else // TriggerMode::Audio
        {
            if (retriggerCooldownSamples > 0)
                --retriggerCooldownSamples;

            if (!audioTriggerArmed && scEnvelope < audioRearmLinear)
                audioTriggerArmed = true;

            if (hasSidechain && audioTriggerArmed && retriggerCooldownSamples == 0 && scAbs >= audioThreshLinear)
            {
                oneShotActive = true;
                oneShotPhase = 0.0;
                retriggerCooldownSamples = effectiveHoldoff;
                audioTriggerArmed = false;
                ++triggerCount;
                if (scope != nullptr)
                    scope->notifyTriggered();
            }

            if (oneShotActive)
            {
                envActive = true;
                cyclePhase = oneShotPhase;
                oneShotPhase += cyclesPerSample;
                if (oneShotPhase >= 1.0)
                {
                    oneShotActive = false;
                    oneShotPhase = 0.0;
                }
            }
            else
            {
                cyclePhase = freeRunningPhase;
                freeRunningPhase += cyclesPerSample;
                if (freeRunningPhase >= 1.0)
                    freeRunningPhase -= std::floor(freeRunningPhase);
            }
        }

        lastCyclePhase = cyclePhase;

        // Evaluate ducking curve
        float targetGain = 1.0f;
        if (envActive)
        {
            const float evalPhase = wrapPhase01(static_cast<float>(cyclePhase) + smoothedPhaseOffset);
            const float curveVal = useCustom ? evaluateCurveData(*customCurve, evalPhase)
                                             : evaluateCurve(params.curveIndex, evalPhase);
            targetGain = 1.0f - smoothedMix * (1.0f - curveVal);
        }

        // Click-free gain slew
        const float slewCoeff = (targetGain < smoothedGain) ? gainDownSmoothCoeff : gainUpSmoothCoeff;
        smoothedGain += slewCoeff * (targetGain - smoothedGain);

        const float lowBandGain = 1.0f + smoothedDuckLow * (smoothedGain - 1.0f);
        const float highBandGain = 1.0f + smoothedDuckHigh * (smoothedGain - 1.0f);

        // Apply gain (full-band or LR4 band-split) to main channels & collect scope peaks
        float dryAbs = 0.0f;
        float wetAbs = 0.0f;
        if (mainChannels != nullptr)
        {
            for (int ch = 0; ch < numMainChannels; ++ch)
            {
                if (mainChannels[ch] != nullptr)
                {
                    float sample = mainChannels[ch][i];
                    if (!std::isfinite(sample))
                        sample = 0.0f;

                    float duckedSample = sample * smoothedGain;
                    if (runCrossover)
                    {
                        float low = 0.0f;
                        float high = 0.0f;
                        crossover.processSample(ch, sample, low, high);
                        const float splitSample = low * lowBandGain + high * highBandGain;
                        duckedSample += smoothedSplitActive * (splitSample - duckedSample);
                    }

                    const float outSample = duckedSample * smoothedOutputGain;
                    mainChannels[ch][i] = outSample;

                    dryAbs = std::max(dryAbs, std::abs(sample));
                    wetAbs = std::max(wetAbs, std::abs(outSample));
                }
            }
        }

        if (scope != nullptr)
        {
            scope->recordSample(static_cast<float>(cyclePhase),
                                dryAbs,
                                wetAbs,
                                scAbs,
                                smoothedGain,
                                envActive);
        }
    }

    if (scope != nullptr)
    {
        scope->publishBlockStats(blockScPeak, bpm);
    }
}

} // namespace duckstart

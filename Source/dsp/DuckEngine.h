#pragma once

#include "BandSplitCrossover.h"
#include "DuckCurve.h"
#include "OscilloscopeBuffer.h"

#include <cstddef>
#include <cstdint>

namespace duckstart
{

enum class TriggerMode : int
{
    Sync = 0,
    Midi = 1,
    Audio = 2
};

enum class LoopLength : int
{
    Eighth = 0,  // 1/8 note (0.5 beats)
    Quarter = 1, // 1/4 note (1.0 beat)
    Half = 2,    // 1/2 note (2.0 beats)
    OneBar = 3   // 1 bar    (4.0 beats)
};

enum class BandSplitMode : int
{
    Off = 0,     // Full-band ducking
    DuckLow = 1, // Duck below crossover frequency, leave highs untouched
    DuckHigh = 2 // Duck above crossover frequency, leave lows untouched
};

inline double loopLengthToBeats(LoopLength len) noexcept
{
    switch (len)
    {
        case LoopLength::Eighth:  return 0.5;
        case LoopLength::Quarter: return 1.0;
        case LoopLength::Half:    return 2.0;
        case LoopLength::OneBar:  return 4.0;
    }
    return 1.0;
}

struct HostTiming
{
    double bpm = 128.0;
    double ppqPosition = 0.0;
    bool isPlaying = false;
    bool hasPpq = false;
};

struct MidiTriggerEvent
{
    int sampleOffset = 0;
    bool isNoteOn = true;
};

struct EngineParams
{
    float mix = 0.75f;                              // [0.0, 1.0]
    int curveIndex = 0;                             // [0, kNumCurvePresets - 1] or kCustomCurveIndex
    TriggerMode triggerMode = TriggerMode::Sync;
    LoopLength loopLength = LoopLength::Quarter;
    float phaseOffset = 0.0f;                       // [-0.5, 0.5]
    float audioThresholdDb = -18.0f;                // [-48.0, 0.0]
    float outputGainDb = 0.0f;                      // [-12.0, 6.0]
    BandSplitMode bandSplitMode = BandSplitMode::Off;
    float bandSplitFreqHz = 200.0f;                 // [40.0, 4000.0]
};

/**
 * Pure C++ real-time ducking DSP engine (zero heap allocations in process()).
 */
class DuckEngine
{
public:
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    /**
     * Process an audio block in-place on mainChannels.
     * sidechainChannels may be nullptr (or numSidechainChannels == 0) if no sidechain bus is routed.
     * midiEvents must be sorted by ascending sampleOffset.
     * customCurve is evaluated whenever params.curveIndex == kCustomCurveIndex (and non-null).
     */
    void process(float* const* mainChannels,
                 int numMainChannels,
                 const float* const* sidechainChannels,
                 int numSidechainChannels,
                 int numSamples,
                 const EngineParams& params,
                 const HostTiming& timing,
                 const MidiTriggerEvent* midiEvents,
                 std::size_t numMidiEvents,
                 OscilloscopeBuffer* scope = nullptr,
                 const CurveData* customCurve = nullptr) noexcept;

    // Inspection helpers for unit tests
    double getCurrentPhase() const noexcept { return lastCyclePhase; }
    float getCurrentGain() const noexcept { return smoothedGain; }
    bool isOneShotActive() const noexcept { return oneShotActive; }
    uint64_t getTriggerCount() const noexcept { return triggerCount; }

private:
    static float dbToLinear(float db) noexcept;
    static float computeOnePoleCoeff(double sampleRate, double timeMs) noexcept;

    double sampleRate = 48000.0;

    // Timing state
    double freeRunningPhase = 0.0;
    double oneShotPhase = 0.0;
    double lastCyclePhase = 0.0;
    bool oneShotActive = false;
    TriggerMode lastTriggerMode = TriggerMode::Sync;

    // Audio sidechain detector state
    float scEnvelope = 0.0f;
    float scReleaseCoeff = 0.0f;
    int retriggerCooldownSamples = 0;
    int retriggerHoldoffSamples = 0;
    bool audioTriggerArmed = true;

    // Band Split 24 dB/oct Linkwitz-Riley crossover
    BandSplitCrossover crossover;
    float smoothedSplitActive = 0.0f;
    float smoothedDuckLow = 1.0f;
    float smoothedDuckHigh = 0.0f;
    bool crossoverWasBypassed = true;

    // Smoothers (anti-click & zipper-free parameters)
    float smoothedMix = 0.75f;
    float smoothedPhaseOffset = 0.0f;
    float smoothedOutputGain = 1.0f;
    float smoothedGain = 1.0f;

    float paramSmoothCoeff = 0.0f;
    float gainDownSmoothCoeff = 0.0f;
    float gainUpSmoothCoeff = 0.0f;

    uint64_t triggerCount = 0;
};

} // namespace duckstart

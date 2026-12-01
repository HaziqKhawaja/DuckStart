#include "dsp/DuckCurve.h"
#include "dsp/DuckEngine.h"
#include "dsp/OscilloscopeBuffer.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

int gFailures = 0;

void check(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << message << "\n";
        ++gFailures;
    }
}

void testCurveBoundsAndSanity()
{
    for (int preset = 0; preset < duckstart::kNumCurvePresets; ++preset)
    {
        for (int i = 0; i <= 1000; ++i)
        {
            const float p = static_cast<float>(i) / 1000.0f;
            const float v = duckstart::evaluateCurve(preset, p);
            check(std::isfinite(v), "Curve value must be finite");
            check(v >= 0.0f && v <= 1.0f, "Curve value must stay in [0, 1]");
        }
        // End of cycle should recover to 1.0
        check(std::abs(duckstart::evaluateCurve(preset, 1.0f) - 1.0f) < 1e-4f,
              "Curve preset should end at unity gain");
    }

    // Wrap helper checks
    check(std::abs(duckstart::wrapPhase01(-0.25f) - 0.75f) < 1e-5f, "wrapPhase01 handles negative phase");
    check(std::abs(duckstart::wrapPhase01(2.3f) - 0.3f) < 1e-5f, "wrapPhase01 handles >1 phase");
    check(duckstart::wrapPhase01(std::numeric_limits<float>::quiet_NaN()) == 0.0f, "wrapPhase01 guards NaN");
}

void testSyncModeMixAndTiming()
{
    duckstart::DuckEngine engine;
    const double sr = 48000.0;
    engine.prepare(sr, 512);

    // 1. Mix = 0% passes unity DC cleanly once smoother settles
    {
        std::vector<float> left(4096, 1.0f), right(4096, 1.0f);
        float* chans[2] = {left.data(), right.data()};
        duckstart::EngineParams params;
        params.mix = 0.0f;
        params.curveIndex = 0;
        params.triggerMode = duckstart::TriggerMode::Sync;

        duckstart::HostTiming timing{120.0, 0.0, true, true};
        engine.process(chans, 2, nullptr, 0, 4096, params, timing, nullptr, 0);

        check(std::abs(left.back() - 1.0f) < 1e-3f, "Mix=0% should output unity gain");
    }

    // 2. Mix = 100% ducks deeply near beat 0 and recovers near beat end
    {
        engine.reset();
        const int block = 24000; // 0.5 sec = exactly 1 beat at 120 BPM
        std::vector<float> left(block, 1.0f), right(block, 1.0f);
        float* chans[2] = {left.data(), right.data()};

        duckstart::EngineParams params;
        params.mix = 1.0f;
        params.curveIndex = 0; // Classic: 0.0 floor up to 0.14, recovers to 1.0 by 0.82
        params.triggerMode = duckstart::TriggerMode::Sync;
        params.loopLength = duckstart::LoopLength::Quarter;

        duckstart::HostTiming timing{120.0, 0.0, true, true};
        engine.process(chans, 2, nullptr, 0, block, params, timing, nullptr, 0);

        // At phase ~0.10 (sample 2400) should be deeply ducked
        check(left[2400] < 0.05f, "Classic curve at phase 0.10 should be deeply ducked");
        // At phase ~0.95 (sample 22800) should be back at unity
        check(left[22800] > 0.98f, "Classic curve at phase 0.95 should recover to unity");

        // Anti-click check: max sample-to-sample jump should be bounded
        float maxDelta = 0.0f;
        for (int i = 1; i < block; ++i)
            maxDelta = std::max(maxDelta, std::abs(left[i] - left[i - 1]));
        check(maxDelta < 0.05f, "Anti-click slew should bound per-sample gain jumps");
    }
}

void testMidiTriggerMode()
{
    duckstart::DuckEngine engine;
    const double sr = 48000.0;
    engine.prepare(sr, 512);

    duckstart::EngineParams params;
    params.mix = 1.0f;
    params.curveIndex = 1; // Tight: recovers by 0.46
    params.triggerMode = duckstart::TriggerMode::Midi;
    params.loopLength = duckstart::LoopLength::Quarter;

    duckstart::HostTiming timing{120.0, 0.0, true, true};

    // Process idle block with no MIDI -> stays at unity
    {
        std::vector<float> buf(2048, 1.0f);
        float* chans[1] = {buf.data()};
        engine.process(chans, 1, nullptr, 0, 2048, params, timing, nullptr, 0);
        check(buf.back() > 0.99f, "MIDI mode stays at unity before NoteOn");
        check(engine.getTriggerCount() == 0, "No triggers before NoteOn");
    }

    // Trigger NoteOn at sample 100
    {
        const int n = 26000; // slightly > 1 beat at 120 BPM (24000 samples)
        std::vector<float> buf(n, 1.0f);
        float* chans[1] = {buf.data()};
        duckstart::MidiTriggerEvent ev{100, true};

        engine.process(chans, 1, nullptr, 0, n, params, timing, &ev, 1);

        check(engine.getTriggerCount() == 1, "MIDI NoteOn increments trigger count");
        check(buf[95] > 0.99f, "Audio before MIDI sample offset stays unity");
        check(buf[1000] < 0.1f, "Audio shortly after MIDI NoteOn is ducked");
        check(buf[25000] > 0.99f, "Audio returns to unity after one-shot finishes");
        check(!engine.isOneShotActive(), "One-shot deactivates after cycle ends");
    }
}

void testAudioSidechainAndGhostScope()
{
    duckstart::DuckEngine engine;
    duckstart::OscilloscopeBuffer scope;
    const double sr = 48000.0;
    engine.prepare(sr, 512);

    duckstart::EngineParams params;
    params.mix = 1.0f;
    params.curveIndex = 0;
    params.triggerMode = duckstart::TriggerMode::Audio;
    params.loopLength = duckstart::LoopLength::Quarter;
    params.audioThresholdDb = -12.0f; // ~0.251 linear

    duckstart::HostTiming timing{120.0, 0.0, true, true};

    // 1. Quiet sidechain (-30 dB ~ 0.031) should NOT trigger
    {
        std::vector<float> mainBuf(4096, 1.0f);
        std::vector<float> scBuf(4096, 0.03f);
        float* mainCh[1] = {mainBuf.data()};
        const float* scCh[1] = {scBuf.data()};

        engine.process(mainCh, 1, scCh, 1, 4096, params, timing, nullptr, 0, &scope);
        check(engine.getTriggerCount() == 0, "Sub-threshold sidechain must not trigger");
        check(mainBuf.back() > 0.99f, "Main audio unaffected below sidechain threshold");
    }

    // 2. Kick burst (0.85 amplitude for 500 samples) triggers exactly ONCE and populates ghost scope
    {
        const int n = 8000;
        std::vector<float> mainBuf(n, 1.0f);
        std::vector<float> scBuf(n, 0.0f);
        for (int i = 200; i < 700; ++i)
            scBuf[static_cast<std::size_t>(i)] = 0.85f * std::exp(-static_cast<float>(i - 200) / 180.0f);

        float* mainCh[1] = {mainBuf.data()};
        const float* scCh[1] = {scBuf.data()};

        engine.process(mainCh, 1, scCh, 1, n, params, timing, nullptr, 0, &scope);

        check(engine.getTriggerCount() == 1, "Single kick burst should trigger once (holdoff prevents double trigger)");
        check(mainBuf[1500] < 0.1f, "Audio sidechain kick should duck main signal");

        const auto snap = scope.takeSnapshot();
        float maxScBin = 0.0f;
        for (float v : snap.sidechainPeaks)
            maxScBin = std::max(maxScBin, v);
        check(maxScBin > 0.7f, "OscilloscopeBuffer should capture sidechain kick ghost waveform");
    }
}

void testOddBlockSizesAndNanSafety()
{
    duckstart::DuckEngine engine;
    engine.prepare(96000.0, 2048);

    duckstart::EngineParams params;
    params.mix = 0.85f;
    params.curveIndex = 3;
    params.triggerMode = duckstart::TriggerMode::Sync;
    duckstart::HostTiming timing{140.0, 1.25, true, true};

    const int sizes[] = {1, 7, 13, 64, 513, 2048};
    for (int sz : sizes)
    {
        std::vector<float> left(static_cast<std::size_t>(sz), 0.5f);
        if (sz > 0)
            left[0] = std::numeric_limits<float>::quiet_NaN();
        float* chans[1] = {left.data()};

        engine.process(chans, 1, nullptr, 0, sz, params, timing, nullptr, 0);
        for (float s : left)
            check(std::isfinite(s), "Output must remain finite even on NaN input and odd block sizes");
    }
}

} // namespace

int main()
{
    testCurveBoundsAndSanity();
    testSyncModeMixAndTiming();
    testMidiTriggerMode();
    testAudioSidechainAndGhostScope();
    testOddBlockSizesAndNanSafety();

    if (gFailures == 0)
    {
        std::cout << "All DuckStart DSP tests PASSED.\n";
        return 0;
    }

    std::cerr << gFailures << " DuckStart DSP test(s) FAILED.\n";
    return 1;
}

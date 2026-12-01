#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace duckstart
{

/**
 * Lock-free phase-synchronized oscilloscope buffer.
 * Audio thread writes peaks per phase bin [0, kNumBins); UI thread snapshots at 60 FPS.
 */
class OscilloscopeBuffer
{
public:
    static constexpr int kNumBins = 512;

    struct Snapshot
    {
        std::array<float, kNumBins> dryPeaks{};
        std::array<float, kNumBins> wetPeaks{};
        std::array<float, kNumBins> sidechainPeaks{};
        float playheadPhase = 0.0f;
        float currentGain = 1.0f;
        float sidechainMeter = 0.0f;
        uint32_t triggerCounter = 0;
        bool envelopeActive = false;
        double bpm = 128.0;
    };

    OscilloscopeBuffer()
    {
        clear();
    }

    void clear() noexcept
    {
        for (int i = 0; i < kNumBins; ++i)
        {
            dryBins[static_cast<std::size_t>(i)].store(0.0f, std::memory_order_relaxed);
            wetBins[static_cast<std::size_t>(i)].store(0.0f, std::memory_order_relaxed);
            scBins[static_cast<std::size_t>(i)].store(0.0f, std::memory_order_relaxed);
        }
        playheadPhase.store(0.0f, std::memory_order_relaxed);
        currentGain.store(1.0f, std::memory_order_relaxed);
        sidechainMeter.store(0.0f, std::memory_order_relaxed);
        envelopeActive.store(false, std::memory_order_relaxed);
        lastBin = -1;
        accDry = 0.0f;
        accWet = 0.0f;
        accSc = 0.0f;
    }

    // Called exclusively on the audio thread
    void recordSample(float phase01,
                      float dryAbs,
                      float wetAbs,
                      float sidechainAbs,
                      float gainApplied,
                      bool isActive) noexcept
    {
        const float clampedPhase = std::clamp(phase01, 0.0f, 0.99999f);
        const int bin = std::clamp(static_cast<int>(clampedPhase * static_cast<float>(kNumBins)),
                                   0, kNumBins - 1);

        if (lastBin < 0)
        {
            lastBin = bin;
        }
        else if (bin != lastBin)
        {
            // Commit accumulated peak for lastBin
            const auto idx = static_cast<std::size_t>(lastBin);
            dryBins[idx].store(accDry, std::memory_order_relaxed);
            wetBins[idx].store(accWet, std::memory_order_relaxed);
            scBins[idx].store(accSc, std::memory_order_relaxed);

            // Fill any skipped bins smoothly (bounded to avoid huge loops on transport jumps)
            const int forwardDist = (bin - lastBin + kNumBins) % kNumBins;
            if (forwardDist > 1 && forwardDist < 32)
            {
                for (int step = 1; step < forwardDist; ++step)
                {
                    const auto fillIdx = static_cast<std::size_t>((lastBin + step) % kNumBins);
                    dryBins[fillIdx].store(accDry, std::memory_order_relaxed);
                    wetBins[fillIdx].store(accWet, std::memory_order_relaxed);
                    scBins[fillIdx].store(accSc, std::memory_order_relaxed);
                }
            }

            accDry = 0.0f;
            accWet = 0.0f;
            accSc = 0.0f;
            lastBin = bin;
        }

        accDry = std::max(accDry, std::min(dryAbs, 1.5f));
        accWet = std::max(accWet, std::min(wetAbs, 1.5f));
        accSc  = std::max(accSc,  std::min(sidechainAbs, 1.5f));

        // Continuously expose the active bin so slow tempo sweeps remain ultra-responsive
        const auto curIdx = static_cast<std::size_t>(bin);
        dryBins[curIdx].store(accDry, std::memory_order_relaxed);
        wetBins[curIdx].store(accWet, std::memory_order_relaxed);
        scBins[curIdx].store(accSc, std::memory_order_relaxed);

        playheadPhase.store(clampedPhase, std::memory_order_relaxed);
        currentGain.store(gainApplied, std::memory_order_relaxed);
        envelopeActive.store(isActive, std::memory_order_relaxed);
    }

    void publishBlockStats(float scMeterLevel, double hostBpm) noexcept
    {
        sidechainMeter.store(scMeterLevel, std::memory_order_relaxed);
        bpm.store(hostBpm, std::memory_order_relaxed);
    }

    void notifyTriggered() noexcept
    {
        triggerCounter.fetch_add(1u, std::memory_order_relaxed);
    }

    // Called exclusively on the UI thread
    Snapshot takeSnapshot() const noexcept
    {
        Snapshot s;
        for (int i = 0; i < kNumBins; ++i)
        {
            const auto idx = static_cast<std::size_t>(i);
            s.dryPeaks[idx] = dryBins[idx].load(std::memory_order_relaxed);
            s.wetPeaks[idx] = wetBins[idx].load(std::memory_order_relaxed);
            s.sidechainPeaks[idx] = scBins[idx].load(std::memory_order_relaxed);
        }
        s.playheadPhase = playheadPhase.load(std::memory_order_relaxed);
        s.currentGain = currentGain.load(std::memory_order_relaxed);
        s.sidechainMeter = sidechainMeter.load(std::memory_order_relaxed);
        s.triggerCounter = triggerCounter.load(std::memory_order_relaxed);
        s.envelopeActive = envelopeActive.load(std::memory_order_relaxed);
        s.bpm = bpm.load(std::memory_order_relaxed);
        return s;
    }

private:
    std::array<std::atomic<float>, kNumBins> dryBins;
    std::array<std::atomic<float>, kNumBins> wetBins;
    std::array<std::atomic<float>, kNumBins> scBins;

    std::atomic<float> playheadPhase{0.0f};
    std::atomic<float> currentGain{1.0f};
    std::atomic<float> sidechainMeter{0.0f};
    std::atomic<uint32_t> triggerCounter{0u};
    std::atomic<bool> envelopeActive{false};
    std::atomic<double> bpm{128.0};

    // Audio-thread-only accumulators
    int lastBin = -1;
    float accDry = 0.0f;
    float accWet = 0.0f;
    float accSc = 0.0f;
};

} // namespace duckstart

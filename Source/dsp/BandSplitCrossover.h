#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace duckstart
{

/**
 * Phase-coherent 24 dB/oct Linkwitz-Riley (LR4) crossover built from
 * Cytomic / Zavalishin TPT Butterworth State Variable Filters.
 *
 * Properties:
 * - Zero heap allocations (real-time safe)
 * - Exact unity-magnitude all-pass sum (LP4 + HP4 = 0 dB ripple across spectrum)
 * - Smooth per-sample frequency modulation without clicks or instability
 */
class BandSplitCrossover
{
public:
    static constexpr int kMaxChannels = 8;

    void prepare(double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 0.0) ? newSampleRate : 48000.0;
        const double tauSamples = 0.008 * sampleRate; // 8 ms smooth frequency glide
        gSmoothCoeff = static_cast<float>(1.0 - std::exp(-1.0 / std::max(1.0, tauSamples)));

        targetG = computeG(currentFreqHz);
        smoothedG = targetG;
        updateCoeffs(smoothedG);
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : channels)
            ch = ChannelState{};
    }

    void setTargetFrequency(float freqHz) noexcept
    {
        const float maxFreq = static_cast<float>(sampleRate * 0.42);
        currentFreqHz = std::clamp(std::isfinite(freqHz) ? freqHz : 200.0f, 20.0f, std::max(25.0f, maxFreq));
        targetG = computeG(currentFreqHz);
    }

    void snapFrequency(float freqHz) noexcept
    {
        setTargetFrequency(freqHz);
        smoothedG = targetG;
        updateCoeffs(smoothedG);
    }

    /** Advance per-sample smoothed crossover coefficients once per sample frame. */
    void advanceSample() noexcept
    {
        if (std::abs(targetG - smoothedG) > 1e-7f)
        {
            smoothedG += gSmoothCoeff * (targetG - smoothedG);
            updateCoeffs(smoothedG);
        }
    }

    /** Split one sample of channel `ch` into phase-aligned 24 dB/oct low and high bands. */
    void processSample(int ch, float x, float& lowOut, float& highOut) noexcept
    {
        if (ch < 0 || ch >= kMaxChannels)
        {
            lowOut = x;
            highOut = 0.0f;
            return;
        }

        auto& state = channels[static_cast<std::size_t>(ch)];

        // Stage 1: shared 2nd-order Butterworth SVF produces both LP2 and HP2
        float lp1 = 0.0f;
        float hp1 = 0.0f;
        processSvf(state.stage1, x, lp1, hp1);

        // Stage 2: cascade second 2nd-order Butterworth SVF on each branch for LR4
        float unusedHp = 0.0f;
        processSvf(state.lowStage2, lp1, lowOut, unusedHp);

        float unusedLp = 0.0f;
        processSvf(state.highStage2, hp1, unusedLp, highOut);
    }

private:
    static constexpr float kButterworthK = 1.4142135623730951f; // sqrt(2)
    static constexpr double kPi = 3.14159265358979323846;

    struct SvfState
    {
        float ic1eq = 0.0f;
        float ic2eq = 0.0f;
    };

    struct ChannelState
    {
        SvfState stage1;
        SvfState lowStage2;
        SvfState highStage2;
    };

    float computeG(float freqHz) const noexcept
    {
        const double ratio = std::clamp(static_cast<double>(freqHz) / sampleRate, 1e-5, 0.45);
        return static_cast<float>(std::tan(kPi * ratio));
    }

    void updateCoeffs(float g) noexcept
    {
        a1 = 1.0f / (1.0f + g * (g + kButterworthK));
        a2 = g * a1;
        a3 = g * a2;
    }

    inline void processSvf(SvfState& s, float x, float& lp, float& hp) const noexcept
    {
        const float v3 = x - s.ic2eq;
        const float v1 = a1 * s.ic1eq + a2 * v3;
        const float v2 = s.ic2eq + a2 * s.ic1eq + a3 * v3;
        s.ic1eq = 2.0f * v1 - s.ic1eq;
        s.ic2eq = 2.0f * v2 - s.ic2eq;
        lp = v2;
        hp = x - kButterworthK * v1 - v2;
    }

    double sampleRate = 48000.0;
    float currentFreqHz = 200.0f;
    float targetG = 0.013f;
    float smoothedG = 0.013f;
    float gSmoothCoeff = 0.002f;

    float a1 = 1.0f;
    float a2 = 0.0f;
    float a3 = 0.0f;

    std::array<ChannelState, kMaxChannels> channels{};
};

} // namespace duckstart

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace duckstart
{

struct CurveNode
{
    float x = 0.0f;       // Normalized phase [0.0, 1.0]
    float y = 1.0f;       // Gain multiplier [0.0, 1.0]
    float tension = 0.0f; // > 0 concave (holds low), < 0 convex (rises fast), 0 linear
};

constexpr std::size_t kMaxCurveNodes = 16;

struct CurveData
{
    std::array<CurveNode, kMaxCurveNodes> nodes{};
    std::size_t numNodes = 0;
};

struct CurvePreset
{
    std::string_view name;
    std::array<CurveNode, 6> nodes;
    std::size_t numNodes;
};

constexpr int kNumCurvePresets = 8;
constexpr int kCustomCurveIndex = kNumCurvePresets; // 8 = Custom editable curve
constexpr int kTotalCurveChoices = kNumCurvePresets + 1;

inline constexpr std::array<CurvePreset, kNumCurvePresets> kCurvePresets = {{
    // 0: Classic Punch - balanced house/EDM duck
    {
        "Classic",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.14f, 0.00f,  0.0f},
            {0.82f, 1.00f,  1.2f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 1: Tight - short duck for punchy kicks
    {
        "Tight",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.07f, 0.00f,  0.0f},
            {0.46f, 1.00f,  0.9f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 2: Deep Chain - heavy pumping sidechain
    {
        "Deep Chain",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.26f, 0.00f,  0.0f},
            {0.94f, 1.00f,  1.8f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 3: Sub Free - long floor for 808/sub tails, crisp recovery
    {
        "Sub Free",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.34f, 0.00f,  0.0f},
            {0.68f, 0.88f,  1.4f},
            {0.88f, 1.00f, -1.2f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        5
    },
    // 4: Freeform S - smooth S-curve groove for pads/chords
    {
        "Freeform S",
        {{
            {0.00f, 0.04f,  0.0f},
            {0.42f, 0.50f,  1.5f},
            {0.88f, 1.00f, -1.5f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 5: Sharp Cut - rhythmic gate-like duck
    {
        "Sharp Cut",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.24f, 0.00f,  0.0f},
            {0.34f, 1.00f, -0.4f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 6: Gentle Pump - subtle bus glue
    {
        "Gentle",
        {{
            {0.00f, 0.25f,  0.0f},
            {0.12f, 0.25f,  0.0f},
            {0.75f, 1.00f, -0.7f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        4
    },
    // 7: Double Pump - syncopated two-hit groove
    {
        "Double",
        {{
            {0.00f, 0.00f,  0.0f},
            {0.44f, 1.00f,  1.1f},
            {0.50f, 0.15f,  0.0f},
            {0.92f, 1.00f,  1.1f},
            {1.00f, 1.00f,  0.0f},
            {1.00f, 1.00f,  0.0f},
        }},
        5
    },
}};

inline float wrapPhase01(float phase) noexcept
{
    if (!std::isfinite(phase))
        return 0.0f;
    phase = std::fmod(phase, 1.0f);
    if (phase < 0.0f)
        phase += 1.0f;
    return phase;
}

inline CurveData makePresetCurve(int presetIndex) noexcept
{
    const int idx = std::clamp(presetIndex, 0, kNumCurvePresets - 1);
    const auto& preset = kCurvePresets[static_cast<std::size_t>(idx)];
    CurveData data{};
    data.numNodes = std::min(preset.numNodes, kMaxCurveNodes);
    for (std::size_t i = 0; i < data.numNodes; ++i)
        data.nodes[i] = preset.nodes[i];
    return data;
}

inline void sanitizeCurveData(CurveData& curve) noexcept
{
    if (curve.numNodes < 2)
    {
        curve = makePresetCurve(0);
        return;
    }

    curve.numNodes = std::min(curve.numNodes, kMaxCurveNodes);

    for (std::size_t i = 0; i < curve.numNodes; ++i)
    {
        auto& n = curve.nodes[i];
        n.x = std::isfinite(n.x) ? std::clamp(n.x, 0.0f, 1.0f) : 0.0f;
        n.y = std::isfinite(n.y) ? std::clamp(n.y, 0.0f, 1.0f) : 1.0f;
        n.tension = std::isfinite(n.tension) ? std::clamp(n.tension, -6.0f, 6.0f) : 0.0f;
    }

    // Keep nodes ordered by phase
    std::stable_sort(curve.nodes.begin(),
                     curve.nodes.begin() + static_cast<std::ptrdiff_t>(curve.numNodes),
                     [](const CurveNode& a, const CurveNode& b) { return a.x < b.x; });

    // Pin endpoints to [0.0, 1.0]
    curve.nodes[0].x = 0.0f;
    curve.nodes[0].tension = 0.0f;
    curve.nodes[curve.numNodes - 1].x = 1.0f;
}

inline float evaluateSegment(const CurveNode& a, const CurveNode& b, float phase01) noexcept
{
    const float dx = b.x - a.x;
    if (dx <= 1e-6f)
        return std::clamp(b.y, 0.0f, 1.0f);

    const float t = std::clamp((phase01 - a.x) / dx, 0.0f, 1.0f);
    float shaped = t;
    const float tension = std::clamp(b.tension, -6.0f, 6.0f);
    if (tension > 1e-4f)
    {
        shaped = std::pow(t, 1.0f + tension);
    }
    else if (tension < -1e-4f)
    {
        shaped = 1.0f - std::pow(1.0f - t, 1.0f - tension);
    }

    return std::clamp(a.y + (b.y - a.y) * shaped, 0.0f, 1.0f);
}

inline float evaluateCurveData(const CurveData& curve, float phase01) noexcept
{
    const float p = std::clamp(phase01, 0.0f, 1.0f);
    const std::size_t count = std::min(curve.numNodes, kMaxCurveNodes);
    if (count < 2)
        return 1.0f;

    for (std::size_t i = 0; i + 1 < count; ++i)
    {
        const auto& a = curve.nodes[i];
        const auto& b = curve.nodes[i + 1];
        if (p <= b.x || i + 2 == count)
            return evaluateSegment(a, b, p);
    }

    return 1.0f;
}

inline float evaluateCurve(int presetIndex, float phase01) noexcept
{
    const int idx = std::clamp(presetIndex, 0, kNumCurvePresets - 1);
    const auto& preset = kCurvePresets[static_cast<std::size_t>(idx)];
    const float p = std::clamp(phase01, 0.0f, 1.0f);

    if (preset.numNodes < 2)
        return 1.0f;

    for (std::size_t i = 0; i + 1 < preset.numNodes; ++i)
    {
        const auto& a = preset.nodes[i];
        const auto& b = preset.nodes[i + 1];
        if (p <= b.x || i + 2 == preset.numNodes)
            return evaluateSegment(a, b, p);
    }

    return 1.0f;
}

/**
 * Lock-free & UB-free atomic seqlock store for passing edited Custom CurveData
 * from the UI/state thread to the real-time audio thread with zero locks or allocations.
 */
class AtomicCurveStore
{
public:
    AtomicCurveStore()
    {
        store(makePresetCurve(0));
    }

    /** Thread-safe write (serialized among non-audio writers via writeMutex). */
    void store(CurveData data)
    {
        sanitizeCurveData(data);

        std::lock_guard<std::mutex> lock(writeMutex);
        const uint32_t seq = writeSeq.load(std::memory_order_relaxed);
        writeSeq.store(seq + 1u, std::memory_order_release); // odd = write in progress

        numNodes.store(static_cast<int>(data.numNodes), std::memory_order_relaxed);
        for (std::size_t i = 0; i < data.numNodes; ++i)
        {
            nodeX[i].store(data.nodes[i].x, std::memory_order_relaxed);
            nodeY[i].store(data.nodes[i].y, std::memory_order_relaxed);
            nodeTension[i].store(data.nodes[i].tension, std::memory_order_relaxed);
        }

        writeSeq.store(seq + 2u, std::memory_order_release); // even = stable snapshot
    }

    /** Wait-free read for the audio thread: updates `cached` only when a clean newer snapshot is available. */
    bool tryLoadIfNewer(CurveData& cached, uint32_t& lastSeq) const noexcept
    {
        const uint32_t s1 = writeSeq.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u || s1 == lastSeq)
            return false;

        CurveData tmp{};
        const int count = std::clamp(numNodes.load(std::memory_order_relaxed), 2, static_cast<int>(kMaxCurveNodes));
        tmp.numNodes = static_cast<std::size_t>(count);
        for (std::size_t i = 0; i < tmp.numNodes; ++i)
        {
            tmp.nodes[i].x = nodeX[i].load(std::memory_order_relaxed);
            tmp.nodes[i].y = nodeY[i].load(std::memory_order_relaxed);
            tmp.nodes[i].tension = nodeTension[i].load(std::memory_order_relaxed);
        }

        const uint32_t s2 = writeSeq.load(std::memory_order_acquire);
        if (s1 != s2)
            return false;

        cached = tmp;
        lastSeq = s1;
        return true;
    }

    /** Blocking-free consistent snapshot for UI / state serialization threads. */
    CurveData loadSnapshot() const noexcept
    {
        CurveData out{};
        for (int attempt = 0; attempt < 64; ++attempt)
        {
            uint32_t seq = 0;
            if (tryLoadIfNewer(out, seq))
                return out;
        }
        return makePresetCurve(0);
    }

    uint32_t getVersion() const noexcept
    {
        return writeSeq.load(std::memory_order_acquire);
    }

private:
    mutable std::mutex writeMutex;
    std::atomic<uint32_t> writeSeq{0};
    std::atomic<int> numNodes{4};
    std::array<std::atomic<float>, kMaxCurveNodes> nodeX{};
    std::array<std::atomic<float>, kMaxCurveNodes> nodeY{};
    std::array<std::atomic<float>, kMaxCurveNodes> nodeTension{};
};

} // namespace duckstart

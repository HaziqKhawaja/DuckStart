#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace duckstart
{

struct CurveNode
{
    float x;       // Normalized phase [0.0, 1.0]
    float y;       // Gain multiplier [0.0, 1.0]
    float tension; // > 0 concave (holds low), < 0 convex (rises fast), 0 linear
};

struct CurvePreset
{
    std::string_view name;
    std::array<CurveNode, 6> nodes;
    std::size_t numNodes;
};

constexpr int kNumCurvePresets = 8;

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
        {
            const float dx = b.x - a.x;
            if (dx <= 1e-6f)
                return std::clamp(b.y, 0.0f, 1.0f);

            const float t = std::clamp((p - a.x) / dx, 0.0f, 1.0f);
            float shaped = t;
            const float tension = b.tension;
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
    }

    return 1.0f;
}

} // namespace duckstart

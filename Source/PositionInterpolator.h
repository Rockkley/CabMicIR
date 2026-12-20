#pragma once
#include <cstddef>
#include <vector>

namespace cabmicir {
struct PositionPoint { float x = 0.0f; float depth = 0.5f; };
struct InterpolationWeight { std::size_t index = 0; float weight = 0.0f; };

class PositionInterpolator {
public:
    static std::vector<InterpolationWeight> calculate(
        const std::vector<PositionPoint>& points,
        float x, float depth, std::size_t nearestCount = 4);
};
}

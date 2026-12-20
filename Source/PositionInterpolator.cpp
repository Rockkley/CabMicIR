#include "PositionInterpolator.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cabmicir {
std::vector<InterpolationWeight> PositionInterpolator::calculate(
    const std::vector<PositionPoint>& points, float x, float depth, std::size_t nearestCount)
{
    if (points.empty() || nearestCount == 0)
        return {};

    x = std::clamp(x, -1.0f, 1.0f);
    depth = std::clamp(depth, 0.0f, 1.0f);

    std::vector<std::pair<float, std::size_t>> distances;
    distances.reserve(points.size());

    for (std::size_t i = 0; i < points.size(); ++i) {
        const float dx = x - points[i].x;
        const float dd = depth - points[i].depth;
        const float d2 = dx * dx + dd * dd;
        if (d2 <= 1.0e-8f)
            return {{ i, 1.0f }};
        distances.emplace_back(d2, i);
    }

    std::sort(distances.begin(), distances.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });

    const auto count = std::min(nearestCount, distances.size());
    std::vector<InterpolationWeight> result;
    result.reserve(count);

    float sum = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const float weight = 1.0f / (distances[i].first + 1.0e-6f);
        result.push_back({ distances[i].second, weight });
        sum += weight;
    }

    if (sum <= 0.0f || !std::isfinite(sum))
        return {};
    for (auto& item : result)
        item.weight /= sum;
    return result;
}
}

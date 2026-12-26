#include "PositionInterpolator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <tuple>

namespace cabmicir
{
namespace
{
struct Candidate { const IRNode* node; double distanceSquared; };

bool same(double a, double b, double epsilon) { return std::abs(a - b) <= epsilon; }

void applyCurve(std::vector<IRWeight>& weights, BlendCurve curve)
{
    if (curve == BlendCurve::EqualPower)
        for (auto& item : weights)
            item.weight = std::sqrt(std::max(0.0, item.weight));

    double sum = 0.0;
    for (const auto& item : weights) sum += item.weight;
    if (sum > 0.0)
        for (auto& item : weights) item.weight /= sum;
}
}

InterpolationResult PositionInterpolator::calculate(const std::vector<IRNode>& nodes,
                                                      double x, double y,
                                                      const InterpolationOptions& options)
{
    InterpolationResult result;
    if (!std::isfinite(x) || !std::isfinite(y) || options.nearestCount == 0
        || !std::isfinite(options.idwPower) || options.idwPower < 2.0 || options.idwPower > 4.0
        || !std::isfinite(options.coordinateEpsilon) || options.coordinateEpsilon < 0.0)
        return result;

    std::vector<const IRNode*> modelNodes;
    for (const auto& node : nodes)
        if (node.enabled && !node.excludedFromInterpolation && node.micModel == options.micModel
            && std::isfinite(node.x) && std::isfinite(node.y))
            modelNodes.push_back(&node);
    if (modelNodes.empty()) return result;

    if (options.variantMode != VariantMode::Ignore)
    {
        std::vector<const IRNode*> preferred;
        for (auto* node : modelNodes)
            if (node->variant == options.variant) preferred.push_back(node);
        if (!preferred.empty()) modelNodes = std::move(preferred);
        else if (options.variantMode == VariantMode::Exact) return result;
    }

    std::vector<Candidate> candidates;
    candidates.reserve(modelNodes.size());
    for (auto* node : modelNodes)
    {
        const double dx = node->x - x;
        const double dy = node->y - y;
        candidates.push_back({node, dx * dx + dy * dy});
    }

    const auto exact = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c)
    {
        return c.distanceSquared <= options.coordinateEpsilon * options.coordinateEpsilon;
    });
    if (exact != candidates.end())
    {
        result.method = InterpolationMethod::Exact;
        result.weights.push_back({exact->node->id, 1.0});
        return result;
    }

    // Find the nearest coordinate on each side of the query to define its cell.
    double x0 = -std::numeric_limits<double>::infinity();
    double x1 = std::numeric_limits<double>::infinity();
    double y0 = -std::numeric_limits<double>::infinity();
    double y1 = std::numeric_limits<double>::infinity();
    for (const auto& c : candidates)
    {
        const auto& n = *c.node;
        if (n.x < x && n.x > x0) x0 = n.x;
        if (n.x > x && n.x < x1) x1 = n.x;
        if (n.y < y && n.y > y0) y0 = n.y;
        if (n.y > y && n.y < y1) y1 = n.y;
    }

    if (std::isfinite(x0) && std::isfinite(x1) && std::isfinite(y0) && std::isfinite(y1))
    {
        const std::array<std::pair<double, double>, 4> corners {{
            {x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}
        }};
        std::array<const IRNode*, 4> cornerNodes {};
        bool complete = true;
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            const auto found = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c)
            {
                return same(c.node->x, corners[i].first, options.coordinateEpsilon)
                    && same(c.node->y, corners[i].second, options.coordinateEpsilon);
            });
            if (found == candidates.end()) { complete = false; break; }
            cornerNodes[i] = found->node;
        }
        if (complete)
        {
            const double tx = (x - x0) / (x1 - x0);
            const double ty = (y - y0) / (y1 - y0);
            result.method = InterpolationMethod::Bilinear;
            result.weights = {
                {cornerNodes[0]->id, (1.0 - tx) * (1.0 - ty)},
                {cornerNodes[1]->id, tx * (1.0 - ty)},
                {cornerNodes[2]->id, (1.0 - tx) * ty},
                {cornerNodes[3]->id, tx * ty}
            };
            result.weights.erase(std::remove_if(result.weights.begin(), result.weights.end(),
                [](const IRWeight& w) { return w.weight <= 0.0; }), result.weights.end());
            applyCurve(result.weights, options.blendCurve);
            return result;
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
    {
        return std::tie(a.distanceSquared, a.node->id) < std::tie(b.distanceSquared, b.node->id);
    });
    const auto count = std::min<std::size_t>(options.nearestCount, candidates.size());
    double sum = 0.0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const double weight = 1.0 / std::pow(candidates[i].distanceSquared, options.idwPower * 0.5);
        result.weights.push_back({candidates[i].node->id, weight});
        sum += weight;
    }
    if (sum <= 0.0) return {};
    for (auto& item : result.weights) item.weight /= sum;
    applyCurve(result.weights, options.blendCurve);
    result.method = InterpolationMethod::IDW;
    return result;
}
} // namespace cabmicir

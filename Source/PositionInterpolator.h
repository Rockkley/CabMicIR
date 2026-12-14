#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace cabmicir
{
struct IRNode
{
    std::size_t id = 0;
    std::string micModel;
    double x = 0.0;
    double y = 0.0;
    std::string variant;
    bool enabled = true;
    bool excludedFromInterpolation = false;
};

enum class VariantMode
{
    Exact,       // Only the requested variant (including empty/default).
    Prefer,      // Requested variant first; use other variants only if necessary.
    Ignore       // Treat all variants as one coordinate set.
};

enum class BlendCurve { Linear, EqualPower };
enum class InterpolationMethod { Exact, Bilinear, IDW, NoData };

struct InterpolationOptions
{
    std::string micModel;
    std::string variant;
    VariantMode variantMode = VariantMode::Prefer;
    BlendCurve blendCurve = BlendCurve::Linear;
    unsigned nearestCount = 4;
    double idwPower = 2.0;
    double coordinateEpsilon = 1.0e-9;
};

struct IRWeight
{
    std::size_t nodeId = 0;
    double weight = 0.0;
};

struct InterpolationResult
{
    InterpolationMethod method = InterpolationMethod::NoData;
    std::vector<IRWeight> weights;
    [[nodiscard]] bool hasData() const noexcept { return !weights.empty(); }
};

class PositionInterpolator
{
public:
    [[nodiscard]] static InterpolationResult calculate(const std::vector<IRNode>& nodes,
                                                       double x, double y,
                                                       const InterpolationOptions& options);
};
} // namespace cabmicir

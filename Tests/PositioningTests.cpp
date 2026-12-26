#include "IRLibrary.h"
#include "PositionInterpolator.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <limits>
#include <string>
#include <vector>

namespace
{
int failures = 0;
void check(bool condition, const char* message)
{
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
bool near(double a, double b, double epsilon = 1.0e-8) { return std::abs(a - b) <= epsilon; }
double totalWeight(const cabmicir::InterpolationResult& result)
{
    return std::accumulate(result.weights.begin(), result.weights.end(), 0.0,
        [](double sum, const cabmicir::IRWeight& w) { return sum + w.weight; });
}
}

int main()
{
    using namespace cabmicir;
    IRLibrary library;
    const auto parsed = library.parseFilename("OD-M212-P50-DYN-57-P05-10-L.wav");
    check(parsed.has_value(), "parses example filename with -L and WAV extension");
    if (parsed)
    {
        check(parsed->ampFamily == "OD", "extracts amp family");
        check(parsed->cabinetModel == "M212", "extracts cabinet model");
        check(parsed->speakerModel == "P50", "extracts speaker model");
        check(parsed->micModel == "DYN-57", "extracts hyphenated mic model");
        check(near(parsed->x, 5.0) && near(parsed->y, 10.0), "extracts X/Y coordinates");
        check(parsed->variant == "L", "extracts optional L variant");
    }
    const auto noVariant = library.parseFilename("OD-M212-P50-DYN-57-P09-00.wav");
    check(noVariant && noVariant->variant.empty(), "parses filename without optional variant");
    check(!library.parseFilename("not-an-ir.wav"), "rejects malformed filename");
    check(library.parseFilename("/tmp/OD-M212-P50-DYN-57-P05-10-L.WAV").has_value(),
          "parses an absolute path with an uppercase WAV extension");
    check(!library.parseFilename("OD-M212-P50-DYN-57-P05-10-L.mp3"),
          "rejects non-WAV audio extensions");
    const auto overflowCoordinate = std::string("OD-M212-P50-DYN-57-P")
        + std::string(400, '9') + "-10.wav";
    check(!library.parseFilename(overflowCoordinate),
          "rejects coordinates that overflow numeric conversion");

    std::vector<IRNode> grid {
        {1, "DYN-57", 0, 0, "", true, false},
        {2, "DYN-57", 10, 0, "", true, false},
        {3, "DYN-57", 0, 10, "", true, false},
        {4, "DYN-57", 10, 10, "", true, false}
    };
    InterpolationOptions options;
    options.micModel = "DYN-57";
    options.variantMode = VariantMode::Exact;
    auto result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::Bilinear, "complete cell uses bilinear interpolation");
    check(result.weights.size() == 4 && near(totalWeight(result), 1.0), "bilinear weights normalize to one");
    for (const auto& w : result.weights) check(near(w.weight, 0.25), "center of square has equal bilinear weights");

    grid.pop_back();
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::IDW, "missing cell corner falls back to IDW");
    check(result.weights.size() == 3 && near(totalWeight(result), 1.0), "IDW weights normalize to one");

    result = PositionInterpolator::calculate(grid, 0, 0, options);
    check(result.method == InterpolationMethod::Exact && result.weights.size() == 1
          && near(result.weights.front().weight, 1.0), "exact node match has unit weight");

    grid.push_back({4, "DYN-57", 10, 10, "L", true, false});
    options.variant = "L";
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::IDW && result.weights.size() == 1,
          "Exact variant mode excludes other variants and uses available matching data");
    options.variantMode = VariantMode::Prefer;
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::Exact || result.method == InterpolationMethod::IDW,
          "Prefer mode can use selected variant when available");

    options.variantMode = VariantMode::Ignore;
    options.blendCurve = BlendCurve::EqualPower;
    options.nearestCount = 3;
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(near(totalWeight(result), 1.0), "equal-power weights are renormalized");

    options.micModel = "missing";
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::NoData && !result.hasData(), "missing mic model returns no data");

    options.micModel = "DYN-57";
    options.variantMode = VariantMode::Ignore;
    auto filteredGrid = grid;
    filteredGrid.push_back({5, "DYN-57", 5, 5, "", false, false});
    filteredGrid.push_back({6, "DYN-57", 5, 5, "", true, true});
    filteredGrid.push_back({7, "DYN-57", std::numeric_limits<double>::quiet_NaN(), 5, "", true, false});
    result = PositionInterpolator::calculate(filteredGrid, 5, 5, options);
    check(result.method != InterpolationMethod::Exact,
          "disabled, excluded, and non-finite nodes are ignored");

    result = PositionInterpolator::calculate(grid, std::numeric_limits<double>::infinity(), 5, options);
    check(result.method == InterpolationMethod::NoData, "non-finite query coordinate returns no data");
    options.coordinateEpsilon = -1.0;
    result = PositionInterpolator::calculate(grid, 5, 5, options);
    check(result.method == InterpolationMethod::NoData, "negative coordinate epsilon returns no data");

    if (failures == 0) std::cout << "All CabMicIR positioning tests passed.\n";
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

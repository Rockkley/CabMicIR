#include "PositionInterpolator.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

static bool closeEnough(float a, float b, float tolerance = 0.01f) {
    return std::abs(a - b) <= tolerance;
}

int main() {
    using cabmicir::PositionInterpolator;
    using cabmicir::PositionPoint;
    const std::vector<PositionPoint> field {
        { -1.0f, 0.0f }, { 1.0f, 0.0f }, { -1.0f, 1.0f }, { 1.0f, 1.0f }
    };

    const auto centre = PositionInterpolator::calculate(field, 0.0f, 0.5f, 4);
    assert(centre.size() == 4);
    float sum = 0.0f;
    for (const auto& item : centre) {
        assert(item.index < field.size());
        assert(item.weight >= 0.0f);
        sum += item.weight;
    }
    assert(closeEnough(sum, 1.0f));

    const auto exact = PositionInterpolator::calculate(field, -1.0f, 0.0f, 4);
    assert(exact.size() == 1 && exact.front().index == 0);
    assert(closeEnough(exact.front().weight, 1.0f));

    const auto nearestTwo = PositionInterpolator::calculate(field, 0.1f, 0.3f, 2);
    assert(nearestTwo.size() == 2);
    assert(closeEnough(nearestTwo[0].weight + nearestTwo[1].weight, 1.0f));

    assert(PositionInterpolator::calculate({}, 0.0f, 0.5f, 4).empty());
    const std::vector<PositionPoint> single { { 0.25f, 0.75f } };
    const auto only = PositionInterpolator::calculate(single, 0.0f, 0.0f, 4);
    assert(only.size() == 1 && closeEnough(only[0].weight, 1.0f));

    std::cout << "CabMicIR position interpolation tests passed.\n";
    return 0;
}

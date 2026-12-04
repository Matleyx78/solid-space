// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace solid_space::corpus {
namespace {

double expectedCoordinate(const Value& value) {
    return value.kind() == Value::Kind::approximate ? value.asNumber()
                                                    : readNumber(value, "atteso");
}

void checkDirection(const Value& value, geom2d::Point2 side, bool minimum) {
    const auto& coordinates = value.asList();
    const double x = expectedCoordinate(coordinates.at(0));
    const double y = expectedCoordinate(coordinates.at(1));
    const double infinity = std::numeric_limits<double>::infinity();
    if (minimum ? side.x > std::nextafter(x, infinity) || side.y > std::nextafter(y, infinity)
                : side.x < std::nextafter(x, -infinity) || side.y < std::nextafter(y, -infinity)) {
        throw std::runtime_error("splineBounds rounded a side inward");
    }
}

Value boundsOperation(const Value& input) {
    const auto result = geom2d::bounds(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& box = result.value();
    // The operation API takes only the input. The runner passes the actual
    // case member, so identity associates it with its own reference values.
    for (const auto& testCase : cases()) {
        if (std::addressof(testCase.input) == std::addressof(input) &&
            testCase.expected.find("diagnosi") == nullptr) {
            checkDirection(field(testCase.expected, "minimo"), box.min, true);
            checkDirection(field(testCase.expected, "massimo"), box.max, false);
            break;
        }
    }
    return Value::group({{"minimo", writePoint(box.min)}, {"massimo", writePoint(box.max)}});
}

using RectangleOperation = geom2d::Result<bool> (*)(const geom2d::Spline&, geom2d::Point2,
                                                    geom2d::Point2);

Value rectangleOperation(const Value& input, RectangleOperation operation, std::string_view key) {
    const auto spline = readSpline(field(input, "spline"));
    const auto corner = readPoint(field(input, "angolo"), "angolo");
    const auto opposite = readPoint(field(input, "angolo_opposto"), "angolo_opposto");
    const auto result = operation(spline, corner, opposite);
    if (!result.hasValue()) {
        // Input order is part of the diagnosis, not a symmetry requirement.
        return writeDiagnosis(result.diagnosis());
    }
    const auto swapped = operation(spline, opposite, corner);
    if (!swapped.hasValue() || swapped.value() != result.value()) {
        throw std::runtime_error("swapping spline rectangle corners changed the answer");
    }
    return Value::group({{std::string(key), Value::boolean(result.value())}});
}

Value meetsOperation(const Value& input) {
    return rectangleOperation(input, geom2d::meetsRectangle, "incontra");
}

Value withinOperation(const Value& input) {
    return rectangleOperation(input, geom2d::withinRectangle, "contiene");
}

const Registration kSplineBounds("splineBounds", boundsOperation);
const Registration kSplineMeetsRectangle("splineMeetsRectangle", meetsOperation);
const Registration kSplineWithinRectangle("splineWithinRectangle", withinOperation);

}  // namespace
}  // namespace solid_space::corpus

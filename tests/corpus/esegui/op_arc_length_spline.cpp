// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/arc_length.hpp"
#include "spline_data.hpp"

namespace solid_space::corpus {
namespace {

Value lengthOperation(const Value& input) {
    const auto result = geom2d::length(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"lunghezza", Value::number(result.value())}});
}

Value pointOperation(const Value& input) {
    const auto spline = readSpline(field(input, "spline"));
    const auto from = readMeasuredFrom(field(input, "da"), "da");
    const auto distance = readNumber(field(input, "distanza"), "distanza");
    const auto result = geom2d::pointAtDistance(spline, from, distance);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& station = result.value();
    return Value::group({{"punto", writePoint(station.point)},
                         {"posizione", writeSplinePosition(station.position)}});
}

Value areaOperation(const Value& input) {
    const auto result = geom2d::area(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"area", Value::number(result.value())}});
}

const Registration kSplineLength("splineLength", lengthOperation);
const Registration kSplinePointAtDistance("splinePointAtDistance", pointOperation);
const Registration kSplineArea("splineArea", areaOperation);

}  // namespace
}  // namespace solid_space::corpus

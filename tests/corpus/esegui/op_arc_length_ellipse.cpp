// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "ellipse_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/arc_length.hpp"

namespace solid_space::corpus {
namespace {

Value lengthOperation(const Value& input) {
    const auto result = geom2d::length(readEllipse(field(input, "ellisse")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"lunghezza", Value::number(result.value())}});
}

Value pointOperation(const Value& input) {
    const auto ellipse = readEllipse(field(input, "ellisse"));
    const auto from = readMeasuredFrom(field(input, "da"), "da");
    const auto distance = readNumber(field(input, "distanza"), "distanza");
    const auto result = geom2d::pointAtDistance(ellipse, from, distance);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& station = result.value();
    return Value::group({{"punto", writePoint(station.point)},
                         {"parametro", Value::number(station.parameter)},
                         {"posizione", writeEllipseLocation(station.location)}});
}

Value areaOperation(const Value& input) {
    const auto result = geom2d::area(readEllipse(field(input, "ellisse")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"area", Value::number(result.value())}});
}

const Registration kEllipseLength("ellipseLength", lengthOperation);
const Registration kEllipsePointAtDistance("ellipsePointAtDistance", pointOperation);
const Registration kEllipseArea("ellipseArea", areaOperation);

}  // namespace
}  // namespace solid_space::corpus

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

namespace solid_space::corpus {
namespace {

Value magnitudeOperation(const Value& input) {
    const auto result = geom2d::magnitude(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"grandezza", Value::number(result.value())}});
}

Value isClosedOperation(const Value& input) {
    const auto result = geom2d::isClosed(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"chiusa", Value::boolean(result.value())}});
}

Value endpointsOperation(const Value& input) {
    const auto result = geom2d::endpoints(readSpline(field(input, "spline")));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({
        {"inizio", writePoint(result.value().start)},
        {"fine", writePoint(result.value().end)},
    });
}

Value pointAtOperation(const Value& input) {
    const auto spline = readSpline(field(input, "spline"));
    const auto parameter = readNumber(field(input, "parametro"), "parametro");
    const auto result = geom2d::pointAt(spline, parameter);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"punto", writePoint(result.value())}});
}

const Registration kSplineMagnitude("splineMagnitude", magnitudeOperation);
const Registration kSplineIsClosed("splineIsClosed", isClosedOperation);
const Registration kSplineEndpoints("splineEndpoints", endpointsOperation);
const Registration kSplinePointAt("splinePointAt", pointAtOperation);

}  // namespace
}  // namespace solid_space::corpus

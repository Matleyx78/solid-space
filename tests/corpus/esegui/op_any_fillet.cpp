// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/any_tangency.hpp"

#include <stdexcept>

namespace solid_space::corpus {
namespace {

Value outcome(geom2d::TangencyOutcome value) {
    using geom2d::TangencyOutcome;
    switch (value) {
        case TangencyOutcome::found:
            return Value::name("found");
        case TangencyOutcome::none:
            return Value::name("none");
        case TangencyOutcome::infinitelyMany:
            return Value::name("infinitelyMany");
        case TangencyOutcome::ambiguousPick:
            return Value::name("ambiguousPick");
        case TangencyOutcome::radiusTooLarge:
            return Value::name("radiusTooLarge");
    }
    throw std::runtime_error("unknown tangency outcome");
}

Value kept(geom2d::KeptPart value) {
    return Value::name(value == geom2d::KeptPart::fromStart ? "fromStart" : "toEnd");
}

Value tangencyPoint(const geom2d::AnyTangencyPoint& value) {
    return Value::group(
        {{"punto", writePoint(value.point)}, {"sulla_curva", writeAnyPosition(value.position)}});
}

Value operation(const Value& input) {
    const auto result = geom2d::fillet(readAnyCurve(field(input, "prima"), "prima"),
                                       readPoint(field(input, "punto_prima"), "punto_prima"),
                                       readAnyCurve(field(input, "seconda"), "seconda"),
                                       readPoint(field(input, "punto_seconda"), "punto_seconda"),
                                       readNumber(field(input, "raggio"), "raggio"));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& value = result.value();
    if (value.outcome != geom2d::TangencyOutcome::found) {
        return Value::group({{"esito", outcome(value.outcome)}});
    }
    return Value::group({{"esito", outcome(value.outcome)},
                         {"centro", writePoint(value.center)},
                         {"raggio", Value::number(value.radius)},
                         {"sulla_prima", tangencyPoint(value.onFirst)},
                         {"sulla_seconda", tangencyPoint(value.onSecond)},
                         {"parte_prima", kept(value.keepFirst)},
                         {"parte_seconda", kept(value.keepSecond)},
                         {"semicerchio", Value::boolean(value.semicircle)},
                         {"arco", writeCurve(value.arc)},
                         {"bulge", Value::number(value.bulge)}});
}

const Registration kAnyFillet("anyFillet", operation);

}  // namespace
}  // namespace solid_space::corpus

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/robust/elementary.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <variant>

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

// The public evaluators have their own construction error. Comparing two
// independently rounded points (or a returned nearest distance) therefore
// uses the sum of their error bounds, as in op_any_intersect.cpp.
bool onCurve(const geom2d::AnyCurve& curve, const geom2d::AnyTangencyPoint& point, double error) {
    return std::visit(
        [&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, geom2d::Spline>) {
                const auto at = geom2d::pointAt(value, point.position.parameter);
                return at.hasValue() && robust::hypot(at.value().x - point.point.x,
                                                      at.value().y - point.point.y) <= 2.0 * error;
            } else if constexpr (std::is_same_v<T, geom2d::Ellipse>) {
                auto whole = value;
                whole.startParameter = 0.0;
                whole.endParameter = geom2d::kFullTurn;
                const auto foot = geom2d::nearest(whole, point.point);
                return foot.hasValue() && foot.value().distance <= 2.0 * error;
            } else if constexpr (std::is_same_v<T, geom2d::Arc> ||
                                 std::is_same_v<T, geom2d::Circle>) {
                const double distance =
                    robust::hypot(point.point.x - value.center.x, point.point.y - value.center.y);
                return std::fabs(distance - value.radius) <= 2.0 * error;
            } else {
                const double dx = value.end.x - value.start.x;
                const double dy = value.end.y - value.start.y;
                const double chord = robust::hypot(dx, dy);
                if constexpr (std::is_same_v<T, geom2d::PolylineSegment>) {
                    if (value.bulge != 0.0) {
                        const double factor =
                            ((value.bulge * value.bulge) - 1.0) / (4.0 * value.bulge);
                        const geom2d::Point2 center{value.start.x + 0.5 * dx + factor * dy,
                                                    value.start.y + 0.5 * dy - factor * dx};
                        const double radius = chord * (1.0 + value.bulge * value.bulge) /
                                              (4.0 * std::fabs(value.bulge));
                        return std::fabs(robust::hypot(point.point.x - center.x,
                                                       point.point.y - center.y) -
                                         radius) <= 2.0 * error;
                    }
                }
                const double cross =
                    dx * (point.point.y - value.start.y) - dy * (point.point.x - value.start.x);
                return std::fabs(cross) <= 2.0 * error * chord;
            }
        },
        curve);
}

double magnitudeOf(const geom2d::AnyCurve& curve) {
    return std::visit([](const auto& value) { return geom2d::magnitude(value).value(); }, curve);
}

Value operation(const Value& input) {
    const auto first = readAnyCurve(field(input, "prima"), "prima");
    const auto second = readAnyCurve(field(input, "seconda"), "seconda");
    const auto pickFirst = readPoint(field(input, "punto_prima"), "punto_prima");
    const auto pickSecond = readPoint(field(input, "punto_seconda"), "punto_seconda");
    const double radius = readNumber(field(input, "raggio"), "raggio");
    const auto result = geom2d::fillet(first, pickFirst, second, pickSecond, radius);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& value = result.value();
    if (value.outcome != geom2d::TangencyOutcome::found) {
        return Value::group({{"esito", outcome(value.outcome)}});
    }
    const double magnitude =
        std::max({magnitudeOf(first), magnitudeOf(second), radius, std::fabs(pickFirst.x),
                  std::fabs(pickFirst.y), std::fabs(pickSecond.x), std::fabs(pickSecond.y),
                  std::fabs(value.onFirst.point.x), std::fabs(value.onFirst.point.y),
                  std::fabs(value.onSecond.point.x), std::fabs(value.onSecond.point.y)});
    const double error = (first.index() < 4 && second.index() < 4 ? geom2d::kRelativePointError
                                                                  : geom2d::kRelativeNearestError) *
                         magnitude;
    const bool onBoth =
        onCurve(first, value.onFirst, error) && onCurve(second, value.onSecond, error);
    if (!onBoth) {
        throw std::runtime_error("anyFillet: a tangency point is outside its curve's error bound");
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
                         {"bulge", Value::number(value.bulge)},
                         {"sulle_curve", Value::boolean(onBoth)}});
}

const Registration kAnyFillet("anyFillet", operation);

}  // namespace
}  // namespace solid_space::corpus

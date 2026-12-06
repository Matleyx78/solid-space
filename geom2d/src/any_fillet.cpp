// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "solid_space/geom2d/any_tangency.hpp"

#include <algorithm>
#include <cmath>
#include <variant>

namespace solid_space::geom2d {
namespace {

bool ordinary(const AnyCurve& curve) {
    return curve.index() < 4;
}

Curve asCurve(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> Curve {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                return Segment{};  // Not reached: callers first test ordinary().
            } else {
                return value;
            }
        },
        curve);
}

AnyFillet widen(const Fillet& value) {
    AnyFillet result;
    result.outcome = value.outcome;
    result.center = value.center;
    result.radius = value.radius;
    result.onFirst = {value.onFirst.point,
                      {value.onFirst.position.location, value.onFirst.position.station}};
    result.onSecond = {value.onSecond.point,
                       {value.onSecond.position.location, value.onSecond.position.station}};
    result.keepFirst = value.keepFirst;
    result.keepSecond = value.keepSecond;
    result.semicircle = value.semicircle;
    result.arc = value.arc;
    result.bulge = value.bulge;
    return result;
}

double score(Point2 center, Point2 first, Point2 second) {
    const auto squared = [](Point2 a, Point2 b) {
        const double x = a.x - b.x;
        const double y = a.y - b.y;
        return x * x + y * y;
    };
    return squared(center, first) + squared(center, second);
}

Result<AnyFillet> corner(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                         Point2 pickSecond) {
    auto common = detail::intersectPair(first, Extension::extended, second, Extension::extended);
    if (!common.hasValue()) {
        return common.diagnosis();
    }
    if (!common.value().intersections.overlaps.empty()) {
        AnyFillet result;
        result.outcome = TangencyOutcome::infinitelyMany;
        return result;
    }
    const auto& points = common.value().intersections.points;
    if (points.empty()) {
        return AnyFillet{};
    }
    const auto chosen =
        std::min_element(points.begin(), points.end(), [&](const auto& a, const auto& b) {
            return score(a.point, pickFirst, pickSecond) < score(b.point, pickFirst, pickSecond);
        });
    AnyFillet result;
    result.outcome = TangencyOutcome::found;
    result.center = chosen->point;
    result.onFirst = {chosen->point, chosen->onFirst};
    result.onSecond = {chosen->point, chosen->onSecond};
    result.arc = {chosen->point, 0.0, 0.0, 0.0};
    return result;
}

}  // namespace

Result<AnyFillet> fillet(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                         Point2 pickSecond, double radius) {
    if (const auto diagnosis = detail::checkAnyCurve(first, 0)) {
        return *diagnosis;
    }
    if (const auto diagnosis = detail::checkAnyCurve(second, 1)) {
        return *diagnosis;
    }
    if (!std::isfinite(radius) || radius < 0.0) {
        return Diagnosis{DiagnosisCode::invalidValue, 2,
                         "the fillet radius is not finite and non-negative"};
    }
    if (radius > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 2, "the fillet radius is beyond the domain"};
    }
    if (!std::isfinite(pickFirst.x) || !std::isfinite(pickFirst.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, 3, "the first pick is not finite"};
    }
    if (!std::isfinite(pickSecond.x) || !std::isfinite(pickSecond.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, 4, "the second pick is not finite"};
    }
    if (ordinary(first) && ordinary(second)) {
        auto result =
            geom2d::fillet(asCurve(first), pickFirst, asCurve(second), pickSecond, radius);
        return result.hasValue() ? Result<AnyFillet>(widen(result.value()))
                                 : Result<AnyFillet>(result.diagnosis());
    }
    if (radius == 0.0) {
        return corner(first, pickFirst, second, pickSecond);
    }

    return AnyFillet{};
}

}  // namespace solid_space::geom2d

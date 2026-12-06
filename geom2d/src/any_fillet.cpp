// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/side.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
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

struct Jet {
    Point2 point;
    Point2 tangent;
    AnyPosition position;
};

Point2 add(Point2 a, Point2 b) {
    return {a.x + b.x, a.y + b.y};
}

Point2 subtract(Point2 a, Point2 b) {
    return {a.x - b.x, a.y - b.y};
}

Point2 scale(Point2 a, double value) {
    return {a.x * value, a.y * value};
}

double dot(Point2 a, Point2 b) {
    return (a.x * b.x) + (a.y * b.y);
}

double cross(Point2 a, Point2 b) {
    return (a.x * b.y) - (a.y * b.x);
}

double length(Point2 a) {
    return std::hypot(a.x, a.y);
}

std::pair<double, double> domain(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> std::pair<double, double> {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Segment>) {
                return {-8.0, 9.0};
            } else if constexpr (std::is_same_v<T, Spline>) {
                const double first = value.knots[static_cast<std::size_t>(value.degree)];
                const double last = value.knots[value.controlPoints.size()];
                return {first - (last - first), last + (last - first)};
            } else {
                return {0.0, kFullTurn};
            }
        },
        curve);
}

Jet jetAt(const AnyCurve& curve, double parameter) {
    return std::visit(
        [&](const auto& value) -> Jet {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Segment>) {
                const Point2 tangent = subtract(value.end, value.start);
                Location location = Location::inside;
                if (parameter < 0.0) {
                    location = Location::beforeStart;
                }
                if (parameter == 0.0) {
                    location = Location::atStart;
                }
                if (parameter == 1.0) {
                    location = Location::atEnd;
                }
                if (parameter > 1.0) {
                    location = Location::afterEnd;
                }
                return {add(value.start, scale(tangent, parameter)),
                        tangent,
                        {location, parameter * length(tangent)}};
            } else if constexpr (std::is_same_v<T, Circle>) {
                const auto direction = robust::sinCos(parameter);
                return {{value.center.x + (value.radius * direction.cosine),
                         value.center.y + (value.radius * direction.sine)},
                        {-value.radius * direction.sine, value.radius * direction.cosine},
                        {Location::inside, parameter * value.radius}};
            } else if constexpr (std::is_same_v<T, Arc>) {
                const double sign = value.sweep < 0.0 ? -1.0 : 1.0;
                const double angle = value.startAngle + (sign * parameter);
                const auto direction = robust::sinCos(angle);
                return {
                    {value.center.x + (value.radius * direction.cosine),
                     value.center.y + (value.radius * direction.sine)},
                    {-sign * value.radius * direction.sine, sign * value.radius * direction.cosine},
                    {Location::inside, parameter * value.radius}};
            } else if constexpr (std::is_same_v<T, PolylineSegment>) {
                if (value.bulge == 0.0) {
                    const Point2 tangent = subtract(value.end, value.start);
                    return {add(value.start, scale(tangent, parameter)),
                            tangent,
                            {Location::inside, parameter * length(tangent)}};
                }
                const Point2 chord = subtract(value.end, value.start);
                const Point2 middle = scale(add(value.start, value.end), 0.5);
                const double b = value.bulge;
                const Point2 center =
                    add(middle, scale(Point2{chord.y, -chord.x}, (1.0 - (b * b)) / (4.0 * b)));
                const double radius = length(subtract(value.start, center));
                const double start =
                    robust::atan2(value.start.y - center.y, value.start.x - center.x);
                const double sign = b < 0.0 ? -1.0 : 1.0;
                const auto direction = robust::sinCos(start + (sign * parameter));
                return {
                    {center.x + (radius * direction.cosine), center.y + (radius * direction.sine)},
                    {-sign * radius * direction.sine, sign * radius * direction.cosine},
                    {Location::inside, parameter * radius}};
            } else if constexpr (std::is_same_v<T, Ellipse>) {
                const auto direction = robust::sinCos(parameter);
                const Point2 minor{-value.majorAxis.y * value.ratio,
                                   value.majorAxis.x * value.ratio};
                return {{value.center.x + (value.majorAxis.x * direction.cosine) +
                             (minor.x * direction.sine),
                         value.center.y + (value.majorAxis.y * direction.cosine) +
                             (minor.y * direction.sine)},
                        {(-value.majorAxis.x * direction.sine) + (minor.x * direction.cosine),
                         (-value.majorAxis.y * direction.sine) + (minor.y * direction.cosine)},
                        {Location::inside, parameter}};
            } else {
                const double first = value.knots[static_cast<std::size_t>(value.degree)];
                const double last = value.knots[value.controlPoints.size()];
                const double span = last - first;
                const double h = std::max(span * 0x1p-10, 0x1p-24);
                const Point2 point = pointAt(value, parameter).value();
                const Point2 before = pointAt(value, parameter - h).value();
                const Point2 after = pointAt(value, parameter + h).value();
                const Point2 beforeTwice = pointAt(value, parameter - (2.0 * h)).value();
                const Point2 afterTwice = pointAt(value, parameter + (2.0 * h)).value();
                Location location = Location::inside;
                if (parameter < first) {
                    location = Location::beforeStart;
                }
                if (parameter == first) {
                    location = Location::atStart;
                }
                if (parameter == last) {
                    location = Location::atEnd;
                }
                if (parameter > last) {
                    location = Location::afterEnd;
                }
                const Point2 tangent = scale(add(subtract(scale(after, 8.0), scale(before, 8.0)),
                                                 subtract(beforeTwice, afterTwice)),
                                             1.0 / (12.0 * h));
                return {point, tangent, {location, parameter}};
            }
        },
        curve);
}

int shownSide(const AnyCurve& curve, Point2 pick) {
    return std::visit(
        [&](const auto& value) -> int {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Ellipse>) {
                Ellipse whole = value;
                whole.startParameter = 0.0;
                whole.endParameter = kFullTurn;
                const auto foot = nearest(whole, pick).value();
                const double parameter =
                    robust::atan2((foot.point.y - value.center.y) * value.majorAxis.x -
                                      (foot.point.x - value.center.x) * value.majorAxis.y,
                                  ((foot.point.x - value.center.x) * value.majorAxis.x +
                                   (foot.point.y - value.center.y) * value.majorAxis.y) *
                                      value.ratio);
                return cross(jetAt(AnyCurve{whole}, parameter).tangent,
                             subtract(pick, foot.point)) > 0.0
                           ? 1
                           : -1;
            } else if constexpr (std::is_same_v<T, Spline>) {
                const auto foot = nearest(value, pick).value();
                const auto tangent = jetAt(curve, foot.position.parameter).tangent;
                const double valueSide = cross(tangent, subtract(pick, foot.point));
                return valueSide > 0.0 ? 1 : (valueSide < 0.0 ? -1 : 0);
            } else {
                const auto answer = side(Curve{value}, pick).value();
                return answer == Side::left ? 1 : (answer == Side::right ? -1 : 0);
            }
        },
        curve);
}

Point2 offsetPoint(const AnyCurve& curve, double parameter, int side, double radius) {
    const auto jet = jetAt(curve, parameter);
    const double size = length(jet.tangent);
    return add(jet.point, scale(Point2{-jet.tangent.y, jet.tangent.x}, side * radius / size));
}

struct Candidate {
    double first;
    double second;
    Jet onFirst;
    Jet onSecond;
    Point2 center;
};

std::optional<Candidate> refine(const AnyCurve& first, const AnyCurve& second, int firstSide,
                                int secondSide, double radius, double u, double v) {
    const auto [u0, u1] = domain(first);
    const auto [v0, v1] = domain(second);
    for (int iteration = 0; iteration < 35; ++iteration) {
        const Point2 a = offsetPoint(first, u, firstSide, radius);
        const Point2 b = offsetPoint(second, v, secondSide, radius);
        const Point2 f = subtract(a, b);
        const double hu = std::max((u1 - u0) * 0x1p-24, 0x1p-30);
        const double hv = std::max((v1 - v0) * 0x1p-24, 0x1p-30);
        const Point2 du = scale(subtract(offsetPoint(first, u + hu, firstSide, radius),
                                         offsetPoint(first, u - hu, firstSide, radius)),
                                0.5 / hu);
        const Point2 dv = scale(subtract(offsetPoint(second, v + hv, secondSide, radius),
                                         offsetPoint(second, v - hv, secondSide, radius)),
                                -0.5 / hv);
        const double determinant = cross(du, dv);
        if (std::fabs(determinant) < 1e-18) {
            return std::nullopt;
        }
        const double stepU = cross(scale(f, -1.0), dv) / determinant;
        const double stepV = cross(du, scale(f, -1.0)) / determinant;
        u += stepU;
        v += stepV;
        if (!std::isfinite(u) || !std::isfinite(v) || u < u0 || u > u1 || v < v0 || v > v1) {
            return std::nullopt;
        }
        if (std::fabs(stepU) + std::fabs(stepV) < 1e-15) {
            break;
        }
    }
    const Point2 a = offsetPoint(first, u, firstSide, radius);
    const Point2 b = offsetPoint(second, v, secondSide, radius);
    if (length(subtract(a, b)) > 2e-8 * std::max(1.0, length(a))) {
        return std::nullopt;
    }
    return Candidate{u, v, jetAt(first, u), jetAt(second, v), scale(add(a, b), 0.5)};
}

Result<AnyFillet> positiveFillet(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                                 Point2 pickSecond, double radius) {
    const int firstSide = shownSide(first, pickSecond);
    const int secondSide = shownSide(second, pickFirst);
    if (firstSide == 0 || secondSide == 0) {
        AnyFillet result;
        result.outcome = TangencyOutcome::ambiguousPick;
        return result;
    }
    const auto [u0, u1] = domain(first);
    const auto [v0, v1] = domain(second);
    std::vector<Candidate> candidates;
    constexpr int samples = 32;
    for (int i = 0; i < samples; ++i) {
        for (int j = 0; j < samples; ++j) {
            const double u = u0 + ((u1 - u0) * i / (samples - 1));
            const double v = v0 + ((v1 - v0) * j / (samples - 1));
            auto candidate = refine(first, second, firstSide, secondSide, radius, u, v);
            if (!candidate) {
                continue;
            }
            const bool duplicate =
                std::any_of(candidates.begin(), candidates.end(), [&](const auto& old) {
                    return length(subtract(old.center, candidate->center)) <
                           1e-7 * std::max(1.0, length(old.center));
                });
            if (!duplicate) {
                candidates.push_back(*candidate);
            }
        }
    }
    if (candidates.empty()) {
        return AnyFillet{};
    }
    const auto chosen =
        std::min_element(candidates.begin(), candidates.end(), [&](const auto& a, const auto& b) {
            const auto candidateScore = [&](const Candidate& value) {
                const Point2 firstDelta = subtract(value.onFirst.point, pickFirst);
                const Point2 secondDelta = subtract(value.onSecond.point, pickSecond);
                return dot(firstDelta, firstDelta) + dot(secondDelta, secondDelta);
            };
            return candidateScore(a) < candidateScore(b);
        });
    const Point2 r1 = subtract(chosen->onFirst.point, chosen->center);
    const Point2 r2 = subtract(chosen->onSecond.point, chosen->center);
    const double direction = cross(r1, r2) >= 0.0 ? 1.0 : -1.0;
    const double angle = robust::atan2(std::fabs(cross(r1, r2)), dot(r1, r2));
    AnyFillet result;
    result.outcome = TangencyOutcome::found;
    result.center = chosen->center;
    result.radius = radius;
    result.onFirst = {chosen->onFirst.point, chosen->onFirst.position};
    result.onSecond = {chosen->onSecond.point, chosen->onSecond.position};
    result.arc = {chosen->center, radius, robust::atan2(r1.y, r1.x), direction * angle};
    const auto quarter = robust::sinCos(result.arc.sweep * 0.25);
    result.bulge = quarter.sine / quarter.cosine;
    const Point2 leaveFirst = direction > 0.0 ? Point2{-r1.y, r1.x} : Point2{r1.y, -r1.x};
    const Point2 leaveSecond = direction > 0.0 ? Point2{r2.y, -r2.x} : Point2{-r2.y, r2.x};
    result.keepFirst =
        dot(chosen->onFirst.tangent, leaveFirst) < 0.0 ? KeptPart::toEnd : KeptPart::fromStart;
    result.keepSecond =
        dot(chosen->onSecond.tangent, leaveSecond) < 0.0 ? KeptPart::toEnd : KeptPart::fromStart;
    return result;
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
    const auto firstJet = jetAt(first, chosen->onFirst.parameter);
    const auto secondJet = jetAt(second, chosen->onSecond.parameter);
    result.keepFirst = dot(subtract(pickFirst, chosen->point), firstJet.tangent) > 0.0
                           ? KeptPart::toEnd
                           : KeptPart::fromStart;
    result.keepSecond = dot(subtract(pickSecond, chosen->point), secondJet.tangent) > 0.0
                            ? KeptPart::toEnd
                            : KeptPart::fromStart;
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

    return positiveFillet(first, pickFirst, second, pickSecond, radius);
}

}  // namespace solid_space::geom2d

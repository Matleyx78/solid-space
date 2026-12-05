// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The cases of intersect() of any_curve.hpp (stage 0.4, package PS8;
// references [0.4-RS8a] and [0.4-RS8b]).
//
// Every case also calls intersect with the arguments swapped (any_curve.hpp,
// "Symmetric", #342): with a spline, or with two curves of curves.hpp, or an
// ellipse and such a curve, the points must have the same bits, with the roles
// swapped; with two ellipses (ellipse.hpp: the same exact points, not the same
// bits) the same counts and contacts. With a spline, or with an ellipse, the
// point at every parameter must lie within kRelativeNearestError * max(N, |p|)
// of the listed point (any_curve.hpp, AnyPosition): pointAt() for a spline,
// F(robust::sinCos(t)) for an ellipse.
//
// The properties of the cases in the band (PS8, "Casi di verifica"): the
// operation finds its own case in the table and writes
// - "contiene": the listed point (or end of an overlap) nearest to the
//   expected point;
// - "al_piu": the number of listed points when it exceeds the expected one,
//   otherwise the expected number.

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::corpus {
namespace {

using geom2d::AnyCurve;
using geom2d::AnyIntersectionPoint;
using geom2d::AnyIntersections;
using geom2d::AnyOverlap;
using geom2d::AnyOverlapEnd;
using geom2d::AnyPosition;
using robust::Point2;

bool sameBits(double a, double b) {
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

bool sameBits(Point2 a, Point2 b) {
    return sameBits(a.x, b.x) && sameBits(a.y, b.y);
}

bool sameBits(const AnyPosition& a, const AnyPosition& b) {
    return a.location == b.location && sameBits(a.parameter, b.parameter);
}

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("anyIntersect: " + what);
}

bool sameEndSwapped(const AnyOverlapEnd& end, const AnyOverlapEnd& other) {
    return sameBits(end.point, other.point) && sameBits(end.onFirst, other.onSecond) &&
           sameBits(end.onSecond, other.onFirst);
}

void checkPoint(const AnyIntersectionPoint& point, const AnyIntersections& swapped) {
    for (const auto& other : swapped.points) {
        if (sameBits(point.point, other.point) && point.contact == other.contact &&
            sameBits(point.onFirst, other.onSecond) && sameBits(point.onSecond, other.onFirst)) {
            return;
        }
    }
    fail("a point is missing with the arguments swapped");
}

void checkOverlap(const AnyOverlap& overlap, const AnyIntersections& swapped) {
    for (const auto& other : swapped.overlaps) {
        if (overlap.whole || other.whole) {
            if (overlap.whole && other.whole) {
                return;
            }
            continue;
        }
        if ((sameEndSwapped(overlap.from, other.from) && sameEndSwapped(overlap.to, other.to)) ||
            (sameEndSwapped(overlap.from, other.to) && sameEndSwapped(overlap.to, other.from))) {
            return;
        }
    }
    fail("an overlap is missing with the arguments swapped");
}

void checkSymmetry(const geom2d::Result<AnyIntersections>& direct,
                   const geom2d::Result<AnyIntersections>& swapped, bool sameBitsExpected) {
    if (direct.hasValue() != swapped.hasValue()) {
        fail("only one of the two calls gives a diagnosis");
    }
    if (!direct.hasValue()) {
        const auto& a = direct.diagnosis();
        const auto& b = swapped.diagnosis();
        if (a.input + b.input == 1 && a.code != b.code) {
            fail("the diagnoses differ with the arguments swapped");
        }
        return;
    }
    const auto& a = direct.value();
    const auto& b = swapped.value();
    if (a.points.size() != b.points.size() || a.overlaps.size() != b.overlaps.size() ||
        a.omittedBeyondDomain != b.omittedBeyondDomain) {
        fail("the counts differ with the arguments swapped");
    }
    if (!sameBitsExpected) {
        for (const auto& point : a.points) {
            const auto found = std::any_of(b.points.begin(), b.points.end(), [&](const auto& q) {
                return q.contact == point.contact &&
                       q.onFirst.location == point.onSecond.location &&
                       q.onSecond.location == point.onFirst.location;
            });
            if (!found) {
                fail("a contact is missing with the arguments swapped");
            }
        }
        return;
    }
    for (const auto& point : a.points) {
        checkPoint(point, b);
    }
    for (const auto& overlap : a.overlaps) {
        checkOverlap(overlap, b);
    }
}

double magnitudeOf(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> double {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, geom2d::Ellipse> || std::is_same_v<T, geom2d::Spline>) {
                return geom2d::magnitude(value).value();
            } else {
                return geom2d::magnitude(geom2d::Curve{value}).value();
            }
        },
        curve);
}

// The point of a curve at a parameter, for a spline or an ellipse.
std::optional<Point2> pointAtParameter(const AnyCurve& curve, double parameter) {
    if (const auto* spline = std::get_if<geom2d::Spline>(&curve)) {
        const auto point = geom2d::pointAt(*spline, parameter);
        if (!point.hasValue()) {
            fail("pointAt refuses a parameter of the result");
        }
        return point.value();
    }
    if (const auto* ellipse = std::get_if<geom2d::Ellipse>(&curve)) {
        const auto [sine, cosine] = robust::sinCos(parameter);
        const auto& a = ellipse->majorAxis;
        const Point2 b{-ellipse->ratio * a.y, ellipse->ratio * a.x};
        return Point2{ellipse->center.x + (a.x * cosine) + (b.x * sine),
                      ellipse->center.y + (a.y * cosine) + (b.y * sine)};
    }
    return std::nullopt;
}

// The parameters of the result give points near the listed points.
void checkParameters(const AnyIntersections& result, const AnyCurve& first,
                     const AnyCurve& second) {
    const double magnitude = std::max(magnitudeOf(first), magnitudeOf(second));
    const auto check = [&](Point2 point, const AnyPosition& position, const AnyCurve& curve) {
        const auto at = pointAtParameter(curve, position.parameter);
        if (!at) {
            return;
        }
        const double size = std::max({magnitude, std::fabs(point.x), std::fabs(point.y)});
        // The error of the parameter and the error of the point.
        const double limit = 2.0 * geom2d::kRelativeNearestError * size;
        if (std::hypot(at->x - point.x, at->y - point.y) > limit) {
            fail("the point at a parameter is too far from the listed point");
        }
    };
    for (const auto& point : result.points) {
        check(point.point, point.onFirst, first);
        check(point.point, point.onSecond, second);
    }
    for (const auto& overlap : result.overlaps) {
        for (const auto* end : {&overlap.from, &overlap.to}) {
            if (std::fabs(end->point.x) > robust::kMaxCoordinate ||
                std::fabs(end->point.y) > robust::kMaxCoordinate) {
                continue;
            }
            check(end->point, end->onFirst, first);
            check(end->point, end->onSecond, second);
        }
    }
}

Value writeEnd(const AnyOverlapEnd& end) {
    return Value::group({{"punto", writePoint(end.point)},
                         {"sulla_prima", writeAnyPosition(end.onFirst)},
                         {"sulla_seconda", writeAnyPosition(end.onSecond)}});
}

// The expected point of "contiene": two numbers, each exact or with a
// tolerance.
Point2 expectedPoint(const Value& value) {
    if (value.kind() != Value::Kind::list || value.asList().size() != 2) {
        fail("atteso.contiene: expected a point");
    }
    const auto coordinate = [](const Value& entry) {
        if (entry.kind() == Value::Kind::number || entry.kind() == Value::Kind::approximate) {
            return entry.asNumber();
        }
        if (entry.kind() == Value::Kind::exact && entry.representable()) {
            return *entry.representable();
        }
        fail("atteso.contiene: expected a number");
    };
    return {coordinate(value.asList()[0]), coordinate(value.asList()[1])};
}

// The expected value of the case with this input, when there is one.
// execute() (operations.cpp) gives the operation the input of the case in the
// table itself, so the case is the one that holds this object: two cases may
// have the same input and different properties (two ends of one TRIM). An
// input built elsewhere is found by its text.
const Value* expectedOf(const Value& input) {
    for (const auto& testCase : cases()) {
        if (&testCase.input == &input) {
            return &testCase.expected;
        }
    }
    const auto text = canonicalText(input);
    for (const auto& testCase : cases()) {
        if (canonicalText(testCase.input) == text) {
            return &testCase.expected;
        }
    }
    return nullptr;
}

Value writeResult(const Value& input, const AnyIntersections& result) {
    Value::List points;
    std::vector<Point2> listed;
    for (const auto& point : result.points) {
        listed.push_back(point.point);
        points.push_back(Value::group({{"punto", writePoint(point.point)},
                                       {"contatto", writeName(point.contact)},
                                       {"sulla_prima", writeAnyPosition(point.onFirst)},
                                       {"sulla_seconda", writeAnyPosition(point.onSecond)}}));
    }
    Value::List overlaps;
    for (const auto& overlap : result.overlaps) {
        listed.push_back(overlap.from.point);
        listed.push_back(overlap.to.point);
        overlaps.push_back(Value::group({{"intera", Value::boolean(overlap.whole)},
                                         {"da", writeEnd(overlap.from)},
                                         {"a", writeEnd(overlap.to)}}));
    }
    Value::Group group{{"punti", Value::list(std::move(points))},
                       {"sovrapposizioni", Value::list(std::move(overlaps))},
                       {"omessi_fuori_dominio",
                        Value::integer(static_cast<std::int64_t>(result.omittedBeyondDomain))}};
    const auto* expected = expectedOf(input);
    if (expected != nullptr && expected->kind() == Value::Kind::group) {
        if (const auto* contains = expected->find("contiene")) {
            const auto target = expectedPoint(*contains);
            Point2 nearest{std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::infinity()};
            double best = std::numeric_limits<double>::infinity();
            for (const auto point : listed) {
                const double d = std::hypot(point.x - target.x, point.y - target.y);
                if (d < best) {
                    best = d;
                    nearest = point;
                }
            }
            group.emplace_back("contiene", writePoint(nearest));
        }
        if (const auto* most = expected->find("al_piu")) {
            const auto count = static_cast<std::int64_t>(result.points.size());
            const auto representable = most->kind() == Value::Kind::exact ? most->representable()
                                                                          : std::optional<double>{};
            if (!representable) {
                fail("atteso.al_piu: expected an exact integer");
            }
            const auto limit = static_cast<std::int64_t>(*representable);
            group.emplace_back("al_piu", Value::integer(count > limit ? count : limit));
        }
    }
    return Value::group(std::move(group));
}

Value anyIntersectOperation(const Value& input) {
    // Named apart from the parameters of intersect, which the swapped call
    // crosses on purpose.
    const auto left = readAnyCurve(field(input, "prima"), "prima");
    const auto leftPart = readExtension(field(input, "prolunga_prima"), "prolunga_prima");
    const auto right = readAnyCurve(field(input, "seconda"), "seconda");
    const auto rightPart = readExtension(field(input, "prolunga_seconda"), "prolunga_seconda");
    const auto direct = geom2d::intersect(left, leftPart, right, rightPart);
    const auto swapped = geom2d::intersect(right, rightPart, left, leftPart);
    const bool twoEllipses = std::holds_alternative<geom2d::Ellipse>(left) &&
                             std::holds_alternative<geom2d::Ellipse>(right);
    checkSymmetry(direct, swapped, !twoEllipses);
    if (!direct.hasValue()) {
        return writeDiagnosis(direct.diagnosis());
    }
    checkParameters(direct.value(), left, right);
    return writeResult(input, direct.value());
}

const Registration kAnyIntersect("anyIntersect", anyIntersectOperation);

}  // namespace
}  // namespace solid_space::corpus

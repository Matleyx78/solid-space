// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The pairs of any_pairs.hpp (stage 0.4, package PS8; ADR 0021).
//
// Two curves of curves.hpp: intersect() of intersection.hpp, with the station
// as the parameter. An ellipse with a curve of curves.hpp, or two ellipses:
// intersect() of ellipse.hpp, with the ellipse first, and the parameters
// added; with the ellipse second, the points are swapped and sorted along the
// curve. With a spline: spline_pairs.cpp.
//
// The exact forms. The results of intersection.hpp and ellipse.hpp hold the
// rounded points only; the exact forms are found again from the same exact
// meetings (carriers.hpp, meet(); ellipse_meaning.hpp, meetEllipseLine();
// ellipse_conic.hpp, meetEllipseConic()) and from the ends of the inputs:
// - a point that is not sameCurve is the point of the meeting whose correctly
//   rounded point has its bits (intersection.cpp and meetLine() of
//   ellipse_intersection.cpp round with nearestPoint()); the roots of the
//   trace of a conic are taken in the order of the result, which is the order
//   of meetEllipseConic() without the points that do not take part and those
//   beyond the domain;
// - a sameCurve point and the ends of a shared stretch are ends of the inputs
//   (intersection.cpp, shareLine() and shareCircle(); ellipse_intersection.cpp,
//   shareCarrier()): the end whose correctly rounded point has the bits of the
//   listed point, in the order of any_pairs.hpp.
//
// The parameters. A station of a curve of curves.hpp is station() of
// positions.hpp at the exact point (for a root of the trace of a conic, at the
// point of the circle in the direction of the rounded point from its centre,
// within the error of the rounded point, which is within kRelativeStationError
// of the exact station). The parameter of a point of an ellipse is, at an end,
// the startParameter or endParameter of the data reduced into [0, kFullTurn)
// (the end is F(robust::sinCos(t)) of that parameter, ellipse.hpp); elsewhere,
// the direction of the point of the carrying ellipse nearest to the rounded
// point (ellipseFootDirection()), as robust::atan2 gives it. Its point lies
// within a few roundings of the exact one: the nearest point moves by at most
// the move of the rounded point, whatever the ratio of the ellipse.
//
// The order along the curve, with the ellipse second, is exact. Two exact
// points are compared along the curve with compareAlong() (positions.hpp). A
// root s of the trace of a circle (ellipse_conic.hpp) is compared as
// compareOnCircle() of positions.cpp compares two points: by the sector of its
// direction from the start D0 of the arc, and, within the same open quarter,
// by the sign of the cross product of the two directions. The direction of
// P(s) from the centre is (directionX(s), directionY(s)) of the trace, up to a
// positive factor, so the signs of its cross and dot products with D0, and
// with the direction of P(infinity) = center - major (the coefficients of s^2
// of the trace, the only exact point among the forms of a conic), are the
// signs of polynomials of degree two at the root (exact::signAt()). The cross
// product of the directions of two different roots is decided by narrowing
// their isolating intervals (exact::narrowed()) until its range, computed
// exactly on the two intervals, lies on one side of zero: two different roots
// are two different points of the circle, and in the same open quarter they
// are less than half a turn apart, so the product is not zero and the
// narrowing ends.

#include "any_pairs.hpp"

#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "ellipse_conic.hpp"
#include "ellipse_meaning.hpp"
#include "exact/dyadic.hpp"
#include "exact/polynomial.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Dyadic;
using robust::Sign;

// Newton steps for the nearest point of an ellipse.
constexpr int kNewtonSteps = 16;

double norm(double x, double y) {
    return std::sqrt((x * x) + (y * y));
}

bool sameBits(Point2 a, Point2 b) {
    return a.x == b.x && a.y == b.y;
}

// The curve of curves.hpp of an AnyCurve. Precondition: neither an ellipse
// nor a spline.
Curve asCurve(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> Curve {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                return Segment{};
            } else {
                return value;
            }
        },
        curve);
}

AnyPosition anyPosition(const CurvePosition& position) {
    return AnyPosition{position.location, position.station};
}

// The exact form among the candidates whose correctly rounded point has the
// bits of the point; the first candidate when none has them.
ExactPoint matching(const std::vector<ExactPoint>& candidates, Point2 point) {
    for (const auto& candidate : candidates) {
        if (sameBits(nearestPoint(candidate), point)) {
            return candidate;
        }
    }
    return candidates.front();
}

std::vector<ExactPoint> endsOf(const CurveMeaning& curve) {
    return {startPoint(curve), endPoint(curve)};
}

std::vector<ExactPoint> endsOf(const EllipseMeaning& ellipse) {
    return {ellipsePoint(ellipse.support, ellipse.unitArc.startDirection),
            ellipsePoint(ellipse.support, ellipse.unitArc.endDirection)};
}

void append(std::vector<ExactPoint>& to, const std::vector<ExactPoint>& from) {
    to.insert(to.end(), from.begin(), from.end());
}

// --- Two curves of curves.hpp ---------------------------------------------------

PairIntersection curvePair(const Curve& first, Extension firstExtension, const Curve& second,
                           Extension secondExtension) {
    const auto result = intersect(first, firstExtension, second, secondExtension).value();
    PairIntersection pair;
    pair.exact = true;
    auto& out = pair.intersections;
    out.omittedBeyondDomain = result.omittedBeyondDomain;
    for (const auto& point : result.points) {
        out.points.push_back(AnyIntersectionPoint{
            point.point, point.contact, anyPosition(point.onFirst), anyPosition(point.onSecond)});
    }
    for (const auto& overlap : result.overlaps) {
        out.overlaps.push_back(
            AnyOverlap{overlap.whole,
                       AnyOverlapEnd{overlap.from.point, anyPosition(overlap.from.onFirst),
                                     anyPosition(overlap.from.onSecond)},
                       AnyOverlapEnd{overlap.to.point, anyPosition(overlap.to.onFirst),
                                     anyPosition(overlap.to.onSecond)}});
    }
    if (result.points.empty() && result.overlaps.empty()) {
        return pair;
    }
    const auto a = checkedMeaning(first, 0).value();
    const auto b = checkedMeaning(second, 1).value();
    std::vector<ExactPoint> ends = endsOf(a);
    append(ends, endsOf(b));
    const auto meeting = meet(carrierOf(a), carrierOf(b));
    std::vector<ExactPoint> met;
    for (const auto& point : meeting.found()) {
        met.push_back(point.point);
    }
    for (const auto& point : result.points) {
        const bool fromEnds = point.contact == Contact::sameCurve || met.empty();
        pair.exactPoints.emplace_back(matching(fromEnds ? ends : met, point.point));
    }
    for (const auto& overlap : result.overlaps) {
        if (overlap.whole) {
            pair.exactOverlapEnds.push_back({ends.front(), ends.front()});
        } else {
            pair.exactOverlapEnds.push_back(
                {matching(ends, overlap.from.point), matching(ends, overlap.to.point)});
        }
    }
    return pair;
}

// --- An ellipse with a curve, or two ellipses ------------------------------------

// The point of the rational form for an approximate root s (ellipse_conic.hpp:
// the direction ((1 - s^2), 2 s) / (1 + s^2) of the unit circle).
Point2 approximateRootPoint(const Ellipse& ellipse, double s) {
    const double square = s * s;
    const double c = (1.0 - square) / (1.0 + square);
    const double t = (2.0 * s) / (1.0 + square);
    const auto& a = ellipse.majorAxis;
    const Point2 b{-ellipse.ratio * a.y, ellipse.ratio * a.x};
    return {ellipse.center.x + (a.x * c) + (b.x * t), ellipse.center.y + (a.y * c) + (b.y * t)};
}

double squaredDistance(Point2 a, Point2 b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return (dx * dx) + (dy * dy);
}

// The exact forms of the points of ellipse.hpp, with the ellipse first.
struct EllipseForms {
    std::vector<ExactCommonPoint> points;
    std::vector<std::array<ExactPoint, 2>> overlapEnds;
};

// The roots of a conic that take part, matched with the listed points in
// order (or, when some were beyond the domain, by their approximate points).
void conicForms(const EllipseMeaning& ellipse, const Ellipse& data, Extension ellipseExtension,
                const ConicTrace& trace, const ArcMeaning& otherArc, Extension otherExtension,
                const EllipseIntersections& result, EllipseForms& forms) {
    std::vector<ExactCommonPoint> kept;
    std::vector<Point2> approximate;
    const auto& support = ellipse.support;
    for (const auto& point : meetEllipseConic(ellipse, trace, otherArc)) {
        if (!takesPart(point.onEllipse, ellipseExtension) ||
            !takesPart(point.onOther, otherExtension)) {
            continue;
        }
        if (point.parameter) {
            kept.emplace_back(EllipseRoot{0, *point.parameter});
            approximate.push_back(approximateRootPoint(data, exact::toDouble(*point.parameter)));
        } else {
            ExactPoint missing;
            missing.rational =
                ExactVector{support.center.x - support.major.x, support.center.y - support.major.y};
            missing.weight = Dyadic(1.0);
            approximate.push_back(nearestPoint(missing));
            kept.emplace_back(std::move(missing));
        }
    }
    if (kept.size() == result.points.size()) {
        forms.points = std::move(kept);
        return;
    }
    std::vector<bool> used(kept.size(), false);
    for (const auto& point : result.points) {
        std::size_t best = 0;
        double bestDistance = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < kept.size(); ++i) {
            const double d = squaredDistance(approximate[i], point.point);
            if (!used[i] && d < bestDistance) {
                bestDistance = d;
                best = i;
            }
        }
        used[best] = true;
        forms.points.push_back(kept[best]);
    }
}

void sharedForms(const std::vector<ExactPoint>& ends, const EllipseIntersections& result,
                 EllipseForms& forms) {
    for (const auto& point : result.points) {
        forms.points.emplace_back(matching(ends, point.point));
    }
    for (const auto& overlap : result.overlaps) {
        if (overlap.whole) {
            forms.overlapEnds.push_back({ends.front(), ends.front()});
        } else {
            forms.overlapEnds.push_back(
                {matching(ends, overlap.from.point), matching(ends, overlap.to.point)});
        }
    }
}

// The exact point of a form, when it is one.
const ExactPoint* exactOf(const ExactCommonPoint& form) {
    return std::get_if<ExactPoint>(&form);
}

double stationOf(const CurveMeaning& curve, const ExactCommonPoint& form, Point2 point) {
    if (const auto* exact = exactOf(form)) {
        return station(curve, *exact);
    }
    // A root of the trace of a circle: the point of the circle in the
    // direction of the rounded point.
    const auto& circle = std::get<ArcMeaning>(curve.support).circle;
    const ExactVector direction{(Dyadic(point.x) * circle.weight) - circle.centerX,
                                (Dyadic(point.y) * circle.weight) - circle.centerY};
    if (direction.x.isZero() && direction.y.isZero()) {
        return 0.0;
    }
    return station(curve, pointInDirection(circle, direction));
}

// --- The order along a circle of the forms of a conic ---------------------------

// An exact range [lower, upper] of dyadic numbers.
struct DyadicRange {
    Dyadic lower;
    Dyadic upper;
};

const Dyadic& smaller(const Dyadic& a, const Dyadic& b) {
    return compare(a, b) == Sign::positive ? b : a;
}

const Dyadic& larger(const Dyadic& a, const Dyadic& b) {
    return compare(a, b) == Sign::negative ? b : a;
}

DyadicRange operator+(const DyadicRange& a, const DyadicRange& b) {
    return {a.lower + b.lower, a.upper + b.upper};
}

DyadicRange operator-(const DyadicRange& a, const DyadicRange& b) {
    return {a.lower - b.upper, a.upper - b.lower};
}

DyadicRange operator*(const DyadicRange& a, const DyadicRange& b) {
    const std::array<Dyadic, 4> products{a.lower * b.lower, a.lower * b.upper, a.upper * b.lower,
                                         a.upper * b.upper};
    DyadicRange range{products[0], products[0]};
    for (const auto& product : products) {
        range.lower = smaller(range.lower, product);
        range.upper = larger(range.upper, product);
    }
    return range;
}

// A range of the values of p on [x.lower, x.upper] (Horner's scheme on the
// ranges: it contains every value, and shrinks to the value with the range of
// x).
DyadicRange rangeOf(const exact::Polynomial& p, const DyadicRange& x) {
    const auto coefficients = p.coefficients();
    DyadicRange value{Dyadic(), Dyadic()};
    for (std::size_t i = coefficients.size(); i > 0; --i) {
        const auto& coefficient = coefficients[i - 1];
        value = (value * x) + DyadicRange{coefficient, coefficient};
    }
    return value;
}

// The direction of P(infinity) = center - major from the centre of the circle,
// up to a positive factor: the coefficients of s^2 of the trace.
ExactVector infinityDirection(const ConicTrace& trace) {
    return {trace.directionX.coefficient(2), trace.directionY.coefficient(2)};
}

// The sign of the cross product of the directions of two roots of the trace
// (see the top of this file). Precondition: if the roots differ, their points
// are less than half a turn apart.
Sign crossOfRoots(const ConicTrace& trace, const exact::RealRoot& a, const exact::RealRoot& b) {
    if (exact::compare(a, b) == Sign::zero) {
        return Sign::zero;
    }
    auto first = a;
    auto second = b;
    for (;;) {
        const DyadicRange s{first.lower(), first.upper()};
        const DyadicRange t{second.lower(), second.upper()};
        const auto cross = (rangeOf(trace.directionX, s) * rangeOf(trace.directionY, t)) -
                           (rangeOf(trace.directionY, s) * rangeOf(trace.directionX, t));
        if (cross.lower.sign() == Sign::positive) {
            return Sign::positive;
        }
        if (cross.upper.sign() == Sign::negative) {
            return Sign::negative;
        }
        if (first.isExact() && second.isExact()) {
            // Two dyadic roots: the range is the exact value.
            return cross.lower.sign();
        }
        const Dyadic width = larger(first.upper() - first.lower(), second.upper() - second.lower())
                                 .timesPowerOfTwo(-1);
        first = exact::narrowed(first, width);
        second = exact::narrowed(second, width);
    }
}

// The sector, from the start D0 of the arc, of the direction of a form of the
// trace: a root, or P(infinity).
TurnSector sectorOnTrace(const ArcMeaning& arc, const ConicTrace& trace,
                         const ExactCommonPoint& form) {
    const auto* root = std::get_if<EllipseRoot>(&form);
    if (root == nullptr) {
        return sectorFromStart(arc, infinityDirection(trace));
    }
    const auto& d0 = arc.startDirection;
    const auto cross = (trace.directionY * d0.x) - (trace.directionX * d0.y);
    const auto dot = (trace.directionX * d0.x) + (trace.directionY * d0.y);
    return sectorOf(oriented(arc.turn, exact::signAt(cross, root->parameter)),
                    exact::signAt(dot, root->parameter));
}

// The sign of the cross product of the directions of two forms of the trace.
Sign crossOnTrace(const ConicTrace& trace, const ExactCommonPoint& a, const ExactCommonPoint& b) {
    const auto* rootA = std::get_if<EllipseRoot>(&a);
    const auto* rootB = std::get_if<EllipseRoot>(&b);
    const auto v = infinityDirection(trace);
    if (rootA != nullptr && rootB != nullptr) {
        return crossOfRoots(trace, rootA->parameter, rootB->parameter);
    }
    if (rootA != nullptr) {
        return exact::signAt((trace.directionX * v.y) - (trace.directionY * v.x), rootA->parameter);
    }
    if (rootB != nullptr) {
        return exact::signAt((trace.directionY * v.x) - (trace.directionX * v.y), rootB->parameter);
    }
    return Sign::zero;
}

bool isOpenQuarter(TurnSector sector) {
    return sector == TurnSector::first || sector == TurnSector::second ||
           sector == TurnSector::third || sector == TurnSector::fourth;
}

// The order along the arc of two forms of the trace of its circle, exact:
// compareOnCircle() of positions.cpp on the directions of the forms.
Sign compareOnTrace(const ArcMeaning& arc, const ConicTrace& trace, const ExactCommonPoint& a,
                    const ExactCommonPoint& b) {
    const auto sectorA = sectorOnTrace(arc, trace, a);
    const auto sectorB = sectorOnTrace(arc, trace, b);
    Sign orientedCross = Sign::zero;
    if (sectorA == sectorB && isOpenQuarter(sectorA)) {
        orientedCross = oriented(arc.turn, crossOnTrace(trace, a, b));
    }
    return compareTurns(sectorA, sectorB, orientedCross);
}

double ellipseParameter(const Ellipse& ellipse, Location location, Point2 point) {
    if (location == Location::atStart) {
        return reducedParameter(ellipse.startParameter);
    }
    if (location == Location::atEnd) {
        return reducedParameter(ellipse.endParameter);
    }
    return turnParameter(ellipseFootDirection(ellipse, point));
}

PairIntersection ellipseCurvePair(const Ellipse& ellipse, Extension ellipseExtension,
                                  const Curve& curve, Extension curveExtension, bool ellipseFirst) {
    const auto result = intersect(ellipse, ellipseExtension, curve, curveExtension).value();
    PairIntersection pair;
    pair.exact = true;
    auto& out = pair.intersections;
    out.omittedBeyondDomain = result.omittedBeyondDomain;
    if (result.points.empty() && result.overlaps.empty()) {
        return pair;
    }
    const auto e = checkedEllipse(ellipse, 0).value();
    const auto c = checkedMeaning(curve, 1).value();
    EllipseForms forms;
    // The trace of the circle of the curve, when the forms are its roots.
    std::optional<ConicTrace> conic;
    if (const auto* line = std::get_if<LineMeaning>(&c.support)) {
        std::vector<ExactPoint> met;
        const auto meeting = meetEllipseLine(e, *line);
        for (const auto& point : meeting.found()) {
            met.push_back(point.point);
        }
        for (const auto& point : result.points) {
            forms.points.emplace_back(matching(met, point.point));
        }
    } else {
        const auto& arc = std::get<ArcMeaning>(c.support);
        auto trace = traceOfCircle(rationalForm(e.support), arc.circle);
        if (!trace.equation.isZero()) {
            conicForms(e, ellipse, ellipseExtension, trace, arc, curveExtension, result, forms);
            conic = std::move(trace);
        } else {
            auto ends = endsOf(e);
            append(ends, endsOf(c));
            sharedForms(ends, result, forms);
        }
    }

    // The points with the ellipse first.
    std::vector<AnyIntersectionPoint> points;
    for (std::size_t i = 0; i < result.points.size(); ++i) {
        const auto& point = result.points[i];
        points.push_back(AnyIntersectionPoint{
            point.point, point.contact,
            AnyPosition{point.onFirst, ellipseParameter(ellipse, point.onFirst, point.point)},
            AnyPosition{point.onSecond, stationOf(c, forms.points[i], point.point)}});
    }
    std::vector<AnyOverlap> overlaps;
    for (std::size_t i = 0; i < result.overlaps.size(); ++i) {
        const auto& overlap = result.overlaps[i];
        const auto endOf = [&](const EllipseOverlapEnd& end, const ExactPoint& exact) {
            return AnyOverlapEnd{
                end.point,
                AnyPosition{end.onFirst, ellipseParameter(ellipse, end.onFirst, end.point)},
                AnyPosition{end.onSecond, station(c, exact)}};
        };
        overlaps.push_back(AnyOverlap{overlap.whole, endOf(overlap.from, forms.overlapEnds[i][0]),
                                      endOf(overlap.to, forms.overlapEnds[i][1])});
    }
    if (ellipseFirst) {
        out.points = std::move(points);
        out.overlaps = std::move(overlaps);
        pair.exactPoints = std::move(forms.points);
        pair.exactOverlapEnds = std::move(forms.overlapEnds);
        return pair;
    }

    // The curve first: swapped, in the order along the curve.
    std::vector<std::size_t> order(points.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t i, std::size_t j) {
        const auto* a = exactOf(forms.points[i]);
        const auto* b = exactOf(forms.points[j]);
        if (a != nullptr && b != nullptr) {
            return compareAlong(c, *a, *b) == Sign::negative;
        }
        // A root of the trace of the circle of the curve (conicForms()).
        return compareOnTrace(std::get<ArcMeaning>(c.support), *conic, forms.points[i],
                              forms.points[j]) == Sign::negative;
    });
    for (const auto i : order) {
        auto point = points[i];
        std::swap(point.onFirst, point.onSecond);
        out.points.push_back(point);
        auto form = forms.points[i];
        if (auto* root = std::get_if<EllipseRoot>(&form)) {
            // The ellipse is the second input.
            root->input = 1;
        }
        pair.exactPoints.push_back(std::move(form));
    }
    const auto& arc = std::get_if<ArcMeaning>(&c.support);
    // The ellipse runs counterclockwise (its minor axis is the major axis
    // turned counterclockwise); a clockwise arc runs the other way.
    const bool reversed = arc != nullptr && arc->turn == Turn::clockwise;
    std::vector<std::pair<AnyOverlap, std::array<ExactPoint, 2>>> swapped;
    for (std::size_t i = 0; i < overlaps.size(); ++i) {
        auto overlap = overlaps[i];
        auto ends = forms.overlapEnds[i];
        std::swap(overlap.from.onFirst, overlap.from.onSecond);
        std::swap(overlap.to.onFirst, overlap.to.onSecond);
        if (overlap.whole) {
            // The start of the curve, the new first input.
            const auto start = startPoint(c);
            const auto rounded = nearestPoint(start);
            const auto onEllipse = locateOnEllipse(e, start);
            const AnyOverlapEnd end{
                rounded, anyPosition(positionOn(c, start)),
                AnyPosition{onEllipse, ellipseParameter(ellipse, onEllipse, rounded)}};
            overlap.from = end;
            overlap.to = end;
            ends = {start, start};
        } else if (reversed) {
            std::swap(overlap.from, overlap.to);
            std::swap(ends[0], ends[1]);
        }
        swapped.emplace_back(overlap, ends);
    }
    std::stable_sort(swapped.begin(), swapped.end(), [&c](const auto& p, const auto& q) {
        return compareAlong(c, p.second[0], q.second[0]) == Sign::negative;
    });
    for (auto& [overlap, ends] : swapped) {
        out.overlaps.push_back(overlap);
        pair.exactOverlapEnds.push_back(ends);
    }
    return pair;
}

PairIntersection ellipsePair(const Ellipse& first, Extension firstExtension, const Ellipse& second,
                             Extension secondExtension) {
    const auto result = intersect(first, firstExtension, second, secondExtension).value();
    PairIntersection pair;
    pair.exact = true;
    auto& out = pair.intersections;
    out.omittedBeyondDomain = result.omittedBeyondDomain;
    if (result.points.empty() && result.overlaps.empty()) {
        return pair;
    }
    const auto a = checkedEllipse(first, 0).value();
    const auto b = checkedEllipse(second, 1).value();
    EllipseForms forms;
    const auto trace = traceOfEllipse(rationalForm(a.support), b.support);
    if (!trace.equation.isZero()) {
        conicForms(a, first, firstExtension, trace, b.unitArc, secondExtension, result, forms);
    } else {
        auto ends = endsOf(a);
        append(ends, endsOf(b));
        sharedForms(ends, result, forms);
    }
    for (const auto& point : result.points) {
        out.points.push_back(AnyIntersectionPoint{
            point.point, point.contact,
            AnyPosition{point.onFirst, ellipseParameter(first, point.onFirst, point.point)},
            AnyPosition{point.onSecond, ellipseParameter(second, point.onSecond, point.point)}});
    }
    for (const auto& overlap : result.overlaps) {
        const auto endOf = [&](const EllipseOverlapEnd& end) {
            return AnyOverlapEnd{
                end.point,
                AnyPosition{end.onFirst, ellipseParameter(first, end.onFirst, end.point)},
                AnyPosition{end.onSecond, ellipseParameter(second, end.onSecond, end.point)}};
        };
        out.overlaps.push_back(AnyOverlap{overlap.whole, endOf(overlap.from), endOf(overlap.to)});
    }
    pair.exactPoints = std::move(forms.points);
    pair.exactOverlapEnds = std::move(forms.overlapEnds);
    return pair;
}

}  // namespace

// --- Checks ---------------------------------------------------------------------

std::optional<Diagnosis> checkAnyCurve(const AnyCurve& curve, std::size_t input) {
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        const auto meaning = checkedEllipse(*ellipse, input);
        if (!meaning.hasValue()) {
            return meaning.diagnosis();
        }
        return std::nullopt;
    }
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        return checkSpline(*spline, input);
    }
    return check(asCurve(curve), input);
}

double anyMagnitude(const AnyCurve& curve) {
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        return magnitude(*ellipse).value();
    }
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        return magnitude(*spline).value();
    }
    return magnitudeOf(asCurve(curve));
}

// --- Ellipses in doubles --------------------------------------------------------

Point2 ellipseFootDirection(const Ellipse& ellipse, Point2 p) {
    const auto& a = ellipse.majorAxis;
    const Point2 b{-ellipse.ratio * a.y, ellipse.ratio * a.x};
    const double qx = p.x - ellipse.center.x;
    const double qy = p.y - ellipse.center.y;
    // The direction of F^-1 (p - center): (q x b, a x q), up to det > 0.
    double cs = (qx * b.y) - (qy * b.x);
    double sn = (a.x * qy) - (a.y * qx);
    double length = norm(cs, sn);
    if (!(length > 0.0) || !std::isfinite(length)) {
        cs = 1.0;
        sn = 0.0;
    } else {
        cs /= length;
        sn /= length;
    }
    for (int step = 0; step < kNewtonSteps; ++step) {
        // e = F(cs, sn) - p; the derivative of F along the circle, and the
        // second derivative.
        const double ex = ((a.x * cs) + (b.x * sn)) - qx;
        const double ey = ((a.y * cs) + (b.y * sn)) - qy;
        const double tx = (b.x * cs) - (a.x * sn);
        const double ty = (b.y * cs) - (a.y * sn);
        const double sx = -((a.x * cs) + (b.x * sn));
        const double sy = -((a.y * cs) + (b.y * sn));
        const double gradient = (ex * tx) + (ey * ty);
        const double speed = (tx * tx) + (ty * ty);
        double slope = speed + (ex * sx) + (ey * sy);
        if (!(slope > 0.0)) {
            slope = speed;
        }
        if (!(slope > 0.0)) {
            break;
        }
        const double turn = std::clamp(-gradient / slope, -0.5, 0.5);
        if (turn == 0.0) {
            break;
        }
        const double nc = cs - (sn * turn);
        const double ns = sn + (cs * turn);
        length = norm(nc, ns);
        cs = nc / length;
        sn = ns / length;
    }
    return {cs, sn};
}

double turnParameter(Point2 direction) {
    double angle = robust::atan2(direction.y, direction.x);
    if (angle < 0.0) {
        angle += kFullTurn;
    }
    return angle >= kFullTurn ? 0.0 : angle;
}

double reducedParameter(double parameter) {
    double reduced = std::fmod(parameter, kFullTurn);
    if (reduced < 0.0) {
        reduced += kFullTurn;
    }
    return reduced >= kFullTurn ? 0.0 : reduced;
}

// --- The pairs ------------------------------------------------------------------

Result<PairIntersection> intersectPair(const AnyCurve& first, Extension firstExtension,
                                       const AnyCurve& second, Extension secondExtension) {
    if (auto diagnosis = checkAnyCurve(first, 0)) {
        return *diagnosis;
    }
    if (auto diagnosis = checkAnyCurve(second, 1)) {
        return *diagnosis;
    }
    if (std::holds_alternative<Spline>(first) || std::holds_alternative<Spline>(second)) {
        PairIntersection pair;
        pair.intersections = intersectWithSpline(first, firstExtension, second, secondExtension);
        pair.band = kRelativeSplineBand * std::max(anyMagnitude(first), anyMagnitude(second));
        return pair;
    }
    const auto* firstEllipse = std::get_if<Ellipse>(&first);
    const auto* secondEllipse = std::get_if<Ellipse>(&second);
    if (firstEllipse != nullptr && secondEllipse != nullptr) {
        return ellipsePair(*firstEllipse, firstExtension, *secondEllipse, secondExtension);
    }
    if (firstEllipse != nullptr) {
        return ellipseCurvePair(*firstEllipse, firstExtension, asCurve(second), secondExtension,
                                true);
    }
    if (secondEllipse != nullptr) {
        return ellipseCurvePair(*secondEllipse, secondExtension, asCurve(first), firstExtension,
                                false);
    }
    return curvePair(asCurve(first), firstExtension, asCurve(second), secondExtension);
}

}  // namespace solid_space::geom2d::detail

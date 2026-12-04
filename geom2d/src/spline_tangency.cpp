// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// tangentsFrom() and perpendicularFeet() of any_tangency.hpp, and the search
// common to them and to nearest() of spline.hpp (spline_feet.hpp; stage 0.4,
// package PS7; ADR 0022, point 8).
//
// Where the solutions come from. The curve is the union of its spans of
// positive length (spline_meaning.hpp); a constant span is one point, the one
// of the knots around it. So a solution is
// - a root of the condition inside a span (searchSpan(), spline_feet.hpp);
// - a joint: a knot between two spans that are not constant, or the point of a
//   run of constant spans between them, where the curve arrives with the
//   first nonzero derivative of the span on the left and leaves with that of
//   the span on the right (one-sided tangents, the corners of spline.hpp
//   among them: at a corner either one-sided tangent counts, #363);
// - an end of an open spline, with the one-sided tangent of the curve there,
//   or the seam of a closed one, with the tangents of its two sides.
// The joints and the ends are decided exactly (exactCondition(), with the
// exact point and the exact first nonzero derivatives of spline_meaning.hpp):
// it costs nothing, and it is what makes an end, a corner, and the given
// point when it lies on the curve at a knot come out exactly. An outcome of
// the roots that touches an end of its span without being a simple root inside
// it (a group, an unresolved interval, or a simple root reduced to the end)
// is that knot or the band around it: the knot is decided at its joint or end,
// and the outcome adds nothing (inside the band any number of points may be
// listed, any_tangency.hpp). A simple root whose interval touches an end of the
// span is not the end: roots() certifies the sign of the polynomial at the
// ends of a simple root's interval, so the root lies strictly inside it.
//
// Inside a span, an outcome where the curve may be stationary is first
// decided at its suspects (spline_feet.hpp); otherwise
// - a simple root is one exact solution: its point is the one at the middle
//   of the narrowed interval, within 2^-47 N of the exact root point, rounded
//   by roundedPointAt() within kRelativePointError * M = 2^-48 M more: within
//   kRelativeNearestError * N of the exact point;
// - a group lies in the band (spline_feet.hpp): one point, at its middle,
//   stands for it;
// - an unresolved interval (bernstein.hpp) is decided on its two ends, as the
//   PS4 card says for its unresolved cells: the polynomial cannot be told from
//   zero there within the errors of its coefficients, below the band
//   (spline_feet.hpp), and the solution, if any, is taken at a point that the
//   doubles can hold (#337). The exact condition at the two ends: zero at one
//   of them gives that end, opposite signs give the lower one, otherwise
//   nothing (a double root, a tangency in the band). An interval of nothing
//   (coefficientLimit, an overflow beyond any real use) is decided the same
//   way.
//
// The stretches (#350). The spans where the condition holds everywhere are
// joined into runs over the constant spans between them; a run is one
// SplineStretch from the start of its first span to the end of its last. Its
// ends and every point inside it, the knots of constant spans next to it
// included, are not repeated in points. On a closed spline a run that ends at
// the seam and one that starts there are one stretch through the seam, listed
// last (by its start); one run around the whole curve is the whole stretch.
//
// The positions. A point at u_p is atStart, one at u_n atEnd on an open
// spline; on a closed one u_n is the seam, atStart with u_p (#354). The point
// is roundedPointAt() of its parameter: at the ends, the points of endpoints(),
// bit for bit. The points are listed in increasing order of the parameter,
// each parameter once.
//
// Determinism (ADR 0008, point 5): the same data take the same steps in the
// same order; no trigonometry (ADR 0019, point 10).

#include "bernstein.hpp"
#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "spline_feet.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace detail {
namespace {

using exact::Dyadic;
using exact::Interval;
using exact::intervalOf;
using robust::Sign;

// The bounds of the thresholds below are products and quotients of a few
// doubles, each rounded once (a relative error of 2^-53): this factor keeps
// the lower one below the exact value it stands for, the upper one above.
constexpr double kRoundedDown = 1.0 - 0x1p-45;
constexpr double kRoundedUp = 1.0 + 0x1p-45;
// A piece is halved while its threshold is below 1/kLooseRatio of the one of
// its upper bounds (spline_feet.hpp).
constexpr double kLooseRatio = 16.0;
// The narrowing of the simple roots: w * max |C'| <= kNarrowing * N.
constexpr double kNarrowing = 0x1p-47;
// The nearest() threshold keeps the change of the distance along a group
// below kGroupShare * e (spline_feet.hpp).
constexpr double kGroupShare = 0.25;
// A threshold is used only when above this many times the largest radius of
// the coefficients of the piece (bernstein.hpp, "The end": a group needs the
// threshold above twice the radii).
constexpr double kRadiusMargin = 4.0;
// The points where a piece may be halved, as fractions of it: the middle
// first, then closer and closer to the ends (as roots() of bernstein.cpp).
// The most doubles of an interval looked at one by one for a stationary point.
constexpr std::size_t kFewDoubles = 8;
constexpr std::array<double, 5> kSplitFractions{0.5, 0.4375, 0.5625, 0.375, 0.625};

// The least |x| over a range, zero when it may contain zero.
double lowerAbs(BernsteinRange range) noexcept {
    if (range.lower > 0.0) {
        return range.lower;
    }
    if (range.upper < 0.0) {
        return -range.upper;
    }
    return 0.0;
}

// The largest |x| over a range (infinite for a range of nothing).
double upperAbs(BernsteinRange range) noexcept {
    return std::max(std::fabs(range.lower), std::fabs(range.upper));
}

bool awayFromZero(BernsteinRange range) noexcept {
    return range.lower > 0.0 || range.upper < 0.0;
}

// True when an interval may hold zero (or says nothing).
bool mayBeZero(const Interval& value) noexcept {
    return !exact::isKnown(value) || std::fabs(value.centre) <= value.radius;
}

// The range of a polynomial on [lower, upper], also when the interval is a
// single parameter.
BernsteinRange rangeBetween(const BernsteinPolynomial& p, double lower, double upper) {
    if (lower < upper) {
        return rangeOn(p, lower, upper);
    }
    const Interval value = valueAt(p, lower);
    if (!exact::isKnown(value)) {
        return {-std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    }
    if (mayBeZero(value)) {
        return {-1.0, 1.0};  // Only whether it may be zero is read.
    }
    return value.centre > 0.0 ? BernsteinRange{value.centre - value.radius, value.centre}
                              : BernsteinRange{value.centre, value.centre + value.radius};
}

// The polynomials of a span (spline_feet.hpp): W, D, V and the condition, on
// the parameter interval of the span.
struct SpanPolynomials {
    BernsteinPolynomial weight;
    BernsteinPolynomial dx;
    BernsteinPolynomial dy;
    BernsteinPolynomial vx;
    BernsteinPolynomial vy;
    BernsteinPolynomial condition;
};

SpanPolynomials polynomialsOf(const SplineMeaning& spline, std::size_t index, Point2 point,
                              FootKind kind) {
    const auto& span = spline.spans[index];
    std::vector<Interval> xs;
    std::vector<Interval> ys;
    std::vector<Interval> ws;
    xs.reserve(span.points.size());
    ys.reserve(span.points.size());
    ws.reserve(span.points.size());
    for (const auto& coefficient : span.points) {
        xs.push_back(coefficient.x);
        ys.push_back(coefficient.y);
        ws.push_back(coefficient.w);
    }
    const BernsteinPolynomial x(span.start, span.end, std::move(xs));
    const BernsteinPolynomial y(span.start, span.end, std::move(ys));
    BernsteinPolynomial w(span.start, span.end, std::move(ws));
    BernsteinPolynomial dx = x - (intervalOf(point.x) * w);
    BernsteinPolynomial dy = y - (intervalOf(point.y) * w);
    const BernsteinPolynomial slopeX = derivative(dx);
    const BernsteinPolynomial slopeY = derivative(dy);
    const BernsteinPolynomial slopeW = derivative(w);
    BernsteinPolynomial vx = (slopeX * w) - (dx * slopeW);
    BernsteinPolynomial vy = (slopeY * w) - (dy * slopeW);
    BernsteinPolynomial condition =
        kind == FootKind::perpendicular
            ? (w * ((dx * slopeX) + (dy * slopeY))) - (slopeW * ((dx * dx) + (dy * dy)))
            : (dx * slopeY) - (dy * slopeX);
    return SpanPolynomials{std::move(w),  std::move(dx), std::move(dy),
                           std::move(vx), std::move(vy), std::move(condition)};
}

// The thresholds of a piece (spline_feet.hpp): `lower` is the one used, below
// the band at every point of the piece; `upper` is the same with the upper
// bounds, to tell how loose the bounds are.
struct Thresholds {
    double lower = 0.0;
    double upper = 0.0;
};

Thresholds thresholdsOn(const SpanPolynomials& polynomials, FootSearch search, double lower,
                        double upper, double magnitude) {
    const BernsteinRange weight = rangeOn(polynomials.weight, lower, upper);
    const BernsteinRange vx = rangeOn(polynomials.vx, lower, upper);
    const BernsteinRange vy = rangeOn(polynomials.vy, lower, upper);
    const double weightLow = std::max(weight.lower, 0.0);
    const double weightHigh = upperAbs(weight);
    const double speedLow = std::max(lowerAbs(vx), lowerAbs(vy));
    const double speedHigh = upperAbs(vx) + upperAbs(vy);
    const double band = kRelativeSplineBand * magnitude;
    double low = search == FootSearch::tangents ? speedLow : weightLow * speedLow;
    double high = search == FootSearch::tangents ? speedHigh : weightHigh * speedHigh;
    double factorLow = band;
    double factorHigh = band;
    if (search == FootSearch::nearest) {
        // |C - p| = |D| / W and |C'| = |V| / W^2 over the piece.
        const BernsteinRange dx = rangeOn(polynomials.dx, lower, upper);
        const BernsteinRange dy = rangeOn(polynomials.dy, lower, upper);
        const double distanceLow = std::max(lowerAbs(dx), lowerAbs(dy)) / weightHigh;
        const double distanceHigh = (upperAbs(dx) + upperAbs(dy)) / weightLow;
        const double width = upper - lower;
        const double lengthHigh = width * (speedHigh / (weightLow * weightLow));
        const double lengthLow = width * (speedLow / (weightHigh * weightHigh));
        const double share = kGroupShare * kRelativeNearestError * magnitude;
        factorLow = std::min(band, share * distanceLow / lengthHigh);
        factorHigh = std::min(band, share * distanceHigh / lengthLow);
    }
    low = low * factorLow * kRoundedDown;
    high = high * factorHigh * kRoundedUp;
    Thresholds result;
    result.lower = std::isfinite(low) && low > 0.0 ? low : 0.0;
    result.upper = std::isnan(high) ? std::numeric_limits<double>::infinity() : high;
    return result;
}

// Adds an outcome, joining it with the previous one when both are groups (or
// unresolved intervals with the same reason) that touch, and dropping an
// outcome equal to the previous one (a root on the split point of two pieces).
void append(std::vector<BernsteinRoot>& outcomes, const BernsteinRoot& root) {
    if (!outcomes.empty()) {
        auto& last = outcomes.back();
        if (last.kind == root.kind && last.lower == root.lower && last.upper == root.upper) {
            return;
        }
        if (last.kind == root.kind && root.kind != BernsteinRootKind::simple &&
            last.reason == root.reason && last.upper >= root.lower) {
            last.upper = std::max(last.upper, root.upper);
            return;
        }
    }
    outcomes.push_back(root);
}

// The largest radius of the coefficients (infinite when one says nothing).
double largestRadius(const BernsteinPolynomial& p) noexcept {
    double largest = 0.0;
    for (const auto& coefficient : p.coefficients()) {
        if (!exact::isKnown(coefficient)) {
            return std::numeric_limits<double>::infinity();
        }
        largest = std::max(largest, coefficient.radius);
    }
    return largest;
}

// Where a piece is halved: the first of kSplitFractions where the polynomial
// is certainly not zero, so that no root lies on the end of a piece, else the
// middle; nothing when no double lies strictly inside the piece.
std::optional<double> splitPoint(const BernsteinPolynomial& p) {
    const double lower = p.lower();
    const double upper = p.upper();
    std::optional<double> middle;
    for (const double fraction : kSplitFractions) {
        const double point = lower + ((upper - lower) * fraction);
        if (point <= lower || upper <= point) {
            continue;
        }
        if (!middle) {
            middle = point;
        }
        if (exact::certainSign(valueAt(p, point))) {
            return point;
        }
    }
    return middle;
}

// The outcomes of the condition over its span, piece by piece
// (spline_feet.hpp), in increasing order.
std::vector<BernsteinRoot> collect(const SpanPolynomials& polynomials, FootSearch search,
                                   double magnitude) {
    struct Piece {
        double lower = 0.0;
        double upper = 0.0;
        int depth = 0;
    };

    const auto& condition = polynomials.condition;
    std::vector<BernsteinRoot> outcomes;
    std::vector<Piece> pending{Piece{condition.lower(), condition.upper(), 0}};
    while (!pending.empty()) {
        const Piece piece = pending.back();
        pending.pop_back();
        const bool whole = piece.lower == condition.lower() && piece.upper == condition.upper();
        const BernsteinPolynomial local =
            whole ? condition : restricted(condition, piece.lower, piece.upper);
        if (awayFromZero(range(local))) {
            continue;
        }
        if (awayFromZero(range(derivative(local)))) {
            for (const auto& root : roots(local, 0.0)) {
                append(outcomes, root);
            }
            continue;
        }
        const Thresholds thresholds =
            thresholdsOn(polynomials, search, piece.lower, piece.upper, magnitude);
        const auto middle = splitPoint(local);
        if (middle && piece.depth < kMaxPieceDepth &&
            thresholds.lower * kLooseRatio < thresholds.upper) {
            pending.push_back(Piece{*middle, piece.upper, piece.depth + 1});
            pending.push_back(Piece{piece.lower, *middle, piece.depth + 1});
            continue;
        }
        // A threshold not well above the radii of the coefficients would make
        // roots() divide down to the bottom where the polynomial cannot be told
        // from zero (bernstein.hpp, "The end"); zero settles those parts at
        // once, as unresolved intervals.
        const double threshold =
            thresholds.lower > kRadiusMargin * largestRadius(local) ? thresholds.lower : 0.0;
        for (const auto& root : roots(local, threshold)) {
            append(outcomes, root);
        }
    }
    return outcomes;
}

// True when every coefficient of the polynomial may be zero: the only case
// where it may be the zero polynomial.
bool mayVanish(const BernsteinPolynomial& p) {
    return std::ranges::all_of(p.coefficients(), mayBeZero);
}

// The shortest double of [lower, upper]: the one with the fewest significant
// bits, a multiple of the largest power of two that has one in the interval.
double shortestDouble(double lower, double upper) noexcept {
    if (lower <= 0.0 && 0.0 <= upper) {
        return 0.0;
    }
    int exponent = std::ilogb(std::max(std::fabs(lower), std::fabs(upper))) + 1;
    while (true) {
        const double step = std::ldexp(1.0, exponent);
        const double multiple = std::ceil(lower / step) * step;
        if (multiple <= upper || step <= std::numeric_limits<double>::denorm_min()) {
            return std::clamp(multiple, lower, upper);
        }
        --exponent;
    }
}

// The doubles of [lower, upper] when they are at most kFewDoubles, otherwise
// its middle and its ends.
void addDoubles(double lower, double upper, std::vector<double>& doubles) {
    std::vector<double> all;
    double u = lower;
    for (std::size_t i = 0; i <= kFewDoubles && u <= upper; ++i) {
        all.push_back(u);
        u = std::nextafter(u, std::numeric_limits<double>::infinity());
    }
    if (all.size() <= kFewDoubles) {
        doubles.insert(doubles.end(), all.begin(), all.end());
    } else {
        doubles.insert(doubles.end(), {middleParameter(lower, upper), lower, upper});
    }
}

// The suspects of a stationary outcome (spline_feet.hpp), in order, each once.
std::vector<double> suspectsOf(const SpanPolynomials& polynomials, const BernsteinRoot& root) {
    std::vector<double> suspects{shortestDouble(root.lower, root.upper),
                                 middleParameter(root.lower, root.upper), root.lower, root.upper};
    if (root.lower < root.upper) {
        for (const auto* component : {&polynomials.vx, &polynomials.vy}) {
            const BernsteinPolynomial local = restricted(*component, root.lower, root.upper);
            for (const auto& zero : roots(local, 0.0)) {
                const auto narrow = narrowed(local, zero, 0.0);
                addDoubles(narrow.lower, narrow.upper, suspects);
            }
        }
    }
    std::vector<double> unique;
    for (const double u : suspects) {
        if (std::ranges::find(unique, u) == unique.end()) {
            unique.push_back(u);
        }
    }
    return unique;
}

// True when the condition holds at every point of the span, decided exactly
// at 3 p distinct doubles of it (spline_feet.hpp).
bool vanishesOnSpan(const SplineMeaning& spline, std::size_t index, Point2 point, FootKind kind) {
    const auto& span = spline.spans[index];
    const auto count = 3 * static_cast<std::size_t>(spline.spline.degree);
    const double width = span.end - span.start;
    std::vector<double> parameters;
    parameters.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double fraction = static_cast<double>(i) / static_cast<double>(count - 1);
        const double u = i + 1 == count
                             ? span.end
                             : std::clamp(span.start + (width * fraction), span.start, span.end);
        if (!parameters.empty() && !(u > parameters.back())) {
            return false;
        }
        parameters.push_back(u);
    }
    return std::ranges::all_of(parameters, [&](double u) {
        const auto slope = firstDerivative(spline, index, u);
        if (!slope) {
            return false;  // Unreachable: the span is not constant.
        }
        // C'(u) = 0 makes the condition zero there.
        return slope->order > 1 ||
               exactCondition(exactPointAt(spline, u), point, slope->value, kind) == Sign::zero;
    });
}

// The exact condition at a parameter of a span, with the first nonzero
// derivative of that span there.
Sign conditionAt(const SplineMeaning& spline, std::size_t index, double u, Point2 point,
                 FootKind kind) {
    const auto slope = firstDerivative(spline, index, u);
    if (!slope) {
        return Sign::zero;  // Unreachable: the span is not constant.
    }
    return exactCondition(exactPointAt(spline, u), point, slope->value, kind);
}

// Where the curve may be stationary on an outcome (spline_feet.hpp): the
// first of its suspects where the first derivative is zero exactly, and
// whether the condition holds there with the first nonzero one; nothing when
// there is none.
struct StationaryPoint {
    double parameter = 0.0;
    bool holds = false;
};

std::optional<StationaryPoint> stationaryPoint(const SplineMeaning& spline, std::size_t index,
                                               const SpanOutcome& outcome, Point2 point,
                                               FootKind kind) {
    for (const double u : outcome.suspects) {
        const auto slope = firstDerivative(spline, index, u);
        if (slope && slope->order > 1) {
            return StationaryPoint{u, exactCondition(exactPointAt(spline, u), point, slope->value,
                                                     kind) == Sign::zero};
        }
    }
    return std::nullopt;
}

// An unresolved interval, decided on its two ends (see the top of the file).
std::optional<double> unresolvedRoot(const SplineMeaning& spline, std::size_t index,
                                     const BernsteinRoot& root, Point2 point, FootKind kind) {
    const Sign low = conditionAt(spline, index, root.lower, point, kind);
    if (low == Sign::zero) {
        return root.lower;
    }
    const Sign high = conditionAt(spline, index, root.upper, point, kind);
    if (high == Sign::zero) {
        return root.upper;
    }
    if (low != high) {
        return root.lower;
    }
    return std::nullopt;
}

// The parameter of the solution that an outcome inside a span gives, if any.
std::optional<double> solutionOf(const SplineMeaning& spline, std::size_t index,
                                 const SpanOutcome& outcome, Point2 point, FootKind kind) {
    const auto& span = spline.spans[index];
    const auto& root = outcome.root;
    const bool touchesEnd = root.lower == span.start || root.upper == span.end;
    const bool atKnot = root.kind == BernsteinRootKind::simple ? root.lower == root.upper : true;
    if (touchesEnd && atKnot) {
        return std::nullopt;  // The knot or the band around it, decided at its joint or end.
    }
    if (outcome.stationary) {
        if (const auto stationary = stationaryPoint(spline, index, outcome, point, kind)) {
            return stationary->holds ? std::optional<double>(stationary->parameter) : std::nullopt;
        }
    }
    if (root.kind == BernsteinRootKind::unresolved) {
        return unresolvedRoot(spline, index, root, point, kind);
    }
    return middleParameter(root.lower, root.upper);
}

bool holds(const ExactPoint& q, Point2 point, const ExactPoint& direction, FootKind kind) {
    return exactCondition(q, point, direction, kind) == Sign::zero;
}

// The joints between spans that are not constant (see the top of the file).
void addJoints(const SplineMeaning& spline, Point2 point, FootKind kind,
               std::vector<double>& found) {
    const auto& spans = spline.spans;
    for (std::size_t i = 0; i + 1 < spans.size(); ++i) {
        if (spans[i].constant) {
            continue;
        }
        std::size_t next = i + 1;
        while (next < spans.size() && spans[next].constant) {
            ++next;
        }
        if (next == spans.size()) {
            continue;  // The curve stays at its end from here: the end.
        }
        const double knot = spans[i].end;
        const auto arriving = firstDerivative(spline, i, knot);
        const auto leaving = firstDerivative(spline, next, spans[next].start);
        if (!arriving || !leaving) {
            continue;  // Unreachable: neither span is constant.
        }
        const ExactPoint q = exactPointAt(spline, knot);
        if (holds(q, point, arriving->value, kind) || holds(q, point, leaving->value, kind)) {
            found.push_back(knot);
        }
    }
}

// The ends of an open spline, or the seam of a closed one.
void addEnds(const SplineMeaning& spline, Point2 point, FootKind kind, std::vector<double>& found) {
    const auto& start = spline.start;
    const auto& end = spline.end;
    if (spline.closed) {
        if (holds(start.point, point, start.derivative.value, kind) ||
            holds(start.point, point, end.derivative.value, kind)) {
            found.push_back(spline.first);
        }
        return;
    }
    if (holds(start.point, point, start.derivative.value, kind)) {
        found.push_back(spline.first);
    }
    if (holds(end.point, point, end.derivative.value, kind)) {
        found.push_back(spline.last);
    }
}

// The solution at a parameter, with its position (see the top of the file).
SplinePoint solutionAt(const SplineMeaning& spline, double u) {
    if (spline.closed && u == spline.last) {
        u = spline.first;
    }
    Location location = Location::inside;
    if (u == spline.first) {
        location = Location::atStart;
    } else if (u == spline.last) {
        location = Location::atEnd;
    }
    return SplinePoint{roundedPointAt(spline, u), SplinePosition{location, u}};
}

// A run of spans where the condition holds everywhere: from its start to its
// end, and the parameters whose points it holds (with the constant spans next
// to it). A run through the seam of a closed spline wraps.
struct Run {
    double from = 0.0;
    double to = 0.0;
    double coveredFrom = 0.0;
    double coveredTo = 0.0;
    bool wraps = false;
    bool whole = false;
};

bool covers(const Run& run, double u) noexcept {
    if (run.whole) {
        return true;
    }
    if (run.wraps) {
        return u >= run.coveredFrom || u <= run.coveredTo;
    }
    return run.coveredFrom <= u && u <= run.coveredTo;
}

// The runs from the indices of their first and last spans.
std::vector<Run> runsOf(const SplineMeaning& spline,
                        const std::vector<std::pair<std::size_t, std::size_t>>& indices) {
    const auto& spans = spline.spans;
    std::vector<Run> runs;
    runs.reserve(indices.size());
    for (const auto& [first, last] : indices) {
        Run run;
        run.from = spans[first].start;
        run.to = spans[last].end;
        run.coveredFrom = spline.first;
        for (std::size_t i = first; i-- > 0;) {
            if (!spans[i].constant) {
                run.coveredFrom = spans[i].end;
                break;
            }
        }
        run.coveredTo = spline.last;
        for (std::size_t i = last + 1; i < spans.size(); ++i) {
            if (!spans[i].constant) {
                run.coveredTo = spans[i].start;
                break;
            }
        }
        runs.push_back(run);
    }
    if (spline.closed && !runs.empty() && runs.front().coveredFrom == spline.first &&
        runs.back().coveredTo == spline.last) {
        if (runs.size() == 1) {
            runs.front().whole = true;
        } else {
            Run merged = runs.back();
            merged.to = runs.front().to;
            merged.coveredTo = runs.front().coveredTo;
            merged.wraps = true;
            runs.erase(runs.begin());
            runs.back() = merged;
        }
    }
    return runs;
}

SplineSolutions assemble(const SplineMeaning& spline, std::vector<double> found,
                         const std::vector<std::pair<std::size_t, std::size_t>>& indices) {
    for (auto& u : found) {
        if (spline.closed && u == spline.last) {
            u = spline.first;
        }
    }
    std::ranges::sort(found);
    const auto repeated = std::ranges::unique(found);
    found.erase(repeated.begin(), repeated.end());
    const auto runs = runsOf(spline, indices);

    SplineSolutions result;
    for (const double u : found) {
        if (std::ranges::none_of(runs, [u](const Run& run) { return covers(run, u); })) {
            result.points.push_back(solutionAt(spline, u));
        }
    }
    for (const auto& run : runs) {
        if (run.whole) {
            const auto seam = solutionAt(spline, spline.first);
            result.stretches.push_back(SplineStretch{true, seam, seam});
        } else {
            result.stretches.push_back(
                SplineStretch{false, solutionAt(spline, run.from), solutionAt(spline, run.to)});
        }
    }
    return result;
}

}  // namespace

std::optional<Diagnosis> checkGivenPoint(Point2 point, std::size_t input) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, input,
                         "a coordinate of the point is NaN or infinite"};
    }
    if (std::fabs(point.x) > robust::kMaxCoordinate ||
        std::fabs(point.y) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, input,
                         "a coordinate of the point is beyond robust::kMaxCoordinate"};
    }
    return std::nullopt;
}

double magnitudeWith(const SplineMeaning& spline, Point2 point) noexcept {
    return std::max({spline.magnitude, std::fabs(point.x), std::fabs(point.y)});
}

double middleParameter(double lower, double upper) noexcept {
    return std::clamp(lower + (0.5 * (upper - lower)), lower, upper);
}

Sign exactCondition(const ExactPoint& q, Point2 point, const ExactPoint& direction, FootKind kind) {
    // q - point = (q.x - point.x q.w, q.y - point.y q.w) / q.w, and both
    // weights are positive: the sign is that of the numerators.
    const Dyadic ax = q.rational.x - (Dyadic(point.x) * q.weight);
    const Dyadic ay = q.rational.y - (Dyadic(point.y) * q.weight);
    const Dyadic& dx = direction.rational.x;
    const Dyadic& dy = direction.rational.y;
    if (kind == FootKind::perpendicular) {
        return ((ax * dx) + (ay * dy)).sign();
    }
    return ((ax * dy) - (ay * dx)).sign();
}

SpanFeet searchSpan(const SplineMeaning& spline, std::size_t span, Point2 point, FootKind kind,
                    FootSearch search, double magnitude) {
    assert(!spline.spans[span].constant);
    const SpanPolynomials polynomials = polynomialsOf(spline, span, point, kind);
    SpanFeet result;
    if (mayVanish(polynomials.condition) && vanishesOnSpan(spline, span, point, kind)) {
        result.stretch = true;
        return result;
    }
    const auto found = collect(polynomials, search, magnitude);
    if (found.empty()) {
        return result;
    }
    // The narrowing width: w * max |C'| <= 2^-47 N, with |C'| = |V| / W^2.
    const double weightLow = std::max(range(polynomials.weight).lower, 0.0);
    const double speed = (upperAbs(range(polynomials.vx)) + upperAbs(range(polynomials.vy))) /
                         (weightLow * weightLow) * kRoundedUp;
    double width = kNarrowing * magnitude / speed * kRoundedDown;
    if (!std::isfinite(width) || !(width > 0.0)) {
        width = 0.0;
    }
    result.outcomes.reserve(found.size());
    for (const auto& root : found) {
        SpanOutcome outcome{narrowed(polynomials.condition, root, width), false, {}};
        const BernsteinRange vx =
            rangeBetween(polynomials.vx, outcome.root.lower, outcome.root.upper);
        const BernsteinRange vy =
            rangeBetween(polynomials.vy, outcome.root.lower, outcome.root.upper);
        outcome.stationary = lowerAbs(vx) == 0.0 && lowerAbs(vy) == 0.0;
        if (outcome.stationary) {
            outcome.suspects = suspectsOf(polynomials, outcome.root);
        }
        result.outcomes.push_back(outcome);
    }
    return result;
}

Result<SplineSolutions> solutionsFrom(Point2 point, const Spline& spline, FootKind kind) {
    const auto checked = checkedSpline(spline, 0);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    if (auto diagnosis = checkGivenPoint(point, 1)) {
        return *diagnosis;
    }
    const SplineMeaning& meaning = checked.value();
    const double magnitude = magnitudeWith(meaning, point);
    const FootSearch search =
        kind == FootKind::perpendicular ? FootSearch::feet : FootSearch::tangents;
    std::vector<double> found;
    std::vector<std::pair<std::size_t, std::size_t>> runs;
    bool previousStretch = false;
    for (std::size_t i = 0; i < meaning.spans.size(); ++i) {
        if (meaning.spans[i].constant) {
            continue;
        }
        const SpanFeet feet = searchSpan(meaning, i, point, kind, search, magnitude);
        if (feet.stretch) {
            if (previousStretch) {
                runs.back().second = i;
            } else {
                runs.emplace_back(i, i);
            }
            previousStretch = true;
            continue;
        }
        previousStretch = false;
        for (const auto& outcome : feet.outcomes) {
            if (const auto u = solutionOf(meaning, i, outcome, point, kind)) {
                found.push_back(*u);
            }
        }
    }
    addJoints(meaning, point, kind, found);
    addEnds(meaning, point, kind, found);
    return assemble(meaning, std::move(found), runs);
}

}  // namespace detail

Result<SplineSolutions> tangentsFrom(Point2 point, const Spline& spline) {
    return detail::solutionsFrom(point, spline, detail::FootKind::tangent);
}

Result<SplineSolutions> perpendicularFeet(Point2 point, const Spline& spline) {
    return detail::solutionsFrom(point, spline, detail::FootKind::perpendicular);
}

}  // namespace solid_space::geom2d

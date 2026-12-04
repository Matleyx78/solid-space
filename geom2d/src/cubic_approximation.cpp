// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The certified approximation by cubic Hermite spans: the method and the
// proofs are in cubic_approximation.hpp.

#include "cubic_approximation.hpp"

#include "exact/interval.hpp"
#include "solid_space/robust/point.hpp"
#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {

namespace {

using exact::certainSign;
using exact::Interval;
using exact::intervalOf;
using exact::isKnown;
using exact::quotient;
using exact::unknownInterval;

/// The estimate accepts a span when the cubic is within this fraction of T of
/// the jets at the sample points: the certification, with 15/16 T, then has
/// room for the terms of the envelopes.
constexpr double kEstimateFraction = 0.75;

/// The certified bound of each ideal span: |D(u)| < 15/16 T (header).
constexpr double kCoverFraction = 0.9375;

/// The certified bound of |J - A| at a double knot: 1/16 T (header).
constexpr double kJunctionFraction = 0.0625;

/// The estimate looks at the parameters a + k h / 8, k = 1 ... 7: the error of
/// a Hermite cubic vanishes at the ends and has one or two humps in between.
constexpr int kEstimateDivisions = 8;

/// The point and the derivative used at an end of a span (A and V of the
/// header).
struct Node {
    double parameter = 0.0;
    Point2 point;
    Point2 velocity;
};

/// A span tried: its ends and its four Bezier points (the ideal span).
struct Candidate {
    Node from;
    Node to;
    std::array<Point2, 4> bezier;
};

bool finiteWithinDomain(Point2 p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::fabs(p.x) <= robust::kMaxCoordinate &&
           std::fabs(p.y) <= robust::kMaxCoordinate;
}

/// The centre of an interval point, when both intervals say something.
std::optional<Point2> centreOf(const IntervalPoint& value) noexcept {
    if (!isKnown(value.x) || !isKnown(value.y)) {
        return std::nullopt;
    }
    return Point2{value.x.centre, value.y.centre};
}

/// An interval around a real number that is at least |X| for the exact X of
/// `value`: the real |c| + r. Nothing when `value` says nothing.
Interval magnitudeBound(const Interval& value) noexcept {
    if (!isKnown(value)) {
        return unknownInterval();
    }
    return intervalOf(std::fabs(value.centre)) + intervalOf(value.radius);
}

/// The double halfway between x < y, within [x, y].
double halfway(double x, double y) noexcept {
    return std::clamp(x + ((y - x) * 0.5), x, y);
}

IntervalPoint intervalPointOf(Point2 p) noexcept {
    return {intervalOf(p.x), intervalOf(p.y)};
}

IntervalPoint operator+(const IntervalPoint& p, const IntervalPoint& q) noexcept {
    return {p.x + q.x, p.y + q.y};
}

IntervalPoint operator-(const IntervalPoint& p, const IntervalPoint& q) noexcept {
    return {p.x - q.x, p.y - q.y};
}

IntervalPoint scaled(const Interval& factor, const IntervalPoint& p) noexcept {
    return {factor * p.x, factor * p.y};
}

/// The bound of the square of the length of a vector of two bounds: an
/// interval around B_x^2 + B_y^2.
Interval squaredLength(const Interval& bx, const Interval& by) noexcept {
    return (bx * bx) + (by * by);
}

/// The approximation of one curve.
class Approximator {
public:
    Approximator(const ApproximatedCurve& curve, double tolerance)
        : m_curve(curve),
          m_tolerance(tolerance),
          m_coverBound(intervalOf(tolerance) * intervalOf(kCoverFraction)),
          m_junctionBound(intervalOf(tolerance) * intervalOf(kJunctionFraction)) {}

    /// The start node of a stretch that starts at `parameter`: the given start
    /// at first, otherwise `point` (the junction already fixed by the stretch
    /// before) with the derivative from the right.
    [[nodiscard]] std::optional<Node> startNode(double parameter, Point2 point) const {
        const CurveJet jet = m_curve.jet(parameter, ParameterSide::after);
        const auto velocity = centreOf(jet.derivative);
        if (!velocity) {
            return std::nullopt;
        }
        return Node{parameter, point, *velocity};
    }

    /// The end node of a span that ends at `parameter`: the given end at last,
    /// the jet from the left at the end of a stretch, the jet from the right
    /// at an inner double knot (whose node is also the start of the next span).
    [[nodiscard]] std::optional<Node> endNode(double parameter, double stretchEnd) const {
        const bool atStretchEnd = parameter == stretchEnd;
        const CurveJet jet =
            m_curve.jet(parameter, atStretchEnd ? ParameterSide::before : ParameterSide::after);
        const auto velocity = centreOf(jet.derivative);
        if (!velocity) {
            return std::nullopt;
        }
        if (parameter == m_curve.last) {
            return Node{parameter, m_curve.closed ? m_curve.start : m_curve.end, *velocity};
        }
        const auto point = centreOf(jet.point);
        if (!point) {
            return std::nullopt;
        }
        return Node{parameter, *point, *velocity};
    }

    /// The ideal span from `from` to the parameter b, or nothing when an end
    /// cannot be evaluated or a Bezier point is not finite within the domain.
    [[nodiscard]] std::optional<Candidate> build(const Node& from, double b,
                                                 double stretchEnd) const {
        const auto to = endNode(b, stretchEnd);
        if (!to) {
            return std::nullopt;
        }
        const double third = (b - from.parameter) / 3.0;
        const Point2 inner{from.point.x + (third * from.velocity.x),
                           from.point.y + (third * from.velocity.y)};
        const Point2 outer{to->point.x - (third * to->velocity.x),
                           to->point.y - (third * to->velocity.y)};
        Candidate candidate{from, *to, {from.point, inner, outer, to->point}};
        for (const Point2& p : candidate.bezier) {
            if (!finiteWithinDomain(p)) {
                return std::nullopt;
            }
        }
        return candidate;
    }

    /// The estimate: the cubic within 3/4 T of the centres of the jets at
    /// seven parameters of the span. Not a proof: certify() decides.
    [[nodiscard]] bool estimate(const Candidate& span) const {
        const double a = span.from.parameter;
        const double h = span.to.parameter - a;
        const double limit = kEstimateFraction * m_tolerance;
        for (int k = 1; k < kEstimateDivisions; ++k) {
            const double u = std::min(a + ((h * k) / kEstimateDivisions), span.to.parameter);
            const ParameterSide side =
                u == span.to.parameter ? ParameterSide::before : ParameterSide::after;
            const auto point = centreOf(m_curve.jet(u, side).point);
            if (!point) {
                return false;
            }
            const Point2 cubic = bezierPoint(span.bezier, (u - a) / h);
            const double dx = point->x - cubic.x;
            const double dy = point->y - cubic.y;
            if (!(((dx * dx) + (dy * dy)) <= limit * limit)) {
                return false;
            }
        }
        return true;
    }

    /// The certification of the header: |D(u)| < 15/16 T on the whole span.
    [[nodiscard]] bool certify(const Candidate& span) const {
        const double a = span.from.parameter;
        const double b = span.to.parameter;
        const Interval h = intervalOf(b) - intervalOf(a);
        const std::array<IntervalPoint, 4> points{
            intervalPointOf(span.bezier[0]), intervalPointOf(span.bezier[1]),
            intervalPointOf(span.bezier[2]), intervalPointOf(span.bezier[3])};
        const std::array<IntervalPoint, 3> steps{points[1] - points[0], points[2] - points[1],
                                                 points[3] - points[2]};
        const Interval six = intervalOf(6.0);
        const IntervalPoint q0 = scaled(six, steps[1] - steps[0]);
        const IntervalPoint q1 = scaled(six, steps[2] - steps[1]);
        // A bound of |H''(s)| / h^2 for every s, each coordinate.
        const Interval hh = h * h;
        const IntervalPoint curvature{quotient(magnitudeBound(q0.x) + magnitudeBound(q1.x), hh),
                                      quotient(magnitudeBound(q0.y) + magnitudeBound(q1.y), hh)};
        const Interval limit = m_coverBound * m_coverBound;
        const double centreLimit = m_coverBound.centre;

        std::vector<std::pair<double, double>> pieces{{a, b}};
        std::size_t used = 0;
        std::size_t blind = 0;
        while (!pieces.empty()) {
            const auto [v, w] = pieces.back();
            pieces.pop_back();
            ++used;
            if (used > kMaxCoverPieces) {
                return false;
            }
            const double m = halfway(v, w);
            const ParameterSide side = m == b ? ParameterSide::before : ParameterSide::after;
            const CurveJet jet = m_curve.jet(m, side);
            const Interval s = quotient(intervalOf(m) - intervalOf(a), h);
            const auto [cubic, cubicDerivative] = bezierJet(points, steps, s);
            const IntervalPoint difference = jet.point - cubic;
            if (!isKnown(difference.x) || !isKnown(difference.y)) {
                return false;
            }
            const double dx = difference.x.centre;
            const double dy = difference.y.centre;
            if (!(((dx * dx) + (dy * dy)) < centreLimit * centreLimit)) {
                return false;
            }
            const IntervalPoint envelope = m_curve.envelope(v, w);
            // Without the optional derivative envelope only the point bound.
            const IntervalPoint derivatives =
                m_curve.derivativeEnvelope ? m_curve.derivativeEnvelope(v, w)
                                           : IntervalPoint{unknownInterval(), unknownInterval()};
            const IntervalPoint slope{quotient(cubicDerivative.x, h),
                                      quotient(cubicDerivative.y, h)};
            const PieceTerms terms{difference, derivatives - slope, envelope - cubic, slope,
                                   curvature};
            const bool settled =
                settles(terms, magnitudeBound(intervalOf(m) - intervalOf(v)), limit) &&
                settles(terms, magnitudeBound(intervalOf(w) - intervalOf(m)), limit);
            if (settled) {
                continue;
            }
            // Envelopes that say nothing for a coordinate: halving may help a
            // few times (a wide interval may lose what a narrow one keeps).
            const bool saysNothing = (!isKnown(envelope.x) && !isKnown(derivatives.x)) ||
                                     (!isKnown(envelope.y) && !isKnown(derivatives.y));
            if (saysNothing) {
                ++blind;
                if (blind > kMaxBlindPieces) {
                    return false;
                }
            }
            if (m <= v || m >= w) {
                return false;
            }
            // Left to right: the right half waits under the left one.
            pieces.emplace_back(m, w);
            pieces.emplace_back(v, m);
        }
        return true;
    }

    /// Whether |J - A| < T / 16 at a double knot, with L and R the control
    /// points on its two sides and the knots before, at and after it.
    [[nodiscard]] bool junctionClose(Point2 left, Point2 right, Point2 node, double before,
                                     double at, double after) const {
        const Interval previous = intervalOf(at) - intervalOf(before);
        const Interval next = intervalOf(after) - intervalOf(at);
        const Interval total = previous + next;
        const Interval jx =
            quotient((next * intervalOf(left.x)) + (previous * intervalOf(right.x)), total);
        const Interval jy =
            quotient((next * intervalOf(left.y)) + (previous * intervalOf(right.y)), total);
        const Interval bx = magnitudeBound(jx - intervalOf(node.x));
        const Interval by = magnitudeBound(jy - intervalOf(node.y));
        const auto sign = certainSign((m_junctionBound * m_junctionBound) - squaredLength(bx, by));
        return sign == robust::Sign::positive;
    }

private:
    /// What a piece of the cover needs for the two bounds of the header.
    struct PieceTerms {
        IntervalPoint difference;  // D(m)
        IntervalPoint slopeGap;    // E' - H'(s_m) / h (nothing without E')
        IntervalPoint pointGap;    // E - H(s_m)
        IntervalPoint slope;       // H'(s_m) / h
        IntervalPoint curvature;   // bound of |H''| / h^2
    };

    /// Whether |D(u)| < 15/16 T on the half of a piece at distance at most d
    /// from m, with `distance` an interval around a real at least d.
    [[nodiscard]] static bool settles(const PieceTerms& terms, const Interval& distance,
                                      const Interval& limit) {
        const auto bound = [&](const Interval& difference, const Interval& slopeGap,
                               const Interval& pointGap, const Interval& slope,
                               const Interval& curvature) {
            const Interval drift = distance * curvature;
            const Interval fromSlope =
                magnitudeBound(difference) + (distance * (magnitudeBound(slopeGap) + drift));
            const Interval fromPoint =
                magnitudeBound(pointGap) + (distance * (magnitudeBound(slope) + drift));
            // Both are bounds: take the one with the smaller centre.
            if (!isKnown(fromSlope)) {
                return fromPoint;
            }
            if (isKnown(fromPoint) && fromPoint.centre < fromSlope.centre) {
                return fromPoint;
            }
            return fromSlope;
        };
        const Interval bx = bound(terms.difference.x, terms.slopeGap.x, terms.pointGap.x,
                                  terms.slope.x, terms.curvature.x);
        const Interval by = bound(terms.difference.y, terms.slopeGap.y, terms.pointGap.y,
                                  terms.slope.y, terms.curvature.y);
        return certainSign(limit - squaredLength(bx, by)) == robust::Sign::positive;
    }

    /// H(s) and H'(s) by de Casteljau, with intervals.
    [[nodiscard]] static std::pair<IntervalPoint, IntervalPoint> bezierJet(
        const std::array<IntervalPoint, 4>& points, const std::array<IntervalPoint, 3>& steps,
        const Interval& s) {
        const IntervalPoint p0 = points[0] + scaled(s, steps[0]);
        const IntervalPoint p1 = points[1] + scaled(s, steps[1]);
        const IntervalPoint p2 = points[2] + scaled(s, steps[2]);
        const IntervalPoint r0 = p0 + scaled(s, p1 - p0);
        const IntervalPoint r1 = p1 + scaled(s, p2 - p1);
        const IntervalPoint gap = r1 - r0;
        return {r0 + scaled(s, gap), scaled(intervalOf(3.0), gap)};
    }

    /// H(s) in doubles, for the estimate.
    [[nodiscard]] static Point2 bezierPoint(const std::array<Point2, 4>& b, double s) noexcept {
        const auto lerp = [s](Point2 p, Point2 q) {
            return Point2{p.x + (s * (q.x - p.x)), p.y + (s * (q.y - p.y))};
        };
        const Point2 p0 = lerp(b[0], b[1]);
        const Point2 p1 = lerp(b[1], b[2]);
        const Point2 p2 = lerp(b[2], b[3]);
        return lerp(lerp(p0, p1), lerp(p1, p2));
    }

    const ApproximatedCurve& m_curve;
    double m_tolerance;
    Interval m_coverBound;
    Interval m_junctionBound;
};

/// The accepted span from `from`, as long as the search finds, ending at most
/// at `stretchEnd`; nothing when no span can be accepted.
std::optional<Candidate> nextSpan(const Approximator& approximator, const Node& from,
                                  double stretchEnd) {
    const double x = from.parameter;
    std::optional<Candidate> best;
    // The longest span on the estimate: the whole rest of the stretch, or a
    // halving of it, then a bisection toward the first refused end.
    auto whole = approximator.build(from, stretchEnd, stretchEnd);
    if (whole && approximator.estimate(*whole)) {
        best = whole;
    } else {
        double refused = stretchEnd;
        for (int step = 0; step < kMaxHalvings && !best; ++step) {
            const double b = halfway(x, refused);
            if (b <= x || b >= refused) {
                return std::nullopt;
            }
            auto candidate = approximator.build(from, b, stretchEnd);
            if (candidate && approximator.estimate(*candidate)) {
                best = candidate;
            } else {
                refused = b;
            }
        }
        if (!best) {
            return std::nullopt;
        }
        for (int step = 0; step < kRefinements; ++step) {
            const double accepted = best->to.parameter;
            const double b = halfway(accepted, refused);
            if (b <= accepted || b >= refused) {
                break;
            }
            auto candidate = approximator.build(from, b, stretchEnd);
            if (candidate && approximator.estimate(*candidate)) {
                best = candidate;
            } else {
                refused = b;
            }
        }
    }
    // The proof, halving the span while it is refused.
    std::optional<Candidate> candidate = best;
    double b = candidate->to.parameter;
    for (int step = 0; step < kMaxHalvings; ++step) {
        if (candidate && approximator.certify(*candidate)) {
            return candidate;
        }
        const double shorter = halfway(x, b);
        if (shorter <= x || shorter >= b) {
            return std::nullopt;
        }
        b = shorter;
        candidate = approximator.build(from, b, stretchEnd);
    }
    return std::nullopt;
}

}  // namespace

CubicApproximation approximateWithCubics(const ApproximatedCurve& curve, double tolerance,
                                         std::size_t maxControlPoints) {
    assert(curve.jet && curve.envelope);
    assert(std::isfinite(curve.first) && std::isfinite(curve.last) && curve.first < curve.last);
    assert(std::isfinite(tolerance) && tolerance > 0.0);
    assert(std::adjacent_find(curve.breaks.begin(), curve.breaks.end(),
                              [](double x, double y) { return !(x < y); }) == curve.breaks.end());
    assert(curve.breaks.empty() ||
           (curve.first < curve.breaks.front() && curve.breaks.back() < curve.last));
    const std::size_t cap = std::min(maxControlPoints, kMaxApproximationControlPoints);
    if (!finiteWithinDomain(curve.start) || (!curve.closed && !finiteWithinDomain(curve.end))) {
        return CubicApproximation{};
    }

    // The stretches between the breaks, and the spans of each.
    std::vector<double> stretches;
    stretches.reserve(curve.breaks.size() + 2);
    stretches.push_back(curve.first);
    stretches.insert(stretches.end(), curve.breaks.begin(), curve.breaks.end());
    stretches.push_back(curve.last);

    const Approximator approximator(curve, tolerance);
    std::vector<Candidate> spans;
    // The knots between spans that are triple: the breaks, then the double
    // knots whose junction is not certified.
    std::vector<bool> triple;
    Point2 junction = curve.start;
    for (std::size_t stretch = 0; stretch + 1 < stretches.size(); ++stretch) {
        const double stretchEnd = stretches[stretch + 1];
        auto from = approximator.startNode(stretches[stretch], junction);
        if (!from) {
            return CubicApproximation{};
        }
        while (from->parameter < stretchEnd) {
            auto span = nextSpan(approximator, *from, stretchEnd);
            if (!span) {
                return CubicApproximation{};
            }
            if (!spans.empty()) {
                triple.push_back(from->parameter == stretches[stretch]);
            }
            const Node to = span->to;
            spans.push_back(*span);
            if (2 + (2 * spans.size()) + curve.breaks.size() > cap) {
                return CubicApproximation{};
            }
            from = to;
        }
        junction = from->point;
    }

    // The double knots: J within T / 16 of A, or the knot becomes triple.
    std::size_t triples = 0;
    for (std::size_t k = 0; k < triple.size(); ++k) {
        if (!triple[k]) {
            const Candidate& left = spans[k];
            const Candidate& right = spans[k + 1];
            triple[k] = !approximator.junctionClose(left.bezier[2], right.bezier[1],
                                                    right.bezier[0], left.from.parameter,
                                                    right.from.parameter, right.to.parameter);
        }
        if (triple[k]) {
            ++triples;
        }
    }
    if (2 + (2 * spans.size()) + triples > cap) {
        return CubicApproximation{};
    }

    CubicApproximation result;
    result.outcome = CubicApproximationOutcome::done;
    Spline& spline = result.spline;
    spline.degree = 3;
    spline.knots.assign(4, curve.first);
    spline.controlPoints.push_back(curve.start);
    for (std::size_t k = 0; k < spans.size(); ++k) {
        spline.controlPoints.push_back(spans[k].bezier[1]);
        spline.controlPoints.push_back(spans[k].bezier[2]);
        if (k + 1 < spans.size()) {
            const double knot = spans[k].to.parameter;
            spline.knots.insert(spline.knots.end(), triple[k] ? 3 : 2, knot);
            if (triple[k]) {
                spline.controlPoints.push_back(spans[k].bezier[3]);
            }
        }
    }
    spline.knots.insert(spline.knots.end(), 4, curve.last);
    spline.controlPoints.push_back(curve.closed ? curve.start : curve.end);
    return result;
}

}  // namespace solid_space::geom2d::detail

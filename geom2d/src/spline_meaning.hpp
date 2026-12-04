// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The exact meaning of a spline (spline.hpp; ADR 0019, points 2-6 and 10, and
// "Che cosa lo rende possibile"). Internal to geom2d: nothing here is part of
// the public contract. Stage 0.4, package PS2; the packages that decide about
// splines (PS3-PS16) build on it without changing it.
//
// What is here:
// - the checking of the data, in the order of spline.hpp, with and without the
//   degenerate curve (checkSplineData(), checkSpline());
// - the prepared form of a valid spline (SplineMeaning, checkedSpline()): the
//   useful interval, the control points that the curve uses, whether it is
//   clamped at each end, the magnitude M, and the rational Bezier arc of every
//   knot span of positive length, in homogeneous coordinates, with
//   coefficients that are intervals around the exact ones;
// - evaluations with a guaranteed error: the point and the derivatives up to
//   any order at a parameter (derivativesAt()), the blossom of a span
//   (blossom(), which gives the Bezier coefficients of any stretch of it), and
//   the envelope of the points and of the first derivative over an interval
//   of parameters (envelope()), for discarding, subdividing and certifying;
// - the exact evaluations: the exact point at a parameter (exactPointAt()),
//   the first nonzero one-sided derivative at a parameter
//   (firstDerivative());
// - the corners (corners()): the inner knots repeated degree or degree + 1
//   times where the curve arrives in one direction and leaves in another;
// - the ends and the extension (SplineEnd): the exact ends, the closure
//   decided exactly, the direction in which the curve leaves its start and
//   arrives at its end as the limits of the chords (also at a stationary end,
//   #336), the speed of the rays and the point of a ray at a parameter;
// - the rounded point at a parameter (roundedPointAt()), within
//   kRelativePointError * max(M, |p|) of the exact point and equal bit for bit
//   to endpoints() at u_p and u_n: every function that returns a point of the
//   curve at a parameter (pointAt(), part(), nearest()...) takes it from here,
//   so the ends agree everywhere.
//
// Notation, as in spline.hpp: p the degree, n the number of control points
// P_i, u_0 ... u_(n+p) the knots, w_i the weights (all 1 for a nonrational
// spline), [u_p, u_n] the useful interval. The homogeneous curve is
//     A(u) = (X(u), Y(u), W(u)) = sum_i N_(i,p)(u) (w_i x_i, w_i y_i, w_i),
// a piecewise polynomial of degree p, and the curve is C = (X / W, Y / W).
// W is positive on the useful interval, since the weights are.
//
// The spans. The span k (p <= k < n, u_k < u_(k+1)) is the stretch
// [u_k, u_(k+1)] of the useful interval, where the curve is a single rational
// polynomial, defined by the control points P_(k-p) ... P_k. Its polynomial is
// read also at the two ends of the span, so the derivatives there are
// one-sided: from the span on the left of a knot, or from the one on its right.
//
// The blossom. The blossom B(t_1, ..., t_p) of the homogeneous polynomial of a
// span is the symmetric multi-affine function with B(u, ..., u) = A(u); it is
// computed by the generalized algorithm of de Boor, with the argument t_r at
// level r. Its values are what the knot insertion of Boehm gives: the Bezier
// coefficient j of the span is B(u_k ... u_k (p - j times), u_(k+1) ... u_(k+1)
// (j times)), and the Bezier coefficients of the stretch [a, b] of the span are
// the same with a and b. An argument may also be the unit vector of the
// parameter line (a derivative argument): then the level takes the difference
// of the two points divided by the knot gap, and
//     A^(j)(u) = p! / (p - j)! * B(u ... u (p - j times), d ... d (j times)).
// With the arguments within the span every affine level is a convex
// combination, so the intervals stay tight (ADR 0019, "Che cosa lo rende
// possibile").
//
// What is exact. The data checks, the spans, the clamping, the used control
// points, the exact ends and the closure, the stationary stretches (a span is
// constant exactly when all its control points are the same point), the order
// and the exact value of the first nonzero derivative, the corners and their
// directions are exact. The intervals contain the exact values: their centres
// and radii are deterministic (ADR 0008, point 5), so everything that a
// later package decides from them is deterministic too.
//
// All the computation is in spline_meaning.cpp (ADR 0008, point 5): sums,
// products, quotients, square roots and comparisons, no trigonometry
// (ADR 0019, point 10). The functions may allocate (exact numbers, vectors),
// so they are not noexcept.

#include "carriers.hpp"
#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/spline.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

// ---------------------------------------------------------------------------
// Checking the data

/// The first invalidValue or outOfDomain diagnosis about a spline, about the
/// given input, in the order of spline.hpp: degree, number of control points,
/// number of knots, number of weights, a NaN or infinite value (knots, then
/// control points, then weights), decreasing knots, an empty useful interval,
/// an inner knot repeated more than p + 1 times or p + 1 times between two
/// control points that are not the same point, a weight that is not
/// positive; then a coordinate or a knot beyond robust::kMaxCoordinate, and a
/// ratio of the weights beyond kMaxSplineWeightRatio. Every control point is
/// checked, also those that the curve does not use (#335). Nothing when the
/// data are valid. What magnitude() checks.
[[nodiscard]] std::optional<Diagnosis> checkSplineData(const Spline& spline, std::size_t input);

/// checkSplineData(), then degenerateCurve when all the control points that the
/// curve uses are exactly the same point (unused ones do not count, #335).
[[nodiscard]] std::optional<Diagnosis> checkSpline(const Spline& spline, std::size_t input);

/// The magnitude M of spline.hpp: the largest absolute value among the
/// coordinates of all the control points, used ones or not. Precondition:
/// checkSplineData() gives nothing.
[[nodiscard]] double splineMagnitude(const Spline& spline) noexcept;

// ---------------------------------------------------------------------------
// The prepared form

/// An interval around each exact coordinate of a point or a vector: a
/// rectangle with sides parallel to the axes that contains it.
struct IntervalPoint {
    exact::Interval x;
    exact::Interval y;
};

/// An interval around each exact homogeneous coordinate (w x, w y, w).
struct HomogeneousInterval {
    exact::Interval x;
    exact::Interval y;
    exact::Interval w;
};

/// The rational Bezier arc of a span [start, end] of positive length: the
/// homogeneous curve there is sum_j B_(j,p)(s) points[j], with
/// s = (u - start) / (end - start) and B_(j,p) the Bernstein polynomials of
/// degree p. points[j] contains the exact Bezier coefficient j (the blossom of
/// the span at start, p - j times, and end, j times); its weight is positive.
struct BezierSpan {
    /// The index k of the knot that starts the span: start = u_k, end =
    /// u_(k+1), control points P_(k-p) ... P_k.
    std::size_t knot = 0;
    double start = 0.0;
    double end = 0.0;
    /// p + 1 coefficients.
    std::vector<HomogeneousInterval> points;
    /// True when the control points P_(k-p) ... P_k are exactly the same point:
    /// the curve is constant on the span (a stationary stretch, #336).
    bool constant = false;
};

/// The first nonzero one-sided derivative of the curve at a parameter, exact.
struct Derivative {
    /// The order k >= 1 of the derivative: C', ..., C^(k-1) are zero there.
    int order = 1;
    /// C^(k) at the parameter, a nonzero vector read as the point (x, y) of
    /// an ExactPoint without radical.
    ExactPoint value;
};

/// One end of the curve and the ray of the extension there (spline.hpp,
/// Spline; #336).
struct SplineEnd {
    /// u_p for the start, u_n for the end.
    double parameter = 0.0;
    /// The exact end point, C(u_p) or C(u_n).
    ExactPoint point;
    /// The end as endpoints() gives it: the control point that the curve
    /// uses first (or last), bit for bit, when the knots are clamped there;
    /// the start again for the end of a closed spline; otherwise the rounded
    /// exact point, within kRelativePointError * max(M, |p|).
    Point2 rounded;
    /// u_s: where the curve leaves its start (the largest parameter with C
    /// constant on [u_p, u_s]), or the smallest parameter with C constant on
    /// [u_s, u_n] for the end. u_p (u_n) unless the end is stationary.
    double departure = 0.0;
    /// The first nonzero derivative there: from the span on the right of
    /// u_s for the start, on the left of u_s for the end.
    Derivative derivative;
    /// The velocity V of the ray: the direction in which the curve leaves its
    /// start, or arrives at its end, with length |C^(k)(u_s)|, the speed of
    /// spline.hpp. At the start V = C^(k)(u_s); at the end
    /// V = (-1)^(k + 1) C^(k)(u_s), since the curve arrives at its end along
    /// -C^(k) when k is even. The point of the ray at u (u < u_p at the start,
    /// u > u_n at the end) is point + (u - parameter) V. A vector, read as the
    /// point (x, y) of an ExactPoint without radical.
    ExactPoint velocity;
};

/// A valid spline, prepared once (checkedSpline()).
struct SplineMeaning {
    /// The data, as given.
    Spline spline;
    /// The weights, one per control point (all 1 for a nonrational spline).
    std::vector<double> weights;
    /// u_p and u_n.
    double first = 0.0;
    double last = 0.0;
    /// The control points that the curve uses: firstUsed ... lastUsed.
    std::size_t firstUsed = 0;
    std::size_t lastUsed = 0;
    /// Whether the knot of that end appears at least p + 1 times.
    bool clampedStart = false;
    bool clampedEnd = false;
    /// M, as splineMagnitude().
    double magnitude = 0.0;
    /// The spans of positive length, in order of the parameter; at least one.
    std::vector<BezierSpan> spans;
    /// The ends and the rays.
    SplineEnd start;
    SplineEnd end;
    /// The exact start and end are the same point (isClosed()).
    bool closed = false;
};

/// The length of a vector kept as an ExactPoint without radical, such as the
/// velocity of a ray (its speed |V|) or a derivative: an interval around the
/// exact length, which says nothing only when a coordinate is beyond the
/// range of the doubles.
[[nodiscard]] exact::Interval lengthOf(const ExactPoint& vector);

/// The checks of checkSpline(), then the prepared form.
[[nodiscard]] Result<SplineMeaning> checkedSpline(const Spline& spline, std::size_t input);

/// The checks of a parameter given with a spline, as pointAt() makes them
/// (spline.hpp): invalidValue for a NaN or infinite parameter; outOfDomain
/// for a parameter outside the useful interval of a closed spline, or for one
/// whose exact point on a ray has a coordinate beyond robust::kMaxCoordinate.
[[nodiscard]] std::optional<Diagnosis> checkParameter(const SplineMeaning& spline, double parameter,
                                                      std::size_t input);

// ---------------------------------------------------------------------------
// Evaluations with a guaranteed error

/// Which span a parameter at a knot belongs to.
enum class SpanSide : std::uint8_t {
    /// The span that ends at the knot (the one on the left).
    before,
    /// The span that starts at the knot (the one on the right).
    after,
};

/// The index in spans of the span that holds u, taking the side when u is a
/// knot between two spans; at u_p the first span, at u_n the last, whatever
/// the side. Precondition: u in [u_p, u_n].
[[nodiscard]] std::size_t spanAt(const SplineMeaning& spline, double u, SpanSide side);

/// The blossom of the homogeneous polynomial of a span (see above), with the
/// affine arguments and `derivatives` derivative arguments: an interval
/// around each exact coordinate. Preconditions: arguments.size() +
/// derivatives is the degree, every argument is finite. The intervals are
/// tight when the arguments lie within the span; they say nothing only for
/// data far beyond the domain.
[[nodiscard]] HomogeneousInterval blossom(const SplineMeaning& spline, std::size_t span,
                                          std::span<const double> arguments, int derivatives);

/// The Bezier coefficients of the stretch [from, to] of a span (p + 1 of
/// them): the homogeneous curve there is sum_j B_(j,p)(s) coefficient j, with
/// s = (u - from) / (to - from). Preconditions: start <= from <= to <= end
/// of the span.
[[nodiscard]] std::vector<HomogeneousInterval> stretchCoefficients(const SplineMeaning& spline,
                                                                   std::size_t span, double from,
                                                                   double to);

/// The point and its derivatives C, C', ..., C^(order) at u, from the span
/// that spanAt(u, side) gives (one-sided derivatives at a knot): an interval
/// around each exact coordinate. Preconditions: u in [u_p, u_n], order >= 0.
[[nodiscard]] std::vector<IntervalPoint> derivativesAt(const SplineMeaning& spline, double u,
                                                       int order, SpanSide side);

/// The envelope of a stretch of the curve.
struct SplineEnvelope {
    /// A rectangle that contains every point C(u) of the stretch.
    IntervalPoint point;
    /// A rectangle that contains every derivative C'(u) of the stretch, both
    /// one-sided derivatives at its inner knots.
    IntervalPoint derivative;
};

/// The envelope of the stretch [from, to] of the curve, from the Bezier
/// coefficients of the stretch: it shrinks to the point and its derivative
/// as the stretch shrinks, so subdividing tightens it. Preconditions:
/// u_p <= from <= to <= u_n.
[[nodiscard]] SplineEnvelope envelope(const SplineMeaning& spline, double from, double to);

/// The smallest interval that contains both intervals (rounded outward).
/// Nothing (an unknown interval) if either says nothing.
[[nodiscard]] exact::Interval intervalHull(const exact::Interval& a, const exact::Interval& b);

// ---------------------------------------------------------------------------
// Exact evaluations

/// The exact point C(u), a rational point (no radical) with a positive
/// weight. Precondition: u in [u_p, u_n].
[[nodiscard]] ExactPoint exactPointAt(const SplineMeaning& spline, double u);

/// The first nonzero derivative at u of the polynomial of a span, one-sided
/// when u is an end of the span. Nothing when the span is constant.
/// Precondition: u in [start, end] of the span.
[[nodiscard]] std::optional<Derivative> firstDerivative(const SplineMeaning& spline,
                                                        std::size_t span, double u);

/// The exact point of the curve or of its extension at u: C(u) in the useful
/// interval, the point of the ray before u_p or after u_n (SplineEnd).
/// Precondition: u is finite, and in [u_p, u_n] when the spline is closed.
[[nodiscard]] ExactPoint extendedPoint(const SplineMeaning& spline, double u);

// ---------------------------------------------------------------------------
// The rounded point

/// The point at u, on the curve or on a ray, rounded: within
/// kRelativePointError * max(M, |p|) of the exact point p (each coordinate
/// correctly rounded on a ray); at u_p and u_n the ends of SplineEnd, bit for
/// bit (so the control point at a clamped end, and the start again at the end
/// of a closed spline). Preconditions: checkParameter() gives nothing for u.
[[nodiscard]] Point2 roundedPointAt(const SplineMeaning& spline, double u);

// ---------------------------------------------------------------------------
// Corners

/// A corner of the curve at an inner knot.
struct SplineCorner {
    /// The inner knot, repeated p or p + 1 times.
    double parameter = 0.0;
    /// C at the knot: the control point P_(j-1), with u_j the first copy of
    /// the knot, bit for bit (for a knot repeated p + 1 times P_(j-1) and P_j
    /// are the same point).
    Point2 point;
    /// The velocity with which the curve arrives at the corner (as
    /// SplineEnd::velocity at the end of the stretch on the left) and the one
    /// with which it leaves it (as at the start of the stretch on the right).
    /// Stationary stretches next to the knot are skipped as at the ends.
    ExactPoint arriving;
    ExactPoint leaving;
};

/// The corners of the curve: the inner knots repeated p or p + 1 times where
/// the direction in which the curve arrives differs from the one in which it
/// leaves (not the same direction: a turn or a reversal), in order of the
/// parameter. A knot next to a stationary stretch that reaches an end of the
/// curve has no corner. Only these knots are looked at (the PS2 card; the
/// candidates of nearest() in spline.hpp): a point where the derivative
/// vanishes inside a span, or at a knot repeated fewer than p times, is not
/// listed, and there (q - C) . C' is zero for every q, so it is a critical
/// point of the distance all the same.
[[nodiscard]] std::vector<SplineCorner> corners(const SplineMeaning& spline);

}  // namespace solid_space::geom2d::detail

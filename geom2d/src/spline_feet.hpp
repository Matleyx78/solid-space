// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The candidates common to nearest() (spline.hpp), tangentsFrom() and
// perpendicularFeet() (any_tangency.hpp): the points of a spline found from a
// given point (stage 0.4, package PS7; ADR 0019, points 4 and 9; ADR 0022,
// point 8). Internal to geom2d: nothing here is part of the public contract.
// The computation is in spline_tangency.cpp (ADR 0008, point 5); nearest()
// is in spline_nearest.cpp.
//
// The two conditions. With p the given point, C the curve and, on a span of
// positive length, A = (X, Y, W) its homogeneous polynomial (spline_meaning.hpp)
// and D = (X - p.x W, Y - p.y W), so that C - p = D / W:
// - perpendicular, (C - p) . C' = 0. Since C' = V / W^2 with
//   V = D' W - D W' = A' W - A W' (the velocity numerator),
//       (C - p) . C' = g / W^3,  g = W (D . D') - W' (D . D),
//   a polynomial of degree at most 3 p - 1 in the parameter;
// - tangent, (C - p) x C' = 0:
//       (C - p) x C' = h / W^2,  h = D x D',
//   of degree at most 2 p - 1 (D x D = 0).
// W is positive, so g and h have the signs of the conditions. Their Bezier
// coefficients on the span are built with the arithmetic of bernstein.hpp
// (PS3) from the interval Bezier coefficients of the span (PS2), so the exact
// polynomials are members of the families, and roots() isolates their roots.
//
// The bands (spline.hpp, any_tangency.hpp; delta = kRelativeSplineBand * N).
// With T the unit tangent, (C - p) . T = g / (W |V|) and (C - p) x T = h / |V|.
// A group of roots() certifies |g| < threshold (or |h|) on its interval; on a
// piece [a, b] of the span the threshold used is
//     feet:     delta * min W * min |V|,     tangents: delta * min |V|,
// with the minima bounded from below over the piece, so on every group the
// point is a foot (a point of tangency) within delta: the band of
// perpendicularFeet() (tangentsFrom()). nearest() uses the smaller
//     min W * min |V| * min(delta, (e / 4) * rho / L),
// e = kRelativeNearestError * N, rho a lower bound of |C - p| and L an upper
// bound of the length of the curve over the piece: along a group the distance
// from p changes by at most the integral of |(C - p) . T| / |C - p| along the
// arc, below (e / 4) rho / L * L / rho = e / 4, so any point of a group is as
// near as the nearest one of the group within e / 4.
// The bounds of W, V, D and |C'| over a piece come from the convex hulls of
// their coefficients (range()), which are loose on a long piece: a piece is
// halved while its threshold is below 1/16 of the one that the upper bounds
// would give, down to kMaxPieceDepth halvings or to two consecutive doubles.
// It is halved where the condition is certainly not zero when one of a few
// points near its middle is such (as roots() divides, bernstein.cpp), so that
// no root lies on the end of a piece. A piece whose polynomial is certainly
// away from zero is skipped, and one where it is certainly monotonic is given
// to roots() with threshold zero: one simple root at most, and no need for
// the bounds. A threshold that is not above four times the largest radius of
// the coefficients of the piece is replaced by zero: with it roots() would
// divide down to the bottom where the polynomial cannot be told from zero
// (bernstein.hpp, "The end"), and with zero such parts are settled at once as
// unresolved intervals. So the threshold is zero where V or C - p may vanish
// on the piece too: there are then no groups, only simple roots and
// unresolved intervals, read as bernstein.hpp says.
//
// The stretches (#350). g is identically zero on a span exactly when every
// point of the span is a foot (an arc of a circle centred at p), h when
// every point is a point of tangency (a straight span on a line through p).
// This is decided exactly, and only when every coefficient interval of the
// polynomial contains zero (otherwise it is certainly not zero): the
// condition is evaluated exactly at 3 p distinct doubles of the span, more
// than the degree of g and of h, with the exact point (exactPointAt()) and
// the exact first derivative (firstDerivative(); a zero derivative makes the
// condition zero). A span with fewer than 3 p doubles (a parameter that the
// doubles cannot hold, #337) is never a stretch: its polynomial is then a
// group, in the band.
//
// The simple roots are narrowed (narrowed()) to a width w with
// w * max |C'| <= 2^-47 N over the span, so the exact point at any parameter
// of the narrowed interval is within 2^-47 N of the exact root point.
//
// Stationary points inside a span (V = 0, a cusp): there g and h vanish
// whatever p is, so a root there may be no solution (the tangent is then the
// direction of the first nonzero derivative). An outcome on which the lower
// bound of |V| is zero is `stationary`, and carries the doubles where the
// curve may stop (`suspects`): the shortest double of its interval (fewest
// significant bits), its middle and its ends, and the doubles of the narrowed
// simple roots of each component of V in it (all of them when they are a few,
// otherwise the middle and the ends). tangentsFrom() and perpendicularFeet()
// look at them in order and, at the first one where the first derivative is
// zero exactly, decide the condition exactly with the first nonzero one. A
// stationary point at a double that is none of these (a long double, a root of
// V that cannot be narrowed to a few doubles) is not found: the outcome is
// then read as one without a stationary point, a solution within the error of
// its interval. nearest() keeps the point: a cusp is a candidate as a corner
// is.
//
// All the computation is in spline_tangency.cpp (ADR 0008, point 5): sums,
// products, quotients, square roots and comparisons, no trigonometry
// (ADR 0019, point 10). The functions may allocate, so they are not noexcept.

#include "bernstein.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/predicates.hpp"
#include "spline_meaning.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace solid_space::geom2d::detail {

/// The condition that a solution satisfies.
enum class FootKind : std::uint8_t {
    /// (C - p) . C' = 0: a foot of the perpendicular.
    perpendicular,
    /// (C - p) x C' = 0: a point of tangency.
    tangent,
};

/// The threshold of the groups (see the top of this file).
enum class FootSearch : std::uint8_t {
    /// The band of perpendicularFeet().
    feet,
    /// The band of tangentsFrom().
    tangents,
    /// The feet of nearest(), with the distance bound.
    nearest,
};

/// The largest number of halvings of a span into pieces (see the top of this
/// file): pieces down to 2^-48 of the span, far below any group.
inline constexpr int kMaxPieceDepth = 48;

/// One outcome of the roots of the condition in a span.
struct SpanOutcome {
    /// As roots() gives it; a simple root is narrowed.
    BernsteinRoot root;
    /// True when the lower bound of |V| on the interval of the outcome is zero:
    /// the curve may be stationary there (see the top of this file).
    bool stationary = false;
    /// When stationary, the doubles where the curve may stop, in the order in
    /// which they are looked at (see the top of this file).
    std::vector<double> suspects;
};

/// What the search of a span found.
struct SpanFeet {
    /// True when the condition holds at every point of the span, decided
    /// exactly: a stretch of solutions (#350). outcomes is then empty.
    bool stretch = false;
    /// The outcomes in the span, in increasing order of the parameter;
    /// consecutive groups that touch are one group.
    std::vector<SpanOutcome> outcomes;
};

/// The checks of a point given with a spline, as side() (side.hpp) checks its
/// point: invalidValue for a NaN or infinite coordinate, outOfDomain for one
/// beyond robust::kMaxCoordinate, about the given input.
[[nodiscard]] std::optional<Diagnosis> checkGivenPoint(Point2 point, std::size_t input);

/// N: the largest of the magnitude M of the spline, |p.x| and |p.y|.
[[nodiscard]] double magnitudeWith(const SplineMeaning& spline, Point2 point) noexcept;

/// The search of span `span` (precondition: not constant) for the solutions
/// of `kind` from `point`, with the threshold of `search`; N as
/// magnitudeWith().
[[nodiscard]] SpanFeet searchSpan(const SplineMeaning& spline, std::size_t span, Point2 point,
                                  FootKind kind, FootSearch search, double magnitude);

/// The exact sign of (q - point) . direction (perpendicular) or of
/// (q - point) x direction (tangent): q a rational point with a positive
/// weight, direction a vector kept as an ExactPoint without radical with a
/// positive weight (exactPointAt(), firstDerivative(), SplineEnd).
[[nodiscard]] robust::Sign exactCondition(const ExactPoint& q, Point2 point,
                                          const ExactPoint& direction, FootKind kind);

/// A double of [lower, upper] near its middle: lower + (upper - lower) / 2,
/// kept inside the interval.
[[nodiscard]] double middleParameter(double lower, double upper) noexcept;

/// tangentsFrom() and perpendicularFeet() of any_tangency.hpp, with the
/// diagnoses about the spline (input 0) and the point (input 1).
[[nodiscard]] Result<SplineSolutions> solutionsFrom(Point2 point, const Spline& spline,
                                                    FootKind kind);

}  // namespace solid_space::geom2d::detail

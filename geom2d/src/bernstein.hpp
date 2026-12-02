// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Polynomials of one variable in the Bernstein basis, with certified roots
// (ADR 0019, "Che cosa lo rende possibile", Decisione, points 4 and 10).
// Internal to geom2d: nothing here is part of the public contract. Stage 0.4,
// package PS3; PS6 (extremes of the bounds, sides of a rectangle), PS7 (feet
// and tangents from a point), PS8 (a spline with a line, a circle or an
// ellipse) and PS12 (distance of a piece from its chord) build their
// polynomials from the Bezier arcs of a spline and use this tool without
// changing it. It knows nothing about splines.
//
// The polynomial. On a parameter interval [a, b] (a < b, doubles taken
// exactly), with s = (t - a) / (b - a) and B(i, n)(s) = C(n, i) s^i (1 - s)^(n - i),
//     P(t) = sum over i = 0..n of c_i B(i, n)(s).
// Each coefficient is an exact::Interval: an exact real number known only
// within a radius (exact/interval.hpp). So a BernsteinPolynomial stands for a
// family: every polynomial whose exact coefficients lie in the intervals. The
// caller's exact polynomial is one of them, and every statement below holds
// for every member of the family, hence for the exact polynomial whatever it
// is. "The exact polynomial" below means any member.
//
// Two facts of the Bernstein basis carry every proof (L. Piegl, W. Tiller,
// The NURBS Book, 2nd ed., chapter 1; R. T. Farouki, V. T. Rajan, On the
// numerical condition of polynomials in Bernstein form, 1987), cited as
// documentation, not as code:
// - the convex hull: for s in [0, 1] the B(i, n)(s) are not negative and add up
//   to one, so P(t) for t in [a, b] is a convex combination of the exact c_i:
//   min c_i <= P(t) <= max c_i. In particular P(a) = c_0 and P(b) = c_n;
// - the derivative: dP/dt = n / (b - a) * sum over i = 0..n-1 of
//   (c_(i+1) - c_i) B(i, n - 1)(s), so when every difference c_(i+1) - c_i is
//   certainly positive (or negative), P is strictly monotonic on [a, b].
// Subdivision (de Casteljau's algorithm) gives the coefficients of the same
// polynomial on [a, t] and [t, b]; elevation and products follow from the
// binomial identities written next to them, in bernstein.cpp.
//
// The arithmetic. Every operation uses only the operations of
// exact/interval.hpp, whose results contain the exact result of the same
// operation for any exact operands within the operands' intervals, and the
// exact numbers of exact/dyadic.hpp for the parameters (ADR 0008, point 5; no
// trigonometry, a fixed order of operations). So by induction on the steps of
// each algorithm, the computed intervals contain the exact coefficients,
// values and bounds of every member of the family (proofs in bernstein.cpp).
// Bounds given as doubles (BernsteinRange, the ends of the roots) are rounded
// outwards with std::nextafter (bernstein.cpp, "Outward bounds").
//
// The roots in [a, b] (roots()). In increasing order, each as one of:
// - a certified simple root: an interval [lower, upper] that holds exactly one
//   root of the exact polynomial, where the exact polynomial is strictly
//   monotonic, so it changes sign there (the root is simple). The derivative
//   is certified not to vanish on the interval (the hypothesis of the
//   interval Newton step, 0 not in P'(X)) and the signs at the two ends are
//   certainly opposite (or the end is a domain end whose coefficient is
//   exactly zero: then the root is that end, lower == upper). narrowed()
//   shrinks the interval with interval Newton steps;
// - a group: an interval on which |P(t)| < threshold is certified for every t
//   in it, so it may hold several roots, a multiple root or none. The caller
//   reads it as a tangency or a common piece, as its band says;
// - an unresolved interval: the tool could neither discard it, nor certify a
//   simple root, nor declare it a group, with the reason (BernsteinUnresolved):
//   the parameters do not divide any more in doubles, or a coefficient has a
//   radius that is not finite (infinite or NaN). It is NOT a group: the
//   caller treats it as the PS4 card says for its unresolved cells.
// Near zero the intervals have an absolute floor: every computed radius is at
// least about 2^-1020 (exact/interval.cpp, kSlack), so a value below that
// cannot be told from zero, and neither can a root of a polynomial whose
// values there are that small (a root within about 2^-1020 / |P'| of an end
// of a piece, like a root 2^-1074 from a = 0). Such a root lies in a group or
// in an unresolved interval, never in nothing.
// Outside these intervals, the exact polynomial has no root in [a, b]:
// guaranteed. Consecutive intervals may share an end; two groups that touch
// become one group, and so do two unresolved intervals with the same reason.
//
// The threshold is the caller's datum (its band, ADR 0019, point 4, already
// translated onto the polynomial): the tool does not choose the band, it only
// says where the polynomial is certainly away from zero and where it is not.
//
// The end. There is no depth limit: the subdivision always ends, because an
// interval of doubles divides a finite number of times, and an interval that
// gets to the bottom is unresolved with the reason parameterLimit (or
// coefficientLimit, when a coefficient is of nothing). The tool never aborts
// and never loops. A piece where every coefficient may be zero (each interval
// contains zero) and which is not a group holds the zero polynomial in its
// family, and so do all its sub-pieces (subdivision of zeros gives zeros): no
// sub-piece can ever be discarded or certified. When no sub-piece can be a
// group either (the degree is zero, or the threshold is at most 2^-1020, the
// least radius that exact/interval.hpp computes, with coefficients below
// 2^960 and a degree up to 2^20), the division would only make unresolved
// leaves with parameterLimit, and the piece is settled at once with the same
// outcome (proof in bernstein.cpp, "A piece that only reaches the bottom").
// Otherwise such a piece goes down to the bottom, and the work is
// proportional to the width in ulps of the part where the polynomial cannot
// be told from zero within the threshold: a long time when that part is wide.
// That only happens when the threshold is not above twice the radii of the
// coefficients (above it, such a piece is a group first, since there
// |c_i| <= 2 r_i), that is when the threshold is not above the errors of the
// data: an input outside real use (CONTRATTI.md, "Buchi visibili e no").
//
// Cost. Products and elevation cost (m + 1)(n + 1) interval products and the
// exact binomial coefficients up to m + n; subdivision and evaluation cost
// O(n^2). The degree has no limit, but binomial coefficients beyond the
// doubles (degree above about 1020) give coefficients of nothing.
//
// All the computation is in bernstein.cpp (ADR 0008, point 5). The functions
// may allocate, so they are not noexcept; std::bad_alloc is the only exception
// that may leave them (ADR 0003, point 5).

#include "exact/interval.hpp"
#include "solid_space/robust/predicates.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A polynomial of one variable on [lower, upper] in the Bernstein basis of
/// degree coefficients().size() - 1, with interval coefficients (see the top
/// of this file).
class BernsteinPolynomial {
public:
    /// The polynomial sum c_i B(i, n)((t - lower) / (upper - lower)).
    /// Preconditions (asserted in debug): lower and upper are finite,
    /// lower < upper, at least one coefficient.
    BernsteinPolynomial(double lower, double upper, std::vector<exact::Interval> coefficients);

    /// The lower end a of the parameter interval.
    [[nodiscard]] double lower() const noexcept { return m_lower; }

    /// The upper end b of the parameter interval.
    [[nodiscard]] double upper() const noexcept { return m_upper; }

    /// The degree of the basis, n: the number of coefficients minus one. The
    /// exact polynomial may have a lower degree (the basis does not drop
    /// zero coefficients, which intervals could not tell anyway).
    [[nodiscard]] std::size_t degree() const noexcept { return m_coefficients.size() - 1; }

    /// The coefficients c_0 ... c_n.
    [[nodiscard]] std::span<const exact::Interval> coefficients() const noexcept {
        return m_coefficients;
    }

    /// True when every radius is finite (exact::isKnown).
    [[nodiscard]] bool isKnown() const noexcept;

private:
    double m_lower;
    double m_upper;
    std::vector<exact::Interval> m_coefficients;
};

// Arithmetic. Every binary operation requires the same parameter interval
// (the same two doubles; asserted in debug). The result has the degree of the
// exact result (max(m, n) for a sum, m + n for a product): the operand of
// lower degree is elevated first.

/// The sum.
[[nodiscard]] BernsteinPolynomial operator+(const BernsteinPolynomial& p,
                                            const BernsteinPolynomial& q);

/// The difference.
[[nodiscard]] BernsteinPolynomial operator-(const BernsteinPolynomial& p,
                                            const BernsteinPolynomial& q);

/// The opposite (exact: the radii do not change).
[[nodiscard]] BernsteinPolynomial operator-(const BernsteinPolynomial& p);

/// The product, of degree m + n.
[[nodiscard]] BernsteinPolynomial operator*(const BernsteinPolynomial& p,
                                            const BernsteinPolynomial& q);

/// The polynomial times an exact number known within an interval.
[[nodiscard]] BernsteinPolynomial operator*(const exact::Interval& factor,
                                            const BernsteinPolynomial& p);

/// The derivative with respect to t, of degree n - 1 (a polynomial of degree
/// zero gives the exactly zero polynomial of degree zero). Its coefficients
/// are n / (b - a) (c_(i+1) - c_i); the factor is an interval quotient, of
/// nothing when b - a is so small (below about 2^-1000) that its interval
/// contains zero.
[[nodiscard]] BernsteinPolynomial derivative(const BernsteinPolynomial& p);

/// The same polynomial in the basis of a higher degree. Precondition
/// (asserted in debug): degree >= p.degree().
[[nodiscard]] BernsteinPolynomial elevated(const BernsteinPolynomial& p, std::size_t degree);

/// The same polynomial on the two sides of a parameter.
struct BernsteinSplit {
    /// On [p.lower(), parameter].
    BernsteinPolynomial before;
    /// On [parameter, p.upper()].
    BernsteinPolynomial after;
};

/// The same polynomial on [a, parameter] and [parameter, b], by de
/// Casteljau's algorithm with s = (parameter - a) / (b - a) as an interval.
/// before's first coefficient and after's last one are copied from p
/// unchanged; before's last coefficient and after's first one are the same
/// interval, the value at the parameter. Precondition (asserted in debug):
/// a < parameter < b. When s is below 2^-1022 (a parameter extremely close to
/// a, relatively to b - a) its interval quotient is of nothing, and so are the
/// coefficients that depend on it.
[[nodiscard]] BernsteinSplit subdivided(const BernsteinPolynomial& p, double parameter);

/// The same polynomial on [lower, upper]: two subdivisions (none at an end
/// that is p's). Precondition (asserted in debug):
/// p.lower() <= lower < upper <= p.upper().
[[nodiscard]] BernsteinPolynomial restricted(const BernsteinPolynomial& p, double lower,
                                             double upper);

/// An interval that contains P(parameter) for every member of the family:
/// c_0 or c_n at the ends, the apex of de Casteljau's algorithm in between.
/// Precondition (asserted in debug): a <= parameter <= b.
[[nodiscard]] exact::Interval valueAt(const BernsteinPolynomial& p, double parameter);

/// Two doubles lower <= upper with lower <= P(t) <= upper for every t in the
/// interval and every member of the family; -infinity and +infinity when a
/// coefficient is of nothing.
struct BernsteinRange {
    double lower;
    double upper;
};

/// The range on [a, b]: the convex hull of the coefficients, rounded outwards.
[[nodiscard]] BernsteinRange range(const BernsteinPolynomial& p);

/// The range on a sub-interval: range(restricted(p, lower, upper)), the
/// envelope on [lower, upper]. Precondition: as restricted().
[[nodiscard]] BernsteinRange rangeOn(const BernsteinPolynomial& p, double lower, double upper);

/// The kind of an outcome of roots() (see the top of this file).
enum class BernsteinRootKind : std::uint8_t {
    /// Exactly one root, simple, in [lower, upper].
    simple,
    /// |P(t)| < threshold certified on [lower, upper].
    group,
    /// Nothing could be said; see the reason.
    unresolved,
};

/// Why an interval is unresolved.
enum class BernsteinUnresolved : std::uint8_t {
    /// Not unresolved (simple roots and groups).
    none,
    /// The parameters do not divide any more: the interval is made of
    /// pieces with no double strictly inside, as the division would leave
    /// them (adjacent ones merged; see "The end" above). These are the
    /// parameters the doubles cannot hold (#337, SplinePosition).
    parameterLimit,
    /// A coefficient has a radius that is not finite (infinite or NaN: an
    /// input outside real use, overflow).
    coefficientLimit,
};

/// One outcome of roots(): lower <= upper, both in [a, b].
struct BernsteinRoot {
    BernsteinRootKind kind = BernsteinRootKind::unresolved;
    double lower = 0.0;
    double upper = 0.0;
    /// For a simple root, the sign of the derivative on [lower, upper]:
    /// positive when P goes from negative to positive. Zero otherwise.
    robust::Sign slope = robust::Sign::zero;
    /// For an unresolved interval, the reason; none otherwise.
    BernsteinUnresolved reason = BernsteinUnresolved::none;
};

/// The roots of the exact polynomial in [a, b], as the outcomes described at
/// the top of this file, in increasing order: each outcome's lower is at
/// least the previous one's upper. Every root of every member of the family
/// in [a, b] lies in an outcome. Precondition (asserted in debug):
/// threshold >= 0, +infinity allowed (then a known polynomial whose
/// coefficient bounds stay below the largest double is one group). With
/// threshold 0 there are no groups.
[[nodiscard]] std::vector<BernsteinRoot> roots(const BernsteinPolynomial& p, double threshold);

/// A simple root of p, as roots(p, ...) gives it, with its interval shrunk
/// until it is at most `width` wide (exactly: upper - lower <= width), or as
/// far as the doubles and the coefficients allow: the interval still holds
/// the same root and nothing else of the outcome changes. Each step halves
/// the interval on the certain sign of P at its midpoint and intersects it
/// with the interval Newton step m - P(m) / P'(X) (proof in bernstein.cpp).
/// Groups, unresolved intervals and simple roots with lower == upper are
/// returned as they are. Precondition (asserted in debug): width >= 0.
[[nodiscard]] BernsteinRoot narrowed(const BernsteinPolynomial& p, const BernsteinRoot& root,
                                     double width);

}  // namespace solid_space::geom2d::detail

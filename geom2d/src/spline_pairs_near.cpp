// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Two splines that share a stretch or run near each other (stage 0.4, package
// PS18; ADR 0024). Internal: nearPairs() of spline_pairs_near.hpp, used only
// by spline_pairs.cpp.
//
// Notation. delta is the delta of the pair (spline_pairs.cpp), the threshold
// of the near zones is h = delta / 2 (kSolverFraction there), far = delta / 4
// and small = (h - far) / 2 = delta / 8. A piece is a stretch [lo, hi] of one
// Bezier arc (a span of positive length) of a spline; its box is the box of
// its control points, which holds it (the weights are positive), and its
// cone is the box of its first derivatives: the range of the Bezier
// coefficients of the derivative, X' for a spline without weights and
// (X' W - X W') / W^2 with the products of the coefficients for a rational
// one. The coefficients of a derivative come from blossoms with derivative
// arguments (spline_meaning.hpp), as envelope() takes them, never from the
// differences of the coefficients of the piece: those would be as wide as the
// rounding of the coefficients (about 2^-50 of the coordinates) over the
// width of the piece, or over its square for a second derivative, which far
// from the origin outgrows the derivative long before the pieces are small.
// For the same reason the cone is not the one of envelope(), whose
// A' - W' C takes the box of the point C.
//
// The cells. Every pair of spans, one of each spline, is a cell; a cell is
// processed in a fixed depth-first order, and divided at the middle of the
// piece with the longer box diagonal (the other one when it cannot be divided
// in doubles), lower half first. For one cell, in this order:
//   1. the boxes of the two pieces farther apart than far: discarded (no
//      common point, and every point of each piece is beyond far of the
//      other piece);
//   2. transversal: the cross product of the two cones, as an interval, stays
//      beyond kTransversalSine times the product of their largest lengths, so
//      no tangent of one piece is within about 2^-8 rad of a tangent of the
//      other: the cell goes to the solver of two curves (curve_pair.hpp,
//      through solvePaths()), which is fast there;
//   3. aligned: every tangent of each piece within an angle of tangent
//      kAlignedTangent of one axis (the direction of the centre of the cone
//      of the first piece, or its opposite): when the farthest points of the
//      two boxes are within h, a near zone (every point of each piece lies
//      within h of every point of the other); otherwise the two comparisons
//      below, one from each piece: far from either: discarded; both boxes,
//      or both boxes of the centres of the coefficients, not larger than
//      small: the cell goes to the solver of two curves (the rounding of the
//      coefficients, about 2^-50 of the coordinates, keeps a box from
//      shrinking below small far from the origin, and there the bounds
//      cannot decide what lies between far and h); near from both: a near
//      zone;
//   4. neither, with both boxes not larger than small, or after kMaxDepth
//      divisions: the cell goes to the solver of two curves;
//   5. otherwise divided.
// The division ends: each piece divides finitely many times in doubles, and a
// cell that cannot be divided goes to the solver.
//
// The comparison of a piece A on I = [lo, hi] with the span polynomial B of
// the other piece (on J, within its span). B is the polynomial of the span,
// also beyond the span: there it is not the spline, and is only a tool. The
// fit is in doubles (de Casteljau on the centres of the Bezier coefficients
// of each span, Newton steps within the span), and no decision rests on it:
// s0 is the foot of A(m) (m the middle of I) on B and the slope is
// A'(m) . B'(s0) / |B'(s0)|^2; lambda is the affine map with lambda(lo) =
// s0 + slope (lo - m) and lambda(hi) = s0 + slope (hi - m). When these two
// ends, the feet g0 and g1 of A(lo) and A(hi) (Newton steps from them) and s0
// lie inside the span, g0 != g1, and v = (s0 - g0) / (g1 - g0) lies in
// (kLowestMiddle, 1 - kLowestMiddle), lambda is instead the change of
// parameter of a change of weights: from lo and hi to g0 and g1, with the
// bend rho = v / (1 - v), which takes m to s0. In the Bernstein basis it is
// the homogeneous coefficient k of B on [g0, g1] times rho^k (the weights
// w_k rho^k give the same curve, with the parameter u of I for the parameter
// x of B where x / (1 - x) = rho u / (1 - u), both taken on [0, 1]; the
// factor of the homogeneous coordinates, positive, changes no point). It is
// exact for two arcs of the same curve with other weights, and errs by about
// the cube of the length of the piece where an affine map errs by its
// square; rho within kAffineBend of one is taken as one. Either way lambda is
// exactly such a map whatever the roundings (rho is a double, rho^k an
// interval): they only make it a worse fit; it is monotone, so lambda(I) is
// the interval between its ends. With the homogeneous Bezier coefficients
// (spline_meaning.hpp) of A on I and of B on lambda(I), in the same order
// (reversed when lambda decreases), times rho^k, B(lambda(t)) and A(t) are
// two homogeneous polynomials in the Bernstein basis of I, and the arithmetic
// of bernstein.hpp gives, on their interval coefficients (whose family holds
// the exact ones):
//   Dn = (Xb Wa - Xa Wb, Yb Wa - Ya Wb), so D(t) = B(lambda(t)) - A(t) =
//     Dn / (Wa Wb): the differences of the coefficients before evaluating,
//     which cancel when the two arcs are the same curve with such a change
//     of parameter (and leave the offset when they are near);
//   Tn = (Xb' Wb - Xb Wb', Yb' Wb - Yb Wb'), with Xb', Wb' the derivatives of
//     B with respect to its own parameter at lambda(t) (their coefficients on
//     lambda(I) from blossoms, in the same order and times rho^k): a positive
//     multiple of B'(lambda(t)), up to the sign of the direction of lambda;
//   Pn = Tn x Dn, so the normal part of D, n(t) = T x D with T the unit
//     tangent of B at lambda(t), is Pn / (|Tn| Wa Wb) up to that sign (the
//     factors of the homogeneous coordinates cancel in the quotient).
// With the ranges of these polynomials (the convex hull of the coefficients),
// for every t in I: |D(t)| <= Dmax, |n(t)| <= nmax and, when Pn has a certain
// sign, |n(t)| >= nmin. On an interval H of parameters of B that holds
// lambda(I), the polynomials of B' = N1 / W^2 and B'' = N2 / W^3 (N1 =
// X' W - X W', N2 = (X'' W - X W'') W - 2 W' N1; X' and X'' alone without
// weights), with the coefficients of the derivatives from blossoms, give the
// box of the derivatives and of the second derivatives on H, and with them
//   c = (least a . b over two derivatives a, b in the box) / (largest |b|), so
//     B'(x) . T >= c for every x in H and every unit tangent T of B on H;
//   K = (largest |a x k| over a derivative a and a second derivative k) /
//     (least |a|), so |T x B''(x)| <= K for every x in H.
// They exist (c > 0) when the box of the derivatives on H is within less than
// a right angle of itself, which an aligned cell gives for short pieces.
//
// Far (B on J against A on I, H = the hull of J and lambda(I)). For t in I and
// s in J, let s0 = lambda(t), e = s - s0, T the unit tangent of B at s0. Then
// A(t) - B(s) = -D(t) - (B(s) - B(s0)), and B(s) - B(s0) is the integral of B'
// over [s0, s], within H. Along T: |T . (A(t) - B(s))| >= |e| c - |D(t)|.
// Across: T x B'(s0) = 0, so T x (B(s) - B(s0)) is the integral of
// T x (B'(x) - B'(s0)), at most K e^2 / 2, and |T x (A(t) - B(s))| >=
// |n(t)| - K e^2 / 2. With e0 = (Dmax + far) / c: when |e| > e0 the first
// bound exceeds far; when |e| <= e0 the second is at least
// nmin - K e0^2 / 2. So |A(t) - B(s)| >= far for every t in I and s in J when
// nmin - K e0^2 / 2 >= far, or when lambda(I) and J are more than e0 apart
// (then every |e| > e0). The pieces are then far: no common point, and the
// cell is discarded. H may be wider (see sideOf()): c and K are then only
// weaker bounds.
//
// Near (every point of A on I within h of the spline B). Let eta = Dmax / c,
// with c and K on an interval H' that holds lambda(I) grown by eta on each
// side. For t in I, s0 = lambda(t) and g(x) = T . (B(s0 + x) - A(t)): g(0) =
// T . D(t) and g'(x) = T . B'(s0 + x) >= c, so g vanishes at some x* with
// |x*| <= |D(t)| / c <= eta. There B(s0 + x*) - A(t) is across T, of length
// |T x (B(s0 + x*) - A(t))| <= |n(t)| + K x*^2 / 2. So every point of A on I
// lies within nmax + K eta^2 / 2 of a point of the polynomial B. When H'
// passes an end of the span by `beyond`, that point may lie on the
// polynomial beyond the span; the end of the span, a point of the spline, is
// within speed * beyond of it (speed the largest |B'| on H'), which the bound
// adds. When the foot of A(m) is stuck at an end of the span, the same
// comparison on the span next to it (around the seam of a closed spline) may
// give a smaller bound, and the smaller one holds. A cell is a near zone when this holds
// both ways (A on I near B, B on J near A) with h: the meaning of a near zone
// of the solver of two curves (curve_pair.hpp), so the groups of zones are
// read as before (spline_pairs.cpp, "Two splines").
//
// The cost. Along a shared stretch with an affine change of parameter (the
// same arc, reversed, with other knots, elevated, or an inner piece of it), D
// is the rounding of the coefficients, about 2^-50 N, and one cell per pair of
// spans is near as soon as the cones are aligned (pieces of about a quarter
// of a radian of turn). Two arcs at a distance d with an affine
// correspondence of their feet are far after the same few divisions, down to
// d of a few rounding errors. With other weights the bent fit is exact, as an
// affine one with an affine change of parameter. With other speeds (a change
// of parameter that is neither) it errs by about the cube of the length of
// the piece, and its effect on the bounds by its square: a few divisions
// more.
// Where the two arcs cross at a small angle theta, the cells near the crossing
// divide down to the length h / theta where they are near: about
// log2(theta / h) cells deep, a few cells per level. At the ends of a shared
// stretch (an end of a spline, or a knot of the other) the cells divide down
// to boxes within h: about 44 levels for each piece, a few cells per level.
// The fits evaluate in doubles, and a cell keeps the outline of the piece it
// does not divide: a few microseconds a cell.
//
// The outcomes. Near zones (with the near zones of the solver of two curves in
// its cells) are numbered by groups of zones that touch one another; the
// crossings and unresolved cells of the solver are as it gives them (a
// crossing on the edge of two of its cells may be given twice: spline_pairs.cpp
// merges points that are the same passage). Beyond them there is no common
// point: every other cell was discarded with a proof above or by the boxes.
// When no cell was aligned, nothing is computed and used is false.
//
// Determinism (ADR 0008, point 5; ADR 0021, point 9): the operations of
// exact/interval.hpp, the four operations, std::sqrt, std::fabs and
// std::nextafter on doubles (also for the fits), a fixed order of divisions;
// no trigonometry. The roundings of the bounds in doubles are covered by the
// factors kUp and kDown (each bound is a few operations, each within a
// relative 2^-53).

#include "spline_pairs_near.hpp"

#include "bernstein.hpp"
#include "exact/interval.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;

constexpr double kInfinity = std::numeric_limits<double>::infinity();
// Two pieces at least kFarFraction * delta apart are far.
constexpr double kFarFraction = 0.25;
// Aligned: the tangent of the largest angle of each cone from the axis.
constexpr double kAlignedTangent = 0.25;
// Transversal: the cross product of the cones beyond this sine of their angle.
constexpr double kTransversalSine = 0x1p-8;
// Divisions of a cell that is neither aligned nor transversal before the
// solver of two curves takes it.
constexpr int kMaxDepth = 64;
// Newton steps for the foot of a point on a span.
constexpr int kFootSteps = 12;
constexpr double kFootTolerance = 0x1p-30;
// The middle foot of a bent fit within the middle half of the ends, and the
// bend below which the fit stays affine.
constexpr double kLowestMiddle = 0.25;
constexpr double kAffineBend = 0x1p-26;
// Room for the roundings of the bounds in doubles.
constexpr double kUp = 1.0 + 0x1p-40;
constexpr double kDown = 1.0 - 0x1p-40;

// --- Numbers ----------------------------------------------------------------

double below(double value) {
    return std::nextafter(value, -kInfinity);
}

double above(double value) {
    return std::nextafter(value, kInfinity);
}

double lowerOf(const Interval& value) {
    return exact::isKnown(value) ? below(value.centre - value.radius) : -kInfinity;
}

double upperOf(const Interval& value) {
    return exact::isKnown(value) ? above(value.centre + value.radius) : kInfinity;
}

// An upper bound of |x| for x in the interval.
double magnitudeAbove(const Interval& value) {
    return std::max(std::fabs(lowerOf(value)), std::fabs(upperOf(value)));
}

// A lower bound of |x| for x in the interval.
double magnitudeBelow(const Interval& value) {
    const double low = lowerOf(value);
    const double high = upperOf(value);
    if (low <= 0.0 && high >= 0.0) {
        return 0.0;
    }
    return std::min(std::fabs(low), std::fabs(high));
}

double magnitudeAbove(const BernsteinRange& range) {
    return std::max(std::fabs(range.lower), std::fabs(range.upper));
}

// The interval [low, high], with outward rounding of its centre and radius.
Interval spanOf(double low, double high) {
    if (!std::isfinite(low) || !std::isfinite(high)) {
        return exact::unknownInterval();
    }
    const double centre = (0.5 * low) + (0.5 * high);
    const double radius = above(std::max(high - centre, centre - low));
    return Interval{centre, radius};
}

double norm(double x, double y) {
    return std::sqrt((x * x) + (y * y));
}

double middleOf(double lo, double hi) {
    return lo + ((hi - lo) * 0.5);
}

// --- Pieces -----------------------------------------------------------------

// A Bezier coefficient of a span in doubles (the centres of the intervals),
// homogeneous: only for the fits.
struct Weighted {
    double x = 0.0;
    double y = 0.0;
    double w = 1.0;
};

// The Bezier coefficients of every span of a spline, in doubles.
using Plain = std::vector<std::vector<Weighted>>;

Plain plainOf(const SplineMeaning& spline) {
    Plain result;
    for (std::size_t i = 0; i < spline.spans.size(); ++i) {
        const auto& s = spline.spans[i];
        std::vector<Weighted> span;
        for (const auto& c : stretchCoefficients(spline, i, s.start, s.end)) {
            span.push_back(Weighted{c.x.centre, c.y.centre, c.w.centre});
        }
        result.push_back(std::move(span));
    }
    return result;
}

struct Piece {
    const SplineMeaning* spline = nullptr;
    const Plain* plain = nullptr;
    std::size_t span = 0;
    double lo = 0.0;
    double hi = 0.0;
};

struct Box {
    double minX = kInfinity;
    double maxX = -kInfinity;
    double minY = kInfinity;
    double maxY = -kInfinity;
};

// The box of the control points and the cone of a piece.
struct Outline {
    bool known = false;
    Box box;
    IntervalPoint cone;
    double diameter = kInfinity;
    // The diameter of the box of the centres of the coefficients, without
    // their rounding: only for stopping the division (see searchFrom()).
    double spread = kInfinity;
    // The Bezier coefficients of the piece, for the fits.
    std::vector<HomogeneousInterval> coefficients;
};

// A lower bound of the distance between two boxes.
double gapOf(const Box& a, const Box& b) {
    const double gx = std::max({0.0, below(a.minX - b.maxX), below(b.minX - a.maxX)});
    const double gy = std::max({0.0, below(a.minY - b.maxY), below(b.minY - a.maxY)});
    return norm(gx, gy) * kDown;
}

// An upper bound of the distance between a point of one box and a point of
// the other.
double reachOf(const Box& a, const Box& b) {
    const double rx = std::max(above(a.maxX - b.minX), above(b.maxX - a.minX));
    const double ry = std::max(above(a.maxY - b.minY), above(b.maxY - a.minY));
    return norm(rx, ry) * kUp;
}

double lengthAbove(const IntervalPoint& v) {
    return norm(magnitudeAbove(v.x), magnitudeAbove(v.y)) * kUp;
}

bool transversal(const IntervalPoint& a, const IntervalPoint& b) {
    const auto cross = (a.x * b.y) - (a.y * b.x);
    return magnitudeBelow(cross) > kTransversalSine * lengthAbove(a) * lengthAbove(b) * kUp;
}

// Every vector of the box within an angle of tangent kAlignedTangent of the
// unit axis (ux, uy) taken with the sign `sense`.
bool within(const IntervalPoint& cone, double ux, double uy, double sense) {
    const auto x = exact::intervalOf(ux * sense);
    const auto y = exact::intervalOf(uy * sense);
    const auto along = (cone.x * x) + (cone.y * y);
    const auto across = (cone.y * x) - (cone.x * y);
    const double low = lowerOf(along);
    return low > 0.0 && magnitudeAbove(across) <= kAlignedTangent * low * kDown;
}

bool aligned(const IntervalPoint& a, const IntervalPoint& b) {
    const double length = norm(a.x.centre, a.y.centre);
    if (!(length > 0.0) || !std::isfinite(length)) {
        return false;
    }
    const double ux = a.x.centre / length;
    const double uy = a.y.centre / length;
    const double dot = (b.x.centre * ux) + (b.y.centre * uy);
    if (dot == 0.0 || !std::isfinite(dot)) {
        return false;
    }
    return within(a, ux, uy, 1.0) && within(b, ux, uy, dot > 0.0 ? 1.0 : -1.0);
}

// --- The span polynomials ------------------------------------------------------

// The homogeneous Bezier coefficients of the polynomial of a span on [h0, h1]
// (h0 < h1), also beyond the span (the blossom at h0 and h1).
std::vector<HomogeneousInterval> polynomialCoefficients(const SplineMeaning& spline,
                                                        std::size_t span, double h0, double h1) {
    const auto& s = spline.spans[span];
    if (s.start <= h0 && h1 <= s.end) {
        return stretchCoefficients(spline, span, h0, h1);
    }
    const auto degree = static_cast<std::size_t>(spline.spline.degree);
    std::vector<HomogeneousInterval> result;
    std::vector<double> arguments(degree, h0);
    for (std::size_t j = 0; j <= degree; ++j) {
        for (std::size_t k = 0; k < degree; ++k) {
            arguments[k] = k < degree - j ? h0 : h1;
        }
        result.push_back(blossom(spline, span, arguments, 0));
    }
    return result;
}

// --- Polynomials in the Bernstein basis --------------------------------------
//
// The arithmetic of bernstein.cpp (the sum after elevation and the product,
// by the binomial identities written there), on the intervals of
// exact/interval.hpp, with the binomial coefficients as doubles: they are
// exact integers up to C(56, k) < 2^53; beyond, a product is of nothing (no
// degree here comes near: at most 4 p - 1 <= 39). A polynomial
// may be the exact constant one (the weight of a spline without weights), so
// that the products by it cost nothing.

constexpr std::size_t kMaxBinomial = 56;

double binomial(std::size_t n, std::size_t k) {
    static const std::vector<std::vector<double>> kBinomials = [] {
        std::vector<std::vector<double>> rows(kMaxBinomial + 1);
        for (std::size_t r = 0; r <= kMaxBinomial; ++r) {
            rows[r].assign(r + 1, 1.0);
            for (std::size_t i = 1; i < r; ++i) {
                rows[r][i] = rows[r - 1][i - 1] + rows[r - 1][i];
            }
        }
        return rows;
    }();
    return kBinomials[n][k];
}

// C(m, i) C(n, j) / C(m + n, i + j), in (0, 1].
Interval weightOf(std::size_t m, std::size_t i, std::size_t n, std::size_t j) {
    if (m + n > kMaxBinomial) {
        return exact::unknownInterval();
    }
    return exact::quotient(exact::intervalOf(binomial(m, i)) * exact::intervalOf(binomial(n, j)),
                           exact::intervalOf(binomial(m + n, i + j)));
}

struct Poly {
    double lo = 0.0;
    double hi = 1.0;
    std::vector<Interval> c;
    // Exactly the constant one.
    bool one = false;
};

Poly oneOn(double lo, double hi) {
    return Poly{lo, hi, {exact::intervalOf(1.0)}, true};
}

std::size_t degreeOf(const Poly& p) {
    return p.c.size() - 1;
}

std::vector<Interval> raised(const Poly& p, std::size_t degree) {
    const std::size_t n = degreeOf(p);
    if (degree == n) {
        return p.c;
    }
    const std::size_t raise = degree - n;
    std::vector<Interval> result(degree + 1);
    for (std::size_t k = 0; k <= degree; ++k) {
        const std::size_t first = k > raise ? k - raise : 0;
        const std::size_t last = std::min(n, k);
        for (std::size_t i = first; i <= last; ++i) {
            const Interval term = weightOf(n, i, raise, k - i) * p.c[i];
            result[k] = i == first ? term : result[k] + term;
        }
    }
    return result;
}

Poly operator+(const Poly& p, const Poly& q) {
    const std::size_t degree = std::max(degreeOf(p), degreeOf(q));
    auto a = raised(p, degree);
    const auto b = raised(q, degree);
    for (std::size_t k = 0; k <= degree; ++k) {
        a[k] = a[k] + b[k];
    }
    return Poly{p.lo, p.hi, std::move(a), false};
}

Poly operator-(const Poly& p, const Poly& q) {
    const std::size_t degree = std::max(degreeOf(p), degreeOf(q));
    auto a = raised(p, degree);
    const auto b = raised(q, degree);
    for (std::size_t k = 0; k <= degree; ++k) {
        a[k] = a[k] - b[k];
    }
    return Poly{p.lo, p.hi, std::move(a), false};
}

Poly operator*(const Poly& p, const Poly& q) {
    if (p.one) {
        return q;
    }
    if (q.one) {
        return p;
    }
    const std::size_t m = degreeOf(p);
    const std::size_t n = degreeOf(q);
    std::vector<Interval> result(m + n + 1);
    std::vector<bool> started(m + n + 1, false);
    for (std::size_t i = 0; i <= m; ++i) {
        for (std::size_t j = 0; j <= n; ++j) {
            const std::size_t k = i + j;
            const Interval term = weightOf(m, i, n, j) * (p.c[i] * q.c[j]);
            result[k] = started[k] ? result[k] + term : term;
            started[k] = true;
        }
    }
    return Poly{p.lo, p.hi, std::move(result), false};
}

Poly operator*(const Interval& factor, const Poly& p) {
    auto result = p.c;
    for (auto& value : result) {
        value = factor * value;
    }
    return Poly{p.lo, p.hi, std::move(result), false};
}

// The convex hull of the coefficients, rounded outward.
BernsteinRange range(const Poly& p) {
    BernsteinRange result{kInfinity, -kInfinity};
    for (const auto& value : p.c) {
        result.lower = std::min(result.lower, lowerOf(value));
        result.upper = std::max(result.upper, upperOf(value));
    }
    return result;
}

Interval intervalOfRange(const Poly& p) {
    const auto r = range(p);
    return spanOf(r.lower, r.upper);
}

struct Homogeneous {
    Poly x;
    Poly y;
    Poly w;
};

Homogeneous polynomialsOf(const SplineMeaning& spline, double lo, double hi,
                          const std::vector<HomogeneousInterval>& c) {
    Homogeneous result{Poly{lo, hi, {}, false}, Poly{lo, hi, {}, false}, oneOn(lo, hi)};
    std::vector<Interval> ws;
    for (const auto& point : c) {
        result.x.c.push_back(point.x);
        result.y.c.push_back(point.y);
        ws.push_back(point.w);
    }
    if (!spline.spline.weights.empty()) {
        result.w = Poly{lo, hi, std::move(ws), false};
    }
    return result;
}

// The Bezier coefficients on [h0, h1] of the derivative of order `order` of
// the homogeneous polynomial of a span (degree p - order; the constant zero
// beyond p): blossoms with `order` derivative arguments, as envelope() takes
// them, also beyond the span. The differences of the coefficients of the
// polynomial would be as wide as their rounding over the width of [h0, h1]
// (over its square for the second derivative): without bound as the cells
// shrink, and soon far from the origin, where the rounding of a point is
// that of its coordinates.
Homogeneous derivativesOf(const SplineMeaning& spline, std::size_t span, double h0, double h1,
                          int order) {
    const auto degree = static_cast<std::size_t>(spline.spline.degree);
    const auto count = static_cast<std::size_t>(order);
    Homogeneous result{Poly{h0, h1, {}, false}, Poly{h0, h1, {}, false}, Poly{h0, h1, {}, false}};
    if (count > degree) {
        const auto zero = exact::intervalOf(0.0);
        result.x.c.push_back(zero);
        result.y.c.push_back(zero);
        result.w.c.push_back(zero);
        return result;
    }
    const auto rest = degree - count;
    std::vector<double> arguments(rest);
    for (std::size_t j = 0; j <= rest; ++j) {
        for (std::size_t k = 0; k < rest; ++k) {
            arguments[k] = k < rest - j ? h0 : h1;
        }
        const auto d = blossom(spline, span, arguments, order);
        result.x.c.push_back(d.x);
        result.y.c.push_back(d.y);
        result.w.c.push_back(d.w);
    }
    return result;
}

// The cone of a stretch of a span: the derivative (A' W - A W') / W^2, with
// the coefficients of A' and W' of derivativesOf() and the products of the
// coefficients. envelope() takes A' - W' C with the box of the point C: as
// wide as the distance of the stretch from the origin times the width of the
// stretch, so that far from the origin no cell of a rational spline would be
// aligned before its width came near the band.
IntervalPoint coneOf(const SplineMeaning& spline, std::size_t span, double lo, double hi,
                     const std::vector<HomogeneousInterval>& coefficients) {
    const auto d = derivativesOf(spline, span, lo, hi, 1);
    if (spline.spline.weights.empty()) {
        return IntervalPoint{intervalOfRange(d.x), intervalOfRange(d.y)};
    }
    const auto c = polynomialsOf(spline, lo, hi, coefficients);
    const auto ww = intervalOfRange(c.w * c.w);
    return IntervalPoint{exact::quotient(intervalOfRange((d.x * c.w) - (c.x * d.w)), ww),
                         exact::quotient(intervalOfRange((d.y * c.w) - (c.y * d.w)), ww)};
}

Outline outlineOf(const Piece& piece) {
    Outline outline;
    const auto coefficients = stretchCoefficients(*piece.spline, piece.span, piece.lo, piece.hi);
    Box centres;
    for (const auto& c : coefficients) {
        const auto x = exact::quotient(c.x, c.w);
        const auto y = exact::quotient(c.y, c.w);
        outline.box.minX = std::min(outline.box.minX, lowerOf(x));
        outline.box.maxX = std::max(outline.box.maxX, upperOf(x));
        outline.box.minY = std::min(outline.box.minY, lowerOf(y));
        outline.box.maxY = std::max(outline.box.maxY, upperOf(y));
        centres.minX = std::min(centres.minX, x.centre);
        centres.maxX = std::max(centres.maxX, x.centre);
        centres.minY = std::min(centres.minY, y.centre);
        centres.maxY = std::max(centres.maxY, y.centre);
    }
    const auto& b = outline.box;
    outline.known = std::isfinite(b.minX) && std::isfinite(b.maxX) && std::isfinite(b.minY) &&
                    std::isfinite(b.maxY);
    if (!outline.known) {
        return outline;
    }
    outline.diameter = above(norm(b.maxX - b.minX, b.maxY - b.minY) * kUp);
    outline.spread = norm(centres.maxX - centres.minX, centres.maxY - centres.minY);
    outline.cone = coneOf(*piece.spline, piece.span, piece.lo, piece.hi, coefficients);
    outline.coefficients = coefficients;
    return outline;
}

// The point and the first two derivatives of the polynomial of a span at a
// parameter within the span, in doubles: de Casteljau on the coefficients of
// plainOf(). Only for the fits.
struct Local {
    Point2 point;
    Point2 first;
    Point2 second;
};

Weighted towards(const Weighted& a, const Weighted& b, double t) {
    return Weighted{a.x + (t * (b.x - a.x)), a.y + (t * (b.y - a.y)), a.w + (t * (b.w - a.w))};
}

Local localOn(const SplineMeaning& spline, const Plain& plain, std::size_t span, double u) {
    const auto& s = spline.spans[span];
    const double h = s.end - s.start;
    const double t = (std::clamp(u, s.start, s.end) - s.start) / h;
    const auto& coefficients = plain[span];
    const std::size_t p = coefficients.size() - 1;
    auto q = coefficients;
    // Down to three points (two for degree one).
    for (std::size_t r = 1; r + 2 <= p; ++r) {
        for (std::size_t i = 0; i + r <= p; ++i) {
            q[i] = towards(q[i], q[i + 1], t);
        }
    }
    Weighted h2{0.0, 0.0, 0.0};
    Weighted r0 = q[0];
    Weighted r1 = q[1];
    if (p >= 2) {
        const double f = static_cast<double>(p * (p - 1)) / (h * h);
        h2 =
            Weighted{f * (q[0].x - (2.0 * q[1].x) + q[2].x), f * (q[0].y - (2.0 * q[1].y) + q[2].y),
                     f * (q[0].w - (2.0 * q[1].w) + q[2].w)};
        r0 = towards(q[0], q[1], t);
        r1 = towards(q[1], q[2], t);
    }
    const double g = static_cast<double>(p) / h;
    const Weighted h1{g * (r1.x - r0.x), g * (r1.y - r0.y), g * (r1.w - r0.w)};
    const auto h0 = towards(r0, r1, t);
    const Point2 c{h0.x / h0.w, h0.y / h0.w};
    const Point2 c1{(h1.x - (h1.w * c.x)) / h0.w, (h1.y - (h1.w * c.y)) / h0.w};
    const Point2 c2{(h2.x - (2.0 * h1.w * c1.x) - (h2.w * c.x)) / h0.w,
                    (h2.y - (2.0 * h1.w * c1.y) - (h2.w * c.y)) / h0.w};
    return Local{c, c1, c2};
}

// The parameter of the span nearest to p: Newton steps from `start`, kept in
// the span, until a step moves the point by less than kFootTolerance times
// `length` (the length of the piece whose point p is). Only a fit: no
// decision rests on it.
double footOn(const SplineMeaning& spline, const Plain& plain, std::size_t span, Point2 p,
              double start, double length) {
    const auto& s = spline.spans[span];
    double u = std::clamp(start, s.start, s.end);
    for (int step = 0; step < kFootSteps; ++step) {
        const auto local = localOn(spline, plain, span, u);
        const double ex = local.point.x - p.x;
        const double ey = local.point.y - p.y;
        const double g = (ex * local.first.x) + (ey * local.first.y);
        const double speed = (local.first.x * local.first.x) + (local.first.y * local.first.y);
        double slope = speed + (ex * local.second.x) + (ey * local.second.y);
        if (!(slope > 0.0)) {
            slope = speed;
        }
        if (!(slope > 0.0) || !std::isfinite(slope)) {
            break;
        }
        const double next = std::clamp(u - (g / slope), s.start, s.end);
        if (!std::isfinite(next) || next == u) {
            break;
        }
        const double moved = std::fabs(next - u) * std::sqrt(speed);
        u = next;
        if (moved <= kFootTolerance * length) {
            break;
        }
    }
    return u;
}

// c and K of the polynomial of a span on [h0, h1] (see the top of this file).
struct Bend {
    bool valid = false;
    double cone = 0.0;
    double bend = kInfinity;
    // The largest length of a derivative.
    double speed = kInfinity;
};

Bend bendOf(const SplineMeaning& spline, std::size_t span, double h0, double h1) {
    Bend result;
    if (!(h0 < h1) || !std::isfinite(h0) || !std::isfinite(h1)) {
        return result;
    }
    const auto c = polynomialsOf(spline, h0, h1, polynomialCoefficients(spline, span, h0, h1));
    if (!(range(c.w).lower > 0.0)) {
        return result;
    }
    const auto d1 = derivativesOf(spline, span, h0, h1, 1);
    const auto d2 = derivativesOf(spline, span, h0, h1, 2);
    IntervalPoint first;
    IntervalPoint second;
    if (spline.spline.weights.empty()) {
        first = IntervalPoint{intervalOfRange(d1.x), intervalOfRange(d1.y)};
        second = IntervalPoint{intervalOfRange(d2.x), intervalOfRange(d2.y)};
    } else {
        // C' = N1 / W^2 and C'' = N2 / W^3.
        const auto n1x = (d1.x * c.w) - (c.x * d1.w);
        const auto n1y = (d1.y * c.w) - (c.y * d1.w);
        const auto two = exact::intervalOf(2.0);
        const auto n2x = (((d2.x * c.w) - (c.x * d2.w)) * c.w) - (two * (d1.w * n1x));
        const auto n2y = (((d2.y * c.w) - (c.y * d2.w)) * c.w) - (two * (d1.w * n1y));
        const auto ww = c.w * c.w;
        const auto www = ww * c.w;
        first = IntervalPoint{exact::quotient(intervalOfRange(n1x), intervalOfRange(ww)),
                              exact::quotient(intervalOfRange(n1y), intervalOfRange(ww))};
        second = IntervalPoint{exact::quotient(intervalOfRange(n2x), intervalOfRange(www)),
                               exact::quotient(intervalOfRange(n2y), intervalOfRange(www))};
    }
    const auto dot = (first.x * first.x) + (first.y * first.y);
    const double dotLow = lowerOf(dot);
    const double longest = lengthAbove(first);
    const double shortest = norm(magnitudeBelow(first.x), magnitudeBelow(first.y)) * kDown;
    if (!(dotLow > 0.0) || !(shortest > 0.0) || !std::isfinite(longest)) {
        return result;
    }
    const auto cross = (first.x * second.y) - (first.y * second.x);
    result.cone = dotLow / longest * kDown;
    result.bend = magnitudeAbove(cross) / shortest * kUp;
    result.speed = longest;
    result.valid = result.cone > 0.0 && std::isfinite(result.bend);
    return result;
}

// --- The comparison of two pieces ------------------------------------------------

struct Side {
    // Every point of the first piece is at least `far` from every point of
    // the second one.
    bool far = false;
    // An upper bound of the distance from each point of the first piece to
    // the second spline.
    double near = kInfinity;
};

// The fit of the first piece on the polynomial of a span of the second
// spline (see the top of this file): lambda(I) = [lmin, lmax], and the bounds
// of D and of the normal part.
struct Fit {
    bool valid = false;
    // The foot of the middle of the piece.
    double foot = 0.0;
    double lmin = 0.0;
    double lmax = 0.0;
    double dMax = kInfinity;
    double nMax = kInfinity;
    double nMin = 0.0;
    // The length of the derivative of the second spline at the foot, in
    // doubles: only for the room of the bend (see sideOf()).
    double speed = 0.0;
};

// The map lambda of a fit: from the ends of the first piece to f0 and f1 on
// the second span, with the bend rho (one for an affine map).
struct Bent {
    double f0 = 0.0;
    double f1 = 0.0;
    double rho = 1.0;
};

// The ends of lambda at the feet of the ends of the first piece, and its bend
// from the foot s0 of the middle, when the three feet lie inside the span
// and the middle one falls within the middle half of the other two;
// otherwise the affine map from l0 to l1 (tangent at the middle). Only a
// fit: no decision rests on it.
Bent bentOn(const Piece& a, const SplineMeaning& second, const Plain& plain, std::size_t span,
            double s0, double l0, double l1, double length) {
    const Bent affine{l0, l1, 1.0};
    const auto& s = second.spans[span];
    const auto inside = [&s](double u) {
        return s.start < u && u < s.end;
    };
    if (!inside(s0) || !inside(l0) || !inside(l1)) {
        return affine;
    }
    const auto& first = *a.spline;
    const double g0 =
        footOn(second, plain, span, localOn(first, *a.plain, a.span, a.lo).point, l0, length);
    const double g1 =
        footOn(second, plain, span, localOn(first, *a.plain, a.span, a.hi).point, l1, length);
    if (!inside(g0) || !inside(g1) || g0 == g1) {
        return affine;
    }
    const double v = (s0 - g0) / (g1 - g0);
    const bool middle = v > kLowestMiddle && v < 1.0 - kLowestMiddle;
    if (!middle) {
        return affine;
    }
    const double rho = v / (1.0 - v);
    // Nearly affine: the affine map, which keeps a spline without weights
    // without them.
    if (std::fabs(rho - 1.0) <= kAffineBend) {
        return Bent{g0, g1, 1.0};
    }
    return Bent{g0, g1, rho};
}

Fit fitOn(const Piece& a, const std::vector<HomogeneousInterval>& own, const SplineMeaning& second,
          const Plain& plain, std::size_t span, double start) {
    Fit fit;
    const auto& first = *a.spline;
    const double m = middleOf(a.lo, a.hi);
    const auto at = localOn(first, *a.plain, a.span, m);
    // The length of the piece, roughly: for the tolerance of the feet.
    const double length = norm(at.first.x, at.first.y) * (a.hi - a.lo);
    const double s0 = footOn(second, plain, span, at.point, start, length);
    const auto foot = localOn(second, plain, span, s0);
    const double speed = (foot.first.x * foot.first.x) + (foot.first.y * foot.first.y);
    if (!(speed > 0.0) || !std::isfinite(speed)) {
        return fit;
    }
    const double slope = ((at.first.x * foot.first.x) + (at.first.y * foot.first.y)) / speed;
    const double l0 = s0 + (slope * (a.lo - m));
    const double l1 = s0 + (slope * (a.hi - m));
    if (!std::isfinite(l0) || !std::isfinite(l1) || l0 == l1) {
        return fit;
    }
    const auto bent = bentOn(a, second, plain, span, s0, l0, l1, length);
    const double f0 = bent.f0;
    const double f1 = bent.f1;
    fit.foot = s0;
    fit.speed = std::sqrt(speed);
    fit.lmin = std::min(f0, f1);
    fit.lmax = std::max(f0, f1);
    auto along = polynomialCoefficients(second, span, fit.lmin, fit.lmax);
    auto d1 = derivativesOf(second, span, fit.lmin, fit.lmax, 1);
    if (f0 > f1) {
        std::reverse(along.begin(), along.end());
        std::reverse(d1.x.c.begin(), d1.x.c.end());
        std::reverse(d1.y.c.begin(), d1.y.c.end());
        std::reverse(d1.w.c.begin(), d1.w.c.end());
    }
    const bool polynomial = second.spline.weights.empty() && bent.rho == 1.0;
    if (bent.rho != 1.0) {
        // The coefficient k times rho^k, also those of the derivative.
        const auto rho = exact::intervalOf(bent.rho);
        auto power = exact::intervalOf(1.0);
        for (std::size_t k = 0; k < along.size(); ++k) {
            along[k] =
                HomogeneousInterval{along[k].x * power, along[k].y * power, along[k].w * power};
            if (k < d1.x.c.size()) {
                d1.x.c[k] = d1.x.c[k] * power;
                d1.y.c[k] = d1.y.c[k] * power;
                d1.w.c[k] = d1.w.c[k] * power;
            }
            power = power * rho;
        }
    }
    const auto pa = polynomialsOf(first, a.lo, a.hi, own);
    auto pb = polynomialsOf(second, a.lo, a.hi, along);
    if (bent.rho != 1.0 && second.spline.weights.empty()) {
        pb.w = Poly{a.lo, a.hi, {}, false};
        for (const auto& c : along) {
            pb.w.c.push_back(c.w);
        }
    }
    const auto ra = range(pa.w);
    const auto rb = range(pb.w);
    if (!(ra.lower > 0.0) || !(rb.lower > 0.0)) {
        return fit;
    }
    // The differences of the coefficients, and the normal part.
    const auto dx = (pb.x * pa.w) - (pa.x * pb.w);
    const auto dy = (pb.y * pa.w) - (pa.y * pb.w);
    // The tangent of the second spline at lambda(t): its derivative with
    // respect to its own parameter (the factor of lambda does not change the
    // direction), times W^2.
    const auto tx = polynomial ? d1.x : (d1.x * pb.w) - (pb.x * d1.w);
    const auto ty = polynomial ? d1.y : (d1.y * pb.w) - (pb.y * d1.w);
    const auto pn = (tx * dy) - (ty * dx);
    const auto rt = range((tx * tx) + (ty * ty));
    if (!(rt.lower > 0.0) || !std::isfinite(rt.upper)) {
        return fit;
    }
    const double tLow = std::sqrt(rt.lower) * kDown;
    const double tHigh = std::sqrt(rt.upper) * kUp;
    const double wLow = ra.lower * rb.lower * kDown;
    const double wHigh = ra.upper * rb.upper * kUp;
    fit.dMax = norm(magnitudeAbove(range(dx)), magnitudeAbove(range(dy))) * kUp / wLow;
    const auto rp = range(pn);
    fit.nMax = magnitudeAbove(rp) * kUp / (tLow * wLow);
    if (rp.lower > 0.0) {
        fit.nMin = rp.lower * kDown / (tHigh * wHigh);
    } else if (rp.upper < 0.0) {
        fit.nMin = -rp.upper * kDown / (tHigh * wHigh);
    }
    fit.valid = std::isfinite(fit.dMax) && std::isfinite(fit.nMax) && std::isfinite(fit.nMin);
    return fit;
}

// The near bound of a fit on a span, with c and K known on [h0, h1] (which
// holds lambda(I)): on lambda(I) grown by eta. The point found may lie beyond
// the span by `beyond`: then the end of the span, a point of the spline, is
// within speed * beyond of it.
double nearOf(const Fit& fit, const SplineMeaning& second, std::size_t span, double h0, double h1,
              const Bend& known) {
    const auto& s = second.spans[span];
    const double guess = 2.0 * fit.dMax * kUp / known.cone * kUp;
    const double n0 = below(fit.lmin - guess);
    const double n1 = above(fit.lmax + guess);
    const double beyond = std::max({0.0, above(s.start - n0), above(n1 - s.end)});
    const auto wide =
        n0 < h0 || n1 > h1 ? bendOf(second, span, std::min(n0, h0), std::max(n1, h1)) : known;
    if (!wide.valid) {
        return kInfinity;
    }
    const double eta = fit.dMax * kUp / wide.cone * kUp;
    if (!(eta <= guess)) {
        return kInfinity;
    }
    return ((fit.nMax * kUp) + (0.5 * wide.bend * eta * eta * kUp) + (wide.speed * beyond * kUp)) *
           kUp;
}

// The span next to `span` on the side of its start (or end), for a foot
// stuck there; nothing at an end of an open spline.
std::optional<std::size_t> neighbourOf(const SplineMeaning& spline, std::size_t span,
                                       bool atStart) {
    const auto count = spline.spans.size();
    if (atStart) {
        if (span > 0) {
            return span - 1;
        }
        return spline.closed && count > 1 ? std::optional<std::size_t>(count - 1) : std::nullopt;
    }
    if (span + 1 < count) {
        return span + 1;
    }
    return spline.closed && count > 1 ? std::optional<std::size_t>(0) : std::nullopt;
}

// The first piece against the second (see the top of this file): far against
// the second piece, near against the second spline, on the span of the
// second piece or, when the foot is stuck at one of its ends, on the span
// next to it.
Side sideOf(const Piece& a, const std::vector<HomogeneousInterval>& own, const Piece& b, double far,
            bool wantNear) {
    Side side;
    const auto& second = *b.spline;
    const auto& span = second.spans[b.span];
    const auto fit = fitOn(a, own, second, *b.plain, b.span, middleOf(b.lo, b.hi));
    if (!fit.valid) {
        return side;
    }
    // Far, on the hull of J and lambda(I); for the near bound, with room for
    // lambda(I) grown by eta (nearOf()) when it is small, so that one bend
    // serves both. A wider interval only weakens c and K.
    double h0 = std::min(fit.lmin, b.lo);
    double h1 = std::max(fit.lmax, b.hi);
    if (wantNear) {
        const double room = 4.0 * fit.dMax / fit.speed;
        if (room <= 0.5 * (fit.lmax - fit.lmin)) {
            h0 = std::min(h0, below(fit.lmin - room));
            h1 = std::max(h1, above(fit.lmax + room));
        }
    }
    const auto hull = bendOf(second, b.span, h0, h1);
    if (hull.valid) {
        const double e0 = (fit.dMax + far) * kUp / hull.cone * kUp;
        if (fit.nMin > 0.0 && (fit.nMin * kDown) - (0.5 * hull.bend * e0 * e0 * kUp) >= far * kUp) {
            side.far = true;
            return side;
        }
        const double apart = std::max(below(b.lo - fit.lmax), below(fit.lmin - b.hi));
        if (apart > e0 * kUp) {
            side.far = true;
            return side;
        }
        if (wantNear) {
            side.near = nearOf(fit, second, b.span, h0, h1, hull);
        }
    }
    if (!wantNear) {
        return side;
    }
    const bool atStart = fit.foot == span.start;
    if (!atStart && fit.foot != span.end) {
        return side;
    }
    const auto next = neighbourOf(second, b.span, atStart);
    if (!next) {
        return side;
    }
    const auto& other = second.spans[*next];
    const auto moved = fitOn(a, own, second, *b.plain, *next, atStart ? other.end : other.start);
    if (!moved.valid) {
        return side;
    }
    const auto bend = bendOf(second, *next, moved.lmin, moved.lmax);
    if (bend.valid) {
        side.near = std::min(side.near, nearOf(moved, second, *next, moved.lmin, moved.lmax, bend));
    }
    return side;
}

// --- The search ------------------------------------------------------------------

struct Cell {
    Piece a;
    Piece b;
    int depth = 0;
    // The outlines of the pieces, once known: a division keeps the one of
    // the piece it does not divide.
    std::optional<Outline> outlineA;
    std::optional<Outline> outlineB;
};

struct Search {
    double threshold = 0.0;
    double far = 0.0;
    double small = 0.0;
    bool used = false;
    std::vector<PathBox> zones;
    std::vector<Cell> solver;
};

PathBox boxOf(const Cell& cell) {
    return PathBox{cell.a.lo, cell.a.hi, cell.b.lo, cell.b.hi};
}

bool splittable(const Piece& piece) {
    const double middle = middleOf(piece.lo, piece.hi);
    return middle > piece.lo && middle < piece.hi;
}

// Divides the cell, the piece with the longer box first; false when neither
// piece divides.
bool divide(const Cell& cell, bool firstLonger, std::vector<Cell>& stack) {
    bool splitA = firstLonger;
    if (!splittable(splitA ? cell.a : cell.b)) {
        splitA = !splitA;
    }
    const Piece& piece = splitA ? cell.a : cell.b;
    if (!splittable(piece)) {
        return false;
    }
    const double middle = middleOf(piece.lo, piece.hi);
    Cell low = cell;
    Cell high = cell;
    ++low.depth;
    ++high.depth;
    if (splitA) {
        low.a.hi = middle;
        high.a.lo = middle;
        low.outlineA.reset();
        high.outlineA.reset();
    } else {
        low.b.hi = middle;
        high.b.lo = middle;
        low.outlineB.reset();
        high.outlineB.reset();
    }
    stack.push_back(high);
    stack.push_back(low);
    return true;
}

void searchFrom(Search& search, const Cell& start) {
    std::vector<Cell> stack{start};
    while (!stack.empty()) {
        auto cell = std::move(stack.back());
        stack.pop_back();
        if (!cell.outlineA) {
            cell.outlineA = outlineOf(cell.a);
        }
        if (!cell.outlineB) {
            cell.outlineB = outlineOf(cell.b);
        }
        const auto& oa = *cell.outlineA;
        const auto& ob = *cell.outlineB;
        if (!oa.known || !ob.known) {
            search.solver.push_back(cell);
            continue;
        }
        if (gapOf(oa.box, ob.box) > search.far) {
            continue;
        }
        const bool small = oa.diameter <= search.small && ob.diameter <= search.small;
        if (transversal(oa.cone, ob.cone)) {
            search.solver.push_back(cell);
            continue;
        }
        const bool isAligned = aligned(oa.cone, ob.cone);
        if (isAligned) {
            search.used = true;
            if (reachOf(oa.box, ob.box) <= search.threshold) {
                search.zones.push_back(boxOf(cell));
                continue;
            }
            const auto sideA = sideOf(cell.a, oa.coefficients, cell.b, search.far, !small);
            if (sideA.far) {
                continue;
            }
            if (small || (oa.spread <= search.small && ob.spread <= search.small)) {
                search.solver.push_back(cell);
                continue;
            }
            if (sideA.near <= search.threshold) {
                const auto sideB = sideOf(cell.b, ob.coefficients, cell.a, search.far, true);
                if (sideB.far) {
                    continue;
                }
                if (sideB.near <= search.threshold) {
                    search.zones.push_back(boxOf(cell));
                    continue;
                }
            }
        } else if (small || cell.depth >= kMaxDepth) {
            search.solver.push_back(cell);
            continue;
        }
        if (!divide(cell, oa.diameter >= ob.diameter, stack)) {
            search.solver.push_back(cell);
        }
    }
}

// The piece as a curve of the solver of two curves, with room beyond it for
// the Krawczyk test of a solution at its ends.
PathCurve curveOf(const Piece& piece) {
    const auto& spline = *piece.spline;
    const double width = piece.hi - piece.lo;
    PathCurve curve;
    curve.start = piece.lo;
    curve.end = piece.hi;
    curve.lowerLimit = std::max(spline.first, piece.lo - width);
    curve.upperLimit = std::min(spline.last, piece.hi + width);
    if (!(curve.lowerLimit <= curve.start)) {
        curve.lowerLimit = curve.start;
    }
    if (!(curve.upperLimit >= curve.end)) {
        curve.upperLimit = curve.end;
    }
    const auto* s = &spline;
    curve.enclose = [s](double lo, double hi) {
        const auto e = envelope(*s, lo, hi);
        return PathEnclosure{e.point.x, e.point.y, e.derivative.x, e.derivative.y};
    };
    curve.evaluate = [s](double u) {
        const auto before = derivativesAt(*s, u, 1, SpanSide::before);
        const auto after = derivativesAt(*s, u, 1, SpanSide::after);
        return PathEnclosure{after[0].x, after[0].y, intervalHull(before[1].x, after[1].x),
                             intervalHull(before[1].y, after[1].y)};
    };
    return curve;
}

bool touches(const PathBox& a, const PathBox& b) {
    return a.firstLower <= b.firstUpper && b.firstLower <= a.firstUpper &&
           a.secondLower <= b.secondUpper && b.secondLower <= a.secondUpper;
}

std::size_t rootOf(std::vector<std::size_t>& parent, std::size_t i) {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    return i;
}

// The zones as near zones, numbered by groups of zones that touch.
void appendGroups(const std::vector<PathBox>& zones, std::vector<PathOutcome>& outcomes) {
    std::vector<std::size_t> order(zones.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&zones](std::size_t i, std::size_t j) {
        return zones[i].firstLower < zones[j].firstLower;
    });
    std::vector<std::size_t> parent(zones.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    for (std::size_t k = 0; k < order.size(); ++k) {
        const auto& zone = zones[order[k]];
        for (std::size_t l = k + 1; l < order.size(); ++l) {
            const auto& next = zones[order[l]];
            if (next.firstLower > zone.firstUpper) {
                break;
            }
            if (touches(zone, next)) {
                const auto ri = rootOf(parent, order[k]);
                const auto rj = rootOf(parent, order[l]);
                parent[std::max(ri, rj)] = std::min(ri, rj);
            }
        }
    }
    // Groups numbered in the order of their first zone.
    std::vector<std::size_t> number(zones.size(), zones.size());
    std::size_t next = 0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto root = rootOf(parent, i);
        if (number[root] == zones.size()) {
            number[root] = next++;
        }
        PathOutcome outcome;
        outcome.kind = PathOutcomeKind::nearZone;
        outcome.box = zones[i];
        outcome.group = number[root];
        outcomes.push_back(std::move(outcome));
    }
}

}  // namespace

NearPairs nearPairs(const SplineMeaning& first, const SplineMeaning& second, double threshold,
                    double delta) {
    Search search;
    search.threshold = threshold;
    search.far = kFarFraction * delta;
    search.small = 0.5 * (threshold - search.far);
    const auto plainA = plainOf(first);
    const auto plainB = plainOf(second);
    for (std::size_t i = 0; i < first.spans.size(); ++i) {
        for (std::size_t j = 0; j < second.spans.size(); ++j) {
            const auto& si = first.spans[i];
            const auto& sj = second.spans[j];
            searchFrom(search, Cell{Piece{&first, &plainA, i, si.start, si.end},
                                    Piece{&second, &plainB, j, sj.start, sj.end}, 0, std::nullopt,
                                    std::nullopt});
        }
    }
    NearPairs result;
    if (!search.used) {
        return result;
    }
    result.used = true;
    auto zones = std::move(search.zones);
    std::vector<PathOutcome> lone;
    for (const auto& cell : search.solver) {
        const auto curveA = curveOf(cell.a);
        const auto curveB = curveOf(cell.b);
        for (auto& outcome : solvePaths(curveA, curveB, threshold, 0.0)) {
            if (outcome.kind == PathOutcomeKind::nearZone ||
                outcome.kind == PathOutcomeKind::nearStretch) {
                if (outcome.zones.empty()) {
                    zones.push_back(outcome.box);
                } else {
                    zones.insert(zones.end(), outcome.zones.begin(), outcome.zones.end());
                }
            } else {
                lone.push_back(std::move(outcome));
            }
        }
    }
    appendGroups(zones, result.outcomes);
    for (auto& outcome : lone) {
        result.outcomes.push_back(std::move(outcome));
    }
    return result;
}

}  // namespace solid_space::geom2d::detail

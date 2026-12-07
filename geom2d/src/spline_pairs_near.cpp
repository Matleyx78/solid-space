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
// cone is the box of its first derivatives (envelope() of spline_meaning.hpp).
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
//      of the first piece, or its opposite): the two comparisons below, one
//      from each piece; far from either: discarded; near from both: a near
//      zone; both boxes not larger than small: a near zone (step 1 left them
//      within far, so every point of each piece lies within
//      small + far + small = h of every point of the other);
//   4. neither, with both boxes not larger than small, or after kMaxDepth
//      divisions: the cell goes to the solver of two curves;
//   5. otherwise divided.
// The division ends: each piece divides finitely many times in doubles, and a
// cell that cannot be divided is a near zone (aligned) or goes to the solver.
//
// The comparison of a piece A on I = [lo, hi] with the span polynomial B of
// the other piece (on J, within its span). B is the polynomial of the span,
// also beyond the span: there it is not the spline, and is only a tool. In
// doubles, s0 is the foot of A(m) (m the middle of I) on B (Newton steps
// within the span) and the slope is A'(m) . B'(s0) / |B'(s0)|^2; lambda is the
// affine map with lambda(lo) = s0 + slope (lo - m) and lambda(hi) = s0 +
// slope (hi - m), as rounded, so lambda is exactly affine whatever the
// roundings: they only make it a worse fit. With the homogeneous Bezier
// coefficients (spline_meaning.hpp) of A on I and of B on lambda(I), in the
// same order (reversed when the slope is negative), B(lambda(t)) and A(t) are
// two polynomials in the Bernstein basis of I, and bernstein.hpp gives, on
// their interval coefficients (whose family holds the exact ones):
//   Dn = (Xb Wa - Xa Wb, Yb Wa - Ya Wb), so D(t) = B(lambda(t)) - A(t) =
//     Dn / (Wa Wb): the differences of the coefficients before evaluating,
//     which cancel when the two arcs are the same curve with an affine change
//     of parameter (and leave the offset when they are near);
//   Tn = (Xb' Wb - Xb Wb', Yb' Wb - Yb Wb') = Wb^2 lambda' B'(lambda(t)), the
//     derivative of B(lambda(t)) with respect to t;
//   Pn = Tn x Dn, so the normal part of D, n(t) = T x D with T the unit
//     tangent of B at lambda(t), is Pn / (|Tn| Wa Wb) up to the sign of
//     lambda'.
// With the ranges of these polynomials (the convex hull of the coefficients),
// for every t in I: |D(t)| <= Dmax, |n(t)| <= nmax and, when Pn has a certain
// sign, |n(t)| >= nmin. On an interval H of parameters of B that holds
// lambda(I), the polynomials of B' = N1 / W^2 and B'' = N2 / W^3 (N1 =
// X' W - X W', N2 = (X'' W - X W'') W - 2 W' N1) give the box of the
// derivatives and of the second derivatives on H, and with them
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
// cell is discarded.
//
// Near (every point of A on I within h of the spline B). Let eta = Dmax / c,
// with c and K on an interval H' that holds lambda(I) grown by eta on each
// side, within the span of B (so B is the spline there). For t in I, s0 =
// lambda(t) and g(x) = T . (B(s0 + x) - A(t)): g(0) = T . D(t) and g'(x) =
// T . B'(s0 + x) >= c, so g vanishes at some x* with |x*| <= |D(t)| / c <=
// eta. There B(s0 + x*) - A(t) is across T, of length |T x (B(s0 + x*) -
// A(t))| <= |n(t)| + K x*^2 / 2. So every point of A on I lies within
// nmax + K eta^2 / 2 of a point of B. A cell is a near zone when this holds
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
// d of a few rounding errors. With a correspondence that is not affine (other
// weights, other speeds) the fit errs by about the square of the length of
// the piece, and its effect on the bounds by its square: a few divisions more.
// Where the two arcs cross at a small angle theta, the cells near the crossing
// divide down to the length h / theta where they are near: about
// log2(theta / h) cells deep, a few cells per level. At the ends of a shared
// stretch (an end of a spline, or a knot of the other) the cells divide down
// to small: about 44 levels, a few cells per level.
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
// exact/interval.hpp and bernstein.hpp, the four operations, std::sqrt,
// std::fabs and std::nextafter on doubles, a fixed order of divisions; no
// trigonometry. The roundings of the bounds in doubles are covered by the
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

struct Piece {
    const SplineMeaning* spline = nullptr;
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
};

Outline outlineOf(const Piece& piece) {
    Outline outline;
    for (const auto& c : stretchCoefficients(*piece.spline, piece.span, piece.lo, piece.hi)) {
        const auto x = exact::quotient(c.x, c.w);
        const auto y = exact::quotient(c.y, c.w);
        outline.box.minX = std::min(outline.box.minX, lowerOf(x));
        outline.box.maxX = std::max(outline.box.maxX, upperOf(x));
        outline.box.minY = std::min(outline.box.minY, lowerOf(y));
        outline.box.maxY = std::max(outline.box.maxY, upperOf(y));
    }
    const auto& b = outline.box;
    outline.known = std::isfinite(b.minX) && std::isfinite(b.maxX) && std::isfinite(b.minY) &&
                    std::isfinite(b.maxY);
    if (!outline.known) {
        return outline;
    }
    outline.diameter = above(norm(b.maxX - b.minX, b.maxY - b.minY) * kUp);
    outline.cone = envelope(*piece.spline, piece.lo, piece.hi).derivative;
    return outline;
}

// A lower bound of the distance between two boxes.
double gapOf(const Box& a, const Box& b) {
    const double gx = std::max({0.0, below(a.minX - b.maxX), below(b.minX - a.maxX)});
    const double gy = std::max({0.0, below(a.minY - b.maxY), below(b.minY - a.maxY)});
    return norm(gx, gy) * kDown;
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
// The arithmetic of bernstein.cpp (the sum after elevation, the product and
// the derivative, by the binomial identities written there), on the
// intervals of exact/interval.hpp, with the binomial coefficients as doubles:
// they are exact integers up to C(56, k) < 2^53; beyond, a product is of
// nothing (no degree here comes near: at most 4 p - 2 <= 38). A polynomial
// may be the exact constant one (the weight of a spline without weights), so
// that the products by it cost nothing.

constexpr std::size_t kMaxBinomial = 56;

double binomial(std::size_t n, std::size_t k) {
    static const std::vector<std::vector<double>> table = [] {
        std::vector<std::vector<double>> rows(kMaxBinomial + 1);
        for (std::size_t r = 0; r <= kMaxBinomial; ++r) {
            rows[r].assign(r + 1, 1.0);
            for (std::size_t i = 1; i < r; ++i) {
                rows[r][i] = rows[r - 1][i - 1] + rows[r - 1][i];
            }
        }
        return rows;
    }();
    return table[n][k];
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

// The derivative with respect to the parameter: n / (hi - lo) times the
// differences of the coefficients.
Poly derivative(const Poly& p) {
    const std::size_t n = degreeOf(p);
    if (n == 0) {
        return Poly{p.lo, p.hi, {exact::intervalOf(0.0)}, false};
    }
    const auto factor = exact::quotient(exact::intervalOf(static_cast<double>(n)),
                                        exact::intervalOf(p.hi) - exact::intervalOf(p.lo));
    std::vector<Interval> result(n);
    for (std::size_t i = 0; i < n; ++i) {
        result[i] = factor * (p.c[i + 1] - p.c[i]);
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

// The point and the first two derivatives of the polynomial of a span at a
// parameter within the span, in doubles (centres).
struct Local {
    Point2 point;
    Point2 first;
    Point2 second;
};

Local localOn(const SplineMeaning& spline, std::size_t span, double u) {
    const auto& s = spline.spans[span];
    const double v = std::clamp(u, s.start, s.end);
    const auto side = v == s.end ? SpanSide::before : SpanSide::after;
    const auto values = derivativesAt(spline, v, 2, side);
    return Local{{values[0].x.centre, values[0].y.centre},
                 {values[1].x.centre, values[1].y.centre},
                 {values[2].x.centre, values[2].y.centre}};
}

// The parameter of the span nearest to p: Newton steps from `start`, kept in
// the span. Only a fit: no decision rests on it.
double footOn(const SplineMeaning& spline, std::size_t span, Point2 p, double start) {
    const auto& s = spline.spans[span];
    double u = std::clamp(start, s.start, s.end);
    for (int step = 0; step < kFootSteps; ++step) {
        const auto local = localOn(spline, span, u);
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
        u = next;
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
    const auto x1 = derivative(c.x);
    const auto y1 = derivative(c.y);
    const auto w1 = derivative(c.w);
    const auto n1x = (x1 * c.w) - (c.x * w1);
    const auto n1y = (y1 * c.w) - (c.y * w1);
    const auto x2 = derivative(x1);
    const auto y2 = derivative(y1);
    const auto w2 = derivative(w1);
    const auto two = exact::intervalOf(2.0);
    const auto n2x = (((x2 * c.w) - (c.x * w2)) * c.w) - (two * (w1 * n1x));
    const auto n2y = (((y2 * c.w) - (c.y * w2)) * c.w) - (two * (w1 * n1y));
    const auto ww = c.w * c.w;
    const auto www = ww * c.w;
    const IntervalPoint first{exact::quotient(intervalOfRange(n1x), intervalOfRange(ww)),
                              exact::quotient(intervalOfRange(n1y), intervalOfRange(ww))};
    const IntervalPoint second{exact::quotient(intervalOfRange(n2x), intervalOfRange(www)),
                               exact::quotient(intervalOfRange(n2y), intervalOfRange(www))};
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
};

Fit fitOn(const Piece& a, const SplineMeaning& second, std::size_t span, double start) {
    Fit fit;
    const auto& first = *a.spline;
    const double m = middleOf(a.lo, a.hi);
    const auto at = localOn(first, a.span, m);
    const double s0 = footOn(second, span, at.point, start);
    const auto foot = localOn(second, span, s0);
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
    fit.foot = s0;
    fit.lmin = std::min(l0, l1);
    fit.lmax = std::max(l0, l1);
    auto along = polynomialCoefficients(second, span, fit.lmin, fit.lmax);
    if (l0 > l1) {
        std::reverse(along.begin(), along.end());
    }
    const auto pa =
        polynomialsOf(first, a.lo, a.hi, stretchCoefficients(first, a.span, a.lo, a.hi));
    const auto pb = polynomialsOf(second, a.lo, a.hi, along);
    const auto ra = range(pa.w);
    const auto rb = range(pb.w);
    if (!(ra.lower > 0.0) || !(rb.lower > 0.0)) {
        return fit;
    }
    // The differences of the coefficients, and the normal part.
    const auto dx = (pb.x * pa.w) - (pa.x * pb.w);
    const auto dy = (pb.y * pa.w) - (pa.y * pb.w);
    const auto wb1 = derivative(pb.w);
    const auto tx = (derivative(pb.x) * pb.w) - (pb.x * wb1);
    const auto ty = (derivative(pb.y) * pb.w) - (pb.y * wb1);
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
Side sideOf(const Piece& a, const Piece& b, double far, bool wantNear) {
    Side side;
    const auto& second = *b.spline;
    const auto& span = second.spans[b.span];
    const auto fit = fitOn(a, second, b.span, middleOf(b.lo, b.hi));
    if (!fit.valid) {
        return side;
    }
    // Far, on the hull of J and lambda(I).
    const double h0 = std::min(fit.lmin, b.lo);
    const double h1 = std::max(fit.lmax, b.hi);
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
    const auto moved = fitOn(a, second, *next, atStart ? other.end : other.start);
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
    } else {
        low.b.hi = middle;
        high.b.lo = middle;
    }
    stack.push_back(high);
    stack.push_back(low);
    return true;
}

void searchFrom(Search& search, const Cell& start) {
    std::vector<Cell> stack{start};
    while (!stack.empty()) {
        const auto cell = stack.back();
        stack.pop_back();
        const auto oa = outlineOf(cell.a);
        const auto ob = outlineOf(cell.b);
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
            const auto sideA = sideOf(cell.a, cell.b, search.far, !small);
            if (sideA.far) {
                continue;
            }
            if (small) {
                search.zones.push_back(boxOf(cell));
                continue;
            }
            if (sideA.near <= search.threshold) {
                const auto sideB = sideOf(cell.b, cell.a, search.far, true);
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
            if (isAligned) {
                search.zones.push_back(boxOf(cell));
            } else {
                search.solver.push_back(cell);
            }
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
    for (std::size_t i = 0; i < first.spans.size(); ++i) {
        for (std::size_t j = 0; j < second.spans.size(); ++j) {
            const auto& si = first.spans[i];
            const auto& sj = second.spans[j];
            searchFrom(search, Cell{Piece{&first, i, si.start, si.end},
                                    Piece{&second, j, sj.start, sj.end}, 0});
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

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The certified common points of two parametric curves (curve_pair.hpp; stage
// 0.4, package PS4). The proofs are next to the code that relies on them.
//
// Notation. C1 and C2 are the two exact curves, t and s their parameters,
// F(t, s) = C1(t) - C2(s). A solution is a zero of F with t in the search
// domain of the first curve and s in that of the second. The intervals of
// exact/interval.hpp are read here also as sets: every operation keeps, for
// every choice of exact values within the radii of its operands, the exact
// result within the radius of its result (the proofs of interval.cpp hold for
// any such choice), so an interval computed from boxes that hold sets of
// values holds every value that the same formula gives on them.

#include "curve_pair.hpp"

#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <array>
#include <cassert>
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
using exact::intervalOf;
using robust::Sign;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// The isolation box of the Krawczyk test grows the cell by this fraction of
// its width on each side: enough for an exact solution on the edge shared by
// two cells to lie inside the isolation boxes of both, so that the first one
// to certify it isolates it from the other one (steps 1 and 7 of
// curve_pair.hpp). Small, so that the box rarely reaches another solution.
constexpr double kIsolationGrowth = 0.125;

// The factor of the reaches in the separation of step 6 (see process()).
constexpr double kSeparationFactor = 2.0;

// The Krawczyk steps that narrow the box of a certified crossing. Each one
// keeps the solution (see Search::narrow()); three bring a box of a well
// conditioned crossing close to the errors of the evaluations.
constexpr int kNarrowingSteps = 3;

bool isKnown(const IntervalPoint& point) noexcept {
    return exact::isKnown(point.x) && exact::isKnown(point.y);
}

bool isKnown(const CurveEnclosure& enclosure) noexcept {
    return isKnown(enclosure.point) && isKnown(enclosure.derivative);
}

// Every value of the interval is positive.
bool isPositive(const Interval& value) noexcept {
    const auto sign = exact::certainSign(value);
    return sign.has_value() && *sign == Sign::positive;
}

// No value of the interval is zero (and the interval says something).
bool isNonzero(const Interval& value) noexcept {
    return exact::certainSign(value).has_value();
}

// An interval of |X| for every X of value: ||X| - |c|| <= |X - c| <= r.
Interval magnitude(const Interval& value) noexcept {
    return Interval{std::fabs(value.centre), value.radius};
}

// A double at most every value of the interval (-infinity, or NaN for an
// interval that says nothing: the callers check isKnown() first).
//
// Proof. Let z = c - r (exact) and f = fl(z). If f <= z, the double below f is
// below z. If f > z, f is the double nearest to z, so z is at least the middle
// of f and the double below it, and above that double. When f overflows to
// +infinity, z is beyond the largest double plus half its spacing, so above
// the largest double, which is the double below +infinity.
double lowerBound(const Interval& value) noexcept {
    return std::nextafter(value.centre - value.radius, -kInfinity);
}

// A double at least every value of the interval: the mirror of lowerBound().
double upperBound(const Interval& value) noexcept {
    return std::nextafter(value.centre + value.radius, kInfinity);
}

// A double in [lower, upper], near its middle: 0.5 x is exact unless it is
// subnormal, and rounding is monotone, so the sum stays in the range up to
// those roundings, which the clamp removes.
double middle(const ParameterRange& range) noexcept {
    const double centre = (0.5 * range.lower) + (0.5 * range.upper);
    return std::clamp(centre, range.lower, range.upper);
}

// The point where a range is divided: a double strictly inside it, or nothing
// when no double lies strictly between its ends (the range cannot be divided).
std::optional<double> divisionPoint(const ParameterRange& range) noexcept {
    const double centre = middle(range);
    if (range.lower < centre && centre < range.upper) {
        return centre;
    }
    const double next = std::nextafter(range.lower, range.upper);
    if (next < range.upper) {
        return next;
    }
    return std::nullopt;
}

// The exact width of a range, as an interval.
Interval width(const ParameterRange& range) noexcept {
    return intervalOf(range.upper) - intervalOf(range.lower);
}

// An interval of a number at least sqrt(A^2 + B^2) for every A of a and B of
// b: the square root of an interval of A^2 + B^2 (not negative), or, when the
// centre of that is not positive, |A| + |B| >= sqrt(A^2 + B^2).
Interval normBound(const Interval& a, const Interval& b) noexcept {
    const Interval square = (a * a) + (b * b);
    if (square.centre > 0.0) {
        return exact::squareRoot(square);
    }
    return magnitude(a) + magnitude(b);
}

// The reach of the chord of a piece: an interval of a number h such that every
// point of the curve on range lies within h of the chord segment between its
// two end points, and every point of the chord within h of the curve.
//
// Proof. Let [a, b] be the range, C the curve, L(t) the point of the chord at
// t, L(t) = C(a) + (t - a) / (b - a) (C(b) - C(a)). With m1 the mean of C' on
// [a, t] and m2 its mean on [t, b],
//     C(t) - L(t) = ((b - t)(C(t) - C(a)) - (t - a)(C(b) - C(t))) / (b - a)
//                 = (t - a)(b - t)(m1 - m2) / (b - a).
// A mean of C' lies in the convex hull of its values, hence in the box D of
// the derivative on [a, b]; with rx and ry the radii of D, |m1 - m2| is at most
// the diagonal 2 sqrt(rx^2 + ry^2), and (t - a)(b - t) <= (b - a)^2 / 4, so
//     |C(t) - L(t)| <= (b - a) sqrt(rx^2 + ry^2) / 2 = h.
// Every point of the curve is C(t), within h of L(t) on the chord; every point
// of the chord is L(t) for some t in [a, b], within h of C(t).
Interval chordReach(const ParameterRange& range, const IntervalPoint& derivative) noexcept {
    return width(range) *
           normBound(intervalOf(derivative.x.radius), intervalOf(derivative.y.radius)) *
           intervalOf(0.5);
}

// A piece of a curve on a range: the boxes of its two end points and the reach
// of its chord (chordReach()). The fat chord, the points within reach of the
// chord, holds the piece.
struct Piece {
    ParameterRange range;
    IntervalPoint start;
    IntervalPoint end;
    Interval reach;
};

// The piece of curve on range, given the enclosure of the curve there; nothing
// when an end point or the reach says nothing.
std::optional<Piece> pieceOf(const PairCurve& curve, const ParameterRange& range,
                             const CurveEnclosure& enclosure) {
    Piece piece{range, curve.evaluate(range.lower).point, curve.evaluate(range.upper).point,
                chordReach(range, enclosure.derivative)};
    if (!isKnown(piece.start) || !isKnown(piece.end) || !exact::isKnown(piece.reach)) {
        return std::nullopt;
    }
    return piece;
}

// An interval of a number at least the distance from every point P of the
// box point to the segment between every Q0 of start and Q1 of end.
//
// The three bounds: |P - Q0| and |P - Q1| always; and the distance to the
// line of the segment, |cross(Q1 - Q0, P - Q0)| / |Q1 - Q0|, when the foot of
// the perpendicular lies certainly inside the segment, that is when
// 0 < (Q1 - Q0).(P - Q0) < |Q1 - Q0|^2 for every choice. The one with the
// smallest upper end is used (any of them would do).
Interval segmentReach(const IntervalPoint& point, const IntervalPoint& start,
                      const IntervalPoint& end) noexcept {
    const Interval vx = end.x - start.x;
    const Interval vy = end.y - start.y;
    const Interval wx = point.x - start.x;
    const Interval wy = point.y - start.y;
    Interval best = normBound(wx, wy);
    const Interval toEnd = normBound(point.x - end.x, point.y - end.y);
    if (upperBound(toEnd) < upperBound(best)) {
        best = toEnd;
    }
    const Interval along = (vx * wx) + (vy * wy);
    const Interval lengthSquared = (vx * vx) + (vy * vy);
    if (isPositive(along) && isPositive(lengthSquared - along)) {
        // lengthSquared > along > 0 for every choice, so its centre is
        // positive and its square root is that of a positive number.
        const Interval across =
            exact::quotient(magnitude((vx * wy) - (vy * wx)), exact::squareRoot(lengthSquared));
        if (exact::isKnown(across) && upperBound(across) < upperBound(best)) {
            best = across;
        }
    }
    return best;
}

// Whether every point of piece p lies closer than threshold to piece q.
//
// Proof. Let x be a point of p, A0 and A1 the end points of p, B0 and B1 those
// of q. By chordReach(), x lies within the reach of p of a point y of the
// segment [A0, A1]. The distance to the segment [B0, B1] is a convex function,
// so on [A0, A1] it is at most its largest value at the two ends: y lies
// within max(d(A0), d(A1)) of a point z of [B0, B1], where d is the distance
// to that segment. By chordReach() again, z lies within the reach of q of a
// point of q. So x lies within
//     reach of p + max(d(A0), d(A1)) + reach of q
// of the piece q, and the test checks that this is below the threshold for
// every choice of the end points in their boxes.
bool liesNear(const Piece& p, const Piece& q, double threshold) noexcept {
    const Interval slack = intervalOf(threshold) - p.reach - q.reach;
    return isPositive(slack) && isPositive(slack - segmentReach(p.start, q.start, q.end)) &&
           isPositive(slack - segmentReach(p.end, q.start, q.end));
}

// Whether the fat chords of two pieces, with their reaches times
// reachFactor (at least 1), lie farther apart than margin (zero or the
// threshold): then so do the pieces, which they hold.
//
// Proof. For a vector u (exact doubles), the projection u.X of the fat chord
// of a piece with ends A0, A1 and reach h lies in
// [min(u.A0, u.A1) - h |u|, max(u.A0, u.A1) + h |u|] (the segment projects
// between its ends, a disc of radius h on [-h |u|, h |u|]). When the
// projections of the two fat chords are apart by more than margin |u|, every
// two points X, Y of them have |u| |X - Y| >= |u.(X - Y)| > margin |u|. The test
// asks, for every choice of the end points in their boxes, that each end of
// one piece projects beyond each end of the other by more than
// (f (hA + hB) + margin) |u|, f = reachFactor >= 1, with |u| bounded above by
// normBound(). The
// directions tried: the two chords and their normals, from the centres of the
// end points (any direction would do; two segments apart are separated along
// one of them, two fat chords not always, and then the cell is divided).
bool chordsApart(const Piece& a, const Piece& b, double margin, double reachFactor) noexcept {
    const auto direction = [](const Piece& piece) {
        return std::pair{piece.end.x.centre - piece.start.x.centre,
                         piece.end.y.centre - piece.start.y.centre};
    };
    const auto [ax, ay] = direction(a);
    const auto [bx, by] = direction(b);
    const std::array<std::pair<double, double>, 4> axes{std::pair{ax, ay}, std::pair{-ay, ax},
                                                        std::pair{bx, by}, std::pair{-by, bx}};
    const Interval thickness = (intervalOf(reachFactor) * (a.reach + b.reach)) + intervalOf(margin);
    for (const auto& [ux, uy] : axes) {
        if (!std::isfinite(ux) || !std::isfinite(uy) || (ux == 0.0 && uy == 0.0)) {
            continue;
        }
        const Interval axisX = intervalOf(ux);
        const Interval axisY = intervalOf(uy);
        const auto project = [&](const IntervalPoint& point) {
            return (axisX * point.x) + (axisY * point.y);
        };
        const std::array<Interval, 2> onA{project(a.start), project(a.end)};
        const std::array<Interval, 2> onB{project(b.start), project(b.end)};
        const Interval gap = thickness * normBound(axisX, axisY);
        bool bAfterA = true;
        bool bBeforeA = true;
        for (const Interval& pa : onA) {
            for (const Interval& pb : onB) {
                bAfterA = bAfterA && isPositive(pb - pa - gap);
                bBeforeA = bBeforeA && isPositive(pa - pb - gap);
            }
        }
        if (bAfterA || bBeforeA) {
            return true;
        }
    }
    return false;
}

// A rough speed of a curve on a range: the size of the centre of the box of
// its derivative. Only for the heuristic choice of the grown intervals of the
// near test, never for a decision about the exact curves.
double roughSpeed(const IntervalPoint& derivative) noexcept {
    return std::sqrt((derivative.x.centre * derivative.x.centre) +
                     (derivative.y.centre * derivative.y.centre));
}

bool rangesTouch(const ParameterRange& a, const ParameterRange& b) noexcept {
    return a.lower <= b.upper && b.lower <= a.upper;
}

bool boxesTouch(const ParameterBox& a, const ParameterBox& b) noexcept {
    return rangesTouch(a.first, b.first) && rangesTouch(a.second, b.second);
}

bool rangeContains(const ParameterRange& outer, const ParameterRange& inner) noexcept {
    return outer.lower <= inner.lower && inner.upper <= outer.upper;
}

bool boxContains(const ParameterBox& outer, const ParameterBox& inner) noexcept {
    return rangeContains(outer.first, inner.first) && rangeContains(outer.second, inner.second);
}

// The order of the outcomes and of the zones (curve_pair.hpp, "The order").
bool boxBefore(const ParameterBox& a, const ParameterBox& b) noexcept {
    if (a.first.lower != b.first.lower) {
        return a.first.lower < b.first.lower;
    }
    if (a.second.lower != b.second.lower) {
        return a.second.lower < b.second.lower;
    }
    if (a.first.upper != b.first.upper) {
        return a.first.upper < b.first.upper;
    }
    return a.second.upper < b.second.upper;
}

// The image of a box X = I x J by the Krawczyk operator, and whether
// I - Y J(X) is a contraction.
struct KrawczykImage {
    Interval first;
    Interval second;
    bool contracting = false;
};

// The Krawczyk operator (curve_pair.hpp, "The Krawczyk test"). With m the
// middle of X, Y any real matrix, M = I - Y J(X) the interval matrix with the
// Jacobian J = [C1'(t), -C2'(s)] on X, and g(x) = x - Y F(x):
//     K(X) = m - Y F(m) + M (X - m).
//
// Fact 1 (the image holds g(X)). For x in X, each component g_i is a real
// function, so by the mean value theorem g_i(x) = g_i(m) + grad g_i(xi) (x - m)
// for some xi on the segment [m, x], inside X. grad g_i(xi) = e_i - sum_k
// Y_ik grad F_k(xi) is row i of a matrix of M, since grad F_k(xi) is in the
// row k of J(X) (the boxes of the derivatives hold C1'(xi_t) and C2'(xi_s)).
// So g(x) lies in K(X). (At a break the derivative has two one-sided values;
// the boxes hold both, and the mean value inequality, which is all that is
// used, holds for piecewise smooth functions with derivatives in a convex
// set.)
//
// Fact 2 (one zero). If K(X) lies inside X and every row of |M| sums to less
// than 1 (the norm ||M||_inf < 1), then F has exactly one zero in X:
// - Y is regular: for any matrix B of M, ||I - Y J'|| < 1 for the matrix J'
//   with B = I - Y J', so Y J' is regular, and so is Y;
// - existence: g maps X into K(X), inside X (Fact 1); X is a compact convex
//   set, so g has a fixed point x* (Brouwer), and Y F(x*) = 0 gives F(x*) = 0;
// - uniqueness: for two zeros x and y in X, x - y = g(x) - g(y), and the mean
//   value theorem on each component gives g(x) - g(y) = B (x - y) with the
//   rows of B in those of M, so |x - y|_inf <= ||M|| |x - y|_inf, hence x = y.
// Also every zero of F in X lies in K(X): it is a fixed point of g.
std::optional<KrawczykImage> krawczykImage(const PairCurve& firstCurve,
                                           const PairCurve& secondCurve, const ParameterBox& box) {
    const CurveEnclosure first = firstCurve.enclose(box.first);
    const CurveEnclosure second = secondCurve.enclose(box.second);
    if (!isKnown(first.derivative) || !isKnown(second.derivative)) {
        return std::nullopt;
    }
    const double firstMiddle = middle(box.first);
    const double secondMiddle = middle(box.second);
    const IntervalPoint firstPoint = firstCurve.evaluate(firstMiddle).point;
    const IntervalPoint secondPoint = secondCurve.evaluate(secondMiddle).point;
    if (!isKnown(firstPoint) || !isKnown(secondPoint)) {
        return std::nullopt;
    }
    // F(m).
    const Interval fx = firstPoint.x - secondPoint.x;
    const Interval fy = firstPoint.y - secondPoint.y;
    // J(X) = [[j00, j01], [j10, j11]].
    const Interval j00 = first.derivative.x;
    const Interval j01 = -second.derivative.x;
    const Interval j10 = first.derivative.y;
    const Interval j11 = -second.derivative.y;
    // Y: the inverse of the matrix of the centres, in double (y00 ... y11;
    // r00 ... r11 as exact intervals). Any real matrix would do for Fact 1
    // and Fact 2.
    const double determinant = (j00.centre * j11.centre) - (j01.centre * j10.centre);
    if (!std::isfinite(determinant) || determinant == 0.0) {
        return std::nullopt;
    }
    const double y00 = j11.centre / determinant;
    const double y01 = -j01.centre / determinant;
    const double y10 = -j10.centre / determinant;
    const double y11 = j00.centre / determinant;
    if (!std::isfinite(y00) || !std::isfinite(y01) || !std::isfinite(y10) || !std::isfinite(y11)) {
        return std::nullopt;
    }
    const Interval r00 = intervalOf(y00);
    const Interval r01 = intervalOf(y01);
    const Interval r10 = intervalOf(y10);
    const Interval r11 = intervalOf(y11);
    const Interval one = intervalOf(1.0);
    // M = I - Y J(X).
    const Interval m00 = one - ((r00 * j00) + (r01 * j10));
    const Interval m01 = -((r00 * j01) + (r01 * j11));
    const Interval m10 = -((r10 * j00) + (r11 * j10));
    const Interval m11 = one - ((r10 * j01) + (r11 * j11));
    // X - m: centre 0 and a radius at least the distance from m to each end.
    const Interval firstOffset{
        0.0, std::max(upperBound(intervalOf(box.first.upper) - intervalOf(firstMiddle)),
                      upperBound(intervalOf(firstMiddle) - intervalOf(box.first.lower)))};
    const Interval secondOffset{
        0.0, std::max(upperBound(intervalOf(box.second.upper) - intervalOf(secondMiddle)),
                      upperBound(intervalOf(secondMiddle) - intervalOf(box.second.lower)))};
    KrawczykImage image;
    image.first = intervalOf(firstMiddle) - ((r00 * fx) + (r01 * fy)) + (m00 * firstOffset) +
                  (m01 * secondOffset);
    image.second = intervalOf(secondMiddle) - ((r10 * fx) + (r11 * fy)) + (m10 * firstOffset) +
                   (m11 * secondOffset);
    if (!exact::isKnown(image.first) || !exact::isKnown(image.second)) {
        return std::nullopt;
    }
    image.contracting = isPositive(one - magnitude(m00) - magnitude(m01)) &&
                        isPositive(one - magnitude(m10) - magnitude(m11));
    return image;
}

// Every value of image lies strictly inside range.
bool strictlyInside(const Interval& image, const ParameterRange& range) noexcept {
    return isPositive(image - intervalOf(range.lower)) &&
           isPositive(intervalOf(range.upper) - image);
}

// The doubles that bound image, cut to range: they hold every value of image
// that lies in range.
ParameterRange boundsWithin(const Interval& image, const ParameterRange& range) noexcept {
    return ParameterRange{std::max(range.lower, lowerBound(image)),
                          std::min(range.upper, upperBound(image))};
}

class Search {
public:
    Search(const PairCurve& first, const PairCurve& second, const CurvePairOptions& options)
        : m_first(first), m_second(second), m_options(options) {}

    std::vector<PairOutcome> run();

private:
    // A crossing found: its box and its isolation box.
    struct Crossing {
        ParameterBox box;
        ParameterBox isolation;
    };

    // A near zone (reason none) or an unresolved cell, with the boxes of the
    // points of the two pieces (for the length of a group).
    struct Leaf {
        ParameterBox cell;
        IntervalPoint firstPiece;
        IntervalPoint secondPiece;
        UnresolvedReason reason = UnresolvedReason::none;
        bool removed = false;
    };

    void process(const ParameterBox& cell);
    void processDiagonal(const ParameterBox& cell);
    [[nodiscard]] bool insideIsolation(const ParameterBox& cell) const noexcept;
    [[nodiscard]] bool isNear(const Piece& first, const IntervalPoint& firstDerivative,
                              const Piece& second, const IntervalPoint& secondDerivative) const;
    bool certify(const ParameterBox& cell);
    [[nodiscard]] ParameterBox isolationBox(const ParameterBox& cell) const noexcept;
    void narrow(ParameterBox& box) const;
    bool divideCell(const ParameterBox& cell);
    void divideOrFinish(const ParameterBox& cell, const IntervalPoint& first,
                        const IntervalPoint& second);
    void finish(const ParameterBox& cell, const IntervalPoint& first, const IntervalPoint& second,
                UnresolvedReason reason);
    [[nodiscard]] std::vector<PairOutcome> outcomes() const;

    const PairCurve& m_first;
    const PairCurve& m_second;
    const CurvePairOptions& m_options;
    std::vector<ParameterBox> m_pending;
    std::vector<Crossing> m_crossings;
    std::vector<Leaf> m_leaves;
};

// The pieces of a curve between its breaks.
std::vector<ParameterRange> piecesOf(const PairCurve& curve) {
    std::vector<ParameterRange> pieces;
    double lower = curve.start;
    for (const double value : curve.breaks) {
        pieces.push_back(ParameterRange{lower, value});
        lower = value;
    }
    pieces.push_back(ParameterRange{lower, curve.end});
    return pieces;
}

std::vector<PairOutcome> Search::run() {
    const std::vector<ParameterRange> firstPieces = piecesOf(m_first);
    const std::vector<ParameterRange> secondPieces = piecesOf(m_second);
    // The cells of the pieces, pushed so that the first piece of the first
    // curve with the first of the second comes out first. With sameCurve the
    // pairs with the second piece before the first are below the diagonal.
    for (std::size_t i = firstPieces.size(); i-- > 0;) {
        for (std::size_t j = secondPieces.size(); j-- > 0;) {
            if (m_options.sameCurve && j < i) {
                continue;
            }
            m_pending.push_back(ParameterBox{firstPieces[i], secondPieces[j]});
        }
    }
    while (!m_pending.empty()) {
        const ParameterBox cell = m_pending.back();
        m_pending.pop_back();
        process(cell);
    }
    return outcomes();
}

// The steps of curve_pair.hpp, "The search", for one cell.
void Search::process(const ParameterBox& cell) {
    if (m_options.sameCurve && cell.first.lower > cell.second.upper) {
        // t > s everywhere: the mirror of a cell above the diagonal.
        return;
    }
    // Step 1: the cell lies in the isolation box of a crossing, whose only
    // solution is already reported.
    if (insideIsolation(cell)) {
        return;
    }
    // Step 2 (sameCurve): the cell touches the diagonal.
    if (m_options.sameCurve && cell.first.upper >= cell.second.lower) {
        processDiagonal(cell);
        return;
    }
    const CurveEnclosure first = m_first.enclose(cell.first);
    const CurveEnclosure second = m_second.enclose(cell.second);
    // Step 3: an infinite envelope.
    if (!isKnown(first) || !isKnown(second)) {
        if (isKnown(first.point) && isKnown(second.point) &&
            (isNonzero(first.point.x - second.point.x) ||
             isNonzero(first.point.y - second.point.y))) {
            return;
        }
        finish(cell, first.point, second.point, UnresolvedReason::infiniteEnvelope);
        return;
    }
    // Step 4: the boxes of the points farther apart than the threshold in x
    // or in y, or the fat chords of the pieces: no point of one piece is near
    // the other piece, and no solution.
    const Interval threshold = intervalOf(m_options.threshold);
    if (isPositive(magnitude(first.point.x - second.point.x) - threshold) ||
        isPositive(magnitude(first.point.y - second.point.y) - threshold)) {
        return;
    }
    const auto firstPiece = pieceOf(m_first, cell.first, first);
    const auto secondPiece = pieceOf(m_second, cell.second, second);
    if (firstPiece && secondPiece) {
        if (chordsApart(*firstPiece, *secondPiece, m_options.threshold, 1.0)) {
            return;
        }
        // Step 5: near.
        if (isNear(*firstPiece, first.derivative, *secondPiece, second.derivative)) {
            finish(cell, first.point, second.point, UnresolvedReason::none);
            return;
        }
        // Step 6: the fat chords apart: no common point. With the reaches
        // doubled, so that pieces less than about half the threshold apart
        // pass the near test (which needs the sum of the reaches below the
        // threshold minus their distance) at a coarser level than this one
        // (which needs it below half their distance): along such a stretch
        // the near zones are found rather than discarded.
        if (chordsApart(*firstPiece, *secondPiece, 0.0, kSeparationFactor)) {
            return;
        }
    }
    // Step 7: a crossing.
    if (certify(cell)) {
        return;
    }
    // Step 8.
    divideOrFinish(cell, first.point, second.point);
}

// A cell that touches the diagonal, with sameCurve: I and J meet, so their
// union H is an interval.
//
// Proof of the discard. Let D be the box of C' on H, not containing zero in x
// (say: every x of D has the same sign). For t < s in H,
// C(s) - C(t) = (s - t) c with c the mean of C' on [t, s], in the convex hull
// of D, so c_x has that sign too and C(s) != C(t). So the only common points
// of the cell are on the diagonal, which is not an outcome.
void Search::processDiagonal(const ParameterBox& cell) {
    const ParameterRange hull{std::min(cell.first.lower, cell.second.lower),
                              std::max(cell.first.upper, cell.second.upper)};
    const CurveEnclosure enclosure = m_first.enclose(hull);
    if (!isKnown(enclosure.derivative)) {
        finish(cell, enclosure.point, enclosure.point, UnresolvedReason::infiniteEnvelope);
        return;
    }
    if (isNonzero(enclosure.derivative.x) || isNonzero(enclosure.derivative.y)) {
        return;
    }
    divideOrFinish(cell, enclosure.point, enclosure.point);
}

bool Search::insideIsolation(const ParameterBox& cell) const noexcept {
    return std::any_of(m_crossings.begin(), m_crossings.end(), [&cell](const Crossing& crossing) {
        return boxContains(crossing.isolation, cell);
    });
}

// The near test (curve_pair.hpp, "The near test"), first on the two pieces of
// the cell, then, where that fails, on grown intervals. The grown intervals
// are a heuristic choice: with any interval of the search domain the test is
// true only when the curves are near (liesNear()). Each one grows on each side
// by its width times 1 plus the ratio of the rough lengths (roughSpeed() times
// the width) of the other piece and of its own, so that it covers the other
// piece when the two run along each other shifted or at different speeds;
// with sameCurve, the grown intervals stop halfway between the two intervals
// of the cell, so they never meet on the diagonal.
bool Search::isNear(const Piece& first, const IntervalPoint& firstDerivative, const Piece& second,
                    const IntervalPoint& secondDerivative) const {
    const double threshold = m_options.threshold;
    if (!isPositive(intervalOf(threshold) - first.reach) ||
        !isPositive(intervalOf(threshold) - second.reach)) {
        return false;
    }
    const double firstLength =
        roughSpeed(firstDerivative) * (first.range.upper - first.range.lower);
    const double secondLength =
        roughSpeed(secondDerivative) * (second.range.upper - second.range.lower);
    // The interval of a piece of length extendedLength, grown to cover a piece
    // of length coveredLength.
    const auto grown = [](const PairCurve& curve, const ParameterRange& range,
                          double extendedLength, double coveredLength) {
        double factor = 1.0;
        if (extendedLength > 0.0) {
            factor += coveredLength / extendedLength;
        }
        const double growth = (range.upper - range.lower) * factor;
        if (!(growth < kInfinity)) {
            return ParameterRange{curve.start, curve.end};
        }
        return ParameterRange{std::max(curve.start, range.lower - growth),
                              std::min(curve.end, range.upper + growth)};
    };
    // Whether every point of own lies near the other piece, or near the other
    // curve on the grown interval of the other piece (otherIsFirst: the
    // other piece is on the first curve).
    const auto near = [&](const Piece& own, const Piece& other, bool otherIsFirst, double ownLength,
                          double otherLength) {
        if (liesNear(own, other, threshold)) {
            return true;
        }
        const PairCurve& otherCurve = otherIsFirst ? m_first : m_second;
        ParameterRange range = grown(otherCurve, other.range, otherLength, ownLength);
        if (m_options.sameCurve) {
            // The first interval lies below the second (the cell is off the
            // diagonal): each grown one stops halfway between them.
            const double halfway = middle(ParameterRange{first.range.upper, second.range.lower});
            if (otherIsFirst) {
                range.upper = std::min(range.upper, std::max(halfway, other.range.upper));
            } else {
                range.lower = std::max(range.lower, std::min(halfway, other.range.lower));
            }
        }
        const auto wider = pieceOf(otherCurve, range, otherCurve.enclose(range));
        return wider && liesNear(own, *wider, threshold);
    };
    return near(first, second, false, firstLength, secondLength) &&
           near(second, first, true, secondLength, firstLength);
}

// The isolation box: the cell grown by kIsolationGrowth of its width on each
// side, within the limits of the curves. With sameCurve it stays above the
// diagonal: where the grown intervals would meet, the cell (above the
// diagonal) keeps its own sides.
ParameterBox Search::isolationBox(const ParameterBox& cell) const noexcept {
    const auto grown = [](const PairCurve& curve, const ParameterRange& range) {
        const double growth = (range.upper - range.lower) * kIsolationGrowth;
        return ParameterRange{std::max(curve.lowerLimit, range.lower - growth),
                              std::min(curve.upperLimit, range.upper + growth)};
    };
    ParameterBox box{grown(m_first, cell.first), grown(m_second, cell.second)};
    if (m_options.sameCurve && box.first.upper >= box.second.lower) {
        box.first.upper = cell.first.upper;
        box.second.lower = cell.second.lower;
    }
    return box;
}

// Narrows the box of a crossing with more Krawczyk steps. The box holds the
// solution, so its image does (Fact 2 of krawczykImage(), last line, which
// needs neither the inclusion nor the contraction), and so does the part of
// the image in the box.
void Search::narrow(ParameterBox& box) const {
    for (int step = 0; step < kNarrowingSteps; ++step) {
        const auto image = krawczykImage(m_first, m_second, box);
        if (!image) {
            return;
        }
        const ParameterBox narrowed{boundsWithin(image->first, box.first),
                                    boundsWithin(image->second, box.second)};
        if (!(narrowed.first.lower <= narrowed.first.upper) ||
            !(narrowed.second.lower <= narrowed.second.upper)) {
            return;
        }
        box = narrowed;
    }
}

// Step 7. True when the cell is done: a new crossing (its only solution is in
// the isolation box, which holds the cell), the crossing of another cell (the
// same only solution), or a solution beyond the search domains (then the cell,
// inside them, holds none).
//
// Why the boxes do not overlap. A crossing whose box touches the box of
// another crossing is kept only when one box lies in the isolation box of
// the other (then the two solutions are the same, by uniqueness), never as a
// second one. A crossing whose box touches a near zone or an unresolved cell
// already found takes its place when the cell lies in its isolation box (the
// cell holds no other solution), and is otherwise given up: the cell goes on
// to be divided, and the solution ends in outcomes found later.
bool Search::certify(const ParameterBox& cell) {
    const ParameterBox isolation = isolationBox(cell);
    const auto image = krawczykImage(m_first, m_second, isolation);
    if (!image || !image->contracting || !strictlyInside(image->first, isolation.first) ||
        !strictlyInside(image->second, isolation.second)) {
        return false;
    }
    ParameterBox box{boundsWithin(image->first, isolation.first),
                     boundsWithin(image->second, isolation.second)};
    narrow(box);
    if (box.first.lower > m_first.end || box.first.upper < m_first.start ||
        box.second.lower > m_second.end || box.second.upper < m_second.start) {
        return true;
    }
    bool ambiguous = false;
    for (const Crossing& crossing : m_crossings) {
        if (!boxesTouch(box, crossing.box)) {
            continue;
        }
        if (boxContains(crossing.isolation, box) || boxContains(isolation, crossing.box)) {
            return true;
        }
        ambiguous = true;
    }
    if (ambiguous) {
        return false;
    }
    std::vector<std::size_t> replaced;
    for (std::size_t i = 0; i < m_leaves.size(); ++i) {
        const Leaf& leaf = m_leaves[i];
        if (leaf.removed || !boxesTouch(leaf.cell, box)) {
            continue;
        }
        if (!boxContains(isolation, leaf.cell)) {
            return false;
        }
        replaced.push_back(i);
    }
    for (const std::size_t i : replaced) {
        m_leaves[i].removed = true;
    }
    m_crossings.push_back(Crossing{box, isolation});
    return true;
}

// Divides the cell at the middle of its longer interval of parameters (the
// first one when they are equal), or of the other one when the longer one
// cannot be divided. Pushes the two halves, the lower one to come out first.
// False when neither interval can be divided.
bool Search::divideCell(const ParameterBox& cell) {
    const bool firstLonger =
        (cell.first.upper - cell.first.lower) >= (cell.second.upper - cell.second.lower);
    for (const bool alongFirst : {firstLonger, !firstLonger}) {
        const ParameterRange& range = alongFirst ? cell.first : cell.second;
        const auto point = divisionPoint(range);
        if (!point) {
            continue;
        }
        ParameterBox lower = cell;
        ParameterBox upper = cell;
        (alongFirst ? lower.first : lower.second).upper = *point;
        (alongFirst ? upper.first : upper.second).lower = *point;
        m_pending.push_back(upper);
        m_pending.push_back(lower);
        return true;
    }
    return false;
}

void Search::divideOrFinish(const ParameterBox& cell, const IntervalPoint& first,
                            const IntervalPoint& second) {
    if (!divideCell(cell)) {
        finish(cell, first, second, UnresolvedReason::indivisibleParameters);
    }
}

// Keeps a near zone or an unresolved cell, unless it touches the box of a
// crossing: then it is divided again (it does not lie in the isolation box,
// step 1). Its halves end inside the isolation box, or away from the box of
// the crossing, or as cells that cannot be divided; those touch the box of the
// crossing only at points that are not its solution.
//
// Proof of the last claim. The cell cannot be divided, so on each curve its
// interval [a, b] has no double strictly between a and b; it touches the
// interval [l, u] of the box of the crossing, within the interval [L, U] of
// the isolation box, where the image of the Krawczyk operator, which holds the
// solution x, lies strictly inside (L, U). The cell does not lie in the
// isolation box (step 1), so on one curve [a, b] is not within [L, U]: say
// a < L (b > U is the mirror). [a, b] meets [l, u], so b >= l >= L > a; L is a
// double and none lies strictly between a and b, so b = L, and x > L = b on
// that curve: the cell does not hold the solution.
void Search::finish(const ParameterBox& cell, const IntervalPoint& first,
                    const IntervalPoint& second, UnresolvedReason reason) {
    for (const Crossing& crossing : m_crossings) {
        if (boxesTouch(cell, crossing.box) && divideCell(cell)) {
            return;
        }
    }
    m_leaves.push_back(Leaf{cell, first, second, reason, false});
}

// The diagonal of the box that holds a set of boxes of pieces: a rough length
// of a group of near zones, for the heuristic choice between a near stretch
// and near zones.
double spanOf(const std::vector<IntervalPoint>& pieces) {
    double lowX = kInfinity;
    double highX = -kInfinity;
    double lowY = kInfinity;
    double highY = -kInfinity;
    for (const IntervalPoint& piece : pieces) {
        lowX = std::min(lowX, piece.x.centre - piece.x.radius);
        highX = std::max(highX, piece.x.centre + piece.x.radius);
        lowY = std::min(lowY, piece.y.centre - piece.y.radius);
        highY = std::max(highY, piece.y.centre + piece.y.radius);
    }
    const double dx = highX - lowX;
    const double dy = highY - lowY;
    return std::sqrt((dx * dx) + (dy * dy));
}

// The union-find of the groups of near zones.
std::size_t rootOf(std::vector<std::size_t>& parent, std::size_t i) {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    return i;
}

std::vector<PairOutcome> Search::outcomes() const {
    std::vector<PairOutcome> result;
    for (const Crossing& crossing : m_crossings) {
        PairOutcome outcome;
        outcome.kind = PairOutcomeKind::crossing;
        outcome.box = crossing.box;
        outcome.isolation = crossing.isolation;
        outcome.last = crossing.box;
        result.push_back(outcome);
    }
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < m_leaves.size(); ++i) {
        const Leaf& leaf = m_leaves[i];
        if (leaf.removed) {
            continue;
        }
        if (leaf.reason == UnresolvedReason::none) {
            near.push_back(i);
            continue;
        }
        PairOutcome outcome;
        outcome.kind = PairOutcomeKind::unresolved;
        outcome.box = leaf.cell;
        outcome.isolation = leaf.cell;
        outcome.last = leaf.cell;
        outcome.reason = leaf.reason;
        result.push_back(outcome);
    }
    // The groups: the near zones sorted, then joined when they touch. After
    // the sort, the zones whose first interval meets that of zone k are the
    // next ones with first.lower <= first.upper of zone k.
    std::sort(near.begin(), near.end(), [this](std::size_t a, std::size_t b) {
        return boxBefore(m_leaves[a].cell, m_leaves[b].cell);
    });
    std::vector<std::size_t> parent(near.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    for (std::size_t k = 0; k < near.size(); ++k) {
        const ParameterBox& zone = m_leaves[near[k]].cell;
        for (std::size_t l = k + 1; l < near.size(); ++l) {
            const ParameterBox& other = m_leaves[near[l]].cell;
            if (other.first.lower > zone.first.upper) {
                break;
            }
            if (rangesTouch(zone.second, other.second)) {
                parent[rootOf(parent, l)] = rootOf(parent, k);
            }
        }
    }
    // The members of each group, in the order of the zones; the group is
    // named by the position of its first zone.
    std::vector<std::vector<std::size_t>> members(near.size());
    for (std::size_t k = 0; k < near.size(); ++k) {
        members[rootOf(parent, k)].push_back(k);
    }
    for (std::size_t root = 0; root < near.size(); ++root) {
        const std::vector<std::size_t>& group = members[root];
        if (group.empty()) {
            continue;
        }
        std::vector<IntervalPoint> firstPieces;
        std::vector<IntervalPoint> secondPieces;
        for (const std::size_t k : group) {
            firstPieces.push_back(m_leaves[near[k]].firstPiece);
            secondPieces.push_back(m_leaves[near[k]].secondPiece);
        }
        const bool stretch = spanOf(firstPieces) > m_options.minimumStretch &&
                             spanOf(secondPieces) > m_options.minimumStretch;
        if (stretch) {
            PairOutcome outcome;
            outcome.kind = PairOutcomeKind::nearStretch;
            // The first zone is read from the leaves, not from outcome.zones:
            // the group is not empty (skipped above), but after inlining GCC 14
            // cannot prove that zones is, and warns of a null dereference.
            const ParameterBox& firstZone = m_leaves[near[group.front()]].cell;
            outcome.box = firstZone;
            outcome.isolation = firstZone;
            outcome.last = firstZone;
            outcome.zones.reserve(group.size());
            for (const std::size_t k : group) {
                const ParameterBox& zone = m_leaves[near[k]].cell;
                outcome.zones.push_back(zone);
                const ParameterBox& last = outcome.last;
                if (zone.first.upper > last.first.upper ||
                    (zone.first.upper == last.first.upper &&
                     zone.second.upper > last.second.upper)) {
                    outcome.last = zone;
                }
            }
            outcome.group = root;
            result.push_back(std::move(outcome));
            continue;
        }
        for (const std::size_t k : group) {
            PairOutcome outcome;
            outcome.kind = PairOutcomeKind::nearZone;
            outcome.box = m_leaves[near[k]].cell;
            outcome.isolation = outcome.box;
            outcome.last = outcome.box;
            outcome.group = root;
            result.push_back(outcome);
        }
    }
    std::sort(result.begin(), result.end(),
              [](const PairOutcome& a, const PairOutcome& b) { return boxBefore(a.box, b.box); });
    // The groups numbered in the order of the outcomes.
    constexpr std::size_t kUnnumbered = std::numeric_limits<std::size_t>::max();
    std::vector<std::size_t> number(near.size(), kUnnumbered);
    std::size_t next = 0;
    for (PairOutcome& outcome : result) {
        if (outcome.kind != PairOutcomeKind::nearZone &&
            outcome.kind != PairOutcomeKind::nearStretch) {
            continue;
        }
        if (number[outcome.group] == kUnnumbered) {
            number[outcome.group] = next++;
        }
        outcome.group = number[outcome.group];
    }
    return result;
}

#ifndef NDEBUG
bool isValidCurve(const PairCurve& curve) {
    if (!std::isfinite(curve.start) || !std::isfinite(curve.end) || !(curve.start < curve.end) ||
        !std::isfinite(curve.lowerLimit) || !std::isfinite(curve.upperLimit) ||
        !(curve.lowerLimit <= curve.start) || !(curve.end <= curve.upperLimit) || !curve.enclose ||
        !curve.evaluate) {
        return false;
    }
    double previous = curve.start;
    for (const double value : curve.breaks) {
        if (!(previous < value)) {
            return false;
        }
        previous = value;
    }
    return previous < curve.end;
}
#endif

}  // namespace

std::vector<PairOutcome> solveCurvePair(const PairCurve& first, const PairCurve& second,
                                        const CurvePairOptions& options) {
    assert(isValidCurve(first) && isValidCurve(second));
    assert(std::isfinite(options.threshold) && options.threshold > 0.0);
    assert(options.minimumStretch >= 0.0);
    assert(!options.sameCurve ||
           (first.start == second.start && first.end == second.end &&
            first.breaks == second.breaks && first.lowerLimit == second.lowerLimit &&
            first.upperLimit == second.upperLimit));
    return Search(first, second, options).run();
}

}  // namespace solid_space::geom2d::detail

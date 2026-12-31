// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The parity along a straight host and at a sample (line_parity.hpp).
//
// Which sides a question looks at. A side is skipped only when the box that
// contains it answers for it: along a host, when the four corners of the box
// lie strictly on one side of its line (robust::orient2d() is exact), so that
// all its nodes have one sign and it has no zero; around a sample, when the box
// lies above, below or on the left of it, where the half-line does not go.
//
// The crossings of a circle or an ellipse. Let the line enter the disc at X0
// and leave it at X1. Counterclockwise, the curve passes from the left of the
// line to its right at X0 and back at X1 (on the unit circle and the x axis,
// X0 = (-1, 0) and X1 = (1, 0); an affine map with a positive determinant keeps
// this). So at an end of the stretch that is X0 or X1 the sign of the height
// next to it is known, and a stretch that touches the line lies on the side of
// its centre.
//
// The rounding of a crossing with a spline (LineCut::rounded). The exact point
// is C(s*), with |s - s*| at most kLocated M over the speed of the arc, so within
// 2^-49 M of C(s). In doubles s moves by at most 2^-54, and C(s) by 2^-51 M on
// an arc that is not faster than kSlow M; the point is evaluated within
// kEvaluated M, or exactly and then rounded. In all 1.25 * 2^-48 M, with M the
// magnitude of the spline. The foot on the line is exact, and no farther from
// the crossing, which lies on the line.
//
// Crossings that may be the same (LineWalk::settle()). Two curves with a common
// stretch, but written in two ways, cross the line at one point, for which two
// places are computed: at most the sum of their errors apart. A crossing that
// close to a cut with a smaller error, or to one already settled, takes its
// place. It moves by at most twice its own error and the room for comparing
// the two in doubles, so it stays within (3 * 1.25 + 0.125) * 2^-48 M of the
// exact one, less than 4 * 2^-48 M. So the common stretch is shifted together,
// and its traversals cancel or add up as if it were written once. Two crossings
// of different curves may be joined as well: that too is a shift of the splines
// far below delta = 2^-44 N.
//
// The crossing of a gap. Between P1 = p / v and P2 = (q + r sqrt(d)) / w, with
// heights H1 / v and (a + b sqrt(d)) / w of opposite signs, the point of height
// zero is (P1 h2 - P2 h1) / (h2 - h1), that is
//     ((p a - q H1) + (p b - r H1) sqrt(d)) / ((v a - w H1) + v b sqrt(d)),
// and the root leaves the denominator by its conjugate.
//
// The arcs beside a sample. Between two turns (loop_sides.hpp) the height of an
// arc run counterclockwise is monotone: it goes up on the right of the diameter
// through the lowest and the highest point of its carrier, and down on the
// left. At the height of the sample the carrier has a point on each side of
// the diameter. A sample inside the carrier has the right one on its right and
// the left one on its left; one outside has both on its right when it lies on
// the left of the diameter, and neither otherwise. A sample on the carrier but
// not on the arc is one of the two points, and the arc passes through the
// other, if through any.

#include "line_parity.hpp"

#include "exact/interval.hpp"
#include "exact/quadratic.hpp"
#include "positions.hpp"
#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;
using HeldSpline = std::shared_ptr<const SplineMeaning>;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// A stretch of a spline closer than kBandFraction * delta to the host is one run,
// and one farther than that by kBandMargin of it is not.
constexpr double kBandFraction = 0.25;
constexpr double kBandMargin = 0x1p-6;
// The error of a crossing (see the top of this file), in parts of M: where it is
// located on the spline, where the point is evaluated, and the whole.
constexpr double kLocated = 0x1p-49;
constexpr double kEvaluated = 0x1.4p-49;
constexpr double kCrossingError = 0x1.4p-48;
// The largest speed of an arc, in parts of M, for a parameter to be rounded.
constexpr double kSlow = 8.0;
// Two crossings that may be the same are compared with this room, in parts of M,
// for the roundings of their places.
constexpr double kPlaceRoom = 0x1p-51;
// The steps to guess a crossing in doubles before its signs are checked.
constexpr int kGuessSteps = 24;
// The most halvings to locate it: far beyond what the weights of a spline ask.
constexpr int kMaxHalvings = 200;
// Around a sample, a stretch of a spline smaller than kNearFraction * delta is
// not divided further.
constexpr double kNearFraction = 0.125;
// The same for data near zero, where delta is no longer a normal double.
constexpr double kLeastStretch = 0x1p-1000;
// A sample on a spline counts with the points within kGrowth * delta of it.
constexpr double kGrowth = 0.25;
// The first precision of the point chosen between two bounds.
constexpr std::int64_t kFirstBits = 60;

const Dyadic kOne{1.0};

Dyadic dot(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.x) + (a.y * b.y);
}

Dyadic cross(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.y) - (a.y * b.x);
}

ExactVector scaled(const ExactVector& a, const Dyadic& factor) {
    return {a.x * factor, a.y * factor};
}

ExactVector plus(const ExactVector& a, const ExactVector& b) {
    return {a.x + b.x, a.y + b.y};
}

ExactVector minus(const ExactVector& a, const ExactVector& b) {
    return {a.x - b.x, a.y - b.y};
}

ExactVector alongOf(const LineMeaning& line) {
    return minus(exactVector(line.end), exactVector(line.start));
}

bool opposite(Sign a, Sign b) {
    return a != Sign::zero && b != Sign::zero && a != b;
}

bool splittable(double lower, double upper) {
    const double middle = lower + (0.5 * (upper - lower));
    return lower < middle && middle < upper;
}

// --- The line -------------------------------------------------------------------

// True when the box lies strictly on one side of the line.
bool apart(const LineMeaning& line, const Box& box) {
    const Sign sign = robust::orient2d(line.start, line.end, {box.minX, box.minY});
    return sign != Sign::zero &&
           robust::orient2d(line.start, line.end, {box.maxX, box.minY}) == sign &&
           robust::orient2d(line.start, line.end, {box.maxX, box.maxY}) == sign &&
           robust::orient2d(line.start, line.end, {box.minX, box.maxY}) == sign;
}

// The crossing of a gap (see the top of this file): `near` has no radical.
ExactPoint crossingOf(const LineMeaning& line, const ExactPoint& near, const ExactPoint& far) {
    const auto along = alongOf(line);
    const auto start = exactVector(line.start);
    const auto nearHeight = cross(along, minus(near.rational, scaled(start, near.weight)));
    const auto a = cross(along, minus(far.rational, scaled(start, far.weight)));
    const auto b = cross(along, far.radical);
    ExactPoint point;
    point.rational = minus(scaled(near.rational, a), scaled(far.rational, nearHeight));
    point.radical = minus(scaled(near.rational, b), scaled(far.radical, nearHeight));
    point.radicand = far.radicand;
    point.weight = (near.weight * a) - (far.weight * nearHeight);
    const auto root = near.weight * b;
    if (!root.isZero() && !far.radicand.isZero()) {
        const auto norm = (point.weight * point.weight) - (root * root * far.radicand);
        if (norm.isZero()) {
            // sqrt(d) = weight / root exactly: (r + q sqrt(d)) / (2 weight).
            point.rational =
                plus(scaled(point.rational, root), scaled(point.radical, point.weight));
            point.radical = {};
            point.weight = (point.weight * root).timesPowerOfTwo(1);
        } else {
            const auto rational = minus(scaled(point.rational, point.weight),
                                        scaled(point.radical, root * far.radicand));
            point.radical =
                minus(scaled(point.radical, point.weight), scaled(point.rational, root));
            point.rational = rational;
            point.weight = norm;
        }
    }
    if (point.radical.x.isZero() && point.radical.y.isZero()) {
        point.radicand = {};
    }
    if (point.weight.sign() == Sign::negative) {
        point.rational = scaled(point.rational, -kOne);
        point.radical = scaled(point.radical, -kOne);
        point.weight = -point.weight;
    }
    return point;
}

// --- The arcs of a spline over the line -------------------------------------------

Point2 centreOf(const Box& box) {
    return {(0.5 * box.minX) + (0.5 * box.maxX), (0.5 * box.minY) + (0.5 * box.maxY)};
}

// a (1 - s) + b s, for the kinds of coefficients below.
double blend(double a, double b, double s) {
    return ((1.0 - s) * a) + (s * b);
}

Interval blend(const Interval& a, const Interval& b, const Interval& s) {
    return ((exact::intervalOf(1.0) - s) * a) + (s * b);
}

Dyadic blend(const Dyadic& a, const Dyadic& b, const Dyadic& s) {
    return a + ((b - a) * s);
}

ExactControl blend(const ExactControl& a, const ExactControl& b, const Dyadic& s) {
    return {blend(a.x, b.x, s), blend(a.y, b.y, s), blend(a.w, b.w, s)};
}

Dyadic middleOf(const Dyadic& a, const Dyadic& b) {
    return (a + b).timesPowerOfTwo(-1);
}

ExactControl middleOf(const ExactControl& a, const ExactControl& b) {
    return {middleOf(a.x, b.x), middleOf(a.y, b.y), middleOf(a.w, b.w)};
}

// De Casteljau's algorithm: the value at s of the polynomial with these
// Bernstein coefficients on [0, 1].
template <typename Value, typename Parameter>
Value valueAt(std::vector<Value> values, const Parameter& s) {
    for (std::size_t count = values.size() - 1; count > 0; --count) {
        for (std::size_t k = 0; k < count; ++k) {
            values[k] = blend(values[k], values[k + 1], s);
        }
    }
    return values.front();
}

// The same polynomial on the two halves of [0, 1]: exact, with sums and shifts.
template <typename Value>
std::array<std::vector<Value>, 2> halved(std::vector<Value> values) {
    std::vector<Value> lower;
    lower.reserve(values.size());
    lower.push_back(values.front());
    for (std::size_t count = values.size() - 1; count > 0; --count) {
        for (std::size_t k = 0; k < count; ++k) {
            values[k] = middleOf(values[k], values[k + 1]);
        }
        lower.push_back(values.front());
    }
    return {std::move(lower), std::move(values)};
}

ExactPoint pointOf(const ExactControl& control) {
    ExactPoint point;
    point.rational = {control.x, control.y};
    point.weight = control.w;
    return point;
}

ExactPoint pointAt(const SplineArc& arc, const Dyadic& s) {
    if (s.isZero()) {
        return pointOf(arc.controls.front());
    }
    if (compare(s, kOne) == Sign::zero) {
        return pointOf(arc.controls.back());
    }
    return pointOf(valueAt(arc.controls, s));
}

// A node of a path; the point is only needed, and set, at height zero.
struct Node {
    ExactPoint point;
    Sign sign = Sign::zero;
};

// A point where a spline crosses the line, on the line, within `error` of the
// exact crossing.
struct Crossing {
    ExactPoint point;
    double error = 0.0;
};

// A stretch of a spline that holds zeros of the height, between two nodes: a
// run within the band, a stretch along the line or one where the height is
// monotone.
struct Stretch {
    Node from;
    Node to;
    // The place of the two nodes along the side: the number of the arc plus the
    // parameter along it.
    Dyadic begin;
    Dyadic end;
    bool band = false;
    // A crossing for each piece with opposite signs at its ends, and each node
    // of height zero between two pieces of a run.
    std::vector<Crossing> crossings;
};

// The height over a line along the arcs of one spline, given in the order of
// its side. On an arc h W is the polynomial with the Bernstein coefficients
// U x (A - S W), for its homogeneous control points (A, W), with U the exact
// vector of the line; h is |U| times the distance.
class SplineHeight {
public:
    SplineHeight(const LineMeaning& line, double magnitude)
        : m_start(exactVector(line.start)),
          m_along(alongOf(line)),
          m_length(dot(m_along, m_along)),
          m_x(exact::intervalOf(m_along.x)),
          m_y(exact::intervalOf(m_along.y)),
          m_magnitude(magnitude) {
        // |U| is at least its largest coordinate.
        const auto x = m_along.x.abs();
        const auto y = m_along.y.abs();
        m_inner = Dyadic(kBandFraction * kRelativeSplineBand) * Dyadic(magnitude) *
                  (compare(x, y) == Sign::negative ? y : x);
        m_outer = m_inner * Dyadic(1.0 + kBandMargin);
        m_band = std::nextafter(m_inner.toDouble(), kInfinity);
    }

    // Adds the stretches of the arc of the given number.
    void add(const SplineArc& arc, std::size_t index) {
        auto found = stretchesOf(arc);
        const auto number = Dyadic::fromInteger(static_cast<std::int64_t>(index));
        if (arc.backward) {
            std::ranges::reverse(found);
        }
        for (auto& stretch : found) {
            if (arc.backward) {
                std::swap(stretch.from, stretch.to);
                std::swap(stretch.begin, stretch.end);
                stretch.begin = kOne - stretch.begin;
                stretch.end = kOne - stretch.end;
            }
            stretch.begin += number;
            stretch.end += number;
            join(std::move(stretch));
        }
    }

    // In the order of the side; two runs within the band that touch are one.
    [[nodiscard]] const std::vector<Stretch>& stretches() const { return m_stretches; }

private:
    // The stretch [start, start + 2^-depth] of an arc, with the coefficients of
    // h W and of W on it.
    struct Piece {
        Dyadic start;
        std::int64_t depth = 0;
        std::vector<Dyadic> heights;
        std::vector<Dyadic> weights;

        [[nodiscard]] Dyadic end() const { return start + kOne.timesPowerOfTwo(-depth); }
    };

    void join(Stretch next) {
        if (m_stretches.empty() || !m_stretches.back().band || !next.band ||
            compare(m_stretches.back().end, next.begin) != Sign::zero) {
            m_stretches.push_back(std::move(next));
            return;
        }
        auto& run = m_stretches.back();
        if (run.to.sign == Sign::zero) {
            run.crossings.push_back({run.to.point, 0.0});
        }
        std::ranges::move(next.crossings, std::back_inserter(run.crossings));
        run.to = std::move(next.to);
        run.end = std::move(next.end);
    }

    [[nodiscard]] std::vector<Stretch> stretchesOf(const SplineArc& arc) const {
        const auto quick = intervalsOf(arc);
        const int first = beyond(quick.front());
        const int last = beyond(quick.back());
        if (first != 0 &&
            std::ranges::all_of(quick, [&](const Interval& c) { return beyond(c) == first; })) {
            return {};
        }
        if (first * last < 0 && isMonotone(quick)) {
            Stretch crossed;
            crossed.from.sign = first > 0 ? Sign::positive : Sign::negative;
            crossed.to.sign = last > 0 ? Sign::positive : Sign::negative;
            crossed.end = kOne;
            crossed.crossings.push_back(crossingAt(arc, zeroOf(arc, quick)));
            return {std::move(crossed)};
        }
        Piece whole;
        whole.heights = heightsOf(arc);
        if (std::ranges::all_of(whole.heights, [](const Dyadic& c) { return c.isZero(); })) {
            // Along the line: a leg between two nodes of height zero.
            Stretch along;
            along.from.point = pointAt(arc, {});
            along.to.point = pointAt(arc, kOne);
            along.end = kOne;
            return {std::move(along)};
        }
        for (const auto& control : arc.controls) {
            whole.weights.push_back(control.w);
        }
        return divided(arc, std::move(whole));
    }

    // The stretches of an arc that the intervals do not settle. A piece ends
    // the division
    // - when it lies within m_outer of the line: it belongs to a run;
    // - when it is clear on one side: all its coefficients have one sign and an
    //   end is not within m_inner. It has no zero, and it ends a run;
    // - when only its first or its last coefficient is zero, and it would be
    //   clear without it: that end alone;
    // - when the height is monotone between two ends not within m_inner with
    //   opposite signs: one crossing.
    // As a piece shrinks its coefficients tend to one value of h W, and since
    // m_inner < m_outer it comes to one of the first two cases: the division
    // ends. A piece in a run is settled at once, however long it is. All is
    // exact, so the runs depend on the points of the arc alone, but where the
    // height has an extreme between the two bounds.
    [[nodiscard]] std::vector<Stretch> divided(const SplineArc& arc, Piece whole) const {
        std::vector<Stretch> found;
        std::vector<Piece> pending;
        pending.push_back(std::move(whole));
        while (!pending.empty()) {
            const Piece piece = std::move(pending.back());
            pending.pop_back();
            if (isWithin(piece)) {
                found.push_back(stretchOf(arc, piece));
                found.back().band = true;
                continue;
            }
            const auto& c = piece.heights;
            const Sign first = c.front().sign();
            const Sign last = c.back().sign();
            const bool farFirst = isFar(c.front(), piece.weights.front());
            const bool farLast = isFar(c.back(), piece.weights.back());
            if (farFirst || farLast) {
                const Sign side = farFirst ? first : last;
                const bool clear = std::all_of(c.begin() + 1, c.end() - 1, [side](const Dyadic& v) {
                    return v.sign() == side;
                });
                if (clear && first == side && last == side) {
                    continue;
                }
                if (clear && (first == Sign::zero || last == Sign::zero)) {
                    const bool atFirst = first == Sign::zero;
                    found.push_back(nodeOf(arc, atFirst ? piece.start : piece.end()));
                    (atFirst ? found.back().to : found.back().from).sign = side;
                    continue;
                }
                if (farFirst && farLast && opposite(first, last) && isMonotone(c)) {
                    found.push_back(stretchOf(arc, piece));
                    continue;
                }
            }
            auto heights = halved(c);
            auto weights =
                arc.rational ? halved(piece.weights) : std::array{piece.weights, piece.weights};
            const auto depth = piece.depth + 1;
            pending.push_back({piece.start + kOne.timesPowerOfTwo(-depth), depth,
                               std::move(heights[1]), std::move(weights[1])});
            pending.push_back({piece.start, depth, std::move(heights[0]), std::move(weights[0])});
        }
        return found;
    }

    // A point at height zero, as a run. The caller sets the sign of the height
    // on the side where the arc leaves it.
    [[nodiscard]] static Stretch nodeOf(const SplineArc& arc, const Dyadic& s) {
        Stretch node;
        node.from.point = pointAt(arc, s);
        node.to = node.from;
        node.begin = s;
        node.end = s;
        node.band = true;
        return node;
    }

    // A piece between its two nodes, with its crossing if it has one.
    [[nodiscard]] Stretch stretchOf(const SplineArc& arc, const Piece& piece) const {
        Stretch stretch;
        stretch.begin = piece.start;
        stretch.end = piece.end();
        stretch.from.sign = piece.heights.front().sign();
        stretch.to.sign = piece.heights.back().sign();
        if (stretch.from.sign == Sign::zero) {
            stretch.from.point = pointAt(arc, stretch.begin);
        }
        if (stretch.to.sign == Sign::zero) {
            stretch.to.point = pointAt(arc, stretch.end);
        }
        if (opposite(stretch.from.sign, stretch.to.sign)) {
            const auto depth = static_cast<int>(std::min<std::int64_t>(piece.depth, kMaxHalvings));
            const auto s = zeroIn(piece.heights, std::ldexp(reachOn(arc), depth));
            stretch.crossings.push_back(
                crossingAt(arc, piece.start + s.timesPowerOfTwo(-piece.depth)));
        }
        return stretch;
    }

    [[nodiscard]] bool isWithin(const Piece& piece) const {
        for (std::size_t i = 0; i < piece.heights.size(); ++i) {
            if (compare(piece.heights[i].abs(), m_outer * piece.weights[i]) != Sign::negative) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] bool isFar(const Dyadic& height, const Dyadic& weight) const {
        return compare(height.abs(), m_inner * weight) != Sign::negative;
    }

    // 1 or -1 when a coefficient is certainly beyond m_inner, for a weight of at
    // most one, on that side; 0 otherwise.
    [[nodiscard]] int beyond(const Interval& c) const {
        if (!exact::isKnown(c) ||
            !(std::nextafter(std::fabs(c.centre) - c.radius, -kInfinity) > m_band)) {
            return 0;
        }
        return c.centre > 0.0 ? 1 : -1;
    }

    [[nodiscard]] static bool isMonotone(const std::vector<Interval>& c) {
        const auto way = c.back().centre > c.front().centre ? Sign::positive : Sign::negative;
        for (std::size_t i = 1; i < c.size(); ++i) {
            if (exact::certainSign(c[i] - c[i - 1]) != way) {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] static bool isMonotone(const std::vector<Dyadic>& c) {
        const auto way = compare(c.back(), c.front());
        for (std::size_t i = 1; i < c.size(); ++i) {
            if (opposite(compare(c[i], c[i - 1]), way)) {
                return false;
            }
        }
        return true;
    }

    // The coefficients of h W, for weights of at most one. With q the centre of
    // the box of the arc,
    //     h W = U.x (Y - q.y W) - U.y (X - q.x W) + h(q) W,
    // where the subtractions keep the errors to the size of the arc and h(q) is
    // exact but for one rounding.
    [[nodiscard]] std::vector<Interval> intervalsOf(const SplineArc& arc) const {
        const Point2 centre = centreOf(arc.box);
        const auto base = exact::intervalOf(cross(m_along, minus(exactVector(centre), m_start)));
        const auto centreX = exact::intervalOf(centre.x);
        const auto centreY = exact::intervalOf(centre.y);
        std::vector<Interval> heights;
        heights.reserve(arc.coefficients.size());
        for (const auto& c : arc.coefficients) {
            const auto x = c.x - (centreX * c.w);
            const auto y = c.y - (centreY * c.w);
            heights.push_back(((m_x * y) - (m_y * x)) + (base * c.w));
        }
        return heights;
    }

    // The same, exact and for the weights of the control points.
    [[nodiscard]] std::vector<Dyadic> heightsOf(const SplineArc& arc) const {
        std::vector<Dyadic> heights;
        heights.reserve(arc.controls.size());
        for (const auto& control : arc.controls) {
            heights.push_back(cross(m_along, {control.x - (m_start.x * control.w),
                                              control.y - (m_start.y * control.w)}));
        }
        return heights;
    }

    // Two parameters of the arc at most this far apart give two points at most
    // kLocated * M apart.
    [[nodiscard]] double reachOn(const SplineArc& arc) const {
        return (kLocated * m_magnitude) / arc.speed;
    }

    // A parameter within reachOn() of a zero of the height, on an arc with
    // opposite signs at its ends.
    [[nodiscard]] Dyadic zeroOf(const SplineArc& arc, const std::vector<Interval>& quick) const {
        const double reach = reachOn(arc);
        std::vector<double> centres(quick.size());
        std::ranges::transform(quick, centres.begin(), [](const Interval& c) { return c.centre; });
        std::vector<Dyadic> heights;
        const auto signAt = [&](double s) {
            if (const auto sign = exact::certainSign(valueAt(quick, exact::intervalOf(s)))) {
                return *sign;
            }
            if (heights.empty()) {
                heights = heightsOf(arc);
            }
            return valueAt(heights, Dyadic(s)).sign();
        };
        if (const auto guess = checkedGuess(centres, reach, signAt)) {
            return Dyadic(*guess);
        }
        return bisected(heightsOf(arc), reach);
    }

    // The same on [0, 1], from exact coefficients.
    [[nodiscard]] static Dyadic zeroIn(const std::vector<Dyadic>& heights, double reach) {
        Dyadic largest;
        for (const auto& c : heights) {
            const auto size = c.abs();
            if (compare(size, largest) == Sign::positive) {
                largest = size;
            }
        }
        std::vector<double> centres(heights.size());
        std::ranges::transform(heights, centres.begin(), [&largest](const Dyadic& c) {
            return quotientToDouble(c, largest);
        });
        const auto signAt = [&heights](double s) {
            return valueAt(heights, Dyadic(s)).sign();
        };
        if (const auto guess = checkedGuess(centres, reach, signAt)) {
            return Dyadic(*guess);
        }
        return bisected(heights, reach);
    }

    // A guess, when a zero lies within reach of it: the signs on its two sides,
    // or at an end of [0, 1] before them, are opposite.
    template <typename SignAt>
    [[nodiscard]] static std::optional<double> checkedGuess(const std::vector<double>& centres,
                                                            double reach, SignAt signAt) {
        const double guess = guessOf(centres, reach);
        const auto before = centres.front() > 0.0 ? Sign::positive : Sign::negative;
        const double below = guess - reach;
        const double above = guess + reach;
        if ((below <= 0.0 || signAt(below) == before) &&
            (above >= 1.0 || signAt(above) != before)) {
            return guess;
        }
        return std::nullopt;
    }

    // An approximate zero in [0, 1] between opposite signs: Newton steps kept
    // within a bracket, and replaced by its middle where they leave it. Not
    // certified.
    [[nodiscard]] static double guessOf(const std::vector<double>& centres, double reach) {
        const auto degree = static_cast<double>(centres.size() - 1);
        const bool positive = centres.front() > 0.0;
        double lower = 0.0;
        double upper = 1.0;
        double guess = 0.5;
        std::vector<double> values(centres.size());
        for (int i = 0; i < kGuessSteps && upper - lower > reach; ++i) {
            values = centres;
            double slope = 0.0;
            for (std::size_t count = values.size() - 1; count > 0; --count) {
                slope = degree * (values[1] - values[0]);
                for (std::size_t k = 0; k < count; ++k) {
                    values[k] = blend(values[k], values[k + 1], guess);
                }
            }
            const double value = values[0];
            ((value > 0.0) == positive ? lower : upper) = guess;
            const double next = guess - (value / slope);
            const double last = guess;
            guess = lower < next && next < upper ? next : lower + (0.5 * (upper - lower));
            if (std::fabs(guess - last) <= 0.125 * reach) {
                break;
            }
        }
        return guess;
    }

    // Halvings of the exact coefficients, which keep opposite signs at the
    // ends: no double limits how close two parameters may be.
    [[nodiscard]] static Dyadic bisected(std::vector<Dyadic> heights, double reach) {
        const Sign before = heights.front().sign();
        Dyadic lower;
        double width = 0.5;
        for (std::int64_t depth = 1;; ++depth) {
            auto halves = halved(std::move(heights));
            const auto middle = lower + kOne.timesPowerOfTwo(-depth);
            const Sign sign = halves[0].back().sign();
            if (sign == Sign::zero || width <= reach || depth >= kMaxHalvings) {
                return middle;
            }
            if (sign == before) {
                lower = middle;
            }
            heights = std::move(halves.at(sign == before ? 1 : 0));
            width *= 0.5;
        }
    }

    // The foot on the line of C(s), rounded (see the top of this file).
    [[nodiscard]] Crossing crossingAt(const SplineArc& arc, const Dyadic& s) const {
        const auto offset = minus(exactVector(roundedAt(arc, s)), m_start);
        Crossing crossing;
        crossing.point.rational =
            plus(scaled(m_start, m_length), scaled(m_along, dot(offset, m_along)));
        crossing.point.weight = m_length;
        crossing.error = kCrossingError * m_magnitude;
        return crossing;
    }

    [[nodiscard]] Point2 roundedAt(const SplineArc& arc, const Dyadic& s) const {
        if (arc.speed <= kSlow * m_magnitude) {
            const auto at = exact::intervalOf(s.toDouble());
            const auto coordinate = [&](Interval HomogeneousInterval::*member) {
                std::vector<Interval> values(arc.coefficients.size());
                std::ranges::transform(arc.coefficients, values.begin(), member);
                return valueAt(std::move(values), at);
            };
            auto x = coordinate(&HomogeneousInterval::x);
            auto y = coordinate(&HomogeneousInterval::y);
            if (arc.rational) {
                const auto weight = coordinate(&HomogeneousInterval::w);
                x = exact::quotient(x, weight);
                y = exact::quotient(y, weight);
            }
            if (x.radius + y.radius <= kEvaluated * m_magnitude) {
                return {x.centre, y.centre};
            }
        }
        return nearestPoint(pointAt(arc, s));
    }

    ExactVector m_start;
    ExactVector m_along;
    Dyadic m_length;
    Interval m_x;
    Interval m_y;
    double m_magnitude;
    double m_band = 0.0;
    Dyadic m_inner;
    Dyadic m_outer;
    std::vector<Stretch> m_stretches;
};

// The whole ellipse, for meetEllipseLine().
EllipseMeaning wholeEllipse(const EllipseSupport& support) {
    const ExactVector start{kOne, Dyadic()};
    return {support,
            {CircleSupport{{}, {}, kOne, kOne}, Turn::counterclockwise, ArcSpan::whole, start,
             start, TurnSector::zero}};
}

// The crossings of the two moved lines (line_parity.hpp, "The line"), collected
// leg by leg.
class LineWalk {
public:
    explicit LineWalk(const LineMeaning& line)
        : m_line(line), m_host(meaningOf(Segment{line.start, line.end})) {}

    // `arcs` are those of the side, for a spline.
    void add(const LoopSides& loop, const LoopSide& side, std::span<const SplineArc> arcs) {
        if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
            const auto first = signOf(side.first);
            const auto second = signOf(side.second);
            addLeg(side.first, first, side.second, second);
            if (opposite(first, second)) {
                cross(meet(Carrier{m_line}, Carrier{*line}).points[0].point);
            }
        } else if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
            addSpline(side, **spline, arcs);
        } else {
            addArc(side);
        }
        if (side.firstGap) {
            addGap(loop.vertices[side.firstVertex()].point, side.first);
        }
        if (side.secondGap) {
            addGap(loop.vertices[side.secondVertex()].point, side.second);
        }
    }

    [[nodiscard]] LineParts finished(bool bounded) {
        if (bounded) {
            touch(exactPoint(m_line.start));
            m_cuts.back().start = true;
            touch(exactPoint(m_line.end));
            m_cuts.back().end = true;
        }
        sort();
        settle();
        LineParts parts;
        bool left = false;
        bool right = false;
        bool open = !bounded;
        for (std::size_t i = 0; i < m_cuts.size();) {
            Flip flip = std::move(m_cuts[i]);
            for (++i; i < m_cuts.size() && samePoint(flip.cut.point, m_cuts[i].cut.point); ++i) {
                const Flip& other = m_cuts[i];
                flip.cut.rounded = flip.cut.rounded && other.cut.rounded;
                flip.left = flip.left != other.left;
                flip.right = flip.right != other.right;
                flip.start = flip.start || other.start;
                flip.end = flip.end || other.end;
            }
            left = left != flip.left;
            right = right != flip.right;
            open = open || flip.start;
            if (!open) {
                continue;
            }
            parts.cuts.push_back(std::move(flip.cut));
            if (flip.end || i == m_cuts.size()) {
                break;
            }
            parts.classes.push_back(classOf(left, right));
        }
        assert((bounded || (!left && !right)) &&
               "a closed path is crossed an even number of times");
        return parts;
    }

private:
    // A cut, and which of the two moved lines is crossed there.
    struct Flip {
        LineCut cut;
        bool left = false;
        bool right = false;
        // The error of a rounded cut; zero for an exact one.
        double error = 0.0;
        bool start = false;
        bool end = false;
    };

    static PartClass classOf(bool left, bool right) {
        if (left == right) {
            return left ? PartClass::inside : PartClass::outside;
        }
        return left ? PartClass::boundaryLeft : PartClass::boundaryRight;
    }

    [[nodiscard]] Sign signOf(const ExactPoint& point) const { return lineSign(m_line, point); }

    void touch(ExactPoint point) { m_cuts.push_back({{std::move(point), false}, false, false}); }

    void cross(ExactPoint point, double error = 0.0) {
        m_cuts.push_back({{std::move(point), error > 0.0}, true, true, error});
    }

    // A leg leaves (or reaches) a node of height zero toward heights of the
    // given sign: it crosses the line moved to that side.
    void leave(const ExactPoint& node, Sign beside) {
        m_cuts.push_back({{node, false}, beside == Sign::positive, beside == Sign::negative});
    }

    // The crossings of a leg at its nodes: those within it are the caller's.
    void addLeg(const ExactPoint& a, Sign signA, const ExactPoint& b, Sign signB) {
        if (signA == Sign::zero && signB != Sign::zero) {
            leave(a, signB);
        } else if (signB == Sign::zero && signA != Sign::zero) {
            leave(b, signA);
        } else if (signA == Sign::zero) {
            touch(a);
            touch(b);
        }
    }

    void addGap(const ExactPoint& vertex, const ExactPoint& end) {
        if (vertex.radicand.isZero()) {
            addStraight(vertex, end);
        } else if (end.radicand.isZero()) {
            addStraight(end, vertex);
        } else {
            // Through a point of doubles, so that each half has one radical.
            const auto middle = exactPoint(nearestPoint(vertex));
            addStraight(middle, vertex);
            addStraight(middle, end);
        }
    }

    // The segment between two points, the first without a radical.
    void addStraight(const ExactPoint& plain, const ExactPoint& other) {
        const auto atPlain = signOf(plain);
        const auto atOther = signOf(other);
        addLeg(plain, atPlain, other, atOther);
        if (opposite(atPlain, atOther)) {
            cross(crossingOf(m_line, plain, other));
        }
    }

    void addArc(const LoopSide& side) {
        std::array<ExactPoint, 2> points;
        std::size_t count = 0;
        ExactPoint centre;
        if (const auto* circle = std::get_if<CircleSupport>(&side.carrier)) {
            centre.rational = {circle->centerX, circle->centerY};
            centre.weight = circle->weight;
            const auto meeting = meet(Carrier{m_line}, Carrier{*circle});
            for (const auto& found : meeting.found()) {
                points.at(count++) = found.point;
            }
        } else {
            const auto& ellipse = std::get<EllipseSupport>(side.carrier);
            centre.rational = ellipse.center;
            const auto meeting = meetEllipseLine(wholeEllipse(ellipse), m_line);
            for (const auto& found : meeting.found()) {
                points.at(count++) = found.point;
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto& point = points.at(i);
            const auto spot = spotOnArc(side, point);
            if (spot == SideSpot::off) {
                continue;
            }
            if (spot == SideSpot::inside) {
                if (count == 1) {
                    touch(point);
                } else {
                    cross(point);
                }
                continue;
            }
            if (count == 1) {
                leave(point, signOf(centre));
                continue;
            }
            // The curve reaches X0 from the left and leaves it to the right;
            // at X1 the other way round.
            const bool leavesLeft = (i == 1) == (spot == SideSpot::atFirst);
            leave(point, leavesLeft ? Sign::positive : Sign::negative);
        }
    }

    void addSpline(const LoopSide& side, const SplineMeaning& spline,
                   std::span<const SplineArc> arcs) {
        SplineHeight height(m_line, spline.magnitude);
        for (std::size_t i = 0; i < arcs.size(); ++i) {
            if (!apart(m_line, arcs[i].box)) {
                height.add(arcs[i], i);
            }
        }
        Node last{side.first, signOf(side.first)};
        for (const auto& stretch : height.stretches()) {
            step(last, stretch.from);
            if (opposite(stretch.from.sign, stretch.to.sign)) {
                // The first one along the host, whichever way the run goes.
                const auto& crossing = *std::ranges::min_element(
                    stretch.crossings, [this](const Crossing& a, const Crossing& b) {
                        return compareAlong(m_host, a.point, b.point) == Sign::negative;
                    });
                cross(crossing.point, crossing.error);
            }
            step(last, stretch.to);
        }
        step(last, Node{side.second, signOf(side.second)});
    }

    // Two consecutive nodes of height zero are the same point or lie in one
    // stretch along the host or within its band: a node of height zero is an
    // end of the side or of a stretch, the stretches hold every zero of the
    // closed arcs, so the one that follows starts at that same node.
    void step(Node& last, const Node& next) {
        addLeg(last.point, last.sign, next.point, next.sign);
        last = next;
    }

    // Moves the crossings that may be the same to one place (see the top of
    // this file). The cuts are in order along the host, and again at the end.
    // The ones with the smaller errors are settled first, so the exact ones
    // stay where they are.
    void settle() {
        std::vector<std::size_t> order;
        std::vector<Point2> places;
        double widest = 0.0;
        places.reserve(m_cuts.size());
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            places.push_back(nearestPoint(m_cuts[i].cut.point));
            widest = std::max(widest, m_cuts[i].error);
            if (m_cuts[i].cut.rounded) {
                order.push_back(i);
            }
        }
        if (order.empty()) {
            return;
        }
        std::ranges::stable_sort(order, [this](std::size_t a, std::size_t b) {
            return m_cuts[a].error < m_cuts[b].error;
        });
        std::vector<bool> settled(m_cuts.size());
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            settled[i] = !m_cuts[i].cut.rounded;
        }
        for (const std::size_t i : order) {
            const double own = m_cuts[i].error * (1.0 + (kPlaceRoom / kCrossingError));
            std::optional<std::size_t> nearest;
            double least = kInfinity;
            // False when k, and all those beyond it, are too far.
            const auto look = [&](std::size_t k) {
                const double dx = places[k].x - places[i].x;
                const double dy = places[k].y - places[i].y;
                const double distance = std::sqrt((dx * dx) + (dy * dy));
                if (settled[k] && distance <= own + m_cuts[k].error && distance < least) {
                    least = distance;
                    nearest = k;
                }
                return distance <= own + (4.0 * widest);
            };
            for (std::size_t k = i; k > 0 && look(k - 1); --k) {
            }
            for (std::size_t k = i + 1; k < m_cuts.size() && look(k); ++k) {
            }
            settled[i] = true;
            if (nearest) {
                m_cuts[i].cut = m_cuts[*nearest].cut;
                m_cuts[i].error = m_cuts[*nearest].error;
                places[i] = places[*nearest];
            }
        }
        sort();
    }

    void sort() {
        std::ranges::stable_sort(m_cuts, [this](const Flip& a, const Flip& b) {
            return compareAlong(m_host, a.cut.point, b.cut.point) == Sign::negative;
        });
    }

    LineMeaning m_line;
    CurveMeaning m_host;
    std::vector<Flip> m_cuts;
};

// --- The sample -----------------------------------------------------------------

// What a leg does to the parity of a sample.
enum class Passage : std::uint8_t {
    even,
    odd,
    on,
    near,
};

Passage passageOf(bool odd) {
    return odd ? Passage::odd : Passage::even;
}

// A sample: a point, a box that contains it, and whether the box stands for the
// sample (every point of it) or only bounds the point.
struct Sample {
    const ExactPoint& point;
    Box around;
    bool grown = false;

    // True when the point lies above the sample, as the half-line sees it.
    [[nodiscard]] bool below(const ExactPoint& other) const {
        return compareY(other, point) == Sign::positive;
    }

    // True when nothing in the box can lie on the half-line or on the sample.
    [[nodiscard]] bool misses(const Box& box) const {
        return box.maxY < around.minY || box.minY > around.maxY || box.maxX < around.minX;
    }

    // True when the box lies on the right of the sample: only the heights of
    // the two ends of a path in it matter.
    [[nodiscard]] bool leftOf(const Box& box) const { return box.minX > around.maxX; }

    [[nodiscard]] bool touches(const Box& box) const { return !misses(box) && !leftOf(box); }
};

// Counterclockwise.
std::array<Point2, 4> cornersOf(const Box& box) {
    return {
        {{box.minX, box.minY}, {box.maxX, box.minY}, {box.maxX, box.maxY}, {box.minX, box.maxY}}};
}

// The centre of a circle or an ellipse.
ExactPoint centreOfCarrier(const SideCarrier& carrier) {
    ExactPoint centre;
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        centre.rational = {circle->centerX, circle->centerY};
        centre.weight = circle->weight;
    } else {
        centre.rational = std::get<EllipseSupport>(carrier).center;
    }
    return centre;
}

Passage passGap(const Sample& sample, const Box& box, const ExactPoint& a, const ExactPoint& b) {
    if (sample.misses(box)) {
        return Passage::even;
    }
    if (sample.leftOf(box)) {
        return passageOf(sample.below(a) != sample.below(b));
    }
    return Passage::near;
}

// The sample is known to touch the box of the side, here and below.
Passage passLine(const Sample& sample, const LineMeaning& line, const LoopSide& side) {
    if (sample.grown && !apart(line, sample.around)) {
        return Passage::near;
    }
    const auto place = lineSign(line, sample.point);
    if (place == Sign::zero &&
        !opposite(compareX(side.first, sample.point), compareX(sample.point, side.second)) &&
        !opposite(compareY(side.first, sample.point), compareY(sample.point, side.second))) {
        return Passage::on;
    }
    const bool up = sample.below(side.second);
    if (sample.below(side.first) == up) {
        return Passage::even;
    }
    return passageOf(place == (up ? Sign::positive : Sign::negative));
}

bool within(const Box& box, const ExactPoint& point) {
    const auto low = exactPoint({box.minX, box.minY});
    const auto high = exactPoint({box.maxX, box.maxY});
    return compareX(point, low) != Sign::negative && compareY(point, low) != Sign::negative &&
           compareX(point, high) != Sign::positive && compareY(point, high) != Sign::positive;
}

// True when an arc has a point in the box of the sample: one of its ends is
// there, or it crosses an edge of the box. Exact.
bool meetsArc(const Sample& sample, const LoopSide& side) {
    if (within(sample.around, side.first)) {
        return true;
    }
    const auto corners = cornersOf(sample.around);
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const LineMeaning edge{corners.at(i), corners.at((i + 1) % corners.size())};
        if (edge.start.x == edge.end.x && edge.start.y == edge.end.y) {
            continue;
        }
        const auto meets = [&](const ExactPoint& point) {
            return within(sample.around, point) && spotOnArc(side, point) != SideSpot::off;
        };
        if (const auto* circle = std::get_if<CircleSupport>(&side.carrier)) {
            const auto meeting = meet(Carrier{edge}, Carrier{*circle});
            if (std::ranges::any_of(meeting.found(),
                                    [&](const auto& found) { return meets(found.point); })) {
                return true;
            }
        } else {
            const auto meeting =
                meetEllipseLine(wholeEllipse(std::get<EllipseSupport>(side.carrier)), edge);
            if (std::ranges::any_of(meeting.found(),
                                    [&](const auto& found) { return meets(found.point); })) {
                return true;
            }
        }
    }
    return false;
}

// Negative inside the carrier, zero on it, positive outside.
Sign outsideSign(const SideCarrier& carrier, const ExactPoint& point) {
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        return circleSign(*circle, point);
    }
    return ellipseSign(std::get<EllipseSupport>(carrier), point);
}

// True on the left of the diameter through the lowest and the highest point of
// the carrier: F(major.y, minor.y) is the direction of the highest one.
bool leftOfDiameter(const SideCarrier& carrier, const ExactPoint& point) {
    if (std::holds_alternative<CircleSupport>(carrier)) {
        return compareX(point, centreOfCarrier(carrier)) == Sign::negative;
    }
    const auto& ellipse = std::get<EllipseSupport>(carrier);
    const auto up =
        plus(scaled(ellipse.major, ellipse.major.y), scaled(ellipse.minor, ellipse.minor.y));
    const auto offset = minus(point.rational, scaled(ellipse.center, point.weight));
    return exact::signOf(cross(up, offset), cross(up, point.radical), point.radicand) ==
           Sign::positive;
}

Passage passArc(const Sample& sample, const LoopSide& side) {
    if (sample.grown && meetsArc(sample, side)) {
        return Passage::near;
    }
    const auto place = outsideSign(side.carrier, sample.point);
    if (place == Sign::zero && spotOnArc(side, sample.point) != SideSpot::off) {
        return Passage::on;
    }
    const bool left = leftOfDiameter(side.carrier, sample.point);
    const bool rightHalf = place == Sign::negative || left;
    const bool leftHalf = place == Sign::positive && left;
    std::vector<const ExactPoint*> nodes;
    if (side.whole) {
        nodes = {&side.turns.front(), &side.turns.back(), &side.turns.front()};
    } else {
        nodes.push_back(&side.first);
        for (const auto& turn : side.turns) {
            nodes.push_back(&turn);
        }
        nodes.push_back(&side.second);
    }
    bool odd = false;
    bool from = sample.below(*nodes.front());
    for (std::size_t i = 1; i < nodes.size(); ++i) {
        const bool to = sample.below(*nodes[i]);
        if (from != to && (to ? rightHalf : leftHalf)) {
            odd = !odd;
        }
        from = to;
    }
    return passageOf(odd);
}

Passage passSpline(const Sample& sample, const SplineMeaning& spline,
                   std::span<const SplineArc> arcs) {
    const double magnitude =
        std::max({spline.magnitude, std::fabs(sample.around.minX), std::fabs(sample.around.maxX),
                  std::fabs(sample.around.minY), std::fabs(sample.around.maxY)});
    const double least = std::max(kNearFraction * kRelativeSplineBand * magnitude, kLeastStretch);
    bool odd = false;
    // The stretches still to be divided, each by its exact control points: the
    // halves shrink to a point whatever the knots, so the division ends.
    std::vector<std::vector<ExactControl>> pending;
    // False when the stretch in the box is too small to be divided.
    const auto pass = [&](const std::vector<ExactControl>& controls, const Box& box) {
        if (sample.misses(box)) {
            return true;
        }
        if (sample.leftOf(box)) {
            odd = odd != (sample.below(pointOf(controls.front())) !=
                          sample.below(pointOf(controls.back())));
            return true;
        }
        if (std::max(box.maxX - box.minX, box.maxY - box.minY) <= least) {
            return false;
        }
        pending.push_back(controls);
        return true;
    };
    for (const auto& arc : arcs) {
        if (!pass(arc.controls, arc.box)) {
            return Passage::near;
        }
        while (!pending.empty()) {
            const auto halves = halved(std::move(pending.back()));
            pending.pop_back();
            for (const auto& half : halves) {
                if (!pass(half, boxOfControls(half))) {
                    return Passage::near;
                }
            }
        }
    }
    return passageOf(odd);
}

Passage passSide(const Sample& sample, const LoopSides& loop, const LoopSide& side,
                 std::span<const SplineArc> arcs) {
    const auto& firstVertex = loop.vertices[side.firstVertex()].point;
    const auto& secondVertex = loop.vertices[side.secondVertex()].point;
    if (sample.leftOf(side.box)) {
        return passageOf(sample.below(firstVertex) != sample.below(secondVertex));
    }
    Passage result = Passage::even;
    if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
        result = passLine(sample, *line, side);
    } else if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
        result = passSpline(sample, **spline, arcs);
    } else {
        result = passArc(sample, side);
    }
    const auto join = [&result](Passage gap) {
        if (result == Passage::on || gap == Passage::even) {
            return;
        }
        if (gap == Passage::near || result == Passage::near) {
            result = Passage::near;
            return;
        }
        result = passageOf(result == Passage::even);
    };
    if (side.firstGap) {
        join(passGap(sample, *side.firstGap, firstVertex, side.first));
    }
    if (side.secondGap) {
        join(passGap(sample, *side.secondGap, secondVertex, side.second));
    }
    return result;
}

// --- A point strictly between two bounds -----------------------------------------

// The number (rational + radical sqrt(radicand)) / weight along a line, a
// distance from its start times the length of its vector.
struct LineNumber {
    Dyadic rational;
    Dyadic radical;
    Dyadic radicand;
    Dyadic weight = Dyadic(1.0);
};

Sign compareNumbers(const LineNumber& a, const LineNumber& b) {
    return exact::signOf(exact::QuadraticNumber{(a.rational * b.weight) - (b.rational * a.weight),
                                                a.radical * b.weight, a.radicand},
                         exact::QuadraticNumber{-(b.radical * a.weight), Dyadic(), a.radicand},
                         b.radicand);
}

class LineChooser {
public:
    using Bound = LineNumber;

    explicit LineChooser(const LineMeaning& line)
        : m_start(exactVector(line.start)), m_along(alongOf(line)) {}

    // Two numbers, in order, with the bound between them: the ends of the
    // stretch of the line in a box, or the point itself.
    struct Range {
        Bound low;
        Bound high;
    };

    // Nothing when the line does not meet the box, against what a bound is.
    [[nodiscard]] std::optional<Range> rangeOf(const CurveBound& bound) const {
        const auto* box = std::get_if<Box>(&bound);
        if (box == nullptr) {
            const auto& point = std::get<ExactPoint>(bound);
            const Bound number{dot(minus(point.rational, scaled(m_start, point.weight)), m_along),
                               dot(point.radical, m_along), point.radicand, point.weight};
            return Range{number, number};
        }
        std::optional<Range> range;
        if (!clip(range, m_start.x, m_along.x, box->minX, box->maxX) ||
            !clip(range, m_start.y, m_along.y, box->minY, box->maxY)) {
            return std::nullopt;
        }
        return range;
    }

    // The two numbers between two bounds, nothing when they may be the same.
    [[nodiscard]] static std::optional<std::pair<Bound, Bound>> gapOf(const Range& a,
                                                                      const Range& b) {
        if (compareNumbers(a.high, b.low) == Sign::negative) {
            return std::pair{a.high, b.low};
        }
        if (compareNumbers(b.high, a.low) == Sign::negative) {
            return std::pair{a.low, b.high};
        }
        return std::nullopt;
    }

    // The middle of two approximations, as fine as it takes for it to lie
    // strictly between the exact numbers.
    [[nodiscard]] static std::optional<Bound> between(const Bound& a, const Bound& b) {
        const auto order = compareNumbers(a, b);
        if (order == Sign::zero) {
            return std::nullopt;
        }
        for (std::int64_t bits = kFirstBits;; bits *= 2) {
            Bound middle;
            middle.rational = (near(a, bits) * b.weight) + (near(b, bits) * a.weight);
            middle.weight = (a.weight * b.weight).timesPowerOfTwo(1);
            if (compareNumbers(a, middle) == order && compareNumbers(middle, b) == order) {
                return middle;
            }
        }
    }

    [[nodiscard]] ExactPoint pointAt(const Bound& bound) const {
        const auto weight = bound.weight * dot(m_along, m_along);
        ExactPoint point;
        point.rational = plus(scaled(m_start, weight), scaled(m_along, bound.rational));
        point.weight = weight;
        return point;
    }

private:
    // Keeps of the range the numbers with least <= start + number along / |U|^2
    // <= most, for one coordinate. False when none is left.
    [[nodiscard]] bool clip(std::optional<Range>& range, const Dyadic& start, const Dyadic& along,
                            double least, double most) const {
        if (along.isZero()) {
            return compare(Dyadic(least), start) != Sign::positive &&
                   compare(start, Dyadic(most)) != Sign::positive;
        }
        const bool rising = along.sign() == Sign::positive;
        const auto length = dot(m_along, m_along);
        const auto numberAt = [&](double value) {
            const auto number = (Dyadic(value) - start) * length;
            return Bound{rising ? number : -number, {}, {}, along.abs()};
        };
        Range next{numberAt(rising ? least : most), numberAt(rising ? most : least)};
        if (range) {
            if (compareNumbers(next.low, range->low) == Sign::negative) {
                next.low = range->low;
            }
            if (compareNumbers(next.high, range->high) == Sign::positive) {
                next.high = range->high;
            }
        }
        range = next;
        return compareNumbers(next.low, next.high) != Sign::positive;
    }

    static Dyadic near(const Bound& bound, std::int64_t bits) {
        return bound.radicand.isZero()
                   ? bound.rational
                   : bound.rational + (bound.radical * floorSqrt(bound.radicand, bits));
    }

    ExactVector m_start;
    ExactVector m_along;
};

class ArcChooser {
public:
    using Bound = std::variant<ExactVector, RadicalVector, RootVector>;

    explicit ArcChooser(const SideCarrier& carrier) : m_carrier(carrier) {}

    // Two directions, less than half a turn apart counterclockwise, with the
    // one of the bound between them: the directions between which the box is
    // seen from the centre, those of two of its corners, or the one of the
    // point itself.
    struct Range {
        Bound low;
        Bound high;
        bool wide = false;
    };

    // Nothing for a box that holds the centre.
    [[nodiscard]] std::optional<Range> rangeOf(const CurveBound& bound) const {
        if (const auto* root = std::get_if<EllipseParameter>(&bound)) {
            const Bound direction = directionOf(m_carrier, *root);
            return Range{direction, direction};
        }
        const auto* box = std::get_if<Box>(&bound);
        if (box == nullptr) {
            const Bound direction = directionOf(m_carrier, std::get<ExactPoint>(bound));
            return Range{direction, direction};
        }
        if (within(*box, centreOfCarrier(m_carrier))) {
            return std::nullopt;
        }
        // The box is convex, so its directions span less than half a turn, and
        // the sign of the cross product orders them.
        const auto corners = cornersOf(*box);
        auto low = directionOf(m_carrier, exactPoint(corners.front())).rational;
        auto high = low;
        for (const auto& corner : corners) {
            const auto direction = directionOf(m_carrier, exactPoint(corner)).rational;
            if (crossSign(direction, low) == Sign::positive) {
                low = direction;
            }
            if (crossSign(high, direction) == Sign::positive) {
                high = direction;
            }
        }
        return Range{low, high, true};
    }

    // True when two bounds may be the same point: of two ranges of less than
    // half a turn that meet, one holds an end of the other.
    [[nodiscard]] static bool mayMeet(const Range& a, const Range& b) {
        return holds(a, b.low) || holds(a, b.high) || holds(b, a.low) || holds(b, a.high);
    }

    // A direction strictly inside the turn from a to b, or nothing when one of
    // them is dyadic and the other is the same direction. Near the middle of it
    // lie the sum of the two
    // unit vectors, for less than half a turn, its opposite for more, and the
    // left of a about half a turn. A candidate d is accepted when, from d, b
    // comes in a sector before the one of a, which is exact; the middle always
    // passes, so a fine enough approximation of it does.
    [[nodiscard]] static std::optional<Bound> between(const Bound& a, const Bound& b) {
        if (isSame(a, b) || isSame(b, a)) {
            return std::nullopt;
        }
        for (std::int64_t bits = kFirstBits;; bits *= 2) {
            const auto near = nearOf(a, bits);
            const auto far = nearOf(b, bits);
            const Point2 nearUnit = unitOf(near);
            const Point2 farUnit = unitOf(far);
            const auto sum = plus(unitScaled(near), unitScaled(far));
            const ExactVector left{-near.y, near.x};
            const bool wide = (nearUnit.x * farUnit.x) + (nearUnit.y * farUnit.y) < -0.5;
            const auto back = scaled(sum, -kOne);
            const std::array candidates =
                wide ? std::array{left, sum, back} : std::array{sum, back, left};
            for (const auto& candidate : candidates) {
                if (candidate.x.isZero() && candidate.y.isZero()) {
                    continue;
                }
                const auto rounded = exactVector(unitOf(candidate));
                for (const auto& direction : {rounded, candidate}) {
                    if (accepts(direction, a, b)) {
                        return direction;
                    }
                }
            }
        }
    }

    // About half a turn away from a, so never the same direction.
    [[nodiscard]] static Bound opposite(const Bound& a) {
        return scaled(nearOf(a, kFirstBits), -kOne);
    }

    [[nodiscard]] ExactPoint pointAt(const Bound& bound) const {
        return pointInDirection(m_carrier, std::get<ExactVector>(bound));
    }

private:
    // Only the range of a box can hold more than its bound.
    static bool holds(const Range& range, const Bound& bound) {
        if (!range.wide) {
            return false;
        }
        const auto fromLow = sectorFrom(std::get<ExactVector>(range.low), bound);
        const auto fromHigh = sectorFrom(std::get<ExactVector>(range.high), bound);
        return fromLow < TurnSector::half &&
               (fromHigh == TurnSector::zero || fromHigh > TurnSector::half);
    }

    static ExactVector nearOf(const Bound& bound, std::int64_t bits) {
        if (const auto* direction = std::get_if<ExactVector>(&bound)) {
            return *direction;
        }
        if (const auto* direction = std::get_if<RadicalVector>(&bound)) {
            return approximated(*direction, bits);
        }
        return approximated(std::get<RootVector>(bound), bits);
    }

    // The vector over its largest coordinate, in doubles, and then over its
    // length: a unit vector within a few roundings.
    static Point2 unitOf(const ExactVector& vector) {
        const auto x = vector.x.abs();
        const auto y = vector.y.abs();
        const auto largest = compare(x, y) == Sign::negative ? y : x;
        const Point2 inBox{quotientToDouble(vector.x, largest),
                           quotientToDouble(vector.y, largest)};
        const double length = std::sqrt((inBox.x * inBox.x) + (inBox.y * inBox.y));
        return {inBox.x / length, inBox.y / length};
    }

    // The exact vector over a double near its length: the same direction,
    // with a length close to one.
    static ExactVector unitScaled(const ExactVector& vector) {
        const Point2 unit = unitOf(vector);
        const bool useX = std::fabs(unit.x) >= std::fabs(unit.y);
        const auto& large = useX ? vector.x : vector.y;
        const double factor = quotientToDouble(Dyadic(useX ? unit.x : unit.y), large);
        return scaled(vector, Dyadic(factor));
    }

    static TurnSector sectorFrom(const ExactVector& reference, const Bound& bound) {
        if (const auto* direction = std::get_if<ExactVector>(&bound)) {
            return sectorOf(crossSign(reference, *direction), dotSign(reference, *direction));
        }
        if (const auto* direction = std::get_if<RadicalVector>(&bound)) {
            return sectorOf(
                exact::signOf(cross(reference, direction->rational),
                              cross(reference, direction->radical), direction->radicand),
                exact::signOf(dot(reference, direction->rational),
                              dot(reference, direction->radical), direction->radicand));
        }
        const auto& direction = std::get<RootVector>(bound);
        return sectorOf(exact::signAt((reference.x * direction.y) - (reference.y * direction.x),
                                      direction.root),
                        exact::signAt((reference.x * direction.x) + (reference.y * direction.y),
                                      direction.root));
    }

    // Whether a is dyadic and b is the same direction.
    static bool isSame(const Bound& a, const Bound& b) {
        const auto* direction = std::get_if<ExactVector>(&a);
        if (const auto* radical = std::get_if<RadicalVector>(&a);
            radical != nullptr && radical->radicand.isZero()) {
            direction = &radical->rational;
        }
        return direction != nullptr && sectorFrom(*direction, b) == TurnSector::zero;
    }

    static bool accepts(const ExactVector& direction, const Bound& a, const Bound& b) {
        const auto toA = sectorFrom(direction, a);
        const auto toB = sectorFrom(direction, b);
        return toB != TurnSector::zero && toB < toA;
    }

    const SideCarrier& m_carrier;
};

// A parameter of a spline counted from the start of a part, through the start
// of a closed spline.
class SplineChooser {
public:
    using Bound = double;

    explicit SplineChooser(const SplineMeaning& spline) : m_spline(spline) {}

    [[nodiscard]] static std::optional<Bound> between(Bound a, Bound b) {
        if (!splittable(a, b)) {
            return std::nullopt;
        }
        return a + (0.5 * (b - a));
    }

    [[nodiscard]] double parameterAt(Bound bound) const {
        return bound <= m_spline.last ? bound
                                      : std::clamp(m_spline.first + (bound - m_spline.last),
                                                   m_spline.first, m_spline.last);
    }

    [[nodiscard]] ExactPoint pointAt(Bound bound) const {
        return exactPointAt(m_spline, parameterAt(bound));
    }

private:
    const SplineMeaning& m_spline;
};

template <typename Chooser>
using Gaps = std::vector<std::pair<typename Chooser::Bound, typename Chooser::Bound>>;

// The answers at the points between pairs of bounds: the middle of each pair,
// then the middles of the two halves, and so on. The first certain one, or the
// first of all.
template <typename Chooser, typename Ask>
SampleAnswer firstCertain(const Chooser& chooser, Gaps<Chooser> gaps, Ask ask) {
    std::optional<SampleAnswer> uncertain;
    for (std::size_t i = 0; i < kPartSamples && i < gaps.size(); ++i) {
        const auto middle = chooser.between(gaps[i].first, gaps[i].second);
        if (!middle) {
            continue;
        }
        const SampleAnswer answer = ask(chooser.pointAt(*middle));
        if (answer.state == SampleState::outside || answer.state == SampleState::inside) {
            return answer;
        }
        if (!uncertain) {
            uncertain = answer;
        }
        if (gaps.size() < kPartSamples) {
            const auto gap = gaps[i];
            gaps.emplace_back(gap.first, *middle);
            gaps.emplace_back(*middle, gap.second);
        }
    }
    return uncertain.value_or(SampleAnswer{SampleState::near, std::nullopt});
}

}  // namespace

// --- The region -------------------------------------------------------------------

SideRegion::SideRegion(std::span<const LoopSides> loops) : m_loops(loops) {
    for (std::size_t loop = 0; loop < loops.size(); ++loop) {
        for (std::size_t side = 0; side < loops[loop].sides.size(); ++side) {
            m_sides.push_back({loop, side});
        }
    }
    m_leaves = std::bit_ceil(std::max(m_sides.size(), std::size_t{1}));
    m_boxes.assign(2 * m_leaves, Box{kInfinity, kInfinity, -kInfinity, -kInfinity});
    m_arcs.resize(m_sides.size());
    for (std::size_t i = 0; i < m_sides.size(); ++i) {
        const auto& side = loops[m_sides[i].loop].sides[m_sides[i].side];
        m_boxes[m_leaves + i] = side.box;
        if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
            m_arcs[i] = splineArcs(**spline, side.firstParameter, side.secondParameter);
        }
    }
    for (std::size_t node = m_leaves - 1; node >= 1; --node) {
        m_boxes[node] = boxHull(m_boxes[2 * node], m_boxes[(2 * node) + 1]);
    }
}

// The sides in increasing order whose box, and every box above it in the tree,
// is wanted.
template <typename Wanted, typename Visit>
void SideRegion::visitSides(Wanted wanted, Visit visit) const {
    std::vector<std::size_t> pending{1};
    while (!pending.empty()) {
        const std::size_t node = pending.back();
        pending.pop_back();
        if (m_boxes[node].minX > m_boxes[node].maxX || !wanted(m_boxes[node])) {
            continue;
        }
        if (node >= m_leaves) {
            visit(m_sides[node - m_leaves], m_arcs[node - m_leaves]);
            continue;
        }
        pending.push_back((2 * node) + 1);
        pending.push_back(2 * node);
    }
}

LineParts SideRegion::lineParts(const LineMeaning& host, Extension extension) const {
    assert((host.start.x != host.end.x || host.start.y != host.end.y) && "the host is not a point");
    // Always from the lesser end, so that the points do not depend on the
    // direction of the host.
    const bool turned =
        host.end.x < host.start.x || (host.end.x == host.start.x && host.end.y < host.start.y);
    const LineMeaning line = turned ? LineMeaning{host.end, host.start} : host;
    LineWalk walk(line);
    visitSides([&line](const Box& box) { return !apart(line, box); },
               [&](SideRef ref, std::span<const SplineArc> arcs) {
                   walk.add(m_loops[ref.loop], m_loops[ref.loop].sides[ref.side], arcs);
               });
    auto parts = walk.finished(extension == Extension::none);
    if (turned) {
        std::ranges::reverse(parts.cuts);
        std::ranges::reverse(parts.classes);
        for (auto& part : parts.classes) {
            if (part == PartClass::boundaryLeft) {
                part = PartClass::boundaryRight;
            } else if (part == PartClass::boundaryRight) {
                part = PartClass::boundaryLeft;
            }
        }
    }
    return parts;
}

SampleAnswer SideRegion::sample(const ExactPoint& point, const Box& around, bool grown) const {
    const Sample asked{point, around, grown};
    bool odd = false;
    std::optional<SideRef> on;
    std::optional<SideRef> near;
    visitSides([&asked](const Box& box) { return !asked.misses(box); },
               [&](SideRef ref, std::span<const SplineArc> arcs) {
                   const auto& loop = m_loops[ref.loop];
                   switch (passSide(asked, loop, loop.sides[ref.side], arcs)) {
                       case Passage::even:
                           break;
                       case Passage::odd:
                           odd = !odd;
                           break;
                       case Passage::on:
                           on = on.value_or(ref);
                           break;
                       case Passage::near:
                           near = near.value_or(ref);
                           break;
                   }
               });
    if (on) {
        return {SampleState::on, on};
    }
    if (near) {
        return {SampleState::near, near};
    }
    return {odd ? SampleState::inside : SampleState::outside, std::nullopt};
}

SampleAnswer SideRegion::sampleAt(Point2 point) const {
    return sample(exactPoint(point), Box{point.x, point.y, point.x, point.y}, false);
}

SampleAnswer SideRegion::sampleAt(const ExactPoint& point) const {
    return sample(point, boxOfPoint(point), false);
}

SampleAnswer SideRegion::sampleAt(const LoopVertex& vertex) const {
    if (!vertex.box) {
        return sampleAt(vertex.point);
    }
    return sample(vertex.point, boxHull(*vertex.box, boxOfPoint(vertex.point)), true);
}

SampleAnswer SideRegion::samplePart(const OpenPart& part) const {
    const CurveBound& from = part.backward && !part.wholeTurn ? part.to : part.from;
    const CurveBound& to = part.backward || part.wholeTurn ? part.from : part.to;
    const SampleAnswer unknown{SampleState::near, std::nullopt};
    if (const auto* held = std::get_if<HeldSpline>(&part.carrier)) {
        const auto& spline = **held;
        const auto& before = std::get<SplineParameter>(from);
        const auto& after = std::get<SplineParameter>(to);
        const bool shared = before.lower <= after.upper && after.lower <= before.upper;
        double end = after.lower;
        if (part.wholeTurn || after.upper < before.lower) {
            // Through the start of a closed spline.
            if (!spline.closed) {
                return unknown;
            }
            end = spline.last + (after.lower - spline.first);
        } else if (shared) {
            return unknown;
        }
        const double reach = kGrowth * kRelativeSplineBand * spline.magnitude;
        const auto ask = [&](const ExactPoint& point) {
            const auto box = boxOfPoint(point);
            return sample(
                point, Box{box.minX - reach, box.minY - reach, box.maxX + reach, box.maxY + reach},
                true);
        };
        return firstCertain(SplineChooser(spline), {{before.upper, end}}, ask);
    }
    const auto ask = [&](const ExactPoint& point) {
        return sampleAt(point);
    };
    if (const auto* line = std::get_if<LineMeaning>(&part.carrier)) {
        const LineChooser chooser(*line);
        const auto first = chooser.rangeOf(from);
        const auto second = chooser.rangeOf(to);
        if (!first || !second) {
            return unknown;
        }
        const auto gap = LineChooser::gapOf(*first, *second);
        return gap ? firstCertain(chooser, {*gap}, ask) : unknown;
    }
    const ArcChooser chooser(part.carrier);
    const auto first = chooser.rangeOf(from);
    if (!first) {
        return unknown;
    }
    if (part.wholeTurn) {
        // Out of the range, which is less than half a turn.
        const auto opposite = ArcChooser::opposite(first->high);
        return firstCertain(chooser, {{first->high, opposite}, {opposite, first->low}}, ask);
    }
    const auto second = chooser.rangeOf(to);
    if (!second || ArcChooser::mayMeet(*first, *second)) {
        return unknown;
    }
    return firstCertain(chooser, {{first->high, second->low}}, ask);
}

}  // namespace solid_space::geom2d::detail

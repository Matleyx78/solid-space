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
// is C(u*) with |u - u*| <= kLocated M / |C'|, so within kLocated M = 2^-48 M of
// C(u). Its foot on the line is no farther, and is rounded only along the line:
// a dozen roundings on numbers below 2 sqrt(2) N, that is about 2^-47.4 N, with
// N the largest magnitude of the spline and of the host. Less than 2^-46 N in
// all.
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

#include "bernstein.hpp"
#include "exact/interval.hpp"
#include "exact/quadratic.hpp"
#include "positions.hpp"
#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>
#include <variant>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;
using HeldSpline = std::shared_ptr<const SplineMeaning>;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// roots() groups a stretch closer than kGroupFraction * delta to the host.
constexpr double kGroupFraction = 0.25;
// The room for the roundings of the threshold: a few operations on doubles.
constexpr double kSafety = 1.0 - 0x1p-40;
// The halvings of a span before roots() takes it as it is.
constexpr int kMaxDepth = 48;
// A crossing is located on the spline within kLocated * M: above the errors of
// the interval coefficients, so that few signs need the exact spline.
constexpr double kLocated = 0x1p-48;
// The steps to guess a crossing in doubles before its signs are checked.
constexpr int kGuessSteps = 24;
// The most halvings to locate it: more than the doubles of a parameter allow,
// but for parameters next to zero.
constexpr int kMaxHalvings = 200;
// Around a sample, a stretch of a spline smaller than kNearFraction * delta is
// not divided further.
constexpr double kNearFraction = 0.125;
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

double lowerOf(const Interval& value) {
    return exact::isKnown(value) ? std::nextafter(value.centre - value.radius, -kInfinity)
                                 : -kInfinity;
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

// The height over a line along the stretches of a spline: a Bernstein
// polynomial for h W, with h(p) = U x (p - S) and U the exact vector of the
// line. On a stretch with the box B, with centre q, it is
//     U.x (Y - q.y W) - U.y (X - q.x W) + h(q) W,
// where the subtractions keep the errors of the coefficients to the size of the
// stretch and h(q) is exact but for one rounding.
class SplineHeight {
public:
    SplineHeight(const SplineMeaning& spline, const LineMeaning& line)
        : m_spline(spline),
          m_line(line),
          m_x(exact::intervalOf(Dyadic(line.end.x) - Dyadic(line.start.x))),
          m_y(exact::intervalOf(Dyadic(line.end.y) - Dyadic(line.start.y))),
          m_length(lowerOf(exact::squareRoot((m_x * m_x) + (m_y * m_y)))) {}

    // An outcome of roots() with the polynomial it is about.
    struct Outcome {
        BernsteinRoot root;
        BernsteinPolynomial height;
    };

    // True when the span lies on the line (line_parity.hpp, "A spline").
    [[nodiscard]] bool along(const SplineArc& arc) const {
        const auto degree = static_cast<std::size_t>(m_spline.spline.degree);
        const auto last = m_spline.spans[arc.span].knot;
        const auto& points = m_spline.spline.controlPoints;
        for (std::size_t i = last - degree; i <= last; ++i) {
            if (robust::orient2d(m_line.start, m_line.end, points[i]) != Sign::zero) {
                return false;
            }
        }
        return true;
    }

    // Intervals of the parameter, in order, that hold every zero of the height
    // on the arc.
    [[nodiscard]] std::vector<Outcome> outcomes(const SplineArc& arc) const {
        struct Task {
            double from;
            double to;
            int depth;
        };

        std::vector<Outcome> found;
        std::vector<Task> tasks{{arc.from, arc.to, 0}};
        while (!tasks.empty()) {
            const auto task = tasks.back();
            tasks.pop_back();
            const auto coefficients =
                task.depth == 0 ? arc.coefficients
                                : stretchCoefficients(m_spline, arc.span, task.from, task.to);
            const auto height = heightOn(coefficients, task.from, task.to);
            const auto values = range(height);
            if (values.lower > 0.0 || values.upper < 0.0) {
                continue;
            }
            // Along a line |h| = |U| times the distance: below the threshold
            // the stretch is closer than kGroupFraction * delta.
            double weight = kInfinity;
            double radius = 0.0;
            for (const auto& c : coefficients) {
                weight = std::min(weight, lowerOf(c.w));
            }
            for (const auto& c : height.coefficients()) {
                radius = std::max(radius, exact::isKnown(c) ? c.radius : kInfinity);
            }
            const double bound = kGroupFraction * kRelativeSplineBand * m_spline.magnitude *
                                 m_length * weight * kSafety;
            const double threshold = std::isfinite(bound) && bound > 0.0 ? bound : 0.0;
            // roots() ends at once on a clear crossing. On a stretch in the
            // band it does only when the errors are well below the threshold:
            // they shrink with the stretch.
            if (!clearCrossing(height) && !(4.0 * radius < threshold) && task.depth < kMaxDepth &&
                splittable(task.from, task.to)) {
                const double middle = task.from + (0.5 * (task.to - task.from));
                tasks.push_back({middle, task.to, task.depth + 1});
                tasks.push_back({task.from, middle, task.depth + 1});
                continue;
            }
            for (const auto& root : roots(height, threshold)) {
                found.push_back({root, height});
            }
        }
        return found;
    }

    // The exact sign of the height at u, from the interval when it decides.
    [[nodiscard]] Sign signAt(double u, const BernsteinPolynomial& height) const {
        if (const auto sign = exact::certainSign(valueAt(height, u))) {
            return *sign;
        }
        return lineSign(m_line, exactPointAt(m_spline, u));
    }

    // A parameter where the height crosses zero in an outcome with opposite
    // signs at its ends, `before` at the lower one.
    [[nodiscard]] double crossingIn(const Outcome& outcome, Sign before, double speed) const {
        const double fine = (kLocated * m_spline.magnitude) / speed;
        const double reach = std::isfinite(fine) ? fine : 0.0;
        // A guess with opposite signs within reach on its two sides will do.
        const double guess = guessIn(outcome, before, reach);
        const double below = std::max(outcome.root.lower, guess - reach);
        const double above = std::min(outcome.root.upper, guess + reach);
        if ((below == outcome.root.lower || signAt(below, outcome.height) == before) &&
            (above == outcome.root.upper || opposite(before, signAt(above, outcome.height)))) {
            return guess;
        }
        const double width = 2.0 * reach;
        const auto root = narrowed(outcome.height, outcome.root, width);
        double lower = root.lower;
        double upper = root.upper;
        for (int i = 0; i < kMaxHalvings && upper - lower > width && splittable(lower, upper);
             ++i) {
            const double middle = lower + (0.5 * (upper - lower));
            const auto sign = signAt(middle, outcome.height);
            if (sign == Sign::zero) {
                return middle;
            }
            (sign == before ? lower : upper) = middle;
        }
        return lower + (0.5 * (upper - lower));
    }

    // The point of the line at the foot of C(u), rounded along the line but
    // exactly on it: S + t U / m, with t the rounded foot and m the largest
    // coordinate of U.
    [[nodiscard]] ExactPoint footAt(double u) const {
        const auto point = derivativesAt(m_spline, u, 0, SpanSide::after).front();
        const Point2 start = m_line.start;
        const double dx = m_line.end.x - start.x;
        const double dy = m_line.end.y - start.y;
        const double size = std::max(std::fabs(dx), std::fabs(dy));
        const double ux = dx / size;
        const double uy = dy / size;
        const double t = (((point.x.centre - start.x) * ux) + ((point.y.centre - start.y) * uy)) /
                         ((ux * ux) + (uy * uy));
        ExactPoint foot;
        foot.weight = Dyadic(size);
        foot.rational =
            plus(scaled(exactVector(start), foot.weight), scaled(alongOf(m_line), Dyadic(t)));
        return foot;
    }

private:
    // True when the height certainly has opposite signs at the two ends and is
    // certainly monotone between them, since its coefficients are.
    [[nodiscard]] static bool clearCrossing(const BernsteinPolynomial& height) {
        const auto coefficients = height.coefficients();
        const auto first = exact::certainSign(coefficients.front());
        const auto last = exact::certainSign(coefficients.back());
        if (!first || !last || !opposite(*first, *last)) {
            return false;
        }
        for (std::size_t i = 1; i < coefficients.size(); ++i) {
            if (exact::certainSign(coefficients[i] - coefficients[i - 1]) != last) {
                return false;
            }
        }
        return true;
    }

    // An approximate crossing in the interval of the outcome: Newton steps on
    // the centres of the coefficients, kept within a bracket and replaced by
    // its middle where they leave it. Not certified.
    [[nodiscard]] static double guessIn(const Outcome& outcome, Sign before, double reach) {
        const auto coefficients = outcome.height.coefficients();
        const double start = outcome.height.lower();
        const double length = outcome.height.upper() - start;
        const auto degree = static_cast<double>(outcome.height.degree());
        double lower = outcome.root.lower;
        double upper = outcome.root.upper;
        double guess = lower + (0.5 * (upper - lower));
        std::vector<double> values(coefficients.size());
        for (int i = 0; i < kGuessSteps && upper - lower > reach; ++i) {
            const double s = (guess - start) / length;
            std::ranges::transform(coefficients, values.begin(),
                                   [](const Interval& c) { return c.centre; });
            double slope = 0.0;
            for (std::size_t count = values.size() - 1; count > 0; --count) {
                slope = degree * (values[1] - values[0]) / length;
                for (std::size_t k = 0; k < count; ++k) {
                    values[k] = ((1.0 - s) * values[k]) + (s * values[k + 1]);
                }
            }
            const double value = values[0];
            ((value > 0.0) == (before == Sign::positive) ? lower : upper) = guess;
            const double next = guess - (value / slope);
            const double last = guess;
            guess = lower < next && next < upper ? next : lower + (0.5 * (upper - lower));
            if (std::fabs(guess - last) <= 0.125 * reach) {
                break;
            }
        }
        return guess;
    }

    [[nodiscard]] BernsteinPolynomial heightOn(std::span<const HomogeneousInterval> coefficients,
                                               double from, double to) const {
        const auto box = boxOfControls(coefficients);
        const bool finite = std::isfinite(box.minX) && std::isfinite(box.minY) &&
                            std::isfinite(box.maxX) && std::isfinite(box.maxY);
        const Point2 centre = finite ? Point2{(0.5 * box.minX) + (0.5 * box.maxX),
                                              (0.5 * box.minY) + (0.5 * box.maxY)}
                                     : Point2{};
        const auto base = exact::intervalOf(
            cross(alongOf(m_line), minus(exactVector(centre), exactVector(m_line.start))));
        std::vector<Interval> heights;
        heights.reserve(coefficients.size());
        for (const auto& c : coefficients) {
            const auto x = c.x - (exact::intervalOf(centre.x) * c.w);
            const auto y = c.y - (exact::intervalOf(centre.y) * c.w);
            heights.push_back(((m_x * y) - (m_y * x)) + (base * c.w));
        }
        return {from, to, std::move(heights)};
    }

    const SplineMeaning& m_spline;
    const LineMeaning& m_line;
    Interval m_x;
    Interval m_y;
    double m_length;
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

    void add(const LoopSides& loop, const LoopSide& side) {
        if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
            const auto first = signOf(side.first);
            const auto second = signOf(side.second);
            addLeg(side.first, first, side.second, second);
            if (opposite(first, second)) {
                cross(meet(Carrier{m_line}, Carrier{*line}).points[0].point, false);
            }
        } else if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
            addSpline(side, **spline);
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
        std::ranges::stable_sort(m_cuts, [this](const Flip& a, const Flip& b) {
            return compareAlong(m_host, a.cut.point, b.cut.point) == Sign::negative;
        });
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

    void cross(ExactPoint point, bool rounded) {
        m_cuts.push_back({{std::move(point), rounded}, true, true});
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
            cross(crossingOf(m_line, plain, other), false);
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
                    cross(point, false);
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

    void addSpline(const LoopSide& side, const SplineMeaning& spline) {
        const SplineHeight height(spline, m_line);
        Node last{side.first, signOf(side.first)};
        for (const auto& arc : side.arcs) {
            if (apart(m_line, arc.box)) {
                continue;
            }
            if (height.along(arc)) {
                // No height between the last node and the start of the arc is
                // zero, unless the last node is that start.
                step(last, Node{exactPointAt(spline, arc.from), Sign::zero});
                step(last, Node{exactPointAt(spline, arc.to), Sign::zero});
                continue;
            }
            for (const auto& outcome : height.outcomes(arc)) {
                step(last, nodeAt(spline, height, outcome, outcome.root.lower));
                const auto before = last.sign;
                auto next = nodeAt(spline, height, outcome, outcome.root.upper);
                if (opposite(before, next.sign)) {
                    cross(height.footAt(height.crossingIn(outcome, before, arc.speed)), true);
                }
                step(last, std::move(next));
            }
        }
        step(last, Node{side.second, signOf(side.second)});
    }

    // A node of a spline; the point is only needed, and set, at height zero.
    struct Node {
        ExactPoint point;
        Sign sign = Sign::zero;
    };

    static Node nodeAt(const SplineMeaning& spline, const SplineHeight& height,
                       const SplineHeight::Outcome& outcome, double u) {
        Node node;
        node.sign = height.signAt(u, outcome.height);
        if (node.sign == Sign::zero) {
            node.point = exactPointAt(spline, u);
        }
        return node;
    }

    // Two consecutive nodes of height zero are the same point or lie in one
    // stretch along the host or within its band: a node of height zero is an
    // end of the side or of an outcome, the outcomes hold every zero of the
    // closed arcs, so the outcome that follows starts at that same node.
    void step(Node& last, Node next) {
        addLeg(last.point, last.sign, next.point, next.sign);
        last = std::move(next);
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

    [[nodiscard]] std::array<Point2, 4> corners() const {
        return {{{around.minX, around.minY},
                 {around.maxX, around.minY},
                 {around.maxX, around.maxY},
                 {around.minX, around.maxY}}};
    }
};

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
    const auto corners = sample.corners();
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
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        ExactPoint centre;
        centre.rational = {circle->centerX, circle->centerY};
        centre.weight = circle->weight;
        return compareX(point, centre) == Sign::negative;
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

Passage passSpline(const Sample& sample, const SplineMeaning& spline, const LoopSide& side) {
    const auto belowAt = [&](std::size_t span, double u) {
        if (const auto known = approximationOf(sample.point)) {
            const auto point =
                blossom(spline, span,
                        std::vector<double>(static_cast<std::size_t>(spline.spline.degree), u), 0);
            if (const auto sign =
                    exact::certainSign(exact::quotient(point.y, point.w) - known->y)) {
                return *sign == Sign::positive;
            }
        }
        return sample.below(exactPointAt(spline, u));
    };

    struct Task {
        std::size_t span;
        double from;
        double to;
        Box box;
    };

    const double magnitude =
        std::max({spline.magnitude, std::fabs(sample.around.minX), std::fabs(sample.around.maxX),
                  std::fabs(sample.around.minY), std::fabs(sample.around.maxY)});
    const double least = kNearFraction * kRelativeSplineBand * magnitude;
    std::vector<Task> tasks;
    tasks.reserve(side.arcs.size());
    for (const auto& arc : side.arcs) {
        tasks.push_back({arc.span, arc.from, arc.to, arc.box});
    }
    bool odd = false;
    while (!tasks.empty()) {
        const auto task = tasks.back();
        tasks.pop_back();
        if (sample.misses(task.box)) {
            continue;
        }
        if (sample.leftOf(task.box)) {
            odd = odd != (belowAt(task.span, task.from) != belowAt(task.span, task.to));
            continue;
        }
        const double size = std::max(task.box.maxX - task.box.minX, task.box.maxY - task.box.minY);
        if (size <= least || !splittable(task.from, task.to)) {
            return Passage::near;
        }
        const double middle = task.from + (0.5 * (task.to - task.from));
        for (const auto& [from, to] : {std::pair{task.from, middle}, std::pair{middle, task.to}}) {
            tasks.push_back({task.span, from, to,
                             boxOfControls(stretchCoefficients(spline, task.span, from, to))});
        }
    }
    return passageOf(odd);
}

Passage passSide(const Sample& sample, const LoopSides& loop, const LoopSide& side) {
    const auto& firstVertex = loop.vertices[side.firstVertex()].point;
    const auto& secondVertex = loop.vertices[side.secondVertex()].point;
    if (sample.leftOf(side.box)) {
        return passageOf(sample.below(firstVertex) != sample.below(secondVertex));
    }
    Passage result = Passage::even;
    if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
        result = passLine(sample, *line, side);
    } else if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
        result = passSpline(sample, **spline, side);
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

Point2 centreOf(const Box& box) {
    return {(0.5 * box.minX) + (0.5 * box.maxX), (0.5 * box.minY) + (0.5 * box.maxY)};
}

bool share(const Box& a, const Box& b) {
    return a.minX <= b.maxX && b.minX <= a.maxX && a.minY <= b.maxY && b.minY <= a.maxY;
}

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

    [[nodiscard]] Bound boundOf(const CurveBound& bound) const {
        const auto* box = std::get_if<Box>(&bound);
        const auto point =
            box != nullptr ? exactPoint(centreOf(*box)) : std::get<ExactPoint>(bound);
        return {dot(minus(point.rational, scaled(m_start, point.weight)), m_along),
                dot(point.radical, m_along), point.radicand, point.weight};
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

    [[nodiscard]] Bound boundOf(const CurveBound& bound) const {
        if (const auto* root = std::get_if<EllipseParameter>(&bound)) {
            return directionOf(m_carrier, *root);
        }
        const auto* box = std::get_if<Box>(&bound);
        return directionOf(
            m_carrier, box != nullptr ? exactPoint(centreOf(*box)) : std::get<ExactPoint>(bound));
    }

    // A direction strictly inside the turn from a to b, or nothing when one of
    // them is dyadic and the other is the same direction: the centre of a box
    // may fall on the other bound. Near the middle of it lie the sum of the two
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
    for (std::size_t i = 0; i < m_sides.size(); ++i) {
        m_boxes[m_leaves + i] = loops[m_sides[i].loop].sides[m_sides[i].side].box;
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
            visit(m_sides[node - m_leaves]);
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
    visitSides(
        [&line](const Box& box) { return !apart(line, box); },
        [&](SideRef ref) { walk.add(m_loops[ref.loop], m_loops[ref.loop].sides[ref.side]); });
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
               [&](SideRef ref) {
                   const auto& loop = m_loops[ref.loop];
                   switch (passSide(asked, loop, loop.sides[ref.side])) {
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
    const auto* fromBox = std::get_if<Box>(&from);
    const auto* toBox = std::get_if<Box>(&to);
    if (!part.wholeTurn && fromBox != nullptr && toBox != nullptr && share(*fromBox, *toBox)) {
        return unknown;
    }
    const auto ask = [&](const ExactPoint& point) {
        for (const auto* bound : {fromBox, toBox}) {
            if (bound != nullptr && share(*bound, boxOfPoint(point))) {
                return unknown;
            }
        }
        return sampleAt(point);
    };
    if (const auto* line = std::get_if<LineMeaning>(&part.carrier)) {
        const LineChooser chooser(*line);
        return firstCertain(chooser, {{chooser.boundOf(from), chooser.boundOf(to)}}, ask);
    }
    const ArcChooser chooser(part.carrier);
    const auto first = chooser.boundOf(from);
    if (part.wholeTurn) {
        const auto opposite = ArcChooser::opposite(first);
        return firstCertain(chooser, {{first, opposite}, {opposite, first}}, ask);
    }
    return firstCertain(chooser, {{first, chooser.boundOf(to)}}, ask);
}

}  // namespace solid_space::geom2d::detail

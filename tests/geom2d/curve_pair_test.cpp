// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of the certified solver of two curves (stage 0.4, package PS4).
// The test curves are written here with the intervals of exact/interval.hpp
// (segments, parabolas, cubics, Bezier cubics, circles in rational form), and
// every expected value is computed apart: the data are built so that the
// exact solutions are dyadic numbers known in advance (roots chosen first,
// crossings placed first), or, where they are not, they come from a closed
// formula; never from running the code under test.

#include "curve_pair.hpp"

#include "exact/interval.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::detail::CurveEnclosure;
using solid_space::geom2d::detail::CurvePairOptions;
using solid_space::geom2d::detail::IntervalPoint;
using solid_space::geom2d::detail::PairCurve;
using solid_space::geom2d::detail::PairOutcome;
using solid_space::geom2d::detail::PairOutcomeKind;
using solid_space::geom2d::detail::ParameterBox;
using solid_space::geom2d::detail::ParameterRange;
using solid_space::geom2d::detail::solveCurvePair;
using solid_space::geom2d::detail::UnresolvedReason;
using solid_space::geom2d::exact::Interval;
using solid_space::geom2d::exact::intervalOf;
using solid_space::geom2d::exact::quotient;
using solid_space::geom2d::exact::unknownInterval;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// A curve as a formula on an interval parameter: with the intervals read as
// sets, the formula on an interval that holds [a, b] holds every point and
// derivative on [a, b].
using Formula = std::function<CurveEnclosure(const Interval&)>;

// An interval that holds [lower, upper]: the rounded difference is within
// half a spacing of the exact one, and the next double up is above it.
Interval spanOf(double lower, double upper) {
    const double centre = (0.5 * lower) + (0.5 * upper);
    const double radius = std::nextafter(std::max(upper - centre, centre - lower), kInfinity);
    return Interval{centre, radius};
}

Interval constant(double value) {
    return intervalOf(value);
}

// A double at most (at least) every value of an interval: the double next to
// the rounded end, which is within half a spacing of the exact end.
double below(const Interval& value) {
    return std::nextafter(value.centre - value.radius, -kInfinity);
}

double above(const Interval& value) {
    return std::nextafter(value.centre + value.radius, kInfinity);
}

// An interval of t^2 for every t of value, which is never negative: the
// product t * t of interval.hpp does not know that its two factors are the
// same number, and a square around zero would reach below it (then 1 + t^2
// could reach zero, where no quotient is possible).
Interval squareOf(const Interval& value) {
    const Interval size = intervalOf(std::fabs(value.centre));
    const Interval spread = intervalOf(value.radius);
    const Interval far = size + spread;
    const double upper = above(far * far);
    double lower = 0.0;
    if (std::fabs(value.centre) > value.radius) {
        const Interval near = size - spread;
        lower = std::max(0.0, below(near * near));
    }
    return spanOf(lower, upper);
}

PairCurve curveOf(double start, double end, const Formula& formula, double lowerLimit,
                  double upperLimit) {
    PairCurve curve;
    curve.start = start;
    curve.end = end;
    curve.lowerLimit = lowerLimit;
    curve.upperLimit = upperLimit;
    curve.enclose = [formula](ParameterRange range) {
        return formula(spanOf(range.lower, range.upper));
    };
    curve.evaluate = [formula](double parameter) {
        return formula(intervalOf(parameter));
    };
    return curve;
}

PairCurve curveOf(double start, double end, const Formula& formula) {
    return curveOf(start, end, formula, start, end);
}

// The segment from (x0, y0) to (x1, y1), t in [0, 1] (the formula is the line).
Formula segment(double x0, double y0, double x1, double y1) {
    return [=](const Interval& t) {
        const Interval dx = constant(x1) - constant(x0);
        const Interval dy = constant(y1) - constant(y0);
        return CurveEnclosure{IntervalPoint{constant(x0) + (t * dx), constant(y0) + (t * dy)},
                              IntervalPoint{dx, dy}};
    };
}

// (t, a t^2 + b t + c).
Formula parabola(double a, double b, double c) {
    return [=](const Interval& t) {
        const Interval y = (((constant(a) * t) + constant(b)) * t) + constant(c);
        const Interval dy = (constant(2.0 * a) * t) + constant(b);
        return CurveEnclosure{IntervalPoint{t, y}, IntervalPoint{constant(1.0), dy}};
    };
}

// (t, t^3).
Formula cubicGraph() {
    return [](const Interval& t) {
        return CurveEnclosure{IntervalPoint{t, t * t * t},
                              IntervalPoint{constant(1.0), constant(3.0) * t * t}};
    };
}

// The Bezier cubic with control points (x[i], y[i]), by de Casteljau on
// intervals; the derivative is 3 times the quadratic of the differences.
Formula bezierCubic(std::array<double, 4> x, std::array<double, 4> y) {
    return [=](const Interval& t) {
        const Interval u = constant(1.0) - t;
        const auto value = [&](const std::array<double, 4>& c) {
            std::array<Interval, 4> level{constant(c[0]), constant(c[1]), constant(c[2]),
                                          constant(c[3])};
            for (std::size_t n = 3; n > 0; --n) {
                for (std::size_t i = 0; i < n; ++i) {
                    level.at(i) = (u * level.at(i)) + (t * level.at(i + 1));
                }
            }
            return level[0];
        };
        const auto slope = [&](const std::array<double, 4>& c) {
            const Interval d0 = constant(c[1]) - constant(c[0]);
            const Interval d1 = constant(c[2]) - constant(c[1]);
            const Interval d2 = constant(c[3]) - constant(c[2]);
            const Interval e0 = (u * d0) + (t * d1);
            const Interval e1 = (u * d1) + (t * d2);
            return constant(3.0) * ((u * e0) + (t * e1));
        };
        return CurveEnclosure{IntervalPoint{value(x), value(y)}, IntervalPoint{slope(x), slope(y)}};
    };
}

// The circle of centre (cx, cy) and radius r in rational form, through the
// parameter phi(s) given as an interval with its derivative:
//     (cx + r (1 - p^2) / (1 + p^2), cy + r 2 p / (1 + p^2)), p = phi(s);
// t in [-1, 1] covers the right half, p = 0 at (cx + r, cy).
Formula circleThrough(double cx, double cy, double r,
                      const std::function<std::pair<Interval, Interval>(const Interval&)>& phi) {
    return [=](const Interval& s) {
        const auto [p, dp] = phi(s);
        const Interval one = constant(1.0);
        const Interval square = squareOf(p);
        const Interval denominator = one + square;
        const Interval x = constant(cx) + (constant(r) * quotient(one - square, denominator));
        const Interval y = constant(cy) + (constant(r) * quotient(constant(2.0) * p, denominator));
        const Interval denominatorSquared = denominator * denominator;
        const Interval dx = constant(r) * quotient(constant(-4.0) * p, denominatorSquared) * dp;
        const Interval dy =
            constant(r) * quotient(constant(2.0) * (one - square), denominatorSquared) * dp;
        return CurveEnclosure{IntervalPoint{x, y}, IntervalPoint{dx, dy}};
    };
}

Formula circle(double cx, double cy, double r) {
    return circleThrough(cx, cy, r, [](const Interval& s) { return std::pair{s, constant(1.0)}; });
}

// (t^2 - a^2, t (t^2 - a^2)): a nodal cubic, whose only self-intersection is
// at t = -a and t = a (C(t) = C(s) with t != s forces s = -t, then t = +-a).
Formula nodalCubic(double a) {
    return [=](const Interval& t) {
        const Interval square = t * t;
        const Interval x = square - constant(a * a);
        return CurveEnclosure{
            IntervalPoint{x, t * x},
            IntervalPoint{constant(2.0) * t, (constant(3.0) * square) - constant(a * a)}};
    };
}

CurvePairOptions optionsWith(double threshold, double minimumStretch = 0.1,
                             bool sameCurve = false) {
    CurvePairOptions options;
    options.threshold = threshold;
    options.minimumStretch = minimumStretch;
    options.sameCurve = sameCurve;
    return options;
}

bool holds(const ParameterRange& range, double value) {
    return range.lower <= value && value <= range.upper;
}

bool holds(const ParameterBox& box, double t, double s) {
    return holds(box.first, t) && holds(box.second, s);
}

// The rectangles of an outcome.
std::vector<ParameterBox> rectanglesOf(const PairOutcome& outcome) {
    if (outcome.kind == PairOutcomeKind::nearStretch) {
        return outcome.zones;
    }
    return {outcome.box};
}

// Whether the pair of parameters lies in some outcome.
bool inSomeOutcome(const std::vector<PairOutcome>& outcomes, double t, double s) {
    return std::any_of(outcomes.begin(), outcomes.end(), [&](const PairOutcome& outcome) {
        const auto rectangles = rectanglesOf(outcome);
        return std::any_of(rectangles.begin(), rectangles.end(),
                           [&](const ParameterBox& box) { return holds(box, t, s); });
    });
}

std::size_t countKind(const std::vector<PairOutcome>& outcomes, PairOutcomeKind kind) {
    return static_cast<std::size_t>(std::count_if(
        outcomes.begin(), outcomes.end(), [kind](const PairOutcome& o) { return o.kind == kind; }));
}

bool isNearKind(const PairOutcome& outcome) {
    return outcome.kind == PairOutcomeKind::nearZone ||
           outcome.kind == PairOutcomeKind::nearStretch;
}

bool interiorsMeet(const ParameterBox& a, const ParameterBox& b) {
    return a.first.lower < b.first.upper && b.first.lower < a.first.upper &&
           a.second.lower < b.second.upper && b.second.lower < a.second.upper;
}

bool touches(const ParameterBox& a, const ParameterBox& b) {
    return a.first.lower <= b.first.upper && b.first.lower <= a.first.upper &&
           a.second.lower <= b.second.upper && b.second.lower <= a.second.upper;
}

// The structural properties of every result (curve_pair.hpp, "The order"):
// the leading boxes in order, the rectangles of different outcomes with
// disjoint interiors, the zones of different near groups apart, and the
// fields that each kind fills.
void expectWellFormed(const std::vector<PairOutcome>& outcomes) {
    for (std::size_t i = 1; i < outcomes.size(); ++i) {
        const ParameterBox& a = outcomes[i - 1].box;
        const ParameterBox& b = outcomes[i].box;
        EXPECT_TRUE(a.first.lower < b.first.lower ||
                    (a.first.lower == b.first.lower && a.second.lower <= b.second.lower))
            << "outcomes " << i - 1 << " and " << i << " out of order";
    }
    std::size_t groups = 0;
    for (std::size_t i = 0; i < outcomes.size(); ++i) {
        const PairOutcome& outcome = outcomes[i];
        EXPECT_LE(outcome.box.first.lower, outcome.box.first.upper);
        EXPECT_LE(outcome.box.second.lower, outcome.box.second.upper);
        EXPECT_EQ(outcome.reason == UnresolvedReason::none,
                  outcome.kind != PairOutcomeKind::unresolved);
        if (outcome.kind == PairOutcomeKind::nearStretch) {
            ASSERT_FALSE(outcome.zones.empty());
            EXPECT_EQ(outcome.box.first.lower, outcome.zones.front().first.lower);
        } else {
            EXPECT_TRUE(outcome.zones.empty());
        }
        if (outcome.kind == PairOutcomeKind::crossing) {
            EXPECT_LE(outcome.isolation.first.lower, outcome.box.first.lower);
            EXPECT_GE(outcome.isolation.first.upper, outcome.box.first.upper);
            EXPECT_LE(outcome.isolation.second.lower, outcome.box.second.lower);
            EXPECT_GE(outcome.isolation.second.upper, outcome.box.second.upper);
        }
        if (isNearKind(outcome)) {
            EXPECT_LE(outcome.group, groups);
            groups = std::max(groups, outcome.group + 1);
        }
        for (std::size_t j = i + 1; j < outcomes.size(); ++j) {
            const PairOutcome& other = outcomes[j];
            for (const ParameterBox& a : rectanglesOf(outcome)) {
                for (const ParameterBox& b : rectanglesOf(other)) {
                    EXPECT_FALSE(interiorsMeet(a, b))
                        << "outcomes " << i << " and " << j << " overlap";
                    if (isNearKind(outcome) && isNearKind(other) && outcome.group != other.group) {
                        EXPECT_FALSE(touches(a, b))
                            << "groups of outcomes " << i << " and " << j << " touch";
                    }
                }
            }
        }
    }
}

// The distance from a point to the segment from (x0, y0) to (x1, y1), in
// double: a check computed apart, with its own rounding far below the
// thresholds of the tests.
double distanceToSegment(double px, double py, double x0, double y0, double x1, double y1) {
    const double vx = x1 - x0;
    const double vy = y1 - y0;
    const double length = (vx * vx) + (vy * vy);
    double lambda = length > 0.0 ? (((px - x0) * vx) + ((py - y0) * vy)) / length : 0.0;
    lambda = std::clamp(lambda, 0.0, 1.0);
    return std::hypot(px - (x0 + (lambda * vx)), py - (y0 + (lambda * vy)));
}

// The centre of the point of a formula at a parameter (a sample, for the
// checks computed apart: its error is that of a few roundings).
std::pair<double, double> sample(const Formula& formula, double parameter) {
    const CurveEnclosure value = formula(intervalOf(parameter));
    return {value.point.x.centre, value.point.y.centre};
}

// Every zone of every near outcome is certified: points sampled on each piece
// lie within the threshold of the other curve, whose distance is given apart.
void expectNearCertified(const std::vector<PairOutcome>& outcomes, const Formula& first,
                         const std::function<double(double, double)>& distanceToSecond,
                         const Formula& second,
                         const std::function<double(double, double)>& distanceToFirst,
                         double threshold) {
    constexpr int kSamples = 8;
    // The sampled points carry the roundings of a few operations on numbers
    // of size about 1.
    const double margin = threshold + 1e-12;
    for (const PairOutcome& outcome : outcomes) {
        if (!isNearKind(outcome)) {
            continue;
        }
        for (const ParameterBox& zone : rectanglesOf(outcome)) {
            for (int k = 0; k <= kSamples; ++k) {
                const double fraction = static_cast<double>(k) / kSamples;
                const double t =
                    zone.first.lower + (fraction * (zone.first.upper - zone.first.lower));
                const double s =
                    zone.second.lower + (fraction * (zone.second.upper - zone.second.lower));
                const auto [x1, y1] =
                    sample(first, std::clamp(t, zone.first.lower, zone.first.upper));
                const auto [x2, y2] =
                    sample(second, std::clamp(s, zone.second.lower, zone.second.upper));
                EXPECT_LT(distanceToSecond(x1, y1), margin) << "first curve at t = " << t;
                EXPECT_LT(distanceToFirst(x2, y2), margin) << "second curve at s = " << s;
            }
        }
    }
}

// --- Clean crossings ---------------------------------------------------------

TEST(CurvePair, SegmentsCrossingAtTheMiddleGiveOneCrossing) {
    // (0, 0)-(2, 2) and (0, 2)-(2, 0) cross at (1, 1), t = s = 1/2: the edge of
    // the first division of both parameters.
    const Formula a = segment(0.0, 0.0, 2.0, 2.0);
    const Formula b = segment(0.0, 2.0, 2.0, 0.0);
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, 0.5, 0.5));
    EXPECT_TRUE(holds(outcomes[0].isolation, 0.5, 0.5));
}

TEST(CurvePair, SegmentsCrossingAtABreakGiveOneCrossing) {
    // The same crossing, with a break of each curve at 1/2 (and limits around
    // the breaks, where the formulas are the same lines).
    PairCurve first = curveOf(0.0, 1.0, segment(0.0, 0.0, 2.0, 2.0));
    PairCurve second = curveOf(0.0, 1.0, segment(0.0, 2.0, 2.0, 0.0));
    first.breaks = {0.5};
    second.breaks = {0.25, 0.5};
    const auto outcomes = solveCurvePair(first, second, optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, 0.5, 0.5));
}

TEST(CurvePair, SegmentsCrossingElsewhere) {
    // (0, 0)-(8, 0) and (3, -1)-(3, 3): t = 3/8, s = 1/4.
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, segment(0.0, 0.0, 8.0, 0.0)),
                       curveOf(0.0, 1.0, segment(3.0, -1.0, 3.0, 3.0)), optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, 0.375, 0.25));
    // The box is narrow: a few roundings wide.
    EXPECT_LT(outcomes[0].box.first.upper - outcomes[0].box.first.lower, 1e-12);
    EXPECT_LT(outcomes[0].box.second.upper - outcomes[0].box.second.lower, 1e-12);
}

TEST(CurvePair, ParabolaMeetsALineTwice) {
    // (t, t^2) and the line y = 1/4 from x = -1 to x = 3, x = -1 + 4 s:
    // t = -1/2 (s = 1/8) and t = 1/2 (s = 3/8).
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, parabola(1.0, 0.0, 0.0)),
                       curveOf(0.0, 1.0, segment(-1.0, 0.25, 3.0, 0.25)), optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 2U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_EQ(outcomes[1].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, -0.5, 0.125));
    EXPECT_TRUE(holds(outcomes[1].box, 0.5, 0.375));
}

TEST(CurvePair, BezierCubicMeetsALineThreeTimes) {
    // x = 3 t (controls 0, 1, 2, 3); y with Bernstein coefficients
    // (-18, 26, -26, 18) is 3 * 64 (t - 1/4)(t - 1/2)(t - 3/4): its power
    // coefficients are (-18, 132, -288, 192), and b1 = a0 + a1 / 3,
    // b2 = a0 + 2 a1 / 3 + a2 / 3, b3 = a0 + a1 + a2 + a3. The line y = 0
    // from (0, 0) to (4, 0): s = 3 t / 4.
    const Formula cubic = bezierCubic({0.0, 1.0, 2.0, 3.0}, {-18.0, 26.0, -26.0, 18.0});
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, cubic), curveOf(0.0, 1.0, segment(0.0, 0.0, 4.0, 0.0)),
                       optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 3U);
    const std::array<double, 3> roots{0.25, 0.5, 0.75};
    for (std::size_t i = 0; i < roots.size(); ++i) {
        const double root = roots.at(i);
        EXPECT_EQ(outcomes[i].kind, PairOutcomeKind::crossing);
        EXPECT_TRUE(holds(outcomes[i].box, root, 0.75 * root)) << "root " << root;
    }
}

TEST(CurvePair, TwoBezierCubicsCross) {
    // The cubic above and its mirror y -> -y: they meet where y = 0, at
    // t = s = 1/4, 1/2 and 3/4 (x = 3 t on both).
    const Formula cubic = bezierCubic({0.0, 1.0, 2.0, 3.0}, {-18.0, 26.0, -26.0, 18.0});
    const Formula mirror = bezierCubic({0.0, 1.0, 2.0, 3.0}, {18.0, -26.0, 26.0, -18.0});
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, cubic), curveOf(0.0, 1.0, mirror), optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 3U);
    for (const double root : {0.25, 0.5, 0.75}) {
        EXPECT_EQ(std::count_if(outcomes.begin(), outcomes.end(),
                                [root](const PairOutcome& o) {
                                    return o.kind == PairOutcomeKind::crossing &&
                                           holds(o.box, root, root);
                                }),
                  1)
            << "root " << root;
    }
}

TEST(CurvePair, CircleMeetsALine) {
    // The circle of radius 5 at the origin, rational: at t = +-1/2 it passes
    // through (3, +-4) (5 (3/4) / (5/4) = 3, 5 / (5/4) = 4). The segment
    // (3, -8)-(3, 8): y = -8 + 16 s, s = 1/4 and 3/4.
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, circle(0.0, 0.0, 5.0)),
                       curveOf(0.0, 1.0, segment(3.0, -8.0, 3.0, 8.0)), optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 2U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_EQ(outcomes[1].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, -0.5, 0.25));
    EXPECT_TRUE(holds(outcomes[1].box, 0.5, 0.75));
}

TEST(CurvePair, CrossingAtTheEndOfADomain) {
    // (0, 0)-(2, 2), t in [0, 1], meets (0, 4)-(4, 0) at (2, 2): t = 1, the
    // end of its domain, and s = 1/2.
    const Formula a = segment(0.0, 0.0, 2.0, 2.0);
    const Formula b = segment(0.0, 4.0, 4.0, 0.0);
    // Evaluable beyond the end: a certified crossing.
    const auto extended =
        solveCurvePair(curveOf(0.0, 1.0, a, -1.0, 2.0), curveOf(0.0, 1.0, b), optionsWith(1e-9));
    expectWellFormed(extended);
    ASSERT_EQ(extended.size(), 1U);
    EXPECT_EQ(extended[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(extended[0].box, 1.0, 0.5));
    // At the start of both domains: (0, 0)-(2, 2) and (0, 0)-(2, -2), t = s = 0.
    const auto atStart = solveCurvePair(curveOf(0.0, 1.0, a, -1.0, 2.0),
                                        curveOf(0.0, 1.0, segment(0.0, 0.0, 2.0, -2.0), -1.0, 2.0),
                                        optionsWith(1e-9));
    expectWellFormed(atStart);
    ASSERT_EQ(atStart.size(), 1U);
    EXPECT_EQ(atStart[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(atStart[0].box, 0.0, 0.0));
    // Limits equal to the domain: the Krawczyk test cannot reach beyond the
    // end, and the solution is in a near outcome instead.
    const auto limited =
        solveCurvePair(curveOf(0.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(1e-9));
    expectWellFormed(limited);
    EXPECT_EQ(countKind(limited, PairOutcomeKind::crossing), 0U);
    EXPECT_TRUE(inSomeOutcome(limited, 1.0, 0.5));
}

TEST(CurvePair, CrossingJustBeyondTheEndIsNotReported) {
    // (0, 0)-(2, 2) meets (0, 5)-(5, 0) at (2.5, 2.5), t = 5/4: beyond [0, 1],
    // within the limits. Nothing is reported.
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, segment(0.0, 0.0, 2.0, 2.0), -1.0, 2.0),
                       curveOf(0.0, 1.0, segment(0.0, 5.0, 5.0, 0.0)), optionsWith(1e-9));
    expectWellFormed(outcomes);
    EXPECT_TRUE(outcomes.empty());
}

TEST(CurvePair, FarApartGiveNothing) {
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, circle(0.0, 0.0, 1.0)),
                       curveOf(0.0, 1.0, segment(3.0, -1.0, 3.0, 1.0)), optionsWith(1e-9));
    EXPECT_TRUE(outcomes.empty());
}

// --- Near zones ----------------------------------------------------------------

double distanceToUnitCircle(double x, double y) {
    return std::fabs(std::hypot(x, y) - 1.0);
}

TEST(CurvePair, TangencyGivesNearZones) {
    // The unit circle and the line x = 1, (1, -1)-(1, 1): tangent at (1, 0),
    // t = 0 and s = 1/2. The curves are within 1e-6 of each other for
    // |t| below about 1e-3: a short group, below the minimum stretch.
    constexpr double kThreshold = 1e-6;
    const Formula a = circle(0.0, 0.0, 1.0);
    const Formula b = segment(1.0, -1.0, 1.0, 1.0);
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(kThreshold));
    expectWellFormed(outcomes);
    ASSERT_FALSE(outcomes.empty());
    for (const PairOutcome& outcome : outcomes) {
        EXPECT_EQ(outcome.kind, PairOutcomeKind::nearZone);
        EXPECT_EQ(outcome.group, 0U);
    }
    EXPECT_TRUE(inSomeOutcome(outcomes, 0.0, 0.5));
    expectNearCertified(
        outcomes, a,
        [](double x, double y) { return distanceToSegment(x, y, 1.0, -1.0, 1.0, 1.0); }, b,
        distanceToUnitCircle, kThreshold);
}

TEST(CurvePair, GrazingCrossingGivesNearZones) {
    // (t, t^3) crosses y = 0, (-1, 0)-(1, 0), at the origin with the same
    // tangent: t = 0, s = 1/2. The Jacobian is singular there.
    constexpr double kThreshold = 1e-6;
    const Formula a = cubicGraph();
    const Formula b = segment(-1.0, 0.0, 1.0, 0.0);
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(kThreshold));
    expectWellFormed(outcomes);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::crossing), 0U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::unresolved), 0U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::nearStretch), 0U);
    EXPECT_TRUE(inSomeOutcome(outcomes, 0.0, 0.5));
    expectNearCertified(
        outcomes, a,
        [](double x, double y) { return distanceToSegment(x, y, -1.0, 0.0, 1.0, 0.0); }, b,
        [](double x, double y) {
            // The distance to (t, t^3) from a point on y = 0 near the origin
            // is at most |x^3| (the vertical gap).
            return std::fabs(x * x * x) + std::fabs(y);
        },
        kThreshold);
}

TEST(CurvePair, TwoCrossingsCloserThanTheThreshold) {
    // (t, t^2 - e^2), e = 2^-30, crosses y = 0, (-1, 0)-(1, 0), at t = -e and
    // t = e (s = (1 -+ e) / 2), 2^-29 apart, far below the threshold.
    constexpr double kThreshold = 1e-6;
    constexpr double kGap = 0x1p-30;
    const Formula a = parabola(1.0, 0.0, -kGap * kGap);
    const Formula b = segment(-1.0, 0.0, 1.0, 0.0);
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(kThreshold));
    expectWellFormed(outcomes);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::crossing), 0U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::nearStretch), 0U);
    EXPECT_TRUE(inSomeOutcome(outcomes, -kGap, 0.5 * (1.0 - kGap)));
    EXPECT_TRUE(inSomeOutcome(outcomes, kGap, 0.5 * (1.0 + kGap)));
    expectNearCertified(
        outcomes, a,
        [](double x, double y) { return distanceToSegment(x, y, -1.0, 0.0, 1.0, 0.0); }, b,
        [](double x, double y) { return std::fabs((x * x) - (kGap * kGap)) + std::fabs(y); },
        kThreshold);
}

// --- Near stretches ------------------------------------------------------------

TEST(CurvePair, SegmentsWithASharedStretch) {
    // (0, 0)-(2, 0), x = 2 t, and (1, 0)-(5, 0), x = 1 + 4 s: they share
    // x in [1, 2], t in [1/2, 1] with s = (2 t - 1) / 4, so s in [0, 1/4].
    constexpr double kThreshold = 1e-9;
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, segment(0.0, 0.0, 2.0, 0.0)),
                       curveOf(0.0, 1.0, segment(1.0, 0.0, 5.0, 0.0)), optionsWith(kThreshold));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    const PairOutcome& stretch = outcomes[0];
    ASSERT_EQ(stretch.kind, PairOutcomeKind::nearStretch);
    // The ends: the zones where the chain starts and ends hold the ends of the
    // shared stretch, and reach beyond them by less than the threshold.
    EXPECT_TRUE(holds(stretch.box, 0.5, 0.0));
    EXPECT_GT(stretch.box.first.lower, 0.5 - kThreshold);
    EXPECT_TRUE(holds(stretch.last, 1.0, 0.25));
    EXPECT_LT(stretch.last.second.upper, 0.25 + kThreshold);
    for (int k = 0; k <= 64; ++k) {
        const double t = 0.5 + (k / 128.0);
        EXPECT_TRUE(inSomeOutcome(outcomes, t, ((2.0 * t) - 1.0) / 4.0)) << "t = " << t;
    }
}

TEST(CurvePair, ArcsWithASharedStretch) {
    // The unit circle on t in [-1, 1/2], and the same circle through
    // p = (s + s^2) / 2, s in [0, 1] (p from 0 to 1, a parametrization that
    // does not match the first one). They share the arc of p in [0, 1/2]: on
    // the first curve t in [0, 1/2], on the second s from 0 to
    // (sqrt(5) - 1) / 2, where (s + s^2) / 2 = 1/2.
    constexpr double kThreshold = 1e-6;
    const Formula a = circle(0.0, 0.0, 1.0);
    const Formula b = circleThrough(0.0, 0.0, 1.0, [](const Interval& s) {
        const Interval half = constant(0.5);
        return std::pair{half * (s + (s * s)), half + s};
    });
    const auto outcomes =
        solveCurvePair(curveOf(-1.0, 0.5, a), curveOf(0.0, 1.0, b), optionsWith(kThreshold));
    expectWellFormed(outcomes);
    ASSERT_EQ(countKind(outcomes, PairOutcomeKind::nearStretch), 1U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::crossing), 0U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::unresolved), 0U);
    const auto stretch = std::find_if(outcomes.begin(), outcomes.end(), [](const PairOutcome& o) {
        return o.kind == PairOutcomeKind::nearStretch;
    });
    // The ends, within 1e-3 (a zone is about sqrt(threshold) long).
    const double end = (std::sqrt(5.0) - 1.0) / 2.0;
    EXPECT_NEAR(stretch->box.first.lower, 0.0, 1e-3);
    EXPECT_NEAR(stretch->box.second.lower, 0.0, 1e-3);
    EXPECT_NEAR(stretch->last.first.upper, 0.5, 1e-3);
    EXPECT_NEAR(stretch->last.second.upper, end, 1e-3);
    // Every exact common point is in an outcome: p in [0, 1/2], t = p and s
    // the root of s^2 + s - 2 p = 0.
    for (int k = 0; k <= 32; ++k) {
        const double p = k / 64.0;
        const double s = (std::sqrt(1.0 + (8.0 * p)) - 1.0) / 2.0;
        // s is rounded: look for it within a few roundings.
        const bool found = inSomeOutcome(outcomes, p, s) ||
                           inSomeOutcome(outcomes, p, std::nextafter(s, 0.0)) ||
                           inSomeOutcome(outcomes, p, std::nextafter(s, 1.0));
        EXPECT_TRUE(found) << "p = " << p;
    }
    expectNearCertified(outcomes, a, distanceToUnitCircle, b, distanceToUnitCircle, kThreshold);
}

TEST(CurvePair, CurvesWithinTheThresholdWithoutTouching) {
    constexpr double kThreshold = 1e-6;
    // Two parallel segments kThreshold / 2 apart: one stretch over the whole
    // of both.
    const auto parallel =
        solveCurvePair(curveOf(0.0, 1.0, segment(0.0, 0.0, 1.0, 0.0)),
                       curveOf(0.0, 1.0, segment(0.0, kThreshold / 2.0, 1.0, kThreshold / 2.0)),
                       optionsWith(kThreshold));
    expectWellFormed(parallel);
    ASSERT_EQ(parallel.size(), 1U);
    EXPECT_EQ(parallel[0].kind, PairOutcomeKind::nearStretch);
    EXPECT_TRUE(holds(parallel[0].box, 0.0, 0.0));
    EXPECT_TRUE(holds(parallel[0].last, 1.0, 1.0));
    // Two concentric arcs, radii 1 and 1 + kThreshold / 2.
    constexpr double kOuter = 1.0 + (kThreshold / 2.0);
    const Formula inner = circle(0.0, 0.0, 1.0);
    const Formula outer = circle(0.0, 0.0, kOuter);
    const auto arcs = solveCurvePair(curveOf(-0.5, 0.5, inner), curveOf(-0.5, 0.5, outer),
                                     optionsWith(kThreshold));
    expectWellFormed(arcs);
    EXPECT_EQ(countKind(arcs, PairOutcomeKind::crossing), 0U);
    EXPECT_EQ(countKind(arcs, PairOutcomeKind::unresolved), 0U);
    ASSERT_EQ(countKind(arcs, PairOutcomeKind::nearStretch), 1U);
    const auto stretch = std::find_if(arcs.begin(), arcs.end(), [](const PairOutcome& o) {
        return o.kind == PairOutcomeKind::nearStretch;
    });
    EXPECT_NEAR(stretch->box.first.lower, -0.5, 1e-3);
    EXPECT_NEAR(stretch->last.first.upper, 0.5, 1e-3);
    expectNearCertified(
        arcs, inner, [](double x, double y) { return std::fabs(std::hypot(x, y) - kOuter); }, outer,
        distanceToUnitCircle, kThreshold);
}

// --- The same curve twice ----------------------------------------------------

TEST(CurvePair, LoopAgainstItself) {
    // (t^2 - 1, t (t^2 - 1)), t in [-2, 2]: one self-intersection, t = -1 and
    // s = 1, at the origin; nothing on the diagonal.
    const PairCurve curve = curveOf(-2.0, 2.0, nodalCubic(1.0));
    const auto outcomes = solveCurvePair(curve, curve, optionsWith(1e-9, 0.1, true));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, -1.0, 1.0));
    EXPECT_LT(outcomes[0].isolation.first.upper, outcomes[0].isolation.second.lower);
}

TEST(CurvePair, SmallLoopNearTheDiagonal) {
    // The same with a = 2^-10: the parameters of the self-intersection,
    // -2^-10 and 2^-10, are close, in cells that touch the diagonal at first.
    constexpr double kA = 0x1p-10;
    const PairCurve curve = curveOf(-1.0, 1.0, nodalCubic(kA));
    const auto outcomes = solveCurvePair(curve, curve, optionsWith(1e-12, 0.1, true));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, -kA, kA));
}

TEST(CurvePair, InjectiveCurveAgainstItselfGivesNothing) {
    const PairCurve parabolaCurve = curveOf(-1.0, 1.0, parabola(1.0, 0.0, 0.0));
    EXPECT_TRUE(solveCurvePair(parabolaCurve, parabolaCurve, optionsWith(1e-9, 0.1, true)).empty());
    // With breaks, and a circle (an arc of a half turn).
    PairCurve arc = curveOf(-1.0, 1.0, circle(0.0, 0.0, 1.0));
    arc.breaks = {-0.5, 0.0, 0.25};
    EXPECT_TRUE(solveCurvePair(arc, arc, optionsWith(1e-9, 0.1, true)).empty());
}

TEST(CurvePair, HairpinAgainstItself) {
    // The Bezier cubic (0, 0), (1, 0), (1, d), (0, d) turns back on itself:
    // y = d t^2 (3 - 2 t), from 0 to d, so its two branches stay within d of
    // each other, d = a quarter of the threshold; it has no self-intersection
    // (x = 3 t (1 - t) is the same at t and 1 - t, where y differs). Near
    // outcomes pair the two branches, nothing on the diagonal, no crossing.
    constexpr double kThreshold = 1e-3;
    constexpr double kWidth = kThreshold / 4.0;
    const Formula hairpin = bezierCubic({0.0, 1.0, 1.0, 0.0}, {0.0, 0.0, kWidth, kWidth});
    const PairCurve curve = curveOf(0.0, 1.0, hairpin);
    const auto outcomes = solveCurvePair(curve, curve, optionsWith(kThreshold, 0.1, true));
    expectWellFormed(outcomes);
    ASSERT_FALSE(outcomes.empty());
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::crossing), 0U);
    EXPECT_EQ(countKind(outcomes, PairOutcomeKind::unresolved), 0U);
    // Each zone lies above the diagonal, and its points of the first interval
    // lie within the threshold of the curve beyond the halfway point between
    // the two intervals (the distance computed apart, on dense samples, which
    // overestimate it by at most half their spacing along the curve, below
    // 2e-4; the curve is less than 2 long).
    constexpr int kDense = 5000;
    for (const PairOutcome& outcome : outcomes) {
        for (const ParameterBox& zone : rectanglesOf(outcome)) {
            EXPECT_LT(zone.first.upper, zone.second.lower);
            const double halfway = 0.5 * (zone.first.upper + zone.second.lower);
            for (const double t : {zone.first.lower, zone.first.upper}) {
                const auto [x, y] = sample(hairpin, t);
                double nearest = kInfinity;
                for (int k = 0; k <= kDense; ++k) {
                    const double sigma = halfway + ((1.0 - halfway) * k / kDense);
                    const auto [u, v] = sample(hairpin, sigma);
                    nearest = std::min(nearest, std::hypot(x - u, y - v));
                }
                EXPECT_LT(nearest, kThreshold + 2e-4) << "t = " << t;
            }
        }
    }
}

// --- The end -----------------------------------------------------------------

TEST(CurvePair, InfiniteEnvelopesGiveUnresolvedCells) {
    const Formula nothing = [](const Interval&) {
        return CurveEnclosure{IntervalPoint{unknownInterval(), unknownInterval()},
                              IntervalPoint{unknownInterval(), unknownInterval()}};
    };
    const auto outcomes =
        solveCurvePair(curveOf(0.0, 1.0, nothing), curveOf(0.0, 1.0, segment(0.0, 0.0, 1.0, 1.0)),
                       optionsWith(1e-9));
    expectWellFormed(outcomes);
    ASSERT_FALSE(outcomes.empty());
    for (const PairOutcome& outcome : outcomes) {
        EXPECT_EQ(outcome.kind, PairOutcomeKind::unresolved);
        EXPECT_EQ(outcome.reason, UnresolvedReason::infiniteEnvelope);
    }
    // Only the derivative infinite: unresolved too, never near.
    const Formula steep = [](const Interval& t) {
        return CurveEnclosure{IntervalPoint{t, t}, IntervalPoint{unknownInterval(), constant(1.0)}};
    };
    const auto derivative =
        solveCurvePair(curveOf(0.0, 1.0, steep), curveOf(0.0, 1.0, segment(0.0, 0.0, 1.0, 1.0)),
                       optionsWith(1e-9));
    expectWellFormed(derivative);
    ASSERT_FALSE(derivative.empty());
    for (const PairOutcome& outcome : derivative) {
        EXPECT_EQ(outcome.kind, PairOutcomeKind::unresolved);
        EXPECT_EQ(outcome.reason, UnresolvedReason::infiniteEnvelope);
    }
}

TEST(CurvePair, ParametersOfOneUlpGiveUnresolvedCells) {
    // Two copies of the same line on [1, 1 + ulp], with a threshold below the
    // errors of the envelopes: neither near nor certified (the Jacobian is
    // singular), and the parameters cannot be divided.
    const double next = std::nextafter(1.0, 2.0);
    const Formula line = [](const Interval& t) {
        return CurveEnclosure{IntervalPoint{t, constant(0.0)},
                              IntervalPoint{constant(1.0), constant(0.0)}};
    };
    const double tiny = std::numeric_limits<double>::denorm_min();
    const auto outcomes =
        solveCurvePair(curveOf(1.0, next, line), curveOf(1.0, next, line), optionsWith(tiny));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::unresolved);
    EXPECT_EQ(outcomes[0].reason, UnresolvedReason::indivisibleParameters);
    EXPECT_TRUE(holds(outcomes[0].box, 1.0, 1.0));
    EXPECT_TRUE(holds(outcomes[0].box, next, next));
}

TEST(CurvePair, CurvesFarFromTheOrigin) {
    // The circle of radius 5 at (1e5, 1e5) and the segment
    // (1e5 + 3, 1e5 - 8)-(1e5 + 3, 1e5 + 8): the crossings of CircleMeetsALine,
    // moved (all the data are exact doubles).
    constexpr double kCentre = 1e5;
    const auto outcomes = solveCurvePair(
        curveOf(-1.0, 1.0, circle(kCentre, kCentre, 5.0)),
        curveOf(0.0, 1.0, segment(kCentre + 3.0, kCentre - 8.0, kCentre + 3.0, kCentre + 8.0)),
        optionsWith(1e-6));
    expectWellFormed(outcomes);
    ASSERT_EQ(outcomes.size(), 2U);
    EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing);
    EXPECT_EQ(outcomes[1].kind, PairOutcomeKind::crossing);
    EXPECT_TRUE(holds(outcomes[0].box, -0.5, 0.25));
    EXPECT_TRUE(holds(outcomes[1].box, 0.5, 0.75));
    // A tangency far away: the line x = 1e5 + 5 touches the circle at t = 0.
    const auto tangent = solveCurvePair(
        curveOf(-1.0, 1.0, circle(kCentre, kCentre, 5.0)),
        curveOf(0.0, 1.0, segment(kCentre + 5.0, kCentre - 8.0, kCentre + 5.0, kCentre + 8.0)),
        optionsWith(1e-6));
    expectWellFormed(tangent);
    EXPECT_EQ(countKind(tangent, PairOutcomeKind::crossing), 0U);
    EXPECT_TRUE(inSomeOutcome(tangent, 0.0, 0.5));
}

// --- Properties on generated data ----------------------------------------------

// A deterministic generator of small dyadic numbers.
class Generator {
public:
    // A multiple of 2^-bits in [0, 1), from a linear congruential sequence.
    double fraction(int bits) {
        m_state = (m_state * 6364136223846793005ULL) + 1442695040888963407ULL;
        const std::uint64_t value =
            (m_state >> 40U) & ((std::uint64_t{1} << static_cast<unsigned>(bits)) - 1U);
        return std::ldexp(static_cast<double>(value), -bits);
    }

private:
    std::uint64_t m_state = 20261202;
};

TEST(CurvePair, GeneratedSegmentsCross) {
    // A crosses B at a point P: A runs from P - alpha u to P + (1 - alpha) u,
    // B from P - beta v to P + (1 - beta) v, so the solution is t = alpha,
    // s = beta. All the numbers are dyadic with few bits: exact.
    Generator generator;
    for (int round = 0; round < 60; ++round) {
        const double px = (generator.fraction(6) * 8.0) - 4.0;
        const double py = (generator.fraction(6) * 8.0) - 4.0;
        const double ux = (generator.fraction(5) * 4.0) - 2.0;
        const double uy = (generator.fraction(5) * 4.0) - 2.0;
        const double vx = (generator.fraction(5) * 4.0) - 2.0;
        const double vy = (generator.fraction(5) * 4.0) - 2.0;
        // alpha and beta in [1/16, 15/16], so that the crossing is inside.
        const double alpha = (1.0 + (generator.fraction(3) * 14.0)) / 16.0;
        const double beta = (1.0 + (generator.fraction(3) * 14.0)) / 16.0;
        if ((ux * vy) - (uy * vx) == 0.0) {
            continue;  // parallel: no single crossing
        }
        const Formula a = segment(px - (alpha * ux), py - (alpha * uy), px + ((1.0 - alpha) * ux),
                                  py + ((1.0 - alpha) * uy));
        const Formula b = segment(px - (beta * vx), py - (beta * vy), px + ((1.0 - beta) * vx),
                                  py + ((1.0 - beta) * vy));
        const auto outcomes =
            solveCurvePair(curveOf(0.0, 1.0, a), curveOf(0.0, 1.0, b), optionsWith(1e-12));
        expectWellFormed(outcomes);
        EXPECT_TRUE(inSomeOutcome(outcomes, alpha, beta)) << "round " << round;
        ASSERT_EQ(outcomes.size(), 1U) << "round " << round;
        EXPECT_EQ(outcomes[0].kind, PairOutcomeKind::crossing) << "round " << round;
    }
}

TEST(CurvePair, GeneratedCubicsMeetALine) {
    // x = 3 t (controls 0, 1, 2, 3), y = 3 k (t - r1)(t - r2)(t - r3) with
    // dyadic roots in (0, 1) and k = +-1; its Bernstein coefficients from the
    // power ones a_i, which are multiples of 3, are exact (see
    // BezierCubicMeetsALineThreeTimes). The line y = c from (-1, c) to (7, c),
    // x = -1 + 8 s, meets the curve where y = c: with c = 0, at t = r_i,
    // s = (3 r_i + 1) / 8.
    Generator generator;
    for (int round = 0; round < 40; ++round) {
        std::array<double, 3> roots{};
        for (double& root : roots) {
            root = (1.0 + (generator.fraction(4) * 14.0)) / 16.0;
        }
        std::sort(roots.begin(), roots.end());
        const double k = generator.fraction(1) < 0.5 ? 1.0 : -1.0;
        const double a3 = 3.0 * k;
        const double a2 = -3.0 * k * (roots[0] + roots[1] + roots[2]);
        const double a1 =
            3.0 * k * ((roots[0] * roots[1]) + (roots[0] * roots[2]) + (roots[1] * roots[2]));
        const double a0 = -3.0 * k * roots[0] * roots[1] * roots[2];
        const std::array<double, 4> y{a0, a0 + (a1 / 3.0), a0 + (2.0 * a1 / 3.0) + (a2 / 3.0),
                                      a0 + a1 + a2 + a3};
        const Formula cubic = bezierCubic({0.0, 1.0, 2.0, 3.0}, y);
        const auto outcomes =
            solveCurvePair(curveOf(0.0, 1.0, cubic),
                           curveOf(0.0, 1.0, segment(-1.0, 0.0, 7.0, 0.0)), optionsWith(1e-12));
        expectWellFormed(outcomes);
        for (const double root : roots) {
            EXPECT_TRUE(inSomeOutcome(outcomes, root, ((3.0 * root) + 1.0) / 8.0))
                << "round " << round << ", root " << root;
        }
        // Distinct roots, at least 1/16 apart: one crossing each.
        if (roots[0] != roots[1] && roots[1] != roots[2]) {
            EXPECT_EQ(countKind(outcomes, PairOutcomeKind::crossing), 3U) << "round " << round;
            EXPECT_EQ(outcomes.size(), 3U) << "round " << round;
        }
    }
}

TEST(CurvePair, GeneratedParabolasMeetCircles) {
    // (t, a (t - r1)(t - r2)) meets the line y = 0 at t = r1, r2; against the
    // circle of radius 5 at the origin, rational on [-1, 1], only properties
    // (no common point is known in closed form): the result is well formed,
    // and so is the result with the curves swapped.
    Generator generator;
    for (int round = 0; round < 20; ++round) {
        const double r1 = (generator.fraction(5) * 8.0) - 4.0;
        const double r2 = (generator.fraction(5) * 8.0) - 4.0;
        const double a = (generator.fraction(4) * 2.0) - 1.0;
        if (a == 0.0) {
            continue;
        }
        const Formula curve = parabola(a, -a * (r1 + r2), a * r1 * r2);
        const auto withCircle =
            solveCurvePair(curveOf(-6.0, 6.0, curve), curveOf(-1.0, 1.0, circle(0.0, 0.0, 5.0)),
                           optionsWith(1e-9));
        expectWellFormed(withCircle);
        const auto swapped = solveCurvePair(curveOf(-1.0, 1.0, circle(0.0, 0.0, 5.0)),
                                            curveOf(-6.0, 6.0, curve), optionsWith(1e-9));
        expectWellFormed(swapped);
        EXPECT_EQ(countKind(withCircle, PairOutcomeKind::crossing),
                  countKind(swapped, PairOutcomeKind::crossing))
            << "round " << round;
        // With the x axis, x = -8 + 16 s on [0, 1]: s = (r + 8) / 16.
        const auto withLine =
            solveCurvePair(curveOf(-6.0, 6.0, curve),
                           curveOf(0.0, 1.0, segment(-8.0, 0.0, 8.0, 0.0)), optionsWith(1e-9));
        expectWellFormed(withLine);
        EXPECT_TRUE(inSomeOutcome(withLine, r1, (r1 + 8.0) / 16.0)) << "round " << round;
        EXPECT_TRUE(inSomeOutcome(withLine, r2, (r2 + 8.0) / 16.0)) << "round " << round;
        if (r1 != r2) {
            EXPECT_EQ(countKind(withLine, PairOutcomeKind::crossing), 2U) << "round " << round;
        }
    }
}

}  // namespace

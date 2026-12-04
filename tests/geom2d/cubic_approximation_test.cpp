// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The certified approximation by cubic splines (cubic_approximation.hpp):
// curves written here (a circle, ellipses, a cubic, the parallel of a
// parabola, a thin ellipse whose curvature varies a thousandfold, raw parallel
// curves of ellipses as O1, O2 and O5 of the files of AutoCAD, a curve with a
// corner), evaluated with the natural interval extension of their formulas:
// every operation of interval.hpp contains its exact result for every exact
// operand in its operands, so the formulas applied to an interval of
// parameters give an envelope. The distance in the two directions is checked
// on a fine grid of parameters, with the nearest point computed apart: nearest()
// of spline.hpp from the points of the curve, and a search over the curve
// from the points of the spline.

#include "cubic_approximation.hpp"

#include "exact/interval.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace detail = solid_space::geom2d::detail;
using detail::ApproximatedCurve;
using detail::CubicApproximation;
using detail::CubicApproximationOutcome;
using detail::CurveJet;
using detail::IntervalPoint;
using detail::ParameterSide;
using solid_space::geom2d::kRelativeNearestError;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;
using solid_space::geom2d::exact::Interval;
using solid_space::geom2d::exact::intervalOf;
using solid_space::geom2d::exact::quotient;
using solid_space::geom2d::exact::squareRoot;
using solid_space::geom2d::exact::unknownInterval;

constexpr double kTolerance = 0x1p-16;  // kRelativeOffsetSplineTolerance
constexpr double kPi = std::numbers::pi;

// ---------------------------------------------------------------------------
// The curves

/// The point and the first derivative over an interval of parameters.
struct Values {
    IntervalPoint point;
    IntervalPoint derivative;
};

/// A curve given by formulas on intervals. `branch` is -1 or +1 and picks the
/// side of a break (only the curve with a corner reads it).
struct TestCurve {
    std::string name;
    double first = 0.0;
    double last = 1.0;
    bool closed = false;
    std::vector<double> breaks;
    std::function<Values(const Interval&, int)> values;
    /// The size S: the tolerance is kTolerance * S.
    double size = 1.0;
};

Interval constant(double value) {
    return intervalOf(value);
}

/// An interval around every real of [centre - radius, centre + radius].
Interval around(double centre, double radius) {
    return Interval{centre, radius};
}

/// cos and sin of every angle of an interval: the values of robust::sinCos
/// at the centre, within kTrigMaxErrorUlps ulps (at most 2^-51 here), and a
/// slope of at most 1.
std::pair<Interval, Interval> cosSin(const Interval& angle) {
    const auto values = solid_space::robust::sinCos(angle.centre);
    const double radius = (angle.radius * (1 + 0x1p-40)) + 0x1p-50;
    return {Interval{values.cosine, radius}, Interval{values.sine, radius}};
}

/// The raw parallel curve at `distance` (to the left) of the ellipse with
/// the given centre and semi-axes along the axes; `distance` 0 gives the
/// ellipse itself. E' = (-a sin t, b cos t); the parallel curve is
/// E + distance * n, n the unit normal to the left, and its derivative is
/// E' (1 - distance * k), k = a b / |E'|^3 the curvature.
TestCurve ellipse(std::string name, Point2 centre, double a, double b, double distance,
                  double first, double last, bool closed) {
    TestCurve curve;
    curve.name = std::move(name);
    curve.first = first;
    curve.last = last;
    curve.closed = closed;
    curve.size = std::max(2 * (a + std::fabs(distance)), std::fabs(distance));
    curve.values = [=](const Interval& t, int) {
        const auto [c, s] = cosSin(t);
        const Interval dx = constant(-a) * s;
        const Interval dy = constant(b) * c;
        const Interval x = constant(centre.x) + (constant(a) * c);
        const Interval y = constant(centre.y) + (constant(b) * s);
        if (distance == 0.0) {
            return Values{{x, y}, {dx, dy}};
        }
        const Interval speed = squareRoot((dx * dx) + (dy * dy));
        const Interval k = quotient(constant(a * b), speed * speed * speed);
        const Interval stretch = constant(1.0) - (constant(distance) * k);
        const Interval nx = quotient(-dy, speed);
        const Interval ny = quotient(dx, speed);
        return Values{{x + (constant(distance) * nx), y + (constant(distance) * ny)},
                      {dx * stretch, dy * stretch}};
    };
    return curve;
}

/// The cubic (t, 3 t - 6 t^2 + 4 t^3) * scale on [0, 1].
TestCurve cubic() {
    TestCurve curve;
    curve.name = "cubic";
    constexpr double kScale = 4.0;
    curve.size = kScale;
    curve.values = [](const Interval& t, int) {
        const Interval scale = constant(kScale);
        const Interval t2 = t * t;
        const Interval y = (constant(3.0) * t) - (constant(6.0) * t2) + (constant(4.0) * t2 * t);
        const Interval dy = constant(3.0) - (constant(12.0) * t) + (constant(12.0) * t2);
        return Values{{scale * t, scale * y}, {scale, scale * dy}};
    };
    return curve;
}

/// The parallel at `distance` of the parabola (t, t^2) on [-2, 2]:
/// n = (-2 t, 1) / sqrt(1 + 4 t^2), curvature 2 / (1 + 4 t^2)^(3/2).
TestCurve parabolaParallel(double distance) {
    TestCurve curve;
    curve.name = "parabola parallel";
    curve.first = -2.0;
    curve.last = 2.0;
    curve.size = 4.0 + 2.0 * std::fabs(distance);
    curve.values = [distance](const Interval& t, int) {
        const Interval q = constant(1.0) + (constant(4.0) * t * t);
        const Interval root = squareRoot(q);
        const Interval k = quotient(constant(2.0), q * root);
        const Interval d = constant(distance);
        const Interval stretch = constant(1.0) - (d * k);
        const Interval x = t + quotient(d * (constant(-2.0) * t), root);
        const Interval y = (t * t) + quotient(d, root);
        return Values{{x, y}, {stretch, constant(2.0) * t * stretch}};
    };
    return curve;
}

/// A curve with a corner at t = 0, on [-1, 1]: (t, |t| / 2 + t^2).
TestCurve corner() {
    TestCurve curve;
    curve.name = "corner";
    curve.first = -1.0;
    curve.last = 1.0;
    curve.breaks = {0.0};
    curve.size = 2.0;
    curve.values = [](const Interval& t, int branch) {
        const Interval half = constant(0.5 * branch);
        return Values{{t, (half * t) + (t * t)}, {constant(1.0), half + (constant(2.0) * t)}};
    };
    return curve;
}

/// Whether the input gives the optional derivative envelope.
enum class Derivatives : std::uint8_t { given, missing };

/// The input of approximateWithCubics() for a test curve: the point envelope
/// always, the derivative envelope when `derivatives` says so.
ApproximatedCurve approximated(const TestCurve& curve,
                               Derivatives derivatives = Derivatives::given) {
    ApproximatedCurve input;
    input.first = curve.first;
    input.last = curve.last;
    input.breaks = curve.breaks;
    input.closed = curve.closed;
    const auto values = curve.values;
    const auto breaks = curve.breaks;
    // The branch of a parameter: the side of the break it is read from.
    const auto branchOf = [breaks](double u, ParameterSide side) {
        for (const double b : breaks) {
            if (u < b || (u == b && side == ParameterSide::before)) {
                return -1;
            }
        }
        return 1;
    };
    input.jet = [values, branchOf](double u, ParameterSide side) {
        const Values v = values(intervalOf(u), branchOf(u, side));
        return CurveJet{v.point, v.derivative};
    };
    // The values over [from, to]: the formulas on an interval around it.
    const auto over = [values, branchOf](double from, double to) {
        const double middle = from + ((to - from) / 2);
        const double radius = std::max(middle - from, to - middle) * (1 + 0x1p-40);
        return values(around(middle, radius), branchOf(middle, ParameterSide::after));
    };
    input.envelope = [over](double from, double to) {
        return over(from, to).point;
    };
    if (derivatives == Derivatives::given) {
        input.derivativeEnvelope = [over](double from, double to) {
            return over(from, to).derivative;
        };
    }
    const auto start = values(intervalOf(curve.first), breaks.empty() ? 1 : -1).point;
    const auto end = values(intervalOf(curve.last), 1).point;
    input.start = Point2{start.x.centre, start.y.centre};
    input.end = curve.closed ? input.start : Point2{end.x.centre, end.y.centre};
    return input;
}

/// The point of the curve at a parameter, in doubles (the centre of its
/// interval).
Point2 curvePoint(const TestCurve& curve, double u) {
    const int branch = (!curve.breaks.empty() && u < curve.breaks.front()) ? -1 : 1;
    const Values v = curve.values(intervalOf(u), branch);
    return Point2{v.point.x.centre, v.point.y.centre};
}

double distance(Point2 p, Point2 q) {
    return std::sqrt(((p.x - q.x) * (p.x - q.x)) + ((p.y - q.y) * (p.y - q.y)));
}

// ---------------------------------------------------------------------------
// The checks

/// The largest distance from the points of the curve on a grid to the spline
/// (nearest() of spline.hpp), and from the points of the spline on a grid to
/// the curve (the nearest point of a fine sampling, then a golden section
/// search around it).
std::pair<double, double> twoDistances(const TestCurve& curve, const Spline& spline) {
    constexpr int kNearestGrid = 256;
    constexpr int kGrid = 512;
    constexpr int kSampling = 2048;
    const double span = curve.last - curve.first;
    double fromCurve = 0.0;
    for (int k = 0; k <= kNearestGrid; ++k) {
        const double u = curve.first + ((span * k) / kNearestGrid);
        const auto nearest = solid_space::geom2d::nearest(spline, curvePoint(curve, u));
        if (!nearest.hasValue()) {
            return {std::numeric_limits<double>::infinity(), 0.0};
        }
        fromCurve = std::max(fromCurve, nearest.value().distance);
    }
    std::vector<Point2> samples;
    samples.reserve(kSampling + 1);
    for (int k = 0; k <= kSampling; ++k) {
        samples.push_back(curvePoint(curve, curve.first + ((span * k) / kSampling)));
    }
    // The prepared spline, once: pointAt() of spline.hpp prepares it at each
    // call, and takes its points from roundedPointAt().
    const auto prepared = detail::checkedSpline(spline, 0);
    if (!prepared.hasValue()) {
        return {0.0, std::numeric_limits<double>::infinity()};
    }
    const detail::SplineMeaning& meaning = prepared.value();
    double fromSpline = 0.0;
    for (int k = 0; k <= kGrid; ++k) {
        const double u = curve.first + ((span * k) / kGrid);
        const Point2 p = detail::roundedPointAt(meaning, u);
        std::size_t best = 0;
        for (std::size_t j = 1; j < samples.size(); ++j) {
            if (distance(p, samples[j]) < distance(p, samples[best])) {
                best = j;
            }
        }
        // Golden section search on the parameters around the nearest sample.
        double low =
            curve.first + ((span * static_cast<double>(best == 0 ? 0 : best - 1)) / kSampling);
        double high =
            curve.first +
            ((span * static_cast<double>(std::min<std::size_t>(best + 1, kSampling))) / kSampling);
        const double ratio = (std::sqrt(5.0) - 1) / 2;
        for (int step = 0; step < 60; ++step) {
            const double x1 = high - (ratio * (high - low));
            const double x2 = low + (ratio * (high - low));
            if (distance(p, curvePoint(curve, x1)) < distance(p, curvePoint(curve, x2))) {
                high = x2;
            } else {
                low = x1;
            }
        }
        const double found =
            std::min(distance(p, curvePoint(curve, (low + high) / 2)), distance(p, samples[best]));
        fromSpline = std::max(fromSpline, found);
    }
    return {fromCurve, fromSpline};
}

/// The shape of the result: degree 3, no weights, clamped knots, inner knots
/// double or triple (triple at the breaks), the ends bit for bit, closed when
/// the curve is, and the data checks of spline_meaning.hpp.
void expectShape(const TestCurve& curve, const ApproximatedCurve& input, const Spline& spline) {
    SCOPED_TRACE(curve.name);
    EXPECT_EQ(spline.degree, 3);
    EXPECT_TRUE(spline.weights.empty());
    EXPECT_FALSE(detail::checkSplineData(spline, 0).has_value());
    ASSERT_GE(spline.controlPoints.size(), 4U);
    ASSERT_EQ(spline.knots.size(), spline.controlPoints.size() + 4);
    for (std::size_t k = 0; k < 4; ++k) {
        EXPECT_EQ(spline.knots[k], curve.first);
        EXPECT_EQ(spline.knots[spline.knots.size() - 1 - k], curve.last);
    }
    std::size_t k = 4;
    while (k < spline.knots.size() - 4) {
        std::size_t copies = 1;
        while (spline.knots[k + copies] == spline.knots[k]) {
            ++copies;
        }
        const bool atBreak = std::find(curve.breaks.begin(), curve.breaks.end(), spline.knots[k]) !=
                             curve.breaks.end();
        EXPECT_TRUE(copies == 2 || copies == 3) << spline.knots[k];
        if (atBreak) {
            EXPECT_EQ(copies, 3U) << spline.knots[k];
        }
        k += copies;
    }
    for (const double b : curve.breaks) {
        EXPECT_NE(std::find(spline.knots.begin(), spline.knots.end(), b), spline.knots.end());
    }
    const Point2 first = spline.controlPoints.front();
    const Point2 last = spline.controlPoints.back();
    EXPECT_EQ(first.x, input.start.x);
    EXPECT_EQ(first.y, input.start.y);
    EXPECT_EQ(last.x, input.end.x);
    EXPECT_EQ(last.y, input.end.y);
    if (curve.closed) {
        EXPECT_EQ(first.x, last.x);
        EXPECT_EQ(first.y, last.y);
        EXPECT_TRUE(solid_space::geom2d::isClosed(spline).value());
    }
}

/// The number of control points of the approximation, with only the checks
/// of its shape (0 when it did not succeed).
std::size_t controlPointsOf(const TestCurve& curve, double tolerance) {
    SCOPED_TRACE(curve.name);
    const ApproximatedCurve input = approximated(curve);
    const CubicApproximation result = detail::approximateWithCubics(input, tolerance, 4096);
    EXPECT_EQ(result.outcome, CubicApproximationOutcome::done);
    if (result.outcome != CubicApproximationOutcome::done) {
        return 0;
    }
    expectShape(curve, input, result.spline);
    return result.spline.controlPoints.size();
}

/// The approximation within `tolerance`, with at most `cap` control points,
/// with its checks; returns the spline (empty when it did not succeed).
Spline approximatedSpline(const TestCurve& curve, double tolerance,
                          Derivatives derivatives = Derivatives::given, std::size_t cap = 4096) {
    SCOPED_TRACE(curve.name);
    const ApproximatedCurve input = approximated(curve, derivatives);
    const CubicApproximation result = detail::approximateWithCubics(input, tolerance, cap);
    EXPECT_EQ(result.outcome, CubicApproximationOutcome::done);
    if (result.outcome != CubicApproximationOutcome::done) {
        return {};
    }
    expectShape(curve, input, result.spline);
    const auto [fromCurve, fromSpline] = twoDistances(curve, result.spline);
    // The grid and the searches are in doubles: a slack for their rounding and
    // for the error of nearest().
    double magnitude = curve.size;
    for (const Point2& p : result.spline.controlPoints) {
        magnitude = std::max({magnitude, std::fabs(p.x), std::fabs(p.y)});
    }
    const double slack = (kRelativeNearestError + 0x1p-40) * magnitude;
    EXPECT_LE(fromCurve, tolerance + slack);
    EXPECT_LE(fromSpline, tolerance + slack);
    // What the certification proves: the spline and the curve at the same
    // parameter (the knots are parameters of the curve).
    const auto prepared = detail::checkedSpline(result.spline, 0);
    EXPECT_TRUE(prepared.hasValue());
    if (!prepared.hasValue()) {
        return {};
    }
    constexpr int kGrid = 1024;
    for (int k = 0; k <= kGrid; ++k) {
        const double u = curve.first + (((curve.last - curve.first) * k) / kGrid);
        const Point2 point = detail::roundedPointAt(prepared.value(), u);
        EXPECT_LE(distance(point, curvePoint(curve, u)), tolerance + slack) << u;
    }
    return result.spline;
}

/// The approximation within `tolerance`, with its checks; returns the number
/// of control points (0 when it did not succeed).
std::size_t approximateAndCheck(const TestCurve& curve, double tolerance) {
    return approximatedSpline(curve, tolerance).controlPoints.size();
}

/// Whether two splines are the same, bit for bit.
void expectSameSpline(const Spline& one, const Spline& two) {
    EXPECT_EQ(one.degree, two.degree);
    EXPECT_EQ(one.knots, two.knots);
    EXPECT_TRUE(one.weights.empty() && two.weights.empty());
    ASSERT_EQ(one.controlPoints.size(), two.controlPoints.size());
    for (std::size_t k = 0; k < one.controlPoints.size(); ++k) {
        EXPECT_EQ(one.controlPoints[k].x, two.controlPoints[k].x) << k;
        EXPECT_EQ(one.controlPoints[k].y, two.controlPoints[k].y) << k;
    }
}

/// The parallel curves of the files of AutoCAD, with the number of control
/// points that the PS14 card allows.
struct AutoCadCase {
    TestCurve curve;
    double size;
    std::size_t most;
};

std::vector<AutoCadCase> autoCadCases() {
    // O1 of autocad-curve-modifica: the whole ellipse with semi-axes 25 and
    // 10, outside at 3.7 (AutoCAD 64 control points; at most 96). O2: the arc
    // from 0.9649 to 2.4033, inside at 2.9 (12; at most 18). O5 of
    // autocad-curve-modifica-2: the ellipse with semi-axes 22.2 and 6.1,
    // inside at 3.8, the piece above between the crossings of its raw
    // parallel curve (16; at most 24). S as free_offset.hpp says: the longer
    // side of the box of the ellipse.
    return {
        {ellipse("O1", {40, 200}, 25, 10, -3.7, 0, 2 * kPi, true), 50, 96},
        {ellipse("O2", {140, 200}, 25, 10, 2.9, 0.96490520795565, 2.403320788414085, false), 50,
         18},
        {ellipse("O5", {320.4, 220.7}, 22.2, 6.1, 3.8, 0.6205, 2.5211, false), 44.4, 24},
    };
}

std::vector<TestCurve> testCurves() {
    return {
        ellipse("circle", {3, -2}, 5, 5, 0, 0, 2 * kPi, true),
        ellipse("ellipse", {-7, 4}, 15, 6, 0, 0, 2 * kPi, true),
        ellipse("elliptic arc", {-7, 4}, 15, 6, 0, 0.5, 4, false),
        cubic(),
        parabolaParallel(0.3),
        parabolaParallel(-0.4),
        ellipse("thin ellipse", {1, 2}, 10, 0.1, 0, 0, 2 * kPi, true),
        corner(),
    };
}

// ---------------------------------------------------------------------------
// Tests

TEST(CubicApproximation, WithinTheToleranceInBothDirections) {
    for (const TestCurve& curve : testCurves()) {
        EXPECT_GT(approximateAndCheck(curve, kTolerance * curve.size), 0U) << curve.name;
    }
}

TEST(CubicApproximation, ACubicIsOneSpan) {
    const TestCurve curve = cubic();
    EXPECT_EQ(controlPointsOf(curve, kTolerance * curve.size), 4U);
}

TEST(CubicApproximation, CornerIsATripleKnotAtTheCurvePoint) {
    const TestCurve curve = corner();
    const ApproximatedCurve input = approximated(curve);
    const auto result = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
    ASSERT_EQ(result.outcome, CubicApproximationOutcome::done);
    const auto knot = std::find(result.spline.knots.begin(), result.spline.knots.end(), 0.0);
    ASSERT_NE(knot, result.spline.knots.end());
    // Control point i is the point of the curve at a triple knot u_(i+1).
    const auto index = static_cast<std::size_t>(knot - result.spline.knots.begin()) - 1;
    EXPECT_EQ(result.spline.controlPoints[index].x, 0.0);
    EXPECT_EQ(result.spline.controlPoints[index].y, 0.0);
}

TEST(CubicApproximation, ParallelCurvesOfTheFilesOfAutoCad) {
    for (const AutoCadCase& c : autoCadCases()) {
        const std::size_t points = approximateAndCheck(c.curve, kTolerance * c.size);
        EXPECT_GT(points, 0U) << c.curve.name;
        EXPECT_LE(points, c.most) << c.curve.name;
    }
}

// The inputs of the PS14 card only: the jets and the point envelope, without
// the optional derivative envelope. The guarantee in the two directions, with
// the cap of the card on O2 and O5, and the same spline as with the derivative
// envelope (the spans are chosen on the jets). The work is some hundred times
// larger (cubic_approximation.hpp, "The work"), so only O2, O5 and the corner
// are here, the cheapest curves (half a second in a release build).

TEST(CubicApproximation, ThePointEnvelopeAloneIsEnough) {
    struct Case {
        TestCurve curve;
        double tolerance;
        std::size_t most;
    };

    std::vector<Case> cases;
    for (const AutoCadCase& c : autoCadCases()) {
        if (c.curve.name != "O1") {
            cases.push_back({c.curve, kTolerance * c.size, c.most});
        }
    }
    // A break: the one-sided jets and envelopes on the two sides.
    const TestCurve withCorner = corner();
    cases.push_back({withCorner, kTolerance * withCorner.size, 4096});
    for (const Case& c : cases) {
        SCOPED_TRACE(c.curve.name);
        const Spline alone = approximatedSpline(c.curve, c.tolerance, Derivatives::missing, c.most);
        ASSERT_FALSE(alone.controlPoints.empty());
        EXPECT_LE(alone.controlPoints.size(), c.most);
        const Spline helped = approximatedSpline(c.curve, c.tolerance, Derivatives::given, c.most);
        expectSameSpline(alone, helped);
    }
}

TEST(CubicApproximation, FewerControlPointsAsTheToleranceRises) {
    const TestCurve curve = ellipse("ellipse", {-7, 4}, 15, 6, 0, 0, 2 * kPi, true);
    std::size_t previous = 0;
    for (const double factor : {1.0, 4.0, 16.0, 64.0}) {
        const std::size_t points = controlPointsOf(curve, kTolerance * curve.size * factor);
        ASSERT_GT(points, 0U);
        if (previous != 0) {
            EXPECT_LT(points, previous) << factor;
        }
        previous = points;
    }
}

TEST(CubicApproximation, TheCap) {
    const TestCurve curve = ellipse("thin ellipse", {1, 2}, 10, 0.1, 0, 0, 2 * kPi, true);
    const ApproximatedCurve input = approximated(curve);
    const double tolerance = kTolerance * curve.size;
    const auto free = detail::approximateWithCubics(input, tolerance, 4096);
    ASSERT_EQ(free.outcome, CubicApproximationOutcome::done);
    const std::size_t needed = free.spline.controlPoints.size();
    // At the needed number the same spline; one less, or a cap below one span,
    // too many.
    const auto exact = detail::approximateWithCubics(input, tolerance, needed);
    ASSERT_EQ(exact.outcome, CubicApproximationOutcome::done);
    EXPECT_EQ(exact.spline.knots, free.spline.knots);
    ASSERT_EQ(exact.spline.controlPoints.size(), needed);
    for (std::size_t k = 0; k < needed; ++k) {
        EXPECT_EQ(exact.spline.controlPoints[k].x, free.spline.controlPoints[k].x);
        EXPECT_EQ(exact.spline.controlPoints[k].y, free.spline.controlPoints[k].y);
    }
    for (const std::size_t cap : {needed - 1, needed / 2, std::size_t{3}, std::size_t{0}}) {
        const auto refused = detail::approximateWithCubics(input, tolerance, cap);
        EXPECT_EQ(refused.outcome, CubicApproximationOutcome::tooManyControlPoints) << cap;
        EXPECT_TRUE(refused.spline.controlPoints.empty());
        EXPECT_TRUE(refused.spline.knots.empty());
    }
}

TEST(CubicApproximation, TheSameResultTwice) {
    const TestCurve curve = parabolaParallel(-0.4);
    const ApproximatedCurve input = approximated(curve);
    const auto one = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
    const auto two = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
    ASSERT_EQ(one.outcome, CubicApproximationOutcome::done);
    ASSERT_EQ(two.outcome, CubicApproximationOutcome::done);
    EXPECT_EQ(one.spline.knots, two.spline.knots);
    ASSERT_EQ(one.spline.controlPoints.size(), two.spline.controlPoints.size());
    for (std::size_t k = 0; k < one.spline.controlPoints.size(); ++k) {
        EXPECT_EQ(one.spline.controlPoints[k].x, two.spline.controlPoints[k].x);
        EXPECT_EQ(one.spline.controlPoints[k].y, two.spline.controlPoints[k].y);
    }
}

// The end: inputs where the tool must stop, with or without a spline.

TEST(CubicApproximation, EnvelopesThatSayNothingEndWithoutASpline) {
    const TestCurve curve = ellipse("circle", {3, -2}, 5, 5, 0, 0, 2 * kPi, true);
    ApproximatedCurve input = approximated(curve);
    const auto saysNothing = [](double, double) {
        return IntervalPoint{unknownInterval(), unknownInterval()};
    };
    input.envelope = saysNothing;
    input.derivativeEnvelope = saysNothing;
    const auto result = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
    EXPECT_EQ(result.outcome, CubicApproximationOutcome::tooManyControlPoints);
    // The point envelope that says nothing, and no derivative envelope.
    input.derivativeEnvelope = nullptr;
    const auto alone = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
    EXPECT_EQ(alone.outcome, CubicApproximationOutcome::tooManyControlPoints);

    ApproximatedCurve blind = approximated(curve);
    blind.jet = [](double, ParameterSide) {
        const IntervalPoint nothing{unknownInterval(), unknownInterval()};
        return CurveJet{nothing, nothing};
    };
    const auto none = detail::approximateWithCubics(blind, kTolerance * curve.size, 4096);
    EXPECT_EQ(none.outcome, CubicApproximationOutcome::tooManyControlPoints);
}

TEST(CubicApproximation, FarFromTheOrigin) {
    const TestCurve circle = ellipse("far circle", {1e5, -1e5}, 1, 1, 0, 0, 2 * kPi, true);
    EXPECT_GT(approximateAndCheck(circle, kTolerance * circle.size), 0U);
    const TestCurve parallel = ellipse("far parallel", {-1e5, 1e5}, 3, 1.5, -0.25, 1, 3, false);
    EXPECT_GT(approximateAndCheck(parallel, kTolerance * parallel.size), 0U);
}

TEST(CubicApproximation, AnIntervalOfOneUlpEnds) {
    for (const double first : {1.0, 1e5, -3.0}) {
        const double last = std::nextafter(first, std::numeric_limits<double>::infinity());
        const TestCurve curve = ellipse("ulp arc", {2, 1}, 7, 3, 0.5, first, last, false);
        const ApproximatedCurve input = approximated(curve);
        const auto result = detail::approximateWithCubics(input, kTolerance * curve.size, 4096);
        if (result.outcome == CubicApproximationOutcome::done) {
            expectShape(curve, input, result.spline);
            EXPECT_EQ(result.spline.controlPoints.size(), 4U);
        }
        // A tolerance below the rounding of the points: no spline, and an end.
        const auto tiny = detail::approximateWithCubics(input, 0x1p-1000, 4096);
        EXPECT_EQ(tiny.outcome, CubicApproximationOutcome::tooManyControlPoints);
    }
}

}  // namespace

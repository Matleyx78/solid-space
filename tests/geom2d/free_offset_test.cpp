// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "free_offset_pair.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <numbers>
#include <optional>
#include <thread>

namespace {
using namespace solid_space::geom2d;

// Independent analytic minimization, including all local minima and the two
// ends. It does not call geom2d::nearest or the offset implementation.
double analyticDistance(Point2 p, const std::function<Point2(double)>& at, double first,
                        double last) {
    const auto distance = [&](double u) {
        const auto q = at(u);
        return std::hypot(p.x - q.x, p.y - q.y);
    };
    constexpr int kSeeds = 32;
    double best = std::min(distance(first), distance(last));
    for (int i = 0; i < kSeeds; ++i) {
        double lower = first + ((last - first) * static_cast<double>(i) / kSeeds);
        double upper = first + ((last - first) * static_cast<double>(i + 1) / kSeeds);
        for (int step = 0; step < 64; ++step) {
            const double left = lower + ((upper - lower) / 3.0);
            const double right = upper - ((upper - lower) / 3.0);
            if (distance(left) < distance(right)) {
                upper = right;
            } else {
                lower = left;
            }
        }
        best = std::min(best, distance(lower + ((upper - lower) / 2.0)));
    }
    return best;
}

void expectDistances(const SplineOffset& offset, double distance, double tolerance,
                     const std::function<double(Point2)>& measure) {
    ASSERT_EQ(offset.outcome, OffsetOutcome::done);
    for (const auto& piece : offset.pieces) {
        EXPECT_EQ(piece.degree, 3);
        EXPECT_TRUE(piece.weights.empty());
        EXPECT_LE(piece.controlPoints.size(), kMaxOffsetControlPoints);
        const double first = piece.knots[3];
        const double last = piece.knots[piece.controlPoints.size()];
        for (int i = 0; i <= 4000; ++i) {
            const auto point =
                pointAt(piece, first + ((last - first) * static_cast<double>(i) / 4000.0));
            ASSERT_TRUE(point.hasValue());
            ASSERT_NEAR(measure(point.value()), std::fabs(distance), tolerance)
                << i << " point " << point.value().x << ", " << point.value().y;
        }
    }
}

void expectSamePieces(const SplineOffset& a, const SplineOffset& b, double tolerance) {
    ASSERT_EQ(a.outcome, OffsetOutcome::done);
    ASSERT_EQ(b.outcome, OffsetOutcome::done);
    ASSERT_EQ(a.pieces.size(), b.pieces.size());
    for (std::size_t i = 0; i < a.pieces.size(); ++i) {
        for (const bool reverse : {false, true}) {
            const auto& from = reverse ? b.pieces[i] : a.pieces[i];
            const auto& to = reverse ? a.pieces[i] : b.pieces[i];
            const double first = from.knots[3];
            const double last = from.knots[from.controlPoints.size()];
            for (int j = 0; j <= 100; ++j) {
                const auto point =
                    pointAt(from, first + ((last - first) * static_cast<double>(j) / 100.0));
                ASSERT_TRUE(point.hasValue());
                const auto foot = nearest(to, point.value());
                ASSERT_TRUE(foot.hasValue());
                EXPECT_LE(foot.value().distance, tolerance);
            }
        }
    }
}

TEST(FreeOffset, CircleOutsideIsClosedAndAtTheRequestedDistance) {
    const Ellipse circle{{3.0, -2.0}, {5.0, 0.0}, 1.0, 0.0, 0.0};
    const auto result = offsetCurve(circle, -2.0);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(result.value().pieces.size(), 1U);
    const auto ends = endpoints(result.value().pieces.front());
    ASSERT_TRUE(ends.hasValue());
    EXPECT_EQ(ends.value().start.x, ends.value().end.x);
    EXPECT_EQ(ends.value().start.y, ends.value().end.y);
    EXPECT_NEAR(std::hypot(ends.value().start.x - 3.0, ends.value().start.y + 2.0), 7.0,
                kRelativeOffsetSplineTolerance * 10.0);
}

TEST(FreeOffset, ValidatesCurveBeforeDistanceAndRejectsZero) {
    const Ellipse invalid{{0.0, 0.0}, {1.0, 0.0}, 0.0, 0.0, 0.0};
    const auto bad = offsetCurve(invalid, 0.0);
    ASSERT_FALSE(bad.hasValue());
    EXPECT_EQ(bad.diagnosis().input, 0U);
    const auto zero = offsetCurve(Ellipse{{0.0, 0.0}, {1.0, 0.0}, 1.0, 0.0, 0.0}, 0.0);
    ASSERT_TRUE(zero.hasValue());
    EXPECT_EQ(zero.value().outcome, OffsetOutcome::failed);
}

Spline parabolaWithTangentEnds(double first, double last) {
    // The middle span is the independent RS15b reference
    // parallela-code-spline-un-cappio: y = 4 - x*x/4, -4 <= x <= 4.
    // Straight tangent continuations put its entire tail inside a short knot
    // interval without changing the geometry or introducing corners.
    Spline spline;
    spline.degree = 2;
    spline.controlPoints = {{-8.0, -8.0}, {-6.0, -4.0}, {-4.0, 0.0}, {0.0, 8.0},
                            {4.0, 0.0},   {6.0, -4.0},  {8.0, -8.0}};
    spline.knots = {0.0, 0.0, 0.0, first, first, last, last, 1.0, 1.0, 1.0};
    return spline;
}

double distanceToSegment(Point2 point, Point2 from, Point2 to) {
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    const double fraction = std::clamp(
        (((point.x - from.x) * dx) + ((point.y - from.y) * dy)) / ((dx * dx) + (dy * dy)), 0.0,
        1.0);
    return std::hypot(point.x - from.x - (fraction * dx), point.y - from.y - (fraction * dy));
}

double distanceToParabolaWithTangentEnds(Point2 point) {
    double distance = std::min(distanceToSegment(point, {-8.0, -8.0}, {-4.0, 0.0}),
                               distanceToSegment(point, {4.0, 0.0}, {8.0, -8.0}));
    const auto at = [point](double x) {
        return std::hypot(point.x - x, point.y - 4.0 + ((x * x) / 4.0));
    };
    // For the kept offset pieces each half of this parabola has one minimum.
    // Minimize the analytic distance independently of geom2d::nearest().
    for (const double lower : {-4.0, 0.0}) {
        double from = lower;
        double to = lower + 4.0;
        for (int step = 0; step < 80; ++step) {
            const double left = from + ((to - from) / 3.0);
            const double right = to - ((to - from) / 3.0);
            if (at(left) < at(right)) {
                to = right;
            } else {
                from = left;
            }
        }
        distance = std::min(distance, at(from + ((to - from) / 2.0)));
    }
    return distance;
}

TEST(FreeOffset, FindsTailInsideAShortKnotIntervalAndPreservesPieceOrder) {
    // The second parameterization places the whole parabola between two of
    // the old 1024 samples. Both must have the two pieces of RS15b.
    for (const double width : {0.5, 0x1p-16}) {
        const auto spline = parabolaWithTangentEnds(0.25, 0.25 + width);
        const auto result = offsetCurve(spline, -2.5);
        ASSERT_TRUE(result.hasValue());
        ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_EQ(result.value().pieces.size(), 2U) << width;
        const auto first = endpoints(result.value().pieces.front());
        const auto last = endpoints(result.value().pieces.back());
        ASSERT_TRUE(first.hasValue());
        ASSERT_TRUE(last.hasValue());
        constexpr double kEndpointError = 2e-11;
        EXPECT_NEAR(first.value().start.x, -8.0 + std::sqrt(5.0), kEndpointError);
        EXPECT_NEAR(first.value().start.y, -8.0 - (std::sqrt(5.0) / 2.0), kEndpointError);
        EXPECT_NEAR(first.value().end.x, 0.0, kEndpointError);
        EXPECT_NEAR(first.value().end.y, 23.0 / 16.0, kEndpointError);
        EXPECT_NEAR(last.value().start.x, 0.0, kEndpointError);
        EXPECT_NEAR(last.value().start.y, 23.0 / 16.0, kEndpointError);
        EXPECT_NEAR(last.value().end.x, 8.0 - std::sqrt(5.0), kEndpointError);
        EXPECT_NEAR(last.value().end.y, -8.0 - (std::sqrt(5.0) / 2.0), kEndpointError);

        constexpr int kSamples = 256;
        constexpr double kTolerance = kRelativeOffsetSplineTolerance * 16.0;
        for (const auto& piece : result.value().pieces) {
            EXPECT_EQ(piece.degree, 3);
            EXPECT_TRUE(piece.weights.empty());
            const double start = piece.knots[3];
            const double end = piece.knots[piece.controlPoints.size()];
            for (int sample = 0; sample <= kSamples; ++sample) {
                const double u = start + ((end - start) * static_cast<double>(sample) / kSamples);
                const auto point = pointAt(piece, u);
                ASSERT_TRUE(point.hasValue());
                EXPECT_NEAR(distanceToParabolaWithTangentEnds(point.value()), 2.5, kTolerance);
            }
        }
    }
}

TEST(FreeOffset, RegularSplineHasNoCutsUnderKnotReparameterization) {
    for (const double width : {0.5, 0x1p-16}) {
        const auto result = offsetCurve(parabolaWithTangentEnds(0.25, 0.25 + width), 1.0);
        ASSERT_TRUE(result.hasValue());
        ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_EQ(result.value().pieces.size(), 1U);
    }
}

TEST(FreeOffset, CornerOffsetDoesNotDependOnKnotParameterization) {
    const auto offset = [](double corner, double last) {
        Spline polyline;
        polyline.degree = 1;
        polyline.controlPoints = {{0.0, 0.0}, {6.0, 0.0}, {9.0, 4.0}};
        polyline.knots = {0.0, 0.0, corner, last, last};
        return offsetCurve(polyline, -2.0);
    };
    const auto regular = offset(1.0, 2.0);
    const auto stretched = offset(0.1, 5.0);
    ASSERT_TRUE(regular.hasValue());
    ASSERT_TRUE(stretched.hasValue());
    ASSERT_EQ(regular.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(stretched.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(regular.value().pieces.size(), stretched.value().pieces.size());
    ASSERT_EQ(regular.value().pieces.size(), 1U);
    const auto regularEnds = endpoints(regular.value().pieces.front());
    const auto stretchedEnds = endpoints(stretched.value().pieces.front());
    ASSERT_TRUE(regularEnds.hasValue());
    ASSERT_TRUE(stretchedEnds.hasValue());
    constexpr double kTolerance = kRelativeOffsetSplineTolerance * 12.0;
    expectSamePieces(regular.value(), stretched.value(), kTolerance);
    EXPECT_NEAR(regularEnds.value().start.x, stretchedEnds.value().start.x, kTolerance);
    EXPECT_NEAR(regularEnds.value().start.y, stretchedEnds.value().start.y, kTolerance);
    EXPECT_NEAR(regularEnds.value().end.x, stretchedEnds.value().end.x, kTolerance);
    EXPECT_NEAR(regularEnds.value().end.y, stretchedEnds.value().end.y, kTolerance);
}

TEST(FreeOffset, FindsNonDyadicCusp) {
    Spline cusp;
    cusp.degree = 3;
    cusp.controlPoints = {{0.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {0.0, -3.0}};
    cusp.knots = {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0};
    for (const double distance : {-0.25, 0.25}) {
        const auto result = offsetCurve(cusp, distance);
        ASSERT_TRUE(result.hasValue());
        EXPECT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_FALSE(result.value().pieces.empty());
        for (const auto& piece : result.value().pieces) {
            EXPECT_EQ(piece.degree, 3);
            EXPECT_TRUE(piece.weights.empty());
        }
    }
}

TEST(FreeOffset, CuspCapsAreCertifiedOnBothSidesAndAfterKnotInsertion) {
    // The first is RS15a's cusp; the second is the non-dyadic root t=1/3
    // from review 2 (the final control point is (0,-3), not (1,-3)).
    for (const auto end : {Point2{1.0, 0.0}, Point2{0.0, -3.0}}) {
        Spline cusp;
        cusp.degree = 3;
        cusp.controlPoints = {{0.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, end};
        cusp.knots = {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0};
        // Independent de Casteljau split at 1/4: a triple knot, with
        // exactly dyadic coefficients. PS10's insertKnot is not implemented.
        const auto mix = [](Point2 a, Point2 b) {
            return Point2{0.75 * a.x + 0.25 * b.x, 0.75 * a.y + 0.25 * b.y};
        };
        const auto q0 = mix(cusp.controlPoints[0], cusp.controlPoints[1]);
        const auto q1 = mix(cusp.controlPoints[1], cusp.controlPoints[2]);
        const auto q2 = mix(cusp.controlPoints[2], cusp.controlPoints[3]);
        const auto r0 = mix(q0, q1);
        const auto r1 = mix(q1, q2);
        const auto tip = mix(r0, r1);
        Spline inserted = cusp;
        inserted.controlPoints = {cusp.controlPoints[0], q0, r0, tip, r1, q2, end};
        inserted.knots = {0.0, 0.0, 0.0, 0.0, 0.25, 0.25, 0.25, 1.0, 1.0, 1.0, 1.0};
        const auto analytic = [end](double t) {
            const double v = 1.0 - t;
            return Point2{(3.0 * v * v * t) + (end.x * t * t * t),
                          (3.0 * v * t) + (end.y * t * t * t)};
        };
        for (const double d : {-0.25, 0.25}) {
            const auto result = offsetCurve(cusp, d);
            const auto changed = offsetCurve(inserted, d);
            ASSERT_TRUE(result.hasValue());
            ASSERT_TRUE(changed.hasValue());
            const double tolerance =
                kRelativeOffsetSplineTolerance * (end.y < 0.0 ? 32.0 / 9.0 : 1.0);
            expectDistances(result.value(), d, tolerance,
                            [&](Point2 p) { return analyticDistance(p, analytic, 0.0, 1.0); });
            expectSamePieces(result.value(), changed.value(), tolerance);
        }
    }
}

TEST(FreeOffset, MultipleCuspsAndACornerUseTheSameTrimmingAndCertification) {
    Spline source;
    source.degree = 3;
    source.controlPoints = {{0.0, 0.0},  {1.0, 1.0}, {0.0, 1.0}, {1.0, 0.0}, {2.0, -1.0},
                            {1.0, -1.0}, {2.0, 0.0}, {2.5, 0.0}, {3.5, 0.0}, {4.0, 0.0}};
    source.knots = {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 3.0, 3.0, 3.0, 3.0};
    for (const double distance : {-0.25, 0.25}) {
        const auto result = offsetCurve(source, distance);
        ASSERT_TRUE(result.hasValue());
        expectDistances(
            result.value(), distance, kRelativeOffsetSplineTolerance * 4.0, [](Point2 p) {
                const auto upper = [](double t) {
                    return Point2{3.0 * t - 6.0 * t * t + 4.0 * t * t * t, 3.0 * t * (1.0 - t)};
                };
                const auto lower = [upper](double t) {
                    const auto q = upper(t);
                    return Point2{q.x + 1.0, -q.y};
                };
                return std::min({analyticDistance(p, upper, 0.0, 1.0),
                                 analyticDistance(p, lower, 0.0, 1.0),
                                 distanceToSegment(p, {2.0, 0.0}, {4.0, 0.0})});
            });
    }
}

TEST(FreeOffset, CutsAtAnEndpointDistanceCircleWithoutARawSelfIntersection) {
    Spline source;
    source.degree = 1;
    source.controlPoints = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 0.5}};
    source.knots = {0.0, 0.0, 1.0, 2.0, 2.0};
    const auto result = offsetCurve(source, 1.0);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(result.value().pieces.size(), 1U);
    const auto ends = endpoints(result.value().pieces.front()).value();
    EXPECT_NEAR(ends.start.x, 0.0, 1e-12);
    EXPECT_NEAR(ends.start.y, 1.0, 1e-12);
    EXPECT_NEAR(ends.end.x, 10.0 - std::sqrt(0.75), kRelativeNearestError * 10.0);
    EXPECT_NEAR(ends.end.y, 1.0, kRelativeNearestError * 10.0);
    expectDistances(result.value(), 1.0, kRelativeOffsetSplineTolerance * 10.0, [](Point2 p) {
        return std::min(distanceToSegment(p, {0.0, 0.0}, {10.0, 0.0}),
                        distanceToSegment(p, {10.0, 0.0}, {10.0, 0.5}));
    });
}

Spline rationalEllipse(bool topStart) {
    Spline ellipse;
    ellipse.degree = 2;
    ellipse.controlPoints = {{5.0, 0.0},   {5.0, 2.0},  {0.0, 2.0},  {-5.0, 2.0}, {-5.0, 0.0},
                             {-5.0, -2.0}, {0.0, -2.0}, {5.0, -2.0}, {5.0, 0.0}};
    if (topStart) {
        std::rotate(ellipse.controlPoints.begin(), ellipse.controlPoints.begin() + 2,
                    ellipse.controlPoints.end() - 1);
        ellipse.controlPoints.back() = ellipse.controlPoints.front();
    }
    ellipse.weights = {1.0, std::sqrt(0.5), 1.0, std::sqrt(0.5), 1.0, std::sqrt(0.5),
                       1.0, std::sqrt(0.5), 1.0};
    ellipse.knots = {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 4.0, 4.0, 4.0};
    return ellipse;
}

TEST(FreeOffset, ClosedSplineCutsAreCyclicAndThePieceThroughTheStartComesLast) {
    for (const bool topStart : {false, true}) {
        const auto result = offsetCurve(rationalEllipse(topStart), 1.2);
        ASSERT_TRUE(result.hasValue());
        ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_EQ(result.value().pieces.size(), 2U);
        const double x = std::sqrt(21.0 * (1.0 - (1.2 * 1.2 / 4.0)));
        const auto first = endpoints(result.value().pieces.front()).value();
        const auto last = endpoints(result.value().pieces.back()).value();
        EXPECT_NEAR(first.start.x, topStart ? -x : x, 2e-10);
        EXPECT_NEAR(first.end.x, topStart ? x : -x, 2e-10);
        EXPECT_NEAR(last.start.x, topStart ? x : -x, 2e-10);
        EXPECT_NEAR(last.end.x, topStart ? -x : x, 2e-10);
        for (const auto point : {first.start, first.end, last.start, last.end}) {
            EXPECT_NEAR(point.y, 0.0, 2e-10);
        }
        expectDistances(result.value(), 1.2, kRelativeOffsetSplineTolerance * 10.0, [](Point2 p) {
            return analyticDistance(
                p, [](double t) { return Point2{5.0 * std::cos(t), 2.0 * std::sin(t)}; }, 0.0,
                2.0 * std::numbers::pi);
        });
    }
}

// These regressions used to hang inside offsetCurve. A cooperative timeout
// cannot interrupt it; aborting the test process also works on Windows and
// prevents an unbounded CI run. Ordinary calls finish in well under a second.
auto offsetWithDeadline(const Spline& source, double distance) {
    const std::jthread deadline([](const std::stop_token& stop) {
        std::mutex mutex;
        std::unique_lock lock(mutex);
        std::condition_variable_any wake;
        wake.wait_for(lock, stop, std::chrono::seconds(30), [] { return false; });
        if (!stop.stop_requested()) {
            static_cast<void>(
                std::fputs("offsetCurve exceeded the 30 second regression deadline\n", stderr));
            std::abort();
        }
    });
    return offsetCurve(source, distance);
}

std::vector<Spline> equivalentCorners(double length) {
    Spline linear;
    linear.degree = 1;
    linear.controlPoints = {{0.0, 0.0}, {length, 0.0}, {length, length}};
    linear.knots = {0.0, 0.0, 1.0, 2.0, 2.0};
    Spline stretched = linear;
    stretched.knots = {0.0, 0.0, 0.1, 5.0, 5.0};
    Spline quadratic;
    quadratic.degree = 2;
    quadratic.controlPoints = {{0.0, 0.0}, {length, 0.0}, {length, 0.0}, {length, length}};
    quadratic.knots = {0.0, 0.0, 0.0, 1.0, 2.0, 2.0, 2.0};
    Spline cubic;
    cubic.degree = 3;
    cubic.controlPoints = {{0.0, 0.0},    {length / 2.0, 0.0},    {length, 0.0},   {length, 0.0},
                           {length, 0.0}, {length, length / 2.0}, {length, length}};
    cubic.knots = {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 2.0};
    return {linear, stretched, quadratic, cubic};
}

void expectCornerPieces(const SplineOffset& offset, double length, double distance) {
    ASSERT_EQ(offset.outcome, OffsetOutcome::done);
    ASSERT_EQ(offset.pieces.size(), distance > 0.0 ? 2U : 1U);
    const std::vector<Point2> starts =
        distance > 0.0 ? std::vector<Point2>{{0.0, distance}, {length - distance, distance}}
                       : std::vector<Point2>{{0.0, distance}};
    const std::vector<Point2> ends =
        distance > 0.0
            ? std::vector<Point2>{{length - distance, distance}, {length - distance, length}}
            : std::vector<Point2>{{length - distance, length}};
    const double endpointError = kRelativeNearestError * length;
    for (std::size_t i = 0; i < starts.size(); ++i) {
        const auto bounds = endpoints(offset.pieces[i]);
        ASSERT_TRUE(bounds.hasValue());
        EXPECT_NEAR(bounds.value().start.x, starts[i].x, endpointError);
        EXPECT_NEAR(bounds.value().start.y, starts[i].y, endpointError);
        EXPECT_NEAR(bounds.value().end.x, ends[i].x, endpointError);
        EXPECT_NEAR(bounds.value().end.y, ends[i].y, endpointError);
        const auto closed = isClosed(offset.pieces[i]);
        ASSERT_TRUE(closed.hasValue());
        EXPECT_FALSE(closed.value());
    }
    const double tolerance = kRelativeOffsetSplineTolerance * length;
    expectDistances(offset, distance, tolerance, [length](Point2 point) {
        return std::min(distanceToSegment(point, {0.0, 0.0}, {length, 0.0}),
                        distanceToSegment(point, {length, 0.0}, {length, length}));
    });
    // Check the other direction independently: the kept raw lines and the
    // outer quarter circle must all be covered, not just the returned ends.
    for (int i = 0; i <= 100; ++i) {
        const double t = static_cast<double>(i) / 100.0;
        const double keptLength = distance > 0.0 ? length - distance : length;
        const Point2 horizontal{t * keptLength, distance};
        const Point2 vertical{length - distance, length - (t * keptLength)};
        const auto firstFoot = nearest(offset.pieces.front(), horizontal);
        const auto lastFoot = nearest(offset.pieces.back(), vertical);
        ASSERT_TRUE(firstFoot.hasValue());
        ASSERT_TRUE(lastFoot.hasValue());
        EXPECT_LE(firstFoot.value().distance, tolerance);
        EXPECT_LE(lastFoot.value().distance, tolerance);
        if (distance < 0.0) {
            const double angle = (t - 1.0) * std::numbers::pi / 2.0;
            const Point2 arc{length - (distance * std::cos(angle)), -distance * std::sin(angle)};
            const auto foot = nearest(offset.pieces.front(), arc);
            ASSERT_TRUE(foot.hasValue());
            EXPECT_LE(foot.value().distance, tolerance);
        }
    }
}

TEST(FreeOffset, CornerLoopsSplitEquivalentLinearQuadraticAndCubicSources) {
    // Review round 3: the same L must have the same topology, including the simple
    // quadratic knot with C' = 0 and the cubic Kink with repeated controls.
    for (const double length : {6.0, 10.0}) {
        for (const double distance : {1.0, -1.0}) {
            std::optional<SplineOffset> reference;
            for (const auto& source : equivalentCorners(length)) {
                SCOPED_TRACE(::testing::Message() << "length " << length << " distance " << distance
                                                  << " degree " << source.degree);
                const auto result = offsetWithDeadline(source, distance);
                ASSERT_TRUE(result.hasValue());
                expectCornerPieces(result.value(), length, distance);
                if (reference) {
                    expectSamePieces(*reference, result.value(),
                                     kRelativeOffsetSplineTolerance * length);
                } else {
                    reference = result.value();
                }
            }
        }
    }
}

TEST(FreeOffset, SmallStationaryQuadraticCornerReturnsItsOuterArc) {
    const auto source = equivalentCorners(1.0)[2];
    const auto result = offsetWithDeadline(source, -0.5);
    ASSERT_TRUE(result.hasValue());
    expectCornerPieces(result.value(), 1.0, -0.5);
}

TEST(FreeOffset, StationarySimpleKnotWithOppositeDirectionsGetsTheTipCap) {
    Spline source;
    source.degree = 2;
    source.controlPoints = {{0.0, 0.0}, {1.0, 0.0}, {1.0, 0.0}, {0.5, 0.0}};
    source.knots = {0.0, 0.0, 0.0, 1.0, 2.0, 2.0, 2.0};
    // At the simple knot both first derivatives vanish. The arrival comes
    // from an even derivative and reverses its sign; the cap goes through
    // (1 + |d|, 0), on both sides of the source.
    for (const double distance : {-0.25, 0.25}) {
        const auto result = offsetWithDeadline(source, distance);
        ASSERT_TRUE(result.hasValue());
        ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_EQ(result.value().pieces.size(), 1U);
        const auto& piece = result.value().pieces.front();
        const auto ends = endpoints(piece).value();
        EXPECT_NEAR(ends.start.x, 0.0, kRelativeNearestError);
        EXPECT_NEAR(ends.start.y, distance, kRelativeNearestError);
        EXPECT_NEAR(ends.end.x, 0.5, kRelativeNearestError);
        EXPECT_NEAR(ends.end.y, -distance, kRelativeNearestError);
        expectDistances(result.value(), distance, kRelativeOffsetSplineTolerance,
                        [](Point2 p) { return distanceToSegment(p, {0.0, 0.0}, {1.0, 0.0}); });
        for (int i = 0; i <= 100; ++i) {
            const double angle = (static_cast<double>(i) / 100.0 - 0.5) * std::numbers::pi;
            const Point2 cap{1.0 + (std::fabs(distance) * std::cos(angle)),
                             std::fabs(distance) * std::sin(angle)};
            const auto foot = nearest(piece, cap);
            ASSERT_TRUE(foot.hasValue());
            EXPECT_LE(foot.value().distance, kRelativeOffsetSplineTolerance);
        }
    }
}

TEST(FreeOffset, NearlySmoothClosedSeamHasABoundedSearch) {
    // RS15c: parallela-libera-autocad2-o1-spline-chiusa-fuori. The two
    // exact seam directions differ by about 7e-15 radians. Its tiny arc
    // must not receive the same parameter width as the whole source.
    Spline source;
    source.degree = 3;
    source.controlPoints = {{14.2, 204.6},
                            {20.08356198339369, 198.7364280369946},
                            {42.28887715739082, 195.0878354375045},
                            {53.84961876962468, 226.1467698341874},
                            {28.51909450918712, 243.4533760206427},
                            {4.059534403865763, 228.435977788867},
                            {8.901499118178373, 209.8804986680344},
                            {14.2, 204.6}};
    source.knots = {0.0,
                    0.0,
                    0.0,
                    0.0,
                    24.91947029934625,
                    49.0429028909158,
                    73.79224631655033,
                    95.29038577093102,
                    117.7318652230527,
                    117.7318652230527,
                    117.7318652230527,
                    117.7318652230527};
    const auto result = offsetWithDeadline(source, -2.3);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(result.value().pieces.size(), 1U);
    const auto ends = endpoints(result.value().pieces.front());
    ASSERT_TRUE(ends.hasValue());
    EXPECT_EQ(ends.value().start.x, ends.value().end.x);
    EXPECT_EQ(ends.value().start.y, ends.value().end.y);
}

TEST(FreeOffset, ClosedSquareHasFourOpenInnerPiecesAndOneClosedOuterPiece) {
    Spline square;
    square.degree = 1;
    square.controlPoints = {{0.0, 0.0}, {4.0, 0.0}, {4.0, 4.0}, {0.0, 4.0}, {0.0, 0.0}};
    square.knots = {0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 4.0};
    const std::vector<Point2> innerEnds{{1.0, 1.0}, {3.0, 1.0}, {3.0, 3.0}, {1.0, 3.0}, {1.0, 1.0}};
    for (const double d : {-1.0, 1.0}) {
        const auto result = offsetWithDeadline(square, d);
        ASSERT_TRUE(result.hasValue());
        ASSERT_EQ(result.value().outcome, OffsetOutcome::done);
        ASSERT_EQ(result.value().pieces.size(), d > 0.0 ? 4U : 1U);
        for (std::size_t i = 0; i < result.value().pieces.size(); ++i) {
            const auto ends = endpoints(result.value().pieces[i]).value();
            const auto closed = isClosed(result.value().pieces[i]);
            ASSERT_TRUE(closed.hasValue());
            EXPECT_EQ(closed.value(), d < 0.0);
            if (d < 0.0) {
                EXPECT_EQ(ends.start.x, ends.end.x);
                EXPECT_EQ(ends.start.y, ends.end.y);
            } else {
                EXPECT_NEAR(ends.start.x, innerEnds[i].x, kRelativeNearestError * 4.0);
                EXPECT_NEAR(ends.start.y, innerEnds[i].y, kRelativeNearestError * 4.0);
                EXPECT_NEAR(ends.end.x, innerEnds[i + 1].x, kRelativeNearestError * 4.0);
                EXPECT_NEAR(ends.end.y, innerEnds[i + 1].y, kRelativeNearestError * 4.0);
            }
        }
        expectDistances(result.value(), d, kRelativeOffsetSplineTolerance * 4.0, [](Point2 p) {
            return std::min({distanceToSegment(p, {0.0, 0.0}, {4.0, 0.0}),
                             distanceToSegment(p, {4.0, 0.0}, {4.0, 4.0}),
                             distanceToSegment(p, {4.0, 4.0}, {0.0, 4.0}),
                             distanceToSegment(p, {0.0, 4.0}, {0.0, 0.0})});
        });
    }
}

TEST(FreeOffset, EllipticalArcsUseOnlyTheirOwnSourceAndDomain) {
    const double pi = std::numbers::pi;
    const Ellipse upper{{0.0, 0.0}, {5.0, 0.0}, 0.4, 0.3, pi - 0.3};
    const auto uncut = offsetCurve(upper, 1.2);
    ASSERT_TRUE(uncut.hasValue());
    ASSERT_EQ(uncut.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(uncut.value().pieces.size(), 1U);
    const auto ends = endpoints(uncut.value().pieces.front()).value();
    const double speed = std::hypot(5.0 * std::sin(0.3), 2.0 * std::cos(0.3));
    const double x = 5.0 * std::cos(0.3) - (2.4 * std::cos(0.3) / speed);
    const double y = 2.0 * std::sin(0.3) - (6.0 * std::sin(0.3) / speed);
    EXPECT_NEAR(ends.start.x, x, 3e-13);
    EXPECT_NEAR(ends.start.y, y, 3e-13);
    EXPECT_NEAR(ends.end.x, -x, 3e-13);
    EXPECT_NEAR(ends.end.y, y, 3e-13);
    expectDistances(
        uncut.value(), 1.2, kRelativeOffsetSplineTolerance * 10.0 * std::cos(0.3), [pi](Point2 p) {
            return analyticDistance(
                p, [](double t) { return Point2{5.0 * std::cos(t), 2.0 * std::sin(t)}; }, 0.3,
                pi - 0.3);
        });
    const Ellipse half{{0.0, 0.0}, {5.0, 0.0}, 0.4, -pi / 2.0, pi / 2.0};
    const auto vanished = offsetCurve(half, 2.5);
    ASSERT_TRUE(vanished.hasValue());
    EXPECT_EQ(vanished.value().outcome, OffsetOutcome::vanished);
    const auto cut = offsetCurve(half, 1.2);
    ASSERT_TRUE(cut.hasValue());
    ASSERT_EQ(cut.value().outcome, OffsetOutcome::done);
    EXPECT_EQ(cut.value().pieces.size(), 2U);
}

TEST(FreeOffset, ChecksTheDomainOnRetainedExactPiecesIncludingInteriorExtrema) {
    const Ellipse circle{{0x1p50 - 15.0, 0.0}, {10.0, 0.0}, 1.0, 0.0, 0.0};
    const auto inside = offsetCurve(circle, 9.0);
    ASSERT_TRUE(inside.hasValue());
    EXPECT_EQ(inside.value().outcome, OffsetOutcome::done);
    ASSERT_EQ(inside.value().pieces.size(), 1U);
    auto localCircle = inside.value().pieces.front();
    for (auto& point : localCircle.controlPoints) {
        point.x -= circle.center.x;
    }
    expectDistances(SplineOffset{OffsetOutcome::done, {localCircle}}, 1.0,
                    kRelativeOffsetSplineTolerance * 20.0,
                    [](Point2 p) { return std::hypot(p.x, p.y); });
    const Ellipse outside{
        {0x1p50 - 20.0, 0.0}, {10.0, 0.0}, 1.0, std::numbers::pi, std::numbers::pi};
    const auto beyond = offsetCurve(outside, -1000.0);
    ASSERT_FALSE(beyond.hasValue());
    EXPECT_EQ(beyond.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(beyond.diagnosis().input, 1U);
    Spline quadratic;
    quadratic.degree = 2;
    quadratic.controlPoints = {
        {0x1p50 - 1000.0, -1000.0}, {0x1p50 - 1.0, 0.0}, {0x1p50 - 1000.0, 1000.0}};
    quadratic.knots = {0.0, 0.0, 0.0, 1.0, 1.0, 1.0};
    const auto spline = offsetCurve(quadratic, -600.0);
    ASSERT_FALSE(spline.hasValue());
    EXPECT_EQ(spline.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(spline.diagnosis().input, 1U);
}

TEST(FreeOffset, PairAdapterPreservesUnresolvedCellsWithoutTurningThemIntoNearZones) {
    detail::OffsetPairCurve raw;
    raw.first = 1.0;
    raw.last = std::nextafter(raw.first, 2.0);
    const detail::OffsetPairEnclosure stationary{};
    raw.evaluate = [stationary](double) {
        return stationary;
    };
    raw.enclose = [stationary](double, double) {
        return stationary;
    };
    const auto indivisible = detail::solveOffsetPair(raw, 0x1p-44);
    ASSERT_EQ(indivisible.size(), 1U);
    EXPECT_EQ(indivisible.front().kind, detail::OffsetPairKind::unresolved);
    EXPECT_EQ(indivisible.front().reason, detail::OffsetPairReason::indivisibleParameters);
    EXPECT_EQ(indivisible.front().box.firstLower, raw.first);
    EXPECT_EQ(indivisible.front().box.secondUpper, raw.last);

    const detail::OffsetPairEnclosure infinite{
        {}, {}, exact::unknownInterval(), exact::unknownInterval()};
    raw.enclose = [infinite](double, double) {
        return infinite;
    };
    const auto unknown = detail::solveOffsetPair(raw, 0x1p-44);
    ASSERT_EQ(unknown.size(), 1U);
    EXPECT_EQ(unknown.front().kind, detail::OffsetPairKind::unresolved);
    EXPECT_EQ(unknown.front().reason, detail::OffsetPairReason::infiniteEnvelope);
}

TEST(FreeOffset, RemovesNearStretchWithoutASelfIntersection) {
    Spline quarterCircle;
    quarterCircle.degree = 2;
    quarterCircle.controlPoints = {{1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}};
    quarterCircle.knots = {0.0, 0.0, 0.0, 1.0, 1.0, 1.0};
    quarterCircle.weights = {1.0, std::sqrt(0.5), 1.0};
    for (const double distance : {1.5, 3.0}) {
        const auto result = offsetCurve(quarterCircle, distance);
        ASSERT_TRUE(result.hasValue());
        EXPECT_EQ(result.value().outcome, OffsetOutcome::vanished);
    }
}

TEST(FreeOffset, DiagnosesExactSplineOffsetOutsideTheDomain) {
    Spline line;
    line.degree = 1;
    line.controlPoints = {{0x1p50 - 1.0, 0.0}, {0x1p50 - 1.0, 10.0}};
    line.knots = {0.0, 0.0, 1.0, 1.0};
    const auto result = offsetCurve(line, -1000.0);
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(result.diagnosis().input, 1U);
}

}  // namespace

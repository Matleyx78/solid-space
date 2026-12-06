// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "free_offset_pair.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace {
using namespace solid_space::geom2d;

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
    EXPECT_NEAR(regularEnds.value().start.x, stretchedEnds.value().start.x, kTolerance);
    EXPECT_NEAR(regularEnds.value().start.y, stretchedEnds.value().start.y, kTolerance);
    EXPECT_NEAR(regularEnds.value().end.x, stretchedEnds.value().end.x, kTolerance);
    EXPECT_NEAR(regularEnds.value().end.y, stretchedEnds.value().end.y, kTolerance);
}

TEST(FreeOffset, FindsNonDyadicCusp) {
    Spline cusp;
    cusp.degree = 3;
    cusp.controlPoints = {{0.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {1.0, -3.0}};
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

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline_fit.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace solid_space::geom2d {
namespace {

void expectPointNear(Point2 actual, Point2 expected, double tolerance = 16 * kRelativeFitError) {
    EXPECT_NEAR(actual.x, expected.x, tolerance);
    EXPECT_NEAR(actual.y, expected.y, tolerance);
}

void expectSpline(const Spline& actual, const std::vector<double>& knots,
                  const std::vector<Point2>& points, const std::vector<double>& weights) {
    EXPECT_EQ(actual.degree, 3);
    ASSERT_EQ(actual.knots.size(), knots.size());
    ASSERT_EQ(actual.controlPoints.size(), points.size());
    ASSERT_EQ(actual.weights.size(), weights.size());
    for (std::size_t i = 0; i < knots.size(); ++i) {
        EXPECT_NEAR(actual.knots[i], knots[i], 16 * kRelativeFitError);
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
        expectPointNear(actual.controlPoints[i], points[i]);
        EXPECT_NEAR(actual.weights[i], weights[i], 16 * kRelativeFitError * weights[i]);
    }
}

TEST(SplineJoin, JoinsSegmentsWithSharedControlPoint) {
    const std::vector<ChainPiece> pieces{{Segment{{0.0, 0.0}, {1.0, 0.0}}, false},
                                         {Segment{{1.0, 0.0}, {1.0, 1.0}}, false}};
    const auto joined = joinToSpline(pieces);
    ASSERT_TRUE(joined.hasValue());
    EXPECT_EQ(joined.value().degree, 3);
    EXPECT_EQ(joined.value().controlPoints.size(), 7U);
    EXPECT_EQ(joined.value().controlPoints.front().x, 0.0);
    EXPECT_EQ(joined.value().controlPoints.back().y, 1.0);
}

TEST(SplineJoin, RejectsEmptyChain) {
    const auto joined = joinToSpline({});
    ASSERT_FALSE(joined.hasValue());
    EXPECT_EQ(joined.diagnosis().code, DiagnosisCode::invalidValue);
}

TEST(SplineJoin, RejectsTheScaledWeightRatio) {
    const Spline first{
        3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {1, 1}, {2, 1}, {3, 0}}, {1, 1, 1, 2048}};
    const Spline second{
        3, {0, 0, 0, 0, 1, 1, 1, 1}, {{3, 0}, {4, 1}, {5, 1}, {6, 0}}, {1, 1, 1, 2048}};
    const std::vector<ChainPiece> pieces{{first, false}, {second, false}};
    const auto joined = joinToSpline(pieces);
    ASSERT_FALSE(joined.hasValue());
    EXPECT_EQ(joined.diagnosis().code, DiagnosisCode::invalidValue);
    EXPECT_EQ(joined.diagnosis().input, 0U);
}

TEST(SplineJoin, ValidatesPiecesBeforeUsingTheirDegree) {
    Spline invalid;
    invalid.degree = 11;
    const std::vector<ChainPiece> pieces{{Arc{{0, 0}, 1, 0, 1}, false}, {invalid, false}};
    const auto joined = joinToSpline(pieces);
    ASSERT_FALSE(joined.hasValue());
    EXPECT_EQ(joined.diagnosis().input, 1U);
}

TEST(SplineJoin, AcceptsAnEllipseWhoseNominalSweepWraps) {
    const std::vector<ChainPiece> pieces{{Ellipse{{0, 0}, {2, 0}, 0.5, 0.0, 7.0}, false}};
    const auto joined = joinToSpline(pieces);
    EXPECT_TRUE(joined.hasValue());
}

TEST(SplineJoin, JoinsDeterministicallyGeneratedPiecesInBothDirections) {
    std::vector<Point2> points{{0.0, 0.0}};
    unsigned state = 17;
    for (int i = 0; i < 6; ++i) {
        state = state * 1664525U + 1013904223U;
        points.push_back({points.back().x + 1.0,
                          points.back().y + static_cast<double>((state >> 29U) + 1U) / 8.0});
    }
    std::vector<ChainPiece> forward;
    std::vector<ChainPiece> backward;
    for (std::size_t i = 1; i < points.size(); ++i) {
        forward.push_back({Segment{points[i - 1], points[i]}, false});
    }
    for (std::size_t i = points.size() - 1; i > 0; --i) {
        backward.push_back({Segment{points[i - 1], points[i]}, true});
    }
    const auto joined = joinToSpline(forward);
    const auto reversed = joinToSpline(backward);
    ASSERT_TRUE(joined.hasValue());
    ASSERT_TRUE(reversed.hasValue());
    const auto last = static_cast<double>(forward.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        EXPECT_EQ(pointAt(joined.value(), static_cast<double>(i)).value().x, points[i].x);
        EXPECT_EQ(pointAt(joined.value(), static_cast<double>(i)).value().y, points[i].y);
    }
    for (std::size_t i = 0; i < forward.size(); ++i) {
        for (int sample = 0; sample <= 8; ++sample) {
            const double fraction = static_cast<double>(sample) / 8.0;
            const Point2 expected{points[i].x + fraction * (points[i + 1].x - points[i].x),
                                  points[i].y + fraction * (points[i + 1].y - points[i].y)};
            expectPointNear(pointAt(joined.value(), static_cast<double>(i) + fraction).value(),
                            expected);
            expectPointNear(
                pointAt(reversed.value(), last - static_cast<double>(i) - fraction).value(),
                expected);
        }
    }
}

TEST(SplineJoin, ScalesWeightsAcrossThreePiecesInBothDirections) {
    const Spline middle{
        3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {1, 2}, {2, 2}, {3, 0}}, {1, 1, 1, 2}};
    const std::vector<ChainPiece> forward{
        {Segment{{-1, 0}, {0, 0}}, false}, {middle, false}, {Segment{{3, 0}, {4, 0}}, false}};
    const auto joined = joinToSpline(forward);
    ASSERT_TRUE(joined.hasValue());
    const std::vector<double> knots{0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
    const std::vector<Point2> controls{{-1, 0},       {-2.0 / 3, 0}, {-1.0 / 3, 0}, {0, 0},
                                       {1, 2},        {2, 2},        {3, 0},        {10.0 / 3, 0},
                                       {11.0 / 3, 0}, {4, 0}};
    expectSpline(joined.value(), knots, controls, {1, 1, 1, 1, 1, 1, 2, 2, 2, 2});
    expectPointNear(pointAt(joined.value(), 1.5).value(), {5.0 / 3, 4.0 / 3});

    const std::vector<ChainPiece> backward{
        {Segment{{3, 0}, {4, 0}}, true}, {middle, true}, {Segment{{-1, 0}, {0, 0}}, true}};
    const auto reversed = joinToSpline(backward);
    ASSERT_TRUE(reversed.hasValue());
    auto reversedControls = controls;
    std::ranges::reverse(reversedControls);
    expectSpline(reversed.value(), knots, reversedControls,
                 {1, 1, 1, 1, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5});
    expectPointNear(pointAt(reversed.value(), 1.5).value(), {5.0 / 3, 4.0 / 3});
}

TEST(SplineJoin, ClampsAnUnclampedSplineInBothDirections) {
    const Spline source{
        3, {0, 1, 2, 3, 4, 5, 6, 7}, {{0, 0}, {6, 0}, {0, 6}, {11, 2}}, {1, 1, 1, 2}};
    const std::vector<Point2> controls{{4, 1},        {4, 2},        {2, 4}, {4, 4},
                                       {13.0 / 3, 4}, {14.0 / 3, 4}, {5, 4}};
    const auto joined =
        joinToSpline(std::vector<ChainPiece>{{source, false}, {Segment{{4, 4}, {5, 4}}, false}});
    ASSERT_TRUE(joined.hasValue());
    expectSpline(joined.value(), {3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5}, controls,
                 {1, 1, 1, 7.0 / 6, 7.0 / 6, 7.0 / 6, 7.0 / 6});
    expectPointNear(pointAt(joined.value(), 3.5).value(), {160.0 / 49, 142.0 / 49});

    const auto reversed =
        joinToSpline(std::vector<ChainPiece>{{Segment{{4, 4}, {5, 4}}, true}, {source, true}});
    ASSERT_TRUE(reversed.hasValue());
    auto reversedControls = controls;
    std::ranges::reverse(reversedControls);
    expectSpline(reversed.value(), {0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2}, reversedControls,
                 {1, 1, 1, 1, 6.0 / 7, 6.0 / 7, 6.0 / 7});
    expectPointNear(pointAt(reversed.value(), 1.5).value(), {160.0 / 49, 142.0 / 49});
}

TEST(SplineJoin, RejectsTheFirstPieceWhoseShiftedKnotsExceedTheDomain) {
    const double large = 0x1p50;
    const Spline source{
        3, {0, 0, 0, 0, large, large, large, large}, {{0, 0}, {1, 1}, {2, 1}, {3, 0}}, {}};
    const auto joined =
        joinToSpline(std::vector<ChainPiece>{{source, false}, {Segment{{3, 0}, {4, 0}}, false}});
    ASSERT_FALSE(joined.hasValue());
    EXPECT_EQ(joined.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(joined.diagnosis().input, 1U);
}

TEST(SplineJoin, KeepsEllipseEndsBitForBitInBothDirections) {
    const Ellipse ellipse{{1, 2}, {3, 0.7}, 0.4, 0.3, 2.9};
    const auto ends = endpoints(ellipse).value();
    for (const bool reversed : {false, true}) {
        const auto joined = joinToSpline(std::vector<ChainPiece>{{ellipse, reversed}});
        ASSERT_TRUE(joined.hasValue());
        const Point2 expectedFirst = reversed ? ends.end : ends.start;
        const Point2 expectedLast = reversed ? ends.start : ends.end;
        EXPECT_EQ(joined.value().controlPoints.front().x, expectedFirst.x);
        EXPECT_EQ(joined.value().controlPoints.front().y, expectedFirst.y);
        EXPECT_EQ(joined.value().controlPoints.back().x, expectedLast.x);
        EXPECT_EQ(joined.value().controlPoints.back().y, expectedLast.y);
    }
}

TEST(SplineJoin, RejectsWeightsThatOverflowWhileScaling) {
    const Spline piece{
        3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {1, 1}, {2, 1}, {3, 0}}, {1, 1, 1, 1024}};
    std::vector<ChainPiece> pieces;
    for (int i = 0; i < 110; ++i) {
        Spline shifted = piece;
        for (auto& point : shifted.controlPoints) {
            point.x += 3.0 * static_cast<double>(i);
        }
        pieces.push_back({std::move(shifted), false});
    }
    const auto joined = joinToSpline(pieces);
    ASSERT_FALSE(joined.hasValue());
    EXPECT_EQ(joined.diagnosis().code, DiagnosisCode::invalidValue);
    EXPECT_EQ(joined.diagnosis().input, 0U);
}

TEST(SplineJoin, ReducesLargeEllipseParametersWithoutAccumulatedError) {
    const Ellipse ellipse{{0, 0}, {1, 0}, 0.5, 0.0, 1000000.3};
    const auto joined = joinToSpline(std::vector<ChainPiece>{{ellipse, false}});
    ASSERT_TRUE(joined.hasValue());
    const double sweep = std::fmod(ellipse.endParameter, kFullTurn);
    EXPECT_EQ(joined.value().knots[joined.value().controlPoints.size()], sweep);
}

TEST(SplineJoin, NormalizesEllipseSweepAcrossOppositeParameterSigns) {
    const Ellipse ellipse{{0, 0}, {1, 0}, 0.5, 6.0, -6.0};
    const double expectedSweep = -12.0 + 2.0 * kFullTurn;
    for (const bool reversed : {false, true}) {
        const auto joined = joinToSpline(std::vector<ChainPiece>{{ellipse, reversed}});
        ASSERT_TRUE(joined.hasValue());
        const Spline& spline = joined.value();
        EXPECT_EQ(spline.knots[spline.controlPoints.size()], expectedSweep);
        for (int sample = 0; sample <= 64; ++sample) {
            const double parameter = expectedSweep * static_cast<double>(sample) / 64.0;
            const auto point = pointAt(spline, parameter);
            ASSERT_TRUE(point.hasValue());
            const auto closest = nearest(ellipse, point.value());
            ASSERT_TRUE(closest.hasValue());
            EXPECT_LE(closest.value().distance, kRelativeFitError);
        }
    }
}

}  // namespace
}  // namespace solid_space::geom2d

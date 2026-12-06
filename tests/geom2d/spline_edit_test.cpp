// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace solid_space::geom2d {
namespace {

Spline closedRational(std::vector<double> weights) {
    return {1,
            {0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 4.0},
            {{0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {0.0, 0.0}},
            std::move(weights)};
}

TEST(SplineEdit, RejectsJoinedSeamWeightsBeyondDomain) {
    const auto result = part(closedRational({1.0, 2048.0, 1.0, 1.0, 2048.0}),
                             {Location::inside, 3.0}, {Location::inside, 1.0});
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(result.diagnosis().input, 2U);
}

TEST(SplineEdit, JoinsClosedRationalSplineWithWeightsInsideDomain) {
    const auto result = part(closedRational({1.0, 2.0, 1.0, 1.0, 2.0}), {Location::inside, 3.0},
                             {Location::inside, 1.0});
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().knots, (std::vector<double>{3.0, 3.0, 4.0, 5.0, 5.0}));
    EXPECT_EQ(result.value().controlPoints.size(), 3U);
}

TEST(SplineEdit, InsertionAndElevationPreserveSampledCurve) {
    const Spline spline{2,
                        {0.0, 0.0, 0.0, 1.0, 2.0, 2.0, 2.0},
                        {{0.0, 0.0}, {2.0, 3.0}, {4.0, -1.0}, {6.0, 2.0}},
                        {}};
    const auto inserted = insertKnot(spline, 0.75);
    const auto elevated = elevateDegree(spline, 5);
    ASSERT_TRUE(inserted.hasValue());
    ASSERT_TRUE(elevated.hasValue());
    for (int i = 0; i <= 16; ++i) {
        const double parameter = static_cast<double>(i) / 8.0;
        const auto expected = pointAt(spline, parameter);
        const auto afterInsert = pointAt(inserted.value(), parameter);
        const auto afterElevation = pointAt(elevated.value(), parameter);
        ASSERT_TRUE(expected.hasValue());
        ASSERT_TRUE(afterInsert.hasValue());
        ASSERT_TRUE(afterElevation.hasValue());
        EXPECT_NEAR(afterInsert.value().x, expected.value().x, 1.0e-12);
        EXPECT_NEAR(afterInsert.value().y, expected.value().y, 1.0e-12);
        EXPECT_NEAR(afterElevation.value().x, expected.value().x, 1.0e-12);
        EXPECT_NEAR(afterElevation.value().y, expected.value().y, 1.0e-12);
    }
}

TEST(SplineEdit, PartUsesTheCommonRoundedEndpoints) {
    const Spline spline{3,
                        {0, 0, 0, 0, 1, 2, 2, 2, 2},
                        {{0.1, 0.2}, {1.3, 3.1}, {2.7, 2.9}, {3.9, -1.3}, {5.2, 2.2}},
                        {1, 0.7, 1.3, 0.9, 1}};
    const auto result = part(spline, {Location::inside, 1.5}, {Location::inside, 1.95});
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().controlPoints.front().x, pointAt(spline, 1.5).value().x);
    EXPECT_EQ(result.value().controlPoints.front().y, pointAt(spline, 1.5).value().y);
    EXPECT_EQ(result.value().controlPoints.back().x, pointAt(spline, 1.95).value().x);
    EXPECT_EQ(result.value().controlPoints.back().y, pointAt(spline, 1.95).value().y);
}

TEST(SplineEdit, PartRejectsAnExactlyConstantStretch) {
    const Spline spline{2, {0, 0, 0, 1, 2, 2, 2}, {{1, 1}, {1, 1}, {1, 1}, {3, 0}}, {}};
    const auto result = part(spline, {Location::inside, 0.2}, {Location::inside, 0.8});
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::degenerateCurve);
    EXPECT_EQ(result.diagnosis().input, 2U);
}

TEST(SplineEdit, PartRejectsNonDyadicConstantStretchesExactly) {
    const std::vector<Spline> splines{
        {1, {0, 0, 1, 2, 2}, {{0.1, 0.7}, {0.1, 0.7}, {1, 0}}, {}},
        {1, {0, 0, 1, 2, 2}, {{0.1, 0.7}, {0.1, 0.7}, {1, 0}}, {0.3, 1.7, 0.8}}};
    for (const auto& spline : splines) {
        const auto result = part(spline, {Location::inside, 0.3}, {Location::inside, 0.6});
        ASSERT_FALSE(result.hasValue());
        EXPECT_EQ(result.diagnosis().code, DiagnosisCode::degenerateCurve);
        EXPECT_EQ(result.diagnosis().input, 2U);
    }
}

TEST(SplineEdit, PartRejectsConstantStretchesOfClosedSplinesExactly) {
    const std::vector<Spline> splines{
        {1, {0, 0, 1, 2, 3, 4, 4}, {{0, 0}, {1, 0}, {1, 0}, {0, 1}, {0, 0}}, {}},
        {1, {0, 0, 1, 2, 3, 4, 4}, {{0, 0}, {0.1, 0.7}, {0.1, 0.7}, {0, 1}, {0, 0}}, {}},
        {2,
         {0, 0, 0, 1, 2, 3, 4, 4, 4},
         {{0, 0}, {0.1, 0.7}, {0.1, 0.7}, {0.1, 0.7}, {0, 1}, {0, 0}},
         {1, 0.7, 1.3, 0.9, 1, 1}}};
    for (const auto& spline : splines) {
        const auto result = part(spline, {Location::inside, 1.3}, {Location::inside, 1.6});
        ASSERT_FALSE(result.hasValue());
        EXPECT_EQ(result.diagnosis().code, DiagnosisCode::degenerateCurve);
        EXPECT_EQ(result.diagnosis().input, 2U);
    }
}

TEST(SplineEdit, WholeClosedPartIsClamped) {
    const Spline spline{
        2, {0, 1, 2, 3, 4, 5, 6, 7, 8}, {{0, 0}, {2, 0}, {2, 2}, {0, 2}, {0, 0}, {2, 0}}, {}};
    const auto result = part(spline, {Location::atStart, 2}, {Location::atStart, 2});
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().knots.front(), 2);
    EXPECT_EQ(result.value().knots[2], 2);
    EXPECT_EQ(result.value().knots[result.value().knots.size() - 3], 6);
    EXPECT_EQ(result.value().knots.back(), 6);
}

TEST(SplineEdit, PartDiscardsUnusedEndControls) {
    const Spline spline{2, {0, 0, 0, 0, 1, 2, 2, 2}, {{9, 9}, {0, 0}, {1, 2}, {3, -1}, {4, 0}}, {}};
    const auto result = part(spline, {Location::beforeStart, -1}, {Location::inside, 1.5});
    ASSERT_TRUE(result.hasValue());
    EXPECT_TRUE(magnitude(result.value()).hasValue());
}

TEST(SplineEdit, PartReportsTheOriginalPositionForAnOversizedKnot) {
    const double large = std::ldexp(1.0, 50);
    const Spline spline{1, {0, 0, large, large}, {{0, 0}, {1, 0}}, {}};
    const auto result =
        part(spline, {Location::afterEnd, 2 * large}, {Location::inside, large / 2});
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(result.diagnosis().input, 1U);
}

TEST(SplineEdit, ElevationRejectsExactWeightsOutsideTheDomain) {
    const std::vector<Point2> controls{{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}};
    const std::vector<double> knots{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    for (const auto& weights : std::vector<std::vector<double>>{
             {1, 1, 32, 32, 1, 1},
             {1, 1, 25.0 - std::ldexp(1.0, -12), 25.0 - std::ldexp(1.0, -12), 1, 1}}) {
        const auto result = elevateDegree({3, knots, controls, weights}, 4);
        ASSERT_FALSE(result.hasValue());
        EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
        EXPECT_EQ(result.diagnosis().input, 1U);
    }
}

TEST(SplineEdit, ElevationKeepsPositiveExactWeightsAndTheCurve) {
    const Spline spline{3,
                        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
                        {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
                        {1, 1, 2, 2, 1, 1}};
    const auto result = elevateDegree(spline, 4);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().knots,
              (std::vector<double>{0, 1, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 8, 9}));
    ASSERT_EQ(result.value().controlPoints.size(), 9U);
    ASSERT_EQ(result.value().weights.size(), 9U);
    for (const double weight : result.value().weights) {
        EXPECT_GT(weight, 0.0);
    }
    for (int step = 0; step <= 40; ++step) {
        const double parameter = 3.0 + 3.0 * static_cast<double>(step) / 40.0;
        ASSERT_TRUE(pointAt(spline, parameter).hasValue());
        ASSERT_TRUE(pointAt(result.value(), parameter).hasValue());
        EXPECT_NEAR(pointAt(result.value(), parameter).value().x,
                    pointAt(spline, parameter).value().x, kRelativePointError * 8.0);
        EXPECT_NEAR(pointAt(result.value(), parameter).value().y,
                    pointAt(spline, parameter).value().y, kRelativePointError * 8.0);
    }
}

TEST(SplineEdit, ElevationRejectsAnExactControlPointOutsideTheDomain) {
    const double large = std::ldexp(1.0, 50);
    const Spline spline{3,
                        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
                        {{large, 0}, {large, 0}, {-large, 0}, {0, 0}, {0, 0}, {0, 1}},
                        {}};
    const auto result = elevateDegree(spline, 4);
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(result.diagnosis().input, 1U);
}

TEST(SplineEdit, ElevationKeepsUnusedControlsAndCountsTheirWeights) {
    const std::vector<double> knots{0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7};
    const std::vector<Point2> controls{{-7, 5}, {0, 0},  {1, 2}, {2, -1},
                                       {3, 1},  {4, -2}, {5, 1}, {6, 0}};
    const auto elevated = elevateDegree({3, knots, controls, {3, 1, 1, 1, 8, 8, 1, 1}}, 4);
    ASSERT_TRUE(elevated.hasValue());
    ASSERT_EQ(elevated.value().controlPoints.size(), 12U);
    EXPECT_EQ(elevated.value().controlPoints.front().x, -7.0);
    EXPECT_EQ(elevated.value().controlPoints.front().y, 5.0);

    const auto rejected = elevateDegree({3, knots, controls, {786432, 1, 1, 1, 8, 8, 1, 1}}, 4);
    ASSERT_FALSE(rejected.hasValue());
    EXPECT_EQ(rejected.diagnosis().code, DiagnosisCode::outOfDomain);
    EXPECT_EQ(rejected.diagnosis().input, 1U);
}

TEST(SplineEdit, ElevationHandlesBreaksUnusedControlsAndNonuniformKnots) {
    const std::vector<Spline> splines{
        {2, {0, 0, 0, 1, 1, 1, 2, 2, 2}, {{0, 0}, {1, 1}, {2, 0}, {2, 0}, {3, 1}, {4, 0}}, {}},
        {2, {0, 0, 0, 0, 1, 2, 2, 2}, {{9, 9}, {0, 0}, {1, 2}, {3, -1}, {4, 0}}, {}},
        {3,
         {0, 1, 2, 3, 3.001, 3.002, 3.003, 4, 5, 6, 7, 8},
         {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}, {6, 0}, {7, 2}},
         {}}};
    const std::vector<int> degrees{3, 3, 5};
    for (std::size_t i = 0; i < splines.size(); ++i) {
        SCOPED_TRACE(i);
        const auto result = elevateDegree(splines[i], degrees[i]);
        ASSERT_TRUE(result.hasValue());
        for (const Point2 point : result.value().controlPoints) {
            EXPECT_TRUE(std::isfinite(point.x));
            EXPECT_TRUE(std::isfinite(point.y));
        }
        EXPECT_TRUE(magnitude(result.value()).hasValue());
        for (int step = 0; step <= 40; ++step) {
            const double first = splines[i].knots[static_cast<std::size_t>(splines[i].degree)];
            const double last = splines[i].knots[splines[i].controlPoints.size()];
            const double parameter = first + (last - first) * static_cast<double>(step) / 40.0;
            const auto expected = pointAt(splines[i], parameter);
            const auto actual = pointAt(result.value(), parameter);
            ASSERT_TRUE(expected.hasValue());
            ASSERT_TRUE(actual.hasValue());
            // Both pointAt evaluations have their own rounding allowance; the
            // narrow nonuniform spans amplify their difference at an endpoint.
            EXPECT_NEAR(actual.value().x, expected.value().x, kRelativePointError * 128.0);
            EXPECT_NEAR(actual.value().y, expected.value().y, kRelativePointError * 128.0);
        }
    }
}

TEST(SplineEdit, ElevationPreservesUniformUnclampedSplineThroughSeveralDegrees) {
    const Spline spline{
        3, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}}, {}};
    for (const int degree : {4, 5, 6}) {
        const auto result = elevateDegree(spline, degree);
        ASSERT_TRUE(result.hasValue());
        for (int step = 0; step <= 40; ++step) {
            const double parameter = 3.0 + 3.0 * static_cast<double>(step) / 40.0;
            const auto expected = pointAt(spline, parameter);
            const auto actual = pointAt(result.value(), parameter);
            ASSERT_TRUE(expected.hasValue());
            ASSERT_TRUE(actual.hasValue());
            EXPECT_NEAR(actual.value().x, expected.value().x, kRelativePointError * 5.0);
            EXPECT_NEAR(actual.value().y, expected.value().y, kRelativePointError * 5.0);
        }
    }
}

TEST(SplineEdit, ConsecutivePartsRecomposeDeterministicCurves) {
    const Spline spline{3,
                        {0, 0, 0, 0, 1, 2, 3, 3, 3, 3},
                        {{0, 0}, {1, 2}, {2, -1}, {4, 3}, {5, 0}, {7, 1}},
                        {1, 0.75, 1.25, 0.8, 1.1, 1}};
    const auto first = part(spline, {Location::inside, 0.25}, {Location::inside, 1.5});
    const auto second = part(spline, {Location::inside, 1.5}, {Location::inside, 2.75});
    ASSERT_TRUE(first.hasValue());
    ASSERT_TRUE(second.hasValue());
    for (int step = 0; step <= 20; ++step) {
        const double parameter = 0.25 + 2.5 * static_cast<double>(step) / 20.0;
        const auto& piece = parameter <= 1.5 ? first.value() : second.value();
        ASSERT_TRUE(pointAt(piece, parameter).hasValue());
        ASSERT_TRUE(pointAt(spline, parameter).hasValue());
        EXPECT_NEAR(pointAt(piece, parameter).value().x, pointAt(spline, parameter).value().x,
                    kRelativePointError * 7.0);
        EXPECT_NEAR(pointAt(piece, parameter).value().y, pointAt(spline, parameter).value().y,
                    kRelativePointError * 7.0);
    }
}

TEST(SplineEdit, RayPartsContinueTheSplineIncludingAtAStationaryEnd) {
    const std::vector<Spline> splines{
        {2, {0, 0, 0, 1, 2, 2, 2}, {{0, 0}, {1, 2}, {3, 1}, {4, 0}}, {}},
        {3, {0, 0, 0, 0, 1, 2, 2, 2, 2}, {{0, 0}, {0, 0}, {1, 0}, {2, 1}, {3, 1}}, {}}};
    for (const auto& spline : splines) {
        const auto bothRays =
            part(spline, {Location::beforeStart, -0.5}, {Location::afterEnd, 2.5});
        ASSERT_TRUE(bothRays.hasValue());
        for (const double parameter : {-0.5, -0.25, 0.0, 2.0, 2.25, 2.5}) {
            const auto expected = pointAt(spline, parameter);
            const auto actual = pointAt(bothRays.value(), parameter);
            ASSERT_TRUE(expected.hasValue());
            ASSERT_TRUE(actual.hasValue());
            EXPECT_NEAR(actual.value().x, expected.value().x, kRelativePointError * 4.0);
            EXPECT_NEAR(actual.value().y, expected.value().y, kRelativePointError * 4.0);
        }
    }
}

}  // namespace
}  // namespace solid_space::geom2d

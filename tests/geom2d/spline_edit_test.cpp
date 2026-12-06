// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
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

// One construction allowance plus the two independently rounded pointAt
// evaluations. Magnitudes are those of the input and the returned spline;
// convexity bounds every exact curve point by its spline's magnitude.
void expectSameCurve(const Spline& spline, const Spline& elevated) {
    const auto originalMagnitude = magnitude(spline);
    const auto elevatedMagnitude = magnitude(elevated);
    ASSERT_TRUE(originalMagnitude.hasValue());
    ASSERT_TRUE(elevatedMagnitude.hasValue());
    const double tolerance =
        kRelativePointError * (2.0 * originalMagnitude.value() + elevatedMagnitude.value());
    const auto p = static_cast<std::size_t>(spline.degree);
    for (std::size_t span = p; span < spline.controlPoints.size(); ++span) {
        const double first = spline.knots[span];
        const double last = spline.knots[span + 1];
        if (first == last) {
            continue;
        }
        // Sample each span, including the narrow spans of the regression, and
        // both sides of every repeated knot rather than only a global grid.
        for (int step = 0; step <= 8; ++step) {
            const double parameter = first + (last - first) * static_cast<double>(step) / 8.0;
            SCOPED_TRACE(parameter);
            const auto expected = pointAt(spline, parameter);
            const auto actual = pointAt(elevated, parameter);
            ASSERT_TRUE(expected.hasValue());
            ASSERT_TRUE(actual.hasValue());
            EXPECT_LE(std::hypot(actual.value().x - expected.value().x,
                                 actual.value().y - expected.value().y),
                      tolerance);
        }
    }
}

std::vector<double> expectedElevatedKnots(const Spline& spline, int degree) {
    const double first = spline.knots[static_cast<std::size_t>(spline.degree)];
    const double last = spline.knots[spline.controlPoints.size()];
    std::vector<double> result;
    for (std::size_t i = 0; i < spline.knots.size(); ++i) {
        const double knot = spline.knots[i];
        result.push_back(knot);
        if (knot >= first && knot <= last &&
            (i + 1 == spline.knots.size() || spline.knots[i + 1] != knot)) {
            result.insert(result.end(), static_cast<std::size_t>(degree - spline.degree), knot);
        }
    }
    return result;
}

void expectUnusedControls(const Spline& spline, const Spline& elevated) {
    const auto p = static_cast<std::size_t>(elevated.degree);
    const auto count = elevated.controlPoints.size();
    for (std::size_t i = 0; i < count; ++i) {
        const bool before = elevated.knots[i + p + 1] <= elevated.knots[p];
        const bool after = elevated.knots[i] >= elevated.knots[count];
        if (before || after) {
            const auto source = before ? i : spline.controlPoints.size() - (count - i);
            EXPECT_EQ(std::bit_cast<std::uint64_t>(elevated.controlPoints[i].x),
                      std::bit_cast<std::uint64_t>(spline.controlPoints[source].x));
            EXPECT_EQ(std::bit_cast<std::uint64_t>(elevated.controlPoints[i].y),
                      std::bit_cast<std::uint64_t>(spline.controlPoints[source].y));
        }
    }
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
    for (const int degree : {4, 9, 10}) {
        SCOPED_TRACE(degree);
        const auto result = elevateDegree(spline, degree);
        ASSERT_TRUE(result.hasValue());
        EXPECT_EQ(result.value().knots, expectedElevatedKnots(spline, degree));
        ASSERT_EQ(result.value().controlPoints.size(), static_cast<std::size_t>(3 * degree - 3));
        ASSERT_EQ(result.value().weights.size(), result.value().controlPoints.size());
        for (const double weight : result.value().weights) {
            EXPECT_GT(weight, 0.0);
        }
        expectSameCurve(spline, result.value());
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
    for (const bool reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        Spline spline{3, knots, controls, {3, 1, 1, 1, 8, 8, 1, 1}};
        if (reversed) {
            std::reverse(spline.controlPoints.begin(), spline.controlPoints.end());
            std::reverse(spline.weights.begin(), spline.weights.end());
            std::reverse(spline.knots.begin(), spline.knots.end());
            for (double& knot : spline.knots) {
                knot = -knot;
            }
        }
        const auto elevated = elevateDegree(spline, 4);
        ASSERT_TRUE(elevated.hasValue());
        EXPECT_EQ(elevated.value().knots, expectedElevatedKnots(spline, 4));
        ASSERT_EQ(elevated.value().controlPoints.size(), 12U);
        ASSERT_EQ(elevated.value().weights.size(), 12U);
        const auto unused = reversed ? 11U : 0U;
        EXPECT_EQ(elevated.value().controlPoints[unused].x, -7.0);
        EXPECT_EQ(elevated.value().controlPoints[unused].y, 5.0);
        expectSameCurve(spline, elevated.value());

        spline.weights[reversed ? 7U : 0U] = 786432;
        const auto rejected = elevateDegree(spline, 4);
        ASSERT_FALSE(rejected.hasValue());
        EXPECT_EQ(rejected.diagnosis().code, DiagnosisCode::outOfDomain);
        EXPECT_EQ(rejected.diagnosis().input, 1U);
    }
}

TEST(SplineEdit, ElevationNormalizesExtremeCommonWeightScales) {
    for (const double scale : {std::numeric_limits<double>::denorm_min(), std::ldexp(1.0, 1022)}) {
        const Spline spline{3,
                            {0, 1, 2, 3, 4, 5, 6, 7, 8, 9},
                            {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
                            {scale, scale, 2 * scale, 2 * scale, scale, scale}};
        const auto elevated = elevateDegree(spline, 10);
        ASSERT_TRUE(elevated.hasValue());
        expectSameCurve(spline, elevated.value());
    }
}

TEST(SplineEdit, ElevationKeepsUnusedControlsAtUnclampedRepeatedEnds) {
    const std::vector<Spline> splines{
        {3,
         {0, 1, 2, 3, 3, 4, 5, 6, 7, 8},
         {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
         {}},
        {3,
         {0, 1, 2, 3, 4, 5, 5, 6, 7, 8},
         {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
         {}},
        {1, {0, 1, 2, 3, 3, 4}, {{0, 0}, {1, 1}, {2, 0}, {3, 3}}, {}},
        {3,
         {0, 1, 2, 3, 3, 4, 5, 6, 7, 8},
         {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
         {1, 1, 2, 2, 1, 1}},
        // Several unused controls at both ends, including signed zero.
        {3,
         {0, 1, 2, 3, 3, 3, 4, 5, 5, 5, 6, 7, 8},
         {{-0.0, 0.1}, {0.7, -0.0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}, {-0.0, 0.3},
          {0.9, -0.0}},
         {}}};
    for (std::size_t sample = 0; sample < splines.size(); ++sample) {
        SCOPED_TRACE(sample);
        const auto& spline = splines[sample];
        const auto degrees =
            spline.degree == 1 ? std::vector<int>{2, 10} : std::vector<int>{4, 5, 10};
        for (const int degree : degrees) {
            SCOPED_TRACE(degree);
            const auto result = elevateDegree(spline, degree);
            ASSERT_TRUE(result.hasValue());
            EXPECT_EQ(result.value().knots, expectedElevatedKnots(spline, degree));
            EXPECT_EQ(result.value().weights.empty(), spline.weights.empty());
            expectUnusedControls(spline, result.value());
            expectSameCurve(spline, result.value());
        }
    }
}

TEST(SplineEdit, ElevationCountsUnusedWeightsAtUnclampedRepeatedEnds) {
    for (const bool reversed : {false, true}) {
        SCOPED_TRACE(reversed);
        Spline spline{3,
                      {0, 1, 2, 3, 3, 4, 5, 6, 7, 8, 9},
                      {{-0.0, 0.1}, {0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}},
                      {3, 1, 1, 8, 8, 1, 1}};
        if (reversed) {
            std::reverse(spline.controlPoints.begin(), spline.controlPoints.end());
            std::reverse(spline.weights.begin(), spline.weights.end());
            std::reverse(spline.knots.begin(), spline.knots.end());
            for (double& knot : spline.knots) {
                knot = -knot;
            }
        }
        const auto result = elevateDegree(spline, 4);
        ASSERT_TRUE(result.hasValue());
        expectUnusedControls(spline, result.value());
        expectSameCurve(spline, result.value());
        const auto unused = reversed ? result.value().weights.size() - 1 : 0;
        const auto opposite = reversed ? 0 : result.value().weights.size() - 1;
        // The unused weight is exactly 3, the opposite end's 17/24.
        EXPECT_NEAR(result.value().weights[unused] / result.value().weights[opposite], 72.0 / 17.0,
                    1.0e-14);

        // The input ratio is 3 * 2^18, but retaining the unused pair makes
        // the elevated ratio (18/17) * 2^20, beyond the allowed 2^20.
        spline.weights[reversed ? spline.weights.size() - 1 : 0] = 786432;
        ASSERT_TRUE(magnitude(spline).hasValue());
        const auto rejected = elevateDegree(spline, 4);
        ASSERT_FALSE(rejected.hasValue());
        EXPECT_EQ(rejected.diagnosis().code, DiagnosisCode::outOfDomain);
        EXPECT_EQ(rejected.diagnosis().input, 1U);
    }
}

TEST(SplineEdit, ElevationHandlesBreaksUnusedControlsAndNonuniformKnots) {
    const std::vector<Spline> splines{
        {2, {0, 0, 0, 1, 1, 1, 2, 2, 2}, {{0, 0}, {1, 1}, {2, 0}, {2, 0}, {3, 1}, {4, 0}}, {}},
        {2, {0, 0, 0, 0, 1, 2, 2, 2}, {{9, 9}, {0, 0}, {1, 2}, {3, -1}, {4, 0}}, {}},
        {3,
         {0, 1, 2, 3, 3.001, 3.002, 3.003, 4, 5, 6, 7, 8},
         {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}, {6, 0}, {7, 2}},
         {}}};
    for (const auto& spline : splines) {
        for (int degree = spline.degree + 1; degree <= kMaxSplineDegree; ++degree) {
            SCOPED_TRACE(degree);
            const auto result = elevateDegree(spline, degree);
            ASSERT_TRUE(result.hasValue());
            EXPECT_EQ(result.value().knots, expectedElevatedKnots(spline, degree));
            expectSameCurve(spline, result.value());
        }
    }
}

TEST(SplineEdit, ElevationPreservesUniformUnclampedSplineThroughDegreeTen) {
    const Spline spline{
        3, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, {{0, 0}, {1, 2}, {2, -1}, {3, 1}, {4, -2}, {5, 1}}, {}};
    for (int degree = 4; degree <= kMaxSplineDegree; ++degree) {
        SCOPED_TRACE(degree);
        const auto result = elevateDegree(spline, degree);
        ASSERT_TRUE(result.hasValue());
        EXPECT_EQ(result.value().knots, expectedElevatedKnots(spline, degree));
        expectSameCurve(spline, result.value());
    }
}

// Integer arithmetic fixes the data on every platform (standard random
// distributions do not specify how they map the engine's bits to doubles).
std::uint32_t nextSample(std::uint32_t& state) {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
}

TEST(SplineEdit, ElevationPreservesFixedSeedClampedAndUnclampedRationalCurves) {
    std::uint32_t state = 0x391454U;
    for (int degree = 1; degree < kMaxSplineDegree; ++degree) {
        for (int clamping = 0; clamping < 9; ++clamping) {
            for (const bool rational : {false, true}) {
                SCOPED_TRACE(degree);
                SCOPED_TRACE(clamping);
                SCOPED_TRACE(rational);
                Spline spline;
                spline.degree = degree;
                const auto p = static_cast<std::size_t>(degree);
                const auto count = p + 4;
                double knot = -static_cast<double>(p);
                for (std::size_t i = 0; i < count + p + 1; ++i) {
                    knot += static_cast<double>(1U + nextSample(state) % 4U);
                    spline.knots.push_back(knot);
                }
                // Independently leave each end simple, clamp it, or repeat
                // its knot towards the useful interval without clamping.
                const int startMode = clamping % 3;
                const int endMode = clamping / 3;
                if (startMode == 1) {
                    std::fill_n(spline.knots.begin(), p, spline.knots[p]);
                } else if (startMode == 2) {
                    spline.knots[p + 1] = spline.knots[p];
                }
                if (endMode == 1) {
                    std::fill(spline.knots.begin() + static_cast<std::ptrdiff_t>(count + 1),
                              spline.knots.end(), spline.knots[count]);
                } else if (endMode == 2) {
                    spline.knots[count - 1] = spline.knots[count];
                }
                // Also cover repeated inner knots and scales of coordinates.
                if (degree > 1 && startMode == 1) {
                    spline.knots[p + 2] = spline.knots[p + 1];
                }
                const double scale = std::ldexp(1.0, 10 * (clamping % 4 - 2));
                for (std::size_t i = 0; i < count; ++i) {
                    const double x = static_cast<double>(nextSample(state) % 257U) - 128.0;
                    const double y = static_cast<double>(nextSample(state) % 257U) - 128.0;
                    spline.controlPoints.push_back({scale * x, scale * y});
                    if (rational) {
                        spline.weights.push_back(
                            1.0 + static_cast<double>(nextSample(state) % 17U) / 1024.0);
                    }
                }
                ASSERT_TRUE(magnitude(spline).hasValue());
                for (int target = degree + 1; target <= kMaxSplineDegree; ++target) {
                    SCOPED_TRACE(target);
                    const auto result = elevateDegree(spline, target);
                    ASSERT_TRUE(result.hasValue());
                    EXPECT_EQ(result.value().knots, expectedElevatedKnots(spline, target));
                    EXPECT_EQ(result.value().weights.empty(), !rational);
                    expectUnusedControls(spline, result.value());
                    expectSameCurve(spline, result.value());
                }
            }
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

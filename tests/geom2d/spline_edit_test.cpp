// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"

#include <gtest/gtest.h>

#include <cmath>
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
    const auto result = part(closedRational({1.0, 2.0, 1.0, 1.0, 2.0}),
                             {Location::inside, 3.0}, {Location::inside, 1.0});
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

}  // namespace
}  // namespace solid_space::geom2d

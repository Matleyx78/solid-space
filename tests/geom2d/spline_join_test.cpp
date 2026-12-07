// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline_fit.hpp"

#include <gtest/gtest.h>

namespace solid_space::geom2d {
namespace {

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

}  // namespace
}  // namespace solid_space::geom2d

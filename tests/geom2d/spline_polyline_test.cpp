// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline_fit.hpp"

#include <gtest/gtest.h>

namespace solid_space::geom2d {
namespace {

TEST(SplinePolyline, KeepsUsefulEndsAndKnots) {
    const Spline spline{
        2, {0.0, 0.0, 0.0, 1.0, 1.0, 1.0}, {{0.0, 0.0}, {0.5, 1.0}, {1.0, 0.0}}, {}};
    const auto polyline = toPolyline(spline, 4);
    ASSERT_TRUE(polyline.hasValue());
    ASSERT_GE(polyline.value().vertices.size(), 3U);
    EXPECT_EQ(polyline.value().vertices.front().position.x, 0.0);
    EXPECT_EQ(polyline.value().vertices.back().position.x, 1.0);
}

TEST(SplinePolyline, ChecksPrecisionAfterSpline) {
    const Spline invalid;
    const auto polyline = toPolyline(invalid, -1);
    ASSERT_FALSE(polyline.hasValue());
    EXPECT_EQ(polyline.diagnosis().input, 0U);
}

TEST(SplinePolyline, MeasuresTheWholeStretchRatherThanOnlyItsMiddle) {
    const Spline spline{3,
                        {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0},
                        {{0.0, 0.0}, {1.0, 1.0}, {2.0, -1.0}, {3.0, 0.0}},
                        {}};
    const auto polyline = toPolyline(spline, 10);
    ASSERT_TRUE(polyline.hasValue());
    EXPECT_GT(polyline.value().vertices.size(), 2U);
}

}  // namespace
}  // namespace solid_space::geom2d

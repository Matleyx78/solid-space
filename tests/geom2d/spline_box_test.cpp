// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"

#include <gtest/gtest.h>

#include <cmath>

namespace {

using solid_space::geom2d::kRelativePointError;
using solid_space::geom2d::kRelativeSplineBand;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;

// A quadratic Bezier with C(t) = (8t, 16t(1-t)), scaled by a power of two.
Spline parabola(double scale) {
    return {2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4 * scale, 8 * scale}, {8 * scale, 0}}, {}};
}

TEST(SplineBox, OutwardBoundsTouchTheCurveAtEndpointsAndInteriorExtreme) {
    constexpr int kSamples = 128;
    for (const int exponent : {-20, 0, 20}) {
        const double scale = std::ldexp(1.0, exponent);
        const auto spline = parabola(scale);
        const auto result = bounds(spline);
        ASSERT_TRUE(result.hasValue());
        const auto& box = result.value();
        const double magnitude = 8 * scale;
        const double error = kRelativePointError * magnitude;
        EXPECT_LE(box.min.x, 0);
        EXPECT_LE(box.min.y, 0);
        EXPECT_GE(box.max.x, 8 * scale);
        EXPECT_GE(box.max.y, 4 * scale);
        EXPECT_NEAR(box.min.x, 0, error);
        EXPECT_NEAR(box.min.y, 0, error);
        EXPECT_NEAR(box.max.x, 8 * scale, error);
        EXPECT_NEAR(box.max.y, 4 * scale, error);

        for (int i = 0; i <= kSamples; ++i) {
            const auto point = pointAt(spline, static_cast<double>(i) / kSamples);
            ASSERT_TRUE(point.hasValue());
            EXPECT_GE(point.value().x, box.min.x);
            EXPECT_GE(point.value().y, box.min.y);
            EXPECT_LE(point.value().x, box.max.x);
            EXPECT_LE(point.value().y, box.max.y);
        }

        // N includes the displaced corners and is less than 2M here.
        const double padding = 8 * kRelativeSplineBand * magnitude;
        const Point2 low{box.min.x - padding, box.min.y - padding};
        const Point2 high{box.max.x + padding, box.max.y + padding};
        const auto forward = withinRectangle(spline, low, high);
        const auto reverse = withinRectangle(spline, high, low);
        ASSERT_TRUE(forward.hasValue());
        ASSERT_TRUE(reverse.hasValue());
        EXPECT_TRUE(forward.value());
        EXPECT_EQ(forward.value(), reverse.value());
    }
}

TEST(SplineBox, CrossingAgreesWithGeneratedCurvePointsAndRejectsSeparatedWindows) {
    constexpr int kSamples = 32;
    const auto spline = parabola(1.0);
    for (int i = 1; i < kSamples; ++i) {
        const auto result = pointAt(spline, static_cast<double>(i) / kSamples);
        ASSERT_TRUE(result.hasValue());
        const auto point = result.value();
        // On this parabola |dy/dx| <= 2. In a window of half width 1/32
        // the curve cannot reach a window moved vertically by 1/4.
        constexpr double kHalfSide = 1.0 / 32.0;
        constexpr double kSeparated = 1.0 / 4.0;
        for (const auto offset : {0.0, kSeparated, -kSeparated}) {
            const Point2 low{point.x - kHalfSide, point.y + offset - kHalfSide};
            const Point2 high{point.x + kHalfSide, point.y + offset + kHalfSide};
            const auto forward = meetsRectangle(spline, low, high);
            const auto reverse = meetsRectangle(spline, high, low);
            ASSERT_TRUE(forward.hasValue());
            ASSERT_TRUE(reverse.hasValue());
            EXPECT_EQ(forward.value(), offset == 0.0);
            EXPECT_EQ(forward.value(), reverse.value());
        }
    }
}

TEST(SplineBox, AdjacentKnotsStillIncludeTheInteriorOfTheArc) {
    auto spline = parabola(1.0);
    const double next = std::nextafter(1.0, 2.0);
    spline.knots = {1, 1, 1, next, next, next};
    const auto box = bounds(spline);
    ASSERT_TRUE(box.hasValue());
    EXPECT_GE(box.value().max.y, 4);
    EXPECT_NEAR(box.value().max.y, 4, 8 * kRelativePointError);
    const auto hit = meetsRectangle(spline, {3, 3}, {5, 5});
    ASSERT_TRUE(hit.hasValue());
    EXPECT_TRUE(hit.value());
}

}  // namespace

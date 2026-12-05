// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include <gtest/gtest.h>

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
    Ellipse invalid{{0.0, 0.0}, {1.0, 0.0}, 0.0, 0.0, 0.0};
    const auto bad = offsetCurve(invalid, 0.0);
    ASSERT_FALSE(bad.hasValue());
    EXPECT_EQ(bad.diagnosis().input, 0U);
    const auto zero = offsetCurve(Ellipse{{0.0, 0.0}, {1.0, 0.0}, 1.0, 0.0, 0.0}, 0.0);
    ASSERT_TRUE(zero.hasValue());
    EXPECT_EQ(zero.value().outcome, OffsetOutcome::failed);
}

}  // namespace

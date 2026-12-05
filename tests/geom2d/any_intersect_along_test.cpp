// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_curve.hpp"

#include <gtest/gtest.h>

#include <array>

namespace solid_space::geom2d {
namespace {

TEST(AnyIntersectAlong, PreservesCurveResults) {
    const Curve host = Segment{{0.0, 0.0}, {4.0, 0.0}};
    const std::array<Curve, 2> plain{Segment{{1.0, -1.0}, {1.0, 1.0}},
                                     Segment{{3.0, -1.0}, {3.0, 1.0}}};
    const std::array<AnyCurve, 2> cutters{toAnyCurve(plain[0]), toAnyCurve(plain[1])};
    const auto expected = intersectAlong(host, Extension::none, plain, Extension::none);
    const auto actual = intersectAlong(toAnyCurve(host), Extension::none, cutters, Extension::none);
    ASSERT_TRUE(expected.hasValue());
    ASSERT_TRUE(actual.hasValue());
    ASSERT_EQ(actual.value().cuts.size(), expected.value().cuts.size());
    for (std::size_t i = 0; i < expected.value().cuts.size(); ++i) {
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].point.x, expected.value().cuts[i].point.x);
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].point.y, expected.value().cuts[i].point.y);
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].onHost.parameter,
                         expected.value().cuts[i].onHost.station);
    }
}

TEST(AnyIntersectAlong, OrdersEllipseFromItsStart) {
    const Ellipse host{{0.0, 0.0}, {2.0, 0.0}, 0.5, kFullTurn / 2.0, kFullTurn / 2.0};
    const std::array<AnyCurve, 1> cutters{Segment{{0.0, -2.0}, {0.0, 2.0}}};
    const auto result = intersectAlong(host, Extension::none, cutters, Extension::none);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().cuts.size(), 2U);
    EXPECT_GT(result.value().cuts[0].onHost.parameter, result.value().cuts[1].onHost.parameter);
}

}  // namespace
}  // namespace solid_space::geom2d

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_curve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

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

TEST(AnyIntersectAlong, PreservesExactCurveOrderWhenStationsTie) {
    const double d = 0x1.b9f8e63bdaf17p+0;
    const double radius = std::sqrt(10.0);
    const double height = std::sqrt((radius * radius) - 9.0);
    const Curve host = Segment{{0.0, 0.0}, {10.0, 0.0}};
    const std::array<Curve, 2> plain{Segment{{d, -1.0}, {d, 1.0}},
                                     Circle{{d - 3.0, height}, radius}};
    const std::array<AnyCurve, 2> cutters{toAnyCurve(plain[0]), toAnyCurve(plain[1])};
    const auto expected = intersectAlong(host, Extension::none, plain, Extension::none).value();
    const auto actual =
        intersectAlong(toAnyCurve(host), Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(actual.cuts.size(), expected.cuts.size());
    for (std::size_t i = 0; i < expected.cuts.size(); ++i) {
        EXPECT_EQ(std::bit_cast<std::uint64_t>(actual.cuts[i].point.x),
                  std::bit_cast<std::uint64_t>(expected.cuts[i].point.x));
        ASSERT_EQ(actual.cuts[i].cutters.size(), expected.cuts[i].cutters.size());
        EXPECT_EQ(actual.cuts[i].cutters.front().cutter, expected.cuts[i].cutters.front().cutter);
    }
}

TEST(AnyIntersectAlong, DeterministicallyPreservesEachPlainPair) {
    const Curve host = Segment{{-20.0, 0.0}, {20.0, 0.0}};
    for (int seed = 1; seed <= 32; ++seed) {
        const double x = static_cast<double>((seed * 17) % 31) - 15.0;
        const Curve plainCutter = Segment{{x, -2.0}, {x, 2.0}};
        const std::array<AnyCurve, 1> cutter{toAnyCurve(plainCutter)};
        const auto pair = intersect(toAnyCurve(host), Extension::none, cutter[0], Extension::none);
        const auto along =
            intersectAlong(toAnyCurve(host), Extension::none, cutter, Extension::none);
        ASSERT_TRUE(pair.hasValue());
        ASSERT_TRUE(along.hasValue());
        ASSERT_EQ(along.value().cuts.size(), pair.value().points.size());
        ASSERT_EQ(along.value().cuts.size(), 1U);
        EXPECT_EQ(std::bit_cast<std::uint64_t>(along.value().cuts[0].point.x),
                  std::bit_cast<std::uint64_t>(pair.value().points[0].point.x));
        EXPECT_EQ(along.value().cuts[0].cutters[0].cutter, 0U);
    }
}

}  // namespace
}  // namespace solid_space::geom2d

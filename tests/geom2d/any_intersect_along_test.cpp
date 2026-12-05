// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_curve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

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

TEST(AnyIntersectAlong, KeepsDistinctPointsFromOneEllipseCutter) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const std::array<AnyCurve, 1> cutters{Circle{{-4.0, 5.0}, 5.0}};
    const auto pair = intersect(host, Extension::none, cutters[0], Extension::none).value();
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(along.cuts.size(), pair.points.size());
    ASSERT_EQ(along.cuts.size(), 2U);
    for (std::size_t i = 0; i < along.cuts.size(); ++i) {
        EXPECT_DOUBLE_EQ(along.cuts[i].point.x, pair.points[i].point.x);
        EXPECT_DOUBLE_EQ(along.cuts[i].point.y, pair.points[i].point.y);
        ASSERT_EQ(along.cuts[i].cutters.size(), 1U);
        EXPECT_EQ(along.cuts[i].cutters[0].cutter, 0U);
    }
}

TEST(AnyIntersectAlong, MergesOnlyTheSharedPointOfTwoCutters) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const std::array<AnyCurve, 2> cutters{Segment{{-5.0, 0.0}, {5.0, 0.0}},
                                          Circle{{-4.0, 5.0}, 5.0}};
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(along.cuts.size(), 3U);
    const auto shared = std::find_if(along.cuts.begin(), along.cuts.end(),
                                     [](const auto& cut) { return cut.cutters.size() == 2U; });
    ASSERT_NE(shared, along.cuts.end());
    EXPECT_EQ(shared->cutters[0].cutter, 0U);
    EXPECT_EQ(shared->cutters[1].cutter, 1U);
}

TEST(AnyIntersectAlong, DoesNotMergeRoundedEllipseRoots) {
    const AnyCurve host = Circle{{0.0, 0.0}, 5.0};
    const std::array<AnyCurve, 2> cutters{
        Ellipse{{3.0, 0.0}, {0.0, 4.0}, 0.5},
        Ellipse{{3.0, 0x1p-60}, {0.0, 4.0}, 0.5},
    };
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    const auto sameRoundedPoint =
        std::count_if(along.cuts.begin(), along.cuts.end(),
                      [](const auto& cut) { return cut.point.x == 3.0 && cut.point.y == 4.0; });
    EXPECT_EQ(sameRoundedPoint, 2);
}

TEST(AnyIntersectAlong, DeterministicallyOrdersAndPreservesEllipsePairs) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    for (int i = 1; i < 2000; ++i) {
        const double d = -3.5 + (7.0 * static_cast<double>(i) / 2000.0);
        const double e = std::nextafter(d, std::numeric_limits<double>::infinity());
        const std::array<AnyCurve, 2> cutters{Segment{{d, 0.5}, {d, 3.0}},
                                              Segment{{e, 0.5}, {e, 3.0}}};
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        ASSERT_EQ(along.cuts.size(), 2U);
        EXPECT_EQ(along.cuts[0].cutters[0].cutter, 1U);
        EXPECT_EQ(along.cuts[1].cutters[0].cutter, 0U);
        for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
            const auto pair =
                intersect(host, Extension::none, cutters.at(cutter), Extension::none).value();
            ASSERT_EQ(pair.points.size(), 1U);
            const auto found =
                std::find_if(along.cuts.begin(), along.cuts.end(), [cutter](const auto& cut) {
                    return cut.cutters.size() == 1U && cut.cutters[0].cutter == cutter;
                });
            ASSERT_NE(found, along.cuts.end());
            EXPECT_DOUBLE_EQ(found->point.x, pair.points[0].point.x);
            EXPECT_DOUBLE_EQ(found->point.y, pair.points[0].point.y);
        }
    }
}

}  // namespace
}  // namespace solid_space::geom2d

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/arc_length.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

namespace {

namespace geom2d = solid_space::geom2d;

TEST(EllipseArcLength, CircleHasExpectedLengthAndArea) {
    const geom2d::Ellipse circle{{1.0, -2.0}, {3.0, 4.0}, 1.0, 0.0, geom2d::kFullTurn};
    const auto length = geom2d::length(circle);
    const auto area = geom2d::area(circle);
    ASSERT_TRUE(length.hasValue());
    ASSERT_TRUE(area.hasValue());
    EXPECT_NEAR(length.value(), geom2d::kFullTurn * 5.0, geom2d::kRelativeLengthError * 5.0);
    EXPECT_NEAR(area.value(), 0.5 * geom2d::kFullTurn * 25.0, geom2d::kRelativeAreaError * 25.0);
}

TEST(EllipseArcLength, DistancesFromBothEndsReachTheSamePoint) {
    const geom2d::Ellipse ellipse{{2.0, -1.0}, {4.0, 3.0}, 0.4, 0.3, 2.7};
    const auto total = geom2d::length(ellipse);
    ASSERT_TRUE(total.hasValue());
    const double distance = total.value() * 0.37;
    const auto fromStart = geom2d::pointAtDistance(ellipse, geom2d::MeasuredFrom::start, distance);
    const auto fromEnd =
        geom2d::pointAtDistance(ellipse, geom2d::MeasuredFrom::end, total.value() - distance);
    ASSERT_TRUE(fromStart.hasValue());
    ASSERT_TRUE(fromEnd.hasValue());
    EXPECT_NEAR(fromStart.value().point.x, fromEnd.value().point.x, 0x1p-38);
    EXPECT_NEAR(fromStart.value().point.y, fromEnd.value().point.y, 0x1p-38);
}

TEST(EllipseArcLength, DeterministicGeneratedArcSplitsIntoTwoLengths) {
    std::uint64_t state = 0x13a5b7c9ULL;
    for (int example = 0; example < 12; ++example) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        const double ratio = 0.05 + static_cast<double>(state >> 48U) / 0x1p16 * 0.9;
        const geom2d::Ellipse wholeArc{{0.0, 0.0}, {3.0, 4.0}, ratio, 0.2, 2.8};
        const auto wholeLength = geom2d::length(wholeArc);
        ASSERT_TRUE(wholeLength.hasValue());
        const double distance =
            wholeLength.value() *
            (0.2 + static_cast<double>((state >> 32U) & 0xffffU) / 0x1p16 * 0.6);
        const auto station =
            geom2d::pointAtDistance(wholeArc, geom2d::MeasuredFrom::start, distance);
        ASSERT_TRUE(station.hasValue());
        const geom2d::Ellipse first{wholeArc.center, wholeArc.majorAxis, ratio, 0.2,
                                    station.value().parameter};
        const geom2d::Ellipse second{wholeArc.center, wholeArc.majorAxis, ratio,
                                     station.value().parameter, 2.8};
        const auto firstLength = geom2d::length(first);
        const auto secondLength = geom2d::length(second);
        ASSERT_TRUE(firstLength.hasValue());
        ASSERT_TRUE(secondLength.hasValue());
        EXPECT_NEAR(firstLength.value(), distance, geom2d::kRelativeLengthError * 5.0);
        EXPECT_NEAR(secondLength.value(), wholeLength.value() - distance,
                    geom2d::kRelativeLengthError * 5.0);
        EXPECT_NEAR(wholeLength.value(), firstLength.value() + secondLength.value(),
                    geom2d::kRelativeLengthError * 5.0);
    }
}

TEST(EllipseArcLength, VerySmallRatiosMeetTheLengthContract) {
    const geom2d::Ellipse thin{{0.0, 0.0}, {1.0, 0.0}, 1.0e-6, 1.0, 1.0};
    const geom2d::Ellipse lessThin{{0.0, 0.0}, {1.0, 0.0}, 1.0e-4, 1.0, 1.0};
    const geom2d::Ellipse thinArc{{0.0, 0.0}, {1.0, 0.0}, 1.0e-6, 2.0, 4.0};

    const auto thinLength = geom2d::length(thin);
    const auto lessThinLength = geom2d::length(lessThin);
    const auto arcLength = geom2d::length(thinArc);
    ASSERT_TRUE(thinLength.hasValue());
    ASSERT_TRUE(lessThinLength.hasValue());
    ASSERT_TRUE(arcLength.hasValue());
    EXPECT_NEAR(thinLength.value(), 4.000000000029403610, geom2d::kRelativeLengthError);
    EXPECT_NEAR(lessThinLength.value(), 4.000000201932695375, geom2d::kRelativeLengthError);
    EXPECT_NEAR(arcLength.value(), 0.93020954260387007, geom2d::kRelativeLengthError);
}

TEST(EllipseArcLength, ArcOnlyAFewUlpsWideStaysShort) {
    const std::array<geom2d::Ellipse, 2> arcs = {
        geom2d::Ellipse{{0.0, 0.0}, {1.0, 0.0}, 0.5, 3.6847248606814347, 3.6847248606814351},
        geom2d::Ellipse{{0.0, 0.0}, {1.0, 0.0}, 0.5, 0.20542451924081004, 0.20542451924081007},
    };
    for (const auto& arc : arcs) {
        const auto arcLength = geom2d::length(arc);
        const auto arcArea = geom2d::area(arc);
        ASSERT_TRUE(arcLength.hasValue());
        ASSERT_TRUE(arcArea.hasValue());
        EXPECT_NEAR(arcLength.value(), 0.0, geom2d::kRelativeLengthError);
        EXPECT_NEAR(arcArea.value(), 0.0, geom2d::kRelativeAreaError);
    }
}

}  // namespace

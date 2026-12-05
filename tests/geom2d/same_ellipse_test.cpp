// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_curve.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace solid_space::geom2d {
namespace {

robust::TolerancePolicy policy() {
    return robust::TolerancePolicy::forUnit(1.0).value();
}

TEST(OnSameEllipse, IgnoresParametersAndAcceptsReversedAxis) {
    const std::array ellipses{Ellipse{{1.0, 2.0}, {4.0, 0.0}, 0.5, 0.0, 1.0},
                              Ellipse{{1.0, 2.0}, {-4.0, 0.0}, 0.5, 2.0, 3.0}};
    const auto forward = onSameEllipse(ellipses[0], ellipses[1], policy());
    const auto reverse = onSameEllipse(ellipses[1], ellipses[0], policy());
    ASSERT_TRUE(forward.hasValue());
    ASSERT_TRUE(reverse.hasValue());
    EXPECT_TRUE(forward.value());
    EXPECT_EQ(forward.value(), reverse.value());
}

TEST(OnSameEllipse, AcceptsCircularAxesInDifferentDirections) {
    const Ellipse first{{0.0, 0.0}, {2.0, 0.0}, 1.0, 0.0, 0.0};
    const Ellipse second{{0.0, 0.0}, {0.0, 2.0}, 1.0, 0.0, 0.0};
    const auto result = onSameEllipse(first, second, policy());
    ASSERT_TRUE(result.hasValue());
    EXPECT_TRUE(result.value());
}

TEST(OnSameEllipse, ReportsDegenerateInputsInOrder) {
    const Ellipse degenerate{{0.0, 0.0}, {0.0, 0.0}, 1.0, 0.0, 0.0};
    const Ellipse valid{{0.0, 0.0}, {2.0, 0.0}, 0.5, 0.0, 0.0};
    const auto result = onSameEllipse(degenerate, valid, policy());
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().input, 0U);
    EXPECT_EQ(result.diagnosis().code, DiagnosisCode::degenerateCurve);
}

TEST(OnSameEllipse, IncludesExactEpsilonAndExcludesTheNextDouble) {
    const auto tolerance = robust::TolerancePolicy::forUnit(0.001).value();
    const Ellipse original{{0.0, 0.0}, {4.0, 0.0}, 0.5, 0.0, 0.0};
    const double epsilon = tolerance.epsilon(4.0);
    const double beyond = std::nextafter(epsilon, 1.0);
    const std::array atBoundary{Ellipse{{epsilon, 0.0}, {4.0, 0.0}, 0.5, 1.0, 2.0},
                                Ellipse{{0.0, 0.0}, {4.0, epsilon}, 0.5, 2.0, 3.0},
                                Ellipse{{0.0, 0.0}, {-4.0, epsilon}, 0.5, 3.0, 4.0}};
    const std::array outside{Ellipse{{beyond, 0.0}, {4.0, 0.0}, 0.5, 1.0, 2.0},
                             Ellipse{{0.0, 0.0}, {4.0, beyond}, 0.5, 2.0, 3.0},
                             Ellipse{{0.0, 0.0}, {-4.0, beyond}, 0.5, 3.0, 4.0}};
    const auto* outsideIt = outside.begin();
    for (const auto& boundary : atBoundary) {
        const auto accepted = onSameEllipse(original, boundary, tolerance);
        const auto acceptedReverse = onSameEllipse(boundary, original, tolerance);
        const auto rejected = onSameEllipse(original, *outsideIt, tolerance);
        ASSERT_TRUE(accepted.hasValue());
        ASSERT_TRUE(acceptedReverse.hasValue());
        ASSERT_TRUE(rejected.hasValue());
        EXPECT_TRUE(accepted.value());
        EXPECT_EQ(accepted.value(), acceptedReverse.value());
        EXPECT_FALSE(rejected.value());
        ++outsideIt;
    }
}

}  // namespace
}  // namespace solid_space::geom2d

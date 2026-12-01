// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The contract signatures of the splines built as AutoCAD builds them
// (ADR 0007, point 15; ADR 0023): the public header compiles, and the
// declared functions have the declared signatures.

#include "solid_space/geom2d/spline_fit.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <type_traits>
#include <variant>

namespace geom2d = solid_space::geom2d;

namespace {

// A join takes open curves only: no Circle, and the variant has the five
// alternatives of the contract.
static_assert(std::variant_size_v<geom2d::JoinedCurve> == 5);
static_assert(!std::is_constructible_v<geom2d::JoinedCurve, geom2d::Circle>);

static_assert(std::is_same_v<decltype(&geom2d::fitSpline),
                             geom2d::Result<geom2d::Spline> (*)(const geom2d::FitData&)>);
static_assert(
    std::is_same_v<decltype(&geom2d::kinkSpline),
                   geom2d::Result<geom2d::Spline> (*)(const geom2d::FitData&, std::size_t)>);
static_assert(
    std::is_same_v<decltype(&geom2d::joinToSpline),
                   geom2d::Result<geom2d::Spline> (*)(std::span<const geom2d::ChainPiece>)>);
static_assert(std::is_same_v<decltype(&geom2d::toPolyline),
                             geom2d::Result<geom2d::Polyline> (*)(const geom2d::Spline&, int)>);

static_assert(geom2d::kRelativeFitError == 0x1p-44);
static_assert(geom2d::kRelativeFitError == geom2d::kRelativeSplineBand);

}  // namespace

TEST(Geom2dSplineFitContract, DefaultFitDataIsAnOpenChordFitThroughThePoints) {
    const geom2d::FitData fit;
    EXPECT_TRUE(fit.points.empty());
    EXPECT_EQ(fit.knots, geom2d::KnotParameterization::chord);
    EXPECT_FALSE(fit.startTangent.has_value());
    EXPECT_FALSE(fit.endTangent.has_value());
    EXPECT_FALSE(fit.closed);
    EXPECT_EQ(fit.tolerance, 0.0);
    EXPECT_FALSE(geom2d::ChainPiece{}.reversed);
}

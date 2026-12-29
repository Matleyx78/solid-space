// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The contract signatures of the regions with sides of ellipses and splines
// (ADR 0007, point 15; ADR 0026): the public header compiles, the declared
// functions have the declared signatures, and the accepted overloads of
// boundary.hpp and clipping.hpp are still the ones picked for their own types.

#include "solid_space/geom2d/any_region.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <gtest/gtest.h>

#include <numbers>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;

namespace {

using geom2d::AnyCurve;
using geom2d::AnyLoop;
using geom2d::Curve;
using geom2d::CurveLoop;
using geom2d::CurveLoopPiece;
using geom2d::Extension;
using geom2d::Loop;
using geom2d::Point2;
using geom2d::Result;
using geom2d::Segment;

// Loop keeps its two alternatives; AnyLoop has them and CurveLoop, in this
// order. A Loop does not convert to AnyLoop, as a Curve to AnyCurve.
static_assert(std::variant_size_v<Loop> == 2);
static_assert(std::variant_size_v<AnyLoop> == 3);
static_assert(std::is_same_v<std::variant_alternative_t<0, AnyLoop>, geom2d::Circle>);
static_assert(std::is_same_v<std::variant_alternative_t<1, AnyLoop>, geom2d::Polyline>);
static_assert(std::is_same_v<std::variant_alternative_t<2, AnyLoop>, CurveLoop>);
static_assert(!std::is_constructible_v<AnyLoop, Loop>);
static_assert(std::is_constructible_v<AnyLoop, CurveLoop>);
static_assert(std::is_same_v<decltype(CurveLoopPiece::curve), AnyCurve>);
static_assert(std::is_same_v<decltype(&geom2d::toAnyLoop), AnyLoop (*)(const Loop&)>);

// The origins of the pieces are those of region.hpp.
static_assert(std::is_same_v<decltype(geom2d::AnyRegionLoop::origins),
                             decltype(geom2d::RegionLoop::origins)>);

// Signatures of any_region.hpp.
using DetectAny = Result<geom2d::DetectedAnyBoundary>(Point2, std::span<const AnyCurve>,
                                                      const robust::TolerancePolicy&);
using NestAny = geom2d::ContourNesting(std::span<const AnyLoop>);
using ClipAny = geom2d::RegionClipping(std::span<const Segment>, Extension,
                                       std::span<const AnyLoop>);
static_assert(
    std::is_same_v<decltype(static_cast<DetectAny*>(&geom2d::detectBoundary)), DetectAny*>);
static_assert(std::is_same_v<decltype(static_cast<NestAny*>(&geom2d::nestContours)), NestAny*>);
static_assert(std::is_same_v<decltype(static_cast<ClipAny*>(&geom2d::clipToRegion)), ClipAny*>);

// Vectors of each kind pick their own overload, with no cast: the accepted
// ones for Curve and Loop, the new ones for AnyCurve, AnyLoop and Segment.
template <typename T>
using Many = const std::vector<T>&;
using Policy = const robust::TolerancePolicy&;
static_assert(std::is_same_v<decltype(geom2d::detectBoundary(Point2{}, std::declval<Many<Curve>>(),
                                                             std::declval<Policy>())),
                             Result<geom2d::DetectedBoundary>>);
static_assert(std::is_same_v<decltype(geom2d::detectBoundary(
                                 Point2{}, std::declval<Many<AnyCurve>>(), std::declval<Policy>())),
                             Result<geom2d::DetectedAnyBoundary>>);
static_assert(std::is_same_v<decltype(geom2d::nestContours(std::declval<Many<Loop>>())),
                             geom2d::ContourNesting>);
static_assert(std::is_same_v<decltype(geom2d::nestContours(std::declval<Many<AnyLoop>>())),
                             geom2d::ContourNesting>);
static_assert(
    std::is_same_v<decltype(geom2d::clipToRegion(std::declval<Many<Curve>>(), Extension::extended,
                                                 std::declval<Many<Loop>>())),
                   geom2d::RegionClipping>);
static_assert(
    std::is_same_v<decltype(geom2d::clipToRegion(std::declval<Many<Segment>>(), Extension::extended,
                                                 std::declval<Many<AnyLoop>>())),
                   geom2d::RegionClipping>);

}  // namespace

TEST(Geom2dAnyRegionContract, ResultsStartEmpty) {
    const geom2d::DetectedAnyBoundary boundary;
    EXPECT_EQ(boundary.outcome, geom2d::BoundaryOutcome::notEnclosed);
    EXPECT_TRUE(boundary.loops.empty());
    EXPECT_TRUE(boundary.openEnds.empty());
    EXPECT_TRUE(boundary.skipped.empty());
    EXPECT_EQ(geom2d::AnyRegionLoop{}.depth, 0U);
    EXPECT_FALSE(CurveLoopPiece{}.reversed);
}

// The boundary path of H1 of autocad-retini-curvi: half an ellipse closed by
// a line, as the edges of the HATCH give it.
TEST(Geom2dAnyRegionContract, ALoopHoldsTheEdgesOfAHatch) {
    CurveLoop loop;
    loop.pieces.push_back({.curve = geom2d::Ellipse{.center = {40.0, 30.0},
                                                    .majorAxis = {25.0, 0.0},
                                                    .ratio = 0.48,
                                                    .startParameter = 0.0,
                                                    .endParameter = std::numbers::pi}});
    loop.pieces.push_back({.curve = Segment{{15.0, 30.0}, {65.0, 30.0}}});
    const std::vector<AnyLoop> region{loop};
    ASSERT_TRUE(std::holds_alternative<CurveLoop>(region.front()));
    const auto& pieces = std::get<CurveLoop>(region.front()).pieces;
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_TRUE(std::holds_alternative<geom2d::Ellipse>(pieces.front().curve));
    EXPECT_TRUE(std::holds_alternative<Segment>(pieces.back().curve));
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The contract signatures of the spline and of the lengths (ADR 0007,
// point 15; ADR 0019 and ADR 0020): the public headers compile, and the
// declared functions have the declared signatures. Kept apart from
// contract_test.cpp, like ellipse_contract_test.cpp, because spline.hpp and
// arc_length.hpp overload functions of curves.hpp and ellipse.hpp.

#include "solid_space/geom2d/arc_length.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <gtest/gtest.h>

#include <type_traits>
#include <variant>

namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;

namespace {

// The spline is not a Curve: the variant of curves.hpp keeps its four
// alternatives.
static_assert(std::variant_size_v<geom2d::Curve> == 4);
static_assert(!std::is_constructible_v<geom2d::Curve, geom2d::Spline>);
static_assert(std::is_trivially_copyable_v<geom2d::SplinePosition>);
static_assert(std::is_trivially_copyable_v<geom2d::AxisBox>);

// Signatures of spline.hpp, each overload picked by its type and checked
// without odr-using it.
using MagnitudeOfSpline = geom2d::Result<double>(const geom2d::Spline&);
using EndpointsOfSpline = geom2d::Result<geom2d::Endpoints>(const geom2d::Spline&);
using NearestOnSpline = geom2d::Result<geom2d::SplineNearest>(const geom2d::Spline&,
                                                              geom2d::Point2);
using RectangleOfSpline = geom2d::Result<bool>(const geom2d::Spline&, geom2d::Point2,
                                               geom2d::Point2);

static_assert(std::is_same_v<decltype(static_cast<MagnitudeOfSpline*>(&geom2d::magnitude)),
                             MagnitudeOfSpline*>);
static_assert(std::is_same_v<decltype(static_cast<EndpointsOfSpline*>(&geom2d::endpoints)),
                             EndpointsOfSpline*>);
static_assert(
    std::is_same_v<decltype(static_cast<NearestOnSpline*>(&geom2d::nearest)), NearestOnSpline*>);
static_assert(std::is_same_v<decltype(static_cast<RectangleOfSpline*>(&geom2d::meetsRectangle)),
                             RectangleOfSpline*>);
static_assert(std::is_same_v<decltype(&geom2d::withinRectangle), RectangleOfSpline*>);
static_assert(
    std::is_same_v<decltype(&geom2d::isClosed), geom2d::Result<bool> (*)(const geom2d::Spline&)>);
static_assert(std::is_same_v<decltype(&geom2d::pointAt),
                             geom2d::Result<geom2d::Point2> (*)(const geom2d::Spline&, double)>);
static_assert(std::is_same_v<decltype(&geom2d::bounds),
                             geom2d::Result<geom2d::AxisBox> (*)(const geom2d::Spline&)>);
static_assert(
    std::is_same_v<decltype(&geom2d::part),
                   geom2d::Result<geom2d::Spline> (*)(const geom2d::Spline&, geom2d::SplinePosition,
                                                      geom2d::SplinePosition)>);
static_assert(std::is_same_v<decltype(&geom2d::insertKnot),
                             geom2d::Result<geom2d::Spline> (*)(const geom2d::Spline&, double)>);
static_assert(std::is_same_v<decltype(&geom2d::elevateDegree),
                             geom2d::Result<geom2d::Spline> (*)(const geom2d::Spline&, int)>);

// Signatures of arc_length.hpp.
using LengthOfEllipse = geom2d::Result<double>(const geom2d::Ellipse&);
using LengthOfSpline = geom2d::Result<double>(const geom2d::Spline&);
using EllipseAtDistance = geom2d::Result<geom2d::EllipseStation>(const geom2d::Ellipse&,
                                                                 geom2d::MeasuredFrom, double);
using SplineAtDistance = geom2d::Result<geom2d::SplineStation>(const geom2d::Spline&,
                                                               geom2d::MeasuredFrom, double);

static_assert(
    std::is_same_v<decltype(static_cast<LengthOfEllipse*>(&geom2d::length)), LengthOfEllipse*>);
static_assert(
    std::is_same_v<decltype(static_cast<LengthOfSpline*>(&geom2d::length)), LengthOfSpline*>);
static_assert(std::is_same_v<decltype(static_cast<EllipseAtDistance*>(&geom2d::pointAtDistance)),
                             EllipseAtDistance*>);
static_assert(std::is_same_v<decltype(static_cast<SplineAtDistance*>(&geom2d::pointAtDistance)),
                             SplineAtDistance*>);
static_assert(
    std::is_same_v<decltype(static_cast<LengthOfEllipse*>(&geom2d::area)), LengthOfEllipse*>);
static_assert(
    std::is_same_v<decltype(static_cast<LengthOfSpline*>(&geom2d::area)), LengthOfSpline*>);

// The declared constants: the band stays below the relative tolerance of the
// rule (ADR 0009) and equal to the error of nearest(); the errors of lengths
// and areas are looser than that of a point, and far below the tolerance of
// the screen.
static_assert(geom2d::kMaxSplineDegree == 10);
static_assert(geom2d::kMaxSplineWeightRatio == 0x1p20);
static_assert(geom2d::kRelativeSplineBand == 0x1p-44);
static_assert(4 * geom2d::kRelativeSplineBand == robust::kRelativeTolerance);
static_assert(geom2d::kRelativeSplineBand == geom2d::kRelativeNearestError);
static_assert(geom2d::kRelativeLengthError == 0x1p-40);
static_assert(geom2d::kRelativeAreaError == 0x1p-40);
static_assert(geom2d::kRelativeLengthError > geom2d::kRelativeStationError);

}  // namespace

TEST(Geom2dSplineContract, DefaultSplineIsAnEmptyCubic) {
    const geom2d::Spline spline;
    EXPECT_EQ(spline.degree, 3);
    EXPECT_TRUE(spline.knots.empty());
    EXPECT_TRUE(spline.controlPoints.empty());
    EXPECT_TRUE(spline.weights.empty());
}

TEST(Geom2dSplineContract, ResultsStartInsideTheCurve) {
    EXPECT_EQ(geom2d::SplinePosition{}.location, geom2d::Location::inside);
    EXPECT_EQ(geom2d::SplineNearest{}.position.location, geom2d::Location::inside);
    EXPECT_EQ(geom2d::SplineStation{}.position.location, geom2d::Location::inside);
    EXPECT_EQ(geom2d::EllipseStation{}.location, geom2d::Location::inside);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The contract signatures of the variant of every curve, of the offsets of
// ellipses and splines and of the tangencies and fillets with them (ADR 0007,
// point 15; ADR 0021 and ADR 0022): the public headers compile, the declared
// functions have the declared signatures, and the overloads of the accepted
// headers are still the ones picked for their own types. Kept apart from
// contract_test.cpp, like spline_contract_test.cpp, because these headers
// overload functions of intersection.hpp, offset.hpp and tangency.hpp.

#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/free_offset.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <gtest/gtest.h>

#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;

namespace {

using geom2d::AnyCurve;
using geom2d::Curve;
using geom2d::Ellipse;
using geom2d::Extension;
using geom2d::Point2;
using geom2d::Result;
using geom2d::Spline;

// Curve keeps its four alternatives; AnyCurve has them and the ellipse and
// the spline, in this order. A Curve does not convert to AnyCurve: that is
// what keeps the accepted overloads in charge of their own types.
static_assert(std::variant_size_v<Curve> == 4);
static_assert(std::variant_size_v<AnyCurve> == 6);
static_assert(std::is_same_v<std::variant_alternative_t<0, AnyCurve>, geom2d::Segment>);
static_assert(std::is_same_v<std::variant_alternative_t<1, AnyCurve>, geom2d::Arc>);
static_assert(std::is_same_v<std::variant_alternative_t<2, AnyCurve>, geom2d::Circle>);
static_assert(std::is_same_v<std::variant_alternative_t<3, AnyCurve>, geom2d::PolylineSegment>);
static_assert(std::is_same_v<std::variant_alternative_t<4, AnyCurve>, Ellipse>);
static_assert(std::is_same_v<std::variant_alternative_t<5, AnyCurve>, Spline>);
static_assert(!std::is_constructible_v<AnyCurve, Curve>);
static_assert(std::is_constructible_v<AnyCurve, Ellipse>);
static_assert(std::is_constructible_v<AnyCurve, Spline>);
static_assert(std::is_trivially_copyable_v<geom2d::AnyPosition>);

// Signatures of any_curve.hpp.
static_assert(std::is_same_v<decltype(&geom2d::toAnyCurve), AnyCurve (*)(const Curve&)>);
using IntersectAny = Result<geom2d::AnyIntersections>(const AnyCurve&, Extension, const AnyCurve&,
                                                      Extension);
using IntersectAlongAny = Result<geom2d::AnyHostIntersections>(const AnyCurve&, Extension,
                                                               std::span<const AnyCurve>,
                                                               Extension);
static_assert(
    std::is_same_v<decltype(static_cast<IntersectAny*>(&geom2d::intersect)), IntersectAny*>);
static_assert(std::is_same_v<decltype(static_cast<IntersectAlongAny*>(&geom2d::intersectAlong)),
                             IntersectAlongAny*>);
static_assert(std::is_same_v<decltype(&geom2d::onSameEllipse),
                             Result<bool> (*)(const Ellipse&, const Ellipse&,
                                              const robust::TolerancePolicy&)>);

// The accepted overloads are still picked for their own types.
static_assert(
    std::is_same_v<decltype(geom2d::intersect(std::declval<const Curve&>(), Extension::none,
                                              std::declval<const Curve&>(), Extension::none)),
                   Result<geom2d::PairIntersections>>);
static_assert(
    std::is_same_v<decltype(geom2d::intersect(std::declval<const Ellipse&>(), Extension::none,
                                              std::declval<const Curve&>(), Extension::none)),
                   Result<geom2d::EllipseIntersections>>);
static_assert(
    std::is_same_v<decltype(geom2d::intersect(std::declval<const Ellipse&>(), Extension::none,
                                              std::declval<const Ellipse&>(), Extension::none)),
                   Result<geom2d::EllipseIntersections>>);
static_assert(std::is_same_v<decltype(geom2d::intersectAlong(
                                 std::declval<const Curve&>(), Extension::none,
                                 std::declval<std::span<const Curve>>(), Extension::none)),
                             Result<geom2d::HostIntersections>>);
static_assert(std::is_same_v<decltype(geom2d::magnitude(std::declval<const geom2d::Arc&>())),
                             Result<double>>);
static_assert(std::is_same_v<decltype(geom2d::endpoints(std::declval<const geom2d::Arc&>())),
                             Result<geom2d::Endpoints>>);
static_assert(
    std::is_same_v<decltype(geom2d::intersect(std::declval<const Spline&>(), Extension::none,
                                              std::declval<const Ellipse&>(), Extension::extended)),
                   Result<geom2d::AnyIntersections>>);

// Signatures of free_offset.hpp, next to offsetCurve() of offset.hpp.
using OffsetEllipse = Result<geom2d::SplineOffset>(const Ellipse&, double);
using OffsetSpline = Result<geom2d::SplineOffset>(const Spline&, double);
static_assert(
    std::is_same_v<decltype(static_cast<OffsetEllipse*>(&geom2d::offsetCurve)), OffsetEllipse*>);
static_assert(
    std::is_same_v<decltype(static_cast<OffsetSpline*>(&geom2d::offsetCurve)), OffsetSpline*>);
static_assert(std::is_same_v<decltype(geom2d::offsetCurve(std::declval<const Curve&>(), 1.0)),
                             Result<geom2d::CurveOffset>>);

// Signatures of any_tangency.hpp, next to those of tangency.hpp.
using TangentsOfSpline = Result<geom2d::SplineSolutions>(Point2, const Spline&);
static_assert(std::is_same_v<decltype(static_cast<TangentsOfSpline*>(&geom2d::tangentsFrom)),
                             TangentsOfSpline*>);
static_assert(std::is_same_v<decltype(&geom2d::perpendicularFeet), TangentsOfSpline*>);
using FilletAny = Result<geom2d::AnyFillet>(const AnyCurve&, Point2, const AnyCurve&, Point2,
                                            double);
static_assert(std::is_same_v<decltype(static_cast<FilletAny*>(&geom2d::fillet)), FilletAny*>);
static_assert(std::is_same_v<decltype(geom2d::fillet(std::declval<const Curve&>(), Point2{},
                                                     std::declval<const Curve&>(), Point2{}, 1.0)),
                             Result<geom2d::Fillet>>);

// The declared constants: the tolerance of an offset is of the order of the
// deviation of AutoCAD, far looser than the band and the errors of points;
// the guard on control points is far above a usual offset (64 for an
// ellipse in AutoCAD).
static_assert(geom2d::kRelativeOffsetSplineTolerance == 0x1p-16);
static_assert(geom2d::kRelativeOffsetSplineTolerance > geom2d::kRelativeSplineBand);
static_assert(geom2d::kMaxOffsetControlPoints == 4096);

}  // namespace

TEST(Geom2dAnyCurveContract, ResultsStartInsideTheCurve) {
    EXPECT_EQ(geom2d::AnyPosition{}.location, geom2d::Location::inside);
    EXPECT_EQ(geom2d::AnyPosition{}.parameter, 0.0);
    EXPECT_EQ(geom2d::AnyIntersectionPoint{}.contact, geom2d::Contact::crossing);
    EXPECT_FALSE(geom2d::AnyOverlap{}.whole);
    EXPECT_EQ(geom2d::AnyIntersections{}.omittedBeyondDomain, 0U);
    EXPECT_TRUE(geom2d::AnyHostIntersections{}.cuts.empty());
}

TEST(Geom2dAnyCurveContract, OffsetsAndFilletsStartEmpty) {
    const geom2d::SplineOffset offset;
    EXPECT_EQ(offset.outcome, geom2d::OffsetOutcome::vanished);
    EXPECT_TRUE(offset.pieces.empty());
    const geom2d::AnyFillet fillet;
    EXPECT_EQ(fillet.outcome, geom2d::TangencyOutcome::none);
    EXPECT_FALSE(fillet.semicircle);
    EXPECT_EQ(geom2d::SplinePoint{}.position.location, geom2d::Location::inside);
    const geom2d::SplineSolutions solutions;
    EXPECT_TRUE(solutions.points.empty());
    EXPECT_TRUE(solutions.stretches.empty());
    EXPECT_FALSE(geom2d::SplineStretch{}.whole);
}

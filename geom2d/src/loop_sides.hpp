// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// A closed loop with sides of any kind, as the decisions about regions read it
// (any_region.hpp, CurveLoop and "Checking a loop"; ADR 0026, Decisione, points
// 2 and 4). Internal to geom2d: nothing here is part of the public contract.
// Stage 0.5, package PS2; line_parity.hpp (package PS12) decides on these loops,
// and PS3 (clipToRegion), PS4 (nestContours) and PS7 (the arrangement) use both
// headers without changing them.
//
// What is here:
// - checkedLoopSides(): the checks of "Checking a loop" and the sequence of the
//   sides of an AnyLoop, its joints included;
// - loopFromStretches(): the same sequence from stretches of curves whose ends
//   are exact points or certified intervals, never rounded to doubles (PS7);
// - the vertices, shared by the two sides that meet there: each has an
//   identity (its index), and nothing compares two of them by rounded
//   coordinates;
// - a box of every side that contains it.
//
// The exact path. Every loop here is one exact closed path, so that every
// question about it has one exact answer, or, along a spline, an answer read
// from exact signs (line_parity.hpp). A side runs along a carrier: a whole line,
// a whole circle or ellipse, always counterclockwise, or a spline, always in
// the direction of its parameter. It covers the stretch of its carrier from
// `first` to `second`, two exact points of the carrier. The vertices are exact
// points too, but not always points of the carrier: the end of an Arc, of an
// elliptical arc or of an unclamped spline is rounded by endpoints(), and the
// vertices that PS7 builds are certified only within a box. Where the vertex is
// not the end of the stretch, the straight segment between the two, a gap,
// belongs to the side:
//     vertex `from`, gap, stretch, gap, vertex `to`.
// So the loop is closed exactly, whatever was rounded. A gap is as short as the
// rounding (kRelativePointError times the magnitude, or the box of the vertex):
// moving that end of the piece by less than delta gives the same path without
// it, so an outcome that depends on a gap lies in the band of any_region.hpp
// ("Bands": an end of a piece that is not a double of the data).
//
// A side that is a whole closed curve (a Circle, a whole ellipse, a closed
// spline) starts and ends at one vertex and has no gap, also where that vertex
// is rounded: the two gaps would be the same segment run twice, and cancel.
// So a loop that is a whole ellipse is exact, with no band.
//
// All the computation is in loop_sides.cpp (ADR 0008, point 5). The functions
// allocate, so they are not noexcept.

#include "arrangement.hpp"
#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "ellipse_meaning.hpp"
#include "exact/polynomial.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/any_region.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "spline_meaning.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {

/// The curve that carries a side: a line directed from start to end, a circle
/// or an ellipse run counterclockwise, a spline run by increasing parameter
/// (never null).
using SideCarrier =
    std::variant<LineMeaning, CircleSupport, EllipseSupport, std::shared_ptr<const SplineMeaning>>;

/// A vertex of a loop.
struct LoopVertex {
    /// The exact position: a double of the data or of endpoints(), or an exact
    /// point built by the caller. With a box, a point that stands for the
    /// vertex: any point of the box, for example its centre.
    ExactPoint point;
    /// For a vertex known only within a certified box (PS7: the meeting of two
    /// curves with no exact form), that box.
    std::optional<Box> box;
};

/// A point P(root) of the rational form of an ellipse (ellipse_conic.hpp), as
/// the EllipseRoot of any_pairs.hpp gives it, with the ellipse it is about.
struct EllipseParameter {
    EllipseSupport ellipse;
    exact::RealRoot root;
};

/// A certified interval of the parameter of a spline; lower == upper for a
/// parameter known exactly (an end of the spline).
struct SplineParameter {
    double lower = 0.0;
    double upper = 0.0;
};

/// A point of a carrier, as the end of a stretch of it:
/// - an ExactPoint that lies exactly on a line, a circle or an ellipse;
/// - an EllipseParameter, on a circle or an ellipse: the point lies exactly on
///   it (the ellipse of the root is this one, or another one that meets it);
/// - a Box that contains the point, on a line, a circle or an ellipse;
/// - a SplineParameter, on a spline.
using CurveBound = std::variant<ExactPoint, EllipseParameter, Box, SplineParameter>;

/// A control point in homogeneous coordinates, exact: (w x, w y, w).
struct ExactControl {
    Dyadic x;
    Dyadic y;
    Dyadic w;
};

/// The stretch of a side in one span of its spline, prepared for the decisions
/// as a rational Bezier arc with a parameter s of its own, from 0 to 1. It is
/// written in one way whatever the knots, the common factor of the weights and
/// the direction that give it: the same arc run back, or with other knots, has
/// the same coefficients, so what is computed from them alone is the same, bit
/// for bit.
struct SplineArc {
    /// The control points, exact up to a common positive factor; the weights
    /// are positive.
    std::vector<ExactControl> controls;
    /// The same over the largest weight, rounded correctly: the radius is at
    /// most an ulp, and zero where the quotient is a double.
    std::vector<HomogeneousInterval> coefficients;
    /// True when the weights are not all equal.
    bool rational = false;
    /// True when s runs against the parameter of the spline.
    bool backward = false;
    /// Contains the control points, and so the arc.
    Box box;
    /// No less than |dC/ds| on the arc; positive and finite.
    double speed = 0.0;
};

/// One side of a loop. The members below `box` are prepared for line_parity.cpp.
struct LoopSide {
    /// Which piece of the loop it is: the index in CurveLoop::pieces, or as
    /// LoopPiece::index (winding.hpp) for a Circle or a Polyline, or the one of
    /// SideStretch. Nothing for a joint.
    std::optional<std::size_t> piece;
    /// The piece as given, or the Segment of a joint; nothing for a side made
    /// by loopFromStretches().
    std::optional<AnyCurve> curve;
    /// True when `curve` runs its circle clockwise, against the carrier (an
    /// Arc with a negative sweep, a PolylineSegment with a negative bulge).
    bool clockwise = false;
    SideCarrier carrier;
    /// True when the side is the whole closed carrier: first and second are
    /// then its start.
    bool whole = false;
    /// True when the loop runs the side against the direction of the carrier.
    bool reversed = false;
    /// The vertices where the loop enters and leaves the side.
    std::size_t from = 0;
    std::size_t to = 0;
    /// The stretch of the carrier, in the direction of the carrier.
    ExactPoint first;
    ExactPoint second;
    /// Contains every point of the side, its gaps and the boxes of its
    /// vertices.
    Box box;
    /// The boxes of the gaps next to first and to second, with the box of the
    /// vertex if it has one; nothing where the vertex is the end of the
    /// stretch and has no box.
    std::optional<Box> firstGap;
    std::optional<Box> secondGap;
    /// For a circle or an ellipse: the points where its tangent is horizontal,
    /// strictly inside the stretch, in its direction (both, the lowest first,
    /// when whole).
    std::vector<ExactPoint> turns;
    /// For a spline: the parameters of first and second, and the arcs between
    /// them, one for each span, in the order of the parameter.
    double firstParameter = 0.0;
    double secondParameter = 0.0;
    std::vector<SplineArc> arcs;

    /// The vertex at first, and the one at second.
    [[nodiscard]] std::size_t firstVertex() const noexcept { return reversed ? to : from; }

    [[nodiscard]] std::size_t secondVertex() const noexcept { return reversed ? from : to; }
};

/// A closed loop: the sides in its order, each starting at the vertex where
/// the previous one ends, the first one after the last.
struct LoopSides {
    std::vector<LoopVertex> vertices;
    std::vector<LoopSide> sides;
};

/// The checks of any_region.hpp ("Checking a loop"), then the sides of the
/// loop. A Circle and a Polyline are checked by checkedLoopPieces()
/// (region_parts.hpp). A CurveLoop is checked piece by piece, each one for
/// invalidValue, then for outOfDomain (its data, then the whole circle or
/// ellipse that carries it), and only then dropped if it is exactly a point,
/// in the order of curves.hpp ("Checking the data"). The pieces that are left
/// are joined by joints where their ends (endpoints()) differ. Diagnoses about
/// the given input.
[[nodiscard]] Result<LoopSides> checkedLoopSides(const AnyLoop& loop, std::size_t input);

/// A side of a loop as PS7 gives it: a stretch of a carrier and its place in
/// the loop.
struct SideStretch {
    SideCarrier carrier;
    /// The whole closed carrier, from first to first again.
    bool whole = false;
    /// The ends, in the direction of the carrier. With whole, first is any
    /// point of a circle or an ellipse, and the start of a spline.
    CurveBound first;
    CurveBound second;
    /// True when the loop runs the stretch from second to first.
    bool reversed = false;
    /// The vertices where the loop enters and leaves the stretch.
    std::size_t from = 0;
    std::size_t to = 0;
    std::optional<std::size_t> piece;
};

/// The loop made of these stretches, in the order of the loop. An end that is
/// not an ExactPoint is replaced by an exact point of the carrier within its
/// interval or its box (or as near as the carrier passes to the centre of the
/// box), and the gap to the vertex closes the path. Preconditions (asserted in
/// debug): at least one stretch; each one starts at the vertex where the
/// previous one ends, the first one after the last; no stretch is a point;
/// the bounds are those that CurveBound allows for the carrier, with distinct
/// ends unless whole.
[[nodiscard]] LoopSides loopFromStretches(std::vector<LoopVertex> vertices,
                                          std::vector<SideStretch> stretches);

// ---------------------------------------------------------------------------
// Points and directions on a carrier, shared with line_parity.cpp

/// A box of doubles that contains the exact point.
[[nodiscard]] Box boxOfPoint(const ExactPoint& point);

/// The smallest box that contains both.
[[nodiscard]] Box boxHull(const Box& a, const Box& b) noexcept;

/// A box that contains these control points.
[[nodiscard]] Box boxOfControls(std::span<const ExactControl> controls);

/// The vector rational + radical * sqrt(radicand).
struct RadicalVector {
    ExactVector rational;
    ExactVector radical;
    Dyadic radicand;
};

/// The direction of a point from the centre of a circle, or on the unit circle
/// of an ellipse (ellipse_meaning.hpp), up to a positive factor: the point of a
/// circle or an ellipse run counterclockwise has a direction that turns
/// counterclockwise. The point need not lie on the carrier, but must not be
/// its centre. Precondition: the carrier is a circle or an ellipse.
[[nodiscard]] RadicalVector directionOf(const SideCarrier& carrier, const ExactPoint& point);

/// The direction, as directionOf(), of the point of a root: two polynomials to
/// be read at the root.
struct RootVector {
    exact::Polynomial x;
    exact::Polynomial y;
    exact::RealRoot root;
};

[[nodiscard]] RootVector directionOf(const SideCarrier& carrier, const EllipseParameter& point);

/// A dyadic vector near the direction, with a relative error below about
/// 2^(4 - bits).
[[nodiscard]] ExactVector approximated(const RadicalVector& direction, std::int64_t bits);
[[nodiscard]] ExactVector approximated(const RootVector& direction, std::int64_t bits);

/// The exact point of a circle or of an ellipse in a direction that is not
/// zero.
[[nodiscard]] ExactPoint pointInDirection(const SideCarrier& carrier, const ExactVector& direction);

/// Where an exact point of the carrier of a side lies on the side. For a
/// circle or an ellipse; every point of a whole side is inside. Exact.
enum class SideSpot : std::uint8_t {
    off,
    atFirst,
    inside,
    atSecond,
};

[[nodiscard]] SideSpot spotOnArc(const LoopSide& side, const ExactPoint& point);

}  // namespace solid_space::geom2d::detail

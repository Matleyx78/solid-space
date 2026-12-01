// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0023, request #326.
//
// Splines built as AutoCAD builds them: through fit points (the SPLINE
// command with the Fit method, the Fit data options of SPLINEDIT and its
// Close and Open), with a corner at a fit point (Kink), from lines, arcs and
// elliptical arcs joined to a spline (JOIN with a spline as source, Join of
// SPLINEDIT), and the polyline of convert to Polyline. All are constructions:
// nothing below is a decision but the checks of the data, which are exact.
// The splines returned are those of spline.hpp, and the rule at the top of
// curves.hpp on data of magnitude below 2^-50 holds here too.
//
// What "as AutoCAD" means here was found on the DXF files of AutoCAD in
// Matleyx78/dxf-test-file (ADR 0023, Valutazione): with tolerance zero the
// control points and knots of AutoCAD are reproduced within the declared
// error; with a tolerance the method is ours, since AutoCAD does not publish
// its own (decision D3 of the plan of the 0.8.2 of Tecnigrafo).

#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace solid_space::geom2d {

/// Largest error of a constructed control point, relative to the magnitude M
/// of the input (the fit points, or the pieces of a join): a returned control
/// point differs from the exact one by at most kRelativeFitError * M. Knots
/// built from distances (Chord, Square root) are within kRelativeFitError
/// times the largest knot. 2^-44 is about 5.7e-14.
inline constexpr double kRelativeFitError = 0x1p-44;

/// How the knots follow the fit points (Knots of the SPLINE command; bits 32,
/// 64 and 128 of group code 70 of the DXF).
enum class KnotParameterization : std::uint8_t {
    /// The distances between consecutive fit points (the only one of the old
    /// SPLINE command of the console).
    chord,
    /// Their square roots.
    squareRoot,
    /// One for each step.
    uniform,
};

/// The fit data of a spline, as the SPLINE command collects them and as the
/// DXF stores them (fit points 11/21, tangents 12/22 and 13/23, fit tolerance
/// 44, the parameterization in group code 70).
struct FitData {
    /// The fit points, in order. For a closed spline the first point is not
    /// repeated at the end; a last point exactly equal to the first is the
    /// closing point as the DXF stores it, and is the same as leaving it out.
    std::vector<Point2> points;
    KnotParameterization knots = KnotParameterization::chord;
    /// The direction in which the curve leaves its first point, if given; any
    /// nonzero vector, only its direction counts (the DXF stores a unit
    /// vector).
    std::optional<Point2> startTangent;
    /// The direction in which the curve arrives at its last point, if given.
    /// Not used for a closed spline, whose one tangent is startTangent.
    std::optional<Point2> endTangent;
    bool closed = false;
    /// The fit tolerance: 0 for a curve through the points.
    double tolerance = 0.0;
};

/// The spline of degree 3 through or near the fit points, as AutoCAD makes
/// it. Let the points be Q_0 ... Q_m (for a closed spline Q_m = Q_0, the
/// closing point) and t_0 = 0 < t_1 < ... < t_m their parameters: the
/// cumulative distances between consecutive points (chord), their square
/// roots (squareRoot) or 0, 1, ..., m (uniform), computed exactly and rounded.
///
/// With tolerance 0 the curve passes through every Q_k at t_k, with the knots
/// t_0 ... t_m, repeated four times at the ends (clamped), and m + 3 control
/// points; the two missing conditions are, at each end of an open spline:
/// - a given tangent: the derivative with respect to the parameter is the
///   unit vector of the tangent, times the ratio between the sum of the
///   distances and t_m (1 for chord; for squareRoot and uniform this scale is
///   ours, since no file of AutoCAD shows a tangent with those knots);
/// - no tangent: the second derivative is zero (the natural end).
/// For a closed spline without a tangent the first and second derivatives at
/// the start equal those at the end (the periodic spline of the new SPLINE
/// with Close and of Close of SPLINEDIT); with a tangent, the derivative at
/// both ends is the tangent as above (the closed spline of the old SPLINE of
/// the console, which keeps the tangent in the DXF). The first and the last
/// control points are Q_0 and Q_m, bit for bit; the others are within
/// kRelativeFitError * M of the exact solution of these conditions.
///
/// With a tolerance above 0 the method is ours (decision D3 of the plan of the
/// 0.8.2 of Tecnigrafo): the curve has the same knots, the same number of
/// control points and the same end conditions as with tolerance 0, starts at
/// Q_0 and ends at Q_m bit for bit, and every other fit point lies within
/// tolerance + kRelativeFitError * M of the curve. Among such curves it is the
/// smoothest one that the method finds; which one is not fixed by the
/// contract, and no reference case imposes its control points.
///
/// Diagnosis about the fit data (input 0), in this order: invalidValue for a
/// value (coordinate, tangent, tolerance) that is NaN or infinite, a negative
/// tolerance, fewer than two points (three for a closed spline), two
/// consecutive points that are exactly the same point, or a tangent that is
/// the zero vector; outOfDomain for a coordinate or a tolerance of magnitude
/// beyond robust::kMaxCoordinate.
[[nodiscard]] Result<Spline> fitSpline(const FitData& fit);

/// The spline of Kink of SPLINEDIT at fit point index: the fit points are
/// split at that point, each part is the spline through its points with
/// tolerance 0, whose derivatives at its two ends are those of fitSpline(fit)
/// with tolerance 0 at the same parameters (so the corner is not visible until
/// a control point moves), and the two parts are one spline with the knot of
/// that point repeated four times between two equal control points (F9 of
/// autocad-splinedit). The knots are those of fitSpline(); no fit data remain.
///
/// Diagnosis as fitSpline() (input 0); invalidValue for an index that is not
/// an inner point of an open spline, or not a point of a closed one (input 1).
[[nodiscard]] Result<Spline> kinkSpline(const FitData& fit, std::size_t index);

/// A curve that JOIN with a spline as source can take: a closed Circle or a
/// whole ellipse cannot, as in AutoCAD ("Select any open curves").
using JoinedCurve = std::variant<Segment, Arc, PolylineSegment, Ellipse, Spline>;

/// A curve of a chain to join, taken in its direction or reversed.
struct ChainPiece {
    JoinedCurve curve;
    bool reversed = false;
};

/// The one spline made of a chain of curves, as JOIN with a spline as source
/// and Join of SPLINEDIT make it: the pieces in the given order, each in its
/// direction or reversed; the start of each piece is replaced by the end of
/// the one before (the caller has decided that they touch: no tolerance is
/// used and the gap is not checked, as for joinAligned() of coincidence.hpp).
///
/// The result, as in the files of AutoCAD (ADR 0023, Valutazione):
/// - its degree is the highest of the splines in the chain, and at least 3;
///   a spline of lower degree is raised as elevateDegree() does;
/// - it is rational when any piece is not a spline or is a rational spline,
///   with weight 1 for the control points of lines and of nonrational
///   splines;
/// - a straight piece is one span of parameter length 1, with its control
///   points evenly spaced; an arc or an elliptical arc is split into equal
///   spans of at most a quarter of a turn of its parameter, each the
///   rational quadratic arc (weights 1, cos(d / 2), 1) raised to degree 3,
///   of parameter length d; a spline keeps its knots, shifted so that they go
///   on from the piece before (a reversed spline has its knots mirrored);
/// - the first piece starts at parameter 0 unless it is a spline, which keeps
///   its first knot; each junction is a knot repeated degree times with one
///   control point, the shared end;
/// - it is open, even when the chain closes, and has no fit data.
/// Control points within kRelativeFitError * M of the exact ones, with M the
/// magnitude of the pieces; the ends of the pieces are those of endpoints(),
/// bit for bit.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about pieces[i]
/// (input i), in input order, as each one is checked; invalidValue for a
/// whole ellipse, an empty chain, or a result with a weight ratio beyond
/// kMaxSplineWeightRatio (input 0).
[[nodiscard]] Result<Spline> joinToSpline(std::span<const ChainPiece> pieces);

/// The polyline of convert to Polyline of SPLINEDIT, with a precision from 0
/// to 99 (AutoCAD asks "Specify a precision <10>"). Its vertices are points
/// of the curve, within kRelativePointError (curves.hpp), at the knots inside
/// the useful interval and at parameters that halve the useful interval as
/// often as needed, as AutoCAD places them (F4 and F5 of autocad-splinedit),
/// until no point of the curve is farther from the polyline than
///     0.004 * D * 10^(-precision / 21),
/// with D the diagonal of bounds(). The formula is ours: it matches the
/// largest distances of F4 and F5, but the number of vertices of AutoCAD is
/// not guaranteed. All the bulges are 0; a closed spline gives a closed
/// polyline, without repeating its first vertex.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue for a precision outside 0..99 (input 1).
[[nodiscard]] Result<Polyline> toPolyline(const Spline& spline, int precision);

}  // namespace solid_space::geom2d

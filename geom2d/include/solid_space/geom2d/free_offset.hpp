// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0022, request #328.
//
// The parallel curve (offset) of an ellipse, of an elliptical arc and of a
// spline, as OFFSET of AutoCAD makes it: a list of splines of degree 3,
// nonrational and nonperiodic, that approximate the exact parallel curve
// within a declared tolerance. The parallel curve of an ellipse is not an
// ellipse, and that of a spline is not a spline: the result is a
// construction, never exact.
//
// The distance is signed, as in offset.hpp: positive to the left of the
// curve, negative to its right, looking along its direction. An ellipse runs
// counterclockwise, so left is inside. The caller turns a side point into a
// sign; for an open curve, with the side of the point with respect to the
// tangent at the nearest point (nearest() of ellipse.hpp and spline.hpp).
//
// The decisions of an offset (how many pieces, which parts are kept, whether
// anything is left, whether a piece is closed) follow the band of the spline
// (spline.hpp; ADR 0019, point 4) for the spline and, by the decision of the
// project lead of 2026-12-01 (ADR 0022, point 4), for the ellipse too: the
// parallel curve of an ellipse is a curve of degree 8, beyond the exact tools.
// delta = kRelativeSplineBand * N, with N the largest of the magnitude of the
// curve (ellipse.hpp, spline.hpp), |distance| and the absolute coordinates of
// the point concerned.
//
// Checking the data: the curve as its header says (input 0); then the
// distance (input 1): invalidValue when it is NaN or infinite, outOfDomain
// when its magnitude is beyond robust::kMaxCoordinate.

#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/offset.hpp"
#include "solid_space/geom2d/spline.hpp"

#include <cstddef>
#include <vector>

namespace solid_space::geom2d {

/// The tolerance of an offset, relative to its size: every returned piece and
/// its exact counterpart are within T = kRelativeOffsetSplineTolerance * S of
/// each other (each point of either is within T of the other). S is the
/// larger of |distance| and the longer side of the bounding box of the curve
/// as given (the exact one: for a whole ellipse, its major axis). 2^-16 is
/// about 1.5e-5: about 7.6e-4 on O1 of autocad-curve-modifica (AutoCAD about
/// 1e-3) and 6.8e-4 on O5 of autocad-curve-modifica-2 (AutoCAD 5.6e-4), so
/// about as many control points as AutoCAD.
inline constexpr double kRelativeOffsetSplineTolerance = 0x1p-16;

/// The largest number of control points of a returned piece. An offset that
/// would need more, to stay within the tolerance, fails (a very thin ellipse,
/// a spline with thousands of spans): a guard against exploding results, far
/// above the dozens of control points of a usual offset.
inline constexpr std::size_t kMaxOffsetControlPoints = 4096;

/// The offset of an ellipse or of a spline.
struct SplineOffset {
    /// done, vanished, or failed (see offsetCurve() below).
    OffsetOutcome outcome = OffsetOutcome::vanished;
    /// With done, the pieces of the result (at least one), in order along
    /// the curve from its start; a piece that passes through the start of a
    /// closed curve is a single piece and comes last. Each piece:
    /// - has degree 3, no weights (nonrational) and clamped knots; its
    ///   interior knots are not fixed by the contract;
    /// - runs in the direction of the curve;
    /// - is closed (its first and last control points are the same, bit for
    ///   bit) exactly when the curve is closed (a whole ellipse, a closed
    ///   spline) and nothing of its parallel curve is removed: then it is the
    ///   only piece, and it starts at the offset of the start of the curve;
    /// - has at most kMaxOffsetControlPoints control points, all within
    ///   robust::kMaxCoordinate;
    /// - lies within the tolerance of kRelativeOffsetSplineTolerance of its
    ///   exact piece, and its two ends (pointAt() at the ends, see
    ///   spline.hpp) lie within kRelativeNearestError * max(N, |p|) of the
    ///   exact ends p.
    std::vector<Spline> pieces;
};

/// OFFSET of an ellipse, of an elliptical arc (offsetCurve(ellipse, ...)) or
/// of a spline (offsetCurve(spline, ...)), at a signed distance.
///
/// The exact result.
/// 1. The raw parallel curve: every point C(t) + distance * n(t) of the
///    curve as given (never its extension), with n(t) the unit normal to the
///    left of the tangent. At a corner of a spline, that is every point of
///    the curve where the two one-sided directions differ (an inner knot
///    repeated degree or degree + 1 times, Kink of SPLINEDIT, or a cusp inside
///    a span, where the derivative vanishes and the direction turns back:
///    #348), the two one-sided offsets are joined by the arc of radius
///    |distance| centred at the corner, on the side of the offset, so the raw
///    curve is connected. When the two directions are opposite (a cusp), the
///    arc is the half circle through the corner plus |distance| times the
///    direction in which the curve arrives there: the cap around the tip. So a
///    corner does not depend on how the DXF parameterizes the curve. At the
///    ends of an open curve nothing is added.
/// 2. The pieces: the raw curve without its points that are closer than
///    |distance| to the curve as given. What is left are the points of the raw
///    curve at distance exactly |distance| from the curve; its connected
///    parts, without those that are a single point, are the pieces. So the
///    loops (the tails, swallowtails) of an offset toward the inside beyond
///    the smallest radius of curvature are removed, and the pieces end where
///    the raw curve crosses itself, as O5 of autocad-curve-modifica-2 (two open
///    splines). A curve that crosses itself loses also the parts of the raw
///    curve near its crossings: AutoCAD may differ there (not tried).
/// 3. Outcomes: done with the pieces; vanished when nothing is left (an
///    ellipse toward the inside at a distance of at least its minor
///    semi-axis); failed, with no piece, when the distance is zero (the
///    result would be the curve itself; OFFSET of AutoCAD asks for a positive
///    distance) or when a piece would need more than kMaxOffsetControlPoints
///    control points.
///
/// Band (#347). Outside it the outcome, the number of pieces, whether each is
/// closed and the ends of the pieces (within their error) are those of the
/// exact result. Free inside it, and only there, whether a point r of the raw
/// curve is kept, when either
/// - r is removed by rule 2, but its distance from the curve is less than
///   |distance| by at most delta (the raw curve only grazes the distance:
///   near the cusp of a swallowtail, a piece that the raw curve only grazes);
///   or
/// - r is kept by rule 2 and lies within delta of a point of the raw curve
///   that is removed (near an end of a piece, a cut where the raw curve
///   touches or crosses itself, pieces whose exact ends are within delta of
///   each other).
/// Every other point is decided as rule 2 says: a point of the raw curve at
/// distance |distance| from the curve, farther than delta from every removed
/// point, is kept, so the regular parallel curve (the offset of a circle, of a
/// convex curve toward the outside) is never free. A reference case does not
/// impose either branch inside the band.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the curve
/// (input 0); invalidValue or outOfDomain about the distance (input 1), as
/// above. Also outOfDomain (input 1) when a piece cannot lie within
/// robust::kMaxCoordinate (no piece is silently dropped), decided on the
/// exact pieces, since the control points of an approximation may lie outside
/// its exact piece (#349, an input outside any real use: docs/CONTRATTI.md,
/// "Buchi visibili e no"). With T of kRelativeOffsetSplineTolerance:
/// outOfDomain when a point of an exact piece has a coordinate of magnitude
/// beyond robust::kMaxCoordinate + T; done, with every control point within
/// robust::kMaxCoordinate, when every point of every exact piece has its
/// coordinates of magnitude below robust::kMaxCoordinate - T; in between,
/// either (band), and a reference case does not impose one.
[[nodiscard]] Result<SplineOffset> offsetCurve(const Ellipse& ellipse, double distance);

/// See offsetCurve() of an ellipse above: the same rules for a spline.
[[nodiscard]] Result<SplineOffset> offsetCurve(const Spline& spline, double distance);

}  // namespace solid_space::geom2d

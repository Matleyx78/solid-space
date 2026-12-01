// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0022, request #328.
//
// The points of tangency and the feet of the perpendiculars from a point to a
// spline (the snaps Tangent and Perpendicular), and the fillet between any two
// curves of the plane (FILLET with ellipses and splines). tangency.hpp does
// not change: for two curves of curves.hpp the fillet below is its fillet().
//
// What is exact and what is rounded. Every decision about a spline follows
// the band of the spline (spline.hpp; ADR 0019, point 4), and every decision
// of a fillet with an ellipse follows the same band, by the decision of the
// project lead of 2026-12-01 (ADR 0022, point 4): the centres of the circles
// tangent to an ellipse lie on its parallel curve, of degree 8, beyond the
// exact tools. delta = kRelativeSplineBand * N, with N the largest of the
// magnitudes of the curves (each by its own header), the absolute coordinates
// of the given points and the radius. Points are rounded within
// kRelativeNearestError * max(N, |p|) of the exact point p, unless a function
// says otherwise.
//
// Checking the data, in increasing Diagnosis::input order (each function
// numbers its inputs): each curve as its own header says, each point for
// invalidValue and outOfDomain, as side() (side.hpp) checks its point.

#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/geom2d/tangency.hpp"

#include <vector>

namespace solid_space::geom2d {

/// A point of a spline found from a given point.
struct SplinePoint {
    /// Within kRelativeNearestError * max(N, |p|) of the exact point p.
    Point2 point;
    /// Its position on the spline as given (atStart, inside, atEnd), with a
    /// parameter whose point (pointAt()) lies within the same distance of p.
    SplinePosition position;
};

/// The points of tangency of the lines through a point to a spline as given
/// (never its extension): the snap Tangent, which then takes the one nearest
/// the cursor, as AutoCAD does.
///
/// The exact points are the points q of the curve whose tangent line passes
/// through the point: at a corner (spline.hpp, nearest()) and at an end, either
/// one-sided tangent; q is the point itself when it lies on the curve. They
/// are listed in order along the spline from its start (for a closed spline,
/// around it from its start).
///
/// Band: outside it the list holds the exact points, one each, in that order.
/// Free inside it: where two exact points lie within delta of each other, or
/// the tangent line at a point of the curve passes within delta of the given
/// point without passing through it, or the given point lies within delta of
/// the curve, any number of points may be listed there, each one a point q
/// of the curve whose tangent line passes within delta of the given point.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue or outOfDomain about the point (input 1), as
/// tangentsFrom() of tangency.hpp numbers them.
[[nodiscard]] Result<std::vector<SplinePoint>> tangentsFrom(Point2 point, const Spline& spline);

/// The feet of the perpendiculars from a point to a spline as given (never
/// its extension): the snap Perpendicular, which then takes the one nearest
/// the cursor.
///
/// The exact feet are the points q of the curve where point - q is
/// orthogonal to the tangent (at a corner and at an end, to either one-sided
/// tangent); q is the point itself when it lies on the curve. They are
/// listed in order along the spline from its start, as tangentsFrom().
/// nearest() (spline.hpp) returns one of them or an end.
///
/// Band: as tangentsFrom(), with "point - q orthogonal to the tangent within
/// delta" in place of "the tangent line through the point".
///
/// Diagnosis as tangentsFrom().
[[nodiscard]] Result<std::vector<SplinePoint>> perpendicularFeet(Point2 point,
                                                                 const Spline& spline);

/// A point of tangency of a fillet on a curve of any kind.
struct AnyTangencyPoint {
    /// Rounded within kRelativeNearestError * max(N, |p|) (within
    /// kRelativePointError for two curves of curves.hpp, as tangency.hpp).
    Point2 point;
    /// Where the exact point lies on the curve as given, and how far along it
    /// (any_curve.hpp).
    AnyPosition position;
};

/// A fillet between two curves of any kind: the fields of Fillet
/// (tangency.hpp), with the positions of any_curve.hpp.
struct AnyFillet {
    TangencyOutcome outcome = TangencyOutcome::none;
    // The fields below are meaningful only with TangencyOutcome::found.

    /// Centre of the fillet circle; with radius zero, the corner.
    Point2 center;
    /// The radius asked for (for a semicircle, as in Fillet).
    double radius = 0.0;
    /// The points of tangency. With keepFirst and keepSecond, their positions
    /// tell how to cut or extend each curve so that it ends at the fillet: an
    /// elliptical arc along its ellipse, a spline with part() (spline.hpp),
    /// on a ray when the point lies beyond an end.
    AnyTangencyPoint onFirst;
    AnyTangencyPoint onSecond;
    /// The part of each curve that the fillet keeps, as KeptPart says. A whole
    /// ellipse and a closed spline, like a Circle, have no ends: the value
    /// says only on which side of the point of tangency, in the direction of
    /// the curve, it continues the fillet.
    KeptPart keepFirst = KeptPart::fromStart;
    KeptPart keepSecond = KeptPart::fromStart;
    /// True only for the semicircle of two parallel straight curves.
    bool semicircle = false;
    /// The fillet arc and its bulge, as in Fillet, within kRelativeArcError
    /// for two curves of curves.hpp and within kRelativeNearestError *
    /// max(N, |p|) otherwise.
    Arc arc;
    double bulge = 0.0;
};

/// FILLET between two curves of any kind, on the sides that the picks show.
/// Each curve is taken with its extension (an elliptical arc with its
/// ellipse, an open spline with its two rays), so the curves need not meet.
///
/// - Two curves of curves.hpp: the result of fillet() of tangency.hpp, bit
///   for bit, with each station as the parameter.
/// - Otherwise (an ellipse or a spline, two ellipses included: FILLET of
///   AutoCAD refuses two ellipses, and Tecnigrafo refuses them before calling)
///   the rules of fillet() of tangency.hpp, with these changes:
///   1. Rule 1 (two parallel straight curves) does not apply.
///   2. Rule 2 (radius zero): the candidates are the common points of the two
///      extended curves, as intersect() of any_curve.hpp gives them; a shared
///      stretch gives infinitelyMany.
///   3. Rule 3: the candidates are the circles of the radius tangent to both
///      extended curves, at points where each curve has a tangent (not at a
///      corner of a spline). The side of a curve that a pick shows is
///      side() (side.hpp) for a curve of curves.hpp; for an ellipse, left
///      inside its whole carrying ellipse and right outside, as for a
///      circle; for a spline, the side of the pick with respect to the
///      tangent line of the spline at its point nearest the pick (nearest() of
///      spline.hpp, on the curve as given), looking along the spline: the
///      local side. A pick on the spline (within delta) shows no side:
///      ambiguousPick. A circle lies on a side of a curve near its point of
///      tangency (TangentCircle). When the candidates are infinitely many
///      (the curves share a stretch): infinitelyMany. Among the candidates on
///      the sides shown, the one nearest the picks, as tangentCircleNear()
///      chooses; none when there is no candidate.
///   4. Rule 4 (the shorter arc) unchanged.
///   5. Rule 5 (the part to keep) unchanged, with t the direction of the curve
///      at its point of tangency: each curve keeps the part that continues
///      the arc. An elliptical arc extends along its ellipse as an arc along
///      its circle; a spline extends along its rays as a straight curve, so it
///      gives radiusTooLarge when it would turn back on a ray. Without an arc
///      to continue (rule 2), the part of an elliptical arc follows the rule
///      of an arc, with the directions of the unit circle of its ellipse
///      (F^-1, see Ellipse); the part of a spline is the one, from its start
///      to the corner or from the corner to its end, that holds the point of
///      the spline nearest the pick (nearest()); a nearest point at the
///      corner (within delta) gives ambiguousPick.
///
/// Band: every decision of the rules above that involves an ellipse or a
/// spline (which candidates exist, the sides, the nearest candidate, the parts
/// kept, the locations, infinitelyMany) is fixed outside the band and free
/// inside it, deterministic but not fixed by the contract.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the first
/// curve (input 0) or the second (input 1); invalidValue when the radius is
/// negative or not finite, outOfDomain when it is beyond kMaxCoordinate
/// (input 2); invalidValue or outOfDomain about pickFirst (input 3) or
/// pickSecond (input 4). Also outOfDomain (input 2) for a centre, a point of
/// tangency or a point of the arc beyond kMaxCoordinate, as in tangency.hpp.
[[nodiscard]] Result<AnyFillet> fillet(const AnyCurve& first, Point2 pickFirst,
                                       const AnyCurve& second, Point2 pickSecond, double radius);

}  // namespace solid_space::geom2d

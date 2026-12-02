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
    /// parameter whose point (pointAt()) lies within the same distance of p,
    /// or as SplinePosition says when the doubles cannot hold the point (#337).
    SplinePosition position;
};

/// A stretch of a spline whose points are all solutions (#350): a straight
/// spline whose line passes through the given point (every tangent line
/// passes through it), an arc of a circle seen from its centre (every point
/// is a foot of a perpendicular).
struct SplineStretch {
    /// True when the stretch is the whole of a closed spline; from and to are
    /// then its start.
    bool whole = false;
    /// The ends of the stretch, in the direction of the spline.
    SplinePoint from;
    SplinePoint to;
};

/// The solutions found from a given point on a spline: isolated points and
/// stretches, as AnyIntersections (any_curve.hpp) holds common points and
/// shared stretches. An empty result means no solution; a continuum of
/// solutions is a stretch, never an empty list or a sample of points (#350).
struct SplineSolutions {
    /// The isolated solutions, in order along the spline from its start (for
    /// a closed spline, around it from its start).
    std::vector<SplinePoint> points;
    /// The stretches, in the order of their start along the spline. Their
    /// ends are not repeated in points.
    std::vector<SplineStretch> stretches;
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
/// When every point of a stretch of the curve is an exact point (a straight
/// stretch on a line through the given point), the stretch is one
/// SplineStretch, from its first to its last point, and not a list of points
/// (#350).
///
/// Band: outside it the result holds the exact points, one each, and the
/// exact stretches, in that order. Free inside it: where two exact points lie
/// within delta of each other, or the tangent line at a point of the curve
/// passes within delta of the given point without passing through it, or the
/// given point lies within delta of the curve, any number of points may be
/// listed there, each one a point q of the curve whose tangent line passes
/// within delta of the given point; where the tangent lines of every point of
/// a stretch pass within delta of the given point without all passing through
/// it, the stretch may be given as a SplineStretch, as points, or not at all.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue or outOfDomain about the point (input 1), as
/// tangentsFrom() of tangency.hpp numbers them.
[[nodiscard]] Result<SplineSolutions> tangentsFrom(Point2 point, const Spline& spline);

/// The feet of the perpendiculars from a point to a spline as given (never
/// its extension): the snap Perpendicular, which then takes the one nearest
/// the cursor.
///
/// The exact feet are the points q of the curve where point - q is
/// orthogonal to the tangent (at a corner and at an end, to either one-sided
/// tangent); q is the point itself when it lies on the curve. They are
/// listed in order along the spline from its start, and a stretch of feet (an
/// arc of a circle seen from its centre) is a SplineStretch, as
/// tangentsFrom(). nearest() (spline.hpp) returns one of them, an end, or a
/// corner: a corner where point - q is orthogonal to neither one-sided
/// tangent is a candidate of nearest() but not a foot, and is not listed here
/// (#363), so the snap Perpendicular keeps its meaning.
///
/// Band: as tangentsFrom(), with "point - q orthogonal to the tangent within
/// delta" in place of "the tangent line through the point".
///
/// Diagnosis as tangentsFrom().
[[nodiscard]] Result<SplineSolutions> perpendicularFeet(Point2 point, const Spline& spline);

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
///      ambiguousPick. When that nearest point is a corner (spline.hpp,
///      nearest()), the side is taken with respect to each one-sided tangent
///      line: when the two sides differ, ambiguousPick (#351), and the caller
///      asks for a pick that shows one side. A circle lies on a side of a curve near its point of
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
///      (F^-1, see Ellipse); the part of an open spline is the one, from its
///      start to the corner or from the corner to its end, that holds the
///      point of the spline nearest the pick (nearest()); a nearest point at
///      the corner (within delta) gives ambiguousPick. A whole ellipse and a
///      closed spline have no ends (#355): they use the local test of a whole
///      circle, the sign of dot(pick - P, t) with t the direction of the curve
///      at the corner P (toEnd when positive, fromStart when negative); at a
///      corner of the spline, with each one-sided direction, and when the two
///      signs differ, or one is zero: ambiguousPick. The value then says only
///      on which side of P the curve continues, as for a Circle, whatever the
///      parameter of the seam.
///
/// Band: every decision of the rules above that involves an ellipse or a
/// spline is fixed outside the band and free inside it, deterministic but not
/// fixed by the contract. Decision by decision (#352), with e =
/// kRelativeNearestError * max(N, |p|) the error of the returned points:
/// - which candidates exist, and infinitelyMany: the centres of the
///   candidates are the common points of the two loci of the points at the
///   radius from each extended curve, on the sides shown. A crossing of the two
///   loci is a candidate, and a shared stretch of them gives infinitelyMany,
///   both fixed; where the loci touch, or come within delta of each other
///   without meeting, or stay within delta of each other along a stretch
///   without sharing it, a candidate may exist there or not, and the outcome
///   may be infinitelyMany or not;
/// - the sides (rule 3): fixed when the pick is farther than delta from each
///   tangent line used; free otherwise (a side or ambiguousPick);
/// - the nearest candidate: the score of tangentCircleNear() (tangency.hpp)
///   on the returned points, a tie to the first candidate in order along the
///   first curve. Fixed when the exact scores of two candidates differ by
///   more than 8 * e * (D + e), with D the largest distance between a pick and
///   a point of tangency of the two; free otherwise;
/// - the shorter arc (rule 4): fixed unless the two points of tangency are
///   within delta of each other or of the two ends of a diameter;
/// - the parts kept (rule 5): with an arc to continue, fixed; without one,
///   fixed when the pick is farther than delta from the line through P
///   perpendicular to t (each one-sided t at a corner), for an elliptical arc
///   when its pick direction is farther than delta / M radians from the ends of
///   the intervals compared, and for an open spline when the nearest point is
///   farther than delta from the corner; free otherwise (a part or
///   ambiguousPick);
/// - the locations: as AnyPosition (any_curve.hpp) says, free within delta of
///   an end.
/// Where a decision of rules 1 to 5 of tangency.hpp is exact for curves of
/// curves.hpp, it stays exact here for those curves.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the first
/// curve (input 0) or the second (input 1); invalidValue when the radius is
/// negative or not finite, outOfDomain when it is beyond kMaxCoordinate
/// (input 2); invalidValue or outOfDomain about pickFirst (input 3) or
/// pickSecond (input 4). Also outOfDomain (input 2) for a centre, a point of
/// tangency or the point m of the bulge form beyond kMaxCoordinate, as in
/// tangency.hpp (#353): the data of the result are checked, not every point
/// of the arc, as for an Arc and a PolylineSegment, so a found fillet may
/// have points of its arc beyond kMaxCoordinate between m and its ends, and
/// the caller writes it as it is, as an arc or with the bulge. The band of m
/// is that of tangency.hpp with kRelativeNearestError in place of
/// kRelativeArcError: when the exact midpoint m of the arc has a coordinate of
/// magnitude beyond kMaxCoordinate - kRelativeNearestError * max(N, |p|),
/// found and outOfDomain (input 2) are both allowed; with found, m
/// reconstructed from the returned doubles is within the domain.
[[nodiscard]] Result<AnyFillet> fillet(const AnyCurve& first, Point2 pickFirst,
                                       const AnyCurve& second, Point2 pickSecond, double radius);

}  // namespace solid_space::geom2d

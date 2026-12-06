// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0019, request #325.
//
// The spline of the plane: the SPLINE entity of the DXF, a NURBS curve of
// degree 1 to 10. It is kept apart from Curve (curves.hpp), like Ellipse
// (ellipse.hpp): the functions of the other headers do not take it, and
// nothing in those headers changes.
//
// What is exact and what is rounded. The meaning of a spline is exact: the
// curve defined below from its doubles. Unlike the curves of curves.hpp and
// the ellipse, the decisions about a spline are not exact for every input
// (decision of the project lead, 2026-12-01; ADR 0019, point 4, an exception
// to ADR 0013, point 1): each one is fixed by the contract outside a band of
// width delta = kRelativeSplineBand * N, where N is the magnitude of the
// inputs, and free inside it, deterministic but not fixed, as the band of
// ADR 0013, point 4. Each function below states its band. Two decisions are
// exact all the same, because they cost nothing: isClosed() and the checks of
// the data. Constructions (points, parameters, distances, the control points
// of a returned spline) are rounded within the errors declared here and in
// curves.hpp, and the rule at the top of curves.hpp on data of magnitude
// below 2^-50 holds here too.
//
// Checking the data, in the order of curves.hpp ("Checking the data"), input
// by input. Within a spline, in this order:
// - invalidValue: degree outside 1..kMaxSplineDegree; fewer than degree + 1
//   control points; a number of knots other than (control points) +
//   degree + 1; weights neither empty nor one per control point; a value
//   that is NaN or infinite; knots that decrease; an empty useful interval
//   (see Spline); an inner knot (a value strictly between u_p and u_n, see
//   Spline) repeated more than degree + 1 times, or repeated degree + 1 times
//   between two control points that are not exactly the same point (with
//   knots[j] the first of the repeated knots, the control points j - 1 and
//   j), either of which would break the curve in two; a weight that is not
//   greater than zero. The knots of an end (equal to u_p or to u_n) may be
//   repeated more than degree + 1 times (#335): the control points that the
//   curve then does not use (see Spline) are checked like the others, for
//   their values and their domain, but do not change the curve;
//   An inner knot repeated degree + 1 times between two equal control points
//   is the corner that Kink of SPLINEDIT writes (F9 of autocad-splinedit):
//   the curve stays whole;
// - outOfDomain: a coordinate of a control point or a knot of magnitude
//   beyond robust::kMaxCoordinate; a largest weight more than
//   kMaxSplineWeightRatio times the smallest;
// - degenerateCurve: the curve is exactly a single point, that is all the
//   control points that the curve uses (see Spline) are the same point
//   (decided exactly). Unused control points do not count (#335).
// A point or a parameter given with a spline is checked after it, for
// invalidValue and outOfDomain only, as side() (side.hpp) checks its point.

#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"

#include <vector>

namespace solid_space::geom2d {

/// The highest degree of a spline, as in the SPLINE of AutoCAD.
inline constexpr int kMaxSplineDegree = 10;

/// The largest ratio between the largest and the smallest weight of a
/// rational spline (2^20, about a million). Scaling all the weights by the
/// same factor does not change the curve, so only the ratio matters.
inline constexpr double kMaxSplineWeightRatio = 0x1p20;

/// The width of the band of the decisions about a spline, relative to the
/// magnitude N of the inputs: delta = kRelativeSplineBand * N. 2^-44 is
/// about 5.7e-14, four times below the relative tolerance of the rule
/// (robust::kRelativeTolerance, ADR 0009), equal to kRelativeNearestError
/// (ellipse.hpp).
inline constexpr double kRelativeSplineBand = 0x1p-44;

/// A spline as the SPLINE entity of the DXF stores it in the plane: degree
/// (group code 71), knots (40), control points (10 and 20) and weights (41).
/// The flags of group code 70 (closed, periodic, rational, the knot
/// parameterization) and the fit data (fit points, tangents, tolerances) say
/// how the spline was made and do not change the curve (ADR 0059 of
/// Tecnigrafo, point 1): Tecnigrafo keeps them, geom2d does not take them.
///
/// Exact meaning. Let p = degree, n the number of control points P_i,
/// u_0 ... u_(n+p) the knots and w_i the weights (all 1 when weights is
/// empty). Let N_(i,p) be the B-spline basis functions of degree p on the
/// knots, by the recurrence of Cox and de Boor, with the useful interval
/// [u_p, u_n] closed at both ends. The curve is
///     C(u) = sum_i N_(i,p)(u) w_i P_i / sum_i N_(i,p)(u) w_i,
/// for u in the useful interval, computed exactly from the doubles (the
/// knots, weights and coordinates are never rounded). It runs from its start
/// C(u_p) to its end C(u_n) in the direction of increasing u. The knots need
/// not be clamped (repeated degree + 1 times at the ends): an unclamped spline
/// written by another program has the same meaning, and its ends are not
/// control points.
///
/// The control points that the curve uses are the P_i whose basis function
/// is not zero on a part of the useful interval of positive length, that is
/// u_i < u_n and u_(i+p+1) > u_p. With the knot of an end repeated more than
/// degree + 1 times, the first (or the last) control points are not used: they
/// stay in the data, as the DXF stores them, and do not change the curve
/// (#335). A spline is clamped at an end when the knot of that end appears at
/// least degree + 1 times; that end is then the first (or the last) control
/// point that the curve uses.
///
/// The spline is closed when its exact start and end are the same point
/// (isClosed()). Its extension is then itself, as for a Circle. The extension
/// of an open spline is the curve and two rays along its end tangents: the
/// ray from the start in the direction opposite to the one in which the curve
/// leaves its start, and the ray from the end in the direction in which the
/// curve arrives at its end (the limits of the directions of the chords, so
/// they exist even where the derivative vanishes). This is how EXTEND of
/// AutoCAD prolongs a spline (ADR 0019, point 3). On the rays the parameter
/// goes on with the speed of the curve at its end: the point at distance s
/// from the end along the end ray has parameter u_n + s / |C'(u_n)|, the one at
/// distance s from the start along the start ray u_p - s / |C'(u_p)|, with C'
/// the one-sided derivative at the end (taken from the first nonzero
/// derivative where it vanishes).
///
/// A stationary end (#336). When the curve stays at its start along a first
/// stretch of parameter (a span, or more, whose control points are the same
/// point), the direction in which it leaves its start, and the derivatives
/// above, are taken where it leaves the point: at the largest parameter u_s
/// with C constant on [u_p, u_s]; the same at the end, with the smallest such
/// parameter. The ray still starts at u_p (or u_n), with the speed |C'| of the
/// curve at u_s, or |C^(k)(u_s)| for the first k with C^(k)(u_s) nonzero, read
/// as a length per unit of parameter. A curve that leaves its end with a zero
/// first derivative is therefore prolonged with its tangent direction
/// continuous but its first derivative not (see part()).
struct Spline {
    int degree = 3;
    std::vector<double> knots;
    std::vector<Point2> controlPoints;
    /// Empty for a nonrational spline; otherwise one weight per control point.
    std::vector<double> weights;
};

/// A position on a spline or on its extension.
struct SplinePosition {
    /// Where the point lies: beforeStart and afterEnd on the rays of the
    /// extension, never for a closed spline; atEnd never for a closed spline,
    /// whose end is its start. Within delta of an end of an open spline the
    /// choice between that end and the next location is free (band).
    Location location = Location::inside;
    /// The parameter u of the point, on the curve or on the extension (see
    /// Spline). It is not a decision: what is declared is the point at that
    /// parameter, within the error of the function that returns the position.
    /// Two positions closer than the resolution of the parameter double may
    /// have the same parameter; their order is the one of the list that holds
    /// them.
    ///
    /// The seam of a closed spline has one position (#354): a function that
    /// returns the position of the start of a closed spline gives atStart with
    /// parameter u_p, never u_n; a function that takes a position on a closed
    /// spline (part(), and the others that consume positions) reads u_n as
    /// the same position as u_p.
    ///
    /// Parameters that cannot hold the point (#337, an input outside any real
    /// use: ADR 0013, point 3, and docs/CONTRATTI.md, "Buchi visibili e no").
    /// When the knots are so large with respect to the coordinates that two
    /// consecutive doubles of the parameter give points farther apart than the
    /// error declared for the position, that error is replaced by this one:
    /// parameter is one of the two consecutive doubles that enclose the exact
    /// parameter of the point (it may be either: a band). The function does
    /// not fail for this.
    double parameter = 0.0;
};

/// The magnitude M of a spline, used by the error bounds and by the tolerance
/// rule (ADR 0009): the largest absolute value among the coordinates of the
/// control points. The curve lies in their convex hull, since the weights are
/// positive. The knots do not count: they are parameters, not lengths. With
/// other curves, the largest of their magnitudes.
///
/// Diagnosis invalidValue or outOfDomain (input 0). A degenerate spline is
/// accepted.
[[nodiscard]] Result<double> magnitude(const Spline& spline);

/// True when the exact start and the exact end of the spline are the same
/// point. Decided exactly: for knots clamped at both ends it is the equality
/// of the first and of the last control point that the curve uses (see
/// Spline).
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<bool> isClosed(const Spline& spline);

/// The two ends of a spline, each within kRelativePointError of the exact
/// point (curves.hpp), even beyond robust::kMaxCoordinate. When the knots are
/// clamped at an end, that end is the first (or the last) control point that
/// the curve uses (see Spline), bit for bit. A closed spline starts and ends
/// at its start: the two points have the same bits.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<Endpoints> endpoints(const Spline& spline);

/// The point of parameter u: on the curve for u in the useful interval [u_p,
/// u_n], on a ray of the extension of an open spline beyond it. Within
/// kRelativePointError * max(M, |p|) of the exact point p (curves.hpp). At
/// u_p and u_n it is the point of endpoints(), bit for bit.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue for a parameter that is NaN or infinite, and
/// outOfDomain for a parameter outside the useful interval of a closed
/// spline, or one whose point on a ray would have a coordinate beyond
/// robust::kMaxCoordinate (input 1).
[[nodiscard]] Result<Point2> pointAt(const Spline& spline, double parameter);

/// A rectangle with sides parallel to the axes.
struct AxisBox {
    Point2 min;
    Point2 max;
};

/// The bounding box of the curve (not of its control points, which often lie
/// outside it), rounded outward: each side lies on the outer side of the
/// exact extreme of the curve in that direction, within
/// kRelativePointError * M of it. The extension does not count.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve (input 0).
[[nodiscard]] Result<AxisBox> bounds(const Spline& spline);

/// True when the curve (never its extension) has at least one point in the
/// closed rectangle with sides parallel to the axes and opposite corners
/// corner and oppositeCorner: the crossing window of a selection, borders
/// included. The corners may be given in either order; the rectangle may be a
/// segment or a single point.
///
/// Band: with N the magnitude of the spline and of the corners, the answer is
/// exact unless every point of the curve within delta of the rectangle is
/// within delta of its border (the curve grazes the rectangle, or passes
/// within delta of it without entering it farther than delta); there it is
/// free.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue or outOfDomain about corner (input 1), then about
/// oppositeCorner (input 2).
[[nodiscard]] Result<bool> meetsRectangle(const Spline& spline, Point2 corner,
                                          Point2 oppositeCorner);

/// True when the whole curve (never its extension) lies in the closed
/// rectangle given as in meetsRectangle(): the window that contains, which
/// looks at the curve and not at its control points.
///
/// Band: the answer is exact unless the curve has a point within delta of the
/// border of the rectangle and no point farther than delta outside it; there
/// it is free. It agrees with bounds() outside the band.
///
/// Diagnosis as meetsRectangle().
[[nodiscard]] Result<bool> withinRectangle(const Spline& spline, Point2 corner,
                                           Point2 oppositeCorner);

/// The point of a spline nearest to a given point.
struct SplineNearest {
    /// A point of the curve, within the error of nearest(), even beyond
    /// robust::kMaxCoordinate (as endpoints()).
    Point2 point;
    /// Its distance from the given point, within the error of nearest().
    /// Never negative; not a decision.
    double distance = 0.0;
    /// atStart or atEnd when the chosen candidate is that end of an open
    /// spline: point is then the end as endpoints() gives it, bit for bit,
    /// and parameter is u_p or u_n. inside otherwise, and always for a closed
    /// spline but at its start.
    SplinePosition position;
};

/// The point of the spline as given (never its extension) nearest to p, its
/// distance and its position: the choice with a click, the snap Nearest, the
/// piece picked by TRIM and BREAK.
///
/// The candidates are the ends of an open spline and the feet of the
/// perpendiculars from p: the points q of the curve where p - q is orthogonal
/// to the tangent, and the points where the curve has a corner (an inner knot
/// repeated degree or degree + 1 times may give one). Let d* be the exact distance from p
/// to the curve and N the largest of the magnitude M of the spline, |p.x| and
/// |p.y|. The result stands for a candidate q with
/// - |p - q| <= d* + kRelativeNearestError * N;
/// - |point - q| <= kRelativeNearestError * N (point is q itself, bit for
///   bit as endpoints() gives it, when q is an end);
/// - |distance - |p - q|| <= kRelativeNearestError * N;
/// - |pointAt(parameter) - q| <= kRelativeNearestError * N, or the parameter
///   as SplinePosition says when the doubles cannot hold the point (#337).
///
/// Which candidate: as for nearest() of an ellipse (ellipse.hpp), any of the
/// candidates that satisfy the first condition may be returned (the band of
/// ADR 0013, point 4); outside that band the candidate is determined.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue or outOfDomain about p (input 1).
[[nodiscard]] Result<SplineNearest> nearest(const Spline& spline, Point2 p);

/// The stretch of a spline between two positions, as a spline: the pieces of
/// TRIM and BREAK, and the prolongation of EXTEND when a position lies on a
/// ray of the extension.
///
/// - Open spline: the stretch between the two positions, whichever comes
///   first along the curve; it runs in the direction of the spline. A
///   position on a ray adds a straight span along the ray, as AutoCAD does
///   (ADR 0019, point 3): the knot at that end of the curve is kept degree
///   times, the span has degree control points evenly spaced on the ray, with
///   the weight of the end control point, and the parameter goes on as Spline
///   says, so the curve is continuous with its first derivative. At a
///   stationary end (Spline, #336) the span starts at the point of that end,
///   along the direction and with the speed that Spline gives: the curve is
///   continuous with its tangent direction, and with its first derivative
///   only when the derivative of the curve at that end is not zero.
/// - Closed spline: the stretch from first to second in the direction of the
///   spline; when it passes through the start, the knots of the part after
///   the start go on beyond u_n, shifted by u_n - u_p, and the start becomes
///   an inner knot repeated degree times (BREAK of AutoCAD, B11 of
///   autocad-break-lengthen). Two equal positions give the whole closed curve
///   opened at that position; u_p and u_n are the same position (see
///   SplinePosition, #354), so the seam given as u_n and as u_p gives the
///   whole curve opened at its start, never a stretch of length zero.
/// The result is clamped at both ends, with knots taken from the spline (the
/// parameters of the positions included), no fit data, the degree of the
/// spline, and weights only if the spline has them. Its start and end are
/// pointAt() of the two positions, bit for bit; every other point of it lies
/// within kRelativePointError * N of the exact stretch at the same parameter.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); about first (input 1), then about second (input 2):
/// invalidValue for a parameter that is NaN or infinite, outOfDomain as
/// pointAt() says; degenerateCurve when two positions of an open spline have
/// the same parameter, or when the exact stretch is a single point. Also
/// outOfDomain when a knot of the result would have magnitude beyond
/// robust::kMaxCoordinate (#338, an input outside any real use): about the
/// position whose parameter gives that knot (input 1 or 2); for the knots
/// shifted beyond u_n of a closed spline, about second (input 2). Also
/// outOfDomain about second (input 2) when the stretch of a rational closed
/// spline passes through the start and its weights break the domain (#444):
/// the stretch before the start and the stretch after it, each taken clamped
/// with its own weights and then scaled so that both share one weight at the
/// start, have a largest weight more than kMaxSplineWeightRatio times the
/// smallest. The start keeps multiplicity degree; it is never split into two
/// control points with independent weights.
[[nodiscard]] Result<Spline> part(const Spline& spline, SplinePosition first,
                                  SplinePosition second);

/// The same curve with the knot u inserted once more (Refine, Add control
/// point of SPLINEDIT): one control point more, the same degree, the same
/// knots plus u. Every point of the returned curve lies within
/// kRelativePointError * M of the point of the given curve at the same
/// parameter.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue for a parameter that is NaN or infinite, or for a
/// knot that would be repeated more than degree times, and outOfDomain for a
/// parameter that is not strictly inside the useful interval (input 1).
[[nodiscard]] Result<Spline> insertKnot(const Spline& spline, double parameter);

/// The same curve with the degree raised to newDegree (Refine, Elevate order
/// of SPLINEDIT, which asks for the order, degree + 1): every distinct knot of
/// the useful interval is repeated as many more times as the degree rises, as
/// AutoCAD does (V3 of autocad-splinedit, V5 and V10 of
/// autocad-spline-vertici). Every point of the returned curve lies within
/// kRelativePointError * M of the point of the given curve at the same
/// parameter. A newDegree equal to the degree returns the spline unchanged.
///
/// The knots of the result (#339), with t = newDegree - degree: the knots of
/// the given spline in the same order, each distinct value of the useful
/// interval [u_p, u_n], its ends included, repeated t more times; the knots
/// before u_p and after u_n of an unclamped spline keep their values and
/// their number, and the t new copies of u_p and of u_n go next to the
/// useful interval. So the useful interval does not change, and the result is
/// clamped at an end exactly when the spline is. The control points (and the
/// weights, if any) are those of this curve on these knots: t more for each
/// span of positive length of the useful interval.
///
/// Exact and rounded (#464). The diagnoses below are decided on the exact
/// homogeneous coefficients of the classical elevation on these knots
/// (insertion of u_p and u_n, elevation of each Bezier arc, recomposition,
/// removal of the inserted knots), computed without rounding on the pairs
/// (w_i P_i, w_i) of the spline, w_i = 1 for a nonrational one, and with no
/// common factor. For each control point that the result uses (see Spline)
/// they are the unique coefficients, on the basis functions of degree
/// newDegree on these knots, of the numerator sum_i N_(i,p)(u) w_i P_i and
/// of the denominator sum_i N_(i,p)(u) w_i of the given curve. The control
/// points that the result does not use, at an end whose knot is repeated
/// more than degree + 1 times (#335), are as many as in the spline, the
/// first (or the last) ones as there, and no step of the elevation touches
/// them: their pairs are those of the spline, so their weights count in the
/// diagnoses below. The exact weight of a control point of the result is
/// its coefficient of the denominator; its exact control point, when that
/// weight is not zero, is its coefficient of the numerator divided by the
/// exact weight. The fields of the returned spline are not these exact
/// values: like the other constructions they are rounded from them, and its
/// weights may all be scaled by one common positive factor, which does not
/// change the curve. For them the result promises only the error on its
/// points above and the checks of Spline (below), with one exception: the
/// control points that the result does not use are those of the spline, bit
/// for bit (their weights are rounded and scaled like the others).
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the spline
/// (input 0); invalidValue for a newDegree lower than the degree or higher
/// than kMaxSplineDegree (input 1). Also outOfDomain about newDegree (input 1)
/// when the result cannot be written within the domain (#464), so that a
/// returned spline always passes the checks of Spline:
/// - the exact weights of the elevation (above) are not all greater than
///   zero, or the largest is more than kMaxSplineWeightRatio times the
///   smallest. On the knots of an unclamped spline kept outside the useful
///   interval (#339), valid weights may give a weight not greater than zero:
///   degree 3, knots 0, 1, ..., 9, control points (0,0), (1,2), (2,-1), (3,1),
///   (4,-2), (5,1), weights 1, 1, 32, 32, 1, 1, elevated to 4, give the exact
///   weights -7/24, 43/12, 33/2, 353/12, 32, 353/12, 33/2, 43/12, -7/24. A
///   nonrational spline never has this diagnosis: its exact weights are all
///   1, and the result has none. Band: with w_max and w_min the largest and
///   the smallest exact weight, the answer is fixed unless
///   |w_max - kMaxSplineWeightRatio * w_min| <= kRelativeSplineBand * w_max,
///   and free there; a weight not greater than zero is always outside the
///   band;
/// - otherwise, an exact control point of the elevation (above) has a
///   coordinate of magnitude beyond robust::kMaxCoordinate (an input outside
///   any real use: ADR 0013, point 3, and docs/CONTRATTI.md, "Buchi visibili
///   e no"). Band: the answer
///   is fixed unless the largest magnitude of a coordinate of an exact
///   control point is within kRelativeSplineBand * robust::kMaxCoordinate of
///   robust::kMaxCoordinate, and free there.
/// A newDegree equal to the degree never has these diagnoses.
[[nodiscard]] Result<Spline> elevateDegree(const Spline& spline, int newDegree);

}  // namespace solid_space::geom2d

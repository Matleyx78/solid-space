// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0021, request #324.
//
// Every curve of the plane in one variant, for the operations that take the
// curves of curves.hpp, the ellipse (ellipse.hpp) and the spline (spline.hpp)
// together: the common points of two curves and the cuts that a set of cutters
// makes on one host, as TRIM, EXTEND and the snap Intersection need them, and
// the coincidence of two arcs of the same ellipse, as JOIN needs it. Curve
// does not change, nor does any function of the other headers.
//
// What is exact and what is rounded.
// - Two inputs that are curves of curves.hpp: the answers of intersection.hpp,
//   unchanged (see intersect() below).
// - An ellipse with a curve of curves.hpp or with another ellipse: the exact
//   decisions of ellipse.hpp (ADR 0017, point 4), unchanged.
// - Whenever a spline is one of the inputs: the band of the spline
//   (spline.hpp; ADR 0019, point 4): every decision is fixed outside a band
//   of width delta = kRelativeSplineBand * N and free inside it, deterministic
//   but not fixed by the contract. N is the largest of the magnitudes of the
//   inputs, each taken as its own header defines it (curves.hpp, ellipse.hpp,
//   spline.hpp), and of the absolute coordinates of the point concerned.
// Points are rounded within the errors declared below. A rounded point does
// not lie exactly on the curves: decisions are read from the result, never by
// testing a returned point again.
//
// Checking the data. Each input is checked as its own header says
// (curves.hpp, "Checking the data"; ellipse.hpp; spline.hpp), in increasing
// Diagnosis::input order. No new diagnosis code.
//
// Overloads. The functions below overload those of intersection.hpp and
// ellipse.hpp. A Curve, or an Ellipse with a Curve, still calls those
// functions: a Curve does not convert to AnyCurve (use toAnyCurve()). Two
// alternatives of Curve given directly (a Segment and an Arc, say) would
// match both overloads: give them as Curve or as AnyCurve.

#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace solid_space::geom2d {

/// Any curve of the plane: the four curves of curves.hpp, the ellipse and the
/// elliptical arc (ellipse.hpp) and the spline (spline.hpp), each with its own
/// exact meaning and its own extension (the whole line or circle, the whole
/// carrying ellipse, the two rays along the end tangents of an open spline).
using AnyCurve = std::variant<Segment, Arc, Circle, PolylineSegment, Ellipse, Spline>;

/// The same curve as an AnyCurve, with the same alternative and the same
/// doubles. Nothing is checked.
[[nodiscard]] AnyCurve toAnyCurve(const Curve& curve);

/// A position on any curve or on its extension.
struct AnyPosition {
    /// Where the point lies, with the meaning of intersection.hpp (for an
    /// ellipse, of ellipse.hpp; for a spline, of SplinePosition).
    Location location = Location::inside;
    /// How far along the curve, in the measure of each kind of curve:
    /// - a curve of curves.hpp: the station of CurvePosition, with its
    ///   meaning and its error (kRelativeStationError);
    /// - an ellipse: the parameter t of the point F(cos t, sin t) (see
    ///   Ellipse), in [0, kFullTurn): the new startParameter or endParameter
    ///   that TRIM and EXTEND write (adding kFullTurn, if they need an end
    ///   parameter beyond it, is up to the caller);
    /// - a spline: the parameter u of SplinePosition, on the curve or on a
    ///   ray of its extension, as part() takes it.
    /// For an ellipse and a spline it is not a decision: what is declared is
    /// that the point at that parameter (F(robust::sinCos(t)) for an
    /// ellipse, pointAt() for a spline) lies within
    /// kRelativeNearestError * max(N, |p|) of the exact point p it stands
    /// for (for a spline, or as SplinePosition says when the doubles of the
    /// parameter cannot hold the point, #337). Two positions closer than the
    /// resolution of the parameter may have the same parameter; their order
    /// is the one of the list.
    double parameter = 0.0;
};

/// A point where two curves meet.
struct AnyIntersectionPoint {
    /// Without a spline, within kRelativePointError (curves.hpp) of the exact
    /// point. With a spline, within kRelativeNearestError * max(N, |p|) of a
    /// point p of each input (see intersect(), "Band").
    Point2 point;
    /// As in intersection.hpp. With a spline, sameCurve is never used: a
    /// spline has no carrying line or circle, and two curves tangent at a
    /// point are touching.
    Contact contact = Contact::crossing;
    AnyPosition onFirst;
    AnyPosition onSecond;
};

/// One end of a stretch shared by two curves.
struct AnyOverlapEnd {
    /// Rounded as AnyIntersectionPoint::point, even beyond
    /// robust::kMaxCoordinate.
    Point2 point;
    AnyPosition onFirst;
    AnyPosition onSecond;
};

/// A stretch shared by two curves.
struct AnyOverlap {
    /// True when the shared stretch is the whole of a carrier without ends:
    /// two extended collinear straight curves, two equal circles, two
    /// ellipses with the same points, two closed splines with the same
    /// points, a closed spline and a circle or a whole ellipse with the same
    /// points. from and to are then the start of the first input. A shared
    /// stretch that would run to infinity along a straight extension (a ray
    /// of a spline on the line of an extended straight curve or of another
    /// ray) ends instead where its exact points leave the data domain: its
    /// end is the first point of it with a coordinate of magnitude
    /// robust::kMaxCoordinate, and whole is false.
    bool whole = false;
    /// The ends of the stretch, in the direction of the first input.
    AnyOverlapEnd from;
    AnyOverlapEnd to;
};

/// All the common points of two curves.
struct AnyIntersections {
    /// The isolated common points, in order along the first input from its
    /// start (for a closed curve, a whole ellipse or a closed spline, from its
    /// start around it; with Extension::extended, the points on the extension
    /// in the order of Location: beforeStart, the curve, afterEnd).
    std::vector<AnyIntersectionPoint> points;
    /// The shared stretches, in the order of their start along the first
    /// input. Their ends are not repeated in points.
    std::vector<AnyOverlap> overlaps;
    /// Isolated common points whose exact coordinates have magnitude beyond
    /// robust::kMaxCoordinate: not listed, only counted, as in
    /// intersection.hpp (two almost parallel lines, a ray of a spline almost
    /// parallel to a line).
    std::size_t omittedBeyondDomain = 0;
};

/// The common points of two curves of any kind, each taken as given or
/// extended (Extension::extended: the extension of each kind, see AnyCurve).
///
/// - Two curves of curves.hpp: the result of intersect() of intersection.hpp,
///   bit for bit, with each station as the parameter.
/// - An ellipse and a curve of curves.hpp, or two ellipses: the points,
///   contacts, locations and stretches of intersect() of ellipse.hpp with the
///   ellipse first (the first input when both are ellipses), bit for bit; with
///   the ellipse second, the same points swapped, in the exact order along
///   the first input. The parameters are added.
/// - With a spline: the band below.
///
/// Band (with a spline). Let delta = kRelativeSplineBand * N. Call near parts
/// the connected parts of the set of the points of either input (as taken)
/// that lie within delta of the other input (as taken): the definition does
/// not depend on which input comes first (#342). The result is the exact one,
/// as for the other curves, in every near part that either
/// - contains exactly one exact common point, where the two curves cross:
///   one point, crossing, lying in that near part; or
/// - contains exactly one exact common point, at a corner of a spline, where
///   the curves touch without crossing: one point, touching; or
/// - contains an exact shared stretch: one overlap, whose ends lie in that
///   near part.
/// Two curves cross at a common point when each one-sided tangent of either
/// differs from every one-sided tangent of the other (as lines) and the first
/// passes there from one side of the second to the other; at a corner of a
/// spline (spline.hpp, nearest()), when its two one-sided branches lie on
/// opposite sides of the other curve. When the two branches lie on the same
/// side, the curves touch at the corner (#343).
/// In every other near part (a tangency, a one-sided tangent of one curve
/// equal to one of the other, a near miss closer than delta, two common
/// points close together) the result is free: none, one or more points, with
/// any contact but sameCurve, or an overlap, all lying in that near part.
/// Outside the near parts there is nothing. Every listed point and every end
/// of an overlap lies within kRelativeNearestError * max(N, |p|) of a point
/// of each input, and its two parameters give points within the same
/// distance of it. The points and overlaps are listed in order of their
/// positions on the first input.
///
/// Symmetric (#342): swapping the two inputs (with their extensions) gives
/// the same points and overlaps, with the same bits, onFirst and onSecond
/// swapped, listed in order along the new first input.
///
/// A spline may pass more than once through the same point of the plane: each
/// passage is a common point of its own, with its own position, even when the
/// points are the same (#344). Two points are merged into one only when they
/// are the same passage of each input.
///
/// A polyline is given piece by piece (pieces()), as in ellipse.hpp: points
/// of different pieces are not merged here.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the first
/// input (input 0), then about the second (input 1), as their headers check
/// them.
[[nodiscard]] Result<AnyIntersections> intersect(const AnyCurve& first, Extension firstExtension,
                                                 const AnyCurve& second, Extension secondExtension);

/// A cutter that meets the host at a point.
struct AnyCutterContact {
    /// Index of the cutter in the span given to intersectAlong.
    std::size_t cutter = 0;
    Contact contact = Contact::crossing;
    AnyPosition onCutter;
};

/// A point of the host where one or more cutters meet it.
struct AnyCut {
    /// Rounded as AnyIntersectionPoint::point.
    Point2 point;
    AnyPosition onHost;
    /// Every cutter through this point, by increasing index.
    std::vector<AnyCutterContact> cutters;
};

/// A stretch that a cutter shares with the host.
struct AnyCutterOverlap {
    std::size_t cutter = 0;
    /// The stretch, with "first" being the host and "second" the cutter.
    AnyOverlap overlap;
};

/// Everything that a set of cutters does to one host curve.
struct AnyHostIntersections {
    /// The points of the host met by at least one cutter, in order along the
    /// host as in AnyIntersections::points. Points of different cutters that
    /// are the same exact point form a single Cut when neither the host nor
    /// those cutters is a spline (decided exactly, as in intersection.hpp).
    /// With a spline, a Cut is one passage of the host (#344): a spline host
    /// that passes twice through a point has two Cuts there, one for each
    /// position, in order along the host, and each holds the cutters of its
    /// own passage. Points of the same passage are merged by pairs (#345):
    /// two points whose exact counterparts lie at the same position of the
    /// host form one Cut; two points whose exact counterparts lie within
    /// 2 * delta of each other, with the delta of that pair (N of the host,
    /// of their two cutters and of the two points), may form one Cut or two
    /// (band). A Cut never holds two points farther apart than the 2 * delta
    /// of their pair, so a chain of close points may form several Cuts; how
    /// such a chain is split is free, deterministic. The presence of a third
    /// cutter does not change the band of a pair.
    std::vector<AnyCut> cuts;
    /// The stretches shared with cutters, by start along the host, then by
    /// cutter index.
    std::vector<AnyCutterOverlap> overlaps;
    /// Cutters with invalid or degenerate data, left out and listed here, as
    /// in intersection.hpp (input i + 1).
    std::vector<SkippedCutter> skipped;
    /// As in AnyIntersections, over all cutters.
    std::size_t omittedBeyondDomain = 0;
};

/// The intersections of one host curve of any kind with many cutters of any
/// kind, as TRIM and EXTEND need them: one order along the host, and
/// coincident points of different cutters merged (see AnyHostIntersections).
/// Each cutter alone gives the points of intersect(host, hostExtension,
/// cutter, cutterExtension), with the same decisions where they are fixed.
/// With curves of curves.hpp only, the result of intersectAlong() of
/// intersection.hpp, bit for bit, with each station as the parameter.
///
/// An elliptical arc extended is its whole ellipse, and the cuts after its end
/// are afterEnd (EXTEND of an elliptical arc, TRIM of a whole ellipse into an
/// arc); an open spline extended has its two rays, and a cut on a ray gives
/// the position that part() (spline.hpp) takes to prolong it.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the host
/// (input 0). A bad cutter does not fail the call: it is listed in skipped.
[[nodiscard]] Result<AnyHostIntersections> intersectAlong(const AnyCurve& host,
                                                          Extension hostExtension,
                                                          std::span<const AnyCurve> cutters,
                                                          Extension cutterExtension);

/// True when two ellipses lie on the same carrying ellipse under the rule of
/// ADR 0009, as onSameCircle() (coincidence.hpp) for two circular curves:
/// JOIN of elliptical arcs. It is used to change the data (join two arcs into
/// one), never inside an exact decision.
///
/// With epsilon = policy.epsilon(M), M the magnitude of the two ellipses, a
/// the majorAxis and b = ratio * (-a.y, a.x) of each (exact, see Ellipse),
/// true exactly when the centres are within epsilon of each other and either
/// - |a1 - a2| <= epsilon and |b1 - b2| <= epsilon, or
///   |a1 + a2| <= epsilon and |b1 + b2| <= epsilon (the same ellipse with
///   the major axis reversed, its parameters shifted by pi); or
/// - both ellipses are within epsilon of a circle (|a| - |b| <= epsilon for
///   each) and ||a1| - |a2|| <= epsilon.
/// Every comparison with epsilon is exact, and equality counts as within
/// (<=, #346, as ADR 0021, point 8). The parameters of the arcs do not
/// count: only the carrying ellipses. Symmetric. The caller maps the ends of
/// the other arc onto the source with its own parameters, as for arcs.
///
/// Diagnosis invalidValue, outOfDomain or degenerateCurve about the first
/// ellipse (input 0), then about the second (input 1).
[[nodiscard]] Result<bool> onSameEllipse(const Ellipse& first, const Ellipse& second,
                                         const robust::TolerancePolicy& policy);

}  // namespace solid_space::geom2d

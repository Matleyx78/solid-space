// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Contract with Tecnigrafo (ADR 0007, point 15): see ADR 0026, request #329.
//
// Regions whose loops may have sides of ellipses and splines, for the hatches
// with curved boundaries: the contour and the islands around a picked point
// (detectBoundary), which chosen contours lie inside which (nestContours) and
// the parts of the pattern lines inside a region (clipToRegion). They are
// overloads of the functions of boundary.hpp and clipping.hpp on AnyCurve and
// AnyLoop. Loop, Curve and every function of the other headers stay as they
// are.
//
// Only curves of curves.hpp. When no input is an ellipse or a spline (every
// curve is a Segment, an Arc, a Circle or a PolylineSegment; every loop is a
// Circle or a Polyline), each function gives the result of the function it
// overloads, bit for bit.
//
// What is exact and what is rounded. As in those headers, no decision is read
// from a rounded value, and the tolerance of ADR 0009 only changes the data
// (steps 2, 3 and 4 of detectBoundary). Decisions are exact, but for the
// bands below. Constructions are rounded within the errors stated at each
// function; the rule at the top of curves.hpp on data of magnitude below
// 2^-50 holds here too.
//
// Bands (ADR 0013, point 4; ADR 0019, point 4; ADR 0026, point 4).
// Use delta = kRelativeSplineBand * N for each geometric decision. N is the
// largest of the magnitudes of the curves involved in that decision
// (curves.hpp, ellipse.hpp, spline.hpp) and the absolute coordinates of the
// points involved. Curves that meet at the same vertex are considered
// together for one coherent decision. A distant curve that does not take
// part in a decision cannot enlarge its band. An outcome is free where it
// would change if some of the data involved were shifted by up to delta:
// - in every function, the control points of a spline;
// - in nestContours and clipToRegion, an end of a piece of a CurveLoop that
//   is not a double of the data (see CurveLoop);
// - in detectBoundary, the centre and the two semi-axis vectors of an
//   ellipse, as its Arcs already move there (boundary.hpp, "Bands").
// Curves that share a stretch exactly are shifted together. In
// detectBoundary each shared stretch counts once in the arrangement. In
// nestContours and clipToRegion every traversal of the given loops counts
// towards parity, including repeated traversals of a shared stretch.
// Everywhere else the outcome is fixed. In particular
// nestContours and clipToRegion are exact about ellipses: a line tangent to
// an ellipse touches it, for the doubles given. A free outcome is still
// coherent (it is the outcome of the data shifted in one of those ways) and
// deterministic, but the contract does not fix it and no reference case
// imposes it.

#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/boundary.hpp"
#include "solid_space/geom2d/clipping.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/diagnosis.hpp"
#include "solid_space/geom2d/region.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace solid_space::geom2d {

/// A piece of a CurveLoop: a curve, run in its own direction or against it.
struct CurveLoopPiece {
    AnyCurve curve;
    /// True when the loop runs the curve from its end to its start. An
    /// Ellipse always runs counterclockwise (ellipse.hpp), so a loop that runs
    /// it clockwise needs this flag.
    bool reversed = false;
};

/// A closed loop of curves of any kind, one after the other: the boundary
/// path of a HATCH made of edges.
///
/// Exact meaning. The pieces are run in order, each as given (never its
/// extension) and in the direction that `reversed` says. Where the end of a
/// piece and the start of the next one are different points, the straight
/// segment between them, a joint, belongs to the loop too; the last piece is
/// followed by the first, so a single piece that is not closed is closed by
/// its own joint. A CurveLoop is therefore always closed, as a Polyline taken
/// as closed (region.hpp). A joint may have any length: whether a gap between
/// two edges is acceptable is up to the caller.
///
/// The ends of a piece are the points of endpoints() (curves.hpp,
/// ellipse.hpp, spline.hpp). They are doubles of the data for a Segment, a
/// PolylineSegment and a clamped spline; for an Arc, an elliptical arc and an
/// unclamped spline they are rounded within kRelativePointError, and the
/// piece is taken as running between its rounded ends (band, above). A whole
/// Circle, a whole ellipse and a closed spline start and end at their start.
///
/// The inside of a CurveLoop is even-odd, as for a Polyline: pieces may cross
/// each other, or themselves. Two traversals of the same stretch cancel
/// each other in the parity count.
struct CurveLoop {
    std::vector<CurveLoopPiece> pieces;
};

/// A closed loop of any kind: a Loop (region.hpp), with the same meaning, or
/// a CurveLoop.
using AnyLoop = std::variant<Circle, Polyline, CurveLoop>;

/// The same loop as an AnyLoop, with the same alternative and the same
/// doubles. Nothing is checked.
[[nodiscard]] AnyLoop toAnyLoop(const Loop& loop);

// Checking a loop (nestContours, clipToRegion). A Circle and a Polyline are
// checked as nestContours of boundary.hpp says. A CurveLoop is checked piece
// by piece, in order, each piece as its own header says; the first piece with
// invalidValue or outOfDomain decides. It is outOfDomain also when a point of
// a Segment, of the whole circle of a circular piece, of the whole carrying
// ellipse of an elliptical piece or of a spline has a coordinate beyond
// robust::kMaxCoordinate. A piece that is exactly a point is dropped, with no
// diagnosis; a CurveLoop with no piece left (or given with none) is
// degenerateCurve.

/// A loop found among the curves of a drawing, with the origin of its pieces:
/// RegionLoop (region.hpp) for loops of any kind.
struct AnyRegionLoop {
    /// The loop, running counterclockwise. See detectBoundary for when it is
    /// a CurveLoop.
    AnyLoop loop;
    /// One entry per piece, in order. For a Circle or a Polyline as in
    /// RegionLoop. For a CurveLoop entry i is about pieces[i]. A link has
    /// source link, the two input indices and reversed false, as in
    /// LoopPieceOrigin. An explicit spline extension has source curve and
    /// both indices equal to the input spline's index. For source curve,
    /// reversed says whether the loop runs against the direction of the input
    /// curve, whatever the kind of the piece (so it is equal to
    /// pieces[i].reversed only for an Ellipse and a Spline).
    std::vector<LoopPieceOrigin> origins;
    /// As in RegionLoop.
    std::size_t depth = 0;
};

/// The result of detectBoundary among curves of any kind: DetectedBoundary
/// (boundary.hpp) with loops of any kind.
struct DetectedAnyBoundary {
    BoundaryOutcome outcome = BoundaryOutcome::notEnclosed;
    /// With enclosed: the contour first, then the islands, in the order of
    /// DetectedBoundary::loops. For that order the sequence of a CurveLoop is
    /// the list of the points where its pieces start (for a single closed
    /// piece, its start), as returned. Two loops at the same depth whose
    /// sequences differ only by rounding may come in either order (band).
    std::vector<AnyRegionLoop> loops;
    /// With onCurve: as in DetectedBoundary.
    std::size_t nearCurve = 0;
    /// With notEnclosed: as in DetectedBoundary. The point of an end of an
    /// elliptical arc or of an open spline is that of endpoints().
    std::vector<OpenEnd> openEnds;
    /// The curves left out (step 1), by index, with any outcome.
    std::vector<SkippedInput> skipped;
};

/// The smallest closed contour around a picked point, and its islands, among
/// curves of any kind: -HATCH with a picked internal point, in a drawing with
/// ellipses and splines. Inputs are numbered as in detectBoundary of
/// boundary.hpp: the picked point is input 0, curve i is input i + 1.
///
/// The result is defined by the steps of that function, read with these
/// additions. The magnitude of a curve is that of its own header.
/// 1. Data. An ellipse or a spline with invalidValue, outOfDomain or
///    degenerateCurve (ellipse.hpp, spline.hpp), or an ellipse with a point
///    of its whole carrying ellipse beyond robust::kMaxCoordinate
///    (outOfDomain), is left out and listed in skipped. A whole ellipse and a
///    closed spline (isClosed()) have no ends. An elliptical arc and an open
///    spline run between their rounded ends (endpoints()). When these
///    coincide, the curve is dropped without a diagnosis if every point of it
///    lies within delta of them, and is a closed curve otherwise.
///    An end of an elliptical arc or of an open spline is a free end when it
///    is not a common point of its curve with another curve nor, for a
///    spline, with another part of the same spline (a spline shaped as a 6).
/// 2. Links. As there; the two ends of the same elliptical arc or of the same
///    open spline may be linked, as those of a curved PolylineSegment. An
///    ellipse of the DXF that misses the whole turn by a rounding is closed
///    so.
/// 3. Extensions. The extension of an elliptical arc beyond an end is the
///    rest of its ellipse, that of an open spline the ray along its tangent
///    (spline.hpp). The first point P is looked for on every other curve and,
///    from an end of a spline, also on the spline itself.
/// 4. Picked point. As there, with the distance from an ellipse or a spline
///    as extended in step 3.
/// 5. Arrangement. As there. A spline that passes twice through a point is
///    split there, as two curves that meet; a stretch that it runs twice is a
///    single stretch in the arrangement. If a stretch is credited to a
///    spline that traverses it more than once, choose the traversal that
///    keeps the most consecutive stretches of that spline in one piece in
///    the direction of the loop, subject to the split at the start of a
///    closed spline below. At a tie, compare the lower bounds of the traversal
///    parameter intervals in exact parameter order and choose the smaller one.
///    The returned pieces follow the chosen traversals so that a repeated
///    traversal cannot change the parity of the loop.
/// 6. and 7. As there.
///
/// The returned loops all run counterclockwise. A loop with no stretch
/// credited to an ellipse or a spline is a Circle or a Polyline, built as
/// there (with its links as segments). Any other loop is a CurveLoop:
/// - its pieces are the stretches of step 5 in the order of the loop,
///   starting with the first one that starts at or after the vertex that is
///   smallest in lexicographic order of (x, y);
/// - an implicit joint stands for a single link or spline extension between
///   listed pieces. A chain between listed pieces may contain links, spline
///   extensions, or both. It becomes a joint if every point of the chain is
///   within the local delta of the straight joint between its ends. If a
///   point lies farther away, keep the links and extensions as explicit
///   Segment pieces in loop order, with the origins described in
///   AnyRegionLoop. The choice is free where shifting the data within the
///   band above changes it;
/// - stretches of the same ellipse or spline that follow each other along
///   that curve, in the same direction, form one piece: a curve that ends on
///   it or touches it from the other side does not split it. A stretch that
///   runs through the start of a closed spline is instead two pieces, which
///   meet at that start, unless it is the whole spline;
/// - a straight stretch is a Segment and a circular one a PolylineSegment
///   with a bulge other than zero, both in the direction of the loop
///   (reversed false), with the vertices, the bulges and the split above half
///   a turn that the Polylines of boundary.hpp have;
/// - a piece of an ellipse is an Ellipse with the centre, the axis and the
///   ratio of the input, and a piece of a spline is a Spline, both in the
///   direction of the input curve, with reversed true when the loop runs
///   against it. When the piece is the whole input curve (whatever its
///   extension, for a spline) it is that curve with all its doubles.
///   Otherwise the parameters are those of the data at an end of the data and
///   those of AnyPosition (any_curve.hpp) at the other vertices, and a Spline
///   is part() (spline.hpp) between them;
/// - a stretch all of whose points lie within delta of one of its ends is not
///   listed: a joint stands for it. The chain rule above takes precedence for
///   explicit links and spline extensions. A loop left with no piece is not
///   returned (band). An eye closed by a spline crossing itself is one piece
///   with both ends at the crossing. If it passes through the start of a
///   closed spline, its two pieces meet at the crossing and at that start.
///
/// Errors. Each piece is within kRelativeLoopError * max(M, S) of the exact
/// stretch it stands for (region.hpp, with the same M and S), or as
/// SplinePosition says when the doubles of a parameter cannot hold the point
/// (#337). A vertex of a Segment or of a PolylineSegment has the error of
/// boundary.hpp, or kRelativeNearestError * max(N, |p|) where an ellipse or a
/// spline passes through it. A joint that stands for no link, extension or
/// stretch is no longer than 2 * kRelativeLoopError * max(M, S).
/// The returned loops may be given as they are to nestContours and
/// clipToRegion; as in boundary.hpp, loops that touch may cross by their
/// errors.
///
/// The limits of boundary.hpp (ADR 0014) hold here too.
///
/// Diagnosis invalidValue when a coordinate of the picked point is not
/// finite, outOfDomain when its magnitude is beyond robust::kMaxCoordinate
/// (input 0). A bad curve does not fail the call: it is listed in skipped,
/// with input i + 1.
[[nodiscard]] Result<DetectedAnyBoundary> detectBoundary(Point2 picked,
                                                         std::span<const AnyCurve> curves,
                                                         const robust::TolerancePolicy& policy);

/// Which chosen contours lie inside which, among contours of any kind: the
/// islands of a hatch whose boundaries are selected, a whole ellipse and a
/// closed spline included (each a CurveLoop of one piece).
///
/// Same definitions, same result type and same order as nestContours of
/// boundary.hpp: the inside of each contour is even-odd, A encloses B when
/// some point of B is inside A and none is outside, and two contours are in
/// conflict when they are the same set of points, or one has points both
/// inside and outside the other, or each encloses the other. No tolerance.
/// Exact but for the bands at the top of this header: about two contours
/// without splines and without rounded ends (whole ellipses, circles,
/// polylines) every answer is exact, tangencies included. Two splines with
/// exactly the same points are the same contour. Identical contours give
/// ContourConflictKind::same.
///
/// Symmetric: swapping two contours swaps their places in the result, and
/// changes nothing else.
///
/// No diagnosis: a contour that fails the checks ("Checking a loop", above) is
/// left out and listed in skipped, with input as its index.
[[nodiscard]] ContourNesting nestContours(std::span<const AnyLoop> contours);

/// The parts of straight hosts that lie inside a region whose loops may have
/// sides of ellipses and splines: the lines of a hatch pattern.
///
/// The hosts are Segments, taken as given or, with Extension::extended, as
/// their whole lines, and checked as in clipping.hpp; curved hosts are not
/// taken here. The kept loops define an even-odd region as in clipToRegion of
/// clipping.hpp, so two identical loops cancel. The cuts, the classes and
/// the stretches are those of its steps 1-3, exact but
/// for the bands at the top of this header: a line that passes through a
/// vertex or a joint, or that touches an ellipse, from inside to inside does
/// not split its stretch, and an odd number of cuts never leaves a stretch
/// open. Where an outcome is free, the stretches of a host are still disjoint,
/// in order and of positive length.
///
/// The ends of the stretches are those of StretchEnd (clipping.hpp), but where
/// the host meets a spline, or a piece within delta of one of its rounded
/// ends: there the point lies within kRelativeNearestError * max(N, |p|) of
/// the exact point p, and the station gives a point of the host within the
/// same distance of p.
///
/// Each host is clipped on its own: its entry is the same, bit for bit, as when
/// it is the only host. The decisions that are not free do not depend on the
/// order of the loops, on their direction or on the piece they start from.
/// Swapping the ends of a host reverses its stretches, as in clipping.hpp.
///
/// No diagnosis: a bad host is listed in skippedHosts, and a loop that fails
/// the checks ("Checking a loop", above) in skippedLoops, each with input as
/// its index.
[[nodiscard]] RegionClipping clipToRegion(std::span<const Segment> hosts, Extension hostExtension,
                                          std::span<const AnyLoop> region);

}  // namespace solid_space::geom2d

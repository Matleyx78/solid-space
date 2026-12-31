// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The loops that detectBoundary returns among curves of any kind
// (any_region.hpp, "The returned loops" and "Errors"; ADR 0026, Decisione,
// points 5 and 6; issues #508, #509 and #510). Internal to geom2d: nothing
// here is part of the public contract. Stage 0.5, package PS9; PS10
// (detectBoundary) uses it without changing it.
//
// From a simple loop already found (its stretches, counterclockwise) to the
// AnyRegionLoop that stands for it, but for its depth, which PS10 sets. No
// arrangement is needed here, and no type of it: the caller fills FoundStretch.
//
// Steps of AnyLoopBuilder::build(), for a loop that is a CurveLoop:
// 1. traversals (#509): for a stretch that its spline runs more than once,
//    the passage that belongs to the longest chain of consecutive stretches
//    run in one piece in the direction of the loop; at a tie the passage that
//    comes first along the spline. Each stretch chooses on its own, among the
//    chains as they are before any choice, and a chain counts at most one turn
//    of the loop. With three or more passages that share only a part of the
//    stretches, an input outside any real use, this is the simplest of the
//    possible readings (minutes of PR #511);
// 2. union: consecutive stretches of the same ellipse or spline that follow
//    each other along it form one piece. The place of a passage end says it
//    for a spline: the start and the end of a closed spline have different
//    places, so a stretch through the seam gives two pieces (#508). They meet
//    at the seam, which is then a vertex of the loop: the caller gives it with
//    its place. Where a spline rests at the vertex (a knot span with all its
//    control points equal, along which the curve is exactly constant), the two
//    stretches have different places and still follow each other: the rest is
//    no stretch, and belongs to the piece. A rest at an end of the data
//    belongs to the piece that reaches it, which has that end;
// 3. pieces, with the doubles of the data when they are the whole curve;
// 4. short pieces: one whose points are all within delta of one of its ends is
//    not listed;
// 5. chains (#510): what lies between two listed pieces (links, spline
//    extensions, short pieces) is a joint when every vertex of it is within
//    delta of the straight joint; otherwise its links and extensions are
//    listed as Segments. A short piece in a chain counts through its ends
//    only, and is not listed in either case.
//
// Exact and rounded. The order of the vertices is the one of their places,
// never of their rounded coordinates. The middle of a circular stretch above
// half a turn is the only vertex without a place: it is compared exactly in a
// tower of square roots (exact/tower.hpp), as boundary.cpp does, or, where a
// vertex has no exact form, on the rounded points with their errors (band). The
// comparisons with delta are exact on the exact forms, and on the rounded points
// of the vertices without one (band). delta = kRelativeSplineBand * N, with N
// the largest of the magnitudes of the curves of that stretch or chain and of
// the coordinates of its vertices: no other curve of the loop counts.
//
// Errors. A piece of an ellipse or of a spline has the error of its parameters
// (AnyPosition, kRelativeNearestError), and a vertex the one of FoundVertex:
// both within kRelativeLoopError * max(M, S). A bulge and a middle are those
// of boundary_rule.hpp.
//
// Domain. The whole circle of a circular piece of a CurveLoop is within
// kMaxCoordinate, as nestContours and clipToRegion ask (any_region.hpp,
// "Checking a loop"). Where the bulge of boundary_rule.hpp would leave it, near
// the border, the piece takes the nearest bulge that does not; when none does
// (a circle that touches opposite sides), its ends move inside too, and leave
// their vertices for a joint. Each change is at most kRelativePointError * K,
// K = kMaxCoordinate. A stretch of about half a turn may turn by more between
// its rounded ends: moved inside, it is exactly half a circle, with the end of
// larger error brought opposite to the other one, still within that error of its
// exact vertex. The Polylines keep the doubles of boundary.hpp.
//
// Weights. The size of the weights of a spline changes nothing, only their
// ratios do (spline.hpp, kMaxSplineWeightRatio): the products with them are made
// after a scaling by a power of two, which is exact. A cut piece then takes back
// the size of the data, unless that would round one of its weights (near the
// smallest double): it keeps the scaled weights, with the same ratios. A whole
// spline always has the doubles of the data.
//
// Determinism (ADR 0008, point 5): all the computation is in
// any_loop_builder.cpp; the loop is first turned to start at its vertex of
// smallest place, so the result does not depend on the stretch it is given
// from. The functions allocate, so they are not noexcept.

#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/any_region.hpp"
#include "solid_space/geom2d/curves.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A vertex of a loop found among the curves.
struct FoundVertex {
    /// Its place in the order of all the vertices by (x, y), decided once by
    /// the arrangement. Two vertices of a loop never have the same place, even
    /// when they have the same doubles.
    std::size_t place = 0;
    /// The vertex as it is returned: the doubles of the data when it is an end
    /// of the data, a rounded point otherwise. Within the domain: a rounding
    /// beyond robust::kMaxCoordinate is brought back to it (ADR 0013, point 1).
    Point2 point;
    /// A bound of the distance from `point` to the exact vertex; read only
    /// without an exact form.
    double error = 0.0;
    /// The exact vertex, when it has this form.
    std::optional<ExactPoint> exact;
};

/// What a stretch is made of.
enum class FoundSource : std::uint8_t {
    /// A stretch of an input curve (for an elliptical arc, also of its
    /// extension on the same ellipse).
    curve,
    /// A stretch of a link of step 2: straight.
    link,
    /// A stretch of the extension of a spline, along its ray: straight.
    extension,
};

/// An end of a passage.
struct PassageEnd {
    /// The position on the curve. Read for an ellipse and a spline only.
    /// atStart and atEnd stand for the ends of the data, whatever the
    /// parameter; for a closed spline, unlike SplinePosition, atEnd is the
    /// seam reached from before it (u_n) and atStart the seam left (u_p).
    AnyPosition position;
    /// For a spline: the place of the parameter in the exact order of all the
    /// passage ends of that spline. The same end has the same place in the two
    /// passages that meet there; the seam of a closed spline has two places,
    /// the smallest and the largest.
    std::size_t place = 0;
};

/// A way in which a curve runs a stretch.
struct FoundPassage {
    /// The ends in the direction of the curve: for a spline, from.place is
    /// smaller than to.place, so a passage never runs through the seam.
    PassageEnd from;
    PassageEnd to;
    /// True when the loop runs the stretch against the input curve.
    bool reversed = false;
};

/// The circle of a circular stretch.
struct FoundCircle {
    CircleSupport support;
    /// The direction in which the loop runs it.
    bool counterclockwise = true;
};

/// A stretch of a loop, from `start` to the start of the next stretch.
struct FoundStretch {
    FoundVertex start;
    FoundSource source = FoundSource::curve;
    /// The input curve, or the lower of the two curves of a link.
    std::size_t curve = 0;
    /// The higher of the two curves of a link; read only for a link.
    std::size_t otherCurve = 0;
    /// How the curve runs the stretch. None for a link, one otherwise; one or
    /// more for a stretch of a spline, in any order. For a straight or
    /// circular stretch and for an extension only `reversed` is read.
    std::vector<FoundPassage> passages;
    /// The circle, for a stretch of an Arc, a Circle or a curved
    /// PolylineSegment, as the arrangement took it (step 1 converts the arcs).
    std::optional<FoundCircle> circle;
    /// For a circular or elliptical stretch: true when it turns by more than
    /// half a turn (around the centre, or on the unit circle of the ellipse).
    /// A stretch from a vertex back to it turns by a whole turn.
    bool aboveHalfTurn = false;
};

/// The middle of a circular stretch above half a turn, exactly.
struct ExactMiddle {
    CircleSupport circle;
    ExactPoint from;
    ExactPoint to;
};

/// A point of the sequence that orders the loops at equal depth
/// (boundary.hpp, DetectedBoundary::loops; any_region.hpp,
/// DetectedAnyBoundary::loops).
struct SequencePoint {
    Point2 point;
    /// A bound of the distance from `point` to the exact one.
    double error = 0.0;
    /// The place of the vertex, for a vertex of the loop.
    std::optional<std::size_t> place;
    /// The exact point, when it has this form.
    std::optional<ExactPoint> exact;
    /// The exact middle of a stretch whose ends are both exact.
    std::optional<ExactMiddle> middle;
};

/// A loop as detectBoundary returns it.
struct BuiltAnyLoop {
    /// The loop and its origins; the depth is left at 0.
    AnyRegionLoop region;
    /// The points that order it among the loops at the same depth: the
    /// vertices of a Polyline, the point centre - (radius, 0) of a Circle, the
    /// starts of the pieces of a CurveLoop.
    std::vector<SequencePoint> sequence;
};

/// The order by (x, y) of two points: by place when both have one, exact when
/// both have an exact form, otherwise on the rounded points, where coordinates
/// closer than the two errors count as equal (band). The band does not make a
/// strict weak order out of points of different kinds: a caller that sorts
/// uses an algorithm defined for any comparison (an insertion sort).
[[nodiscard]] Sign compareSequencePoints(const SequencePoint& a, const SequencePoint& b);

/// The order of two loops at the same depth: their sequences, point by point,
/// a shorter one first when it is the start of the other; zero when they are
/// equal, and the caller breaks the tie.
[[nodiscard]] Sign compareSequences(const BuiltAnyLoop& a, const BuiltAnyLoop& b);

/// Builds the returned loops of one call of detectBoundary.
class AnyLoopBuilder {
public:
    /// `curves` are the input curves of detectBoundary; they must outlive the
    /// builder. Only the curves that give stretches to a loop are read, and
    /// those are valid.
    explicit AnyLoopBuilder(std::span<const AnyCurve> curves);

    /// The loop that stands for a simple loop given counterclockwise, from any
    /// of its stretches; nothing when no piece is left (any_region.hpp, a loop
    /// entirely within the band). Without an ellipse, a spline or an extension
    /// of a spline, the Circle or the Polyline of boundary.hpp; otherwise a
    /// CurveLoop. Precondition: at least one stretch.
    [[nodiscard]] std::optional<BuiltAnyLoop> build(std::span<const FoundStretch> loop) const;

private:
    std::span<const AnyCurve> m_curves;
};

}  // namespace solid_space::geom2d::detail

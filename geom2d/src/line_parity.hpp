// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The even-odd parity of a region whose loops have sides of any kind, along a
// straight host and at a sample (any_region.hpp, "Bands"; ADR 0026, "Prove
// eseguite" and Decisione, points 2, 4 and 8; ADR 0015). Internal to geom2d:
// nothing here is part of the public contract. Stage 0.5, package PS12; PS3
// (clipToRegion), PS4 (nestContours) and PS7 (the arrangement) use it without
// changing it.
//
// What is here, about a region made of loops already checked (loop_sides.hpp):
// - SideRegion::lineParts(): the cuts of a straight host, in order, and the
//   class of every open part between two of them (PartClass, region_parts.hpp);
// - SideRegion::sampleAt() and samplePart(): whether a point, a vertex or an
//   open part of a side lies inside or outside the region, without rounding it.
// Every traversal counts: two equal loops, or a stretch run twice, cancel
// (#507).
//
// The line. Let h be the height over the host (positive on its left). A loop is
// a closed path (loop_sides.hpp), made of legs between nodes: its vertices, the
// ends of the stretches, and on a spline some parameters chosen on the way.
// - The sign of h at a node is decided once, exactly, and serves both legs that
//   meet there.
// - The parity on the left of the host is that of a line moved to its left by
//   an infinitely small amount: there a zero of h counts as negative. On its
//   right a zero counts as positive. So on each of the two lines no node has
//   height zero, a leg crosses the line an odd number of times exactly when
//   its two nodes have different signs, and around a closed path the changes
//   are even: no part is ever left open, whatever the gaps between the sides.
// - As the line goes back to the host, a crossing next to a node of height zero
//   tends to that node, and one inside a leg to the point where h changes sign.
//   So every crossing is an exact point of the host that flips the left parity,
//   the right one or both, and the class of a part is read from the two:
//   inside with both odd, on the boundary with one, outside with none. A
//   vertex, a tangency, a side along the host and a path that crosses itself
//   need no case of their own.
//
// What is exact. A leg along a line, a circle or an ellipse, and a gap, meet the
// host in points with one square root, compared exactly: with no spline, every
// cut, its order and every class are exact for the path, so for the region
// itself unless it has a rounded end within the band of the decision.
//
// A spline. On each of its arcs (SplineArc, spline_arcs.hpp) h times the weight
// is a polynomial whose Bernstein coefficients are exact. An arc whose control
// points all lie on the host lies on it (and only then): it is a leg between two
// nodes of height zero. Any other arc is halved until each piece
// - lies within delta / 4 of the host, but for 1/64 of it, where delta =
//   kRelativeSplineBand times the magnitude of this spline alone (#506: no
//   other curve enters). Pieces that follow each other, also across two arcs,
//   are one run in the band, whatever its length: none of them is divided to
//   the end of the doubles;
// - or has no zero, or one simple crossing.
// The ends of a run are nodes, with the exact sign of h: with opposite signs
// the run has one crossing, otherwise none. So a crossing that is missed comes
// with another one in the same run, and the outcome is that of a spline moved
// within the band. A crossing is located on the exact spline and then replaced
// by an exact point of the host within the error of LineCut::rounded: from there
// on the order of the cuts is exact for these points. Crossings so close that
// they may be the same one get the same point, so that a stretch common to two
// loops, or run twice, moves as one: its traversals cancel or add up whichever
// way, and with whichever knots, each is written (ADR 0026, points 4 and 8).
//
// The sample. The parity is counted on the half-line that runs from the point
// toward +x at the height of the point plus an infinitely small amount, as in
// winding.hpp, with the heights of the vertices decided exactly once more. A
// side whose box lies on the right of the sample counts through its two
// vertices only. Around the sample:
// - a line, a circle or an ellipse is decided exactly, also about a point with
//   a square root of its own: an arc is split where its tangent is horizontal,
//   and the side of the point with respect to the diameter through these two
//   points, with the sign of the implicit equation, says whether the arc
//   passes on its right;
// - a spline is halved, exactly, until its stretches are apart from the sample.
//   One smaller than delta / 8 that is not apart is near the sample, and so is
//   a gap whose box holds it: the answer is then `near`, not a parity. The size
//   is that of the stretch in the plane, so the knots do not matter.
// So about loops without splines and without rounded ends the answer is always
// certain, and otherwise it is certain when the sample is farther than delta
// from every spline and rounded end, with N the largest of the magnitudes of
// that spline and of the coordinates of the sample.
//
// All the computation is in line_parity.cpp (ADR 0008, point 5): no
// trigonometry. The functions allocate, so they are not noexcept.

#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "loop_sides.hpp"
#include "region_parts.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "spline_arcs.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A point where a host is cut.
struct LineCut {
    /// Lies exactly on the line of the host.
    ExactPoint point;
    /// True for a crossing with a spline between two of its nodes: the exact
    /// crossing is within 4 * kRelativePointError times the largest of the
    /// magnitudes of the spline and of the host of this point. False when the
    /// point is exact for the path.
    bool rounded = false;
};

/// A host split by the loops.
struct LineParts {
    /// Distinct cuts, in the exact order along the host: the points where it
    /// crosses, touches or leaves a side, and the ends of a bounded host. A
    /// touch within the band of a spline may have no cut.
    std::vector<LineCut> cuts;
    /// One class between each cut and the next one. The two unbounded parts of
    /// an extended host, or the whole of it when it has no cuts, are outside.
    std::vector<PartClass> classes;
};

/// A side of the region: sides[side] of loop `loop`.
struct SideRef {
    std::size_t loop = 0;
    std::size_t side = 0;

    friend bool operator==(const SideRef&, const SideRef&) = default;
};

/// Where a sample lies.
enum class SampleState : std::uint8_t {
    outside,
    inside,
    /// Exactly on a side that is a line, a circle or an ellipse.
    on,
    /// Too close to a spline, to a rounded end or to the box of a vertex, for
    /// what the sample is: no parity is given (band).
    near,
};

struct SampleAnswer {
    SampleState state = SampleState::outside;
    /// With on and near, the first such side, in the order of the loops.
    std::optional<SideRef> side;
};

/// An open part of a side: the points of its carrier strictly between two
/// others, as the contacts with another loop divide it.
struct OpenPart {
    SideCarrier carrier;
    /// The part runs from `from` to `to` in the direction of the carrier
    /// (counterclockwise, or by increasing parameter, through the start of a
    /// closed spline if `to` comes before `from`), or against it when
    /// backward is true. On a line the direction does not matter. Contacts
    /// ordered along LoopSide::curve run backward when LoopSide::clockwise.
    CurveBound from;
    CurveBound to;
    bool backward = false;
    /// True for a closed carrier less one point, `from` (`to` is not read).
    /// Otherwise the two bounds are different points.
    ///
    /// A Box, or an interval of a spline, stands for every point of the carrier
    /// in it: the part that counts is the one beyond all of them. For a circle
    /// or an ellipse they are the points in the directions between which the
    /// box is seen from the centre.
    bool wholeTurn = false;
};

/// Some loops, taken together with the even-odd rule, indexed for many
/// questions. It refers to the loops, which must outlive it and not change.
class SideRegion {
public:
    explicit SideRegion(std::span<const LoopSides> loops);

    /// The cuts and the classes of a host taken as given, or as its whole line
    /// with Extension::extended. The answer depends on the host and on the
    /// loops only, and a host with its ends swapped gives the same points in
    /// the reverse order. Precondition: finite ends, within the domain and
    /// distinct.
    [[nodiscard]] LineParts lineParts(const LineMeaning& host, Extension extension) const;

    /// A point of doubles, or an exact point.
    [[nodiscard]] SampleAnswer sampleAt(Point2 point) const;
    [[nodiscard]] SampleAnswer sampleAt(const ExactPoint& point) const;

    /// A vertex: its exact point, or every point of its box (near unless the
    /// whole box is apart from every side).
    [[nodiscard]] SampleAnswer sampleAt(const LoopVertex& vertex) const;

    /// An open part of a side, by a point of it chosen strictly between its
    /// bounds, outside their boxes and intervals, and never rounded. The first
    /// of kPartSamples points, in a fixed order, whose answer is certain
    /// decides. On a spline the point counts with every point within delta / 4
    /// of it, delta being that of the spline, since its control points may move
    /// by delta. With state near the part runs within the band of the region at
    /// every sample, or its bounds are not told apart (they overlap, or a box
    /// holds the centre): the caller treats it as a common stretch. A part of a
    /// line, a circle or an ellipse that runs along a side of the region gives
    /// on.
    [[nodiscard]] SampleAnswer samplePart(const OpenPart& part) const;

private:
    [[nodiscard]] SampleAnswer sample(const ExactPoint& point, const Box& around, bool grown) const;

    template <typename Wanted, typename Visit>
    void visitSides(Wanted wanted, Visit visit) const;

    std::span<const LoopSides> m_loops;
    std::vector<SideRef> m_sides;
    // For each of m_sides, the arcs of a spline; none for the other carriers.
    std::vector<std::vector<SplineArc>> m_arcs;
    // A complete binary tree over m_leaves sides (a power of two): node 1 is
    // the root, the children of node k are 2k and 2k + 1, and every node holds
    // the hull of the boxes of its sides. Consecutive sides of a loop are
    // close to each other, so a query leaves out most of them at once.
    std::vector<Box> m_boxes;
    std::size_t m_leaves = 1;
};

/// The most points that samplePart() tries.
inline constexpr std::size_t kPartSamples = 15;

}  // namespace solid_space::geom2d::detail

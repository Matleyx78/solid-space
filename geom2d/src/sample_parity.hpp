// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Whether a point, a vertex or an open part of a side lies inside or outside a
// region whose loops have sides of any kind, by the even-odd rule and without
// rounding it (any_region.hpp, "Bands"; ADR 0026, Decisione, points 2, 4 and 8).
// Internal to geom2d: nothing here is part of the public contract. Stage 0.5,
// package PS15; PS4 (nestContours) and PS7 (the arrangement) use it without
// changing it. Every traversal counts: two equal loops cancel (#507).
//
// The parity is counted on the half-line that runs from the point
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
// All the computation is in sample_parity.cpp (ADR 0008, point 5): no
// trigonometry. The functions allocate, so they are not noexcept.

#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "loop_sides.hpp"
#include "side_region.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace solid_space::geom2d::detail {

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

/// A point of doubles, or an exact point.
[[nodiscard]] SampleAnswer sampleAt(const SideRegion& region, Point2 point);
[[nodiscard]] SampleAnswer sampleAt(const SideRegion& region, const ExactPoint& point);

/// A vertex: its exact point, or every point of its box (near unless the whole
/// box is apart from every side).
[[nodiscard]] SampleAnswer sampleAt(const SideRegion& region, const LoopVertex& vertex);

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
[[nodiscard]] SampleAnswer samplePart(const SideRegion& region, const OpenPart& part);

/// The most points that samplePart() tries.
inline constexpr std::size_t kPartSamples = 15;

}  // namespace solid_space::geom2d::detail

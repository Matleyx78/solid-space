// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Where a spline is over a line, on it and under it (any_region.hpp, "Bands";
// ADR 0026, "Prove eseguite" and Decisione, points 2, 4 and 8). Internal to
// geom2d: nothing here is part of the public contract. Stage 0.5, package PS12;
// the parity along a host (PS14) uses it without changing it.
//
// Let h be the height over the line, positive on its left. The parity of a
// closed path is read from the signs of h at its nodes: each is decided once and
// serves both legs that meet there, so around the path the changes are even and
// no part is left open, whatever the gaps between the sides. A spline needs
// nodes of its own, between its two ends: here they are.
//
// On each arc (SplineArc, spline_arcs.hpp) h times the weight is a polynomial
// whose Bernstein coefficients are exact, and so is every sign here: the zeros of
// h are those of the spline given, whatever the knots, the degree and the
// direction it is written with. An arc whose control points all lie on the line
// lies on it (and only then). Any other one is halved until each piece has no
// zero, or one simple crossing, or is a point for the error of a crossing: in
// time also where the spline runs along the line, within its band.
//
// A crossing is located on the exact spline and then replaced by an exact point
// of the line within the error that LineCrossing states: from there on the order
// of the crossings along the line is exact for these points. So the outcome is
// that of the spline shifted by far less than delta (#506; delta is
// kRelativeSplineBand times the magnitude of this spline alone). Crossings that
// are an even number within that error may be left out together.
//
// Two traversals of the same points. Written with the same arcs, by splines of
// the same magnitude, they have the same stretches and the same crossings bit
// for bit, in either direction. Written otherwise, every crossing of one has its
// place within the sum of the two errors from that of the other: PS14 brings them
// to one place, and the two cancel (#507).
//
// All the computation is in spline_over_line.cpp (ADR 0008, point 5): no
// trigonometry. The functions allocate, so they are not noexcept.

#include "carriers.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "spline_arcs.hpp"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A point of a spline where the sign of its height is known exactly.
struct HeightNode {
    Sign sign = Sign::zero;
    /// The exact point, only where the sign is zero; otherwise it is not set.
    ExactPoint point;
};

/// A point of the line where a spline crosses it.
struct LineCrossing {
    /// Lies exactly on the line.
    ExactPoint point;
    /// The exact crossing of the spline is at most this far: kCrossingError
    /// times the magnitude of the spline. As every bound of an error, for a
    /// magnitude of at least 2^-50 (ADR 0013, point 2): below it the signs are
    /// still exact, but this is no bound, and for a subnormal one it may be zero.
    double error = 0.0;
};

/// The error of a crossing over the magnitude of its spline.
inline constexpr double kCrossingError = 0x1.4p-48;
static_assert(kCrossingError < 2 * kRelativePointError);

/// A stretch of a spline about the zeros of its height, in one of three forms:
/// - a crossing: the signs are opposite, and `crossing` is set;
/// - a node, a point of height zero: one of the two signs is zero, and the other
///   is the one that the height takes next to that point, on that side;
/// - a stretch along the line: both signs are zero.
struct HeightStretch {
    HeightNode from;
    HeightNode to;
    std::optional<LineCrossing> crossing;
};

/// The stretches of some consecutive arcs of a spline, those of splineArcs(), in
/// the order of its parameter, over a line taken whole. `magnitude` is that of
/// the spline (SplineMeaning::magnitude).
///
/// They hold every zero of the height on the closed arcs, but for some that
/// change no sign. An isolated tangency inside an arc, with the same sign on its
/// two sides, may be left out: whether it is given, as a point of height zero,
/// depends on the parameter where it falls. So may an even number of crossings
/// within their error (see the top of this file). The parity is the same either
/// way.
///
/// So between two stretches, before the first and after the last one, the sign
/// does not change: `to` of a stretch and `from` of the next one have the same
/// sign, and with sign zero they are the same point. A point of height zero that
/// is given inside the spline is therefore given twice, as the end of a stretch
/// and the start of the next one; the first and the last point of the arcs only
/// once, at their side.
///
/// Precondition: the ends of the line are distinct and within the domain.
[[nodiscard]] std::vector<HeightStretch> stretchesOverLine(const LineMeaning& line,
                                                           std::span<const SplineArc> arcs,
                                                           double magnitude);

/// The point of a control point, or of an end of a stretch of an arc.
[[nodiscard]] ExactPoint pointOf(const ExactControl& control);

/// The control points of the two halves of an arc, or of a part of it, with the
/// first ones first: de Casteljau's algorithm, exact (sums and shifts).
/// Precondition: at least one control point.
[[nodiscard]] std::array<std::vector<ExactControl>, 2> halvesOf(std::vector<ExactControl> controls);

}  // namespace solid_space::geom2d::detail

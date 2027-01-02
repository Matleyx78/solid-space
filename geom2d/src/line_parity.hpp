// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The even-odd parity of a region whose loops have sides of any kind, along a
// straight host (any_region.hpp, "Bands"; ADR 0026, "Prove eseguite" and
// Decisione, points 2, 4 and 8; ADR 0015). Internal to geom2d: nothing here is
// part of the public contract. Stage 0.5, package PS14; PS3 (clipToRegion) and
// PS7 (the arrangement) use it without changing it.
//
// lineParts() gives the cuts of a host, in order, and the class of every open
// part between two of them (PartClass, region_parts.hpp). Every traversal
// counts: two equal loops, or a stretch run twice, cancel (#507).
//
// Let h be the height over the host (positive on its left). A loop is a closed
// path (loop_sides.hpp), made of legs between nodes: its vertices, the ends of
// the stretches, and on a spline those of spline_over_line.hpp.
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
// A crossing of a spline is an exact point of the host within its error
// (LineCrossing). Crossings of splines so close that they may be the same one
// are taken two by two, as many as possible, and both of each pair leave the
// parity: so a stretch common to two loops, or run twice, moves as one and its
// traversals cancel, whichever way and with whichever knots each is written
// (ADR 0026, points 4 and 8; the proof is in line_parity.cpp). In particular no
// part is inside two loops that are the same set of points. Two crossings that
// close of different curves cancel too: no part that short is left between
// them. Crossings without splines are never changed so, but for one of them and
// one of a spline.
//
// All the computation is in line_parity.cpp (ADR 0008, point 5): no
// trigonometry. The functions allocate, so they are not noexcept.

#include "carriers.hpp"
#include "region_parts.hpp"
#include "side_region.hpp"
#include "solid_space/geom2d/intersection.hpp"

#include <vector>

namespace solid_space::geom2d::detail {

/// A point where a host is cut.
struct LineCut {
    /// Lies exactly on the line of the host.
    ExactPoint point;
    /// True for a crossing with a spline (LineCrossing): the exact crossing is
    /// within 5 * kRelativePointError times the magnitude of the spline of this
    /// point (for a magnitude of at least 2^-50, as LineCrossing says). False
    /// when the point is exact for the path; a crossing with a spline that may
    /// be the same point, within that error, is then given there.
    bool rounded = false;
};

/// A host split by the loops.
struct LineParts {
    /// Distinct cuts, in the exact order along the host: the points where it
    /// crosses, touches or leaves a side, and the ends of a bounded host. The
    /// classes on the two sides of a cut may be the same. Where the host only
    /// touches a spline between two of its nodes there may be no cut.
    std::vector<LineCut> cuts;
    /// One class between each cut and the next one. The two unbounded parts of
    /// an extended host, or the whole of it when it has no cuts, are outside.
    std::vector<PartClass> classes;
};

/// The cuts and the classes of a host taken as given, or as its whole line with
/// Extension::extended. The answer depends on the host and on the loops only,
/// and a host with its ends swapped gives the same points in the reverse order.
/// Precondition: finite ends, within the domain and distinct.
[[nodiscard]] LineParts lineParts(const SideRegion& region, const LineMeaning& host,
                                  Extension extension);

}  // namespace solid_space::geom2d::detail

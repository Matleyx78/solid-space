// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// A spline with itself: its monotone stretches, the points where it meets
// itself and the stretches that it runs more than once (ADR 0026, "Che cosa
// manca", point 4; Decisione, points 5 and 9; any_region.hpp, detectBoundary,
// steps 1, 3 and 5). Internal to geom2d: nothing here is part of the public
// contract. Stage 0.5, package PS5; PS7 (the arrangement) and PS8 (free ends
// and extensions) use it without changing it. The proofs and the choices are in
// spline_self.cpp.
//
// Band. delta = kRelativeSplineBand * N, with N the magnitude of the spline
// alone (#506). For a judgement that involves a ray of the extension, N also
// takes the coordinates of the part of the plane where the ray and the other
// stretch may meet, so a long ray never widens the band of the curve. Outside
// the band every outcome below is the exact one; inside it the outcome is free
// and deterministic (ADR 0013, point 4).
//
// The monotone stretches. The useful interval is divided at every knot and
// where x or y turns. On a stretch each coordinate never goes back by more than
// a sag of about delta / 8 (the rounding of the coefficients when that is
// larger, for high degrees), and as much again where two turns are taken as one
// (a cusp), so:
// - a stretch does not meet itself: two points of it that coincide enclose a
//   loop no larger than the sag, which is no meeting (below);
// - the stretch lies in the box of its two ends, grown by the sag: the box to
//   discard pairs with (MonotoneStretch::minX ... maxY).
// The division parameter is known within a certified interval (start, end):
// the exact derivative of that coordinate changes sign in it. It is wide only
// where the coordinate moves by less than the sag along it (an almost vertical
// or horizontal part). The double used to divide, from and to, lies in it.
//
// The meetings. Two parameters u < v, distinct passages of the curve through
// one point:
// - crossing: the two branches change side there. With `certified`, the box
//   first x second holds exactly one exact solution of C(u) = C(v), and it is
//   regular. Without, the branches change side within the box but the solution
//   is not a regular one (both pass there at a corner or at a stationary
//   point, or they run within the band along the box);
// - contact: the branches touch without changing side, or an end of the spline
//   (or of a ray) lies on another part of the curve (a spline shaped as a 6,
//   with v exactly the end). A contact is always in the band: listed when the
//   points of u and v are within delta / 8 of each other.
// Two branches that run near each other without reaching delta / 8 have no
// meeting, and two that run within delta of each other all the way between two
// crossings may have one meeting for both, or none (in the band, so free); the
// same for a loop so thin that its branches never part by more than delta. A
// point through which the curve passes three times gives the three pairs. The
// meetings are in order of u, then of v, and no two of them are the same pair
// of passages. For a closed spline the start and the end are one passage,
// written with the first parameter u_p.
//
// These are not meetings:
// - the common point of two consecutive stretches, a corner, a stationary
//   stretch, the coinciding start and end of a closed spline;
// - a loop whose points all lie within delta of the meeting;
// - the ends of a repeated stretch, and any point along it, for the two
//   traversals that share it: RepeatedStretch says it already.
//
// The repeated stretches. A stretch of the plane, longer than delta, that the
// curve runs more than once (every two traversals within delta / 4 of each
// other), with all its traversals: an interval of parameters each, in order, with
// disjoint interiors. Of many branches, each near the next one, only those that
// are all near each other are one stretch: which ones is free, but traversals
// that run the same points exactly are always together. A traversal is in one
// stretch at most. It is divided where another traversal begins or ends, so
// the traversals of one stretch all run the whole of it; and at the start of a
// closed spline, which no traversal contains in its interior. The bounds of the
// traversals are parameters of the data (knots, ends) or divisions wherever a
// traversal begins or ends at one, otherwise the nearest point of the curve
// to such an end.
//
// The rays (SelfRays). With a ray of the extension, up to a parameter that the
// caller gives, the ray is one more stretch, and its meetings with the curve
// (and with the other ray) are listed with the parameters of spline.hpp
// (u < u_p or u > u_n). The junction of a ray with its end is not a meeting.
//
// The end. Every call ends in a time of a click: two stretches that run near
// each other go through nearPairs() (spline_pairs_near.hpp), which compares
// their coefficients, in parts prepared so that it is always fast, and only
// where they do not simply cross and do not share a stretch. Two that share one
// are compared point by point, at any speed, once for each of the runs of an arc
// run many times. Measured in Release: less than a millisecond for a simple curve,
// about 0.1 s for a cubic with a hundred crossings, about 0.02 s for an arc of
// degree 10 run back at another speed, 0.3 s when it is run sixteen times and 0.9 s
// for thirty-two (0.9 s and 2.2 s with weights as uneven as they may be), about a
// second at worst for a small curve with stops, and less than three seconds for a
// polyline of four thousand sides with 1366 of them run twice (the pairs of
// stretches grow with the square of their number). The exception is a generated curve
// that joins several extremes: an arc of degree 9 or 10 run six times that also
// crosses itself, with weights in no order up to a ratio of 2^19 or with knots near
// 2^39, takes up to about 15 s. With knots near 2^40 one step of the parameter may
// move the point by a visible part of the curve, and a repeated stretch may be missed.
//
// Determinism (ADR 0008, point 5): all the computation is in spline_self.cpp,
// with the operations of exact/interval.hpp, the four operations, std::sqrt,
// std::fabs, std::nextafter, std::frexp and std::ldexp; a fixed order; no
// trigonometry. The functions allocate, so they are not noexcept;
// std::bad_alloc is the only exception that may leave them (ADR 0003, point 5).
//
// spline_meaning.hpp and curve_pair.hpp both declare detail::IntervalPoint: a
// source that includes this header cannot include curve_pair.hpp.

#include "spline_meaning.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace solid_space::geom2d::detail {

/// A closed interval of parameters, lower <= upper. For a meeting at the start
/// of a closed spline it may reach before u_p or after u_n: there the
/// parameters are read around the closed curve (u + (u_n - u_p) is u).
struct ParameterInterval {
    double lower = 0.0;
    double upper = 0.0;
};

/// The part of the extended spline a stretch belongs to.
enum class SelfPart : std::uint8_t {
    startRay,
    curve,
    endRay,
};

/// A stretch where x and y are both monotone (see the top of this file).
struct MonotoneStretch {
    SelfPart part = SelfPart::curve;
    /// The index in SplineMeaning::spans of the span that holds it (curve).
    std::size_t span = 0;
    /// The parameters used as its ends, from < to. Consecutive stretches
    /// share the same double.
    double from = 0.0;
    double to = 0.0;
    /// The certified intervals of the exact ends: a single double at a knot,
    /// at an end of the spline and at the limit of a ray.
    ParameterInterval start;
    ParameterInterval end;
    /// The direction of x and of y along the stretch: 1 when it grows, -1 when
    /// it decreases, 0 when it does not move by more than the sag.
    int alongX = 0;
    int alongY = 0;
    /// The curve is exactly constant on it (a stationary stretch, #336).
    bool constant = false;
    /// A box that holds every point of the stretch.
    double minX = 0.0;
    double maxX = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
};

/// How far the rays of an open spline are taken: the parameter of the far end
/// of each, or nothing for no ray. Preconditions: start < u_p, end > u_n, the
/// points there within the domain (checkParameter()); nothing for a closed
/// spline.
struct SelfRays {
    std::optional<double> start;
    std::optional<double> end;
};

/// The kind of a meeting (see the top of this file).
enum class SelfMeetingKind : std::uint8_t {
    crossing,
    contact,
};

/// A point where the curve passes twice.
struct SelfMeeting {
    SelfMeetingKind kind = SelfMeetingKind::crossing;
    /// The box of the two exact parameters: every common point of the two
    /// branches near this one has its parameters in it.
    ParameterInterval first;
    ParameterInterval second;
    /// The parameters to use, u < v: in the box, or the knot, end or division
    /// next to it that is the same point within the roundings.
    double u = 0.0;
    double v = 0.0;
    /// For a crossing: exactly one exact solution in the box, regular.
    bool certified = false;
};

/// One traversal of a repeated stretch.
struct Traversal {
    double from = 0.0;
    double to = 0.0;
    /// True when it runs against the first traversal of the stretch.
    bool reversed = false;
};

/// A stretch of the plane that the curve runs more than once.
struct RepeatedStretch {
    /// At least two, in order of the parameter, with disjoint interiors.
    std::vector<Traversal> traversals;
};

/// A spline with itself.
struct SplineSelf {
    /// kRelativeSplineBand times the magnitude of the spline.
    double delta = 0.0;
    /// In order of the parameter, the rays included; they cover the whole
    /// interval.
    std::vector<MonotoneStretch> stretches;
    /// In order of u, then of v.
    std::vector<SelfMeeting> meetings;
    /// In order of the first traversal.
    std::vector<RepeatedStretch> repeated;
};

/// The monotone stretches alone, as in splineSelf().
[[nodiscard]] std::vector<MonotoneStretch> monotoneStretches(const SplineMeaning& spline,
                                                             const SelfRays& rays = {});

/// The monotone stretches, the meetings and the repeated stretches of a spline
/// with itself (see the top of this file). Precondition: a prepared spline;
/// rays as SelfRays says (asserted in debug).
[[nodiscard]] SplineSelf splineSelf(const SplineMeaning& spline, const SelfRays& rays = {});

}  // namespace solid_space::geom2d::detail

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The stretches of a spline as exact rational Bezier arcs, for the decisions
// about a region (ADR 0026, Decisione, points 2, 4 and 8). Internal to geom2d:
// nothing here is part of the public contract. Stage 0.5, package PS13;
// line_parity.hpp (package PS12) decides on these arcs.
//
// SplineMeaning (spline_meaning.hpp) keeps the Bezier coefficients of a span as
// intervals, which depend on the knots and on the direction in which the curve
// is written. Here the control points are exact, and an arc is written in one
// way: so two traversals of the same arc are equal bit for bit, and cancel in a
// parity (#507).
//
// All the computation is in spline_arcs.cpp (ADR 0008, point 5). The functions
// allocate, so they are not noexcept.

#include "carriers.hpp"
#include "loop_sides.hpp"
#include "spline_meaning.hpp"

#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A control point in homogeneous coordinates, exact: (w x, w y, w).
struct ExactControl {
    Dyadic x;
    Dyadic y;
    Dyadic w;
};

/// A stretch of a spline in one of its spans, prepared for the decisions as a
/// rational Bezier arc with a parameter s of its own, from 0 to 1. It is
/// written in one way whatever the knots, the common factor of the weights and
/// the direction that give it: the same arc run back, or with other knots, has
/// the same coefficients, so what is computed from them alone is the same, bit
/// for bit.
struct SplineArc {
    /// The control points, exact up to a common positive factor; the weights
    /// are positive, and a zero coordinate is +0.
    std::vector<ExactControl> controls;
    /// The same over the largest weight, rounded correctly: the radius is at
    /// most an ulp, and zero where the quotient is a double. An exact zero is
    /// 0.0, also where the spline has -0.0.
    std::vector<HomogeneousInterval> coefficients;
    /// True when the weights are not all equal.
    bool rational = false;
    /// True when s runs against the parameter of the spline.
    bool backward = false;
    /// Contains the control points, and so the arc; within
    /// robust::kMaxCoordinate.
    Box box;
    /// No less than |dC/ds| on the arc; positive and finite. Its room for the
    /// roundings is a part of the magnitude of the spline: the same arc of two
    /// splines with different magnitudes may have two bounds.
    double speed = 0.0;
};

/// The arcs of the stretch [from, to] of a spline, one for each span, in the
/// order of the parameter: for a side of a loop, from LoopSide::firstParameter
/// to LoopSide::secondParameter. None when from == to. Precondition:
/// u_p <= from <= to <= u_n.
[[nodiscard]] std::vector<SplineArc> splineArcs(const SplineMeaning& spline, double from,
                                                double to);

/// A box that contains these control points, within robust::kMaxCoordinate.
/// Precondition: the control points are within it too, as those of an arc of
/// splineArcs() and of its parts are.
[[nodiscard]] Box boxOfControls(std::span<const ExactControl> controls);

}  // namespace solid_space::geom2d::detail

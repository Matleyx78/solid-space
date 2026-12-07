// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// Two splines that share a stretch or run near each other, for intersect()
// (stage 0.4, package PS18; ADR 0024). Internal to geom2d, used only by
// spline_pairs.cpp ("Two splines"). The proofs and the choices are in
// spline_pairs_near.cpp.
//
// What it does. The solver of two curves (curve_pair.hpp, PS4) recognizes a
// near zone with chords, so along a curved stretch where two splines run at a
// distance d it needs cells about sqrt(min(d, threshold) / curvature) long:
// millions of cells for a shared stretch or for two splines a few delta
// apart. nearPairs() divides the pairs of Bezier arcs of the two splines
// itself, and where their tangents are almost parallel it compares the two
// arcs with the differences of their coefficients, before evaluating, along
// a fitted map between their parameters (affine, or the change of parameter
// of a change of weights): one cell then certifies, at once,
// that two arcs lie within the threshold of each other (a near zone) or that
// they are at least delta / 4 apart (nothing there). Only the cells where the
// two arcs cross at a clear angle, or that it cannot settle, go to the solver
// of two curves.
//
// The result has the meaning of the outcomes of solvePaths() (any_pairs.hpp):
// crossings, near zones and unresolved cells, the zones numbered by groups of
// zones that touch one another; beyond the outcomes the two splines have no
// common point. When no pair of arcs runs near and almost parallel, nothing is
// computed and `used` is false: the caller keeps the solver of two curves on
// the whole splines, as before PS18.
//
// Determinism (ADR 0008, point 5; ADR 0021, point 9): the operations of
// exact/interval.hpp, the four operations, std::sqrt,
// std::fabs and std::nextafter on doubles, a fixed order of divisions; no
// trigonometry. The functions allocate, so they are not noexcept;
// std::bad_alloc is the only exception that may leave them (ADR 0003, point 5).

#include "any_pairs.hpp"
#include "spline_meaning.hpp"

#include <vector>

namespace solid_space::geom2d::detail {

/// The outcomes of the search of two splines (see the top of this file).
struct NearPairs {
    /// True when some pair of arcs runs near and almost parallel: then the
    /// outcomes below replace those of the solver on the whole splines.
    bool used = false;
    /// Crossings and unresolved cells of the solver of two curves, and near
    /// zones (each a nearZone with its group); empty when `used` is false.
    std::vector<PathOutcome> outcomes;
};

/// The outcomes for two splines, with the threshold of the near zones (the
/// delta / 2 of the caller) and the delta of the pair. Preconditions: two
/// prepared splines, 0 < threshold <= delta, both finite.
[[nodiscard]] NearPairs nearPairs(const SplineMeaning& first, const SplineMeaning& second,
                                  double threshold, double delta);

}  // namespace solid_space::geom2d::detail

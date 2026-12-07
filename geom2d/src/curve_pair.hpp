// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The common points of two parametric curves of the plane, certified (ADR
// 0021, "Che cosa lo rende possibile", Decisione, points 5 and 6). Internal to
// geom2d: stage 0.4, package PS4. PS8 (two splines in intersect()), PS15 (the
// self-intersections of the raw parallel) and PS16 (the centres of the
// fillets) use it without changing it.
//
// What it is. A generic tool: it knows neither the spline nor the ellipse.
// Each curve is given by the caller (PairCurve) as two functions that answer,
// with guaranteed errors (the intervals of exact/interval.hpp):
// - for an interval of parameters, a box that holds all its points and a box
//   that holds all its first derivatives there (an envelope);
// - for one parameter, a box around its point and one around its derivative.
// The tool looks for the pairs of parameters (t, s), t on the first curve and
// s on the second, where the two exact curves have the same point.
//
// The search. The rectangle of parameters (the cell) of the two domains, cut
// first at the breaks of each curve, is processed in a fixed depth-first
// order. A cell where the two curves certainly do not meet (their envelopes do
// not touch) is discarded; one where they may meet is either recognized (near
// zone, certified crossing) or divided in two, at the middle of the longer
// interval of parameters (the other one when the longer one cannot be
// divided), lower half first. Two envelopes of a piece of curve are used: the
// box of its points, and its fat chord, the chord between its two end points
// grown by its reach (a bound of the distance between the piece and its chord,
// see "The near test"), which holds the piece. The steps for one cell, in this
// order:
//   1. inside the isolation box of a crossing already found: discarded (the
//      only solution there is that crossing);
//   2. with the option sameCurve, a cell that touches the diagonal t = s: see
//      "The same curve twice" below;
//   3. an envelope with an infinite radius: an unresolved cell (unless the
//      boxes of the points, finite, do not touch);
//   4. the boxes of the points, or the fat chords, farther apart than the
//      threshold: discarded;
//   5. the near test (below): a near zone;
//   6. the fat chords, with their reaches doubled, apart: discarded (the
//      doubling lets pieces less than about half the threshold apart pass the
//      near test at a coarser cell than this one);
//   7. the Krawczyk test (below): a certified crossing;
//   8. otherwise divided; a cell that cannot be divided along either
//      parameter is an unresolved cell.
//
// The outcomes (PairOutcome), each with its rectangles of parameters:
// - crossing: a box that holds exactly one exact solution, where the two
//   curves cross (the Jacobian [C1'(t), -C2'(s)] is regular on the whole
//   isolation box), certified by the Krawczyk step in two variables on an
//   isolation box (the cell grown by a fraction of its size on each side,
//   within the limits of the curves): that is the only solution in the
//   isolation box, and it lies in the box. Exact solutions on the edge of two
//   cells give one crossing, not two;
// - near zone: a cell where it is certified that every point of each curve
//   (on the interval of the cell) lies closer than the threshold to the other
//   curve (on its search domain), without knowing how many solutions there
//   are: a tangency, a grazing crossing, two close points, a short shared
//   stretch, or none (a near miss);
// - near stretch: a chain of near zones that touch one another along the two
//   curves, over a stretch longer than options.minimumStretch on each curve,
//   with the zones at the two ends of the chain (a shared stretch, or almost);
// - unresolved cell: a cell that the tool could neither discard, nor certify,
//   nor recognize as near, with the reason: its parameters cannot be divided
//   any further in double, or an envelope with an infinite radius. It is NOT
//   a near zone, and the caller does not read it as one (below);
// - beyond the outcomes, there is no exact solution: guaranteed.
// What it cannot tell becomes a near zone or a near stretch; a crossing or a
// "no solution here" is true of the exact curves (Esatto dove serve). The band
// is applied by the caller: the tool says where the curves are certainly
// apart, where they cross once, and where they are near.
//
// The near test. For a cell I x J: the piece of the first curve on I lies in
// the threshold of the piece of the second curve on J, and the other way
// round; where that fails, the same with the other piece on an interval grown
// on each side (within its search domain), so that it covers the piece of the
// cell also when the two pieces are shifted along a shared stretch, or run at
// different speeds. Each inclusion is certified with chords: a piece on
// [a, b] lies within its reach (b - a) |radii of the box of the derivative| / 2
// of its chord, and its chord within its reach of it (proof in
// curve_pair.cpp). The cost: the reach grows with the radii of the box of the
// derivative, that is with the turn of the tangent and with the change of the
// speed along the piece. Along a curved shared stretch the zones are about
// sqrt(threshold / curvature) long, so a stretch of length L takes about
// L / sqrt(threshold / curvature) zones; along a straight stretch at a speed
// that varies (a parameter that is not proportional to the length) the zones
// are about sqrt(threshold / (rate of change of the speed)) long. Either way
// the cost grows as 1 / sqrt(threshold), and with a threshold of a few units
// of 2^-44 of the magnitude it is millions of zones or more (ADR 0024). One
// zone is enough only along straight pieces at a constant speed, where the
// box of the derivative is a point but for its roundings. Two splines with a
// shared stretch or that run near each other go first through the search of
// spline_pairs_near.hpp, which compares the coefficients of the two pieces
// instead of their chords. The threshold must be well above the errors of the envelopes: below
// them a shared stretch divides down to the doubles. Where the curves stay
// near without meeting, the near zones are not guaranteed: such a part holds
// no solution, and step 6 may discard it (in practice it is found along
// stretches less than about half the threshold apart).
//
// The Krawczyk test. On an isolation box X with centre m, preconditioner Y
// (the inverse of the centre of the Jacobian) and F(t, s) = C1(t) - C2(s):
// K(X) = m - Y F(m) + (I - Y J(X)) (X - m). When K(X) lies strictly inside X
// and the rows of |I - Y J(X)| sum to less than 1, X holds exactly one zero
// of F (proof in curve_pair.cpp). The box of the crossing is K(X), narrowed by
// a few more Krawczyk steps (each keeps the zero).
//
// The ends of the domains. A solution exactly at the start or the end of a
// search domain lies on the edge of every cell: the Krawczyk test needs the
// isolation box to reach beyond it, so the curve must be evaluable there
// (PairCurve::lowerLimit and upperLimit: the polynomial of a Bezier arc, the
// ray of a spline, the rest of an ellipse). With limits equal to the domain,
// such a solution is a near zone, not a crossing. The box of a crossing may
// then reach beyond the search domain; when it lies wholly beyond it, its
// solution is not one of the domain, and nothing is reported. When it
// straddles the end, the exact solution may lie beyond the end by less than
// the width of the box: the caller reads it as a point within its band.
//
// The same curve twice (options.sameCurve, the self-intersections of PS15).
// The two curves must be the same (same functions, domain, breaks and
// limits). The diagonal t = s is not an outcome, and each self-intersection
// is reported once, with t < s: cells with t > s everywhere are discarded. A
// cell that touches the diagonal is discarded only when the curve is
// certified injective on the union of its two intervals of parameters (the
// box of the derivative there does not contain zero in x or in y, so it lies
// in an open half-plane: a cone with an aperture below a straight angle);
// otherwise it is divided, so a self-intersection with distinct but close
// parameters, near the diagonal, is still an outcome. Neither the near test
// nor the Krawczyk test runs on a cell that touches the diagonal, and their
// grown intervals stay off it: a near zone I x J (I below J) says that every
// point of the curve on I lies closer than the threshold to the curve on the
// parameters beyond the halfway point between I and J, and every point on J
// to the curve on those before it.
//
// The order. The outcomes are sorted by their leading box (box below) on the
// first curve, lower end first, then on the second; then by the upper ends.
// The rectangles of two outcomes (the box of a crossing, the cell of an
// unresolved cell, each zone of a near outcome) have disjoint interiors, and
// an exact solution in the box of a crossing lies in no other outcome. Zones
// of two different near outcomes may touch only when both are near zones of
// the same group (PairOutcome::group).
//
// The end. The division always ends: each division gives two cells with
// fewer doubles than their parent, and a double interval holds finitely many
// doubles. The cells that reach the bottom are unresolved cells with their
// reason; there is no other depth limit and no other reason. The tool never
// stops the program and never loops.
//
// The unresolved cells, downstream (PS8, PS15, PS16), without widening the
// bands of the contract:
// - indivisibleParameters: these are the parameters that doubles cannot hold
//   (#337, SplinePosition). The caller takes the point at such a parameter
//   with the error that SplinePosition declares and decides on that point as
//   on an isolated point;
// - infiniteEnvelope: this arises only from an input beyond real use
//   (overflow). The caller treats it as CONTRATTI.md, "Buchi visibili e no",
//   says: no stop, the simplest choice written in its header with "Revisione
//   del contratto: da fare", and fixed by a test.
//
// Determinism (ADR 0008, point 5). All the computation is in curve_pair.cpp,
// with the operations of exact/interval.hpp, the four operations on doubles,
// std::sqrt, std::fabs and std::nextafter (correctly rounded or exact; the
// heuristic choices, the middle of a cell, the growth of the intervals, the
// length of a group, are made with them too); a fixed order of divisions and
// of processing; no trigonometry. The functions given by the caller must be
// deterministic too. The functions allocate, so they are not noexcept;
// std::bad_alloc is the only exception that may leave them (ADR 0003, point
// 5), besides any exception thrown by the functions of the caller.

#include "exact/interval.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace solid_space::geom2d::detail {

/// A point of the plane with a guaranteed error on each coordinate; also a box
/// that holds a set of points (every point of the set within the radii of the
/// centre).
struct IntervalPoint {
    exact::Interval x;
    exact::Interval y;
};

/// What a curve gives for an interval of parameters or for one parameter.
struct CurveEnclosure {
    /// Holds the points of the curve.
    IntervalPoint point;
    /// Holds the first derivatives of the curve. At a break, both one-sided
    /// derivatives.
    IntervalPoint derivative;
};

/// A closed interval of parameters, lower <= upper, both finite doubles.
struct ParameterRange {
    double lower = 0.0;
    double upper = 0.0;
};

/// A rectangle of parameters: an interval on the first curve and one on the
/// second.
struct ParameterBox {
    ParameterRange first;
    ParameterRange second;
};

/// A parametric curve of the plane, as the caller gives it.
struct PairCurve {
    /// The parameters where solutions are looked for: [start, end],
    /// start < end, both finite.
    double start = 0.0;
    double end = 0.0;
    /// The parameters where the pieces of the curve meet (knots, corners),
    /// strictly increasing and strictly between start and end. No cell
    /// straddles a break.
    std::vector<double> breaks;
    /// Where the two functions below are valid: lowerLimit <= start and
    /// end <= upperLimit, both finite. Beyond the search domain they serve
    /// only the Krawczyk test of solutions at its ends (see "The ends of the
    /// domains" above).
    double lowerLimit = 0.0;
    double upperLimit = 0.0;
    /// For [lower, upper] within [lowerLimit, upperLimit], breaks included:
    /// the boxes that hold every point and every first derivative there.
    /// Radii that are not finite say nothing (an infinite envelope).
    std::function<CurveEnclosure(ParameterRange)> enclose;
    /// For a parameter within [lowerLimit, upperLimit]: the boxes of the point
    /// and of the first derivative there.
    std::function<CurveEnclosure(double)> evaluate;
};

/// The choices of the caller.
struct CurvePairOptions {
    /// The threshold of the near zones (the delta of the caller): finite and
    /// positive, well above the errors of the envelopes.
    double threshold = 0.0;
    /// A group of near zones that touch one another is a near stretch when the
    /// boxes of the points of each curve on it span a diagonal longer than
    /// this, otherwise each of its zones is a near zone. Not negative; zero
    /// makes every group a near stretch. The tool cannot tell a short shared
    /// stretch from a tangency within the threshold (both are near): the
    /// caller chooses the length that separates them for its band.
    double minimumStretch = 0.0;
    /// The two curves are the same curve: see "The same curve twice" above.
    bool sameCurve = false;
};

/// The kind of an outcome (see the header comment).
enum class PairOutcomeKind : std::uint8_t {
    crossing,
    nearZone,
    nearStretch,
    unresolved,
};

/// Why a cell is unresolved.
enum class UnresolvedReason : std::uint8_t {
    /// Not an unresolved cell.
    none,
    /// Neither interval of parameters of the cell can be divided in double.
    indivisibleParameters,
    /// An envelope of the cell has a radius that is not finite.
    infiniteEnvelope,
};

/// One outcome of the search.
struct PairOutcome {
    PairOutcomeKind kind = PairOutcomeKind::crossing;
    /// The leading box: for a crossing, the box that holds its solution; for a
    /// near zone, the zone; for a near stretch, the zone where the chain
    /// starts along the first curve (the smallest first.lower, then
    /// second.lower); for an unresolved cell, the cell.
    ParameterBox box;
    /// For a crossing, the isolation box: the solution in box is the only one
    /// in it. For the other kinds, box.
    ParameterBox isolation;
    /// For a near stretch, the zone where the chain ends along the first curve
    /// (the largest first.upper, then second.upper). For the other kinds,
    /// box.
    ParameterBox last;
    /// For a near stretch, all its zones, sorted by first.lower, then
    /// second.lower, first.upper, second.upper. Empty for the other kinds.
    std::vector<ParameterBox> zones;
    /// For a near zone or a near stretch, the number of its group of zones
    /// that touch one another, counted from 0 in the order of the outcomes:
    /// the near zones of one group share it, and different groups never touch.
    /// 0 for the other kinds.
    std::size_t group = 0;
    /// For an unresolved cell, why; none for the other kinds.
    UnresolvedReason reason = UnresolvedReason::none;
};

/// The outcomes of the search for the common points of two curves, in the
/// order above. Preconditions (asserted in debug): each curve as PairCurve
/// says; options as CurvePairOptions says; with options.sameCurve, the same
/// start, end, breaks and limits for the two curves.
[[nodiscard]] std::vector<PairOutcome> solveCurvePair(const PairCurve& first,
                                                      const PairCurve& second,
                                                      const CurvePairOptions& options);

}  // namespace solid_space::geom2d::detail

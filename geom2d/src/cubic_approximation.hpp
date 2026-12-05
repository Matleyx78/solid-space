// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The certified approximation of a plane curve by a cubic spline (stage 0.4,
// package PS14; ADR 0022, points 2, 5 and 6). Internal to geom2d: nothing here
// is part of the public contract. offsetCurve() of free_offset.hpp (PS15)
// gives it the pieces of the raw parallel curve; the tool knows nothing of
// offsets: it receives a curve that the caller can evaluate with a guaranteed
// error, and a tolerance.
//
// The input (ApproximatedCurve): an interval of parameters [first, last]; a
// function that gives, at a parameter, intervals around the exact point and
// the exact first derivative (the jet); a function that gives, over an
// interval of parameters, a rectangle that contains every point of the curve
// there (the envelope); the parameters where the curve may not be smooth
// (breaks, such as the knots of a spline of degree 2, where the parallel curve
// has only one-sided derivatives); whether the curve is closed; its two ends,
// already rounded. Also the tolerance T (absolute) and the cap on the control
// points. These are the inputs of the PS14 card, and they are enough for the
// guarantee and for the number of control points. A caller may also give,
// optionally, the envelope of the first derivatives over an interval: it never
// changes the guarantee, and it changes only the work of the certification,
// not the spline, as long as no cover reaches kMaxCoverPieces (below, "The
// work").
//
// The output (CubicApproximation): a Spline of degree 3, nonrational, with
// clamped knots, running in the direction of the curve, whose control points
// pass the data checks of spline_meaning.hpp (checkSplineData()); its first and
// last control points are the given ends, bit for bit (the start again at the
// end of a closed curve), so a closed curve gives a closed spline. Every point
// of the spline lies within T of a point of the curve, and every point of the
// curve within T of a point of the spline (the two directions). Or, when that
// would need more control points than the cap, the outcome
// tooManyControlPoints.
//
// The method: cubic Hermite spans with double inner knots.
// - The knots of the spline are parameters of the curve: first, last, the
//   breaks, and the ends of the spans chosen below. So the spline S and the
//   curve C share the parameter u, and the proof compares them at the same u.
// - On a span [a, b], h = b - a, the cubic interpolates the point and the
//   derivative of the curve at both ends (Hermite): with A_a, A_b the points
//   (the given ends at first and last, the centres of the jets elsewhere) and
//   V_a, V_b the centres of the derivatives, its Bezier points are
//       A_a,  A_a + (h / 3) V_a,  A_b - (h / 3) V_b,  A_b.
//   The middle two are control points of the spline. Inside a stretch between
//   breaks the inner knots are double, so the spline is C1 there, as the
//   splines that OFFSET of AutoCAD writes (ADR 0022, "Dai file"): the point of
//   the spline at a double knot is the combination
//       J = (h_next L + h_prev R) / (h_prev + h_next)
//   of the control points L and R on its two sides, which is A when L and R
//   are exactly A -+ (h / 3) V; with rounding J only comes near A (below).
//   At a break (and at a double knot where J is too far from A) the knot is
//   triple and A itself is a control point: the spline is C0 there, and each
//   side takes its one-sided derivative.
// - The spans are chosen greedily, from the start of each stretch: the
//   longest span accepted (a parameter b found by halving, then by bisection,
//   kRefinements steps), then the next one from its end. A span is tried on
//   an estimate (the distance of the cubic from the jets at seven points)
//   below 3/4 T, then certified (below); a span that the certification refuses
//   is halved. The Hermite cubic is within O(h^4) of the curve, and the
//   greedy spans are about the longest possible: with T = 2^-16 S, on the raw
//   parallel curves of O1, O2 and O5 of the files of AutoCAD (written in
//   cubic_approximation_test.cpp) the splines have 60, 12 and 16 control
//   points, AutoCAD 64, 12 and 16 (the PS14 card allows 1.5 times), in a few
//   milliseconds.
// - The end: a span is never shorter than two consecutive doubles, and the
//   halving stops after kMaxHalvings steps; a span that cannot be accepted, or
//   more control points than the cap, give tooManyControlPoints. Every loop is
//   bounded (the spans by the cap, the halvings and bisections by their
//   constants, the certification by kMaxCoverPieces), so the tool always ends.
//
// The guarantee: the distance in the two directions follows from a parametric
// bound. Let D(u) = C(u) - H((u - a) / h) on a span [a, b], with H the cubic
// with the Bezier points above (the ideal span). If |D(u)| <= T' for every u
// in [a, b], then every point H(s) is within T' of C(a + s h) and every point
// C(u) within T' of H((u - a) / h): one bound gives both directions, since
// u -> (u - a) / h maps [a, b] onto [0, 1].
// The certification proves |D(u)| < T' = 15/16 T on the span with the
// envelopes (of the curve and of the difference between curve and cubic),
// never with samples. The span is covered by pieces [v, w] (doubles): first
// the whole span, then halves of the pieces that the bound does not settle,
// left to right, at most kMaxCoverPieces of them. On a piece, with m a double
// in [v, w], d the distance from m to an end of the piece (each half [v, m]
// and [m, w] is bounded on its own, so no maximum is needed) and every u of
// that half, the derivative of the cubic, H'(s) / h, has its own derivative
// H''(s) / h^2 between Q0 / h^2 and Q1 / h^2, Q0 = 6 (B2 - 2 B1 + B0) and
// Q1 = 6 (B3 - 2 B2 + B1) (H'' is linear in s), so componentwise:
// - from the point envelope E of C over [v, w] (always given):
//       |D(u)| <= |E - H(s_m)| + d (|H'(s_m) / h| + d (|Q0| + |Q1|) / h^2),
//   since C(u) lies in E and, by the mean value theorem, H(s) within
//   d (|H'(s_m) / h| + d (|Q0| + |Q1|) / h^2) of H(s_m);
// - and, when the caller gives the derivative envelope E' of C over [v, w],
//   also, by the mean value theorem applied to D,
//       |D(u)| <= |D(m)| + d (|E' - H'(s_m) / h| + d (|Q0| + |Q1|) / h^2),
//   with D(m) = C(m) - H(s_m) from the jet at m;
// either bound holds, so each coordinate takes the one with the smaller
// centre (the point bound alone without E'). Every quantity is an interval
// of exact::Interval (interval.hpp) that contains it; |X| of an interval (centre c, radius r) is
// bounded by the real |c| + r, itself kept in an interval, so the bounds are real numbers B_x and
// B_y with |D_x(u)| <= B_x, |D_y(u)| <= B_y, and the half is settled when
// certainSign(T'^2 - (B_x^2 + B_y^2)) is positive: then |D(u)| < T'. A piece
// whose jet gives |D(m)| >= T' (on the centres) fails the span at once, and
// so does a cover with more than kMaxBlindPieces pieces whose envelopes say
// nothing (no bound at all for a coordinate): halving such pieces has not
// helped, and the span is halved instead.
// The actual spline differs from the ideal spans only at the double knots,
// where its point is J instead of A: on a span, S(u) - H(s) = (J_a - A_a)
// B_(0,3)(s) + (J_b - A_b) B_(3,3)(s), of length at most max |J - A| since the
// two Bernstein polynomials sum to at most 1. Each |J - A| is certified below
// T / 16 with intervals, after all the knots are known; a double knot where it
// is not becomes triple (A is then a control point: J = A). So
// |S(u) - C(u)| < 15/16 T + 1/16 T = T on every span, and the spline lies
// within T of the curve in the two directions.
// The control points are checked to be finite and within
// robust::kMaxCoordinate before a span is certified (a span that breaks the
// check is refused, so it is shortened: its middle control points come nearer
// the curve), and the knots are parameters of the curve: the result passes
// checkSplineData().
//
// The work. The point bound is of the first order in the length of the piece:
// E is about C(m) +- |C'| d, so a piece settles when 2 |C'| d (more, as much as
// E is wider than the curve needs) is below T' - |D(m)|, and the cover of a
// span of arc length l has a number of pieces proportional to l / T. On the
// curves of cubic_approximation_test.cpp, with T = 2^-16 S, it is 7 to 10 l / T
// for a whole curve (the pieces that settle, the halved ones above them and the
// spans refused): 0.3 to 1.7 million evaluations of the envelope per curve,
// 0.08 to 0.8 s in a release build. The derivative bound is of the second
// order: with E', |E' - H'(s_m) / h| is about |C''| d, and a few pieces per
// span are enough (0.8 to 5 thousand evaluations per curve, 0.2 to 3 ms):
// PS15 may give E' to be faster, never to be right. Both give the same spline
// as long as no cover reaches kMaxCoverPieces, since the spans are chosen by
// the estimate on the jets and the certification only accepts or refuses
// them; a span whose cover would be longer is halved, which keeps the
// guarantee and adds control points (the cubic of the tests, one span with
// E', gives two without, after 2.4 million evaluations).
// cubic_approximation_test.cpp checks the same spline with and without E'.
//
// Determinism (ADR 0022, point 9; ADR 0008, point 5): all the computation is
// in cubic_approximation.cpp, with sums, products and quotients of doubles and
// the operations of interval.hpp, no trigonometry; the order of the divisions
// is fixed. The result depends only on the doubles that the functions of the
// curve return. The functions may allocate, so they are not noexcept.

#include "exact/interval.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_meaning.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace solid_space::geom2d::detail {

/// Which side of a parameter the curve is read from: it matters only at a
/// break, where the two one-sided derivatives may differ.
enum class ParameterSide : std::uint8_t {
    /// The stretch that ends at the parameter (the one on the left).
    before,
    /// The stretch that starts at the parameter (the one on the right).
    after,
};

/// The point C(u) and the first derivative C'(u) at a parameter: an interval
/// around each exact coordinate. One-sided at a break (ParameterSide).
struct CurveJet {
    IntervalPoint point;
    IntervalPoint derivative;
};

/// The curve to approximate.
struct ApproximatedCurve {
    /// The interval of parameters [first, last]: finite, first < last, both
    /// within robust::kMaxCoordinate (they become the end knots).
    double first = 0.0;
    double last = 1.0;
    /// The parameters strictly between first and last where the curve may not
    /// be smooth, in increasing order: each becomes a triple knot. The jets
    /// are asked there with both sides, and an envelope never contains a
    /// break inside it (only at its ends).
    std::vector<double> breaks;
    /// The jet at a parameter u in [first, last], from the given side. The
    /// side is before only for u > first and after only for u < last. A jet
    /// may say nothing (an interval of nothing): the spans that need it are
    /// then refused.
    std::function<CurveJet(double, ParameterSide)> jet;
    /// The envelope of [v, w], first <= v < w <= last, with no break strictly
    /// inside: a rectangle that contains every point C(u) for u in [v, w].
    /// Tighter rectangles give fewer evaluations, not a different guarantee; a
    /// rectangle that says nothing (exact::unknownInterval()) is allowed and
    /// only makes the certification fail.
    std::function<IntervalPoint(double, double)> envelope;
    /// Optional (may be empty): a rectangle that contains every first
    /// derivative C'(u) for u in [v, w], with the same v and w as envelope, the
    /// one-sided derivatives at v and w from inside [v, w] included. It only
    /// makes the certification cheaper (the top of this file, "The work"): the
    /// guarantee is the same without it, and so is the spline unless a cover
    /// reaches kMaxCoverPieces.
    std::function<IntervalPoint(double, double)> derivativeEnvelope;
    /// Whether C(first) = C(last) and the spline is to be closed: then its
    /// last control point is start, bit for bit, and end is not read.
    bool closed = false;
    /// The two ends, already rounded: the first and the last control points.
    /// Finite and within robust::kMaxCoordinate. A rounded end farther than T
    /// from the exact one leaves its span uncertified (tooManyControlPoints).
    Point2 start;
    Point2 end;
};

/// How the approximation ended.
enum class CubicApproximationOutcome : std::uint8_t {
    /// spline holds the approximation.
    done,
    /// The tolerance needs more control points than the cap (or a span shorter
    /// than two consecutive doubles, or one whose control points cannot lie
    /// within robust::kMaxCoordinate); spline is empty.
    tooManyControlPoints,
};

/// The result of approximateWithCubics().
struct CubicApproximation {
    CubicApproximationOutcome outcome = CubicApproximationOutcome::tooManyControlPoints;
    /// With done: degree 3, no weights, clamped knots from first to last (each
    /// end knot four times), inner knots double or triple; the first control
    /// point is start and the last one is end (start when closed), bit for
    /// bit. Within T of the curve in the two directions (see the top of this
    /// file).
    Spline spline;
};

/// The halving steps of the end of a span before it is given up: a span may
/// be as short as 2^-64 of its stretch, below the resolution of the doubles
/// of any stretch within robust::kMaxCoordinate.
inline constexpr int kMaxHalvings = 64;

/// The bisection steps that lengthen an accepted span toward the first
/// refused one: the span is within 2^-8 of that gap of the longest accepted
/// on the estimate.
inline constexpr int kRefinements = 8;

/// The largest number of pieces of the cover of one span in the
/// certification: beyond, the span is refused (and halved). With the point
/// envelope alone a span of arc length l needs up to about 10 l / T pieces on
/// the curves of the tests (the top of this file, "The work"): 2^20 covers
/// spans of arc length up to about 2^16 T, that is S with T = 2^-16 S.
inline constexpr std::size_t kMaxCoverPieces = std::size_t{1} << 20U;

/// The largest number of pieces of the cover of one span whose envelopes say
/// nothing for a coordinate: beyond, the span is refused (and halved) without
/// covering it further, so envelopes that never say anything end quickly.
inline constexpr std::size_t kMaxBlindPieces = 64;

/// The largest cap used: a larger maxControlPoints counts as this one, so the
/// number of spans, and the work, stay bounded. Far above the 4096 of
/// kMaxOffsetControlPoints (free_offset.hpp).
inline constexpr std::size_t kMaxApproximationControlPoints = 65536;

/// The spline of degree 3 within `tolerance` of the curve in the two
/// directions, with at most `maxControlPoints` control points (see the top of
/// this file). Preconditions (asserted): the curve as ApproximatedCurve says,
/// with jet and envelope set; tolerance finite and positive. Never throws but
/// std::bad_alloc, never loops forever.
[[nodiscard]] CubicApproximation approximateWithCubics(const ApproximatedCurve& curve,
                                                       double tolerance,
                                                       std::size_t maxControlPoints);

}  // namespace solid_space::geom2d::detail

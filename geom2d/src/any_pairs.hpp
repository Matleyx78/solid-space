// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The common points of two curves of any kind, pair by pair (ADR 0021,
// Decisione, points 2-5, 7 and 9; any_curve.hpp, intersect()). Internal to
// geom2d: stage 0.4, package PS8. intersect() of any_curve.hpp is
// intersectPair() without the exact forms; PS11 (intersectAlong(), the cuts
// of many cutters on one host) and PS16 (the common points of rule 2 of the
// fillets) use this header without changing it.
//
// What is here.
// - intersectPair(): the result of intersect() for one pair, and, for a pair
//   without a spline, the exact form of every listed point and of every end
//   of a shared stretch, in the same order as the result. With these forms
//   PS11 merges the cuts of different cutters that are the same exact point
//   with an exact comparison, as intersectAlong() of intersection.hpp does.
//   With a spline there are no exact forms: the decisions have a band
//   (spline.hpp, any_curve.hpp), and intersectPair() gives the delta of the
//   pair that PS11 needs for its band of 2 delta (#345).
// - anyMagnitude(): the magnitude of a valid curve, as its header defines it.
// - The shared part of the two sources of this package (any_pairs.cpp and
//   spline_pairs.cpp), below "Between the sources of PS8": not for the other
//   packages.
//
// The exact forms. A common point of two curves without a spline is one of:
// - an ExactPoint (carriers.hpp): the points of two curves of curves.hpp
//   (the carriers of carriers.hpp, meet()), of an ellipse and a straight curve
//   (ellipse_meaning.hpp, meetEllipseLine()), the ends of a stretch shared by
//   two curves on one carrier, and the point center - major of an ellipse,
//   which its rational form misses (ellipse_conic.hpp);
// - an EllipseRoot: a root s of the equation of the trace of the other conic
//   on the rational form P(s) of one of the two inputs, an ellipse
//   (ellipse_conic.hpp: an ellipse with a circle, an arc, a curved piece or
//   another ellipse). The point is P(s), with the rational form of
//   rationalForm() of the support of that ellipse.
// Every ExactPoint here lies exactly on the carriers of both inputs, and
// nearestPoint() (positions.hpp) of it, or the point of the result, is the
// listed point: for the ends of a shared stretch and for the points of a
// stretch reduced to a point, the exact form is the end of either input whose
// correctly rounded point (nearestPoint()) has the bits of the listed point;
// two different ends with the same bits differ by less than half an ulp of
// each coordinate, and the first one, in the order start of the first input,
// end of the first, start of the second, end of the second, is taken.
//
// Determinism (ADR 0008, point 5; ADR 0021, point 9): all the computation is
// in the sources, with the exact numbers, the intervals of exact/interval.hpp,
// the four operations on doubles, std::sqrt and std::fabs, and robust::atan2
// for the parameter of a point of an ellipse; no other trigonometry. The
// functions allocate, so they are not noexcept; std::bad_alloc is the only
// exception that may leave them (ADR 0003, point 5).

#include "carriers.hpp"
#include "exact/interval.hpp"
#include "exact/polynomial.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/diagnosis.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {

// ---------------------------------------------------------------------------
// For PS11 and PS16

/// A common point given as a root of the rational form of an ellipse input.
struct EllipseRoot {
    /// The input whose rational form it is: 0 for the first, 1 for the second.
    std::size_t input = 0;
    /// The root s: the point is P(s) (ellipse_conic.hpp, RationalEllipse).
    exact::RealRoot parameter;
};

/// The exact form of a common point of two curves without a spline.
using ExactCommonPoint = std::variant<ExactPoint, EllipseRoot>;

/// The common points of one pair of curves.
struct PairIntersection {
    /// What intersect() of any_curve.hpp returns for the pair, bit for bit.
    AnyIntersections intersections;
    /// True when neither input is a spline: the decisions are exact and the
    /// two lists below hold the exact forms.
    bool exact = false;
    /// One exact form for each element of intersections.points, in the same
    /// order (empty with a spline).
    std::vector<ExactCommonPoint> exactPoints;
    /// The exact ends (from, to) of each element of intersections.overlaps,
    /// in the same order (empty with a spline). For a whole stretch both are
    /// the start of the first input.
    std::vector<std::array<ExactPoint, 2>> exactOverlapEnds;
    /// With a spline, delta = kRelativeSplineBand * M, with M the largest
    /// magnitude of the two inputs (the delta of the band without the
    /// coordinates of the points, which only make it larger). Zero without a
    /// spline.
    double band = 0.0;
};

/// The common points of two curves, as intersect() of any_curve.hpp, with
/// the exact forms when neither is a spline. Same diagnoses.
[[nodiscard]] Result<PairIntersection> intersectPair(const AnyCurve& first,
                                                     Extension firstExtension,
                                                     const AnyCurve& second,
                                                     Extension secondExtension);

/// The magnitude of a curve as its header defines it (curves.hpp,
/// ellipse.hpp, spline.hpp). Precondition: the data pass the checks of
/// invalidValue and outOfDomain of that header.
[[nodiscard]] double anyMagnitude(const AnyCurve& curve);

/// The first diagnosis about a curve, as its header checks it (degenerate
/// curves included), about the given input. Nothing when it is valid.
[[nodiscard]] std::optional<Diagnosis> checkAnyCurve(const AnyCurve& curve, std::size_t input);

// ---------------------------------------------------------------------------
// Between the sources of PS8
//
// curve_pair.hpp (PS4) and spline_meaning.hpp (PS2) both declare a type
// IntervalPoint in this namespace, so no source can include both. The pairs
// (any_pairs.cpp, spline_pairs.cpp) include spline_meaning.hpp, and reach the
// solver of two curves through solvePaths(), defined in any_curve.cpp with
// curve_pair.hpp, on the neutral types below: the same data as PairCurve,
// CurveEnclosure, ParameterBox and PairOutcome of curve_pair.hpp.

/// The boxes of the points and of the first derivatives of a stretch of a
/// curve (CurveEnclosure).
struct PathEnclosure {
    exact::Interval x;
    exact::Interval y;
    exact::Interval dx;
    exact::Interval dy;
};

/// A parametric curve for the solver of two curves (PairCurve).
struct PathCurve {
    double start = 0.0;
    double end = 0.0;
    std::vector<double> breaks;
    double lowerLimit = 0.0;
    double upperLimit = 0.0;
    std::function<PathEnclosure(double, double)> enclose;
    std::function<PathEnclosure(double)> evaluate;
};

/// A rectangle of parameters (ParameterBox).
struct PathBox {
    double firstLower = 0.0;
    double firstUpper = 0.0;
    double secondLower = 0.0;
    double secondUpper = 0.0;
};

/// The kinds of PairOutcomeKind.
enum class PathOutcomeKind : std::uint8_t {
    crossing,
    nearZone,
    nearStretch,
    unresolved,
};

/// One outcome of the solver (PairOutcome): the box, and for a near stretch
/// all its zones.
struct PathOutcome {
    PathOutcomeKind kind = PathOutcomeKind::crossing;
    PathBox box;
    std::vector<PathBox> zones;
    std::size_t group = 0;
};

/// solveCurvePair() of curve_pair.hpp on the neutral types, with the given
/// threshold and minimum stretch (CurvePairOptions, sameCurve false).
[[nodiscard]] std::vector<PathOutcome> solvePaths(const PathCurve& first, const PathCurve& second,
                                                  double threshold, double minimumStretch);

/// The direction (cos t, sin t) of the point F(cos t, sin t) of the carrying
/// ellipse nearest to p (Newton steps on the unit circle from the direction of
/// F^-1 (p - center), each a rotation normalized with a square root). For a
/// point within a distance e of the ellipse, the point at the direction lies
/// within about 2 e of it, whatever the ratio. Precondition: a valid ellipse.
[[nodiscard]] Point2 ellipseFootDirection(const Ellipse& ellipse, Point2 p);

/// The parameter in [0, kFullTurn) of a direction of the unit circle, from
/// robust::atan2.
[[nodiscard]] double turnParameter(Point2 direction);

/// A parameter of an ellipse reduced into [0, kFullTurn) (std::fmod by
/// kFullTurn): the parameter of an end of an ellipse in AnyPosition.
[[nodiscard]] double reducedParameter(double parameter);

/// The pairs with at least one spline (spline_pairs.cpp). Preconditions: both
/// curves pass checkAnyCurve(), and at least one is a Spline.
[[nodiscard]] AnyIntersections intersectWithSpline(const AnyCurve& first, Extension firstExtension,
                                                   const AnyCurve& second,
                                                   Extension secondExtension);

}  // namespace solid_space::geom2d::detail

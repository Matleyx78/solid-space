// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The rule of detectBoundary among curves of any kind (any_region.hpp and
// boundary.hpp, steps 1-4; ADR 0026, Decisione, points 4 and 5): what the user
// meant, applied to the data before the arrangement. Internal to geom2d:
// nothing here is part of the public contract. Stage 0.5, package PS8; PS7 (the
// arrangement) may read its result and PS10 (detectBoundary) uses it, neither
// changing it. It is the rule of boundary_rule.hpp, with ellipses and splines.
//
// What is here:
// - step 1: the curves checked, the curves left out, the arcs converted
//   (boundary_rule.hpp, convertedArc()), the free ends. An elliptical arc and
//   an open spline run between their rounded ends (endpoints()); when those
//   are the same doubles the curve is dropped if it lies within delta of them,
//   and is closed otherwise;
// - step 2: the links, also between the two ends of the same elliptical arc or
//   of the same open spline;
// - step 3: the extensions: the rest of the ellipse, the ray of the spline
//   (which may also meet the spline itself);
// - step 4: whether the picked point is within the tolerance of a curve, of an
//   extension or of a link;
// - the priorities of step 5.
//
// Two thresholds, never one for the other.
// - epsilon (robust/tolerance.hpp, ADR 0009) says what the user meant: which
//   ends are linked, how far an extension reaches, whether the picked point is
//   on a curve. Its M is the one of boundary.hpp: the magnitudes of the input
//   curves involved (for a converted Arc, of the Arc), and the picked point.
// - delta = kRelativeSplineBand * N (any_region.hpp, "Bands"), with N the
//   magnitudes of the curves of that one judgement and the coordinates of its
//   points: no distant curve enlarges it (#506). It is read only where an
//   ellipse or a spline takes part in the judgement.
//
// Exact and band. Between curves of curves.hpp everything is decided by
// applyRule() (boundary_rule.hpp) on those curves alone: the same doubles, the
// same free ends, links, extensions and skipped curves as without the
// ellipses and the splines, but where one of these takes part. A link only
// compares doubles, so it is exact for every kind of curve. In the band:
// - an end is on a curve when its computed distance is at most delta / 2. The
//   errors of nearest() are below that (2^-45 N, ellipse_nearest.cpp and
//   spline_nearest.cpp), so an end exactly on the curve always is, and one
//   farther than delta never is. When the nearest point is an end of that
//   curve, and the two ends are not the same doubles, they are distinct points:
//   the end stays free, and step 2 links them, however close they are;
// - a spline meets itself where spline_self.hpp says so; its two ends, when
//   distinct, are left to step 2 in the same way;
// - a point of an extension within delta of its end is the end itself: the end
//   is then on the curve found there, and no longer free;
// - two points of an extension within delta of each other are one point P, and
//   the magnitudes of all the curves that pass there count for its epsilon.
//
// For PS7. What is decided here in the band is listed in
// AnyBoundaryRule::contacts, so that the arrangement gives one vertex to the
// end and to the curve instead of judging them again.
//
// Determinism (ADR 0008, point 5; ADR 0026, point 10): all the computation is
// in any_boundary_rule.cpp; every order is exact, by index, or by doubles
// computed in a fixed order, and no container is ordered by an address. The
// functions allocate, so they are not noexcept.
//
// This header includes spline_meaning.hpp: a source that includes it cannot
// include curve_pair.hpp (any_pairs.hpp, "Between the sources of PS8").

#include "arrangement.hpp"
#include "boundary_rule.hpp"
#include "carriers.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/region.hpp"
#include "solid_space/robust/tolerance.hpp"
#include "spline_meaning.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A curve of step 1.
struct AnyRuleCurve {
    /// The index of the input curve in the span given to detectBoundary: its
    /// priority in step 5.
    std::size_t input = 0;
    /// The curve: a Segment, a Circle, a PolylineSegment (given, or made from
    /// an Arc), an Ellipse or a Spline, the last two with the doubles of the
    /// input. Its parameters run from its start to its end; see
    /// extendedEllipse() and RuleExtension for step 3.
    AnyCurve curve;
    /// For a curve of curves.hpp: the same curve as boundary_rule.hpp gives it,
    /// with the input above.
    std::optional<RuleCurve> plain;
    /// For a spline: its prepared form (null otherwise).
    std::shared_ptr<const SplineMeaning> spline;
    /// The magnitude M of the input curve (for a converted Arc, of the Arc).
    double magnitude = 0.0;
    /// True for a curve with no ends: a whole circle, a whole ellipse, a closed
    /// spline, and an elliptical arc or an open spline whose rounded ends are
    /// the same doubles. This last one is not its whole carrier: it runs over
    /// its own parameters, and its start and end are one vertex.
    bool closed = false;
    /// The doubles of the ends (endpoints()); of a closed curve, its start.
    Point2 start;
    Point2 end;
    /// A box that contains the curve, up to roundings far below delta; the one of
    /// the whole circle of a circular curve, and of the whole ellipse of an
    /// elliptical arc that step 3 extends. The extensions of the straight curves
    /// and of the splines are not in it.
    Box box;

    /// True for an ellipse or a spline.
    [[nodiscard]] bool isNew() const noexcept { return !plain.has_value(); }
};

/// Where step 3 moved an end.
struct MovedEnd {
    /// P, rounded; within delta of the exact one where an ellipse or a spline
    /// takes part.
    Point2 point;
    /// The position of P on the curve of the end, beyond that end
    /// (any_curve.hpp, AnyPosition).
    AnyPosition position;
    /// For a Segment or a PolylineSegment: P as a point exactly on its carrier,
    /// for the exact decisions of step 5 between it and the other curves of
    /// curves.hpp. The exact P when one of those is met there.
    std::optional<ExactPoint> exact;
};

/// The extension of a spline, which is a curve of its own: in the returned
/// loops it is a Segment with the spline as its origin (#510).
struct RuleExtension {
    /// The end it starts from, and that end's curve in AnyBoundaryRule::curves.
    std::size_t end = 0;
    std::size_t curve = 0;
    /// The input index of the spline: the priority of the extension in step 5.
    std::size_t input = 0;
    /// From the end of the spline to P. From the start of a spline it runs
    /// against the direction of the spline, from its end along it.
    Point2 from;
    Point2 to;
};

/// An end (where step 3 moved it, if it did) that lies on a curve, decided in
/// the band: one of the two is an ellipse or a spline. For a spline and itself,
/// `curve` is the curve of the end.
struct EndContact {
    std::size_t end = 0;
    std::size_t curve = 0;
};

/// The data after steps 1-3.
struct AnyBoundaryRule {
    /// The number of curves given: the priority of the link l is
    /// inputCount + l, after every curve.
    std::size_t inputCount = 0;
    /// By input index; the pieces of an Arc in its direction.
    std::vector<AnyRuleCurve> curves;
    /// By index, each with the input i + 1.
    std::vector<SkippedInput> skipped;
    /// The links, by (lowCurve, highCurve) and then by their ends. The indices
    /// are those of boundary_rule.hpp, on the ends below.
    std::vector<RuleLink> links;
    // The ends are numbered 2k for the start of curve k and 2k + 1 for its
    // end; the entries of a closed curve are never set.
    /// Free after step 1, but for an end that step 3 found on a curve.
    std::vector<bool> freeEnd;
    /// A link of step 2 ends there.
    std::vector<bool> linked;
    /// Where step 3 moved the end, on the extension of its curve.
    std::vector<std::optional<MovedEnd>> moved;
    /// The extensions of the splines, by end: the moved ends of splines again.
    std::vector<RuleExtension> extensions;
    /// By end, then by curve.
    std::vector<EndContact> contacts;
    /// The largest magnitude of the curves kept.
    double largestMagnitude = 0.0;

    /// True when an end is still free after steps 2 and 3 (openEnds).
    [[nodiscard]] bool leftFree(std::size_t end) const {
        return freeEnd[end] && !linked[end] && !moved[end].has_value();
    }

    /// The doubles of an end, before step 3.
    [[nodiscard]] Point2 endPoint(std::size_t end) const {
        const AnyRuleCurve& curve = curves[end / 2];
        return end % 2 == 0 ? curve.start : curve.end;
    }
};

/// Steps 1, 2 and 3 of detectBoundary.
[[nodiscard]] AnyBoundaryRule applyAnyRule(std::span<const AnyCurve> curves,
                                           const robust::TolerancePolicy& policy);

/// An elliptical arc after step 3: the same ellipse, with the parameter of
/// MovedEnd at each end that was moved and that of the data at the others; a
/// whole ellipse when both ends reach the same point. Precondition: the curve k
/// is an Ellipse.
[[nodiscard]] Ellipse extendedEllipse(const AnyBoundaryRule& rule, std::size_t k);

/// The part of the rule that the exact arrangement understands: the curves of
/// curves.hpp, in the order of rule.curves and with their moved ends, and all
/// the links, which are Segments between doubles whatever their curves. So
/// arrangementCurves(plainPart(rule), rule.inputCount) gives them as
/// arrangement.hpp takes them, with the priorities of step 5. The ends are
/// numbered on the curves of this part, but those of the links stay the ones of
/// `rule`; skipped is empty.
[[nodiscard]] BoundaryRule plainPart(const AnyBoundaryRule& rule);

/// Step 4: the lowest input index of the curves (as extended in step 3) and
/// links within the tolerance of the picked point (for a link, the lower index
/// of its curves), or nothing. Exact for the curves of curves.hpp, the links
/// and the extensions of the splines; the distance from an ellipse or a spline
/// is that of nearest(), so the answer is in the band where it is within delta
/// of epsilon. Precondition: the point is finite and within the domain.
[[nodiscard]] std::optional<std::size_t> nearestAnyCurve(const AnyBoundaryRule& rule, Point2 picked,
                                                         const robust::TolerancePolicy& policy);

}  // namespace solid_space::geom2d::detail

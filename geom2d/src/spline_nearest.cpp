// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// nearest() of spline.hpp (stage 0.4, package PS7; ADR 0019, points 4 and 9).
//
// The candidates, as spline.hpp lists them, in this fixed order:
// - the start and the end of an open spline, as endpoints() gives them;
// - the seam of a closed spline when it is a corner (the curve arrives in a
//   direction other than the one in which it leaves, decided exactly with the
//   velocities of SplineEnd), with the position atStart and u_p (#354);
// - the corners of corners() (spline_meaning.hpp), at their control point;
// - the feet of the perpendiculars inside the spans (searchSpan() of
//   spline_feet.hpp, with the threshold of nearest()): the middle of each
//   narrowed simple root and of each group, the two ends of an unresolved
//   interval (the parameters that the doubles can hold, #337); a span where
//   every point is a foot (an arc of a circle centred at p) gives its start.
//   The spans are searched in increasing order of a lower bound of their
//   distance from p (the box of their Bezier coefficients, which holds the
//   span since the weights are positive), ties in the order of the spans; a
//   span whose bound exceeds the best distance found so far by more than
//   kSkipMargin * N holds no point nearer than the exact distance of the best
//   candidate (below), and is skipped: it changes nothing but the time.
// A point where the curve is stationary inside a span is a root of the
// condition too (spline_feet.hpp): a candidate, as a corner. A candidate at
// u_p or u_n is that end, with the bits of endpoints() (atStart, or atEnd on an
// open spline; on a closed one u_n is the seam, atStart with u_p).
//
// The error (ADR 0013, points 2 and 4). N is the largest of M, |p.x| and
// |p.y|, e = kRelativeNearestError * N = 2^-44 N. Every candidate stands for an
// exact point q_c: the exact point at its parameter, or the corner, or the
// end. Its returned point is within kRelativePointError * M = 2^-48 M of q_c
// (roundedPointAt(), or the bits of the control point or of the end), and the
// curve lies in the convex hull of its control points, so every coordinate of
// it is at most M. The distance is sqrt(dx^2 + dy^2) with dx = p.x - point.x:
// the two subtractions add half an ulp of a number at most 2 N each, the
// squares, the sum and the square root a relative error below 3 ulp of a
// distance at most 3 N; so |distance - |p - q_c|| <= 2^-48 M + 2^-49 N
// <= 2^-47 N.
// The candidate with the smallest computed distance is chosen (the first in
// the order above on equal doubles), so for every other candidate c its exact
// distance is at most |p - q_c| + 2 * 2^-47 N. The exact nearest point q* of the
// curve, at distance d*, is an end, a corner, or a point inside a span where
// (C - p) . C' = 0 (a foot, or a point where C' = 0); roots() puts every root
// of the condition in an outcome. So some candidate c has
// - q_c = q* (an end, a corner), or
// - |q_c - q*| <= 2^-47 N (a simple root, narrowed so: spline_feet.hpp), or
// - |p - q_c| <= d* + e / 4 (a group: the distance changes by less than e / 4
//   along it, spline_feet.hpp), or
// - |p - q_c| = d* (a span where every point is a foot), or
// - an end of the unresolved interval that holds the root, a parameter that
//   the doubles cannot hold (#337, SplinePosition).
// In each case |p - q_c| <= d* + e / 4, and the chosen candidate is within
// d* + e / 4 + 2^-46 N < d* + e: the first condition of spline.hpp. q_c is a
// candidate of spline.hpp (an end, a corner, a foot, a foot within the band
// of perpendicularFeet() for a group: any_tangency.hpp), and the returned
// point, the distance and pointAt() of the parameter are within 2^-47 N of it
// (the point is roundedPointAt() of the parameter, or the bits of the control
// point at a corner, within 2^-48 M of the same exact point). Which candidate
// among those that satisfy the first condition is the band of ADR 0013,
// point 4; beyond it the choice is determined. The same data take the same
// steps in the same order: the result is deterministic (ADR 0008, point 5).

#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/predicates.hpp"
#include "spline_feet.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::SplineMeaning;
using robust::Sign;

// A span is skipped when the lower bound of its distance exceeds the best
// computed distance by more than this, relative to N: above the error of the
// computed distance (2^-47 N, below) and of the bound itself (a few roundings
// of numbers at most 2 N, below 2^-49 N).
constexpr double kSkipMargin = 0x1p-45;

// A lower bound of the distance from p to the curve over a span: the distance
// to the box of its projected Bezier coefficients (the convex hull property,
// with positive weights); zero when an interval says nothing.
double lowerDistance(const detail::BezierSpan& span, Point2 p) {
    double lowX = std::numeric_limits<double>::infinity();
    double highX = -lowX;
    double lowY = lowX;
    double highY = -lowX;
    for (const auto& coefficient : span.points) {
        const auto x = exact::quotient(coefficient.x, coefficient.w);
        const auto y = exact::quotient(coefficient.y, coefficient.w);
        if (!exact::isKnown(x) || !exact::isKnown(y)) {
            return 0.0;
        }
        lowX = std::min(lowX, x.centre - x.radius);
        highX = std::max(highX, x.centre + x.radius);
        lowY = std::min(lowY, y.centre - y.radius);
        highY = std::max(highY, y.centre + y.radius);
    }
    const double gapX = std::max({0.0, lowX - p.x, p.x - highX});
    const double gapY = std::max({0.0, lowY - p.y, p.y - highY});
    return std::sqrt((gapX * gapX) + (gapY * gapY));
}

// True when the closed spline turns at its seam: the curve arrives in a
// direction other than the one in which it leaves (as corners() decides at a
// knot).
bool seamIsCorner(const SplineMeaning& spline) {
    const auto& arriving = spline.end.velocity.rational;
    const auto& leaving = spline.start.velocity.rational;
    const Sign cross = ((arriving.x * leaving.y) - (arriving.y * leaving.x)).sign();
    const Sign dot = ((arriving.x * leaving.x) + (arriving.y * leaving.y)).sign();
    return cross != Sign::zero || dot != Sign::positive;
}

class Chooser {
public:
    Chooser(const SplineMeaning& spline, Point2 p) : m_spline(spline), m_p(p) {}

    void offer(Point2 point, SplinePosition position) {
        const double dx = m_p.x - point.x;
        const double dy = m_p.y - point.y;
        const double distance = std::sqrt((dx * dx) + (dy * dy));
        // On equal doubles the earlier candidate stays.
        if (!m_found || distance < m_best.distance) {
            m_best = SplineNearest{point, distance, position};
            m_found = true;
        }
    }

    // The candidate at a parameter of the curve (see the top of the file).
    void offerParameter(double u) {
        if (u == m_spline.first || (m_spline.closed && u == m_spline.last)) {
            offer(m_spline.start.rounded, SplinePosition{Location::atStart, m_spline.first});
        } else if (u == m_spline.last) {
            offer(m_spline.end.rounded, SplinePosition{Location::atEnd, m_spline.last});
        } else {
            offer(detail::roundedPointAt(m_spline, u), SplinePosition{Location::inside, u});
        }
    }

    // The best computed distance so far (infinite before any candidate).
    [[nodiscard]] double bestDistance() const {
        return m_found ? m_best.distance : std::numeric_limits<double>::infinity();
    }

    [[nodiscard]] SplineNearest best() const {
        assert(m_found);
        return m_best;
    }

private:
    const SplineMeaning& m_spline;
    Point2 m_p;
    SplineNearest m_best;
    bool m_found = false;
};

}  // namespace

Result<SplineNearest> nearest(const Spline& spline, Point2 p) {
    const auto checked = detail::checkedSpline(spline, 0);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    if (auto diagnosis = detail::checkGivenPoint(p, 1)) {
        return *diagnosis;
    }
    const SplineMeaning& meaning = checked.value();
    const double magnitude = detail::magnitudeWith(meaning, p);
    Chooser chooser(meaning, p);
    if (!meaning.closed) {
        chooser.offerParameter(meaning.first);
        chooser.offerParameter(meaning.last);
    } else if (seamIsCorner(meaning)) {
        chooser.offerParameter(meaning.first);
    }
    for (const auto& corner : detail::corners(meaning)) {
        chooser.offer(corner.point, SplinePosition{Location::inside, corner.parameter});
    }

    struct Bound {
        double distance = 0.0;
        std::size_t span = 0;
    };

    std::vector<Bound> bounds;
    for (std::size_t i = 0; i < meaning.spans.size(); ++i) {
        if (!meaning.spans[i].constant) {
            bounds.push_back(Bound{lowerDistance(meaning.spans[i], p), i});
        }
    }
    std::ranges::stable_sort(bounds, std::ranges::less{}, &Bound::distance);
    const double margin = kSkipMargin * magnitude;
    for (const auto& bound : bounds) {
        if (bound.distance > chooser.bestDistance() + margin) {
            break;  // This span and the ones after it are farther.
        }
        const std::size_t i = bound.span;
        const auto feet = detail::searchSpan(meaning, i, p, detail::FootKind::perpendicular,
                                             detail::FootSearch::nearest, magnitude);
        if (feet.stretch) {
            chooser.offerParameter(meaning.spans[i].start);
            continue;
        }
        for (const auto& outcome : feet.outcomes) {
            const auto& root = outcome.root;
            if (root.kind == detail::BernsteinRootKind::unresolved) {
                chooser.offerParameter(root.lower);
                chooser.offerParameter(root.upper);
            } else {
                chooser.offerParameter(detail::middleParameter(root.lower, root.upper));
            }
        }
    }
    return chooser.best();
}

}  // namespace solid_space::geom2d

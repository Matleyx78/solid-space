// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The stretches of a spline as exact arcs (spline_arcs.hpp).
//
// The control points. The control point j of the stretch [a, b] of a span is
// the blossom of the span at a (p - j times) and b (j times), by the algorithm
// of de Boor without divisions (spline_meaning.cpp, "Exact blossom"): each
// level is kept multiplied by the product of its knot gaps, which do not depend
// on j, so the control points share one positive factor and stay exact. Their
// quotients by the largest weight depend neither on that factor nor on the
// knots, and an arc run back gives the same ones in the reverse order. Of the
// two orders the lesser one is kept, by the exact control points: a common
// positive factor does not change which one it is. A Dyadic zero remembers a
// sign, which depends on how it was computed (a -0.0 given, a negative number
// times a zero gap): it is dropped, or the same arc could have either zero among
// its coefficients.
//
// The box. An arc lies in the convex hull of its control points, since the
// weights are positive; their quotients are rounded correctly, then outwards,
// but not beyond the domain (ADR 0013, point 1). The control points of a
// stretch are convex combinations of those of the spline, which lie in the
// domain: brought back to it, the box still contains them.
//
// The speed. With A = (w x, w y) and W = w as polynomials of s,
// C' = (A' - C W') / W. The coefficients of A' and W' are p times the
// differences D and d of consecutive ones, and C lies in the box, with centre q
// and half sides r: along each axis |C'| <= p max(|D - q d| + r |d|) / min(w).

#include "spline_arcs.hpp"

#include "exact/interval.hpp"
#include "solid_space/robust/point.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// For each level of de Boor's algorithm on a span, the product of the other
// knot gaps of the level beside each gap; nothing where all the gaps of the
// level are equal, and only leave a common factor.
std::vector<std::vector<Dyadic>> otherGaps(std::span<const double> knots, std::size_t base,
                                           std::size_t p) {
    std::vector<std::vector<Dyadic>> others(p + 1);
    for (std::size_t r = 1; r <= p; ++r) {
        std::vector<Dyadic> gaps;
        for (std::size_t index = r; index <= p; ++index) {
            gaps.push_back(Dyadic(knots[base + index + p + 1 - r]) - Dyadic(knots[base + index]));
        }
        if (std::ranges::all_of(gaps, [&gaps](const Dyadic& gap) {
                return compare(gap, gaps.front()) == Sign::zero;
            })) {
            continue;
        }
        others[r].assign(p + 1, Dyadic(1.0));
        for (std::size_t index = r; index <= p; ++index) {
            for (std::size_t k = r; k <= p; ++k) {
                if (k != index) {
                    others[r][index] *= gaps[k - r];
                }
            }
        }
    }
    return others;
}

// The control points of the stretch [from, to] of a span.
std::vector<ExactControl> controlsOf(const SplineMeaning& spline, const BezierSpan& span,
                                     double from, double to) {
    const auto p = static_cast<std::size_t>(spline.spline.degree);
    const auto& knots = spline.spline.knots;
    const auto base = span.knot - p;
    std::vector<ExactControl> given;
    given.reserve(p + 1);
    for (std::size_t i = base; i <= span.knot; ++i) {
        const Dyadic weight(spline.weights[i]);
        const auto& point = spline.spline.controlPoints[i];
        given.push_back({Dyadic(point.x) * weight, Dyadic(point.y) * weight, weight});
    }
    if (knots[base + 1] == from && knots[span.knot + p] == to) {
        return given;  // The knots of a Bezier arc: its control points.
    }
    const auto others = otherGaps(knots, base, p);
    const std::array<Dyadic, 2> ends{Dyadic(from), Dyadic(to)};
    std::vector<ExactControl> controls;
    controls.reserve(p + 1);
    for (std::size_t j = 0; j <= p; ++j) {
        auto level = given;
        for (std::size_t r = 1; r <= p; ++r) {
            const auto& t = ends.at(r <= p - j ? 0 : 1);
            for (std::size_t index = p; index >= r; --index) {
                auto low = t - Dyadic(knots[base + index]);
                auto high = Dyadic(knots[base + index + p + 1 - r]) - t;
                if (!others[r].empty()) {
                    low *= others[r][index];
                    high *= others[r][index];
                }
                const auto& a = level[index - 1];
                auto& b = level[index];
                b = {(high * a.x) + (low * b.x), (high * a.y) + (low * b.y),
                     (high * a.w) + (low * b.w)};
            }
        }
        controls.push_back(std::move(level[p]));
    }
    return controls;
}

// The same number; a zero becomes +0.
void dropSignOfZero(Dyadic& value) {
    if (value.isZero()) {
        value = Dyadic{};
    }
}

// The quotient by a positive number, rounded correctly.
Interval roundedQuotient(const Dyadic& value, const Dyadic& divisor) {
    const double centre = quotientToDouble(value, divisor);
    const bool exactly = compare(Dyadic(centre) * divisor, value) == Sign::zero;
    const double size = std::fabs(centre);
    return {centre, exactly ? 0.0 : std::nextafter(size, kInfinity) - size};
}

// The order of x, then y, then w; exact.
Sign compareControls(const ExactControl& a, const ExactControl& b) {
    if (const auto order = compare(a.x, b.x); order != Sign::zero) {
        return order;
    }
    if (const auto order = compare(a.y, b.y); order != Sign::zero) {
        return order;
    }
    return compare(a.w, b.w);
}

// True when the control points come before in the reverse order. They are
// compared exactly, not by the rounded coefficients: two that round to the same
// doubles may differ in their radii, and would keep both orders.
bool lessReversed(std::span<const ExactControl> controls) {
    for (std::size_t i = 0; i < controls.size() / 2; ++i) {
        const auto order = compareControls(controls[controls.size() - 1 - i], controls[i]);
        if (order != Sign::zero) {
            return order == Sign::negative;
        }
    }
    return false;
}

// "The speed" at the top of this file, with room for the roundings: a few
// operations on numbers below 2 M.
double speedOf(const SplineArc& arc, double magnitude) {
    double lightest = kInfinity;
    for (const auto& c : arc.coefficients) {
        lightest = std::min(lightest, c.w.centre);
    }
    const auto& box = arc.box;
    const Point2 middle{(0.5 * box.minX) + (0.5 * box.maxX), (0.5 * box.minY) + (0.5 * box.maxY)};
    const Point2 half{box.maxX - middle.x, box.maxY - middle.y};
    double wideX = 0.0;
    double wideY = 0.0;
    for (std::size_t i = 1; i < arc.coefficients.size(); ++i) {
        const auto& a = arc.coefficients[i - 1];
        const auto& b = arc.coefficients[i];
        const double w = b.w.centre - a.w.centre;
        wideX = std::max(
            wideX, std::fabs(b.x.centre - a.x.centre - (middle.x * w)) + (half.x * std::fabs(w)));
        wideY = std::max(
            wideY, std::fabs(b.y.centre - a.y.centre - (middle.y * w)) + (half.y * std::fabs(w)));
    }
    const auto degree = static_cast<double>(arc.coefficients.size() - 1);
    return (degree * (wideX + wideY + (0x1p-46 * magnitude)) / lightest) * (1.0 + 0x1p-40);
}

SplineArc arcOf(const SplineMeaning& spline, const BezierSpan& span, double from, double to) {
    SplineArc arc;
    arc.controls = controlsOf(spline, span, from, to);
    for (auto& control : arc.controls) {
        dropSignOfZero(control.x);
        dropSignOfZero(control.y);
    }
    Dyadic largest = arc.controls.front().w;
    for (const auto& control : arc.controls) {
        const auto order = compare(control.w, largest);
        arc.rational = arc.rational || order != Sign::zero;
        if (order == Sign::positive) {
            largest = control.w;
        }
    }
    arc.coefficients.reserve(arc.controls.size());
    for (const auto& control : arc.controls) {
        arc.coefficients.push_back({roundedQuotient(control.x, largest),
                                    roundedQuotient(control.y, largest),
                                    roundedQuotient(control.w, largest)});
    }
    arc.backward = lessReversed(arc.controls);
    if (arc.backward) {
        std::ranges::reverse(arc.controls);
        std::ranges::reverse(arc.coefficients);
    }
    arc.box = boxOfControls(arc.controls);
    arc.speed = speedOf(arc, spline.magnitude);
    return arc;
}

}  // namespace

std::vector<SplineArc> splineArcs(const SplineMeaning& spline, double from, double to) {
    assert(spline.first <= from && from <= to && to <= spline.last);
    std::vector<SplineArc> arcs;
    for (const auto& span : spline.spans) {
        const double start = std::max(span.start, from);
        const double end = std::min(span.end, to);
        if (start < end) {
            arcs.push_back(arcOf(spline, span, start, end));
        }
    }
    return arcs;
}

Box boxOfControls(std::span<const ExactControl> controls) {
    constexpr double kLimit = robust::kMaxCoordinate;
    Box box{kInfinity, kInfinity, -kInfinity, -kInfinity};
    for (const auto& control : controls) {
        const double x = quotientToDouble(control.x, control.w);
        const double y = quotientToDouble(control.y, control.w);
        assert(std::fabs(x) <= kLimit && std::fabs(y) <= kLimit);
        box = boxHull(box, Box{std::max(std::nextafter(x, -kInfinity), -kLimit),
                               std::max(std::nextafter(y, -kInfinity), -kLimit),
                               std::min(std::nextafter(x, kInfinity), kLimit),
                               std::min(std::nextafter(y, kInfinity), kLimit)});
    }
    return box;
}

}  // namespace solid_space::geom2d::detail

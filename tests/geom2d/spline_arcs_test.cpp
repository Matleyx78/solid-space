// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of the exact arcs of a spline (spline_arcs.hpp; stage 0.5, package
// PS13): the control points of a stretch, one arc for each span, and the one
// way in which an arc is written.

#include "spline_arcs.hpp"

#include "solid_space/robust/point.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::Dyadic;
using detail::ExactControl;
using detail::SplineArc;

Spline clamped(std::vector<Point2> points) {
    Spline spline;
    spline.degree = static_cast<int>(points.size()) - 1;
    spline.knots.assign(points.size(), 0.0);
    spline.knots.insert(spline.knots.end(), points.size(), 1.0);
    spline.controlPoints = std::move(points);
    return spline;
}

std::vector<SplineArc> arcsOf(const Spline& spline) {
    const auto meaning = detail::checkedSpline(spline, 0).value();
    return detail::splineArcs(meaning, meaning.first, meaning.last);
}

// The arc of a spline with one span.
SplineArc arcOf(const Spline& spline) {
    auto arcs = arcsOf(spline);
    EXPECT_EQ(arcs.size(), 1U);
    return std::move(arcs.front());
}

// True when the control point is exactly this one, whatever the common factor.
bool at(const ExactControl& control, Point2 place) {
    return compare(control.x, Dyadic(place.x) * control.w) == robust::Sign::zero &&
           compare(control.y, Dyadic(place.y) * control.w) == robust::Sign::zero;
}

// True when the box contains the control point, exactly.
bool contains(const detail::Box& box, const ExactControl& control) {
    using robust::Sign;
    return compare(Dyadic(box.minX) * control.w, control.x) != Sign::positive &&
           compare(Dyadic(box.minY) * control.w, control.y) != Sign::positive &&
           compare(Dyadic(box.maxX) * control.w, control.x) != Sign::negative &&
           compare(Dyadic(box.maxY) * control.w, control.y) != Sign::negative;
}

// The same double, bit for bit: unlike ==, it tells -0.0 from 0.0.
bool sameBits(double a, double b) {
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

// The same coefficients, bit for bit, with their radii, and the same box.
void expectSameCoefficients(const SplineArc& a, const SplineArc& b) {
    ASSERT_EQ(a.coefficients.size(), b.coefficients.size());
    for (std::size_t i = 0; i < a.coefficients.size(); ++i) {
        const auto& p = a.coefficients[i];
        const auto& q = b.coefficients[i];
        EXPECT_PRED2(sameBits, p.x.centre, q.x.centre) << i;
        EXPECT_PRED2(sameBits, p.x.radius, q.x.radius) << i;
        EXPECT_PRED2(sameBits, p.y.centre, q.y.centre) << i;
        EXPECT_PRED2(sameBits, p.y.radius, q.y.radius) << i;
        EXPECT_PRED2(sameBits, p.w.centre, q.w.centre) << i;
        EXPECT_PRED2(sameBits, p.w.radius, q.w.radius) << i;
    }
    EXPECT_PRED2(sameBits, a.box.minX, b.box.minX);
    EXPECT_PRED2(sameBits, a.box.minY, b.box.minY);
    EXPECT_PRED2(sameBits, a.box.maxX, b.box.maxX);
    EXPECT_PRED2(sameBits, a.box.maxY, b.box.maxY);
}

// The same speed too, which needs two splines of the same magnitude.
void expectSameArc(const SplineArc& a, const SplineArc& b) {
    expectSameCoefficients(a, b);
    EXPECT_PRED2(sameBits, a.speed, b.speed);
}

TEST(SplineArcs, StretchOfASpan) {
    // The parabola (8 t, 16 t (1 - t)) from t = 1/4 to 3/4: from (2, 3) to
    // (6, 3), with the tangents meeting at (4, 5).
    const auto meaning = detail::checkedSpline(clamped({{0, 0}, {4, 8}, {8, 0}}), 0).value();
    const auto arcs = detail::splineArcs(meaning, 0.25, 0.75);
    ASSERT_EQ(arcs.size(), 1U);
    const auto& arc = arcs.front();
    ASSERT_EQ(arc.controls.size(), 3U);
    EXPECT_FALSE(arc.backward);
    EXPECT_FALSE(arc.rational);
    EXPECT_TRUE(at(arc.controls[0], {2, 3}));
    EXPECT_TRUE(at(arc.controls[1], {4, 5}));
    EXPECT_TRUE(at(arc.controls[2], {6, 3}));
    EXPECT_LT(arc.box.minY, 3.0);
    EXPECT_GT(arc.box.maxY, 5.0);
    EXPECT_LT(arc.box.maxY, 5.0 + 1e-14);
    // dC/ds = (4, 4 (1 - 2 s)), no longer than sqrt(32).
    EXPECT_GE(arc.speed, std::sqrt(32.0));
    EXPECT_TRUE(detail::splineArcs(meaning, 0.25, 0.25).empty());
}

TEST(SplineArcs, StretchOfARationalSpan) {
    // The homogeneous control points (0, 0, 1), (12, 24, 3), (8, 0, 1): the
    // first half has (0, 0, 1), (6, 12, 2), (8, 12, 2), here over 2.
    auto spline = clamped({{0, 0}, {4, 8}, {8, 0}});
    spline.weights = {1, 3, 1};
    const auto meaning = detail::checkedSpline(spline, 0).value();
    const auto arcs = detail::splineArcs(meaning, 0.0, 0.5);
    ASSERT_EQ(arcs.size(), 1U);
    const auto& arc = arcs.front();
    EXPECT_TRUE(arc.rational);
    EXPECT_FALSE(arc.backward);
    const std::vector<Point2> places{{0, 0}, {3, 6}, {4, 6}};
    const std::vector<double> weights{0.5, 1, 1};
    ASSERT_EQ(arc.coefficients.size(), places.size());
    for (std::size_t i = 0; i < places.size(); ++i) {
        const auto& c = arc.coefficients[i];
        EXPECT_EQ(c.x.centre, places[i].x) << i;
        EXPECT_EQ(c.y.centre, places[i].y) << i;
        EXPECT_EQ(c.w.centre, weights[i]) << i;
        EXPECT_EQ(c.x.radius + c.y.radius + c.w.radius, 0.0) << i;
    }
    // dC/ds at the start is 2 (w1 / w0) (P1 - P0) = 4 (3, 6).
    EXPECT_GE(arc.speed, 4 * std::sqrt(45.0));
}

TEST(SplineArcs, OneArcForEachSpan) {
    // Degree 2 on the knots 0 ... 6: the spans [2, 3], [3, 4], from the middle
    // of a leg of the control polygon to the next one.
    Spline spline;
    spline.degree = 2;
    spline.knots = {0, 1, 2, 3, 4, 5, 6};
    spline.controlPoints = {{0, 0}, {4, 8}, {8, 0}, {12, 8}};
    const auto arcs = arcsOf(spline);
    ASSERT_EQ(arcs.size(), 2U);
    EXPECT_TRUE(at(arcs[0].controls[0], {2, 4}));
    EXPECT_TRUE(at(arcs[0].controls[1], {4, 8}));
    EXPECT_TRUE(at(arcs[0].controls[2], {6, 4}));
    EXPECT_TRUE(at(arcs[1].controls[0], {6, 4}));
    EXPECT_TRUE(at(arcs[1].controls[1], {8, 0}));
    EXPECT_TRUE(at(arcs[1].controls[2], {10, 4}));
}

TEST(SplineArcs, WrittenInOneWay) {
    const auto spline = clamped({{0.1, 0}, {4, 8.3}, {8, 0.7}});
    const auto arc = arcOf(spline);
    // Run back, and with other knots, close to each other too.
    auto back = spline;
    std::ranges::reverse(back.controlPoints);
    auto shifted = spline;
    shifted.knots = {3, 3, 3, 7, 7, 7};
    auto close = spline;
    close.knots = {1, 1, 1, 1 + 0x1p-52, 1 + 0x1p-52, 1 + 0x1p-52};
    for (const auto& other : {arcOf(back), arcOf(shifted), arcOf(close)}) {
        expectSameArc(other, arc);
    }
    EXPECT_NE(arcOf(back).backward, arc.backward);
    EXPECT_EQ(arcOf(shifted).backward, arc.backward);
}

TEST(SplineArcs, RationalWrittenInOneWay) {
    auto spline = clamped({{0.1, 0}, {4, 8.3}, {8, 0.7}});
    spline.weights = {1, 3, 0.7};
    const auto arc = arcOf(spline);
    EXPECT_TRUE(arc.rational);
    auto back = spline;
    std::ranges::reverse(back.controlPoints);
    std::ranges::reverse(back.weights);
    auto scaled = spline;
    for (auto& weight : scaled.weights) {
        weight *= 4;
    }
    expectSameArc(arcOf(back), arc);
    expectSameArc(arcOf(scaled), arc);
    EXPECT_NE(arcOf(back).backward, arc.backward);

    // A common factor that is not a power of two.
    auto light = spline;
    light.weights = {1, 3, 0.75};
    auto heavy = spline;
    heavy.weights = {3, 9, 2.25};
    expectSameArc(arcOf(heavy), arcOf(light));
}

// The arc of control points (0, 0), (1, 4), (2, 0), with its zeros given with
// either sign or computed from other knots.
TEST(SplineArcs, WrittenInOneWayWithZeros) {
    const auto arc = arcOf(clamped({{0.0, 0.0}, {1, 4}, {2, 0.0}}));
    for (const auto& c : arc.coefficients) {
        EXPECT_FALSE(std::signbit(c.x.centre));
        EXPECT_FALSE(std::signbit(c.y.centre));
    }
    Spline inner;
    inner.degree = 2;
    inner.knots = {-3, -1, 0, 1, 3, 7};
    inner.controlPoints = {{-1, -4}, {1, 4}, {4, -8}};
    const std::vector<Spline> others{clamped({{-0.0, 0.0}, {1, 4}, {2, 0.0}}),
                                     clamped({{-0.0, -0.0}, {1, 4}, {2, -0.0}}),
                                     clamped({{2, -0.0}, {1, 4}, {-0.0, 0.0}}), inner};
    for (const auto& other : others) {
        expectSameCoefficients(arcOf(other), arc);
    }
}

// The box is rounded outwards, but not beyond the domain, on each side.
TEST(SplineArcs, BoxAtTheEndOfTheDomain) {
    const double m = robust::kMaxCoordinate;
    const std::vector<std::vector<Point2>> polygons{{{m - 8, 0}, {m, 8}, {m - 4, 0}},
                                                    {{8 - m, 0}, {-m, 8}, {4 - m, 0}},
                                                    {{0, m - 8}, {8, m}, {0, m - 4}},
                                                    {{0, 8 - m}, {8, -m}, {0, 4 - m}}};
    for (std::size_t i = 0; i < polygons.size(); ++i) {
        const auto arc = arcOf(clamped(polygons[i]));
        EXPECT_GE(arc.box.minX, -m) << i;
        EXPECT_GE(arc.box.minY, -m) << i;
        EXPECT_LE(arc.box.maxX, m) << i;
        EXPECT_LE(arc.box.maxY, m) << i;
        for (const auto& control : arc.controls) {
            EXPECT_TRUE(contains(arc.box, control)) << i;
        }
    }
    // The first half ends at m - 1/32, which is not a double and rounds to m.
    const auto meaning =
        detail::checkedSpline(clamped({{m, 0}, {m, 8}, {m - 0.125, 0}}), 0).value();
    const auto arcs = detail::splineArcs(meaning, 0.0, 0.5);
    ASSERT_EQ(arcs.size(), 1U);
    EXPECT_EQ(arcs.front().box.maxX, m);
    for (const auto& control : arcs.front().controls) {
        EXPECT_TRUE(contains(arcs.front().box, control));
    }
}

// The first and the last control points of the arc, (2, 4) and (2 + 2^-52, 4),
// round to the same doubles: only the radius of x tells them apart.
TEST(SplineArcs, WrittenInOneWayWithEqualRoundedEnds) {
    Spline spline;
    spline.degree = 2;
    spline.knots = {-2, -1, 0, 1, 2, 3};
    spline.controlPoints = {{2, 0}, {2, 8}, {2 + 0x1p-51, 0}};
    auto back = spline;
    std::ranges::reverse(back.controlPoints);
    const auto arc = arcOf(spline);
    const auto other = arcOf(back);
    ASSERT_EQ(arc.coefficients.size(), 3U);
    EXPECT_EQ(arc.coefficients.front().x.centre, arc.coefficients.back().x.centre);
    EXPECT_EQ(arc.coefficients.front().y.centre, arc.coefficients.back().y.centre);
    EXPECT_NE(arc.coefficients.front().x.radius, arc.coefficients.back().x.radius);
    expectSameArc(other, arc);
    EXPECT_NE(other.backward, arc.backward);
}

}  // namespace
}  // namespace solid_space::geom2d

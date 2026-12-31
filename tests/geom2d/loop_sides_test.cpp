// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of the sides of a loop (loop_sides.hpp; stage 0.5, package PS2):
// the checks of any_region.hpp ("Checking a loop"), the sequence of the sides
// with its joints and vertices, the exact ends and gaps, the boxes, and the
// loops made of stretches with exact or certified ends.

#include "loop_sides.hpp"

#include "ellipse_conic.hpp"
#include "positions.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::Box;
using detail::CurveBound;
using detail::Dyadic;
using detail::EllipseParameter;
using detail::ExactPoint;
using detail::LineMeaning;
using detail::LoopSides;
using detail::LoopVertex;
using detail::SideSpot;
using detail::SideStretch;
using detail::SplineParameter;

constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
constexpr double kLimit = robust::kMaxCoordinate;

Spline clamped(std::vector<Point2> points) {
    Spline spline;
    spline.degree = static_cast<int>(points.size()) - 1;
    spline.knots.assign(points.size(), 0.0);
    spline.knots.insert(spline.knots.end(), points.size(), 1.0);
    spline.controlPoints = std::move(points);
    return spline;
}

LoopSides sidesOf(const AnyLoop& loop) {
    auto result = detail::checkedLoopSides(loop, 0);
    EXPECT_TRUE(result.hasValue());
    return result.hasValue() ? std::move(result).value() : LoopSides{};
}

bool at(const ExactPoint& point, Point2 place) {
    return detail::samePoint(point, detail::exactPoint(place));
}

bool holds(const Box& box, const ExactPoint& point) {
    const auto low = detail::exactPoint({box.minX, box.minY});
    const auto high = detail::exactPoint({box.maxX, box.maxY});
    return compareX(point, low) != robust::Sign::negative &&
           compareY(point, low) != robust::Sign::negative &&
           compareX(point, high) != robust::Sign::positive &&
           compareY(point, high) != robust::Sign::positive;
}

// Every side starts at the vertex where the previous one ends, its box holds
// its points, and a side without a gap ends exactly at its vertex.
void expectClosed(const LoopSides& loop) {
    ASSERT_FALSE(loop.sides.empty());
    for (std::size_t i = 0; i < loop.sides.size(); ++i) {
        const auto& side = loop.sides[i];
        EXPECT_EQ(side.to, loop.sides[(i + 1) % loop.sides.size()].from) << i;
        EXPECT_TRUE(holds(side.box, side.first)) << i;
        EXPECT_TRUE(holds(side.box, side.second)) << i;
        EXPECT_TRUE(holds(side.box, loop.vertices.at(side.from).point)) << i;
        EXPECT_TRUE(holds(side.box, loop.vertices.at(side.to).point)) << i;
        if (!side.whole) {
            const auto& firstVertex = loop.vertices.at(side.firstVertex()).point;
            const auto& secondVertex = loop.vertices.at(side.secondVertex()).point;
            EXPECT_EQ(side.firstGap.has_value(), !samePoint(side.first, firstVertex)) << i;
            EXPECT_EQ(side.secondGap.has_value(), !samePoint(side.second, secondVertex)) << i;
        }
    }
}

TEST(LoopSides, FirstBadPieceDecides) {
    const Segment good{{0, 0}, {1, 0}};
    const Segment point{{1, 1}, {1, 1}};
    const Segment nan{{0, kNan}, {1, 0}};
    const Segment far{{0, 0}, {2 * kLimit, 0}};
    const Spline badSpline = [] {
        auto spline = clamped({{0, 0}, {1, 1}, {2, 0}});
        spline.knots.pop_back();
        return spline;
    }();

    struct Case {
        CurveLoop loop;
        DiagnosisCode code;
        std::string piece;
    };

    const std::vector<Case> cases{
        {CurveLoop{{{good}, {nan}, {far}}}, DiagnosisCode::invalidValue, "piece 1"},
        {CurveLoop{{{point}, {far}, {nan}}}, DiagnosisCode::outOfDomain, "piece 1"},
        {CurveLoop{{{good}, {Ellipse{{0, 0}, {1, 0}, 2.0}}}}, DiagnosisCode::invalidValue,
         "piece 1"},
        {CurveLoop{{{good}, {good}, {badSpline}}}, DiagnosisCode::invalidValue, "piece 2"},
        {CurveLoop{{{clamped({{0, 0}, {1, 2 * kLimit}, {2, 0}})}}}, DiagnosisCode::outOfDomain,
         "piece 0"},
        // The whole circle or ellipse counts, not only the arc.
        {CurveLoop{{{Arc{{kLimit - 1, 0}, 2, kQuarterTurn, kQuarterTurn}}}},
         DiagnosisCode::outOfDomain, "piece 0"},
        {CurveLoop{{{Ellipse{{0, kLimit - 1}, {4, 0}, 0.5, 4.0, 5.0}}}}, DiagnosisCode::outOfDomain,
         "piece 0"},
        // outOfDomain comes before a piece that is a point is dropped.
        {CurveLoop{{{good}, {Arc{{kLimit, 0}, 2, 0, 0}}}}, DiagnosisCode::outOfDomain, "piece 1"},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const auto result = detail::checkedLoopSides(cases[i].loop, 7);
        ASSERT_FALSE(result.hasValue()) << i;
        EXPECT_EQ(result.diagnosis().code, cases[i].code) << i;
        EXPECT_EQ(result.diagnosis().input, 7U) << i;
        EXPECT_EQ(result.diagnosis().message.substr(0, cases[i].piece.size()), cases[i].piece) << i;
    }
    // The extents that just fit the domain.
    EXPECT_TRUE(detail::checkedLoopSides(CurveLoop{{{Ellipse{{0, kLimit - 2}, {4, 0}, 0.5}}}}, 0)
                    .hasValue());
    EXPECT_TRUE(detail::checkedLoopSides(CurveLoop{{{Circle{{kLimit - 2, 0}, 2}}}}, 0).hasValue());
}

TEST(LoopSides, NothingLeftIsDegenerate) {
    const std::vector<AnyLoop> loops{
        CurveLoop{},
        CurveLoop{{{Segment{{1, 1}, {1, 1}}},
                   {Circle{{0, 0}, 0}},
                   {Arc{{0, 0}, 2, 1, 0}},
                   {Ellipse{{0, 0}, {0, 0}}},
                   {clamped({{3, 3}, {3, 3}})}}},
        Circle{{0, 0}, 0},
        Polyline{{{{1, 1}, 0}, {{1, 1}, 0}}, true},
    };
    for (std::size_t i = 0; i < loops.size(); ++i) {
        const auto result = detail::checkedLoopSides(loops[i], i);
        ASSERT_FALSE(result.hasValue()) << i;
        EXPECT_EQ(result.diagnosis().code, DiagnosisCode::degenerateCurve) << i;
        EXPECT_EQ(result.diagnosis().input, i);
    }
    const auto bad = detail::checkedLoopSides(Circle{{0, 0}, -1}, 3);
    ASSERT_FALSE(bad.hasValue());
    EXPECT_EQ(bad.diagnosis().code, DiagnosisCode::invalidValue);
    EXPECT_EQ(bad.diagnosis().input, 3U);
}

TEST(LoopSides, DroppedPieceLeavesAJointBetweenItsNeighbours) {
    // The point at (9, 9) is not a corner: the joint goes from (4, 0) to
    // (4, 1).
    const auto loop = sidesOf(CurveLoop{{{Segment{{0, 0}, {4, 0}}},
                                         {Segment{{9, 9}, {9, 9}}},
                                         {Segment{{4, 1}, {0, 4}}},
                                         {Segment{{0, 4}, {0, 0}}}}});
    expectClosed(loop);
    ASSERT_EQ(loop.sides.size(), 4U);
    ASSERT_EQ(loop.vertices.size(), 4U);
    EXPECT_EQ(loop.sides[0].piece, 0U);
    EXPECT_FALSE(loop.sides[1].piece.has_value());
    EXPECT_EQ(loop.sides[2].piece, 2U);
    EXPECT_EQ(loop.sides[3].piece, 3U);
    EXPECT_TRUE(at(loop.sides[1].first, {4, 0}));
    EXPECT_TRUE(at(loop.sides[1].second, {4, 1}));
    const auto& joint = loop.sides[1].curve;
    EXPECT_TRUE(joint && std::holds_alternative<Segment>(*joint));
}

TEST(LoopSides, SinglePieceIsClosedByItsJoint) {
    const auto open = sidesOf(CurveLoop{{{clamped({{0, 0}, {5, 8}, {10, 0}})}}});
    expectClosed(open);
    ASSERT_EQ(open.sides.size(), 2U);
    EXPECT_TRUE(at(open.sides[1].first, {10, 0}));
    EXPECT_TRUE(at(open.sides[1].second, {0, 0}));
    EXPECT_FALSE(open.sides[0].whole);

    const std::vector<AnyCurve> closed{
        Circle{{1, 2}, 3},
        Arc{{1, 2}, 3, 0.3, kFullTurn},
        Ellipse{{1, 2}, {3, 1}, 0.4, 0.7, 0.7},
        clamped({{0, 0}, {5, 8}, {10, 0}, {0, 0}}),
    };
    for (std::size_t i = 0; i < closed.size(); ++i) {
        const auto loop = sidesOf(CurveLoop{{{closed[i], i % 2 == 1}}});
        expectClosed(loop);
        ASSERT_EQ(loop.sides.size(), 1U) << i;
        ASSERT_EQ(loop.vertices.size(), 1U) << i;
        EXPECT_TRUE(loop.sides[0].whole) << i;
        EXPECT_FALSE(loop.sides[0].firstGap || loop.sides[0].secondGap) << i;
    }
}

TEST(LoopSides, ReversedPieceSwapsItsVertices) {
    // Without `reversed` the ellipse would end where the segment ends, and two
    // joints would appear. Its parameters 0 and pi/2 give (4, 0) and, but for
    // the rounding of the cosine, (0, 2).
    const Ellipse quarter{{0, 0}, {4, 0}, 0.5, 0, kQuarterTurn};
    const auto ends = endpoints(quarter).value();
    const auto loop = sidesOf(
        CurveLoop{{{Segment{{0, 0}, ends.end}}, {quarter, true}, {Segment{{4, 0}, {0, 0}}}}});
    expectClosed(loop);
    ASSERT_EQ(loop.sides.size(), 3U);
    const auto& side = loop.sides[1];
    EXPECT_TRUE(side.reversed);
    EXPECT_FALSE(side.clockwise);
    EXPECT_TRUE(at(side.first, {4, 0}));
    EXPECT_TRUE(at(loop.vertices[side.from].point, ends.end));
    EXPECT_TRUE(at(loop.vertices[side.to].point, {4, 0}));

    const auto straight = sidesOf(CurveLoop{{{quarter}, {Segment{{4, 0}, {0, 0}}, true}}});
    EXPECT_EQ(straight.sides.size(), 3U);
}

TEST(LoopSides, ClockwiseArcRunsItsCarrierBackward) {
    // Clockwise from (0, 5) to (5, 0), by about 56 degrees around the diagonal:
    // the carrier goes from (5, 0) to (0, 5) and is nowhere horizontal.
    const PolylineSegment piece{{0, 5}, {5, 0}, -0.25};
    for (const bool reversed : {false, true}) {
        const auto loop = sidesOf(CurveLoop{{{piece, reversed}}});
        expectClosed(loop);
        ASSERT_EQ(loop.sides.size(), 2U);
        const auto& side = loop.sides[0];
        EXPECT_TRUE(side.clockwise);
        EXPECT_EQ(side.reversed, !reversed);
        EXPECT_TRUE(at(side.first, {5, 0}));
        EXPECT_TRUE(at(side.second, {0, 5}));
        EXPECT_TRUE(at(loop.vertices[side.from].point, reversed ? Point2{5, 0} : Point2{0, 5}));
        EXPECT_TRUE(side.turns.empty());
    }
}

TEST(LoopSides, RoundedEndsKeepTheirGaps) {
    // The end of the arc of H1: cos and sin of 3.141592653589792 give an exact
    // end that no double holds, so its vertex is endpoints() and a gap follows.
    constexpr double kEnd = 3.141592653589792;  // NOLINT(modernize-use-std-numbers)
    const Ellipse arc{{40, 30}, {25, 0}, 0.48, 0, kEnd};
    const auto loop = sidesOf(CurveLoop{{{arc}, {Segment{{15, 30}, {65, 30}}}}});
    expectClosed(loop);
    const auto& side = loop.sides[0];
    EXPECT_FALSE(side.firstGap.has_value());
    ASSERT_TRUE(side.secondGap.has_value());
    const auto gap = side.secondGap.value_or(Box{});
    EXPECT_LT(gap.maxY - gap.minY, 1e-13);
    EXPECT_TRUE(at(loop.vertices[side.to].point, endpoints(arc).value().end));
    // The joint of 1.8e-14 to (15, 30).
    ASSERT_EQ(loop.sides.size(), 3U);
    EXPECT_FALSE(loop.sides[1].piece.has_value());

    // An unclamped spline: knots 0..5, degree 2, so the ends are the middles
    // of the first and the last leg of the control polygon, exact doubles.
    Spline unclamped;
    unclamped.degree = 2;
    unclamped.knots = {0, 1, 2, 3, 4, 5};
    unclamped.controlPoints = {{0, 0}, {4, 8}, {8, 0}};
    const auto free = sidesOf(CurveLoop{{{unclamped}}});
    expectClosed(free);
    EXPECT_TRUE(at(free.sides[0].first, {2, 4}));
    EXPECT_TRUE(at(free.sides[0].second, {6, 4}));
}

TEST(LoopSides, LongJointIsASide) {
    const auto loop =
        sidesOf(CurveLoop{{{Segment{{0, 0}, {1, 0}}}, {Segment{{1000, 700}, {0, 700}}}}});
    expectClosed(loop);
    ASSERT_EQ(loop.sides.size(), 4U);
    EXPECT_TRUE(at(loop.sides[1].second, {1000, 700}));
    EXPECT_EQ(loop.sides[1].box.maxX, std::nextafter(1000.0, 2000.0));
}

TEST(LoopSides, SimpleLoopsKeepTheirPieceIndices) {
    const auto loop =
        sidesOf(Polyline{{{{0, 0}, 0}, {{0, 0}, 0}, {{4, 0}, 1}, {{4, 4}, 0}}, false});
    expectClosed(loop);
    ASSERT_EQ(loop.sides.size(), 3U);
    EXPECT_EQ(loop.sides[0].piece, 1U);
    EXPECT_EQ(loop.sides[1].piece, 2U);
    EXPECT_EQ(loop.sides[2].piece, 3U);
    // The half circle of bulge 1 from (4, 0) to (4, 4) bulges to x = 6.
    EXPECT_NEAR(loop.sides[1].box.maxX, 6.0, 1e-14);
    EXPECT_GE(loop.sides[1].box.maxX, 6.0);
    EXPECT_NEAR(loop.sides[1].box.minX, 4.0, 1e-14);
    EXPECT_EQ(sidesOf(Circle{{0, 0}, 5}).sides.size(), 1U);
}

TEST(LoopSides, ArcBoxesAndTurns) {
    // Two thirds of a turn of a tilted ellipse, compared with many of its
    // points; the box is tight on every side.
    const Ellipse arc{{3, -2}, {6, 8}, 0.3, 0.5, 4.8};
    const auto loop = sidesOf(CurveLoop{{{arc}}});
    const auto& side = loop.sides.front();
    Box seen{1e9, 1e9, -1e9, -1e9};
    for (int i = 0; i <= 4000; ++i) {
        const double t = 0.5 + ((4.8 - 0.5) * i / 4000);
        const Point2 p{3 + (6 * std::cos(t)) - (0.3 * 8 * std::sin(t)),
                       -2 + (8 * std::cos(t)) + (0.3 * 6 * std::sin(t))};
        seen = boxHull(seen, Box{p.x, p.y, p.x, p.y});
    }
    EXPECT_NEAR(side.box.minX, seen.minX, 1e-5);
    EXPECT_NEAR(side.box.maxX, seen.maxX, 1e-5);
    EXPECT_NEAR(side.box.minY, seen.minY, 1e-5);
    EXPECT_NEAR(side.box.maxY, seen.maxY, 1e-5);
    // The highest point is before the arc, the lowest on it.
    ASSERT_EQ(side.turns.size(), 1U);
    EXPECT_NEAR(detail::nearestPoint(side.turns[0]).y, seen.minY, 1e-5);

    // The turns in the order of the arc, whichever comes first.
    const auto both = sidesOf(CurveLoop{{{Arc{{0, 0}, 5, 0, 5.5}}}});
    ASSERT_EQ(both.sides[0].turns.size(), 2U);
    EXPECT_TRUE(at(both.sides[0].turns[0], {0, 5}));
    EXPECT_TRUE(at(both.sides[0].turns[1], {0, -5}));
    const auto low = sidesOf(CurveLoop{{{Arc{{0, 0}, 5, 4, 5.5}}}});
    ASSERT_EQ(low.sides[0].turns.size(), 2U);
    EXPECT_TRUE(at(low.sides[0].turns[0], {0, -5}));
    EXPECT_TRUE(at(low.sides[0].turns[1], {0, 5}));
}

TEST(LoopSides, SpotsOnAnArc) {
    const auto loop = sidesOf(CurveLoop{{{Ellipse{{0, 0}, {10, 0}, 0.5, 0, 2.0}}}});
    const auto& side = loop.sides.front();
    EXPECT_EQ(spotOnArc(side, detail::exactPoint({10, 0})), SideSpot::atFirst);
    EXPECT_EQ(spotOnArc(side, detail::exactPoint({0, 5})), SideSpot::inside);
    EXPECT_EQ(spotOnArc(side, side.second), SideSpot::atSecond);
    EXPECT_EQ(spotOnArc(side, detail::exactPoint({-10, 0})), SideSpot::off);
    EXPECT_EQ(spotOnArc(side, detail::exactPoint({0, -5})), SideSpot::off);
}

TEST(LoopSides, StretchesWithExactAndCertifiedEnds) {
    // The upper half disc of radius 5: a half circle between two exact points,
    // and the diameter from the box of (-5, 0) back.
    const detail::CircleSupport circle{Dyadic(0.0), Dyadic(0.0), Dyadic(1.0), Dyadic(25.0)};
    const Box around{-5.0 - 1e-14, -1e-14, -5.0 + 1e-14, 1e-14};
    const std::vector<LoopVertex> vertices{{detail::exactPoint({5, 0}), std::nullopt},
                                           {detail::exactPoint({-5, 0}), around}};
    SideStretch arc;
    arc.carrier = circle;
    arc.first = detail::exactPoint({5, 0});
    arc.second = around;
    arc.from = 0;
    arc.to = 1;
    arc.piece = 4;
    SideStretch chord;
    chord.carrier = LineMeaning{{10, 0}, {-10, 0}};
    chord.first = detail::exactPoint({5, 0});
    chord.second = around;
    chord.reversed = true;
    chord.from = 1;
    chord.to = 0;
    const auto loop = detail::loopFromStretches(vertices, {arc, chord});
    ASSERT_EQ(loop.sides.size(), 2U);
    EXPECT_EQ(loop.sides[0].piece, 4U);
    EXPECT_FALSE(loop.sides[0].firstGap.has_value());
    ASSERT_TRUE(loop.sides[0].secondGap.has_value());
    const auto gap = loop.sides[0].secondGap.value_or(Box{});
    EXPECT_LE(gap.minX, around.minX);
    EXPECT_GE(gap.maxX, around.maxX);
    EXPECT_EQ(detail::circleSign(circle, loop.sides[0].second), robust::Sign::zero);
    EXPECT_EQ(detail::lineSign({{10, 0}, {-10, 0}}, loop.sides[1].second), robust::Sign::zero);
    ASSERT_EQ(loop.sides[0].turns.size(), 1U);
    EXPECT_TRUE(at(loop.sides[0].turns[0], {0, 5}));
}

TEST(LoopSides, StretchesWithRootsAndSplineParameters) {
    // x^2 / 16 + y^2 / 4 = 1 and x^2 / 4 + y^2 / 16 = 1 meet where
    // x^2 = y^2 = 16 / 5: on the first, t = tan(angle / 2) of each point is a
    // root of the trace of the second.
    const auto wide = detail::checkedEllipse(Ellipse{{0, 0}, {4, 0}, 0.5}, 0).value();
    const auto tall = detail::checkedEllipse(Ellipse{{0, 0}, {0, 4}, 0.5}, 0).value();
    const auto trace = detail::traceOfEllipse(detail::rationalForm(wide.support), tall.support);
    const auto roots = exact::realRoots(trace.equation);
    ASSERT_EQ(roots.size(), 4U);
    // In increasing t: (-, -), (+, -), (+, +), (-, +).
    SideStretch right;
    right.carrier = wide.support;
    right.first = EllipseParameter{wide.support, roots[1]};
    right.second = EllipseParameter{wide.support, roots[2]};
    right.from = 0;
    right.to = 1;
    SideStretch rest;
    rest.carrier = tall.support;
    rest.first = EllipseParameter{wide.support, roots[2]};
    rest.second = EllipseParameter{wide.support, roots[1]};
    rest.from = 1;
    rest.to = 0;
    const double c = 4 / std::sqrt(5.0);
    const std::vector<LoopVertex> vertices{
        {detail::exactPoint({c, -c}), Box{c - 1e-14, -c - 1e-14, c + 1e-14, -c + 1e-14}},
        {detail::exactPoint({c, c}), Box{c - 1e-14, c - 1e-14, c + 1e-14, c + 1e-14}}};
    const auto loop = detail::loopFromStretches(vertices, {right, rest});
    for (const auto& side : loop.sides) {
        for (const auto* end : {&side.first, &side.second}) {
            const auto near = detail::nearestPoint(*end);
            EXPECT_NEAR(near.x, c, 1e-14);
            EXPECT_NEAR(std::fabs(near.y), c, 1e-14);
        }
    }
    EXPECT_EQ(detail::ellipseSign(tall.support, loop.sides[1].first), robust::Sign::zero);
    EXPECT_NEAR(loop.sides[0].box.maxX, 4, 1e-14);
    EXPECT_NEAR(loop.sides[1].box.minX, -2, 1e-14);

    // The middle of a spline, by parameters.
    const auto spline = std::make_shared<const detail::SplineMeaning>(
        detail::checkedSpline(clamped({{0, 0}, {4, 8}, {8, 0}}), 0).value());
    SideStretch part;
    part.carrier = spline;
    part.first = SplineParameter{0.25, 0.25};
    part.second = SplineParameter{0.75 - 0x1p-40, 0.75 + 0x1p-40};
    part.from = 0;
    part.to = 1;
    SideStretch back;
    back.carrier = LineMeaning{{0, 3}, {8, 3}};
    back.first = detail::exactPoint({2, 3});
    back.second = detail::exactPoint({6, 3});
    back.reversed = true;
    back.from = 1;
    back.to = 0;
    const auto cap = detail::loopFromStretches(
        {{detail::exactPoint({2, 3}), std::nullopt}, {detail::exactPoint({6, 3}), std::nullopt}},
        {part, back});
    expectClosed(cap);
    EXPECT_TRUE(at(cap.sides[0].first, {2, 3}));
    EXPECT_TRUE(at(cap.sides[0].second, {6, 3}));
    ASSERT_EQ(cap.sides[0].arcs.size(), 1U);
    EXPECT_LE(cap.sides[0].box.maxY, 6.0);
    EXPECT_GE(cap.sides[0].box.maxY, 4.0);
}

// The arc of an open spline alone in its loop.
detail::SplineArc arcOf(const Spline& spline) {
    const auto loop = sidesOf(CurveLoop{{{spline}}});
    EXPECT_EQ(loop.sides.front().arcs.size(), 1U);
    return loop.sides.front().arcs.front();
}

// The same coefficients, bit for bit, with their radii.
void expectSameArc(const detail::SplineArc& a, const detail::SplineArc& b) {
    ASSERT_EQ(a.coefficients.size(), b.coefficients.size());
    for (std::size_t i = 0; i < a.coefficients.size(); ++i) {
        const auto& p = a.coefficients[i];
        const auto& q = b.coefficients[i];
        EXPECT_EQ(p.x.centre, q.x.centre) << i;
        EXPECT_EQ(p.x.radius, q.x.radius) << i;
        EXPECT_EQ(p.y.centre, q.y.centre) << i;
        EXPECT_EQ(p.y.radius, q.y.radius) << i;
        EXPECT_EQ(p.w.centre, q.w.centre) << i;
        EXPECT_EQ(p.w.radius, q.w.radius) << i;
    }
    EXPECT_EQ(a.speed, b.speed);
    EXPECT_EQ(a.box.minX, b.box.minX);
    EXPECT_EQ(a.box.minY, b.box.minY);
    EXPECT_EQ(a.box.maxX, b.box.maxX);
    EXPECT_EQ(a.box.maxY, b.box.maxY);
}

// The first and the last control points of the arc, (2, 4) and (2 + 2^-52, 4),
// round to the same doubles: only the radius of x tells them apart.
TEST(LoopSides, ASplineArcWithEqualRoundedEndsIsWrittenInOneWay) {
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

TEST(LoopSides, ASplineArcIsWrittenInOneWay) {
    const auto spline = clamped({{0.1, 0}, {4, 8.3}, {8, 0.7}});
    const auto arc = arcOf(spline);
    ASSERT_EQ(arc.controls.size(), 3U);
    EXPECT_FALSE(arc.rational);
    EXPECT_GT(arc.speed, 0.0);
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

}  // namespace
}  // namespace solid_space::geom2d

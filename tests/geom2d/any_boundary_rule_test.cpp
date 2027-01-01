// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Steps 1-4 of detectBoundary among curves of any kind
// (any_boundary_rule.hpp). The expected points and answers are worked out by
// hand next to each drawing, at the two scales of ADR 0009: near the origin,
// where epsilon is its floor, and far from it, where it is its relative part.
// The properties run on drawings generated with a fixed seed, against
// applyRule() of boundary_rule.hpp.

#include "any_boundary_rule.hpp"

#include "boundary_rule.hpp"
#include "carriers.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "solid_space/robust/tolerance.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using robust::TolerancePolicy;

constexpr double kPi = std::numbers::pi;

// The time of a click, as in spline_self_test.cpp.
#ifdef NDEBUG
constexpr auto kTimeLimit = std::chrono::seconds(2);
#else
constexpr auto kTimeLimit = std::chrono::seconds(60);
#endif

// --- The drawings ---------------------------------------------------------------

// A scale of ADR 0009: the unit of the drawing and where the drawing is.
struct Scale {
    const char* name = "";
    double unitInMeters = 0.001;
    double offset = 0.0;
};

class AnyBoundaryRule2 : public testing::TestWithParam<Scale> {
protected:
    [[nodiscard]] static TolerancePolicy policy() {
        return TolerancePolicy::forUnit(GetParam().unitInMeters).value();
    }

    // A point given from the origin of the drawing.
    [[nodiscard]] static Point2 at(double x, double y) {
        return {GetParam().offset + x, GetParam().offset + y};
    }

    // The tolerance of curves within 8 of the origin of the drawing, a little
    // below the one of any of them; delta is below a third of it.
    [[nodiscard]] static double eps() { return policy().epsilon(GetParam().offset); }

    // A bound of delta for the same curves.
    [[nodiscard]] static double delta() { return kRelativeSplineBand * (GetParam().offset + 8.0); }

    [[nodiscard]] static Spline polyline(const std::vector<Point2>& local) {
        Spline spline;
        spline.degree = 1;
        spline.knots.push_back(0.0);
        for (std::size_t i = 0; i < local.size(); ++i) {
            spline.controlPoints.push_back(at(local[i].x, local[i].y));
            spline.knots.push_back(static_cast<double>(i));
        }
        spline.knots.push_back(static_cast<double>(local.size() - 1));
        return spline;
    }

    [[nodiscard]] static Segment segment(Point2 from, Point2 to) {
        return {at(from.x, from.y), at(to.x, to.y)};
    }

    // Centre at the origin of the drawing, semi-axes 4 along x and 2 along y.
    [[nodiscard]] static Ellipse ellipse(double start = 0.0, double end = kFullTurn) {
        return {at(0, 0), {4, 0}, 0.5, start, end};
    }

    [[nodiscard]] static AnyBoundaryRule rule(const std::vector<AnyCurve>& curves) {
        return applyAnyRule(curves, policy());
    }

    [[nodiscard]] static std::optional<std::size_t> nearest(const AnyBoundaryRule& rule,
                                                            Point2 local) {
        return nearestAnyCurve(rule, at(local.x, local.y), policy());
    }

    static void expectNear(Point2 found, Point2 local, const std::string& where) {
        const Point2 expected = at(local.x, local.y);
        EXPECT_NEAR(found.x, expected.x, 2 * delta()) << where;
        EXPECT_NEAR(found.y, expected.y, 2 * delta()) << where;
    }
};

std::vector<std::size_t> leftFree(const AnyBoundaryRule& rule) {
    std::vector<std::size_t> ends;
    for (std::size_t end = 0; end < rule.freeEnd.size(); ++end) {
        if (rule.leftFree(end)) {
            ends.push_back(end);
        }
    }
    return ends;
}

bool touches(const AnyBoundaryRule& rule, std::size_t end, std::size_t curve) {
    return std::ranges::any_of(rule.contacts, [&](const EndContact& contact) {
        return contact.end == end && contact.curve == curve;
    });
}

using Ends = std::vector<std::size_t>;

// Where step 3 moved an end; for an end that was not moved, a point that no
// comparison accepts.
MovedEnd movedEnd(const AnyBoundaryRule& rule, std::size_t end) {
    constexpr double kNowhere = std::numeric_limits<double>::quiet_NaN();
    return rule.moved[end].value_or(MovedEnd{{kNowhere, kNowhere}, {}, std::nullopt});
}

bool sameExactPoint(const std::optional<ExactPoint>& a, const std::optional<ExactPoint>& b) {
    return a && b && samePoint(*a, *b);
}

// True when the exact point of a moved end is on the carrier of its curve.
bool movedOnCarrier(const AnyBoundaryRule& rule, std::size_t end) {
    const auto& plain = rule.curves[end / 2].plain;
    const MovedEnd moved = movedEnd(rule, end);
    return plain && moved.exact && onCarrier(plain->carrier, *moved.exact);
}

// --- Step 1: the data -------------------------------------------------------------

TEST_P(AnyBoundaryRule2, WholeCurvesHaveNoEnds) {
    // H3 and H4: a whole ellipse and a closed spline, alone.
    const auto found = rule({ellipse(), polyline({{0, 0}, {4, 0}, {4, 4}, {0, 0}})});
    ASSERT_EQ(found.curves.size(), 2U);
    EXPECT_TRUE(found.curves[0].closed);
    EXPECT_TRUE(found.curves[1].closed);
    EXPECT_EQ(found.freeEnd, std::vector<bool>(4, false));
    EXPECT_TRUE(found.links.empty());
    EXPECT_TRUE(found.contacts.empty());
    EXPECT_TRUE(found.skipped.empty());
}

TEST_P(AnyBoundaryRule2, SkippedCurvesKeepTheirIndex) {
    Ellipse flat = ellipse();
    flat.ratio = 0.0;
    Ellipse point = ellipse();
    point.majorAxis = {0, 0};
    Spline broken = polyline({{0, 0}, {1, 1}});
    broken.knots.pop_back();
    const Spline still = polyline({{1, 1}, {1, 1}});
    // The centre and the axis are within the domain, the ellipse is not.
    const Ellipse wide{{robust::kMaxCoordinate - 1, 0}, {2, 0}, 0.5, 0, 1};
    // This one touches the border: it stays.
    const Ellipse border{{robust::kMaxCoordinate - 2, 0}, {2, 0}, 0.5, 0, kFullTurn};
    const auto found = rule({flat, Segment{at(1, 1), at(1, 1)}, point, segment({0, 0}, {1, 0}),
                             broken, wide, still, border});
    const std::vector<std::pair<std::size_t, DiagnosisCode>> expected{
        {0, DiagnosisCode::invalidValue},    {1, DiagnosisCode::degenerateCurve},
        {2, DiagnosisCode::degenerateCurve}, {4, DiagnosisCode::invalidValue},
        {5, DiagnosisCode::outOfDomain},     {6, DiagnosisCode::degenerateCurve}};
    ASSERT_EQ(found.skipped.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(found.skipped[i].index, expected[i].first);
        EXPECT_EQ(found.skipped[i].diagnosis.input, expected[i].first + 1);
        EXPECT_EQ(found.skipped[i].diagnosis.code, expected[i].second);
    }
    ASSERT_EQ(found.curves.size(), 2U);
    EXPECT_EQ(found.curves[0].input, 3U);
    EXPECT_EQ(found.curves[1].input, 7U);
}

TEST_P(AnyBoundaryRule2, CoincidingRoundedEndsDropOrCloseAnArc) {
    // At (64, 64) a turn of 1e-17 moves the end by less than a rounding, and so
    // does stopping 1e-16 before the whole turn.
    Ellipse arc = ellipse(0.0, 1e-17);
    arc.center = at(64, 64);
    EXPECT_TRUE(rule({arc}).curves.empty());
    EXPECT_TRUE(rule({arc}).skipped.empty());

    arc.endParameter = std::nextafter(kFullTurn, 0.0);
    const auto closed = rule({arc});
    ASSERT_EQ(closed.curves.size(), 1U);
    EXPECT_TRUE(closed.curves[0].closed);
    EXPECT_TRUE(leftFree(closed).empty());
    EXPECT_TRUE(closed.links.empty());
}

TEST_P(AnyBoundaryRule2, CoincidingRoundedEndsDropOrCloseASpline) {
    // Degree 2 on uniform knots: the curve starts at the middle of the first two
    // control points and ends at the middle of the last two, here half a unit
    // in the last place from (1, 1) along y and along x: both round to it.
    const double one = at(1, 1).x;
    const double next = std::nextafter(one, 2 * one);
    Spline small;
    small.degree = 2;
    small.knots = {0, 1, 2, 3, 4, 5};
    small.controlPoints = {{one, next}, {one, one}, {next, one}};
    ASSERT_FALSE(isClosed(small).value());
    EXPECT_TRUE(rule({small}).curves.empty());
    EXPECT_TRUE(rule({small}).skipped.empty());

    Spline loop = small;
    loop.knots = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    loop.controlPoints = {{one, next}, {one, one}, at(5, 1), at(5, 5), {one, one}, {next, one}};
    ASSERT_FALSE(isClosed(loop).value());
    const auto closed = rule({loop});
    ASSERT_EQ(closed.curves.size(), 1U);
    EXPECT_TRUE(closed.curves[0].closed);
    EXPECT_TRUE(leftFree(closed).empty());
}

TEST_P(AnyBoundaryRule2, AnEndOnACurveIsNotFree) {
    // The segment goes from the top of the ellipse to the middle of the spline;
    // the arc of ellipse goes from the circle to the segment y = 0.
    const auto found = rule({ellipse(), segment({0, 2}, {0, 6}), polyline({{-4, 6}, {4, 6}}),
                             Ellipse{at(20, 0), {4, 0}, 0.5, 0, kPi}, Circle{at(26, 0), 2},
                             segment({12, 0}, {18, 0})});
    EXPECT_EQ(leftFree(found), (Ends{4, 5, 10, 11}));
    EXPECT_TRUE(touches(found, 2, 0));
    EXPECT_TRUE(touches(found, 3, 2));
    EXPECT_TRUE(touches(found, 6, 4));
    EXPECT_TRUE(touches(found, 7, 5));
    EXPECT_EQ(found.contacts.size(), 4U);
    EXPECT_TRUE(found.links.empty());
}

TEST_P(AnyBoundaryRule2, AnEndOfASplineOnItselfIsNotFree) {
    // A 6: the end (0, 0) is inside the first side. The same run backward, and
    // one that goes back over its last side.
    const auto six = rule({polyline({{-6, 0}, {4, 0}, {4, 4}, {0, 4}, {0, 0}})});
    EXPECT_EQ(leftFree(six), (Ends{0}));
    EXPECT_TRUE(touches(six, 1, 0));
    const auto backward = rule({polyline({{0, 0}, {0, 4}, {4, 4}, {4, 0}, {-6, 0}})});
    EXPECT_EQ(leftFree(backward), (Ends{1}));
    EXPECT_TRUE(touches(backward, 0, 0));
    const auto back = rule({polyline({{-6, 0}, {4, 0}, {0, 0}})});
    EXPECT_EQ(leftFree(back), (Ends{0}));
    // Without touching itself both ends are free.
    EXPECT_EQ(leftFree(rule({polyline({{-6, 0}, {4, 0}, {4, 4}, {0, 4}, {0, 1}})})), (Ends{0, 1}));
}

// --- Step 2: the links --------------------------------------------------------------

TEST_P(AnyBoundaryRule2, AnEllipseThatMissesARoundingIsLinkedToItself) {
    // H3: near the origin one double before the whole turn leaves two distinct
    // ends; far from it the gap is half of epsilon, 2 sin(t) along y.
    const double end =
        GetParam().offset == 0.0 ? std::nextafter(kFullTurn, 0.0) : kFullTurn - 0.25 * eps();
    const auto found = rule({ellipse(0.0, end)});
    ASSERT_EQ(found.links.size(), 1U);
    EXPECT_EQ(found.links[0].fromEnd, 0U);
    EXPECT_EQ(found.links[0].toEnd, 1U);
    EXPECT_EQ(found.links[0].lowCurve, 0U);
    EXPECT_EQ(found.links[0].highCurve, 0U);
    EXPECT_TRUE(leftFree(found).empty());
    EXPECT_EQ(leftFree(rule({ellipse(0.0, kFullTurn - 2 * eps())})), (Ends{0, 1}));
}

TEST_P(AnyBoundaryRule2, AnAlmostClosedSplineIsLinkedToItself) {
    const auto open = [&](double gap) {
        return rule({polyline({{0, 0}, {4, 0}, {4, 4}, {0, 4}, {0, gap}})});
    };
    const auto linked = open(0.5 * eps());
    ASSERT_EQ(linked.links.size(), 1U);
    EXPECT_TRUE(leftFree(linked).empty());
    EXPECT_EQ(leftFree(open(4 * eps())), (Ends{0, 1}));
    // Two ends much nearer than delta are two points all the same.
    const auto nearly = open(at(0, 0).x == 0.0 ? 0x1p-60 : 0x1p-32);
    EXPECT_EQ(nearly.links.size(), 1U);
}

TEST_P(AnyBoundaryRule2, LinksJoinEndsOfDifferentKinds) {
    // The arc of ellipse ends at (-4, 0) and starts at (4, 0).
    const double gap = 0.5 * eps();
    const std::vector<AnyCurve> curves{segment({-4, -4}, {-4, -gap}),
                                       polyline({{4, -gap}, {4, -4}}), ellipse(0.0, kPi)};
    const auto found = rule(curves);
    ASSERT_EQ(found.links.size(), 2U);
    EXPECT_EQ(found.links[0].lowCurve, 0U);
    EXPECT_EQ(found.links[0].highCurve, 2U);
    EXPECT_EQ(found.links[1].lowCurve, 1U);
    EXPECT_EQ(found.links[1].highCurve, 2U);
    EXPECT_EQ(leftFree(found), (Ends{0, 3}));
    // The priorities of step 5: the curves by input, then the links.
    const auto exact = arrangementCurves(plainPart(found), found.inputCount);
    ASSERT_EQ(exact.size(), 3U);
    EXPECT_EQ(exact[0].priority, 0U);
    EXPECT_EQ(exact[1].priority, 3U);
    EXPECT_EQ(exact[2].priority, 4U);
}

// --- Step 3: the extensions ----------------------------------------------------------

TEST_P(AnyBoundaryRule2, AnArcOfEllipseReachesASegment) {
    const Segment base = segment({-6, 0}, {6, 0});
    // The ends are at the height 2 sin(t) above the segment, half of epsilon;
    // the ellipse meets it at the parameters 0 and pi.
    const double turn = 0.25 * eps();
    const auto found = rule({ellipse(turn, kPi - turn), base});
    EXPECT_EQ(leftFree(found), (Ends{2, 3}));
    expectNear(movedEnd(found, 0).point, {4, 0}, "start");
    expectNear(movedEnd(found, 1).point, {-4, 0}, "end");
    EXPECT_TRUE(touches(found, 0, 1));
    EXPECT_TRUE(touches(found, 1, 1));
    EXPECT_TRUE(found.extensions.empty());
    const Ellipse extended = extendedEllipse(found, 0);
    EXPECT_NEAR(std::sin(extended.startParameter), 0.0, delta());
    EXPECT_GT(std::cos(extended.startParameter), 0.0);
    EXPECT_NEAR(extended.endParameter, kPi, delta());
    // Too far: both ends stay free.
    EXPECT_EQ(leftFree(rule({ellipse(eps(), kPi - eps()), base})), (Ends{0, 1, 2, 3}));
}

TEST_P(AnyBoundaryRule2, TwoEndsOfAnArcReachingOnePointGiveTheWholeEllipse) {
    // The ends are 1.6 epsilon apart, each 0.8 epsilon from (4, 0).
    const double turn = 0.4 * eps();
    const auto found = rule({ellipse(turn, kFullTurn - turn), segment({0, 0}, {6, 0})});
    expectNear(movedEnd(found, 0).point, {4, 0}, "start");
    expectNear(movedEnd(found, 1).point, {4, 0}, "end");
    const Ellipse extended = extendedEllipse(found, 0);
    EXPECT_EQ(extended.startParameter, extended.endParameter);
}

TEST_P(AnyBoundaryRule2, TheRaysOfASplineReachASegment) {
    // Both end sides go down to the segment y = 0.
    const double gap = 0.75 * eps();
    const Spline gate = polyline({{-4, gap}, {-4, 2}, {4, 2}, {4, gap}});
    const auto found = rule({segment({-6, 0}, {6, 0}), gate});
    EXPECT_EQ(leftFree(found), (Ends{0, 1}));
    ASSERT_EQ(found.extensions.size(), 2U);
    for (const std::size_t side : {0U, 1U}) {
        const RuleExtension& ray = found.extensions[side];
        const double x = side == 0 ? -4 : 4;
        EXPECT_EQ(ray.end, 2 + side);
        EXPECT_EQ(ray.curve, 1U);
        EXPECT_EQ(ray.input, 1U);
        EXPECT_EQ(ray.from.y, at(x, gap).y);
        expectNear(ray.to, {x, 0}, "ray");
        EXPECT_TRUE(touches(found, 2 + side, 0));
        // The position is on the extension of the spline.
        ASSERT_TRUE(found.moved[2 + side].has_value());
        const AnyPosition position = movedEnd(found, 2 + side).position;
        EXPECT_EQ(position.location, side == 0 ? Location::beforeStart : Location::afterEnd);
        expectNear(pointAt(gate, position.parameter).value(), {x, 0}, "parameter");
    }
    EXPECT_EQ(leftFree(rule({segment({-6, 0}, {6, 0}),
                             polyline({{-4, 2 * eps()}, {-4, 2}, {4, 2}, {4, 2 * eps()}})})),
              (Ends{0, 1, 2, 3}));
}

TEST_P(AnyBoundaryRule2, TheRayOfACurvedSplineFollowsItsTangent) {
    // A parabola arriving at (gap, 0) from (4, 4) along the x axis, in front of
    // the top of an ellipse turned upright: its leftmost point is (0, 0).
    const double gap = 0.5 * eps();
    Spline parabola;
    parabola.degree = 2;
    parabola.knots = {0, 0, 0, 1, 1, 1};
    parabola.controlPoints = {at(-4, 4), at(-4, 0), at(-gap, 0)};
    const Ellipse upright{at(1, 0), {0, 3}, 1.0 / 3.0, 0, kFullTurn};
    const auto found = rule({parabola, upright});
    EXPECT_EQ(leftFree(found), (Ends{0}));
    ASSERT_EQ(found.extensions.size(), 1U);
    expectNear(found.extensions[0].to, {0, 0}, "ray");
}

TEST_P(AnyBoundaryRule2, TheRayOfASplineReachesTheSplineItself) {
    // The end goes down to the inside of the first side, at (0, 0).
    const auto hook = [&](double gap) {
        return polyline({{-6, 0}, {4, 0}, {4, 4}, {0, 4}, {0, gap}});
    };
    const auto found = rule({hook(0.5 * eps())});
    EXPECT_EQ(leftFree(found), (Ends{0}));
    ASSERT_EQ(found.extensions.size(), 1U);
    expectNear(found.extensions[0].to, {0, 0}, "ray");
    EXPECT_TRUE(touches(found, 1, 0));
    EXPECT_EQ(leftFree(rule({hook(2 * eps())})), (Ends{0, 1}));
    // The same from the start.
    const auto backward = rule({polyline({{0, 0.5 * eps()}, {0, 4}, {4, 4}, {4, 0}, {-6, 0}})});
    EXPECT_EQ(leftFree(backward), (Ends{1}));
    ASSERT_EQ(backward.extensions.size(), 1U);
    EXPECT_EQ(backward.extensions[0].end, 0U);
    expectNear(backward.extensions[0].to, {0, 0}, "ray");
}

TEST_P(AnyBoundaryRule2, ASegmentReachesAnEllipse) {
    // The line y = 0 meets the ellipse first at (-4, 0).
    const auto towards = [&](double gap, std::vector<AnyCurve> others) {
        others.insert(others.begin(), segment({-6, 0}, {-4 - gap, 0}));
        return rule(others);
    };
    const auto found = towards(0.5 * eps(), {ellipse()});
    EXPECT_EQ(leftFree(found), (Ends{0}));
    expectNear(movedEnd(found, 1).point, {-4, 0}, "ellipse");
    EXPECT_TRUE(movedOnCarrier(found, 1));
    EXPECT_EQ(leftFree(towards(2 * eps(), {ellipse()})), (Ends{0, 1}));

    // With a segment through the same point, the vertex is their exact point.
    const auto three = towards(0.5 * eps(), {ellipse(), segment({-4, -1}, {-4, 1})});
    EXPECT_TRUE(sameExactPoint(movedEnd(three, 1).exact, exactPoint(at(-4, 0))));
    EXPECT_TRUE(touches(three, 1, 1));
    // With that segment farther, still within epsilon of the end but beyond
    // delta of the ellipse, the ellipse comes first.
    const double x = -4 + 0.4 * eps();
    const auto behind = towards(0.5 * eps(), {ellipse(), segment({x, -1}, {x, 1})});
    expectNear(movedEnd(behind, 1).point, {-4, 0}, "first");
    EXPECT_TRUE(touches(behind, 1, 1));
}

TEST_P(AnyBoundaryRule2, AHalfCircleReachesASpline) {
    // The circle of radius 2 from (2, 0) over (0, 2) to (-2, 0). The spline
    // passes below its two ends, half of epsilon away along the circle.
    const double y = -0.5 * eps();
    const auto found = rule({PolylineSegment{at(2, 0), at(-2, 0), 1}, polyline({{-3, y}, {3, y}})});
    EXPECT_EQ(leftFree(found), (Ends{2, 3}));
    expectNear(movedEnd(found, 0).point, {2, y}, "start");
    expectNear(movedEnd(found, 1).point, {-2, y}, "end");
    EXPECT_TRUE(movedOnCarrier(found, 1));
}

TEST_P(AnyBoundaryRule2, AFarFirstMeetingLeavesTheEndFree) {
    // The other curve passes half of epsilon above (0, 0) and comes down to the
    // line y = 0 only at (1, 0), a unit away.
    const double h = 0.5 * eps();
    const std::vector<Point2> slanted{{-3, 4 * h}, {5, -4 * h}};
    const std::vector<AnyCurve> withSpline{segment({-2, 0}, {0, 0}), polyline(slanted)};
    EXPECT_EQ(leftFree(rule(withSpline)), (Ends{0, 1, 2, 3}));
    const std::vector<AnyCurve> fromSpline{polyline({{-2, 0}, {0, 0}}),
                                           segment(slanted[0], slanted[1])};
    EXPECT_EQ(leftFree(rule(fromSpline)), (Ends{0, 1, 2, 3}));
}

TEST_P(AnyBoundaryRule2, AFarFirstMeetingOfSmallMagnitudeLeavesTheEndFree) {
    // The small curve crosses y = 0 at a, hundreds of times its own tolerance
    // from the end; the tall segment at b, within its own one, which is 2^10
    // times as large. The small curve is met first, so the end stays free. The
    // three points are farther apart than delta of the tall one, wide / 4.
    const double tall = eps() / robust::kRelativeTolerance * 0x1p10;
    const double wide = policy().epsilon(tall);
    const double a = 0.3125 * wide;
    const double b = 0.875 * wide;
    ASSERT_GT(a, 100 * eps());
    const Segment wall = segment({b, -tall}, {b, tall});
    const std::vector<AnyCurve> rays{segment({-1, 0}, {0, 0}), polyline({{-1, 0}, {0, 0}})};
    const std::vector<AnyCurve> small{Ellipse{at(1 + a, 0), {1, 0}, 0.5, 0, kFullTurn},
                                      polyline({{a, -1}, {a, 1}})};
    for (std::size_t r = 0; r < rays.size(); ++r) {
        const std::string where = "ray " + std::to_string(r);
        const auto alone = rule({rays[r], wall});
        EXPECT_FALSE(alone.leftFree(1)) << where;
        expectNear(movedEnd(alone, 1).point, {b, 0}, where);
        for (const AnyCurve& first : small) {
            const auto found = rule({rays[r], first, wall});
            EXPECT_TRUE(found.leftFree(1)) << where;
            EXPECT_TRUE(found.extensions.empty()) << where;
            EXPECT_TRUE(rule({wall, first, rays[r]}).leftFree(5)) << where;
        }
    }
    // A small plain curve in front of a wide spline, from a spline.
    const auto plain = rule({rays[1], segment({a, -1}, {a, 1}), polyline({{b, -tall}, {b, tall}})});
    EXPECT_TRUE(plain.leftFree(1));
}

TEST_P(AnyBoundaryRule2, AFlatEllipseComesBackNearItsEnd) {
    // Semi-axes 4 and b = epsilon / 3: the arc ends at (0, b), and the rest of
    // the ellipse turns at (-4, 0) and comes back at (0, -b). The spline crosses
    // only the lower side, near (0, -b), sqrt(5) b = 0.75 epsilon from the end.
    const double b = eps() / 3;
    const Ellipse flat{at(0, 0), {4, 0}, b / 4, 0, kPi / 2};
    const Spline roof = polyline({{-1, -1}, {0, 0}, {1, -1}});
    const auto found = rule({flat, roof});
    expectNear(movedEnd(found, 1).point, {-b, -b}, "the lower side");
    // A segment across the far turn is met first, much beyond epsilon.
    const auto crossed = rule({flat, roof, segment({-3, -1}, {-3, 1})});
    EXPECT_FALSE(crossed.moved[1].has_value());
    EXPECT_TRUE(crossed.leftFree(1));
}

// --- Step 4: the picked point -----------------------------------------------------------

TEST_P(AnyBoundaryRule2, ThePickedPointNearEachKindOfCurve) {
    const auto found =
        rule({segment({-16, -12}, {-12, -12}), ellipse(), polyline({{-8, 6}, {8, 6}})});
    EXPECT_EQ(nearest(found, {0, 2 + 0.5 * eps()}), 1U);
    EXPECT_EQ(nearest(found, {0, 2 - 0.5 * eps()}), 1U);
    EXPECT_EQ(nearest(found, {0, 2 + 2 * eps()}), std::nullopt);
    EXPECT_EQ(nearest(found, {1, 6 - 0.5 * eps()}), 2U);
    EXPECT_EQ(nearest(found, {1, 6 + 2 * eps()}), std::nullopt);
    EXPECT_EQ(nearest(found, {-14, -12 + 0.5 * eps()}), 0U);
    EXPECT_EQ(nearest(found, {0, 0}), std::nullopt);
}

TEST_P(AnyBoundaryRule2, ThePickedPointNearAnExtension) {
    // The point is half of epsilon below the segment y = 0, where the curve of
    // index 0 arrives with its extension: farther than epsilon from its end.
    const double gap = 0.75 * eps();
    const Segment base = segment({-6, 0}, {6, 0});
    const auto ray = rule({polyline({{4, 4}, {4, gap}}), base});
    EXPECT_EQ(nearest(ray, {4, -0.5 * eps()}), 0U);
    const auto arc = rule({ellipse(0.5 * gap, kPi / 2), base});
    EXPECT_EQ(nearest(arc, {4, -0.5 * eps()}), 0U);
    const auto line = rule({segment({0, 4}, {0, 2 + gap}), ellipse()});
    EXPECT_EQ(nearest(line, {0, 2 - 0.5 * eps()}), 0U);
    // A link counts as the lower of its two curves.
    const auto link = rule({segment({4, 4}, {4, gap}), polyline({{4, 0}, {4, -4}})});
    EXPECT_EQ(nearest(link, {4 + 0.5 * eps(), 0.5 * gap}), 0U);
}

INSTANTIATE_TEST_SUITE_P(Scales, AnyBoundaryRule2,
                         testing::Values(Scale{"millimetres", 0.001, 0.0},
                                         Scale{"kilometres", 1000.0, 0x1p20}),
                         [](const auto& tested) { return std::string(tested.param.name); });

// --- With the curves of curves.hpp alone ---------------------------------------------------

// A small deterministic generator (a linear congruential one).
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    // A double in [0, 1) with 30 random bits.
    double uniform() {
        m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<double>(m_state >> 34U) * 0x1p-30;
    }

private:
    std::uint64_t m_state;
};

// Curves on a small grid, whose ends miss it by 0, 0.5, 1 or 1.5 epsilon: many
// links and extensions, some just beyond the tolerance.
std::vector<Curve> drawing(Generator& random, double offset, double eps, std::size_t count) {
    const auto coordinate = [&] {
        const double grid = std::floor(random.uniform() * 9.0);
        const double miss = std::floor(random.uniform() * 4.0) * 0.5 * eps;
        return offset + grid + miss;
    };
    const auto point = [&] {
        const double x = coordinate();
        return Point2{x, coordinate()};
    };
    std::vector<Curve> curves;
    while (curves.size() < count) {
        const double kind = random.uniform();
        const Point2 from = point();
        const Point2 to = point();
        if (kind < 0.5) {
            curves.emplace_back(Segment{from, to});
        } else if (kind < 0.7) {
            curves.emplace_back(PolylineSegment{from, to, 2 * random.uniform() - 1});
        } else if (kind < 0.8) {
            curves.emplace_back(Circle{from, 1 + std::floor(random.uniform() * 3)});
        } else {
            const double start = std::floor(random.uniform() * 8) * kPi / 4;
            const double sweep = (1 + std::floor(random.uniform() * 8)) * kPi / 4;
            curves.emplace_back(Arc{from, 1 + std::floor(random.uniform() * 3), start, sweep});
        }
    }
    return curves;
}

// The rule of `any` is the one of `plain`, whose curve i is the input
// i + shift, on the first curves that are not ellipses or splines.
void expectSameRule(const AnyBoundaryRule& any, const BoundaryRule& plain, std::size_t shift,
                    const std::string& where) {
    std::vector<std::size_t> kept;
    for (std::size_t k = 0; k < any.curves.size(); ++k) {
        if (!any.curves[k].isNew()) {
            kept.push_back(k);
        }
    }
    ASSERT_EQ(kept.size(), plain.curves.size()) << where;
    for (std::size_t i = 0; i < kept.size(); ++i) {
        EXPECT_EQ(any.curves[kept[i]].input, plain.curves[i].input + shift) << where;
        for (const std::size_t side : {0U, 1U}) {
            const std::size_t a = 2 * kept[i] + side;
            const std::size_t p = 2 * i + side;
            EXPECT_EQ(any.freeEnd[a], plain.freeEnd[p]) << where;
            EXPECT_EQ(any.linked[a], plain.linked[p]) << where;
            EXPECT_EQ(any.leftFree(a), plain.leftFree(p)) << where;
            ASSERT_EQ(any.moved[a].has_value(), plain.moved[p].has_value()) << where;
            if (plain.moved[p]) {
                EXPECT_TRUE(sameExactPoint(movedEnd(any, a).exact, plain.moved[p])) << where;
            }
        }
    }
    ASSERT_EQ(any.links.size(), plain.links.size()) << where;
    for (std::size_t l = 0; l < plain.links.size(); ++l) {
        const RuleLink& a = any.links[l];
        const RuleLink& p = plain.links[l];
        EXPECT_EQ(a.fromEnd, 2 * kept[p.fromEnd / 2] + p.fromEnd % 2) << where;
        EXPECT_EQ(a.toEnd, 2 * kept[p.toEnd / 2] + p.toEnd % 2) << where;
        EXPECT_EQ(a.lowCurve, p.lowCurve + shift) << where;
        EXPECT_EQ(a.highCurve, p.highCurve + shift) << where;
        EXPECT_EQ(a.magnitude, p.magnitude) << where;
    }
    ASSERT_EQ(any.skipped.size(), plain.skipped.size()) << where;
    for (std::size_t s = 0; s < plain.skipped.size(); ++s) {
        EXPECT_EQ(any.skipped[s].index, plain.skipped[s].index + shift) << where;
        EXPECT_EQ(any.skipped[s].diagnosis.input, any.skipped[s].index + 1) << where;
        EXPECT_EQ(any.skipped[s].diagnosis.code, plain.skipped[s].diagnosis.code) << where;
    }
    EXPECT_TRUE(any.contacts.empty()) << where;
}

TEST(AnyBoundaryRulePlain, TheSameRuleWithAndWithoutAFarCurve) {
    const Spline farSpline{1, {0, 0, 1, 1}, {{0x1p28, 0x1p28}, {0x1p28 + 4, 0x1p28 + 2}}, {}};
    const Ellipse farEllipse{{-0x1p28, 0x1p28}, {4, 1}, 0.5, 0, 2};
    std::size_t links = 0;
    std::size_t moves = 0;
    for (const double offset : {0.0, 0x1p20}) {
        const auto policy = TolerancePolicy::forUnit(offset == 0.0 ? 0.001 : 1000.0).value();
        Generator random(7);
        for (std::size_t n = 0; n < 40; ++n) {
            const std::string where =
                "offset " + std::to_string(offset) + " n " + std::to_string(n);
            const auto curves = drawing(random, offset, policy.epsilon(offset + 9), 4 + n);
            const BoundaryRule plain = applyRule(curves, policy);
            links += plain.links.size();
            moves += static_cast<std::size_t>(std::ranges::count_if(
                plain.moved, [](const auto& moved) { return moved.has_value(); }));
            std::vector<AnyCurve> same;
            std::vector<AnyCurve> more{farSpline};
            for (const Curve& curve : curves) {
                same.push_back(toAnyCurve(curve));
                more.push_back(toAnyCurve(curve));
            }
            more.emplace_back(farEllipse);
            const auto alone = applyAnyRule(same, policy);
            const auto withFar = applyAnyRule(more, policy);
            expectSameRule(alone, plain, 0, where);
            expectSameRule(withFar, plain, 1, where + " with far curves");

            // Step 4, near the curves and away from them.
            const auto exact = arrangementCurves(plain, curves.size());
            const auto boxes = arrangementBoxes(plain, exact);
            for (std::size_t q = 0; q < 20; ++q) {
                const double eps = policy.epsilon(offset + 9);
                const Point2 picked{
                    offset + std::floor(random.uniform() * 9) + 2 * eps * random.uniform(),
                    offset + 9 * random.uniform()};
                const auto expected = nearestCurve(plain, exact, boxes, picked, policy);
                EXPECT_EQ(nearestAnyCurve(alone, picked, policy), expected) << where;
                const auto far = nearestAnyCurve(withFar, picked, policy);
                EXPECT_EQ(far, expected ? std::optional(*expected + 1) : std::nullopt) << where;
            }
        }
    }
    // The drawings do reach steps 2 and 3.
    EXPECT_GT(links, 100U);
    EXPECT_GT(moves, 10U);
}

TEST(AnyBoundaryRuleBorder, ARayCutAtTheBorderStillMeetsItsOwnSpline) {
    // The end side runs along +x up to e, 333 before the border, and the first
    // side stands 160 beyond it: epsilon is 1000, so the ray is cut at the border,
    // at the parameter 4.333, whose double is a little beyond it.
    const auto policy = TolerancePolicy::forUnit(1e-12).value();
    const double e = robust::kMaxCoordinate - 333;
    ASSERT_GT(policy.epsilon(e), 333.0);
    const Spline hook{1,
                      {0, 0, 1, 2, 3, 4, 4},
                      {{e + 160, -1000}, {e + 160, 1000}, {e - 1000, 1000}, {e - 1000, 0}, {e, 0}},
                      {}};
    const double delta = 2 * kRelativeSplineBand * robust::kMaxCoordinate;
    const auto expectRay = [&](const Spline& spline, std::size_t end, double sign, bool swapped) {
        const std::string where = "end " + std::to_string(end) + " sign " + std::to_string(sign) +
                                  (swapped ? " along y" : " along x");
        const auto found = applyAnyRule(std::vector<AnyCurve>{spline}, policy);
        EXPECT_FALSE(found.leftFree(end)) << where;
        EXPECT_TRUE(found.leftFree(1 - end)) << where;
        EXPECT_TRUE(touches(found, end, 0)) << where;
        const Point2 to = movedEnd(found, end).point;
        EXPECT_NEAR(swapped ? to.y : to.x, sign * (e + 160), delta) << where;
        EXPECT_NEAR(swapped ? to.x : to.y, 0.0, delta) << where;
    };
    // At the four borders, from the end and, run backward, from the start.
    for (const bool swapped : {false, true}) {
        for (const double sign : {1.0, -1.0}) {
            Spline turned = hook;
            for (Point2& p : turned.controlPoints) {
                p = swapped ? Point2{p.y, sign * p.x} : Point2{sign * p.x, p.y};
            }
            expectRay(turned, 1, sign, swapped);
            std::ranges::reverse(turned.controlPoints);
            expectRay(turned, 0, sign, swapped);
        }
    }
}

// A spline turned around the origin by quarters, which keep the doubles.
Spline quarterTurned(Spline spline, int quarters) {
    for (Point2& p : spline.controlPoints) {
        for (int i = 0; i < quarters; ++i) {
            p = Point2{-p.y, p.x};
        }
    }
    return spline;
}

// A far wall enlarges the window of the search of step 3, not the band of a
// meeting before it (any_region.hpp, "Bands"; #506). The waves below cross the
// ray of an open spline by 4e-12: seventy times their delta, but about a tenth of
// the one of a ray as long as the window, 600. In four directions.
class AnyBoundaryRuleWideWindow : public testing::TestWithParam<int> {
protected:
    static constexpr double kHeight = 4e-12;
    static constexpr double kTall = 0x1.ep49;

    [[nodiscard]] static TolerancePolicy policy() {
        return TolerancePolicy::forUnit(1000.0).value();
    }

    // The wall at x = 220, as a segment and as a spline.
    [[nodiscard]] static std::vector<AnyCurve> walls() {
        const Spline wall =
            quarterTurned({1, {0, 0, 1, 1}, {{220, -kTall}, {220, kTall}}, {}}, GetParam());
        return {Segment{wall.controlPoints[0], wall.controlPoints[1]}, wall};
    }
};

TEST_P(AnyBoundaryRuleWideWindow, AShallowSplineIsStillMetFirst) {
    // The parabola crosses the ray at 0.5 -+ sqrt(1/32), the polyline at 0.375
    // and 0.625: much beyond their epsilon, so the end stays free.
    const std::vector<Spline> waves{
        {2, {0, 0, 0, 1, 1, 1}, {{0.25, kHeight}, {0.5, -3 * kHeight}, {0.75, kHeight}}, {}},
        {1, {0, 0, 1, 2, 2}, {{0.25, kHeight}, {0.5, -kHeight}, {0.75, kHeight}}, {}}};
    // The ray leaves from the end 1 and, run backward, from the end 0.
    const std::vector<Spline> sides{{1, {0, 0, 1, 1}, {{0, 0}, {-1, 0}}, {}},
                                    {1, {0, 0, 1, 1}, {{-1, 0}, {0, 0}}, {}}};
    ASSERT_GT(policy().epsilon(kTall), 220.0);
    for (const AnyCurve& wall : walls()) {
        for (std::size_t end = 0; end < sides.size(); ++end) {
            const Spline side = quarterTurned(sides[end], GetParam());
            const auto alone = applyAnyRule(std::vector<AnyCurve>{side, wall}, policy());
            EXPECT_TRUE(alone.moved[end].has_value()) << end;
            for (const Spline& wave : waves) {
                const Spline first = quarterTurned(wave, GetParam());
                const auto found = applyAnyRule(std::vector<AnyCurve>{side, first, wall}, policy());
                EXPECT_TRUE(found.leftFree(end)) << end << " degree " << wave.degree;
                const auto last = applyAnyRule(std::vector<AnyCurve>{wall, first, side}, policy());
                EXPECT_TRUE(last.leftFree(4 + end)) << end << " degree " << wave.degree;
            }
        }
    }
}

TEST_P(AnyBoundaryRuleWideWindow, AShallowPartOfTheSplineItselfIsStillMetFirst) {
    // The spline starts with the wave and goes around to its end side.
    const Spline spline = quarterTurned(
        {1,
         {0, 0, 1, 2, 3, 4, 5, 6, 6},
         {{0.25, kHeight}, {0.5, -kHeight}, {0.75, kHeight}, {0.75, 1}, {-1, 1}, {-1, 0}, {0, 0}},
         {}},
        GetParam());
    for (const AnyCurve& wall : walls()) {
        EXPECT_TRUE(applyAnyRule(std::vector<AnyCurve>{spline, wall}, policy()).leftFree(1));
    }
}

INSTANTIATE_TEST_SUITE_P(Quarters, AnyBoundaryRuleWideWindow, testing::Values(0, 1, 2, 3));

TEST(AnyBoundaryRulePlain, AThousandCurvesTakeTheTimeOfAClick) {
    // 2 300 segments of a grid and 100 curves among them: ellipses and wavy
    // splines, closed and open.
    const auto policy = TolerancePolicy::forUnit(0.001).value();
    std::vector<AnyCurve> curves;
    for (std::size_t i = 0; i < 2300; ++i) {
        const std::size_t row = i / 50;
        const auto x = static_cast<double>(i % 50);
        const auto y = static_cast<double>(row);
        curves.emplace_back(Segment{{x, y}, {x + 1, y + (i % 2 == 0 ? 0.0 : 0.25)}});
    }
    for (std::size_t i = 0; i < 100; ++i) {
        const double x = 2.3 + 4.5 * static_cast<double>(i % 10);
        const std::size_t row = i / 10;
        const double y = 2.1 + 4.1 * static_cast<double>(row);
        if (i % 2 == 0) {
            curves.emplace_back(Ellipse{{x, y}, {2, 1}, 0.4, 0, i % 4 == 0 ? kFullTurn : 4.0});
        } else {
            curves.emplace_back(Spline{3,
                                       {0, 0, 0, 0, 1, 2, 3, 3, 3, 3},
                                       {{x, y},
                                        {x + 1, y + 2},
                                        {x + 2, y - 2},
                                        {x + 3, y + 2},
                                        {x + 4, y},
                                        {x + 2, y + 3}},
                                       {}});
        }
    }
    const auto before = std::chrono::steady_clock::now();
    const auto found = applyAnyRule(curves, policy);
    const auto after = std::chrono::steady_clock::now();
    RecordProperty(
        "milliseconds",
        std::to_string(std::chrono::duration<double, std::milli>(after - before).count()));
    EXPECT_EQ(found.curves.size(), curves.size());
    EXPECT_LT(after - before, kTimeLimit);
}

TEST(AnyBoundaryRulePlain, EqualSplinesEnd) {
    // The same wavy spline ten times, each end on all the others.
    const auto policy = TolerancePolicy::forUnit(0.001).value();
    const Spline wave{
        3, {0, 0, 0, 0, 1, 2, 3, 3, 3, 3}, {{0, 0}, {1, 2}, {2, -2}, {3, 2}, {4, 0}, {2, 3}}, {}};
    const std::vector<AnyCurve> curves(10, AnyCurve{wave});
    const auto before = std::chrono::steady_clock::now();
    const auto found = applyAnyRule(curves, policy);
    EXPECT_LT(std::chrono::steady_clock::now() - before, kTimeLimit);
    EXPECT_TRUE(leftFree(found).empty());
    EXPECT_EQ(found.contacts.size(), 20U * 9U);
    EXPECT_TRUE(found.links.empty());
}

}  // namespace
}  // namespace solid_space::geom2d::detail

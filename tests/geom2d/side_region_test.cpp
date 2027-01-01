// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of the index of the sides of a region (side_region.hpp; stage 0.5,
// package PS12): which sides a question visits, in which order, and what the box
// of a side answers for.

#include "side_region.hpp"

#include "solid_space/robust/point.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::Box;
using detail::LineMeaning;
using detail::LoopSides;
using detail::SideRef;
using detail::SideRegion;
using detail::SplineArc;

std::vector<LoopSides> sidesOf(const std::vector<AnyLoop>& loops) {
    std::vector<LoopSides> result;
    for (std::size_t i = 0; i < loops.size(); ++i) {
        result.push_back(detail::checkedLoopSides(loops[i], i).value());
    }
    return result;
}

CurveLoop polygon(const std::vector<Point2>& corners) {
    CurveLoop loop;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        loop.pieces.push_back({Segment{corners[i], corners[(i + 1) % corners.size()]}, false});
    }
    return loop;
}

// The quadratic over [0, 2] with a knot at 1: two arcs.
Spline twoArcs(Point2 at) {
    Spline spline;
    spline.degree = 2;
    spline.knots = {0, 0, 0, 1, 2, 2, 2};
    spline.controlPoints = {at, {at.x + 1, at.y + 3}, {at.x + 3, at.y + 3}, {at.x + 4, at.y}};
    return spline;
}

CurveLoop single(AnyCurve curve) {
    CurveLoop loop;
    loop.pieces.push_back({std::move(curve), false});
    return loop;
}

// Exact: the control point is in homogeneous coordinates.
bool isAt(const detail::ExactControl& control, Point2 place) {
    detail::ExactPoint point;
    point.rational = {control.x, control.y};
    point.weight = control.w;
    return samePoint(point, detail::exactPoint(place));
}

std::vector<SideRef> visited(const SideRegion& region, const LineMeaning& line) {
    std::vector<SideRef> result;
    region.visit([&line](const Box& box) { return !isApart(line, box); },
                 [&result](SideRef ref, std::span<const SplineArc>) { result.push_back(ref); });
    return result;
}

TEST(SideRegion, EverySideInOrderWithItsArcs) {
    // Five sides, so the tree has empty leaves: a triangle, a spline and its
    // joint.
    const auto loops = sidesOf({polygon({{0, 0}, {4, 0}, {0, 4}}), single(twoArcs({10, 0}))});
    const SideRegion region(loops);
    EXPECT_EQ(region.loops().size(), 2U);
    std::vector<std::pair<SideRef, std::size_t>> found;
    region.visit([](const Box&) { return true; },
                 [&found](SideRef ref, std::span<const SplineArc> arcs) {
                     found.emplace_back(ref, arcs.size());
                 });
    const std::vector<std::pair<SideRef, std::size_t>> expected{
        {{0, 0}, 0}, {{0, 1}, 0}, {{0, 2}, 0}, {{1, 0}, 2}, {{1, 1}, 0}};
    EXPECT_EQ(found, expected);
    EXPECT_EQ(&region.side({1, 1}), &loops[1].sides[1]);
    // Two equal loops are both visited.
    const auto twice =
        sidesOf({polygon({{0, 0}, {4, 0}, {0, 4}}), polygon({{0, 0}, {4, 0}, {0, 4}})});
    EXPECT_EQ(visited(SideRegion(twice), {{2, -1}, {2, 9}}),
              (std::vector<SideRef>{{0, 0}, {0, 1}, {1, 0}, {1, 1}}));
}

TEST(SideRegion, TheArcsOfEachSide) {
    // Splines with two arcs each: the ends of the arcs, exact, say which spline
    // they are of and in which order. Each one from `at` has its knot at the
    // middle of its inner control points, at + (2, 3). The first two share a
    // loop, the second one run back by it; the third one is a loop with its
    // joint, and its arcs, which go towards -x, are stored back.
    CurveLoop pair;
    pair.pieces.push_back({twoArcs({0, 0}), false});
    pair.pieces.push_back({twoArcs({0, -20}), true});
    Spline leftwards = twoArcs({20, 0});
    std::ranges::reverse(leftwards.controlPoints);
    const auto loops =
        sidesOf({pair, polygon({{40, 0}, {44, 0}, {40, 4}}), single(std::move(leftwards))});
    const SideRegion region(loops);
    using Ends = std::vector<Point2>;
    // By the left end of the spline: in the order of its parameter, which a loop
    // that runs it back does not change.
    const auto expectedOf = [&](SideRef ref) -> Ends {
        const auto& curve = region.side(ref).curve;
        const auto* spline = curve ? std::get_if<Spline>(&*curve) : nullptr;
        if (spline == nullptr) {
            return {};
        }
        if (ref.loop == 2) {
            return {{24, 0}, {22, 3}, {22, 3}, {20, 0}};
        }
        const double y = spline->controlPoints.front().y;
        return {{0, y}, {2, y + 3}, {2, y + 3}, {4, y}};
    };
    const auto check = [&](const auto& wanted) {
        std::size_t splines = 0;
        region.visit(wanted, [&](SideRef ref, std::span<const SplineArc> arcs) {
            const auto expected = expectedOf(ref);
            ASSERT_EQ(2 * arcs.size(), expected.size()) << ref.loop << ' ' << ref.side;
            for (std::size_t i = 0; i < arcs.size(); ++i) {
                const auto& arc = arcs[i];
                const auto& start = arc.backward ? arc.controls.back() : arc.controls.front();
                const auto& end = arc.backward ? arc.controls.front() : arc.controls.back();
                EXPECT_TRUE(isAt(start, expected[2 * i])) << ref.loop << ' ' << ref.side << i;
                EXPECT_TRUE(isAt(end, expected[(2 * i) + 1])) << ref.loop << ' ' << ref.side << i;
            }
            splines += arcs.empty() ? 0U : 1U;
        });
        return splines;
    };
    EXPECT_EQ(check([](const Box&) { return true; }), 3U);
    // Only some of the sides: those that y = -18 and x = 21 meet.
    const auto meeting = [](const LineMeaning& line) {
        return [line](const Box& box) {
            return !isApart(line, box);
        };
    };
    EXPECT_EQ(check(meeting({{0, -18}, {1, -18}})), 1U);
    EXPECT_EQ(check(meeting({{21, 0}, {21, 1}})), 1U);
}

TEST(SideRegion, WithoutSides) {
    const SideRegion region(std::span<const LoopSides>{});
    EXPECT_TRUE(visited(region, {{0, 0}, {1, 0}}).empty());
}

TEST(SideRegion, VisitsWhatTheBoxesSay) {
    // Against the boxes one by one, over a fan of lines.
    std::vector<AnyLoop> loops;
    for (int i = 0; i < 7; ++i) {
        const double x = (i % 3) * 9.0;
        const double y = i * 4.0;
        loops.emplace_back(polygon({{x, y}, {x + 5, y + 1}, {x + 2, y + 6}}));
        loops.emplace_back(single(twoArcs({x + 3, y - 2})));
        loops.emplace_back(Circle{{x - 4, y}, 1.5});
    }
    const auto sides = sidesOf(loops);
    const SideRegion region(sides);
    std::size_t skipped = 0;
    for (int k = 0; k < 60; ++k) {
        const LineMeaning line{{-20.0 + k, -9}, {40.0 - (1.5 * k), 35}};
        std::vector<SideRef> expected;
        for (std::size_t loop = 0; loop < sides.size(); ++loop) {
            for (std::size_t side = 0; side < sides[loop].sides.size(); ++side) {
                if (isApart(line, sides[loop].sides[side].box)) {
                    ++skipped;
                } else {
                    expected.push_back({loop, side});
                }
            }
        }
        EXPECT_EQ(visited(region, line), expected) << k;
    }
    EXPECT_GT(skipped, 500U);
}

TEST(SideRegion, BoxesBesideALine) {
    const Box box{1, 1, 3, 2};
    EXPECT_TRUE(isApart({{0, 0}, {1, 0}}, box));
    EXPECT_TRUE(isApart({{1, 0}, {0, 0}}, box));
    EXPECT_TRUE(isApart({{0, 3}, {1, 3}}, box));
    // Through it, along an edge, and through one corner only.
    EXPECT_FALSE(isApart({{0, 0}, {2, 2}}, box));
    EXPECT_FALSE(isApart({{0, 2}, {1, 2}}, box));
    EXPECT_FALSE(isApart({{0, 2}, {1, 1}}, box));
    // A box that is a point.
    EXPECT_FALSE(isApart({{0, 0}, {1, 1}}, Box{7, 7, 7, 7}));
    EXPECT_TRUE(isApart({{0, 0}, {1, 1}}, Box{7, 6, 7, 6}));
}

TEST(SideRegion, AtTheEndOfTheDomain) {
    // The boxes of the circle and of the spline are rounded outwards, so those
    // of the sides at the border go beyond the domain; the predicates refuse
    // such points in debug.
    constexpr double kFar = robust::kMaxCoordinate;
    const auto loops =
        sidesOf({single(twoArcs({kFar - 4, kFar - 3})), Circle{{kFar - 8, -kFar + 8}, 8},
                 polygon({{kFar, kFar}, {-kFar, kFar}, {-kFar, -kFar}})});
    const SideRegion region(loops);
    bool beyond = false;
    region.visit([](const Box&) { return true; },
                 [&](SideRef ref, std::span<const SplineArc>) {
                     beyond = beyond || region.side(ref).box.maxX > kFar;
                 });
    EXPECT_TRUE(beyond);
    // The border x = 2^50 touches the spline at its end, the circle, and the
    // polygon at a corner; the upright line 17 before it only crosses the
    // polygon.
    const auto border = visited(region, {{kFar, -kFar}, {kFar, kFar}});
    EXPECT_EQ(border.front(), (SideRef{0, 0}));
    EXPECT_NE(std::ranges::find(border, SideRef{1, 0}), border.end());
    for (const auto ref : visited(region, {{kFar - 17, -kFar}, {kFar - 17, kFar}})) {
        EXPECT_EQ(ref.loop, 2U);
    }
}

}  // namespace
}  // namespace solid_space::geom2d

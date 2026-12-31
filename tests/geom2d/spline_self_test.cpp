// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// A spline with itself: monotone stretches, self-meetings and stretches run
// more than once (spline_self.hpp). The expected parameters are worked out by
// hand, or from the equation written next to the curve, never by the code under
// test. The properties at the end run on curves generated with a fixed seed.

#include "spline_self.hpp"

#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "spline_meaning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <numbers>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::kMaxSplineWeightRatio;
using solid_space::geom2d::kRelativeSplineBand;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;
using solid_space::geom2d::detail::checkedSpline;
using solid_space::geom2d::detail::derivativesAt;
using solid_space::geom2d::detail::MonotoneStretch;
using solid_space::geom2d::detail::monotoneStretches;
using solid_space::geom2d::detail::RepeatedStretch;
using solid_space::geom2d::detail::roundedPointAt;
using solid_space::geom2d::detail::SelfMeeting;
using solid_space::geom2d::detail::SelfMeetingKind;
using solid_space::geom2d::detail::SelfPart;
using solid_space::geom2d::detail::SelfRays;
using solid_space::geom2d::detail::SpanSide;
using solid_space::geom2d::detail::SplineMeaning;
using solid_space::geom2d::detail::SplineSelf;
using solid_space::geom2d::detail::splineSelf;
using solid_space::geom2d::detail::Traversal;

// The time of a click for one call, as in spline_pairs_near_test.cpp: 2 s in
// Release; much more in Debug, where the CI also adds the sanitizers.
#ifdef NDEBUG
constexpr auto kTimeLimit = std::chrono::seconds(2);
#else
constexpr auto kTimeLimit = std::chrono::seconds(60);
#endif
// Where the outcome matters and not the time: some curves take half a second or
// have thousands of sides, too near the limit for a slow computer.
constexpr auto kLongLimit = 5 * kTimeLimit;

// --- The curves -------------------------------------------------------------

Spline spline(int degree, std::vector<double> knots, std::vector<Point2> points,
              std::vector<double> weights = {}) {
    Spline s;
    s.degree = degree;
    s.knots = std::move(knots);
    s.controlPoints = std::move(points);
    s.weights = std::move(weights);
    return s;
}

// Clamped knots with the inner ones at 1, 2, ...
std::vector<double> clampedKnots(int degree, std::size_t points) {
    const auto p = static_cast<std::size_t>(degree);
    std::vector<double> knots(p + 1, 0.0);
    for (std::size_t i = 1; i < points - p; ++i) {
        knots.push_back(static_cast<double>(i));
    }
    knots.insert(knots.end(), p + 1, static_cast<double>(points - p));
    return knots;
}

Spline clamped(int degree, std::vector<Point2> points, std::vector<double> weights = {}) {
    std::vector<double> knots = clampedKnots(degree, points.size());
    return spline(degree, std::move(knots), std::move(points), std::move(weights));
}

// The vertex i is at the parameter i.
Spline polyline(std::vector<Point2> points) {
    return clamped(1, std::move(points));
}

// Control points and weights there and back: the curve retraces itself.
Spline thereAndBack(int degree, std::vector<Point2> points) {
    for (std::size_t i = points.size() - 1; i-- > 0;) {
        points.push_back(points[i]);
    }
    return clamped(degree, std::move(points));
}

// The same curve run the other way: the parameter u becomes -u.
Spline reversed(const Spline& s) {
    Spline r;
    r.degree = s.degree;
    for (std::size_t i = s.knots.size(); i-- > 0;) {
        r.knots.push_back(-s.knots[i]);
    }
    r.controlPoints.assign(s.controlPoints.rbegin(), s.controlPoints.rend());
    r.weights.assign(s.weights.rbegin(), s.weights.rend());
    return r;
}

// x = t^2 - e, y = t (t^2 - e) for t in [-1, 1]: it crosses itself at the
// origin for t = -sqrt(e) and t = sqrt(e).
Spline smallLoop(double e) {
    return spline(3, {-1.0, -1.0, -1.0, -1.0, 1.0, 1.0, 1.0, 1.0},
                  {{1.0 - e, e - 1.0},
                   {-1.0 / 3.0 - e, 1.0 + e / 3.0},
                   {-1.0 / 3.0 - e, -1.0 - e / 3.0},
                   {1.0 - e, 1.0 - e}});
}

// The unit circle run for the given number of quarters, one unit of the
// parameter each.
Spline circle(int quarters) {
    const std::vector<Point2> corner{{1.0, 0.0},  {1.0, 1.0},   {0.0, 1.0},  {-1.0, 1.0},
                                     {-1.0, 0.0}, {-1.0, -1.0}, {0.0, -1.0}, {1.0, -1.0}};
    const double side = std::sqrt(0.5);
    std::vector<double> knots{0.0};
    std::vector<Point2> points;
    std::vector<double> weights;
    for (int i = 0; i <= 2 * quarters; ++i) {
        points.push_back(corner.at(static_cast<std::size_t>(i % 8)));
        weights.push_back(i % 2 == 0 ? 1.0 : side);
    }
    for (int i = 0; i <= quarters; ++i) {
        knots.insert(knots.end(), 2, static_cast<double>(i));
    }
    knots.push_back(static_cast<double>(quarters));
    return spline(2, std::move(knots), std::move(points), std::move(weights));
}

// Out along the parabola y = 20 t (1 - t), x = 10 t (t in [0, 1]), around, and
// back along the same parabola lowered by d (t = 3 - u).
Spline nearBranches(double d) {
    return spline(2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 3.0},
                  {{0.0, 0.0},
                   {5.0, 10.0},
                   {10.0, 0.0},
                   {12.0, -4.0},
                   {10.0, -d},
                   {5.0, 10.0 - d},
                   {0.0, -d}});
}

// The same parabola, whose top is (5, 5) at u = 0.5, then back along the line
// y = 5 + d, x = 10 (3 - u).
Spline tangency(double d) {
    return spline(2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 3.0},
                  {{0.0, 0.0},
                   {5.0, 10.0},
                   {10.0, 0.0},
                   {12.0, 3.0},
                   {10.0, 5.0 + d},
                   {5.0, 5.0 + d},
                   {0.0, 5.0 + d}});
}

// --- Running and checking ---------------------------------------------------

SplineMeaning meaningOf(const Spline& s) {
    auto checked = checkedSpline(s, 0);
    EXPECT_TRUE(checked.hasValue());
    return checked.value();
}

// Runs one call under the time limit: past it, the guard ends the test process
// with a failure, because a hung call cannot be interrupted.
SplineSelf guarded(const std::string& name, const Spline& s, const SelfRays& rays = {},
                   std::chrono::seconds limit = kTimeLimit) {
    const SplineMeaning meaning = meaningOf(s);
    std::mutex mutex;
    std::condition_variable condition;
    bool done = false;
    std::thread guard([&] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!condition.wait_for(lock, limit, [&done] { return done; })) {
            (void)std::fprintf(stderr, "splineSelf() beyond the time limit: %s\n", name.c_str());
            (void)std::fflush(stderr);
            std::_Exit(EXIT_FAILURE);
        }
    });
    SplineSelf result = splineSelf(meaning, rays);
    {
        const std::scoped_lock lock(mutex);
        done = true;
    }
    condition.notify_one();
    guard.join();
    return result;
}

struct Expected {
    SelfMeetingKind kind = SelfMeetingKind::crossing;
    double u = 0.0;
    double v = 0.0;
};

Expected crossing(double u, double v) {
    return {.kind = SelfMeetingKind::crossing, .u = u, .v = v};
}

Expected contact(double u, double v) {
    return {.kind = SelfMeetingKind::contact, .u = u, .v = v};
}

void expectMeetings(const SplineSelf& self, const std::vector<Expected>& expected,
                    double tolerance = 1e-12) {
    ASSERT_EQ(self.meetings.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE("meeting " + std::to_string(i));
        const SelfMeeting& m = self.meetings[i];
        EXPECT_EQ(m.kind, expected[i].kind);
        EXPECT_NEAR(m.u, expected[i].u, tolerance);
        EXPECT_NEAR(m.v, expected[i].v, tolerance);
        EXPECT_LT(m.u, m.v);
        // The box holds the exact parameters: the expected ones are doubles
        // rounded once or twice, so a few units in the last place are allowed.
        const double slack = 4.0 * 0x1p-52 * std::max(std::fabs(m.u), std::fabs(m.v));
        EXPECT_LE(m.first.lower, expected[i].u + slack);
        EXPECT_GE(m.first.upper, expected[i].u - slack);
        EXPECT_LE(m.second.lower, expected[i].v + slack);
        EXPECT_GE(m.second.upper, expected[i].v - slack);
    }
}

// Regular crossings, each the only solution in a small box.
void expectCertified(const SplineSelf& self) {
    for (const SelfMeeting& m : self.meetings) {
        EXPECT_EQ(m.kind, SelfMeetingKind::crossing);
        EXPECT_TRUE(m.certified);
        EXPECT_LT(m.first.upper - m.first.lower, 1e-6);
        EXPECT_LT(m.second.upper - m.second.lower, 1e-6);
    }
}

void expectRepeated(const SplineSelf& self, const std::vector<std::vector<Traversal>>& expected,
                    double tolerance = 1e-9) {
    ASSERT_EQ(self.repeated.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const std::vector<Traversal>& found = self.repeated[i].traversals;
        ASSERT_EQ(found.size(), expected[i].size());
        for (std::size_t j = 0; j < found.size(); ++j) {
            SCOPED_TRACE("stretch " + std::to_string(i) + ", traversal " + std::to_string(j));
            EXPECT_NEAR(found[j].from, expected[i][j].from, tolerance);
            EXPECT_NEAR(found[j].to, expected[i][j].to, tolerance);
            EXPECT_EQ(found[j].reversed, expected[i][j].reversed);
        }
    }
}

void expectNothing(const std::string& name, const Spline& s, const SelfRays& rays = {}) {
    SCOPED_TRACE(name);
    const SplineSelf self = guarded(name, s, rays);
    EXPECT_TRUE(self.meetings.empty());
    EXPECT_TRUE(self.repeated.empty());
}

Traversal along(double from, double to) {
    return {.from = from, .to = to, .reversed = false};
}

Traversal against(double from, double to) {
    return {.from = from, .to = to, .reversed = true};
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// --- Monotone stretches -----------------------------------------------------

TEST(SplineSelfTest, StretchesAreCutAtTheKnotsAndWhereACoordinateTurns) {
    // x = 9 t - 24 t^2 + 16 t^3 turns where 48 t^2 - 48 t + 9 = 0: t = 1/4 and
    // t = 3/4; y = 6 t (1 - t) turns at t = 1/2.
    const Spline s = clamped(3, {{0.0, 0.0}, {3.0, 2.0}, {-2.0, 2.0}, {1.0, 0.0}});
    const std::vector<MonotoneStretch> stretches = monotoneStretches(meaningOf(s));
    ASSERT_EQ(stretches.size(), 4U);
    const std::vector<double> cuts{0.0, 0.25, 0.5, 0.75, 1.0};
    const std::vector<int> alongX{1, -1, -1, 1};
    const std::vector<int> alongY{1, 1, -1, -1};
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(stretches[i].part, SelfPart::curve);
        EXPECT_NEAR(stretches[i].from, cuts[i], 1e-14);
        EXPECT_NEAR(stretches[i].to, cuts[i + 1], 1e-14);
        EXPECT_LE(stretches[i].end.lower, cuts[i + 1]);
        EXPECT_GE(stretches[i].end.upper, cuts[i + 1]);
        EXPECT_LT(stretches[i].end.upper - stretches[i].end.lower, 1e-12);
        EXPECT_EQ(stretches[i].alongX, alongX[i]);
        EXPECT_EQ(stretches[i].alongY, alongY[i]);
        EXPECT_FALSE(stretches[i].constant);
    }
}

TEST(SplineSelfTest, StretchesOfTheRaysAndStationaryStretches) {
    // A stop of one unit of the parameter at (2, 0), and the two rays.
    const Spline s = polyline({{0.0, 0.0}, {2.0, 0.0}, {2.0, 0.0}, {4.0, 3.0}});
    const std::vector<MonotoneStretch> stretches =
        monotoneStretches(meaningOf(s), {.start = -2.0, .end = 5.0});
    ASSERT_EQ(stretches.size(), 5U);
    const std::vector<double> cuts{-2.0, 0.0, 1.0, 2.0, 3.0, 5.0};
    const std::vector<int> alongX{1, 1, 0, 1, 1};
    const std::vector<int> alongY{0, 0, 0, 1, 1};
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(stretches[i].from, cuts[i]);
        EXPECT_EQ(stretches[i].to, cuts[i + 1]);
        EXPECT_EQ(stretches[i].alongX, alongX[i]);
        EXPECT_EQ(stretches[i].alongY, alongY[i]);
        EXPECT_EQ(stretches[i].constant, i == 2);
    }
    EXPECT_EQ(stretches.front().part, SelfPart::startRay);
    EXPECT_EQ(stretches[1].part, SelfPart::curve);
    EXPECT_EQ(stretches.back().part, SelfPart::endRay);
}

// --- Crossings --------------------------------------------------------------

TEST(SplineSelfTest, AnEightCrossesItself) {
    // The polyline of #508.
    const Spline eight =
        polyline({{-2.0, -1.0}, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, {-2.0, -1.0}});
    const SplineSelf self = guarded("eight", eight);
    EXPECT_EQ(self.delta, 2.0 * kRelativeSplineBand);
    expectMeetings(self, {crossing(0.5, 2.5)});
    expectCertified(self);
    EXPECT_TRUE(self.repeated.empty());

    // The same eight from its crossing: the start and the end are one passage.
    const SplineSelf shifted = guarded(
        "eight from its crossing",
        polyline({{0.0, 0.0}, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, {-2.0, -1.0}, {0.0, 0.0}}));
    expectMeetings(shifted, {crossing(0.0, 2.5)});
    EXPECT_TRUE(shifted.repeated.empty());
}

TEST(SplineSelfTest, ACubicEightCrossesItself) {
    // Two cubic lobes, from the origin to the origin. The tangents there are
    // (1, 1) and (1, -1) on both sides, so the branches cross.
    const SplineSelf atStart =
        guarded("cubic eight", spline(3, {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 2.0},
                                      {{0.0, 0.0},
                                       {4.0, 4.0},
                                       {4.0, -4.0},
                                       {0.0, 0.0},
                                       {-4.0, 4.0},
                                       {-4.0, -4.0},
                                       {0.0, 0.0}}));
    expectMeetings(atStart, {crossing(0.0, 1.0)});
    EXPECT_TRUE(atStart.repeated.empty());

    // The same shape from the tip of a lobe.
    const SplineSelf fromLobe =
        guarded("cubic eight from a lobe",
                spline(3, {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 3.0, 3.0, 3.0, 3.0},
                       {{3.0, 0.0},
                        {3.0, -1.0},
                        {2.0, -2.0},
                        {0.0, 0.0},
                        {-4.0, 4.0},
                        {-4.0, -4.0},
                        {0.0, 0.0},
                        {2.0, 2.0},
                        {3.0, 1.0},
                        {3.0, 0.0}}));
    expectMeetings(fromLobe, {crossing(1.0, 2.0)});
    EXPECT_TRUE(fromLobe.repeated.empty());
}

TEST(SplineSelfTest, ACubicLoopCrossesItself) {
    // By symmetry the crossing has v = 1 - u and x = 1/2: with s = u - 1/2,
    // 16 s^3 - 3 s = 0, so s = -sqrt(3) / 4.
    const SplineSelf self =
        guarded("cubic loop", clamped(3, {{0.0, 0.0}, {3.0, 2.0}, {-2.0, 2.0}, {1.0, 0.0}}));
    const double u = (2.0 - std::numbers::sqrt3) / 4.0;
    expectMeetings(self, {crossing(u, 1.0 - u)});
    expectCertified(self);
    EXPECT_TRUE(self.repeated.empty());
}

TEST(SplineSelfTest, ASmallLoopCrossesItself) {
    for (const double e : {1e-2, 1e-4, 1e-6}) {
        SCOPED_TRACE(e);
        const SplineSelf self = guarded("small loop", smallLoop(e));
        ASSERT_EQ(self.meetings.size(), 1U);
        // The rounded control points move the crossing by a few roundings of
        // the coordinates divided by the speed, about sqrt(e).
        const double tolerance = 1e-14 / std::sqrt(e);
        EXPECT_NEAR(self.meetings[0].u, -std::sqrt(e), tolerance);
        EXPECT_NEAR(self.meetings[0].v, std::sqrt(e), tolerance);
        expectCertified(self);
        EXPECT_TRUE(self.repeated.empty());
    }
    // Within the band the loop is a point of the curve.
    expectNothing("loop within the band", smallLoop(0x1p-50));
}

TEST(SplineSelfTest, ThreePassagesGiveThreePairs) {
    const SplineSelf self = guarded(
        "three passages",
        polyline({{-2.0, 0.0}, {2.0, 0.0}, {1.0, 2.0}, {-1.0, -2.0}, {1.0, -2.0}, {-1.0, 2.0}}));
    expectMeetings(self, {crossing(0.5, 2.5), crossing(0.5, 4.5), crossing(2.5, 4.5)});
    expectCertified(self);
}

TEST(SplineSelfTest, ABranchThroughAVertex) {
    // The eight with both branches divided exactly at the crossing.
    const SplineSelf vertices = guarded("eight with vertices", polyline({{-2.0, -1.0},
                                                                         {0.0, 0.0},
                                                                         {2.0, 1.0},
                                                                         {2.0, -1.0},
                                                                         {0.0, 0.0},
                                                                         {-2.0, 1.0},
                                                                         {-2.0, -1.0}}));
    expectMeetings(vertices, {crossing(1.0, 4.0)});

    // Two corners that touch with their tips, without crossing.
    const SplineSelf corners = guarded(
        "corners that touch",
        polyline({{-2.0, 1.0}, {0.0, 0.0}, {2.0, 1.0}, {2.0, -1.0}, {0.0, 0.0}, {-2.0, -1.0}}));
    expectMeetings(corners, {contact(1.0, 4.0)});

    // A branch that crosses the curve where it stands still (u in [1, 2]).
    const SplineSelf stop = guarded(
        "crossing at a stop",
        polyline(
            {{0.0, 0.0}, {2.0, 0.0}, {2.0, 0.0}, {4.0, 0.0}, {4.0, 4.0}, {2.0, 4.0}, {2.0, -4.0}}));
    ASSERT_EQ(stop.meetings.size(), 1U);
    EXPECT_EQ(stop.meetings[0].kind, SelfMeetingKind::crossing);
    EXPECT_GE(stop.meetings[0].u, 1.0);
    EXPECT_LE(stop.meetings[0].u, 2.0);
    EXPECT_NEAR(stop.meetings[0].v, 5.5, 1e-12);
}

TEST(SplineSelfTest, KnotsFarFromZero) {
    // The eight with the knots from 1e6: the parameters have a step of 2^-33.
    const Spline eight =
        spline(1, {1e6, 1e6, 1e6 + 1.0, 1e6 + 2.0, 1e6 + 3.0, 1e6 + 4.0, 1e6 + 4.0},
               {{-2.0, -1.0}, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, {-2.0, -1.0}});
    const SplineSelf self = guarded("eight, knots far from zero", eight);
    expectMeetings(self, {crossing(1e6 + 0.5, 1e6 + 2.5)}, 1e-9);
    EXPECT_TRUE(self.repeated.empty());
}

// --- Contacts ---------------------------------------------------------------

TEST(SplineSelfTest, AnEndOnTheCurveIsAContact) {
    // A 6: the last side ends on the second one, at half of it.
    const SplineSelf six = guarded(
        "six",
        polyline({{5.0, 0.0}, {0.0, 0.0}, {0.0, 10.0}, {10.0, 10.0}, {10.0, 5.0}, {0.0, 5.0}}));
    expectMeetings(six, {contact(1.5, 5.0)});
    EXPECT_EQ(six.meetings[0].v, 5.0);
    EXPECT_TRUE(six.repeated.empty());

    const SplineSelf onVertex = guarded("six on a vertex", polyline({{5.0, 0.0},
                                                                     {0.0, 0.0},
                                                                     {0.0, 5.0},
                                                                     {0.0, 10.0},
                                                                     {10.0, 10.0},
                                                                     {10.0, 5.0},
                                                                     {0.0, 5.0}}));
    expectMeetings(onVertex, {contact(2.0, 6.0)});
    EXPECT_TRUE(onVertex.repeated.empty());
}

TEST(SplineSelfTest, ASelfTangency) {
    const double delta = 12.0 * kRelativeSplineBand;
    const SplineSelf touching = guarded("tangency", tangency(0.0));
    EXPECT_EQ(touching.delta, delta);
    ASSERT_EQ(touching.meetings.size(), 1U);
    EXPECT_EQ(touching.meetings[0].kind, SelfMeetingKind::contact);
    // Within delta / 8 the branches run for sqrt(delta / 8 / 20) on each side.
    EXPECT_NEAR(touching.meetings[0].u, 0.5, 1e-7);
    EXPECT_NEAR(touching.meetings[0].v, 2.5, 1e-7);
    EXPECT_TRUE(touching.repeated.empty());

    expectNothing("tangency at 2 delta", tangency(2.0 * delta));
    expectNothing("tangency at 1e-6", tangency(1e-6));

    // The line lowered by 1e-6 cuts the top: 20 s^2 = 1e-6 with s = u - 1/2.
    const SplineSelf cutting = guarded("tangency that cuts", tangency(-1e-6));
    const double s = std::sqrt(1e-6 / 20.0);
    ASSERT_EQ(cutting.meetings.size(), 2U);
    EXPECT_NEAR(cutting.meetings[0].u, 0.5 - s, 1e-10);
    EXPECT_NEAR(cutting.meetings[0].v, 2.5 + s, 1e-10);
    EXPECT_NEAR(cutting.meetings[1].u, 0.5 + s, 1e-10);
    EXPECT_NEAR(cutting.meetings[1].v, 2.5 - s, 1e-10);
    expectCertified(cutting);
}

TEST(SplineSelfTest, NearBranchesDoNotMeet) {
    const double delta = 12.0 * kRelativeSplineBand;
    expectNothing("branches at 2 delta", nearBranches(2.0 * delta));
    expectNothing("branches at 1e-9", nearBranches(1e-9));
    expectNothing("branches at 1e-6", nearBranches(1e-6));
}

// --- What is not a meeting --------------------------------------------------

TEST(SplineSelfTest, WhatIsNotAMeeting) {
    expectNothing("drop", clamped(3, {{0.0, 0.0}, {4.0, 4.0}, {-4.0, 4.0}, {0.0, 0.0}}));
    expectNothing("circle", circle(4));
    expectNothing("corners", polyline({{0.0, 0.0}, {4.0, 0.0}, {0.1, 0.01}, {3.0, 3.0}}));
    expectNothing("sharp corner", polyline({{0.0, 0.0}, {4.0, 0.0}, {0.0, 1e-6}}));
    // Corners of 0.006 at the start of a closed curve: the sides stay within
    // delta / 8 of each other for about 20 delta, and are no repeated stretch.
    const Spline sharpStart = clamped(1,
                                      {{1.2890625, 4.7734375},
                                       {3.7255859375, 5.138671875},
                                       {7.9580078125, 1.0},
                                       {4.1943359375, 5.2255859375},
                                       {1.2890625, 4.7734375}},
                                      {4.0, 1.0, 4.0, 4.0, 4.0});
    expectNothing("sharp corner at the start", sharpStart);
    expectNothing("sharp corner at the start, reversed", reversed(sharpStart));
    // Knots repeated p times (a corner) and p + 1 times (between two equal
    // control points).
    expectNothing("repeated knots",
                  spline(2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 2.0, 3.0, 3.0, 3.0},
                         {{0.0, 0.0},
                          {1.0, 2.0},
                          {2.0, 0.0},
                          {3.0, 2.0},
                          {4.0, 0.0},
                          {4.0, 0.0},
                          {5.0, 1.0},
                          {6.0, 0.0}}));
    // A stationary stretch in the middle, at a smooth point and at a corner.
    expectNothing(
        "stop",
        spline(
            2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 3.0},
            {{0.0, 0.0}, {1.0, 0.0}, {2.0, 0.0}, {2.0, 0.0}, {2.0, 0.0}, {3.0, 1.0}, {4.0, 0.0}}));
    expectNothing("stop at a corner", polyline({{0.0, 0.0}, {2.0, 0.0}, {2.0, 0.0}, {0.0, 1.0}}));
    // C'(1/2) = 0: the curve turns back at a cusp.
    expectNothing("cusp", clamped(3, {{0.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {1.0, 0.0}}));
}

// --- Repeated stretches -----------------------------------------------------

TEST(SplineSelfTest, APolylineThatGoesBackOverItself) {
    // The polyline of #509: A B three times, then away.
    const SplineSelf self =
        guarded("polyline of 509",
                polyline({{0.0, 0.0}, {10.0, 0.0}, {0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}}));
    expectRepeated(self, {{along(0.0, 1.0), against(1.0, 2.0), along(2.0, 3.0)}}, 0.0);
    EXPECT_TRUE(self.meetings.empty());

    const SplineSelf half =
        guarded("half way back", polyline({{0.0, 0.0}, {10.0, 0.0}, {5.0, 0.0}}));
    expectRepeated(half, {{along(0.5, 1.0), against(1.0, 2.0)}});
    EXPECT_TRUE(half.meetings.empty());
}

TEST(SplineSelfTest, AClosedCurveRunTwice) {
    const SplineSelf square = guarded("square twice", polyline({{0.0, 0.0},
                                                                {4.0, 0.0},
                                                                {4.0, 4.0},
                                                                {0.0, 4.0},
                                                                {0.0, 0.0},
                                                                {4.0, 0.0},
                                                                {4.0, 4.0},
                                                                {0.0, 4.0},
                                                                {0.0, 0.0}}));
    expectRepeated(square, {{along(0.0, 4.0), along(4.0, 8.0)}}, 0.0);
    EXPECT_TRUE(square.meetings.empty());

    const SplineSelf twice = guarded("circle twice", circle(8));
    expectRepeated(twice, {{along(0.0, 4.0), along(4.0, 8.0)}});
    EXPECT_TRUE(twice.meetings.empty());

    // Two turns and a half: half of the circle is run three times.
    const SplineSelf more = guarded("circle twice and a half", circle(10));
    expectRepeated(more, {{along(0.0, 2.0), along(4.0, 6.0), along(8.0, 10.0)},
                          {along(2.0, 4.0), along(6.0, 8.0)}});
    EXPECT_TRUE(more.meetings.empty());
}

TEST(SplineSelfTest, ARepeatedCrossingGivesEveryPair) {
    const SplineSelf self = guarded("eight twice", polyline({{-2.0, -1.0},
                                                             {2.0, 1.0},
                                                             {2.0, -1.0},
                                                             {-2.0, 1.0},
                                                             {-2.0, -1.0},
                                                             {2.0, 1.0},
                                                             {2.0, -1.0},
                                                             {-2.0, 1.0},
                                                             {-2.0, -1.0}}));
    expectMeetings(
        self, {crossing(0.5, 2.5), crossing(0.5, 6.5), crossing(2.5, 4.5), crossing(4.5, 6.5)});
    expectRepeated(self, {{along(0.0, 4.0), along(4.0, 8.0)}}, 0.0);
}

// Sides from x = 0 to x = 1 and back, delta / 16 above each other: each is
// within the band of the next ones, the first and the last are not.
TEST(SplineSelfTest, ManyNearSidesAreNotOneStretch) {
    constexpr double kStep = kRelativeSplineBand / 16.0;
    // Every side once, then fewer sides, each there and back at one height.
    for (const int runs : {1, 2}) {
        SCOPED_TRACE(runs);
        const int sides = runs == 1 ? 97 : 33;
        std::vector<Point2> points;
        for (int i = 0; i < sides * runs; ++i) {
            const int height = i / runs;
            const double y = kStep * height;
            const double x = i % 2 == 0 ? 0.0 : 1.0;
            points.push_back({x, y});
            points.push_back({1.0 - x, y});
        }
        const Spline s = polyline(points);
        const SplineSelf self = guarded("near sides", s);
        EXPECT_EQ(self.delta, kRelativeSplineBand);
        // The side of each traversal, and the stretch that it is in.
        std::vector<std::size_t> stretchOf(static_cast<std::size_t>(sides * runs),
                                           self.repeated.size());
        for (std::size_t k = 0; k < self.repeated.size(); ++k) {
            const auto& traversals = self.repeated[k].traversals;
            ASSERT_GE(traversals.size(), 2U);
            double lowest = 1.0;
            double highest = 0.0;
            // Side i runs from 2 i to 2 i + 1, and the steps beside it are
            // points within the band: a traversal may take them in.
            const auto sideOf = [](const Traversal& t) {
                return static_cast<std::size_t>(0.5 * (t.from + t.to)) / 2;
            };
            for (const Traversal& t : traversals) {
                const std::size_t side = sideOf(t);
                const double from = 2.0 * static_cast<double>(side);
                EXPECT_GE(t.from, from - 1.0);
                EXPECT_LE(t.from, from);
                EXPECT_GE(t.to, from + 1.0);
                EXPECT_LE(t.to, from + 2.0);
                EXPECT_EQ(t.reversed, (side + sideOf(traversals.front())) % 2 == 1);
                EXPECT_EQ(stretchOf.at(side), self.repeated.size());
                stretchOf.at(side) = k;
                lowest = std::min(lowest, points.at(2 * side).y);
                highest = std::max(highest, points.at(2 * side).y);
            }
            EXPECT_LE(highest - lowest, 0.25 * self.delta);
        }
        EXPECT_GT(self.repeated.size(), 1U);
        if (runs == 2) {
            // The two at one height are always one stretch.
            for (std::size_t i = 0; i < stretchOf.size(); i += 2) {
                EXPECT_LT(stretchOf[i], self.repeated.size());
                EXPECT_EQ(stretchOf[i], stretchOf[i + 1]);
            }
        }
    }
}

TEST(SplineSelfTest, ACurveThatGoesBackOverAParabola) {
    const std::vector<double> knots{0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 2.0};
    const SplineSelf whole =
        guarded("parabola and back",
                spline(2, knots, {{0.0, 0.0}, {5.0, 10.0}, {10.0, 0.0}, {5.0, 10.0}, {0.0, 0.0}}));
    expectRepeated(whole, {{along(0.0, 1.0), against(1.0, 2.0)}});
    EXPECT_TRUE(whole.meetings.empty());

    // Back only to the top: the control points of the half [1/2, 1].
    const SplineSelf half =
        guarded("parabola and back to its top",
                spline(2, knots, {{0.0, 0.0}, {5.0, 10.0}, {10.0, 0.0}, {7.5, 5.0}, {5.0, 5.0}}));
    expectRepeated(half, {{along(0.5, 1.0), against(1.0, 2.0)}});
    EXPECT_TRUE(half.meetings.empty());

    // Within one span: x = 8 t (1 - t), y = 32 t^2 (1 - t)^2 = x^2 / 2 goes
    // out for t in [0, 1/2] and back on the same parabola.
    const SplineSelf fold = guarded(
        "fold in one span",
        clamped(4, {{0.0, 0.0}, {2.0, 0.0}, {8.0 / 3.0, 16.0 / 3.0}, {2.0, 0.0}, {0.0, 0.0}}));
    expectRepeated(fold, {{along(0.0, 0.5), against(0.5, 1.0)}}, 1e-6);
    EXPECT_TRUE(fold.meetings.empty());

    // On a line, with parameters that no affine map relates: x = 8 t - 7 t^2,
    // y = 2 x turns back at t = 4/7 and ends at x = 1, where it was at t = 1/7.
    const SplineSelf line =
        guarded("fold on a line", clamped(2, {{0.0, 0.0}, {4.0, 8.0}, {1.0, 2.0}}));
    expectRepeated(line, {{along(1.0 / 7.0, 4.0 / 7.0), against(4.0 / 7.0, 1.0)}});
    EXPECT_TRUE(line.meetings.empty());

    // Out along a parabola, around a hairpin, and back along the same one.
    const SplineSelf hairpin = guarded("near branches at 0", nearBranches(0.0));
    expectRepeated(hairpin, {{along(0.0, 1.5), against(1.5, 3.0)}}, 1e-6);
    EXPECT_TRUE(hairpin.meetings.empty());
}

// --- Rays -------------------------------------------------------------------

TEST(SplineSelfTest, ARayMeetsTheSpline) {
    // The ray of the start runs on y = 0 to the left, 4 for each unit of the
    // parameter; the last side runs down on x = -2.
    const Spline s = polyline({{0.0, 0.0}, {4.0, 0.0}, {4.0, 4.0}, {-2.0, 4.0}, {-2.0, -4.0}});
    const SplineSelf self = guarded("ray", s, {.start = -1.0, .end = {}});
    expectMeetings(self, {crossing(-0.5, 3.5)});
    expectCertified(self);
    expectNothing("no ray", s);
    expectNothing("short ray", s, {.start = -0.4, .end = {}});
    // A ray that stops on the curve touches it.
    const SplineSelf stops = guarded("ray that stops on the curve", s, {.start = -0.5, .end = {}});
    expectMeetings(stops, {contact(-0.5, 3.5)});
}

TEST(SplineSelfTest, TwoRaysMeet) {
    // Start ray (2 u, 0), end ray (-4, 2 - 2 (u - 4)).
    const SplineSelf self = guarded(
        "two rays", polyline({{0.0, 0.0}, {2.0, 0.0}, {2.0, 4.0}, {-4.0, 4.0}, {-4.0, 2.0}}),
        {.start = -3.0, .end = 6.0});
    expectMeetings(self, {crossing(-2.0, 5.0)});
    expectCertified(self);

    // Rays that face each other on y = 0 and go over each other and over the
    // sides: x goes from 8 to 2 both for u in [-1, 0.5] and in [4.5, 6].
    const SplineSelf facing = guarded(
        "facing rays",
        polyline({{4.0, 0.0}, {0.0, 0.0}, {0.0, 5.0}, {10.0, 5.0}, {10.0, 0.0}, {6.0, 0.0}}),
        {.start = -1.0, .end = 6.0});
    expectRepeated(facing, {{along(-1.0, 0.5), along(4.5, 6.0)}});
    EXPECT_TRUE(facing.meetings.empty());
}

// --- Splines of the reference cases -----------------------------------------

// The splines of the cases of detectBoundary (RS10a, RS10c) with a passage over
// themselves; the parameters are those of the derivation of each case.
TEST(SplineSelfTest, TheSplinesOfTheReferenceCases) {
    // The eight of #508 with weights: the middle of a side is where
    // (1 - t) w0 = t w1.
    const SplineSelf rational =
        guarded("rational eight",
                clamped(1, {{-2.0, -1.0}, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, {-2.0, -1.0}},
                        {4095.0, 1.0, 1.0, 4095.0, 1.0}));
    expectMeetings(rational, {crossing(4095.0 / 4096.0, 2.0 + 1.0 / 4096.0)});
    expectCertified(rational);
    EXPECT_TRUE(rational.repeated.empty());

    expectNothing("quadratic drop", clamped(2, {{0.0, 0.0}, {4.0, -4.0}, {4.0, 4.0}, {0.0, 0.0}}));

    const SplineSelf tie =
        guarded("side run twice", polyline({{0.0, 0.0}, {10.0, 0.0}, {0.0, 0.0}, {-5.0, 5.0}}));
    expectRepeated(tie, {{along(0.0, 1.0), against(1.0, 2.0)}}, 0.0);
    EXPECT_TRUE(tie.meetings.empty());

    // An end a quarter of epsilon above the first side, in millimetres and in
    // kilometres: only its ray, 4 - gap for each unit, reaches the side.
    struct Case {
        const char* name;
        double x;
        double gap;
    };

    for (const Case& c : {Case{"ray, mm", 0.0, 0x1.0c6f7a0b5ed8dp-22},
                          Case{"ray, km", 100000.0, 0x1.86a4000000000p-28}}) {
        SCOPED_TRACE(c.name);
        const Spline s = polyline(
            {{c.x - 6.0, 0.0}, {c.x + 4.0, 0.0}, {c.x + 4.0, 4.0}, {c.x, 4.0}, {c.x, c.gap}});
        const SplineSelf self = guarded(c.name, s, {.start = {}, .end = 4.0 + c.gap});
        expectMeetings(self, {crossing(0.6, 4.0 + c.gap / (4.0 - c.gap))}, 1e-11);
        EXPECT_TRUE(self.repeated.empty());
    }
}

// --- Time -------------------------------------------------------------------

// Every call here runs under the guard: the result matters less than the end.
TEST(SplineSelfTest, EndsInTimeOnOverlappedStretches) {
    const SplineSelf thrice = guarded("circle three times", circle(12));
    expectRepeated(thrice, {{along(0.0, 4.0), along(4.0, 8.0), along(8.0, 12.0)}});
    const double delta = 12.0 * kRelativeSplineBand;
    for (const double d : {0.001, 0.05, 0.1, 0.2, 0.4}) {
        (void)guarded("near branches in the band", nearBranches(d * delta));
        (void)guarded("tangency in the band", tangency(d * delta));
        (void)guarded("hairpin in the band",
                      clamped(2, {{10.0, 0.0}, {12.0, -4.0}, {10.0, -d * delta}}));
    }
}

TEST(SplineSelfTest, EndsInTimeOnCurvesThatRetraceThemselves) {
    const auto whole = [](const char* name, const Spline& s) {
        SCOPED_TRACE(name);
        const SplineSelf self = guarded(name, s);
        ASSERT_FALSE(self.repeated.empty());
        EXPECT_EQ(self.repeated.front().traversals.front().from, s.knots.front());
        EXPECT_EQ(self.repeated.front().traversals.back().to, s.knots.back());
    };
    whole("degree 2 there and back", thereAndBack(2, {{6.0, 7.0},
                                                      {3.0, 2.0},
                                                      {6.0, 5.0},
                                                      {6.0, 2.0},
                                                      {5.0, 4.0},
                                                      {7.0, 0.0},
                                                      {3.0, 3.0},
                                                      {7.0, 2.0},
                                                      {4.0, 6.0}}));
    whole("degree 4 there and back", thereAndBack(4, {{1.0, 6.0},
                                                      {8.0, 5.0},
                                                      {5.0, 0.0},
                                                      {0.0, 5.0},
                                                      {8.0, 7.0},
                                                      {4.0, 0.0},
                                                      {7.0, 1.0},
                                                      {8.0, 3.0}}));
}

// Out along the parabola y = x^2 / 560, x = 2520 t, and back along it at another
// speed, x = 2520 (1 - t^5), the given number of times, as one spline of degree 10.
// The coefficients of t^5 are C(k, 5) / 252, so the control points are integers.
Spline parabolaAndBack(int times) {
    const std::vector<double> choose{0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 6.0, 21.0, 56.0, 126.0, 252.0};
    std::vector<double> knots(11, 0.0);
    std::vector<Point2> points{{0.0, 0.0}};
    for (int i = 0; i < times; ++i) {
        for (int k = 1; k <= 10; ++k) {
            points.push_back({252.0 * k, 126.0 * k * (k - 1)});
        }
        for (std::size_t k = 1; k <= 10; ++k) {
            points.push_back({2520.0 - 10.0 * choose[k],
                              11340.0 - 90.0 * choose[k] + (k == 10 ? 11340.0 : 0.0)});
        }
        knots.insert(knots.end(), 10, 2.0 * i + 1.0);
        knots.insert(knots.end(), 10, 2.0 * i + 2.0);
    }
    knots.push_back(2.0 * times);
    return spline(10, std::move(knots), std::move(points));
}

// The curve and the same one run the other way are one stretch: every unit of the
// parameter runs the whole of it, one way and the other in turn.
void expectRunsInTurn(const Spline& s, int runs) {
    for (const Spline& each : {s, reversed(s)}) {
        const SplineSelf self = guarded("parabola and back at another speed", each);
        std::vector<Traversal> expected;
        for (int i = 0; i < runs; ++i) {
            const double from = each.knots.front() + i;
            expected.push_back(i % 2 == 0 ? along(from, from + 1.0) : against(from, from + 1.0));
        }
        expectRepeated(self, {expected}, 0.0);
        EXPECT_TRUE(self.meetings.empty());
    }
}

// The same curve on knots moved by the given distance.
Spline movedKnots(Spline s, double by) {
    for (double& knot : s.knots) {
        knot += by;
    }
    return s;
}

TEST(SplineSelfTest, EndsInTimeOnAnArcRunBackAtAnotherSpeed) {
    for (const int times : {1, 4}) {
        SCOPED_TRACE(times);
        expectRunsInTurn(parabolaAndBack(times), 2 * times);
    }

    // The weights of every run are 1, 4, 16 ... 2^20 or the same back: the same
    // parabola at another speed.
    Spline weighted = parabolaAndBack(5);
    for (std::size_t i = 0; i < weighted.controlPoints.size(); ++i) {
        const int k = static_cast<int>(i % 20);
        weighted.weights.push_back(std::ldexp(1.0, 2 * std::min(k, 20 - k)));
    }
    expectRunsInTurn(weighted, 10);

    // The same with y = x^2 / 16, x = 24 t and x = 24 (1 - t^2), of degree 4.
    const SplineSelf square =
        guarded("parabola and back with a square",
                spline(4, {0.0, 0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0, 2.0, 2.0, 2.0, 2.0, 2.0},
                       {{0.0, 0.0},
                        {6.0, 0.0},
                        {12.0, 6.0},
                        {18.0, 18.0},
                        {24.0, 36.0},
                        {24.0, 36.0},
                        {20.0, 24.0},
                        {12.0, 0.0},
                        {0.0, 0.0}}));
    expectRepeated(square, {{along(0.0, 1.0), against(1.0, 2.0)}}, 0.0);
    EXPECT_TRUE(square.meetings.empty());
}

// At 2^32 a step of the parameter moves the point by up to 0.1, and the parabola
// bends along it by far more than the band: the runs are the same ones nonetheless.
TEST(SplineSelfTest, AnArcRunBackWithKnotsFarFromZero) {
    for (const int times : {1, 3}) {
        SCOPED_TRACE(times);
        expectRunsInTurn(movedKnots(parabolaAndBack(times), 0x1p32), 2 * times);
    }
}

// The meetings and the repeated stretches do not depend on where the knots are.
void expectSameFarFromZero(const Spline& s, double by) {
    const SplineSelf near = guarded("knots near zero", s);
    const SplineSelf far = guarded("knots far from zero", movedKnots(s, by));
    // Some steps between two parameters there.
    const double tolerance = 16.0 * 0x1p-52 * by;
    ASSERT_EQ(far.meetings.size(), near.meetings.size());
    for (std::size_t i = 0; i < near.meetings.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(far.meetings[i].kind, near.meetings[i].kind);
        EXPECT_NEAR(far.meetings[i].u - by, near.meetings[i].u, tolerance);
        EXPECT_NEAR(far.meetings[i].v - by, near.meetings[i].v, tolerance);
    }
    EXPECT_EQ(far.repeated.size(), near.repeated.size());
}

// Out, back and out again as a cubic on uniform knots: next to the turns it almost
// stops and runs within the band of itself, in more than a thousand near zones.
// Knots far from zero once made their grouping take twelve seconds.
TEST(SplineSelfTest, EndsInTimeAtATurnWithKnotsFarFromZero) {
    const Point2 a{2.5068359375, 6.9921875};
    const Point2 b{7.5322265625, 6.3701171875};
    const Point2 c{4.171875, 5.7861328125};
    const Point2 d{6.841796875, 2.5478515625};
    const Spline s = clamped(3, {a, b, c, d, c, b, a, b, c, d});
    expectSameFarFromZero(s, 0x1p16);
}

// Two of the branches cross at an angle of 0.0016: at 2^24 they are near each other
// for a few steps of the parameter only, and the crossing was once lost.
TEST(SplineSelfTest, ACrossingAtASmallAngleWithKnotsFarFromZero) {
    const std::vector<Point2> out{{0.1396484375, 3.3994140625},
                                  {3.70703125, 4.4931640625},
                                  {6.9580078125, 0.611328125},
                                  {5.9033203125, 1.54296875},
                                  {0.146484375, 6.4638671875}};
    const std::vector<double> weights{2.0, 3.0, 3.0, 2.0, 3.0};
    // Out, back and out again.
    std::vector<Point2> points = out;
    std::vector<double> all = weights;
    for (const std::size_t i : {3U, 2U, 1U, 0U, 1U, 2U, 3U, 4U}) {
        points.push_back(out[i]);
        all.push_back(weights[i]);
    }
    const Spline s = clamped(4, points, all);
    EXPECT_EQ(guarded("small angle", s).meetings.size(), 15U);
    expectSameFarFromZero(s, 0x1p24);
    expectSameFarFromZero(reversed(s), 0x1p24);
}

// Two branches from (0, 0) to (1, 1): one runs along the diagonal, at a speed so
// uneven that all but its start is next to (1, 1), the other at (0.5, y) in the
// middle of its control points.
Spline eye(double y) {
    constexpr double kHeavy = 0x1p19;
    return spline(2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 2.0},
                  {{0.0, 0.0}, {1.0, 1.0}, {1.0, 1.0}, {0.5, y}, {0.0, 0.0}},
                  {1.0, kHeavy, kHeavy, kHeavy, kHeavy});
}

// The branches part by height * delta / sqrt(8), far more than the band: no
// stretch is repeated, whichever of the two comes first.
TEST(SplineSelfTest, AnEyeWithAnUnevenSideIsNotRepeated) {
    for (const double height : {16.0, 512.0, 0x1p20}) {
        SCOPED_TRACE(height);
        const Spline s = eye(0.5 + height * kRelativeSplineBand);
        expectNothing("eye", s);
        expectNothing("eye the other way", reversed(s));
    }
    // On the diagonal the two branches are one stretch.
    const Spline shut = eye(0.5);
    expectRepeated(guarded("shut eye", shut), {{along(0.0, 1.0), against(1.0, 2.0)}}, 0.0);
    expectRepeated(guarded("shut eye the other way", reversed(shut)),
                   {{along(-2.0, -1.0), against(-1.0, 0.0)}}, 0.0);
}

// Weights 1, r, r^2 run the parabola of (0, 0), (1, 0), (1, 1) at another speed:
// with r = 2^10 almost all of the parameters are next to an end. Out with one r and
// back with another it is one stretch; with the middle control point of the way
// back moved by 64 delta along x the branches part by 32 delta, and it is none.
TEST(SplineSelfTest, AnArcRunBackAtVeryUnevenSpeeds) {
    for (const double out : {0x1p-10, 1.0, 0x1p10}) {
        for (const double back : {0x1p-10, 1.0, 0x1p5, 0x1p10}) {
            const auto [least, most] = std::minmax({1.0, out, out * back});
            if (most * most > kMaxSplineWeightRatio * least * least) {
                continue;
            }
            for (const double apart : {0.0, 64.0}) {
                SCOPED_TRACE(testing::Message() << out << ' ' << back << ' ' << apart);
                const double end = out * out;
                const Spline s = spline(2, {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 2.0},
                                        {{0.0, 0.0},
                                         {1.0, 0.0},
                                         {1.0, 1.0},
                                         {1.0 - apart * kRelativeSplineBand, 0.0},
                                         {0.0, 0.0}},
                                        {1.0, out, end, end * back, end * back * back});
                for (const Spline& each : {s, reversed(s)}) {
                    if (apart > 0.0) {
                        // Next to the common ends the branches are in the band,
                        // where a contact is free.
                        EXPECT_TRUE(guarded("two arcs", each).repeated.empty());
                        continue;
                    }
                    const SplineSelf self = guarded("one arc", each);
                    const double first = each.knots.front();
                    expectRepeated(self,
                                   {{along(first, first + 1.0), against(first + 1.0, first + 2.0)}},
                                   0.0);
                    EXPECT_TRUE(self.meetings.empty());
                }
            }
        }
    }
}

// A comb of 1366 teeth, each run up and down: every knot divides the
// traversals, and they are more than 4096.
TEST(SplineSelfTest, EveryToothOfALongCombIsRunTwice) {
    constexpr int kTeeth = 1366;
    std::vector<Point2> points{{0.0, 0.0}};
    std::vector<std::vector<Traversal>> expected;
    for (int i = 0; i < kTeeth; ++i) {
        const double x = i;
        points.insert(points.end(), {{x, 1.0}, {x, 0.0}, {x + 1.0, 0.0}});
        const double u = 3.0 * i;
        expected.push_back({along(u, u + 1.0), against(u + 1.0, u + 2.0)});
    }
    const SplineSelf self = guarded("comb", polyline(std::move(points)), {}, kLongLimit);
    expectRepeated(self, expected, 0.0);
    EXPECT_TRUE(self.meetings.empty());
}

// Curves with cusps and folds, where the speed almost vanishes: found by
// generating curves, they once kept the search for hours.
TEST(SplineSelfTest, EndsInTimeOnCuspsAndFolds) {
    (void)guarded(
        "rational folds",
        spline(2, {0.0, 0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 5.0, 5.0},
               {{0.0, 2.0}, {2.0, 0.0}, {1.0, 1.0}, {0.0, 2.0}, {1.0, 1.0}, {2.0, 1.0}, {0.0, 1.0}},
               {2.0, 3.0, 4.0, 1.0, 1.0, 4.0, 4.0}));
    (void)guarded("closed with a stop",
                  spline(2, {0.0, 0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 5.0, 7.0, 7.0, 7.0},
                         {{3.0, 7.0},
                          {6.0, 1.0},
                          {3.0, 1.0},
                          {3.0, 5.0},
                          {1.0, 3.0},
                          {1.0, 8.0},
                          {4.0, 3.0},
                          {4.0, 3.0},
                          {3.0, 7.0}}));
    (void)guarded("closed rational cubic", clamped(3,
                                                   {{0.0, 2.0},
                                                    {2.0, 0.0},
                                                    {2.0, 1.0},
                                                    {0.0, 2.0},
                                                    {0.0, 0.0},
                                                    {1.0, 0.0},
                                                    {2.0, 0.0},
                                                    {0.0, 2.0}},
                                                   {4.0, 4.0, 1.0, 1.0, 2.0, 1.0, 3.0, 4.0}));

    // Back and forth on a line: every stretch is run by two of its traversals.
    const SplineSelf line = guarded(
        "on a line",
        clamped(
            4, {{1.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}, {0.0, 0.0}, {1.0, 0.0}},
            {2.0, 4.0, 3.0, 2.0, 3.0, 2.0, 2.0}));
    EXPECT_TRUE(line.meetings.empty());
    ASSERT_FALSE(line.repeated.empty());
    EXPECT_EQ(line.repeated.front().traversals.front().from, 0.0);
    EXPECT_EQ(line.repeated.front().traversals.back().to, 3.0);

    // A closed curve that arrives at its start with no speed, next to a stretch
    // that leaves it flat.
    expectNothing("flat start, end at a stop", clamped(4,
                                                       {{2.0, 0.0},
                                                        {0.0, 0.0},
                                                        {1.0, 0.0},
                                                        {0.0, 0.0},
                                                        {1.0, 2.0},
                                                        {2.0, 0.0},
                                                        {2.0, 0.0},
                                                        {2.0, 0.0}},
                                                       {2.0, 2.0, 3.0, 1.0, 2.0, 4.0, 4.0, 2.0}));

    // A stop at the start of the curve, in the direction of the first stretch;
    // then out and back on the line from (0, 2) to (3, 1), across the curve.
    const SplineSelf stop =
        guarded("stop on the start", clamped(3,
                                             {{0.0, 2.0},
                                              {3.0, 2.0},
                                              {0.0, 0.0},
                                              {1.0, 2.0},
                                              {0.0, 2.0},
                                              {0.0, 2.0},
                                              {0.0, 2.0},
                                              {3.0, 1.0},
                                              {0.0, 2.0}},
                                             {1.0, 2.0, 2.0, 2.0, 2.0, 1.0, 3.0, 1.0, 1.0}));
    EXPECT_EQ(stop.meetings.size(), 3U);
    ASSERT_EQ(stop.repeated.size(), 1U);
    ASSERT_EQ(stop.repeated.front().traversals.size(), 2U);
    EXPECT_EQ(stop.repeated.front().traversals.front().from, 4.0);
    EXPECT_EQ(stop.repeated.front().traversals.back().to, 6.0);
    EXPECT_TRUE(stop.repeated.front().traversals.back().reversed);
}

// --- Properties of generated curves -----------------------------------------

// The mt19937 sequence is fixed by the standard, the distributions are not:
// only the remainder is used.
std::mt19937 generatorFrom(std::uint32_t seed) {
    return std::mt19937(seed);
}

double coordinate(std::mt19937& generator) {
    return static_cast<double>(generator() % 8192U) / 1024.0;
}

Spline generated(std::mt19937& generator, bool closed) {
    const int degree = 1 + static_cast<int>(generator() % 4U);
    const std::size_t count = static_cast<std::size_t>(degree) + 2U + generator() % 5U;
    std::vector<Point2> points;
    std::vector<double> weights;
    const bool rational = generator() % 3U == 0U;
    for (std::size_t i = 0; i < count; ++i) {
        const double x = coordinate(generator);
        const double y = coordinate(generator);
        points.push_back({x, y});
        if (rational) {
            weights.push_back(static_cast<double>(1U + generator() % 4U));
        }
    }
    if (closed) {
        points.push_back(points.front());
        if (rational) {
            weights.push_back(weights.front());
        }
    }
    return clamped(degree, std::move(points), std::move(weights));
}

Point2 velocityAt(const SplineMeaning& meaning, double u) {
    const auto d = derivativesAt(meaning, u, 1, SpanSide::after);
    return {d[1].x.centre, d[1].y.centre};
}

void expectMonotone(const SplineMeaning& meaning, const SplineSelf& self) {
    ASSERT_FALSE(self.stretches.empty());
    EXPECT_EQ(self.stretches.front().from, meaning.first);
    EXPECT_EQ(self.stretches.back().to, meaning.last);
    for (std::size_t i = 0; i < self.stretches.size(); ++i) {
        const MonotoneStretch& s = self.stretches[i];
        if (i > 0) {
            EXPECT_EQ(s.from, self.stretches[i - 1].to);
        }
        ASSERT_LT(s.from, s.to);
        constexpr int kSamples = 16;
        Point2 before = roundedPointAt(meaning, s.from);
        for (int k = 1; k <= kSamples; ++k) {
            const double u = k == kSamples ? s.to : s.from + (s.to - s.from) * k / kSamples;
            const Point2 now = roundedPointAt(meaning, u);
            EXPECT_GE(s.alongX * (now.x - before.x), -self.delta);
            EXPECT_GE(s.alongY * (now.y - before.y), -self.delta);
            EXPECT_GE(now.x, s.minX - self.delta);
            EXPECT_LE(now.x, s.maxX + self.delta);
            EXPECT_GE(now.y, s.minY - self.delta);
            EXPECT_LE(now.y, s.maxY + self.delta);
            before = now;
        }
    }
}

void expectPointsCoincide(const SplineMeaning& meaning, const SplineSelf& self) {
    for (const SelfMeeting& m : self.meetings) {
        EXPECT_LT(m.u, m.v);
        EXPECT_LE(m.first.lower, m.first.upper);
        EXPECT_LE(m.second.lower, m.second.upper);
        EXPECT_LE(distance(roundedPointAt(meaning, m.u), roundedPointAt(meaning, m.v)), self.delta);
    }
}

// Solves C(u) = C(v) by Newton from a crossing of two chords. Nothing (false)
// when it leaves the curve or does not settle on a regular crossing.
bool refine(const SplineMeaning& meaning, double& u, double& v) {
    for (int step = 0; step < 30; ++step) {
        const Point2 p = roundedPointAt(meaning, u);
        const Point2 q = roundedPointAt(meaning, v);
        const Point2 a = velocityAt(meaning, u);
        const Point2 b = velocityAt(meaning, v);
        const double cross = a.x * b.y - a.y * b.x;
        if (std::fabs(cross) < 1e-3 * std::hypot(a.x, a.y) * std::hypot(b.x, b.y) || cross == 0.0) {
            return false;
        }
        const Point2 gap{q.x - p.x, q.y - p.y};
        const double du = (gap.x * b.y - gap.y * b.x) / cross;
        const double dv = (gap.x * a.y - gap.y * a.x) / cross;
        u += du;
        v += dv;
        const auto inside = [&](double w) {
            return meaning.first <= w && w <= meaning.last;
        };
        if (!inside(u) || !inside(v)) {
            return false;
        }
        if (std::fabs(du) + std::fabs(dv) < 1e-12) {
            return std::fabs(u - v) > 1e-6;
        }
    }
    return false;
}

double turn(Point2 a, Point2 b, Point2 c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool chordsCross(Point2 a, Point2 b, Point2 c, Point2 d) {
    return turn(a, b, c) * turn(a, b, d) < 0.0 && turn(c, d, a) * turn(c, d, b) < 0.0;
}

// Whether a and b are one passage of the curve: near each other (where the curve
// almost stops, a rounding of the point is sqrt(2^-52) of the parameter), in one
// stop, or the start and the end of a closed curve.
bool samePassage(const SplineMeaning& meaning, const SplineSelf& self, double a, double b) {
    constexpr double kNear = 1e-7;
    const auto beforeStop = [&](double u) {
        for (const MonotoneStretch& s : self.stretches) {
            if (s.constant && s.from - kNear < u && u < s.to + kNear) {
                return s.from;
            }
        }
        return u;
    };
    const auto passage = [&](double u) {
        const double at = beforeStop(u);
        return meaning.closed && std::fabs(at - meaning.first) < kNear ? beforeStop(meaning.last)
                                                                       : at;
    };
    return std::fabs(passage(a) - passage(b)) < kNear;
}

// Whether u and v are the same point of two traversals of a repeated stretch, an
// end included: it is no meeting.
bool runTogether(const SplineMeaning& meaning, const SplineSelf& self, double u, double v) {
    const auto same = [&](double a, double b) {
        return samePassage(meaning, self, a, b);
    };
    const auto pairs = [&](const Traversal& a, const Traversal& b) {
        const bool opposite = a.reversed != b.reversed;
        const bool inside = a.from < u && u < a.to && b.from < v && v < b.to;
        return inside || (same(u, a.from) && same(v, opposite ? b.to : b.from)) ||
               (same(u, a.to) && same(v, opposite ? b.from : b.to));
    };
    return std::any_of(
        self.repeated.begin(), self.repeated.end(), [&](const RepeatedStretch& repeated) {
            const auto& all = repeated.traversals;
            return std::any_of(all.begin(), all.end(), [&](const Traversal& a) {
                return std::any_of(all.begin(), all.end(),
                                   [&](const Traversal& b) { return &a != &b && pairs(a, b); });
            });
        });
}

// Every crossing that a sampling of the curve finds is listed. Returns how many
// it found.
int expectCrossingsListed(const SplineMeaning& meaning, const SplineSelf& self) {
    constexpr int kSamples = 160;
    std::vector<double> parameters;
    std::vector<Point2> points;
    for (int i = 0; i <= kSamples; ++i) {
        const double u = meaning.first + (meaning.last - meaning.first) * i / kSamples;
        parameters.push_back(u);
        points.push_back(roundedPointAt(meaning, u));
    }
    int found = 0;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        for (std::size_t j = i + 2; j + 1 < points.size(); ++j) {
            if (!chordsCross(points[i], points[i + 1], points[j], points[j + 1])) {
                continue;
            }
            double u = 0.5 * (parameters[i] + parameters[i + 1]);
            double v = 0.5 * (parameters[j] + parameters[j + 1]);
            if (!refine(meaning, u, v)) {
                continue;
            }
            // The start and the end of a closed curve are no meeting.
            if (meaning.closed &&
                std::fabs(std::fabs(u - v) - (meaning.last - meaning.first)) < 1e-6) {
                continue;
            }
            ++found;
            const double low = std::min(u, v);
            const double high = std::max(u, v);
            if (runTogether(meaning, self, low, high) || runTogether(meaning, self, high, low)) {
                continue;
            }
            EXPECT_TRUE(std::any_of(self.meetings.begin(), self.meetings.end(),
                                    [&](const SelfMeeting& m) {
                                        const auto same = [&](double a, double b) {
                                            return samePassage(meaning, self, a, b);
                                        };
                                        return (same(m.u, low) && same(m.v, high)) ||
                                               (same(m.u, high) && same(m.v, low));
                                    }))
                << "not listed: " << low << ", " << high;
        }
    }
    return found;
}

// The curve run the other way has the same meetings, with u -> -v, v -> -u.
void expectSameReversed(const SplineSelf& self, const SplineSelf& back) {
    ASSERT_EQ(back.meetings.size(), self.meetings.size());
    for (const SelfMeeting& m : self.meetings) {
        EXPECT_TRUE(std::any_of(back.meetings.begin(), back.meetings.end(),
                                [&](const SelfMeeting& r) {
                                    return r.kind == m.kind && r.certified == m.certified &&
                                           std::fabs(r.u + m.v) < 1e-9 &&
                                           std::fabs(r.v + m.u) < 1e-9;
                                }))
            << "not found in the curve run the other way: " << m.u << ", " << m.v;
    }
    EXPECT_EQ(back.repeated.size(), self.repeated.size());
}

int checkGenerated(std::uint32_t seed, int curves, bool closed) {
    std::mt19937 generator(seed);
    int found = 0;
    for (int i = 0; i < curves; ++i) {
        SCOPED_TRACE("generated curve " + std::to_string(i));
        const Spline s = generated(generator, closed);
        const SplineMeaning meaning = meaningOf(s);
        EXPECT_EQ(meaning.closed, closed);
        const SplineSelf self = guarded("generated", s);
        expectMonotone(meaning, self);
        expectPointsCoincide(meaning, self);
        found += expectCrossingsListed(meaning, self);
        expectSameReversed(self, guarded("generated, reversed", reversed(s)));
    }
    return found;
}

TEST(SplineSelfTest, PropertiesOfOpenCurves) {
    // The number says that the sampling does find crossings to look for.
    EXPECT_GT(checkGenerated(520, 40, false), 20);
}

TEST(SplineSelfTest, PropertiesOfClosedCurves) {
    EXPECT_GT(checkGenerated(521, 24, true), 12);
}

// Control points on a grid of 3 x 3: stops, cusps, folds, stretches on one line
// and points passed more than once are common.
TEST(SplineSelfTest, PropertiesOfCurvesOnACoarseGrid) {
    std::mt19937 generator = generatorFrom(523);
    int repeated = 0;
    for (int i = 0; i < 16; ++i) {
        SCOPED_TRACE("generated curve " + std::to_string(i));
        Spline s = generated(generator, i % 2 == 0);
        for (Point2& p : s.controlPoints) {
            p = {std::floor(p.x * 0.375), std::floor(p.y * 0.375)};
        }
        const auto checked = checkedSpline(s, 0);
        if (!checked.hasValue()) {
            continue;  // Every control point is the same.
        }
        const SplineSelf self = guarded("generated on a grid", s, {}, kLongLimit);
        expectMonotone(checked.value(), self);
        expectPointsCoincide(checked.value(), self);
        (void)expectCrossingsListed(checked.value(), self);
        const SplineSelf back =
            guarded("generated on a grid, reversed", reversed(s), {}, kLongLimit);
        EXPECT_EQ(back.meetings.size(), self.meetings.size());
        EXPECT_EQ(back.repeated.size(), self.repeated.size());
        repeated += self.repeated.empty() ? 0 : 1;
    }
    // The grid does give repeated stretches to look at.
    EXPECT_GE(repeated, 2);
}

TEST(SplineSelfTest, PropertiesOfCurvesThatGoBack) {
    std::mt19937 generator = generatorFrom(522);
    for (int i = 0; i < 9; ++i) {
        SCOPED_TRACE("generated curve " + std::to_string(i));
        const int degree = 1 + i % 3;
        std::vector<Point2> points;
        for (int k = 0; k < degree + 3; ++k) {
            const double x = coordinate(generator);
            const double y = coordinate(generator);
            points.push_back({x, y});
        }
        const Spline s = thereAndBack(degree, points);
        const SplineMeaning meaning = meaningOf(s);
        const SplineSelf self = guarded("generated there and back", s);
        expectMonotone(meaning, self);
        expectPointsCoincide(meaning, self);
        const double sum = meaning.first + meaning.last;
        for (const RepeatedStretch& repeated : self.repeated) {
            ASSERT_GE(repeated.traversals.size(), 2U);
            const Traversal& one = repeated.traversals.front();
            EXPECT_FALSE(one.reversed);
            for (std::size_t k = 1; k < repeated.traversals.size(); ++k) {
                const Traversal& other = repeated.traversals[k];
                EXPECT_GE(other.from, repeated.traversals[k - 1].to);
                EXPECT_LT(other.from, other.to);
                const Point2 from = roundedPointAt(meaning, other.reversed ? other.to : other.from);
                const Point2 to = roundedPointAt(meaning, other.reversed ? other.from : other.to);
                EXPECT_LE(distance(from, roundedPointAt(meaning, one.from)), 2.0 * self.delta);
                EXPECT_LE(distance(to, roundedPointAt(meaning, one.to)), 2.0 * self.delta);
            }
        }
        // u and its mirror image are the same point: one stretch holds both.
        constexpr int kSamples = 50;
        for (int k = 0; k < kSamples; ++k) {
            const double u = meaning.first + (0.5 * sum - meaning.first) * (k + 0.5) / kSamples;
            const auto runs = [](const RepeatedStretch& repeated, double at) {
                return std::any_of(repeated.traversals.begin(), repeated.traversals.end(),
                                   [at](const Traversal& t) { return t.from <= at && at <= t.to; });
            };
            EXPECT_TRUE(std::any_of(self.repeated.begin(), self.repeated.end(),
                                    [&](const RepeatedStretch& repeated) {
                                        return runs(repeated, u) && runs(repeated, sum - u);
                                    }))
                << "not run twice at " << u;
        }
    }
}

}  // namespace

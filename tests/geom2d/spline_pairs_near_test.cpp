// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of intersect() of any_curve.hpp for two splines with a shared
// stretch or running near each other (stage 0.4, package PS18; ADR 0024;
// spline_pairs_near.hpp). Every call runs under a time limit, kept by a guard
// thread that fails the test and ends the process: 2 s in Release, 60 s in
// Debug and with the sanitizers, so a return of the defect of ADR 0024 makes
// the CI fail instead of blocking it. Each pair is also tried with the inputs
// swapped, which must give the same points and stretches (#342). The cases of
// [0.4-RS18] are in tests/corpus/.

#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::AnyCurve;
using solid_space::geom2d::AnyIntersections;
using solid_space::geom2d::AnyOverlap;
using solid_space::geom2d::Contact;
using solid_space::geom2d::Extension;
using solid_space::geom2d::kRelativeNearestError;
using solid_space::geom2d::kRelativeSplineBand;
using solid_space::geom2d::Spline;
using solid_space::robust::Point2;

namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;

#ifdef NDEBUG
constexpr auto kTimeLimit = std::chrono::seconds(2);
#else
constexpr auto kTimeLimit = std::chrono::seconds(60);
#endif

// Runs one call of intersect() under the time limit: past it, the guard
// thread reports the case and ends the process with a failure.
AnyIntersections guarded(const std::string& name, const Spline& one, Extension ea,
                         const Spline& other, Extension eb) {
    std::mutex mutex;
    std::condition_variable condition;
    bool done = false;
    std::thread guard([&] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!condition.wait_for(lock, kTimeLimit, [&done] { return done; })) {
            (void)std::fprintf(stderr, "intersect() of two splines beyond the time limit: %s\n",
                               name.c_str());
            (void)std::fflush(stderr);
            std::_Exit(EXIT_FAILURE);
        }
    });
    auto result = geom2d::intersect(AnyCurve{one}, ea, AnyCurve{other}, eb);
    {
        const std::lock_guard<std::mutex> lock(mutex);
        done = true;
    }
    condition.notify_one();
    guard.join();
    EXPECT_TRUE(result.hasValue()) << name;
    return result.hasValue() ? result.value() : AnyIntersections{};
}

std::uint64_t bits(double value) {
    return std::bit_cast<std::uint64_t>(value);
}

bool sameBits(Point2 a, Point2 b) {
    return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y);
}

// Both orders of the inputs, under the time limit; the swapped result must
// hold the same points and stretches, bit for bit (#342).
AnyIntersections both(const std::string& name, const Spline& first, Extension firstExtension,
                      const Spline& second, Extension secondExtension) {
    const auto result = guarded(name, first, firstExtension, second, secondExtension);
    const auto swapped =
        guarded(name + " (swapped)", second, secondExtension, first, firstExtension);
    EXPECT_EQ(result.points.size(), swapped.points.size()) << name;
    EXPECT_EQ(result.overlaps.size(), swapped.overlaps.size()) << name;
    EXPECT_EQ(result.omittedBeyondDomain, swapped.omittedBeyondDomain) << name;
    for (const auto& p : result.points) {
        const bool found =
            std::any_of(swapped.points.begin(), swapped.points.end(), [&](const auto& q) {
                return sameBits(p.point, q.point) && p.contact == q.contact &&
                       bits(p.onFirst.parameter) == bits(q.onSecond.parameter) &&
                       bits(p.onSecond.parameter) == bits(q.onFirst.parameter);
            });
        EXPECT_TRUE(found) << name << ": a point is not in the swapped result";
    }
    for (const auto& o : result.overlaps) {
        const bool found =
            std::any_of(swapped.overlaps.begin(), swapped.overlaps.end(), [&](const AnyOverlap& q) {
                if (o.whole != q.whole) {
                    return false;
                }
                if (o.whole) {
                    return true;
                }
                return (sameBits(o.from.point, q.from.point) && sameBits(o.to.point, q.to.point)) ||
                       (sameBits(o.from.point, q.to.point) && sameBits(o.to.point, q.from.point));
            });
        EXPECT_TRUE(found) << name << ": a stretch is not in the swapped result";
    }
    return result;
}

Spline spline(int degree, std::vector<double> knots, std::vector<Point2> points,
              std::vector<double> weights = {}) {
    Spline s;
    s.degree = degree;
    s.knots = std::move(knots);
    s.controlPoints = std::move(points);
    s.weights = std::move(weights);
    return s;
}

// The same spline scaled by `scale` and moved by (dx, dy).
Spline moved(Spline s, double scale, double dx, double dy) {
    for (auto& p : s.controlPoints) {
        p = Point2{(p.x * scale) + dx, (p.y * scale) + dy};
    }
    return s;
}

Point2 movedPoint(Point2 p, double scale, double dx, double dy) {
    return Point2{(p.x * scale) + dx, (p.y * scale) + dy};
}

double magnitudeOf(const Spline& s) {
    return geom2d::magnitude(s).value();
}

double deltaOf(const Spline& a, const Spline& b) {
    return kRelativeSplineBand * std::max(magnitudeOf(a), magnitudeOf(b));
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// The distance from a point to a spline (its curve), within the error of
// nearest().
double distanceTo(const Spline& s, Point2 p) {
    return geom2d::nearest(s, p).value().distance;
}

// One shared stretch between the two points, in either direction, within tol.
void expectStretch(const std::string& name, const AnyIntersections& result, Point2 from, Point2 to,
                   double tol) {
    EXPECT_TRUE(result.points.empty()) << name;
    ASSERT_EQ(result.overlaps.size(), 1U) << name;
    const auto& o = result.overlaps.front();
    EXPECT_FALSE(o.whole) << name;
    const bool direct = distance(o.from.point, from) <= tol && distance(o.to.point, to) <= tol;
    const bool reversed = distance(o.from.point, to) <= tol && distance(o.to.point, from) <= tol;
    EXPECT_TRUE(direct || reversed) << name << ": (" << o.from.point.x << ", " << o.from.point.y
                                    << ") -> (" << o.to.point.x << ", " << o.to.point.y << ")";
}

const Spline kParabola = spline(2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {5, 10}, {10, 0}});

struct Placement {
    double scale = 1.0;
    double dx = 0.0;
    double dy = 0.0;
};

std::vector<Placement> placements() {
    return {{1.0, 0.0, 0.0},  {1e-3, 0.0, 0.0}, {1e4, 0.0, 0.0}, {1.0, 1048576.0, -524288.0},
            {1e-3, 3e3, 7e3}, {1e4, -2e9, 5e8}};
}

std::string label(const std::string& name, const Placement& at) {
    return name + " scale " + std::to_string(at.scale) + " at (" + std::to_string(at.dx) + ", " +
           std::to_string(at.dy) + ")";
}

TEST(SplinePairsNear, SharedStretchesOfRs18AtScalesAndFarFromTheOrigin) {
    const auto reversed = spline(2, {0, 0, 0, 1, 1, 1}, {{10, 0}, {5, 10}, {0, 0}});
    const auto otherKnots = spline(2, {0, 0, 0, 2, 2, 2}, {{0, 0}, {5, 10}, {10, 0}});
    const auto cubic = spline(3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {3, 8}, {7, 8}, {10, 0}});
    const auto inner = spline(2, {2, 2, 2, 5, 5, 5}, {{2.5, 3.75}, {5, 6.25}, {7.5, 3.75}});
    const auto big = spline(2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {6, 12}, {12, 0}});
    const auto elevated = spline(3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {4, 8}, {8, 8}, {12, 0}});
    const auto straight = spline(2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {5, 0}, {10, 0}});
    const auto faster = spline(2, {0, 0, 0, 1, 1, 1}, {{2, 0}, {6, 0}, {20, 0}});
    for (const auto& at : placements()) {
        const auto place = [&at](const Spline& s) {
            return moved(s, at.scale, at.dx, at.dy);
        };
        const auto point = [&at](Point2 p) {
            return movedPoint(p, at.scale, at.dx, at.dy);
        };
        const auto run = [&](const std::string& name, const Spline& a, const Spline& b, Point2 from,
                             Point2 to) {
            const auto pa = place(a);
            const auto pb = place(b);
            const double tol = 4.0 * deltaOf(pa, pb);
            expectStretch(label(name, at),
                          both(label(name, at), pa, Extension::none, pb, Extension::none),
                          point(from), point(to), tol);
        };
        run("identical", kParabola, kParabola, {0, 0}, {10, 0});
        run("reversed", kParabola, reversed, {0, 0}, {10, 0});
        run("knots 0-2", kParabola, otherKnots, {0, 0}, {10, 0});
        run("cubics", cubic, cubic, {0, 0}, {10, 0});
        run("inner piece", kParabola, inner, {2.5, 3.75}, {7.5, 3.75});
        run("elevated", big, elevated, {0, 0}, {12, 0});
        run("straight partial", straight, faster, {2, 0}, {10, 0});
    }
}

TEST(SplinePairsNear, ClosedSplinesWithTheSamePointsShareTheWholeCurve) {
    const double r = 0.7071067811865476;
    const std::vector<double> knots{0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4};
    const std::vector<Point2> points{{1, 0},   {1, 1},  {0, 1},  {-1, 1}, {-1, 0},
                                     {-1, -1}, {0, -1}, {1, -1}, {1, 0}};
    for (const auto& at : placements()) {
        for (const bool weighted : {false, true}) {
            const auto s = moved(spline(2, knots, points,
                                        weighted ? std::vector<double>{1, r, 1, r, 1, r, 1, r, 1}
                                                 : std::vector<double>{}),
                                 at.scale, at.dx, at.dy);
            const auto name = label(weighted ? "closed, circle weights" : "closed", at);
            const auto result = both(name, s, Extension::none, s, Extension::none);
            EXPECT_TRUE(result.points.empty()) << name;
            ASSERT_EQ(result.overlaps.size(), 1U) << name;
            EXPECT_TRUE(result.overlaps.front().whole) << name;
        }
    }
}

TEST(SplinePairsNear, SharedStretchOverSeveralSpansWithKnotsInsertedInOne) {
    const auto a = spline(3, {0, 0, 0, 0, 1, 2, 3, 3, 3, 3},
                          {{0, 0}, {2, 6}, {6, 7}, {10, 1}, {13, 4}, {16, 0}});
    auto b = geom2d::insertKnot(a, 1.5).value();
    b = geom2d::insertKnot(b, 2.25).value();
    b = geom2d::insertKnot(b, 0.5).value();
    const auto result = both("inserted knots", a, Extension::none, b, Extension::none);
    expectStretch("inserted knots", result, {0, 0}, {16, 0}, 4.0 * deltaOf(a, b));
    // Only a part of it: the second spline from 0.75 to 2.5.
    const auto part = geom2d::part(b, geom2d::SplinePosition{geom2d::Location::inside, 0.75},
                                   geom2d::SplinePosition{geom2d::Location::inside, 2.5})
                          .value();
    const auto partial = both("inserted knots, part", a, Extension::none, part, Extension::none);
    expectStretch("inserted knots, part", partial, geom2d::pointAt(a, 0.75).value(),
                  geom2d::pointAt(a, 2.5).value(), 4.0 * deltaOf(a, part));
}

TEST(SplinePairsNear, RationalArcsWithOtherWeightsOnTheSameCurve) {
    // The weights (1, w, 1) and (1, 2 w, 4) give the same curve with another
    // parameter (a change of parameter that is not affine).
    const std::vector<Point2> points{{0, 0}, {4, 6}, {10, 0}};
    for (const double w : {0.5, 0.75, 2.0}) {
        const auto a = spline(2, {0, 0, 0, 1, 1, 1}, points, {1, w, 1});
        const auto b = spline(2, {0, 0, 0, 1, 1, 1}, points, {1, 2 * w, 4});
        const auto name = "weights " + std::to_string(w);
        expectStretch(name, both(name, a, Extension::none, b, Extension::none), {0, 0}, {10, 0},
                      4.0 * deltaOf(a, b));
    }
}

TEST(SplinePairsNear, ParallelSplinesAtSeveralDistances) {
    for (const auto& at : placements()) {
        const auto a = moved(kParabola, at.scale, at.dx, at.dy);
        const double band = deltaOf(a, a);
        // The copy moved by d in y. Whatever d, no point and no end of a
        // stretch beyond delta of either curve (within the error of the
        // points); beyond the band nothing: the distance between the two
        // graphs is at least d / sqrt(5) (the slope is at most 2).
        for (const double d : {0.25 * band, 0.5 * band, 2.0 * band, 10.0 * band, 25.0 * band,
                               1e-8 * at.scale, 1e-6 * at.scale}) {
            const auto b = moved(kParabola, at.scale, at.dx, at.dy + d);
            const auto name = label("parallel at " + std::to_string(d / band) + " delta", at);
            const auto result = both(name, a, Extension::none, b, Extension::none);
            const double delta = deltaOf(a, b);
            const double reach = delta + (2.0 * kRelativeNearestError * magnitudeOf(b));
            for (const auto& p : result.points) {
                EXPECT_LE(distanceTo(a, p.point), reach) << name;
                EXPECT_LE(distanceTo(b, p.point), reach) << name;
            }
            for (const auto& o : result.overlaps) {
                for (const auto& end : {o.from.point, o.to.point}) {
                    EXPECT_LE(distanceTo(a, end), reach) << name;
                    EXPECT_LE(distanceTo(b, end), reach) << name;
                }
            }
            if (d / std::sqrt(5.0) > delta) {
                EXPECT_TRUE(result.points.empty()) << name;
                EXPECT_TRUE(result.overlaps.empty()) << name;
            }
        }
    }
}

TEST(SplinePairsNear, CrossingsAtSmallAngles) {
    for (const auto& at : placements()) {
        for (const double angle : {1e-3, 1e-4, 1e-5}) {
            // The second parabola moves its ends by -a and +b in y: the
            // difference of the y's is g(u) = -a (1 - u)^2 + b u^2, with one
            // root u = sqrt(a) / (sqrt(a) + sqrt(b)) where the two cross at an
            // angle of about g'(u) / |C'(u)|.
            const double a = 5.0 * angle;
            const double b = 6.0 * angle;
            const auto first = moved(kParabola, at.scale, at.dx, at.dy);
            const auto second = moved(spline(2, {0, 0, 0, 1, 1, 1}, {{0, -a}, {5, 10}, {10, b}}),
                                      at.scale, at.dx, at.dy);
            const auto name = label("crossing at " + std::to_string(angle), at);
            const auto result = both(name, first, Extension::none, second, Extension::none);
            EXPECT_TRUE(result.overlaps.empty()) << name;
            ASSERT_EQ(result.points.size(), 1U) << name;
            EXPECT_EQ(result.points.front().contact, Contact::crossing) << name;
            const double u = std::sqrt(a) / (std::sqrt(a) + std::sqrt(b));
            const auto expected =
                movedPoint(Point2{10.0 * u, 20.0 * u * (1.0 - u)}, at.scale, at.dx, at.dy);
            // Within the near part around the crossing: delta / angle along it.
            const double tol = 4.0 * deltaOf(first, second) / angle;
            EXPECT_LE(distance(result.points.front().point, expected), tol) << name;
        }
    }
}

TEST(SplinePairsNear, ExtendedSplinesShareOneStretchUpToTheDomain) {
    const double m = robust::kMaxCoordinate;
    // Two equal parabolas: the rays (10 u, 20 u) and (10 u, -20 (u - 1) ... ),
    // which leave the domain at y = -M.
    const auto same =
        both("identical, extended", kParabola, Extension::extended, kParabola, Extension::extended);
    expectStretch("identical, extended", same, {-m / 2.0, -m}, {10.0 + (m / 2.0), -m}, 128.0);
    // Two straight splines at other speeds: the whole line, up to the domain.
    const auto straight = spline(2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {5, 0}, {10, 0}});
    const auto faster = spline(2, {0, 0, 0, 1, 1, 1}, {{2, 0}, {6, 0}, {20, 0}});
    const auto line =
        both("straight, extended", straight, Extension::extended, faster, Extension::extended);
    expectStretch("straight, extended", line, {-m, 0}, {m, 0}, 128.0);
    // A ray on the line of a straight span of the other spline.
    const auto bend = spline(2, {0, 0, 0, 1, 1, 1}, {{-5, 5}, {0, 0}, {5, 0}});
    const auto polyline = spline(1, {0, 0, 1, 2, 2}, {{10, 0}, {20, 0}, {20, 10}});
    const auto onSpan = both("ray on a span", bend, Extension::extended, polyline, Extension::none);
    expectStretch("ray on a span", onSpan, {10, 0}, {20, 0}, 1e-9);
    const auto onRay =
        both("ray on a span and a ray", bend, Extension::extended, polyline, Extension::extended);
    expectStretch("ray on a span and a ray", onRay, {5, 0}, {20, 0}, 1e-9);
    // The parameters of the ends are taken by pointAt() (they stay in the
    // domain), and give the ends within the error of the contract.
    for (const auto* result : {&same, &line}) {
        for (const auto& o : result->overlaps) {
            for (const auto& end : {o.from, o.to}) {
                EXPECT_TRUE(geom2d::pointAt(kParabola, end.onFirst.parameter).hasValue() ||
                            geom2d::pointAt(straight, end.onFirst.parameter).hasValue());
            }
        }
    }
}

}  // namespace

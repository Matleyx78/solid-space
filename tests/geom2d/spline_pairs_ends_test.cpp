// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of intersect(), intersectAlong() and fillet() for two splines
// whose common point lies on an end of one of them (stage 0.4, package PS20;
// #486; DECISIONI.md, 2026-12-08, "Due spline con un estremo in comune").
// Every pair is also tried with the inputs swapped, which must give the same
// points and stretches, bit for bit (#342). The cases of [0.4-RS20] are in
// tests/corpus/; here they come again scaled, moved, with other knots and with
// every combination of the extensions.

#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/geom2d/tangency.hpp"
#include "solid_space/robust/point.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::AnyCurve;
using solid_space::geom2d::AnyIntersectionPoint;
using solid_space::geom2d::AnyIntersections;
using solid_space::geom2d::AnyOverlap;
using solid_space::geom2d::Contact;
using solid_space::geom2d::Extension;
using solid_space::geom2d::KeptPart;
using solid_space::geom2d::kRelativeNearestError;
using solid_space::geom2d::kRelativeSplineBand;
using solid_space::geom2d::Spline;
using solid_space::geom2d::TangencyOutcome;
using solid_space::robust::Point2;

namespace geom2d = solid_space::geom2d;

constexpr std::array<Extension, 2> kExtensions{Extension::none, Extension::extended};

std::uint64_t bits(double value) {
    return std::bit_cast<std::uint64_t>(value);
}

bool sameBits(Point2 a, Point2 b) {
    return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y);
}

std::string nameOf(const std::string& name, Extension first, Extension second) {
    const auto word = [](Extension e) {
        return e == Extension::extended ? "extended" : "none";
    };
    return name + " [" + word(first) + ", " + word(second) + "]";
}

AnyIntersections once(const std::string& name, const Spline& one, Extension ea, const Spline& other,
                      Extension eb) {
    const auto result = geom2d::intersect(AnyCurve{one}, ea, AnyCurve{other}, eb);
    EXPECT_TRUE(result.hasValue()) << name;
    return result.hasValue() ? result.value() : AnyIntersections{};
}

// Both orders of the inputs: the swapped result must hold the same points and
// stretches, bit for bit (#342).
AnyIntersections both(const std::string& name, const Spline& first, Extension firstExtension,
                      const Spline& second, Extension secondExtension) {
    const auto result = once(name, first, firstExtension, second, secondExtension);
    const auto swapped = once(name + " (swapped)", second, secondExtension, first, firstExtension);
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
                return o.whole == q.whole &&
                       ((sameBits(o.from.point, q.from.point) &&
                         sameBits(o.to.point, q.to.point)) ||
                        (sameBits(o.from.point, q.to.point) && sameBits(o.to.point, q.from.point)));
            });
        EXPECT_TRUE(found) << name << ": a stretch is not in the swapped result";
    }
    return result;
}

// Clamped knots on [low, low + 1] for `count` control points of degree
// `degree`, with the inner knots evenly spread.
std::vector<double> clamped(int degree, std::size_t count, double low) {
    std::vector<double> knots(static_cast<std::size_t>(degree) + 1, low);
    const std::size_t inner = count - static_cast<std::size_t>(degree) - 1;
    for (std::size_t i = 1; i <= inner; ++i) {
        knots.push_back(low + (static_cast<double>(i) / static_cast<double>(inner + 1)));
    }
    knots.insert(knots.end(), static_cast<std::size_t>(degree) + 1, low + 1.0);
    return knots;
}

Spline spline(int degree, std::vector<double> knots, std::vector<Point2> points) {
    Spline s;
    s.degree = degree;
    s.knots = std::move(knots);
    s.controlPoints = std::move(points);
    return s;
}

Spline open(int degree, std::vector<Point2> points) {
    auto knots = clamped(degree, points.size(), 0.0);
    return spline(degree, std::move(knots), std::move(points));
}

// The place of a case: a scale, a translation and a shift of the knots.
struct Frame {
    std::string name;
    double scale = 1.0;
    Point2 shift{0.0, 0.0};
    double knotShift = 0.0;
};

const std::vector<Frame>& frames() {
    static const std::vector<Frame> kFrames{
        {"as given", 1.0, {0.0, 0.0}, 0.0},          {"scale 1e-3", 1e-3, {0.0, 0.0}, 0.0},
        {"scale 1e4", 1e4, {0.0, 0.0}, 0.0},         {"moved", 1.0, {1e5, 5e4}, 0.0},
        {"knots from 1 to 2", 1.0, {0.0, 0.0}, 1.0},
    };
    return kFrames;
}

Point2 place(const Frame& f, Point2 p) {
    return {f.shift.x + (f.scale * p.x), f.shift.y + (f.scale * p.y)};
}

Spline place(const Frame& f, Spline s) {
    for (auto& p : s.controlPoints) {
        p = place(f, p);
    }
    for (auto& k : s.knots) {
        k += f.knotShift;
    }
    return s;
}

double magnitudeOf(const Spline& s) {
    double m = 0.0;
    for (const auto& p : s.controlPoints) {
        m = std::max({m, std::fabs(p.x), std::fabs(p.y)});
    }
    return m;
}

// kRelativeNearestError * max(N, |p|), with room for the roundings of the
// data placed by a frame.
double errorAt(double magnitude, Point2 p) {
    return 8.0 * kRelativeNearestError * std::max({magnitude, std::fabs(p.x), std::fabs(p.y)});
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// The points of the result within the error of p.
std::vector<AnyIntersectionPoint> pointsAt(const AnyIntersections& result, Point2 p,
                                           double magnitude) {
    std::vector<AnyIntersectionPoint> found;
    for (const auto& q : result.points) {
        if (distance(q.point, p) <= errorAt(magnitude, p)) {
            found.push_back(q);
        }
    }
    return found;
}

// --- The cases of [0.4-RS20] -----------------------------------------------------

struct Expected {
    Point2 point;
    Contact contact = Contact::crossing;
};

struct EndCase {
    std::string name;
    Spline first;
    Spline second;
    // The common point at an end, with its parameters (before the frame).
    Point2 common;
    double onFirst = 0.0;
    double onSecond = 0.0;
    // Every point with both splines extended, in order along the first.
    std::vector<Expected> extended;
};

std::vector<EndCase> endCases() {
    const auto line = open(1, {{0, 0}, {10, 0}});
    const auto quadratic = open(2, {{0, 0}, {5, 10}, {10, 0}});
    const auto reversed = open(2, {{10, 0}, {5, 10}, {0, 0}});
    const auto after = open(2, {{10, 0}, {13, 5}, {20, 3}});
    const auto closed =
        spline(2, {0, 0, 0, 1, 2, 3, 3, 3}, {{10, 0}, {14, 6}, {20, 0}, {14, -6}, {10, 0}});
    return {
        {"degree 1 at an angle",
         line,
         open(1, {{10, 0}, {10, 10}}),
         {10, 0},
         1.0,
         0.0,
         {{{10, 0}}}},
        {"end on the interior",
         line,
         open(1, {{10, -5}, {10, 10}}),
         {10, 0},
         1.0,
         1.0 / 3.0,
         {{{10, 0}}}},
        {"degree 2 at an angle", quadratic, after, {10, 0}, 1.0, 0.0, {{{-50, -100}}, {{10, 0}}}},
        {"degree 2, the first reversed",
         reversed,
         after,
         {10, 0},
         0.0,
         0.0,
         {{{10, 0}}, {{-50, -100}}}},
        {"a loop of two splines",
         quadratic,
         open(2, {{10, 0}, {5, -6}, {0, 0}}),
         {10, 0},
         1.0,
         0.0,
         {{{0, 0}}, {{10, 0}}}},
        {"an end on the seam of a closed spline",
         closed,
         line,
         {10, 0},
         0.0,
         1.0,
         {{{10, 0}}, {{18.5, 0}}}},
    };
}

TEST(SplinePairsEnds, Rs20CasesInEveryFrame) {
    for (const auto& c : endCases()) {
        for (const auto& f : frames()) {
            const auto a = place(f, c.first);
            const auto b = place(f, c.second);
            const double m = std::max(magnitudeOf(a), magnitudeOf(b));
            const double paramError = 64.0 * kRelativeNearestError * (1.0 + f.knotShift);
            const auto common = place(f, c.common);
            for (const auto ea : kExtensions) {
                for (const auto eb : kExtensions) {
                    const auto name = nameOf(c.name + ", " + f.name, ea, eb);
                    const auto result = both(name, a, ea, b, eb);
                    EXPECT_TRUE(result.overlaps.empty()) << name;
                    // The common point, once, with its parameters (the seam of
                    // a closed spline at its first parameter, #354).
                    const auto at = pointsAt(result, common, m);
                    ASSERT_EQ(at.size(), 1U) << name;
                    EXPECT_EQ(at[0].contact, Contact::crossing) << name;
                    EXPECT_NEAR(at[0].onFirst.parameter, c.onFirst + f.knotShift, paramError)
                        << name;
                    EXPECT_NEAR(at[0].onSecond.parameter, c.onSecond + f.knotShift, paramError)
                        << name;
                    if (ea != Extension::extended || eb != Extension::extended) {
                        continue;
                    }
                    ASSERT_EQ(result.points.size(), c.extended.size()) << name;
                    for (std::size_t i = 0; i < c.extended.size(); ++i) {
                        const auto p = place(f, c.extended[i].point);
                        EXPECT_LE(distance(result.points[i].point, p), 16.0 * errorAt(m, p))
                            << name << ", point " << i;
                        EXPECT_EQ(result.points[i].contact, c.extended[i].contact)
                            << name << ", point " << i;
                    }
                }
            }
        }
    }
}

// The end of the first on the interior of the second, the second not extended:
// the first crosses it all the same.
TEST(SplinePairsEnds, EndOnTheInteriorOfALimitedSpline) {
    const auto a = open(1, {{0, 0}, {10, 0}});
    const auto b = open(1, {{10, -5}, {10, 10}});
    const auto result = both("end on the interior", a, Extension::extended, b, Extension::none);
    ASSERT_EQ(result.points.size(), 1U);
    EXPECT_EQ(result.points[0].contact, Contact::crossing);
    EXPECT_LE(distance(result.points[0].point, {10, 0}), errorAt(10, {10, 0}));
}

// --- Free contacts: the same tangent, a straight row, a cusp ---------------------

TEST(SplinePairsEnds, SameTangentGivesOneTouchingPoint) {
    const auto a = open(2, {{0, 0}, {5, 10}, {10, 0}});
    const auto b = open(2, {{10, 0}, {12, -4}, {20, -3}});
    for (const auto ea : kExtensions) {
        for (const auto eb : kExtensions) {
            const auto name = nameOf("same tangent", ea, eb);
            const auto result = both(name, a, ea, b, eb);
            EXPECT_TRUE(result.overlaps.empty()) << name;
            ASSERT_EQ(result.points.size(), 1U) << name;
            EXPECT_EQ(result.points[0].contact, Contact::touching) << name;
            EXPECT_LE(distance(result.points[0].point, {10, 0}), errorAt(20, {10, 0})) << name;
        }
    }
}

TEST(SplinePairsEnds, StraightRowGivesAPointOrAStretch) {
    const auto a = open(1, {{0, 0}, {10, 0}});
    const auto b = open(1, {{10, 0}, {20, 0}});
    const auto limited = both("straight row", a, Extension::none, b, Extension::none);
    EXPECT_TRUE(limited.overlaps.empty());
    ASSERT_EQ(limited.points.size(), 1U);
    EXPECT_EQ(limited.points[0].contact, Contact::touching);
    EXPECT_LE(distance(limited.points[0].point, {10, 0}), errorAt(20, {10, 0}));
    // Extended: one stretch, and the junction is not repeated in points.
    for (const auto& [ea, eb] : {std::pair{Extension::extended, Extension::extended},
                                 std::pair{Extension::extended, Extension::none},
                                 std::pair{Extension::none, Extension::extended}}) {
        const auto name = nameOf("straight row", ea, eb);
        const auto result = both(name, a, ea, b, eb);
        EXPECT_EQ(result.overlaps.size(), 1U) << name;
        EXPECT_TRUE(result.points.empty()) << name;
    }
}

TEST(SplinePairsEnds, CuspGivesAPointOrTheStretchOfTheRays) {
    const auto a = open(2, {{0, 0}, {5, 10}, {10, 0}});
    const auto b = open(2, {{10, 0}, {8, 4}, {20, 9}});
    const auto limited = both("cusp", a, Extension::none, b, Extension::none);
    EXPECT_TRUE(limited.overlaps.empty());
    ASSERT_EQ(limited.points.size(), 1U);
    EXPECT_LE(distance(limited.points[0].point, {10, 0}), errorAt(20, {10, 0}));
    // The two rays lie on the same ray from (10, 0): one stretch, no point.
    const auto extended = both("cusp", a, Extension::extended, b, Extension::extended);
    ASSERT_EQ(extended.overlaps.size(), 1U);
    EXPECT_TRUE(extended.points.empty());
    const auto& o = extended.overlaps[0];
    const bool fromJunction = distance(o.from.point, {10, 0}) <= errorAt(20, {10, 0}) ||
                              distance(o.to.point, {10, 0}) <= errorAt(20, {10, 0});
    EXPECT_TRUE(fromJunction);
}

// Stationary ends (repeated control points): the tangent is the direction of
// the ray, not the first derivative, which vanishes.
TEST(SplinePairsEnds, StationaryEndsCross) {
    const auto a = open(3, {{0, 0}, {3, 8}, {10, 0}, {10, 0}});
    const auto b = open(3, {{10, 0}, {10, 0}, {13, 5}, {20, 3}});
    for (const auto ea : kExtensions) {
        for (const auto eb : kExtensions) {
            const auto name = nameOf("stationary ends", ea, eb);
            const auto result = both(name, a, ea, b, eb);
            const auto at = pointsAt(result, {10, 0}, 20);
            ASSERT_EQ(at.size(), 1U) << name;
            EXPECT_EQ(at[0].contact, Contact::crossing) << name;
        }
    }
}

// --- No band grows ----------------------------------------------------------------

// The end of the first at a distance from a vertical spline: with the first
// extended always one point; without, none when the end stops more than delta
// before, one when it goes past.
TEST(SplinePairsEnds, EndNearAnotherSpline) {
    const double delta = kRelativeSplineBand * 10.0;
    const auto b = open(1, {{10, -5}, {10, 10}});
    for (const double offset : {0.1 * delta, 0.7 * delta, 2.0 * delta, 1e-9}) {
        for (const double sign : {-1.0, 1.0}) {
            const double d = sign * offset;
            const auto a = open(1, {{0, 0}, {10.0 + d, 0}});
            const auto label = "end at " + std::to_string(d);
            for (const auto eb : kExtensions) {
                const auto name = nameOf(label, Extension::extended, eb);
                const auto result = both(name, a, Extension::extended, b, eb);
                EXPECT_EQ(result.points.size(), 1U) << name;
                EXPECT_TRUE(result.overlaps.empty()) << name;
            }
            for (const auto eb : kExtensions) {
                const auto name = nameOf(label, Extension::none, eb);
                const auto result = both(name, a, Extension::none, b, eb);
                EXPECT_TRUE(result.overlaps.empty()) << name;
                if (d < -delta) {
                    EXPECT_TRUE(result.points.empty()) << name;
                } else if (d > 0.0) {
                    EXPECT_EQ(result.points.size(), 1U) << name;
                } else {
                    EXPECT_LE(result.points.size(), 1U) << name;
                }
            }
        }
    }
}

// --- intersectAlong and fillet ----------------------------------------------------

TEST(SplinePairsEnds, IntersectAlongCutsAtTheCommonEnd) {
    const auto host = open(2, {{0, 0}, {5, 10}, {10, 0}});
    const std::vector<AnyCurve> cutters{AnyCurve{open(2, {{10, 0}, {13, 5}, {20, 3}})}};
    for (const auto eh : kExtensions) {
        for (const auto ec : kExtensions) {
            const auto name = nameOf("intersectAlong", eh, ec);
            const auto result = geom2d::intersectAlong(AnyCurve{host}, eh, cutters, ec);
            ASSERT_TRUE(result.hasValue()) << name;
            std::size_t atEnd = 0;
            for (const auto& cut : result.value().cuts) {
                if (distance(cut.point, {10, 0}) <= errorAt(20, {10, 0})) {
                    ++atEnd;
                    EXPECT_EQ(cut.cutters.size(), 1U) << name;
                }
            }
            EXPECT_EQ(atEnd, 1U) << name;
        }
    }
}

struct FilletCase {
    std::string name;
    Spline first;
    Point2 pickFirst;
    Spline second;
    Point2 pickSecond;
};

TEST(SplinePairsEnds, FilletOfRadiusZeroAtTheJunction) {
    const std::vector<FilletCase> cases{
        {"degree 1", open(1, {{0, 0}, {10, 0}}), {5, 0}, open(1, {{10, 0}, {10, 10}}), {10, 5}},
        {"degree 2",
         open(2, {{0, 0}, {5, 10}, {10, 0}}),
         {5, 5},
         open(2, {{10, 0}, {13, 5}, {20, 3}}),
         {14, 3}},
    };
    for (const auto& c : cases) {
        for (const auto& f : frames()) {
            for (const bool swap : {false, true}) {
                const auto name = c.name + ", " + f.name + (swap ? ", swapped" : "");
                const auto a = place(f, swap ? c.second : c.first);
                const auto b = place(f, swap ? c.first : c.second);
                const auto pa = place(f, swap ? c.pickSecond : c.pickFirst);
                const auto pb = place(f, swap ? c.pickFirst : c.pickSecond);
                const auto result = geom2d::fillet(AnyCurve{a}, pa, AnyCurve{b}, pb, 0.0);
                ASSERT_TRUE(result.hasValue()) << name;
                const auto& fillet = result.value();
                ASSERT_EQ(fillet.outcome, TangencyOutcome::found) << name;
                const auto corner = place(f, {10, 0});
                const double m = std::max(magnitudeOf(a), magnitudeOf(b));
                EXPECT_LE(distance(fillet.center, corner), errorAt(m, corner)) << name;
                EXPECT_EQ(fillet.keepFirst, swap ? KeptPart::toEnd : KeptPart::fromStart) << name;
                EXPECT_EQ(fillet.keepSecond, swap ? KeptPart::fromStart : KeptPart::toEnd) << name;
            }
        }
    }
}

}  // namespace

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// nearest() of spline.hpp (stage 0.4, package PS7): the distance returned
// against a fine grid of pointAt(), the candidate (ADR 0022, "Verifica"), the
// ends bit for bit, the seam, the diagnoses, on data generated
// deterministically.

#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_meaning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

namespace geom2d = solid_space::geom2d;
using geom2d::Location;
using geom2d::Point2;
using geom2d::Spline;

// A fixed pseudo-random sequence (splitmix64): the same numbers everywhere.
class Sequence {
public:
    explicit Sequence(std::uint64_t seed) : m_state(seed) {}

    std::uint64_t bits() {
        m_state += 0x9e3779b97f4a7c15ULL;
        std::uint64_t z = m_state;
        z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31U);
    }

    // A double in [low, high] with 30 random bits.
    double between(double low, double high) {
        const auto value = static_cast<double>(bits() >> 34U);
        return low + (high - low) * (value / 0x1p30);
    }

    // An integer in [low, high].
    int integer(int low, int high) {
        return low + static_cast<int>(bits() % static_cast<std::uint64_t>(high - low + 1));
    }

private:
    std::uint64_t m_state;
};

// A clamped spline of the given degree with `count` control points around
// `centre`, of size about `size`, rational when asked.
Spline randomSpline(Sequence& sequence, int degree, int count, Point2 centre, double size,
                    bool rational) {
    Spline spline;
    spline.degree = degree;
    for (int i = 0; i < count; ++i) {
        spline.controlPoints.push_back(
            {centre.x + sequence.between(-size, size), centre.y + sequence.between(-size, size)});
    }
    double knot = 0.0;
    for (int i = 0; i <= degree; ++i) {
        spline.knots.push_back(knot);
    }
    for (int i = degree + 1; i < count; ++i) {
        knot += sequence.between(0.5, 2.0);
        spline.knots.push_back(knot);
    }
    knot += sequence.between(0.5, 2.0);
    for (int i = 0; i <= degree; ++i) {
        spline.knots.push_back(knot);
    }
    if (rational) {
        for (int i = 0; i < count; ++i) {
            spline.weights.push_back(sequence.between(0.5, 2.0));
        }
    }
    return spline;
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

double nearestError(const Spline& spline, Point2 p) {
    return geom2d::kRelativeNearestError *
           std::max({geom2d::magnitude(spline).value(), std::fabs(p.x), std::fabs(p.y)});
}

bool sameBits(Point2 a, Point2 b) {
    return std::bit_cast<std::uint64_t>(a.x) == std::bit_cast<std::uint64_t>(b.x) &&
           std::bit_cast<std::uint64_t>(a.y) == std::bit_cast<std::uint64_t>(b.y);
}

// The smallest distance from p to the points of pointAt() on a fine grid of
// the useful interval, ends included.
double gridDistance(const Spline& spline, Point2 p, int steps) {
    const auto meaning = geom2d::detail::checkedSpline(spline, 0);
    const double first = meaning.value().first;
    const double last = meaning.value().last;
    double best = std::numeric_limits<double>::infinity();
    for (int i = 0; i <= steps; ++i) {
        const double u =
            i == steps ? last : first + (last - first) * (static_cast<double>(i) / steps);
        best = std::min(best, distance(p, geom2d::detail::roundedPointAt(meaning.value(), u)));
    }
    return best;
}

// The scales of ADR 0009: near the origin, and far from it.
struct Scale {
    Point2 centre;
    double size = 0.0;
};

constexpr std::array<Scale, 3> kScales{{
    {{0.0, 0.0}, 10.0},
    {{1.0e5, -1.0e5}, 10.0},
    {{-3.0e6, 2.0e6}, 0.01},
}};

// The distance returned is never above the one of a fine grid of pointAt()
// by more than the error; the point, the distance and the parameter agree
// within the error (spline.hpp).
TEST(SplineNearest, NoFartherThanAFineGrid) {
    Sequence sequence(0x5eed0001);
    for (const auto& scale : kScales) {
        for (int trial = 0; trial < 24; ++trial) {
            const int degree = sequence.integer(1, 4);
            const int count = degree + 1 + sequence.integer(0, 4);
            const auto spline =
                randomSpline(sequence, degree, count, scale.centre, scale.size, trial % 2 == 1);
            const Point2 p{scale.centre.x + sequence.between(-2.0, 2.0) * scale.size,
                           scale.centre.y + sequence.between(-2.0, 2.0) * scale.size};
            const auto result = geom2d::nearest(spline, p);
            ASSERT_TRUE(result.hasValue());
            const auto& nearest = result.value();
            const double error = nearestError(spline, p);
            EXPECT_LE(nearest.distance, gridDistance(spline, p, 4000) + 2.0 * error)
                << "trial " << trial;
            EXPECT_NEAR(nearest.distance, distance(p, nearest.point), error);
            const auto at = geom2d::pointAt(spline, nearest.position.parameter);
            ASSERT_TRUE(at.hasValue());
            EXPECT_LE(distance(at.value(), nearest.point), error);
            EXPECT_NE(nearest.position.location, Location::beforeStart);
            EXPECT_NE(nearest.position.location, Location::afterEnd);
        }
    }
}

// nearest() returns one of the feet of perpendicularFeet(), an end or a
// corner (ADR 0022, "Verifica").
TEST(SplineNearest, ReturnsAFootAnEndOrACorner) {
    Sequence sequence(0x5eed0002);
    for (const auto& scale : kScales) {
        for (int trial = 0; trial < 24; ++trial) {
            const int degree = sequence.integer(1, 4);
            const int count = degree + 1 + sequence.integer(0, 4);
            const auto spline =
                randomSpline(sequence, degree, count, scale.centre, scale.size, trial % 3 == 0);
            const Point2 p{scale.centre.x + sequence.between(-2.0, 2.0) * scale.size,
                           scale.centre.y + sequence.between(-2.0, 2.0) * scale.size};
            const auto nearest = geom2d::nearest(spline, p).value();
            const double error = nearestError(spline, p);
            std::vector<Point2> candidates;
            const auto ends = geom2d::endpoints(spline).value();
            candidates.push_back(ends.start);
            candidates.push_back(ends.end);
            const auto meaning = geom2d::detail::checkedSpline(spline, 0);
            for (const auto& corner : geom2d::detail::corners(meaning.value())) {
                candidates.push_back(corner.point);
            }
            for (const auto& foot : geom2d::perpendicularFeet(p, spline).value().points) {
                candidates.push_back(foot.point);
            }
            const bool found = std::ranges::any_of(candidates, [&](Point2 candidate) {
                return distance(candidate, nearest.point) <= 2.0 * error;
            });
            EXPECT_TRUE(found) << "trial " << trial;
        }
    }
}

// Beyond an end of an open spline the end is returned bit for bit, with its
// location and parameter.
TEST(SplineNearest, EndsBitForBit) {
    const Spline spline{3,
                        {0.0, 0.0, 0.0, 0.0, 1.0, 2.0, 2.0, 2.0, 2.0},
                        {{0.1, 0.2}, {1.0, 3.0}, {2.0, -1.0}, {3.0, 2.0}, {4.3, 0.7}},
                        {}};
    const auto ends = geom2d::endpoints(spline).value();
    const auto before = geom2d::nearest(spline, {-5.0, 0.0}).value();
    EXPECT_TRUE(sameBits(before.point, ends.start));
    EXPECT_EQ(before.position.location, Location::atStart);
    EXPECT_EQ(before.position.parameter, 0.0);
    const auto after = geom2d::nearest(spline, {9.0, 0.7}).value();
    EXPECT_TRUE(sameBits(after.point, ends.end));
    EXPECT_EQ(after.position.location, Location::atEnd);
    EXPECT_EQ(after.position.parameter, 2.0);
}

// On a closed spline the seam, when chosen, is atStart with u_p (#354); every
// other point is inside.
TEST(SplineNearest, SeamOfAClosedSpline) {
    // A closed triangle of degree 1 whose seam is a corner.
    const Spline triangle{
        1, {2.0, 2.0, 3.0, 4.0, 5.0, 5.0}, {{0.0, 0.0}, {4.0, 0.0}, {0.0, 4.0}, {0.0, 0.0}}, {}};
    const auto seam = geom2d::nearest(triangle, {-1.0, -2.0}).value();
    EXPECT_TRUE(sameBits(seam.point, {0.0, 0.0}));
    EXPECT_EQ(seam.position.location, Location::atStart);
    EXPECT_EQ(seam.position.parameter, 2.0);
    const auto side = geom2d::nearest(triangle, {2.0, -1.0}).value();
    EXPECT_EQ(side.position.location, Location::inside);
    EXPECT_NEAR(side.position.parameter, 2.5, 1e-12);
    EXPECT_NEAR(side.distance, 1.0, 1e-12);
}

// The exact circle of four rational quarters (weights 1, 1, 2, 2, 4, ...): seen
// from its centre every point is a foot, all at distance 1; from near its centre
// the distance stays within the error of the grid.
TEST(SplineNearest, CircleFromItsCentre) {
    const Spline circle{2,
                        {0.0, 0.0, 0.0, 1.0, 1.0, 2.0, 2.0, 3.0, 3.0, 4.0, 4.0, 4.0},
                        {{1.0, 0.0},
                         {1.0, 1.0},
                         {0.0, 1.0},
                         {-1.0, 1.0},
                         {-1.0, 0.0},
                         {-1.0, -1.0},
                         {0.0, -1.0},
                         {1.0, -1.0},
                         {1.0, 0.0}},
                        {1.0, 1.0, 2.0, 2.0, 4.0, 4.0, 8.0, 8.0, 16.0}};
    const auto centre = geom2d::nearest(circle, {0.0, 0.0}).value();
    EXPECT_NEAR(centre.distance, 1.0, 1e-15);
    for (const Point2 p : {Point2{1e-15, 0.0}, Point2{0.0, -3e-14}, Point2{1e-9, 1e-9}}) {
        const auto result = geom2d::nearest(circle, p).value();
        EXPECT_LE(result.distance, gridDistance(circle, p, 4000) + 2.0 * nearestError(circle, p));
    }
}

// A point on the curve is its own nearest point.
TEST(SplineNearest, PointOnTheCurve) {
    const Spline spline{
        2, {0.0, 0.0, 0.0, 1.0, 1.0, 1.0}, {{0.0, 0.0}, {2.0, 0.0}, {4.0, 4.0}}, {}};
    for (const double u : {0.125, 0.25, 0.5, 0.75}) {
        const Point2 p = geom2d::pointAt(spline, u).value();
        const auto result = geom2d::nearest(spline, p).value();
        EXPECT_LE(result.distance, nearestError(spline, p));
        EXPECT_NEAR(result.position.parameter, u, 1e-12);
    }
}

// The same data give the same bits.
TEST(SplineNearest, Deterministic) {
    Sequence sequence(0x5eed0003);
    for (int trial = 0; trial < 8; ++trial) {
        const auto spline = randomSpline(sequence, 3, 7, {0.0, 0.0}, 10.0, trial % 2 == 0);
        const Point2 p{sequence.between(-20.0, 20.0), sequence.between(-20.0, 20.0)};
        const auto a = geom2d::nearest(spline, p).value();
        const auto b = geom2d::nearest(spline, p).value();
        EXPECT_TRUE(sameBits(a.point, b.point));
        EXPECT_EQ(std::bit_cast<std::uint64_t>(a.distance),
                  std::bit_cast<std::uint64_t>(b.distance));
        EXPECT_EQ(std::bit_cast<std::uint64_t>(a.position.parameter),
                  std::bit_cast<std::uint64_t>(b.position.parameter));
    }
}

TEST(SplineNearest, Diagnoses) {
    const Spline line{1, {0.0, 0.0, 1.0, 1.0}, {{0.0, 0.0}, {4.0, 0.0}}, {}};
    const Spline invalid{1, {0.0, 0.0, 1.0}, {{0.0, 0.0}, {4.0, 0.0}}, {}};
    const Spline point{1, {0.0, 0.0, 1.0, 1.0}, {{1.0, 1.0}, {1.0, 1.0}}, {}};
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto bad = geom2d::nearest(invalid, {nan, 0.0});
    ASSERT_FALSE(bad.hasValue());
    EXPECT_EQ(bad.diagnosis().code, geom2d::DiagnosisCode::invalidValue);
    EXPECT_EQ(bad.diagnosis().input, 0U);
    const auto degenerate = geom2d::nearest(point, {0.0, 0.0});
    ASSERT_FALSE(degenerate.hasValue());
    EXPECT_EQ(degenerate.diagnosis().code, geom2d::DiagnosisCode::degenerateCurve);
    EXPECT_EQ(degenerate.diagnosis().input, 0U);
    const auto notANumber = geom2d::nearest(line, {nan, 0.0});
    ASSERT_FALSE(notANumber.hasValue());
    EXPECT_EQ(notANumber.diagnosis().code, geom2d::DiagnosisCode::invalidValue);
    EXPECT_EQ(notANumber.diagnosis().input, 1U);
    const auto far = geom2d::nearest(line, {0.0, std::nextafter(0x1p50, 0x1p51)});
    ASSERT_FALSE(far.hasValue());
    EXPECT_EQ(far.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
    EXPECT_EQ(far.diagnosis().input, 1U);
}

}  // namespace

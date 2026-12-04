// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// magnitude(), isClosed(), endpoints() and pointAt() of spline.hpp, on data
// generated deterministically: the ends agree bit for bit, and the points
// follow a translation by a power of two and the reversal of the spline
// within the declared error.

#include "solid_space/geom2d/spline.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <vector>

namespace {

using solid_space::geom2d::DiagnosisCode;
using solid_space::geom2d::kRelativePointError;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;

class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    // splitmix64: the same numbers on every system.
    std::uint64_t next() {
        m_state += 0x9e3779b97f4a7c15ULL;
        std::uint64_t z = m_state;
        z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31U);
    }

    /// An integer in [low, high].
    int integer(int low, int high) {
        const std::int64_t width = std::int64_t{high} - std::int64_t{low} + 1;
        const auto range = static_cast<std::uint64_t>(width);
        return low + static_cast<int>(next() % range);
    }

private:
    std::uint64_t m_state;
};

/// A valid spline with dyadic knots and coordinates: clamped (inner knots
/// repeated at most p times) or with strictly increasing knots; optionally
/// rational, and optionally closed (clamped, last control point equal to the
/// first).
Spline randomSpline(Generator& random, int degree, std::size_t count, bool rational, bool clamped,
                    bool closed) {
    const auto p = static_cast<std::size_t>(degree);
    Spline spline;
    spline.degree = degree;
    for (std::size_t i = 0; i < count; ++i) {
        spline.controlPoints.push_back(
            Point2{random.integer(-400, 400) / 8.0, random.integer(-400, 400) / 8.0});
        if (rational) {
            spline.weights.push_back(random.integer(1, 32) / 4.0);
        }
    }
    if (closed) {
        spline.controlPoints.back() = spline.controlPoints.front();
    }
    double knot = random.integer(-16, 16) / 2.0;
    if (!clamped) {
        for (std::size_t i = 0; i < count + p + 1; ++i) {
            spline.knots.push_back(knot);
            knot += random.integer(1, 4) / 2.0;
        }
        return spline;
    }
    spline.knots.assign(p + 1, knot);
    std::size_t run = 0;
    for (std::size_t i = 0; i + p + 1 < count; ++i) {
        int step = random.integer(0, 4);
        if (i == 0 || run >= p) {
            step = std::max(step, 1);
        }
        knot += step / 2.0;
        run = step == 0 ? run + 1 : 1;
        spline.knots.push_back(knot);
    }
    knot += random.integer(1, 4) / 2.0;
    spline.knots.insert(spline.knots.end(), p + 1, knot);
    return spline;
}

std::vector<Spline> generatedSplines() {
    Generator random(325);
    std::vector<Spline> result;
    for (const int degree : std::array{1, 2, 3, 5, 10}) {
        for (int round = 0; round < 4; ++round) {
            const auto count = static_cast<std::size_t>(degree) + 2 +
                               static_cast<std::size_t>(random.integer(0, 5));
            result.push_back(
                randomSpline(random, degree, count, round % 2 == 1, round != 2, round == 3));
        }
    }
    return result;
}

bool sameBits(Point2 a, Point2 b) {
    return std::bit_cast<std::uint64_t>(a.x) == std::bit_cast<std::uint64_t>(b.x) &&
           std::bit_cast<std::uint64_t>(a.y) == std::bit_cast<std::uint64_t>(b.y);
}

double usefulStart(const Spline& spline) {
    return spline.knots[static_cast<std::size_t>(spline.degree)];
}

double usefulEnd(const Spline& spline) {
    return spline.knots[spline.controlPoints.size()];
}

/// Parameters along the useful interval and a little beyond it.
std::vector<double> parameters(const Spline& spline) {
    const double first = usefulStart(spline);
    const double last = usefulEnd(spline);
    std::vector<double> result;
    for (int step = -2; step <= 18; ++step) {
        result.push_back(first + ((last - first) * (step / 16.0)));
    }
    return result;
}

/// The bound of a point within kRelativePointError * max(M, |p|) of an exact
/// point, for two such points of the same exact one.
double twice(double magnitude, Point2 point) {
    return 2.0 * kRelativePointError *
           std::max({magnitude, std::fabs(point.x), std::fabs(point.y)});
}

TEST(Spline, EndpointsArePointAtTheEndsBitForBit) {
    for (const auto& spline : generatedSplines()) {
        const auto ends = solid_space::geom2d::endpoints(spline);
        ASSERT_TRUE(ends.hasValue());
        const auto first = solid_space::geom2d::pointAt(spline, usefulStart(spline));
        const auto last = solid_space::geom2d::pointAt(spline, usefulEnd(spline));
        ASSERT_TRUE(first.hasValue());
        ASSERT_TRUE(last.hasValue());
        EXPECT_TRUE(sameBits(ends.value().start, first.value()));
        EXPECT_TRUE(sameBits(ends.value().end, last.value()));
        const auto closed = solid_space::geom2d::isClosed(spline);
        ASSERT_TRUE(closed.hasValue());
        if (closed.value()) {
            EXPECT_TRUE(sameBits(ends.value().start, ends.value().end));
        }
    }
}

TEST(Spline, ClampedEndsAreTheControlPoints) {
    for (const auto& spline : generatedSplines()) {
        const auto p = static_cast<std::size_t>(spline.degree);
        if (spline.knots[0] != spline.knots[p] ||
            spline.knots.back() != spline.knots[spline.controlPoints.size()]) {
            continue;
        }
        const auto ends = solid_space::geom2d::endpoints(spline);
        ASSERT_TRUE(ends.hasValue());
        EXPECT_TRUE(sameBits(ends.value().start, spline.controlPoints.front()));
        if (!solid_space::geom2d::isClosed(spline).value()) {
            EXPECT_TRUE(sameBits(ends.value().end, spline.controlPoints.back()));
        }
    }
}

TEST(Spline, ClosedSplinesAreDecidedExactly) {
    // Closed when the first and last control points are the same; one ulp
    // apart, open.
    Spline spline{3, {0, 0, 0, 0, 1, 2, 2, 2, 2}, {{0, 0}, {4, 0}, {4, 4}, {0, 4}, {0, 0}}, {}};
    EXPECT_TRUE(solid_space::geom2d::isClosed(spline).value());
    spline.controlPoints.back().x = std::nextafter(0.0, 1.0);
    EXPECT_FALSE(solid_space::geom2d::isClosed(spline).value());
}

TEST(Spline, TranslationByAPowerOfTwo) {
    for (const auto& spline : generatedSplines()) {
        const Point2 shift{0x1p10, -0x1p6};
        Spline moved = spline;
        for (auto& point : moved.controlPoints) {
            point = Point2{point.x + shift.x, point.y + shift.y};
        }
        const auto magnitude = solid_space::geom2d::magnitude(moved);
        ASSERT_TRUE(magnitude.hasValue());
        EXPECT_EQ(solid_space::geom2d::isClosed(moved).value(),
                  solid_space::geom2d::isClosed(spline).value());
        for (const double u : parameters(spline)) {
            const auto original = solid_space::geom2d::pointAt(spline, u);
            const auto translated = solid_space::geom2d::pointAt(moved, u);
            ASSERT_EQ(original.hasValue(), translated.hasValue());
            if (!original.hasValue()) {
                EXPECT_EQ(original.diagnosis().code, translated.diagnosis().code);
                continue;
            }
            // Both lie within the error of the same exact point, translated.
            const Point2 expected{original.value().x + shift.x, original.value().y + shift.y};
            const double bound = twice(magnitude.value(), translated.value());
            EXPECT_NEAR(translated.value().x, expected.x, bound) << u;
            EXPECT_NEAR(translated.value().y, expected.y, bound) << u;
        }
    }
}

TEST(Spline, ReversalGivesTheSameCurveBackward) {
    for (const auto& spline : generatedSplines()) {
        // Knots u'_i = -u_(n+p-i), control points and weights in reverse:
        // C'(-u) = C(u), and the rays swap too.
        Spline reversed = spline;
        std::ranges::reverse(reversed.controlPoints);
        std::ranges::reverse(reversed.weights);
        reversed.knots.clear();
        for (const double knot : std::views::reverse(spline.knots)) {
            reversed.knots.push_back(-knot);
        }
        const double magnitude = solid_space::geom2d::magnitude(spline).value();
        const auto ends = solid_space::geom2d::endpoints(spline).value();
        const auto backward = solid_space::geom2d::endpoints(reversed).value();
        EXPECT_EQ(solid_space::geom2d::isClosed(reversed).value(),
                  solid_space::geom2d::isClosed(spline).value());
        EXPECT_NEAR(backward.start.x, ends.end.x, twice(magnitude, ends.end));
        EXPECT_NEAR(backward.start.y, ends.end.y, twice(magnitude, ends.end));
        EXPECT_NEAR(backward.end.x, ends.start.x, twice(magnitude, ends.start));
        EXPECT_NEAR(backward.end.y, ends.start.y, twice(magnitude, ends.start));
        for (const double u : parameters(spline)) {
            const auto forward = solid_space::geom2d::pointAt(spline, u);
            const auto back = solid_space::geom2d::pointAt(reversed, -u);
            ASSERT_EQ(forward.hasValue(), back.hasValue());
            if (!forward.hasValue()) {
                EXPECT_EQ(forward.diagnosis().code, back.diagnosis().code);
                continue;
            }
            const double bound = twice(magnitude, forward.value());
            EXPECT_NEAR(back.value().x, forward.value().x, bound) << u;
            EXPECT_NEAR(back.value().y, forward.value().y, bound) << u;
        }
    }
}

TEST(Spline, MagnitudeAcceptsADegenerateSpline) {
    const Spline spline{1, {0, 0, 1, 1}, {{-3, 2}, {-3, 2}}, {}};
    EXPECT_EQ(solid_space::geom2d::magnitude(spline).value(), 3.0);
    EXPECT_EQ(solid_space::geom2d::isClosed(spline).diagnosis().code,
              DiagnosisCode::degenerateCurve);
    EXPECT_EQ(solid_space::geom2d::endpoints(spline).diagnosis().code,
              DiagnosisCode::degenerateCurve);
}

TEST(Spline, PointAtChecksTheSplineBeforeTheParameter) {
    const Spline invalid{1, {0, 0, 1}, {{0, 0}, {1, 1}}, {}};
    const auto result =
        solid_space::geom2d::pointAt(invalid, std::numeric_limits<double>::quiet_NaN());
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().input, 0U);
    const Spline valid{1, {0, 0, 1, 1}, {{0, 0}, {1, 1}}, {}};
    const auto nan = solid_space::geom2d::pointAt(valid, std::numeric_limits<double>::quiet_NaN());
    ASSERT_FALSE(nan.hasValue());
    EXPECT_EQ(nan.diagnosis().code, DiagnosisCode::invalidValue);
    EXPECT_EQ(nan.diagnosis().input, 1U);
}

TEST(Spline, RaysContinueWithTheSpeedOfTheEnds) {
    // Degree 1 from (0, 0) to (4, 2) on [0, 2]: speed (2, 1) on both rays.
    const Spline spline{1, {0, 0, 2, 2}, {{0, 0}, {4, 2}}, {}};
    const auto before = solid_space::geom2d::pointAt(spline, -1.0);
    const auto after = solid_space::geom2d::pointAt(spline, 3.0);
    ASSERT_TRUE(before.hasValue());
    ASSERT_TRUE(after.hasValue());
    EXPECT_EQ(before.value().x, -2.0);
    EXPECT_EQ(before.value().y, -1.0);
    EXPECT_EQ(after.value().x, 6.0);
    EXPECT_EQ(after.value().y, 3.0);
}

}  // namespace

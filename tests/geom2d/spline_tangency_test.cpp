// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// tangentsFrom() and perpendicularFeet() of any_tangency.hpp (stage 0.4,
// package PS7): every point returned satisfies its condition within the
// error, the points come in order along the spline, no sign change of the
// condition inside a span is missed; the stretches (#350), the corners
// (#363), a cusp inside a span, on data generated deterministically.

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
using geom2d::SplineSolutions;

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

enum class Kind : std::uint8_t { tangent, perpendicular };

// The point, the first and the second derivative at u (the span after u).
struct Local {
    Point2 point;
    Point2 first;
    Point2 second;
};

Local localAt(const geom2d::detail::SplineMeaning& meaning, double u) {
    const auto values =
        geom2d::detail::derivativesAt(meaning, u, 2, geom2d::detail::SpanSide::after);
    return {{values[0].x.centre, values[0].y.centre},
            {values[1].x.centre, values[1].y.centre},
            {values[2].x.centre, values[2].y.centre}};
}

// The condition with the unit tangent: (C - p) x T or (C - p) . T.
double condition(const Local& local, Point2 p, Kind kind) {
    const double length = std::hypot(local.first.x, local.first.y);
    const double ax = local.point.x - p.x;
    const double ay = local.point.y - p.y;
    const double value = kind == Kind::tangent ? (ax * local.first.y) - (ay * local.first.x)
                                               : (ax * local.first.x) + (ay * local.first.y);
    return value / length;
}

geom2d::Result<SplineSolutions> solve(Kind kind, Point2 p, const Spline& spline) {
    return kind == Kind::tangent ? geom2d::tangentsFrom(p, spline)
                                 : geom2d::perpendicularFeet(p, spline);
}

double errorOf(const Spline& spline, Point2 p) {
    return geom2d::kRelativeNearestError *
           std::max({geom2d::magnitude(spline).value(), std::fabs(p.x), std::fabs(p.y)});
}

// Every point satisfies its condition within the error (moved along the
// curve by at most the error, the unit tangent turns by the curvature times
// the error), and the points come in order along the spline.
void checkPoints(const Spline& spline, Point2 p, Kind kind, const SplineSolutions& solutions) {
    const auto meaning = geom2d::detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const double error = errorOf(spline, p);
    double previous = -std::numeric_limits<double>::infinity();
    for (const auto& solution : solutions.points) {
        const double u = solution.position.parameter;
        EXPECT_LT(previous, u);
        previous = u;
        const auto at = geom2d::pointAt(spline, u).value();
        EXPECT_LE(std::hypot(at.x - solution.point.x, at.y - solution.point.y), error);
        const Local local = localAt(meaning.value(), u);
        const double speed = std::hypot(local.first.x, local.first.y);
        const double turn =
            std::fabs((local.first.x * local.second.y) - (local.first.y * local.second.x)) /
            (speed * speed * speed);
        const double reach = std::hypot(local.point.x - p.x, local.point.y - p.y);
        const double tolerance = 8.0 * error * (1.0 + (turn * reach));
        EXPECT_LE(std::fabs(condition(local, p, kind)), tolerance) << "parameter " << u;
    }
}

// Every robust sign change of the condition between two grid parameters
// strictly inside the same span holds a returned point (or a stretch).
void checkComplete(const Spline& spline, Point2 p, Kind kind, const SplineSolutions& solutions) {
    const auto meaning = geom2d::detail::checkedSpline(spline, 0);
    const double margin = 1e3 * errorOf(spline, p);
    for (const auto& span : meaning.value().spans) {
        constexpr int kSteps = 400;
        double previousU = 0.0;
        double previousValue = 0.0;
        for (int i = 1; i < kSteps; ++i) {
            const double u =
                span.start + (span.end - span.start) * (static_cast<double>(i) / kSteps);
            const double value = condition(localAt(meaning.value(), u), p, kind);
            if (i > 1 && std::fabs(value) > margin && std::fabs(previousValue) > margin &&
                (value > 0.0) != (previousValue > 0.0)) {
                const bool found =
                    std::ranges::any_of(solutions.points,
                                        [&](const geom2d::SplinePoint& point) {
                                            return previousU <= point.position.parameter &&
                                                   point.position.parameter <= u;
                                        }) ||
                    !solutions.stretches.empty();
                EXPECT_TRUE(found) << "between " << previousU << " and " << u;
            }
            previousU = u;
            previousValue = value;
        }
    }
}

struct Scale {
    Point2 centre;
    double size = 0.0;
};

constexpr std::array<Scale, 3> kScales{{
    {{0.0, 0.0}, 10.0},
    {{1.0e5, -1.0e5}, 10.0},
    {{-3.0e6, 2.0e6}, 0.01},
}};

TEST(SplineTangency, TangentsPassThroughThePoint) {
    Sequence sequence(0x7a9e0001);
    for (const auto& scale : kScales) {
        for (int trial = 0; trial < 24; ++trial) {
            const int degree = sequence.integer(1, 4);
            const auto spline = randomSpline(sequence, degree, degree + 1 + sequence.integer(0, 4),
                                             scale.centre, scale.size, trial % 2 == 1);
            const Point2 p{scale.centre.x + sequence.between(-2.0, 2.0) * scale.size,
                           scale.centre.y + sequence.between(-2.0, 2.0) * scale.size};
            const auto result = geom2d::tangentsFrom(p, spline);
            ASSERT_TRUE(result.hasValue());
            checkPoints(spline, p, Kind::tangent, result.value());
            checkComplete(spline, p, Kind::tangent, result.value());
        }
    }
}

TEST(SplineTangency, FeetArePerpendicular) {
    Sequence sequence(0x7a9e0002);
    for (const auto& scale : kScales) {
        for (int trial = 0; trial < 24; ++trial) {
            const int degree = sequence.integer(1, 4);
            const auto spline = randomSpline(sequence, degree, degree + 1 + sequence.integer(0, 4),
                                             scale.centre, scale.size, trial % 2 == 0);
            const Point2 p{scale.centre.x + sequence.between(-2.0, 2.0) * scale.size,
                           scale.centre.y + sequence.between(-2.0, 2.0) * scale.size};
            const auto result = geom2d::perpendicularFeet(p, spline);
            ASSERT_TRUE(result.hasValue());
            checkPoints(spline, p, Kind::perpendicular, result.value());
            checkComplete(spline, p, Kind::perpendicular, result.value());
        }
    }
}

// A point on the curve is a foot of its own perpendicular.
TEST(SplineTangency, PointOnTheCurveIsAFoot) {
    const Spline spline{3,
                        {0.0, 0.0, 0.0, 0.0, 1.0, 2.0, 2.0, 2.0, 2.0},
                        {{0.0, 0.0}, {1.0, 3.0}, {2.0, -1.0}, {3.0, 2.0}, {4.0, 0.0}},
                        {}};
    for (const double u : {0.25, 0.75, 1.5}) {
        const Point2 p = geom2d::pointAt(spline, u).value();
        const auto feet = geom2d::perpendicularFeet(p, spline).value();
        EXPECT_TRUE(std::ranges::any_of(feet.points,
                                        [&](const geom2d::SplinePoint& foot) {
                                            return std::fabs(foot.position.parameter - u) <= 1e-12;
                                        }))
            << "parameter " << u;
    }
}

// A polyline whose segments lie on a line through the point: one stretch over
// the spans, without points (#350).
TEST(SplineTangency, StraightStretchOverSeveralSpans) {
    const Spline line{
        1, {0.0, 0.0, 1.0, 2.0, 3.0, 3.0}, {{0.0, 0.0}, {2.0, 0.0}, {3.0, 0.0}, {3.0, 2.0}}, {}};
    const auto tangents = geom2d::tangentsFrom({-1.0, 0.0}, line).value();
    EXPECT_TRUE(tangents.points.empty());
    ASSERT_EQ(tangents.stretches.size(), 1U);
    const auto& stretch = tangents.stretches.front();
    EXPECT_FALSE(stretch.whole);
    EXPECT_EQ(stretch.from.position.location, Location::atStart);
    EXPECT_EQ(stretch.from.position.parameter, 0.0);
    EXPECT_EQ(stretch.to.position.location, Location::inside);
    EXPECT_EQ(stretch.to.position.parameter, 2.0);
}

// A closed square whose seam lies in the middle of its bottom side: from a
// point on the line of that side, one stretch through the seam (#350).
TEST(SplineTangency, StretchThroughTheSeam) {
    const Spline square{1,
                        {0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 5.0},
                        {{0.0, 0.0}, {2.0, 0.0}, {2.0, 2.0}, {-2.0, 2.0}, {-2.0, 0.0}, {0.0, 0.0}},
                        {}};
    const auto tangents = geom2d::tangentsFrom({5.0, 0.0}, square).value();
    EXPECT_TRUE(tangents.points.empty());
    ASSERT_EQ(tangents.stretches.size(), 1U);
    const auto& stretch = tangents.stretches.front();
    EXPECT_FALSE(stretch.whole);
    EXPECT_EQ(stretch.from.position.parameter, 4.0);
    EXPECT_EQ(stretch.to.position.parameter, 1.0);
}

// The exact circle of four rational quarters, from its centre: the whole
// closed spline is one stretch of feet, from its start (#350, #354).
TEST(SplineTangency, WholeCircleFromItsCentre) {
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
    const auto feet = geom2d::perpendicularFeet({0.0, 0.0}, circle).value();
    EXPECT_TRUE(feet.points.empty());
    ASSERT_EQ(feet.stretches.size(), 1U);
    EXPECT_TRUE(feet.stretches.front().whole);
    EXPECT_EQ(feet.stretches.front().from.position.location, Location::atStart);
    EXPECT_EQ(feet.stretches.front().from.position.parameter, 0.0);
    // Two feet from another point: the nearest and the farthest point.
    const auto two = geom2d::perpendicularFeet({0.5, 0.0}, circle).value();
    EXPECT_TRUE(two.stretches.empty());
    ASSERT_EQ(two.points.size(), 2U);
    EXPECT_EQ(two.points[0].position.location, Location::atStart);
    EXPECT_EQ(two.points[0].position.parameter, 0.0);
    EXPECT_NEAR(two.points[1].point.x, -1.0, 1e-13);
}

// A cusp inside a span (C' = 0 at t = 1/2 of the cubic Bezier (0, 0), (1, 1),
// (0, 1), (1, 0); the tangent there is vertical): a solution only when the
// condition holds with the direction of the cusp.
TEST(SplineTangency, CuspInsideASpan) {
    const Spline cusp{3,
                      {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0},
                      {{0.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}, {1.0, 0.0}},
                      {}};
    const Point2 tip{0.5, 0.75};
    const auto listsTip = [&](const SplineSolutions& solutions) {
        return std::ranges::any_of(solutions.points, [&](const geom2d::SplinePoint& point) {
            return std::hypot(point.point.x - tip.x, point.point.y - tip.y) <= 1e-9;
        });
    };
    EXPECT_TRUE(listsTip(geom2d::perpendicularFeet({2.0, 0.75}, cusp).value()));
    EXPECT_FALSE(listsTip(geom2d::perpendicularFeet({2.0, 2.0}, cusp).value()));
    EXPECT_TRUE(listsTip(geom2d::tangentsFrom({0.5, 3.0}, cusp).value()));
    EXPECT_FALSE(listsTip(geom2d::tangentsFrom({2.0, 2.0}, cusp).value()));
}

// At a corner each one-sided tangent counts; a corner that is a foot of
// neither is not listed (#363).
TEST(SplineTangency, Corners) {
    const Spline corner{
        1, {0.0, 0.0, 1.0, 1.0, 2.0, 2.0}, {{-2.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}, {0.0, 2.0}}, {}};
    const auto oneSide = geom2d::perpendicularFeet({0.0, -1.0}, corner).value();
    ASSERT_EQ(oneSide.points.size(), 1U);
    EXPECT_EQ(oneSide.points[0].position.parameter, 1.0);
    EXPECT_EQ(oneSide.points[0].position.location, Location::inside);
    const auto none = geom2d::perpendicularFeet({1.0, -1.0}, corner).value();
    EXPECT_TRUE(none.points.empty());
    EXPECT_TRUE(none.stretches.empty());
}

TEST(SplineTangency, Diagnoses) {
    const Spline line{1, {0.0, 0.0, 1.0, 1.0}, {{0.0, 0.0}, {4.0, 0.0}}, {}};
    const Spline invalid{1, {0.0, 0.0, 1.0}, {{0.0, 0.0}, {4.0, 0.0}}, {}};
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const Kind kind : {Kind::tangent, Kind::perpendicular}) {
        const auto bad = solve(kind, {nan, 0.0}, invalid);
        ASSERT_FALSE(bad.hasValue());
        EXPECT_EQ(bad.diagnosis().code, geom2d::DiagnosisCode::invalidValue);
        EXPECT_EQ(bad.diagnosis().input, 0U);
        const auto notANumber = solve(kind, {0.0, nan}, line);
        ASSERT_FALSE(notANumber.hasValue());
        EXPECT_EQ(notANumber.diagnosis().code, geom2d::DiagnosisCode::invalidValue);
        EXPECT_EQ(notANumber.diagnosis().input, 1U);
        const auto far = solve(kind, {-std::nextafter(0x1p50, 0x1p51), 0.0}, line);
        ASSERT_FALSE(far.hasValue());
        EXPECT_EQ(far.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
        EXPECT_EQ(far.diagnosis().input, 1U);
    }
}

}  // namespace

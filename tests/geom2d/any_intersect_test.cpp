// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of intersect() of any_curve.hpp (stage 0.4, package PS8), on data
// generated in a fixed way: two curves of curves.hpp and an ellipse with a
// curve or another ellipse give the results of intersection.hpp and
// ellipse.hpp bit for bit; swapping the inputs gives the same points; the
// points and their parameters lie within the declared error of both curves;
// the exact forms of any_pairs.hpp round to the listed points. The cases of
// [0.4-RS8a] and [0.4-RS8b] are in tests/corpus/.

#include "any_pairs.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/curves.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/intersection.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <variant>
#include <vector>

namespace {

using solid_space::geom2d::AnyCurve;
using solid_space::geom2d::AnyIntersections;
using solid_space::geom2d::AnyPosition;
using solid_space::geom2d::Arc;
using solid_space::geom2d::Circle;
using solid_space::geom2d::Curve;
using solid_space::geom2d::CurvePosition;
using solid_space::geom2d::DiagnosisCode;
using solid_space::geom2d::Ellipse;
using solid_space::geom2d::Extension;
using solid_space::geom2d::kFullTurn;
using solid_space::geom2d::kRelativeNearestError;
using solid_space::geom2d::PolylineSegment;
using solid_space::geom2d::Segment;
using solid_space::geom2d::Spline;
using solid_space::robust::Point2;

namespace geom2d = solid_space::geom2d;
namespace detail = solid_space::geom2d::detail;

// A fixed linear congruential generator: the same data on every platform.
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    // A double in [low, high), on a grid of 1/1024.
    double next(double low, double high) {
        m_state = (m_state * 6364136223846793005ULL) + 1442695040888963407ULL;
        const auto bits = static_cast<double>(m_state >> 43U);  // 21 bits
        const double unit = bits / 2097152.0;
        return std::round((low + ((high - low) * unit)) * 1024.0) / 1024.0;
    }

    Point2 point(double size) { return {next(-size, size), next(-size, size)}; }

private:
    std::uint64_t m_state;
};

bool sameBits(double a, double b) {
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

bool sameBits(Point2 a, Point2 b) {
    return sameBits(a.x, b.x) && sameBits(a.y, b.y);
}

bool sameBits(const AnyPosition& a, const AnyPosition& b) {
    return a.location == b.location && sameBits(a.parameter, b.parameter);
}

bool samePosition(const AnyPosition& any, const CurvePosition& position) {
    return any.location == position.location && sameBits(any.parameter, position.station);
}

Curve randomCurve(Generator& random, int kind) {
    switch (kind % 4) {
        case 0:
            return Segment{random.point(10.0), random.point(10.0)};
        case 1:
            return Arc{random.point(5.0), random.next(1.0, 8.0), random.next(0.0, 6.0),
                       random.next(-6.0, 6.0)};
        case 2:
            return Circle{random.point(5.0), random.next(1.0, 8.0)};
        default:
            return PolylineSegment{random.point(10.0), random.point(10.0), random.next(-1.5, 1.5)};
    }
}

Ellipse randomEllipse(Generator& random) {
    return Ellipse{random.point(4.0), random.point(8.0), random.next(0.2, 1.0),
                   random.next(0.0, 6.0), random.next(0.0, 12.0)};
}

// A cubic spline through generated control points, open or closed.
Spline randomSpline(Generator& random, bool closed) {
    Spline spline;
    spline.degree = 3;
    const int count = 6;
    for (int i = 0; i < count; ++i) {
        spline.controlPoints.push_back(random.point(10.0));
    }
    if (closed) {
        spline.controlPoints.back() = spline.controlPoints.front();
    }
    spline.knots = {0.0, 0.0, 0.0, 0.0, 1.0, 2.5, 4.0, 4.0, 4.0, 4.0};
    return spline;
}

AnyCurve anyOf(const Curve& curve) {
    return std::visit([](const auto& value) -> AnyCurve { return value; }, curve);
}

// Swapping the inputs gives the same points with the same bits.
void expectSymmetric(const AnyCurve& a, Extension ea, const AnyCurve& b, Extension eb) {
    const auto direct = geom2d::intersect(a, ea, b, eb);
    const auto swapped = geom2d::intersect(b, eb, a, ea);
    ASSERT_EQ(direct.hasValue(), swapped.hasValue());
    if (!direct.hasValue()) {
        return;
    }
    const auto& p = direct.value();
    const auto& q = swapped.value();
    ASSERT_EQ(p.points.size(), q.points.size());
    ASSERT_EQ(p.overlaps.size(), q.overlaps.size());
    EXPECT_EQ(p.omittedBeyondDomain, q.omittedBeyondDomain);
    for (const auto& point : p.points) {
        const bool found = std::any_of(q.points.begin(), q.points.end(), [&](const auto& other) {
            return sameBits(point.point, other.point) && point.contact == other.contact &&
                   sameBits(point.onFirst, other.onSecond) &&
                   sameBits(point.onSecond, other.onFirst);
        });
        EXPECT_TRUE(found);
    }
}

double magnitudeOf(const AnyCurve& curve) {
    return detail::anyMagnitude(curve);
}

// The point of a spline or of an ellipse at a parameter.
std::optional<Point2> pointAtParameter(const AnyCurve& curve, double parameter) {
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        return geom2d::pointAt(*spline, parameter).value();
    }
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        const auto [sine, cosine] = solid_space::robust::sinCos(parameter);
        const auto& a = ellipse->majorAxis;
        const Point2 b{-ellipse->ratio * a.y, ellipse->ratio * a.x};
        return Point2{ellipse->center.x + (a.x * cosine) + (b.x * sine),
                      ellipse->center.y + (a.y * cosine) + (b.y * sine)};
    }
    return std::nullopt;
}

// The parameters of the points give points within the error of them.
void expectParametersNear(const AnyIntersections& result, const AnyCurve& a, const AnyCurve& b) {
    const double magnitude = std::max(magnitudeOf(a), magnitudeOf(b));
    for (const auto& point : result.points) {
        const double size =
            std::max({magnitude, std::fabs(point.point.x), std::fabs(point.point.y)});
        for (const auto& [curve, position] :
             {std::pair{&a, point.onFirst}, std::pair{&b, point.onSecond}}) {
            if (const auto at = pointAtParameter(*curve, position.parameter)) {
                EXPECT_LE(std::hypot(at->x - point.point.x, at->y - point.point.y),
                          2.0 * kRelativeNearestError * size);
            }
        }
    }
}

TEST(AnyIntersect, TwoCurvesGiveIntersectionBitForBit) {
    Generator random(11);
    for (int i = 0; i < 400; ++i) {
        const auto a = randomCurve(random, i);
        const auto b = randomCurve(random, i / 4);
        for (const auto ea : {Extension::none, Extension::extended}) {
            for (const auto eb : {Extension::none, Extension::extended}) {
                const auto expected = geom2d::intersect(a, ea, b, eb);
                const auto actual = geom2d::intersect(anyOf(a), ea, anyOf(b), eb);
                ASSERT_EQ(expected.hasValue(), actual.hasValue());
                if (!expected.hasValue()) {
                    EXPECT_EQ(expected.diagnosis().code, actual.diagnosis().code);
                    EXPECT_EQ(expected.diagnosis().input, actual.diagnosis().input);
                    continue;
                }
                const auto& e = expected.value();
                const auto& r = actual.value();
                ASSERT_EQ(e.points.size(), r.points.size());
                ASSERT_EQ(e.overlaps.size(), r.overlaps.size());
                EXPECT_EQ(e.omittedBeyondDomain, r.omittedBeyondDomain);
                for (std::size_t k = 0; k < e.points.size(); ++k) {
                    EXPECT_TRUE(sameBits(e.points[k].point, r.points[k].point));
                    EXPECT_EQ(e.points[k].contact, r.points[k].contact);
                    EXPECT_TRUE(samePosition(r.points[k].onFirst, e.points[k].onFirst));
                    EXPECT_TRUE(samePosition(r.points[k].onSecond, e.points[k].onSecond));
                }
                for (std::size_t k = 0; k < e.overlaps.size(); ++k) {
                    EXPECT_EQ(e.overlaps[k].whole, r.overlaps[k].whole);
                    EXPECT_TRUE(sameBits(e.overlaps[k].from.point, r.overlaps[k].from.point));
                    EXPECT_TRUE(sameBits(e.overlaps[k].to.point, r.overlaps[k].to.point));
                }
                // The exact forms round to the listed points.
                const auto pair = detail::intersectPair(anyOf(a), ea, anyOf(b), eb).value();
                ASSERT_TRUE(pair.exact);
                ASSERT_EQ(pair.exactPoints.size(), r.points.size());
                for (std::size_t k = 0; k < r.points.size(); ++k) {
                    const auto& form = std::get<detail::ExactPoint>(pair.exactPoints[k]);
                    EXPECT_TRUE(sameBits(detail::nearestPoint(form), r.points[k].point));
                }
            }
        }
    }
}

TEST(AnyIntersect, EllipseAndCurveGiveEllipseIntersectBitForBit) {
    Generator random(23);
    for (int i = 0; i < 300; ++i) {
        const auto ellipse = randomEllipse(random);
        const auto curve = randomCurve(random, i);
        for (const auto ee : {Extension::none, Extension::extended}) {
            for (const auto ec : {Extension::none, Extension::extended}) {
                const auto expected = geom2d::intersect(ellipse, ee, curve, ec);
                const auto actual = geom2d::intersect(AnyCurve{ellipse}, ee, anyOf(curve), ec);
                ASSERT_EQ(expected.hasValue(), actual.hasValue());
                if (!expected.hasValue()) {
                    continue;
                }
                const auto& e = expected.value();
                const auto& r = actual.value();
                ASSERT_EQ(e.points.size(), r.points.size());
                ASSERT_EQ(e.overlaps.size(), r.overlaps.size());
                EXPECT_EQ(e.omittedBeyondDomain, r.omittedBeyondDomain);
                for (std::size_t k = 0; k < e.points.size(); ++k) {
                    EXPECT_TRUE(sameBits(e.points[k].point, r.points[k].point));
                    EXPECT_EQ(e.points[k].contact, r.points[k].contact);
                    EXPECT_EQ(e.points[k].onFirst, r.points[k].onFirst.location);
                    EXPECT_EQ(e.points[k].onSecond, r.points[k].onSecond.location);
                    EXPECT_GE(r.points[k].onFirst.parameter, 0.0);
                    EXPECT_LT(r.points[k].onFirst.parameter, kFullTurn);
                }
                expectParametersNear(r, AnyCurve{ellipse}, anyOf(curve));
                // With the ellipse second: the same points, in order along the
                // curve.
                const auto other = geom2d::intersect(anyOf(curve), ec, AnyCurve{ellipse}, ee);
                ASSERT_TRUE(other.hasValue());
                const auto& s = other.value();
                ASSERT_EQ(s.points.size(), r.points.size());
                for (std::size_t k = 1; k < s.points.size(); ++k) {
                    EXPECT_LE(s.points[k - 1].onFirst.parameter, s.points[k].onFirst.parameter);
                }
                expectSymmetric(AnyCurve{ellipse}, ee, anyOf(curve), ec);
            }
        }
    }
}

TEST(AnyIntersect, TwoEllipsesGiveEllipseIntersectBitForBit) {
    Generator random(37);
    for (int i = 0; i < 200; ++i) {
        const auto a = randomEllipse(random);
        const auto b = randomEllipse(random);
        const auto expected = geom2d::intersect(a, Extension::none, b, Extension::extended);
        const auto actual =
            geom2d::intersect(AnyCurve{a}, Extension::none, AnyCurve{b}, Extension::extended);
        ASSERT_EQ(expected.hasValue(), actual.hasValue());
        if (!expected.hasValue()) {
            continue;
        }
        const auto& e = expected.value();
        const auto& r = actual.value();
        ASSERT_EQ(e.points.size(), r.points.size());
        for (std::size_t k = 0; k < e.points.size(); ++k) {
            EXPECT_TRUE(sameBits(e.points[k].point, r.points[k].point));
            EXPECT_EQ(e.points[k].contact, r.points[k].contact);
        }
        expectParametersNear(r, AnyCurve{a}, AnyCurve{b});
    }
}

// The x coordinates of the points, in the order of the result.
std::vector<double> xsOf(const AnyIntersections& result) {
    std::vector<double> xs;
    xs.reserve(result.points.size());
    for (const auto& point : result.points) {
        xs.push_back(point.point.x);
    }
    return xs;
}

TEST(AnyIntersect, CloseRootsOfACircleAreInExactOrderAlongTheCurve) {
    // The ellipse of semi-axes 2 and 1 with centre (0, 2^-600) and the
    // circle of centre (0, -7) and radius 8 cross at (+-x0, ~1), with
    // x0 = 4 * 2^-300 to first order: two roots of the trace of the circle
    // whose stations are the same double (the listed points are rounded
    // within the error of a point, and differ). The order along the ellipse
    // (counterclockwise from (2, 2^-600)) is exact (ellipse.hpp); both curves
    // are convex, so a counterclockwise arc over the top meets the points in
    // the same order, a clockwise one in the opposite order.
    const Ellipse ellipse{{0.0, std::ldexp(1.0, -600)}, {2.0, 0.0}, 0.5, 0.0, kFullTurn};
    const PolylineSegment clockwise{{-8.0, -7.0}, {8.0, -7.0}, -1.0};
    const PolylineSegment counterclockwise{{8.0, -7.0}, {-8.0, -7.0}, 1.0};
    const auto first =
        geom2d::intersect(AnyCurve{ellipse}, Extension::none, AnyCurve{clockwise}, Extension::none);
    ASSERT_TRUE(first.hasValue());
    const auto alongEllipse = xsOf(first.value());
    ASSERT_EQ(alongEllipse.size(), 2U);
    ASSERT_NE(alongEllipse[0], alongEllipse[1]);
    ASSERT_TRUE(sameBits(first.value().points[0].onSecond.parameter,
                         first.value().points[1].onSecond.parameter));

    const auto cw =
        geom2d::intersect(AnyCurve{clockwise}, Extension::none, AnyCurve{ellipse}, Extension::none);
    ASSERT_TRUE(cw.hasValue());
    EXPECT_EQ(xsOf(cw.value()), (std::vector<double>{alongEllipse[1], alongEllipse[0]}));
    const auto ccw = geom2d::intersect(AnyCurve{counterclockwise}, Extension::none,
                                       AnyCurve{ellipse}, Extension::none);
    ASSERT_TRUE(ccw.hasValue());
    EXPECT_EQ(xsOf(ccw.value()), alongEllipse);
    const auto circle = geom2d::intersect(AnyCurve{Circle{{0.0, -7.0}, 8.0}}, Extension::none,
                                          AnyCurve{ellipse}, Extension::none);
    ASSERT_TRUE(circle.hasValue());
    EXPECT_EQ(xsOf(circle.value()), alongEllipse);
    expectSymmetric(AnyCurve{ellipse}, Extension::none, AnyCurve{clockwise}, Extension::none);
}

TEST(AnyIntersect, RootAndPointAtInfinityAreInExactOrderAlongTheCurve) {
    // The ellipse of centre (0, 0), major axis (0, -2) and ratio 1/2 misses
    // in its rational form the point centre - major = (0, 2). The circle of
    // centre (tau, 1) through it (tau = 2^-300) crosses it there, at
    // (-2 tau, ~2) to first order, and at (+-0.94..., 2/3). The clockwise
    // half from (0, 0) to (2 tau, 2) runs over the left side up to the top:
    // (-0.94..., 2/3), then (-2 tau, ~2), then (0, 2), the opposite of the
    // order along the ellipse (counterclockwise from (0, -2)). The listed
    // point near (-2 tau, 2) is rounded within the error of a point.
    const double tau = std::ldexp(1.0, -300);
    const Ellipse ellipse{{0.0, 0.0}, {0.0, -2.0}, 0.5, 0.0, kFullTurn};
    const PolylineSegment half{{0.0, 0.0}, {2.0 * tau, 2.0}, -1.0};
    const auto first =
        geom2d::intersect(AnyCurve{ellipse}, Extension::none, AnyCurve{half}, Extension::none);
    ASSERT_TRUE(first.hasValue());
    const auto alongEllipse = xsOf(first.value());
    ASSERT_EQ(alongEllipse.size(), 3U);
    EXPECT_EQ(alongEllipse[0], 0.0);
    ASSERT_NE(alongEllipse[1], 0.0);
    EXPECT_LT(alongEllipse[2], -0.9);

    const auto second =
        geom2d::intersect(AnyCurve{half}, Extension::none, AnyCurve{ellipse}, Extension::none);
    ASSERT_TRUE(second.hasValue());
    EXPECT_EQ(xsOf(second.value()),
              (std::vector<double>{alongEllipse[2], alongEllipse[1], alongEllipse[0]}));
    const auto pair =
        detail::intersectPair(AnyCurve{half}, Extension::none, AnyCurve{ellipse}, Extension::none)
            .value();
    ASSERT_EQ(pair.exactPoints.size(), 3U);
    EXPECT_TRUE(std::holds_alternative<detail::EllipseRoot>(pair.exactPoints[0]));
    EXPECT_TRUE(std::holds_alternative<detail::EllipseRoot>(pair.exactPoints[1]));
    EXPECT_TRUE(std::holds_alternative<detail::ExactPoint>(pair.exactPoints[2]));
    EXPECT_EQ(std::get<detail::EllipseRoot>(pair.exactPoints[0]).input, 1U);
    expectSymmetric(AnyCurve{ellipse}, Extension::none, AnyCurve{half}, Extension::none);
}

TEST(AnyIntersect, SplinePairsAreSymmetricAndNearBothCurves) {
    Generator random(53);
    for (int i = 0; i < 15; ++i) {
        const AnyCurve spline = randomSpline(random, i % 3 == 0);
        const std::vector<AnyCurve> others{anyOf(randomCurve(random, i)),
                                           AnyCurve{randomEllipse(random)},
                                           AnyCurve{randomSpline(random, false)}};
        for (const auto& other : others) {
            for (const auto es : {Extension::none, Extension::extended}) {
                for (const auto eo : {Extension::none, Extension::extended}) {
                    const auto result = geom2d::intersect(spline, es, other, eo);
                    ASSERT_TRUE(result.hasValue());
                    expectParametersNear(result.value(), spline, other);
                    expectSymmetric(spline, es, other, eo);
                    const auto pair = detail::intersectPair(spline, es, other, eo).value();
                    EXPECT_FALSE(pair.exact);
                    EXPECT_GT(pair.band, 0.0);
                }
            }
        }
    }
}

TEST(AnyIntersect, SplineAndSegmentCrossAtKnownPoints) {
    // The polyline (0, 0) - (2, 2) - (4, 0) as a spline of degree 1 crosses
    // the line y = 1 at (1, 1) and (3, 1), at u = 0.5 and u = 1.5.
    Spline spline;
    spline.degree = 1;
    spline.knots = {0.0, 0.0, 1.0, 2.0, 2.0};
    spline.controlPoints = {{0.0, 0.0}, {2.0, 2.0}, {4.0, 0.0}};
    const auto result =
        geom2d::intersect(AnyCurve{spline}, Extension::none,
                          AnyCurve{Segment{{-1.0, 1.0}, {5.0, 1.0}}}, Extension::none);
    ASSERT_TRUE(result.hasValue());
    const auto& points = result.value().points;
    ASSERT_EQ(points.size(), 2U);
    EXPECT_NEAR(points[0].point.x, 1.0, 1e-12);
    EXPECT_NEAR(points[1].point.x, 3.0, 1e-12);
    EXPECT_NEAR(points[0].onFirst.parameter, 0.5, 1e-12);
    EXPECT_NEAR(points[1].onFirst.parameter, 1.5, 1e-12);
    EXPECT_NEAR(points[0].onSecond.parameter, 2.0, 1e-12);
    EXPECT_NEAR(points[1].onSecond.parameter, 4.0, 1e-12);
    // The corner at (2, 2) on y = 2: both branches below, a touching point.
    const auto touching =
        geom2d::intersect(AnyCurve{spline}, Extension::none,
                          AnyCurve{Segment{{-1.0, 2.0}, {5.0, 2.0}}}, Extension::none);
    ASSERT_TRUE(touching.hasValue());
    ASSERT_EQ(touching.value().points.size(), 1U);
    EXPECT_EQ(touching.value().points[0].contact, geom2d::Contact::touching);
}

TEST(AnyIntersect, DiagnosesTheFirstInvalidInput) {
    const AnyCurve bad = Segment{{0.0, 0.0}, {0.0, 0.0}};
    const AnyCurve good = Circle{{0.0, 0.0}, 1.0};
    const auto first = geom2d::intersect(bad, Extension::none, good, Extension::none);
    ASSERT_FALSE(first.hasValue());
    EXPECT_EQ(first.diagnosis().code, DiagnosisCode::degenerateCurve);
    EXPECT_EQ(first.diagnosis().input, 0U);
    const auto second = geom2d::intersect(good, Extension::none, bad, Extension::none);
    ASSERT_FALSE(second.hasValue());
    EXPECT_EQ(second.diagnosis().input, 1U);
    Spline spline;
    spline.degree = 2;
    const auto both = geom2d::intersect(AnyCurve{spline}, Extension::none, bad, Extension::none);
    ASSERT_FALSE(both.hasValue());
    EXPECT_EQ(both.diagnosis().input, 0U);
}

}  // namespace

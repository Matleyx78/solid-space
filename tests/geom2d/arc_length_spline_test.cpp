// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// length(), pointAtDistance() and area() of a spline (arc_length.hpp; stage
// 0.4, package PS9). The values of reference are in the corpus (RS9a, RS9b);
// these tests check the properties that tie the functions together.

#include "solid_space/geom2d/arc_length.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

namespace geom2d = solid_space::geom2d;
using geom2d::MeasuredFrom;
using geom2d::Point2;
using geom2d::Spline;

double magnitudeOf(const Spline& spline) {
    const auto result = geom2d::magnitude(spline);
    EXPECT_TRUE(result.hasValue());
    return result.hasValue() ? result.value() : 0.0;
}

double lengthOf(const Spline& spline) {
    const auto result = geom2d::length(spline);
    EXPECT_TRUE(result.hasValue());
    return result.hasValue() ? result.value() : 0.0;
}

// The error that length() may make on this spline.
double lengthError(const Spline& spline, double length) {
    return geom2d::kRelativeLengthError * std::max(magnitudeOf(spline), length);
}

// The same curve run the other way: the knots negated and reversed.
Spline reversed(const Spline& spline) {
    Spline result = spline;
    std::reverse(result.controlPoints.begin(), result.controlPoints.end());
    std::reverse(result.weights.begin(), result.weights.end());
    std::reverse(result.knots.begin(), result.knots.end());
    for (double& knot : result.knots) {
        knot = -knot;
    }
    return result;
}

// A deterministic generator of doubles in [low, high).
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    double next(double low, double high) {
        m_state = (m_state * 6364136223846793005ULL) + 1442695040888963407ULL;
        const double unit = static_cast<double>(m_state >> 11U) * 0x1p-53;
        return low + ((high - low) * unit);
    }

private:
    std::uint64_t m_state;
};

// A clamped spline of the given degree with n control points in a box of
// side `size` around (offset, offset), knots that are not uniform, and
// weights in [1/4, 4] when rational.
Spline generated(Generator& generator, int degree, std::size_t count, double size, double offset,
                 bool rational) {
    Spline spline;
    spline.degree = degree;
    const auto p = static_cast<std::size_t>(degree);
    double knot = 0.0;
    spline.knots.assign(p + 1, knot);
    for (std::size_t i = 0; i + p + 1 < count; ++i) {
        knot += generator.next(0.25, 2.0);
        spline.knots.push_back(knot);
    }
    knot += generator.next(0.25, 2.0);
    spline.knots.insert(spline.knots.end(), p + 1, knot);
    for (std::size_t i = 0; i < count; ++i) {
        spline.controlPoints.push_back(
            Point2{offset + generator.next(0.0, size), offset + generator.next(0.0, size)});
        if (rational) {
            spline.weights.push_back(generator.next(0.25, 4.0));
        }
    }
    return spline;
}

// The splines of the tests: open and closed, nonrational and rational.
std::vector<Spline> examples() {
    std::vector<Spline> result;
    // L4 of autocad-break-lengthen (the corpus case lunghezza-spline-l4).
    result.push_back(
        Spline{3,
               {0.0, 0.0, 0.0, 0.0, 18.38613608129777, 35.58206583225921, 53.19598078606775,
                53.19598078606775, 53.19598078606775, 53.19598078606775},
               {{121.4, 80.6},
                {125.0922012897677, 88.20814332050263},
                {132.2375932730297, 102.9319251577727},
                {146.9705815474059, 76.09413461284541},
                {155.1574255362783, 89.24540615194444},
                {159.3, 95.9}},
               {}});
    // A closed periodic quadratic, not clamped (u_p = 2, u_n = 6).
    result.push_back(Spline{
        2, {0, 1, 2, 3, 4, 5, 6, 7, 8}, {{2, 0}, {0, 2}, {-2, 0}, {0, -2}, {2, 0}, {0, 2}}, {}});
    // The whole circle of radius 3 as four rational quadratic arcs.
    const double h = std::sqrt(0.5);
    result.push_back(
        Spline{2,
               {0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4},
               {{3, 0}, {3, 3}, {0, 3}, {-3, 3}, {-3, 0}, {-3, -3}, {0, -3}, {3, -3}, {3, 0}},
               {1, h, 1, h, 1, h, 1, h, 1}});
    Generator generator(0x5eed0001ULL);
    result.push_back(generated(generator, 3, 9, 10.0, 0.0, false));
    result.push_back(generated(generator, 5, 8, 1.0e5, 1.0e5, true));
    return result;
}

TEST(SplineArcLength, LengthComposesWithPointAtDistance) {
    for (const auto& spline : examples()) {
        const double length = lengthOf(spline);
        const auto ends = geom2d::endpoints(spline);
        const auto closed = geom2d::isClosed(spline);
        ASSERT_TRUE(ends.hasValue());
        ASSERT_TRUE(closed.hasValue());
        const auto first = geom2d::pointAtDistance(spline, MeasuredFrom::start, 0.0);
        const auto other = geom2d::pointAtDistance(spline, MeasuredFrom::start, length);
        const auto back = geom2d::pointAtDistance(spline, MeasuredFrom::end, length);
        ASSERT_TRUE(first.hasValue());
        ASSERT_TRUE(other.hasValue());
        ASSERT_TRUE(back.hasValue());
        // The start, bit for bit, atStart.
        EXPECT_EQ(first.value().point.x, ends.value().start.x);
        EXPECT_EQ(first.value().point.y, ends.value().start.y);
        EXPECT_EQ(first.value().position.location, geom2d::Location::atStart);
        EXPECT_EQ(back.value().point.x, ends.value().start.x);
        EXPECT_EQ(back.value().point.y, ends.value().start.y);
        EXPECT_EQ(back.value().position.location, geom2d::Location::atStart);
        EXPECT_EQ(back.value().position.parameter, first.value().position.parameter);
        // The end, bit for bit: atEnd, or atStart with u_p on a closed spline.
        EXPECT_EQ(other.value().point.x, ends.value().end.x);
        EXPECT_EQ(other.value().point.y, ends.value().end.y);
        if (closed.value()) {
            EXPECT_EQ(other.value().position.location, geom2d::Location::atStart);
            EXPECT_EQ(other.value().position.parameter, first.value().position.parameter);
        } else {
            EXPECT_EQ(other.value().position.location, geom2d::Location::atEnd);
        }
        // The next double, and one well beyond the band, are refused.
        const double beyond = std::nextafter(length, std::numeric_limits<double>::infinity());
        for (const double distance : {beyond, length * (1.0 + 0x1p-30)}) {
            for (const auto from : {MeasuredFrom::start, MeasuredFrom::end}) {
                const auto refused = geom2d::pointAtDistance(spline, from, distance);
                ASSERT_FALSE(refused.hasValue());
                EXPECT_EQ(refused.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
                EXPECT_EQ(refused.diagnosis().input, 1U);
            }
        }
        // The same double every time (ADR 0008, point 5).
        EXPECT_EQ(lengthOf(spline), length);
    }
}

TEST(SplineArcLength, LengthAddsAcrossAKnotRepeatedDegreeTimes) {
    Generator generator(0x5eed0002ULL);
    for (int example = 0; example < 6; ++example) {
        // Degree 3 with the inner knot k repeated three times: the curve goes
        // through control point 3 there, and each half is a slice of the data.
        const bool rational = example % 2 == 1;
        const double k = generator.next(0.5, 2.0);
        const double last = k + generator.next(0.5, 2.0);
        Spline whole{3, {0, 0, 0, 0, k, k, k, last, last, last, last}, {}, {}};
        for (int i = 0; i < 7; ++i) {
            whole.controlPoints.push_back(
                Point2{generator.next(-5.0, 5.0), generator.next(-5.0, 5.0)});
            if (rational) {
                whole.weights.push_back(generator.next(0.5, 2.0));
            }
        }
        const auto slice = [&whole](std::size_t first) {
            Spline part{3,
                        {whole.knots.begin() + static_cast<std::ptrdiff_t>(first),
                         whole.knots.begin() + static_cast<std::ptrdiff_t>(first) + 8},
                        {whole.controlPoints.begin() + static_cast<std::ptrdiff_t>(first),
                         whole.controlPoints.begin() + static_cast<std::ptrdiff_t>(first) + 4},
                        {}};
            if (!whole.weights.empty()) {
                part.weights.assign(whole.weights.begin() + static_cast<std::ptrdiff_t>(first),
                                    whole.weights.begin() + static_cast<std::ptrdiff_t>(first) + 4);
            }
            return part;
        };
        const Spline before = slice(0);
        const Spline after = slice(3);
        const double total = lengthOf(whole);
        const double first = lengthOf(before);
        const double second = lengthOf(after);
        EXPECT_NEAR(
            total, first + second,
            lengthError(whole, total) + lengthError(before, first) + lengthError(after, second))
            << "example " << example;
    }
}

TEST(SplineArcLength, BothEndsReachTheSamePointAndParametersGrow) {
    for (const auto& spline : examples()) {
        const double length = lengthOf(spline);
        const double error = lengthError(spline, length);
        // The station may move by the error of each distance; the points by
        // kRelativePointError; L - d rounds once more.
        const double tolerance = (4.0 * error) + (4.0 * geom2d::kRelativePointError *
                                                  std::max(magnitudeOf(spline), length));
        double previous = -std::numeric_limits<double>::infinity();
        Generator generator(0x5eed0003ULL);
        std::vector<double> distances;
        for (int i = 1; i < 16; ++i) {
            distances.push_back(length * (static_cast<double>(i) + generator.next(-0.4, 0.4)) /
                                16.0);
        }
        for (const double distance : distances) {
            const auto fromStart = geom2d::pointAtDistance(spline, MeasuredFrom::start, distance);
            const auto fromEnd =
                geom2d::pointAtDistance(spline, MeasuredFrom::end, length - distance);
            ASSERT_TRUE(fromStart.hasValue());
            ASSERT_TRUE(fromEnd.hasValue());
            EXPECT_NEAR(fromStart.value().point.x, fromEnd.value().point.x, tolerance);
            EXPECT_NEAR(fromStart.value().point.y, fromEnd.value().point.y, tolerance);
            EXPECT_EQ(fromStart.value().position.location, geom2d::Location::inside);
            const auto at = geom2d::pointAt(spline, fromStart.value().position.parameter);
            ASSERT_TRUE(at.hasValue());
            EXPECT_EQ(at.value().x, fromStart.value().point.x);
            EXPECT_EQ(at.value().y, fromStart.value().point.y);
            EXPECT_GT(fromStart.value().position.parameter, previous);
            previous = fromStart.value().position.parameter;
        }
    }
}

TEST(SplineArcLength, ReversingKeepsLengthAndArea) {
    for (const auto& spline : examples()) {
        const Spline back = reversed(spline);
        const double length = lengthOf(spline);
        const double backLength = lengthOf(back);
        EXPECT_NEAR(length, backLength,
                    lengthError(spline, length) + lengthError(back, backLength));
        const auto area = geom2d::area(spline);
        const auto backArea = geom2d::area(back);
        ASSERT_TRUE(area.hasValue());
        ASSERT_TRUE(backArea.hasValue());
        const double magnitude = magnitudeOf(spline);
        EXPECT_NEAR(area.value(), backArea.value(),
                    2.0 * geom2d::kRelativeAreaError * magnitude * magnitude);
    }
}

TEST(SplineArcLength, EqualWeightsKeepTheArea) {
    // Equal weights do not change the curve: the area is the same, whether
    // the weights are 1 or not (each span is a polynomial arc).
    Generator generator(0x5eed0004ULL);
    const Spline plain = generated(generator, 3, 7, 4.0, -2.0, false);
    Spline weighted = plain;
    weighted.weights.assign(plain.controlPoints.size(), 2.5);
    const auto plainArea = geom2d::area(plain);
    const auto weightedArea = geom2d::area(weighted);
    ASSERT_TRUE(plainArea.hasValue());
    ASSERT_TRUE(weightedArea.hasValue());
    const double magnitude = magnitudeOf(plain);
    EXPECT_NEAR(plainArea.value(), weightedArea.value(),
                2.0 * geom2d::kRelativeAreaError * magnitude * magnitude);
}

TEST(SplineArcLength, DiagnosesTheSplineBeforeTheDistance) {
    const Spline spline{1, {0, 0, 1, 1}, {{0, 0}, {1, 0}}, {}};
    const auto negative = geom2d::pointAtDistance(spline, MeasuredFrom::end, -0x1p-1074);
    ASSERT_FALSE(negative.hasValue());
    EXPECT_EQ(negative.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
    EXPECT_EQ(negative.diagnosis().input, 1U);
    const auto infinite = geom2d::pointAtDistance(spline, MeasuredFrom::start,
                                                  std::numeric_limits<double>::infinity());
    ASSERT_FALSE(infinite.hasValue());
    EXPECT_EQ(infinite.diagnosis().code, geom2d::DiagnosisCode::invalidValue);
    EXPECT_EQ(infinite.diagnosis().input, 1U);

    const Spline point{1, {0, 0, 1, 1}, {{1, 1}, {1, 1}}, {}};
    const auto length = geom2d::length(point);
    const auto area = geom2d::area(point);
    const auto station = geom2d::pointAtDistance(point, MeasuredFrom::start,
                                                 std::numeric_limits<double>::quiet_NaN());
    ASSERT_FALSE(length.hasValue());
    ASSERT_FALSE(area.hasValue());
    ASSERT_FALSE(station.hasValue());
    for (const auto& found : {length.diagnosis(), area.diagnosis(), station.diagnosis()}) {
        EXPECT_EQ(found.code, geom2d::DiagnosisCode::degenerateCurve);
        EXPECT_EQ(found.input, 0U);
    }
}

}  // namespace

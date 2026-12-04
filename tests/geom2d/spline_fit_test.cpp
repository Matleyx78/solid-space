// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// fitSpline() and kinkSpline() (spline_fit.hpp; stage 0.4, package PS5): the
// properties that the contract states, checked on deterministic generated
// data with the meaning of a spline of PS2 (spline_meaning.hpp). The values of
// AutoCAD and the constructed cases are in the corpus ([0.4-RS5a], [0.4-RS5b]).

#include "solid_space/geom2d/spline_fit.hpp"

#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "spline_meaning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace {

using solid_space::geom2d::DiagnosisCode;
using solid_space::geom2d::FitData;
using solid_space::geom2d::fitSpline;
using solid_space::geom2d::kinkSpline;
using solid_space::geom2d::KnotParameterization;
using solid_space::geom2d::kRelativeFitError;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;
namespace detail = solid_space::geom2d::detail;

/// A small deterministic generator (a linear congruential one), so that the
/// data are the same on every system.
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    int integer(int low, int high) {
        m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
        const auto range = static_cast<std::uint64_t>(static_cast<std::int64_t>(high) - low + 1);
        return low + static_cast<int>((m_state >> 33U) % range);
    }

private:
    std::uint64_t m_state;
};

/// Fit points on a grid of 1/8, consecutive ones different, at the given scale.
std::vector<Point2> randomPoints(Generator& random, std::size_t count, double scale) {
    std::vector<Point2> points;
    while (points.size() < count) {
        const Point2 point{random.integer(-400, 400) / 8.0 * scale,
                           random.integer(-400, 400) / 8.0 * scale};
        if (!points.empty() && points.back().x == point.x && points.back().y == point.y) {
            continue;
        }
        if (points.size() + 1 == count && points.front().x == point.x &&
            points.front().y == point.y) {
            continue;
        }
        points.push_back(point);
    }
    return points;
}

std::vector<FitData> generatedFits() {
    Generator random(20261204);
    std::vector<FitData> result;
    for (const auto knots : {KnotParameterization::chord, KnotParameterization::squareRoot,
                             KnotParameterization::uniform}) {
        for (const double scale : {1e-3, 1.0, 1e5}) {
            for (int round = 0; round < 6; ++round) {
                FitData fit;
                fit.knots = knots;
                fit.closed = round >= 4;
                const std::size_t count =
                    (fit.closed ? 3U : 2U) + static_cast<std::size_t>(random.integer(0, 6));
                fit.points = randomPoints(random, count, scale);
                if (round == 1 || round == 3 || round == 5) {
                    fit.startTangent = Point2{static_cast<double>(random.integer(-9, 9)) + 0.5,
                                              static_cast<double>(random.integer(-9, 9))};
                }
                if (round == 2 || round == 3) {
                    fit.endTangent = Point2{static_cast<double>(random.integer(-9, 9)),
                                            static_cast<double>(random.integer(-9, 9)) + 0.5};
                }
                result.push_back(fit);
            }
        }
    }
    return result;
}

double magnitudeOf(const std::vector<Point2>& points) {
    double result = 0.0;
    for (const auto point : points) {
        result = std::max({result, std::fabs(point.x), std::fabs(point.y)});
    }
    return result;
}

bool samePoint(Point2 a, Point2 b) {
    return a.x == b.x && a.y == b.y;
}

/// The fit points Q_0 ... Q_m, with the closing point of a closed fit.
std::vector<Point2> loopPoints(const FitData& fit) {
    auto points = fit.points;
    if (fit.closed && !samePoint(points.back(), points.front())) {
        points.push_back(points.front());
    }
    return points;
}

/// The distinct knots t_0 ... t_m of a clamped fit without corners.
std::vector<double> parametersOf(const Spline& spline) {
    std::vector<double> result;
    for (const double knot : spline.knots) {
        if (result.empty() || result.back() != knot) {
            result.push_back(knot);
        }
    }
    return result;
}

/// The step of the parameter for a distance d between two fit points.
double stepOf(KnotParameterization knots, double d) {
    switch (knots) {
        case KnotParameterization::chord:
            return d;
        case KnotParameterization::squareRoot:
            return std::sqrt(d);
        case KnotParameterization::uniform:
            return 1.0;
    }
    return 1.0;
}

Point2 centre(const detail::IntervalPoint& point) {
    return {point.x.centre, point.y.centre};
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

/// C^(order) at u, from the span on the given side.
Point2 derivative(const detail::SplineMeaning& meaning, double u, int order,
                  detail::SpanSide side) {
    return centre(detail::derivativesAt(meaning, u, order, side)[static_cast<std::size_t>(order)]);
}

/// The distance from q to the curve, by a fine grid of pointAt() and a
/// ternary search around the nearest sample.
double distanceToCurve(const Spline& spline, Point2 q) {
    const auto parameters = parametersOf(spline);
    constexpr int kSamples = 24;
    double best = std::numeric_limits<double>::infinity();
    double bestParameter = parameters.front();
    double step = 0.0;
    for (std::size_t k = 0; k + 1 < parameters.size(); ++k) {
        const double width = parameters[k + 1] - parameters[k];
        for (int i = 0; i <= kSamples; ++i) {
            const double u = parameters[k] + width * i / kSamples;
            const double d = distance(solid_space::geom2d::pointAt(spline, u).value(), q);
            if (d < best) {
                best = d;
                bestParameter = u;
                step = width / kSamples;
            }
        }
    }
    double low = std::max(parameters.front(), bestParameter - step);
    double high = std::min(parameters.back(), bestParameter + step);
    for (int i = 0; i < 60; ++i) {
        const double first = low + (high - low) / 3.0;
        const double second = high - (high - low) / 3.0;
        if (distance(solid_space::geom2d::pointAt(spline, first).value(), q) <
            distance(solid_space::geom2d::pointAt(spline, second).value(), q)) {
            high = second;
        } else {
            low = first;
        }
    }
    return std::min(best,
                    distance(solid_space::geom2d::pointAt(spline, 0.5 * (low + high)).value(), q));
}

bool sameBits(const Spline& a, const Spline& b) {
    if (a.degree != b.degree || a.knots != b.knots || a.weights != b.weights ||
        a.controlPoints.size() != b.controlPoints.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.controlPoints.size(); ++i) {
        if (!samePoint(a.controlPoints[i], b.controlPoints[i])) {
            return false;
        }
    }
    return true;
}

/// The bound of the tests on a point of the curve: well above the declared
/// error of the control points, and of pointAt(), far below any visible
/// change.
double pointBound(double magnitude) {
    return 64.0 * kRelativeFitError * magnitude;
}

// ---------------------------------------------------------------------------
// Tolerance 0

TEST(SplineFit, ReturnsValidClampedCubicsWithTheDeclaredStructure) {
    for (const auto& fit : generatedFits()) {
        const auto result = fitSpline(fit);
        ASSERT_TRUE(result.hasValue());
        const auto& spline = result.value();
        const auto points = loopPoints(fit);
        const std::size_t m = points.size() - 1;
        EXPECT_FALSE(detail::checkSpline(spline, 0).has_value());
        EXPECT_EQ(spline.degree, 3);
        EXPECT_TRUE(spline.weights.empty());
        ASSERT_EQ(spline.controlPoints.size(), m + 3);
        ASSERT_EQ(spline.knots.size(), m + 7);
        EXPECT_EQ(parametersOf(spline).size(), m + 1);
        EXPECT_EQ(spline.knots.front(), 0.0);
        EXPECT_EQ(spline.controlPoints.front().x, points.front().x);
        EXPECT_EQ(spline.controlPoints.front().y, points.front().y);
        EXPECT_EQ(spline.controlPoints.back().x, points.back().x);
        EXPECT_EQ(spline.controlPoints.back().y, points.back().y);
    }
}

TEST(SplineFit, PassesThroughEveryFitPointAtItsParameter) {
    for (const auto& fit : generatedFits()) {
        const auto spline = fitSpline(fit).value();
        const auto points = loopPoints(fit);
        const auto parameters = parametersOf(spline);
        const double bound = pointBound(magnitudeOf(points));
        for (std::size_t k = 0; k < points.size(); ++k) {
            const auto point = solid_space::geom2d::pointAt(spline, parameters[k]).value();
            EXPECT_LE(distance(point, points[k]), bound) << "point " << k;
        }
    }
}

TEST(SplineFit, ParametersFollowTheParameterization) {
    for (const auto& fit : generatedFits()) {
        const auto spline = fitSpline(fit).value();
        const auto points = loopPoints(fit);
        const auto parameters = parametersOf(spline);
        double expected = 0.0;
        for (std::size_t k = 0; k + 1 < points.size(); ++k) {
            const double d = distance(points[k + 1], points[k]);
            expected += stepOf(fit.knots, d);
            EXPECT_NEAR(parameters[k + 1], expected, 1e-12 * expected);
        }
    }
}

TEST(SplineFit, EndConditionsHoldWithTheDerivativesOfTheCurve) {
    for (const auto& fit : generatedFits()) {
        const auto spline = fitSpline(fit).value();
        const auto meaning = detail::checkedSpline(spline, 0);
        ASSERT_TRUE(meaning.hasValue());
        const auto points = loopPoints(fit);
        const auto parameters = parametersOf(spline);
        const double first = parameters.front();
        const double last = parameters.back();
        double sum = 0.0;
        for (std::size_t k = 0; k + 1 < points.size(); ++k) {
            sum += distance(points[k + 1], points[k]);
        }
        const double scale = sum / last;
        // The scale of the second derivatives, for a relative comparison.
        double curvature = 0.0;
        for (const double u : parameters) {
            const auto value = derivative(meaning.value(), u, 2, detail::SpanSide::after);
            curvature = std::max(curvature, std::hypot(value.x, value.y));
        }
        const double secondBound = 1e-9 * std::max(curvature, 1e-300);
        const auto startFirst = derivative(meaning.value(), first, 1, detail::SpanSide::after);
        const auto endFirst = derivative(meaning.value(), last, 1, detail::SpanSide::before);
        const auto startSecond = derivative(meaning.value(), first, 2, detail::SpanSide::after);
        const auto endSecond = derivative(meaning.value(), last, 2, detail::SpanSide::before);
        const auto expectTangent = [&](Point2 actual, Point2 tangent) {
            const double norm = std::hypot(tangent.x, tangent.y);
            const Point2 expected{tangent.x / norm * scale, tangent.y / norm * scale};
            EXPECT_LE(distance(actual, expected), 1e-9 * scale);
        };
        if (fit.closed && !fit.startTangent) {
            EXPECT_LE(distance(startFirst, endFirst),
                      1e-9 * std::hypot(startFirst.x, startFirst.y));
            EXPECT_LE(distance(startSecond, endSecond), secondBound);
            continue;
        }
        if (fit.startTangent) {
            expectTangent(startFirst, *fit.startTangent);
        } else {
            EXPECT_LE(std::hypot(startSecond.x, startSecond.y), secondBound);
        }
        const auto endTangent = fit.closed ? fit.startTangent : fit.endTangent;
        if (endTangent) {
            expectTangent(endFirst, *endTangent);
        } else {
            EXPECT_LE(std::hypot(endSecond.x, endSecond.y), secondBound);
        }
    }
}

TEST(SplineFit, ClosingPointIsTheSameAsLeavingItOut) {
    for (const auto& fit : generatedFits()) {
        if (!fit.closed) {
            continue;
        }
        auto withClosing = fit;
        withClosing.points.push_back(fit.points.front());
        EXPECT_TRUE(sameBits(fitSpline(fit).value(), fitSpline(withClosing).value()));
    }
}

TEST(SplineFit, TangentScaledByAPositiveFactorGivesTheSameSpline) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {3.0, 4.0}, {8.0, 0.0}, {12.0, 5.0}};
    fit.startTangent = Point2{1.0, 2.0};
    fit.endTangent = Point2{2.0, -1.0};
    const auto spline = fitSpline(fit).value();
    fit.startTangent = Point2{0x1p40, 0x1p41};
    fit.endTangent = Point2{0x1p-30, -0x1p-31};
    const auto scaled = fitSpline(fit).value();
    ASSERT_EQ(spline.controlPoints.size(), scaled.controlPoints.size());
    for (std::size_t i = 0; i < spline.controlPoints.size(); ++i) {
        EXPECT_LE(distance(spline.controlPoints[i], scaled.controlPoints[i]),
                  kRelativeFitError * 12.0);
    }
}

TEST(SplineFit, TheSameDataGiveTheSameBits) {
    for (const auto& fit : generatedFits()) {
        EXPECT_TRUE(sameBits(fitSpline(fit).value(), fitSpline(fit).value()));
    }
}

// ---------------------------------------------------------------------------
// Tolerance above 0

TEST(SplineFit, ToleranceKeepsKnotsCountEndsAndEveryPointWithinIt) {
    Generator random(4242);
    for (const auto& base : generatedFits()) {
        const auto points = loopPoints(base);
        const double scale = magnitudeOf(points);
        auto fit = base;
        fit.tolerance = scale * (random.integer(1, 40) / 100.0);
        const auto interpolation = fitSpline(base).value();
        const auto result = fitSpline(fit);
        ASSERT_TRUE(result.hasValue());
        const auto& spline = result.value();
        EXPECT_FALSE(detail::checkSpline(spline, 0).has_value());
        EXPECT_EQ(spline.knots, interpolation.knots);
        ASSERT_EQ(spline.controlPoints.size(), interpolation.controlPoints.size());
        EXPECT_EQ(spline.controlPoints.front().x, points.front().x);
        EXPECT_EQ(spline.controlPoints.front().y, points.front().y);
        EXPECT_EQ(spline.controlPoints.back().x, points.back().x);
        EXPECT_EQ(spline.controlPoints.back().y, points.back().y);
        const double bound = fit.tolerance + pointBound(scale);
        for (std::size_t k = 1; k + 1 < points.size(); ++k) {
            EXPECT_LE(distanceToCurve(spline, points[k]), bound) << "point " << k;
        }
        EXPECT_TRUE(sameBits(spline, fitSpline(fit).value()));
    }
}

TEST(SplineFit, ToleranceStraightensAZigzag) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {1.0, 0.5}, {2.0, -0.5}, {3.0, 0.5}, {4.0, -0.5}, {5.0, 0.0}};
    fit.knots = KnotParameterization::uniform;
    const auto interpolation = fitSpline(fit).value();
    fit.tolerance = 0.5;
    const auto smoothed = fitSpline(fit).value();
    // The inner control points come closer to the line y = 0 than those of
    // the interpolation.
    double before = 0.0;
    double after = 0.0;
    for (std::size_t i = 1; i + 1 < smoothed.controlPoints.size(); ++i) {
        before = std::max(before, std::fabs(interpolation.controlPoints[i].y));
        after = std::max(after, std::fabs(smoothed.controlPoints[i].y));
    }
    EXPECT_LT(after, 0.5 * before);
}

TEST(SplineFit, ToleranceThatWouldCollapseAClosedFitGivesAValidSpline) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}};
    fit.closed = true;
    fit.tolerance = 100.0;
    const auto result = fitSpline(fit);
    ASSERT_TRUE(result.hasValue());
    EXPECT_FALSE(detail::checkSpline(result.value(), 0).has_value());
}

// ---------------------------------------------------------------------------
// Kink

TEST(SplineFit, KinkHasTheCurveOfTheFitWithACornerAtThePoint) {
    for (const auto& fit : generatedFits()) {
        const auto whole = fitSpline(fit).value();
        const auto points = loopPoints(fit);
        const auto parameters = parametersOf(whole);
        const std::size_t m = points.size() - 1;
        const double bound = pointBound(magnitudeOf(points));
        for (std::size_t index = 1; index < m; ++index) {
            const auto result = kinkSpline(fit, index);
            ASSERT_TRUE(result.hasValue());
            const auto& spline = result.value();
            EXPECT_FALSE(detail::checkSpline(spline, 0).has_value());
            ASSERT_EQ(spline.controlPoints.size(), m + 6);
            EXPECT_EQ(std::count(spline.knots.begin(), spline.knots.end(), parameters[index]), 4);
            const auto corner = spline.controlPoints[index + 2];
            const auto twin = spline.controlPoints[index + 3];
            EXPECT_EQ(corner.x, points[index].x);
            EXPECT_EQ(corner.y, points[index].y);
            EXPECT_EQ(twin.x, points[index].x);
            EXPECT_EQ(twin.y, points[index].y);
            for (std::size_t k = 0; k < m; ++k) {
                for (int step = 0; step <= 4; ++step) {
                    const double u =
                        parameters[k] + (parameters[k + 1] - parameters[k]) * step / 4.0;
                    EXPECT_LE(distance(solid_space::geom2d::pointAt(spline, u).value(),
                                       solid_space::geom2d::pointAt(whole, u).value()),
                              bound);
                }
            }
        }
    }
}

TEST(SplineFit, KinkAtTheSeamOfAClosedFitIsTheFit) {
    for (const auto& fit : generatedFits()) {
        if (!fit.closed) {
            continue;
        }
        const auto whole = fitSpline(fit).value();
        EXPECT_TRUE(sameBits(kinkSpline(fit, 0).value(), whole));
        auto withClosing = fit;
        withClosing.points.push_back(fit.points.front());
        EXPECT_TRUE(sameBits(kinkSpline(withClosing, fit.points.size()).value(), whole));
    }
}

TEST(SplineFit, KinkIgnoresTheTolerance) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {3.0, 4.0}, {7.0, 2.0}, {10.0, 5.0}, {14.0, 0.0}};
    const auto exact = kinkSpline(fit, 2).value();
    fit.tolerance = 1.0;
    EXPECT_TRUE(sameBits(kinkSpline(fit, 2).value(), exact));
}

// ---------------------------------------------------------------------------
// Diagnoses

void expectDiagnosis(const solid_space::geom2d::Result<Spline>& result, DiagnosisCode code,
                     std::size_t input) {
    ASSERT_FALSE(result.hasValue());
    EXPECT_EQ(result.diagnosis().code, code);
    EXPECT_EQ(result.diagnosis().input, input);
}

TEST(SplineFit, DiagnosesTheFitDataInOrder) {
    constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    constexpr double kBeyond = 0x1p51;
    FitData fit;
    fit.points = {{kNan, 0.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.points = {{0.0, 0.0}, {1.0, 1.0}};
    fit.endTangent = Point2{kInfinity, 0.0};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.endTangent.reset();
    fit.tolerance = kNan;
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.tolerance = -1.0;
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.tolerance = 0.0;
    fit.points = {{kBeyond, 0.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.points = {{0.0, 0.0}, {1.0, 1.0}, {0.0, 0.0}};
    fit.closed = true;
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.points = {{0.0, 0.0}, {1.0, 1.0}, {2.0, 0.0}, {0.0, 0.0}, {0.0, 0.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.closed = false;
    fit.points = {{kBeyond, 0.0}, {kBeyond, 0.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.points = {{kBeyond, 0.0}, {1.0, 1.0}};
    fit.startTangent = Point2{0.0, 0.0};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::invalidValue, 0);
    fit.startTangent = Point2{kBeyond, -kBeyond};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::outOfDomain, 0);
    fit.points = {{0.0, 0.0}, {1.0, 1.0}};
    EXPECT_TRUE(fitSpline(fit).hasValue());
    fit.tolerance = kBeyond;
    expectDiagnosis(fitSpline(fit), DiagnosisCode::outOfDomain, 0);
}

TEST(SplineFit, KinkDiagnosesTheDataBeforeTheIndex) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {3.0, 4.0}, {7.0, 2.0}};
    expectDiagnosis(kinkSpline(fit, 0), DiagnosisCode::invalidValue, 1);
    expectDiagnosis(kinkSpline(fit, 2), DiagnosisCode::invalidValue, 1);
    expectDiagnosis(kinkSpline(fit, 7), DiagnosisCode::invalidValue, 1);
    EXPECT_TRUE(kinkSpline(fit, 1).hasValue());
    fit.closed = true;
    EXPECT_TRUE(kinkSpline(fit, 2).hasValue());
    expectDiagnosis(kinkSpline(fit, 3), DiagnosisCode::invalidValue, 1);
    fit.tolerance = -1.0;
    expectDiagnosis(kinkSpline(fit, 3), DiagnosisCode::invalidValue, 0);
}

// ---------------------------------------------------------------------------
// Constructions outside the domain (#356, #357)

TEST(SplineFit, KnotsBeyondTheDomainGiveOutOfDomain) {
    FitData fit;
    fit.points = {{-0x1p49, 0.0}, {0x1p49, 0.0}, {-0x1p49, 1.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::outOfDomain, 0);
    expectDiagnosis(kinkSpline(fit, 1), DiagnosisCode::outOfDomain, 0);
}

TEST(SplineFit, ParametersTooCloseGiveOutOfDomainAndFartherOnesASpline) {
    FitData fit;
    fit.points = {{0.0, 0.0}, {0x1p-20, 0.0}, {0x1p30, 0.0}};
    expectDiagnosis(fitSpline(fit), DiagnosisCode::outOfDomain, 0);
    // A step of 2^-43 t_m, beyond the band: a spline, knots increasing.
    fit.points = {{0.0, 0.0}, {0x1p-13, 0.0}, {0x1p30, 0.0}};
    const auto result = fitSpline(fit);
    ASSERT_TRUE(result.hasValue());
    const auto& knots = result.value().knots;
    EXPECT_LT(knots[3], knots[4]);
    EXPECT_LT(knots[4], knots[5]);
    EXPECT_FALSE(detail::checkSpline(result.value(), 0).has_value());
}

TEST(SplineFit, DataBelowTheBoundsNeverGiveARefusedSpline) {
    for (const double scale : {0x1p-60, 0x1p-1000, 0x1p-1070}) {
        FitData fit;
        fit.points = {{0.0, 0.0}, {scale, 0.0}, {0.0, scale}};
        for (const bool closed : {false, true}) {
            fit.closed = closed;
            const auto result = fitSpline(fit);
            if (result.hasValue()) {
                EXPECT_FALSE(detail::checkSpline(result.value(), 0).has_value());
            } else {
                EXPECT_EQ(result.diagnosis().code, DiagnosisCode::outOfDomain);
            }
        }
    }
}

}  // namespace

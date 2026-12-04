// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The prepared form of a spline (spline_meaning.hpp) against an independent
// exact evaluation: the basis functions of Cox and de Boor (Piegl and Tiller,
// The NURBS Book, algorithm A2.2) and the derivative B-spline, in exact
// fractions of dyadic numbers, on data generated deterministically.

#include "spline_meaning.hpp"

#include "exact/dyadic.hpp"
#include "exact/interval.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace detail = solid_space::geom2d::detail;
using solid_space::geom2d::Diagnosis;
using solid_space::geom2d::DiagnosisCode;
using solid_space::geom2d::Point2;
using solid_space::geom2d::Spline;
using solid_space::geom2d::exact::Dyadic;
using solid_space::geom2d::exact::Interval;
using solid_space::robust::Sign;

// ---------------------------------------------------------------------------
// Exact fractions

struct Fraction {
    Dyadic numerator;
    Dyadic denominator = Dyadic(1.0);  // positive
};

Fraction fraction(double value) {
    return Fraction{Dyadic(value), Dyadic(1.0)};
}

Fraction operator+(const Fraction& a, const Fraction& b) {
    return Fraction{(a.numerator * b.denominator) + (b.numerator * a.denominator),
                    a.denominator * b.denominator};
}

Fraction operator-(const Fraction& a, const Fraction& b) {
    return Fraction{(a.numerator * b.denominator) - (b.numerator * a.denominator),
                    a.denominator * b.denominator};
}

Fraction operator*(const Fraction& a, const Fraction& b) {
    return Fraction{a.numerator * b.numerator, a.denominator * b.denominator};
}

Fraction operator/(const Fraction& a, const Fraction& b) {
    Fraction result{a.numerator * b.denominator, a.denominator * b.numerator};
    if (result.denominator.sign() == Sign::negative) {
        result = Fraction{-result.numerator, -result.denominator};
    }
    return result;
}

Sign compare(const Fraction& a, const Fraction& b) {
    return compare(a.numerator * b.denominator, b.numerator * a.denominator);
}

std::optional<DiagnosisCode> codeOf(const std::optional<Diagnosis>& diagnosis) {
    if (!diagnosis) {
        return std::nullopt;
    }
    return diagnosis->code;
}

bool isZero(const Fraction& value) {
    return value.numerator.isZero();
}

/// True when the interval contains the exact value.
bool contains(const Interval& interval, const Fraction& value) {
    if (!solid_space::geom2d::exact::isKnown(interval)) {
        return false;
    }
    const Fraction low = fraction(interval.centre) - fraction(interval.radius);
    const Fraction high = fraction(interval.centre) + fraction(interval.radius);
    return compare(low, value) != Sign::positive && compare(value, high) != Sign::positive;
}

struct FractionPoint {
    Fraction x;
    Fraction y;
};

struct FractionHomogeneous {
    Fraction x;
    Fraction y;
    Fraction w;
};

// ---------------------------------------------------------------------------
// Independent exact evaluation

/// The homogeneous control points (w x, w y, w) and knots of a spline.
struct Homogeneous {
    int degree = 0;
    std::vector<double> knots;
    std::vector<FractionHomogeneous> points;
};

Homogeneous homogeneousOf(const Spline& spline) {
    Homogeneous result{spline.degree, spline.knots, {}};
    for (std::size_t i = 0; i < spline.controlPoints.size(); ++i) {
        const double weight = spline.weights.empty() ? 1.0 : spline.weights[i];
        const auto point = spline.controlPoints[i];
        result.points.push_back(FractionHomogeneous{fraction(point.x) * fraction(weight),
                                                    fraction(point.y) * fraction(weight),
                                                    fraction(weight)});
    }
    return result;
}

/// The derivative B-spline: degree p - 1, control points
/// p (Q_(i+1) - Q_i) / (u_(i+p+1) - u_(i+1)), the knots without the first and
/// the last. Spans of zero length give no control point of any weight: their
/// term is zero (they never hold the parameter).
Homogeneous derivativeOf(const Homogeneous& curve) {
    const auto p = static_cast<std::size_t>(curve.degree);
    Homogeneous result{
        curve.degree - 1, std::vector<double>(curve.knots.begin() + 1, curve.knots.end() - 1), {}};
    const Fraction factor = fraction(static_cast<double>(p));
    for (std::size_t i = 0; i + 1 < curve.points.size(); ++i) {
        const double gap = curve.knots[i + p + 1] - curve.knots[i + 1];
        if (gap == 0.0) {
            result.points.push_back(
                FractionHomogeneous{fraction(0.0), fraction(0.0), fraction(0.0)});
            continue;
        }
        const Fraction scale =
            factor / (fraction(curve.knots[i + p + 1]) - fraction(curve.knots[i + 1]));
        const auto& a = curve.points[i];
        const auto& b = curve.points[i + 1];
        result.points.push_back(
            FractionHomogeneous{(b.x - a.x) * scale, (b.y - a.y) * scale, (b.w - a.w) * scale});
    }
    return result;
}

/// The value at u of the homogeneous curve, from the span k with
/// u_k <= u <= u_(k+1) (the polynomial of that span, also at its ends).
FractionHomogeneous evaluate(const Homogeneous& curve, std::size_t k, double u) {
    const auto p = static_cast<std::size_t>(curve.degree);
    const Fraction t = fraction(u);
    std::vector<Fraction> basis(p + 1, fraction(0.0));
    std::vector<Fraction> left(p + 1, fraction(0.0));
    std::vector<Fraction> right(p + 1, fraction(0.0));
    basis[0] = fraction(1.0);
    for (std::size_t j = 1; j <= p; ++j) {
        left[j] = t - fraction(curve.knots[k + 1 - j]);
        right[j] = fraction(curve.knots[k + j]) - t;
        Fraction saved = fraction(0.0);
        for (std::size_t r = 0; r < j; ++r) {
            const Fraction temp = basis[r] / (right[r + 1] + left[j - r]);
            basis[r] = saved + (right[r + 1] * temp);
            saved = left[j - r] * temp;
        }
        basis[j] = saved;
    }
    FractionHomogeneous result{fraction(0.0), fraction(0.0), fraction(0.0)};
    for (std::size_t r = 0; r <= p; ++r) {
        const auto& point = curve.points[k - p + r];
        result =
            FractionHomogeneous{result.x + (basis[r] * point.x), result.y + (basis[r] * point.y),
                                result.w + (basis[r] * point.w)};
    }
    return result;
}

/// A^(order)(u) on the span that starts at knot k.
FractionHomogeneous homogeneousDerivative(const Spline& spline, std::size_t k, double u,
                                          int order) {
    Homogeneous curve = homogeneousOf(spline);
    std::size_t knot = k;
    for (int j = 0; j < order; ++j) {
        if (curve.degree == 0) {
            return FractionHomogeneous{fraction(0.0), fraction(0.0), fraction(0.0)};
        }
        curve = derivativeOf(curve);
        --knot;
    }
    return evaluate(curve, knot, u);
}

/// C(u), C'(u), ..., C^(order)(u) by the rule of Leibniz on A = W C.
std::vector<FractionPoint> exactDerivatives(const Spline& spline, std::size_t k, double u,
                                            int order) {
    std::vector<FractionHomogeneous> homogeneous;
    for (int j = 0; j <= order; ++j) {
        homogeneous.push_back(homogeneousDerivative(spline, k, u, j));
    }
    std::vector<FractionPoint> result;
    for (std::size_t j = 0; j < homogeneous.size(); ++j) {
        Fraction x = homogeneous[j].x;
        Fraction y = homogeneous[j].y;
        double binomial = 1.0;
        for (std::size_t i = 1; i <= j; ++i) {
            binomial = binomial * static_cast<double>(j - i + 1) / static_cast<double>(i);
            const Fraction factor = fraction(binomial) * homogeneous[i].w;
            x = x - (factor * result[j - i].x);
            y = y - (factor * result[j - i].y);
        }
        result.push_back(FractionPoint{x / homogeneous[0].w, y / homogeneous[0].w});
    }
    return result;
}

bool contains(const detail::IntervalPoint& box, const FractionPoint& point) {
    return contains(box.x, point.x) && contains(box.y, point.y);
}

FractionPoint fractionOf(const detail::ExactPoint& point) {
    EXPECT_TRUE(point.radicand.isZero());
    return FractionPoint{Fraction{point.rational.x, point.weight},
                         Fraction{point.rational.y, point.weight}};
}

bool same(const FractionPoint& a, const FractionPoint& b) {
    return compare(a.x, b.x) == Sign::zero && compare(a.y, b.y) == Sign::zero;
}

// ---------------------------------------------------------------------------
// Deterministic data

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

/// A valid spline: integer knots (clamped or strictly increasing), inner
/// knots of a clamped spline repeated at most p times, coordinates in
/// quarters, weights powers of two from 2^-3 to 2^3 when rational.
Spline randomSpline(Generator& random, int degree, std::size_t count, bool rational, bool clamped) {
    const auto p = static_cast<std::size_t>(degree);
    Spline spline;
    spline.degree = degree;
    for (std::size_t i = 0; i < count; ++i) {
        spline.controlPoints.push_back(
            Point2{random.integer(-64, 64) / 4.0, random.integer(-64, 64) / 4.0});
        if (rational) {
            spline.weights.push_back(std::ldexp(1.0, random.integer(-3, 3)));
        }
    }
    double knot = random.integer(-8, 8);
    if (!clamped) {
        for (std::size_t i = 0; i < count + p + 1; ++i) {
            spline.knots.push_back(knot);
            knot += random.integer(1, 2);
        }
        return spline;
    }
    spline.knots.assign(p + 1, knot);
    std::size_t run = 0;
    for (std::size_t i = 0; i + p + 1 < count; ++i) {
        int step = random.integer(0, 2);
        if (i == 0 || run >= p) {
            step = std::max(step, 1);
        }
        knot += step;
        run = step == 0 ? run + 1 : 1;
        spline.knots.push_back(knot);
    }
    knot += random.integer(1, 2);
    spline.knots.insert(spline.knots.end(), p + 1, knot);
    return spline;
}

std::vector<Spline> generatedSplines() {
    Generator random(20261203);
    std::vector<Spline> result;
    for (const int degree : std::array{1, 2, 3, 5}) {
        for (int round = 0; round < 3; ++round) {
            const auto count = static_cast<std::size_t>(degree) + 1 +
                               static_cast<std::size_t>(random.integer(0, 4));
            result.push_back(randomSpline(random, degree, count, round == 1, round != 2));
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// The prepared form

TEST(SplineMeaning, GeneratedSplinesAreValid) {
    for (const auto& spline : generatedSplines()) {
        EXPECT_FALSE(detail::checkSpline(spline, 0).has_value());
    }
}

TEST(SplineMeaning, BezierArcsContainTheExactCurve) {
    for (const auto& spline : generatedSplines()) {
        const auto meaning = detail::checkedSpline(spline, 0);
        ASSERT_TRUE(meaning.hasValue());
        const auto p = static_cast<std::size_t>(spline.degree);
        for (const auto& span : meaning.value().spans) {
            ASSERT_EQ(span.points.size(), p + 1);
            for (int step = 0; step <= 8; ++step) {
                // u = start + (end - start) step / 8, exact: integer knots.
                const double s = step / 8.0;
                const double u = span.start + ((span.end - span.start) * s);
                const auto exactValue = evaluate(homogeneousOf(spline), span.knot, u);
                // The Bernstein combination of the intervals of the
                // coefficients bounds the exact homogeneous point.
                const Fraction sFraction = fraction(s);
                const Fraction rest = fraction(1.0) - sFraction;
                Fraction lowX = fraction(0.0);
                Fraction highX = fraction(0.0);
                Fraction lowW = fraction(0.0);
                Fraction highW = fraction(0.0);
                double binomial = 1.0;
                for (std::size_t j = 0; j <= p; ++j) {
                    Fraction basis = fraction(binomial);
                    for (std::size_t i = 0; i < j; ++i) {
                        basis = basis * sFraction;
                    }
                    for (std::size_t i = j; i < p; ++i) {
                        basis = basis * rest;
                    }
                    const auto& c = span.points[j];
                    lowX = lowX + (basis * (fraction(c.x.centre) - fraction(c.x.radius)));
                    highX = highX + (basis * (fraction(c.x.centre) + fraction(c.x.radius)));
                    lowW = lowW + (basis * (fraction(c.w.centre) - fraction(c.w.radius)));
                    highW = highW + (basis * (fraction(c.w.centre) + fraction(c.w.radius)));
                    binomial = binomial * static_cast<double>(p - j) / static_cast<double>(j + 1);
                }
                EXPECT_NE(compare(lowX, exactValue.x), Sign::positive);
                EXPECT_NE(compare(exactValue.x, highX), Sign::positive);
                EXPECT_NE(compare(lowW, exactValue.w), Sign::positive);
                EXPECT_NE(compare(exactValue.w, highW), Sign::positive);
                // The exact point agrees with the independent one.
                const auto& homogeneous = exactValue;
                const FractionPoint expected{homogeneous.x / homogeneous.w,
                                             homogeneous.y / homogeneous.w};
                EXPECT_TRUE(same(fractionOf(detail::exactPointAt(meaning.value(), u)), expected));
            }
        }
    }
}

TEST(SplineMeaning, DerivativesContainTheExactOnes) {
    for (const auto& spline : generatedSplines()) {
        const auto meaning = detail::checkedSpline(spline, 0);
        ASSERT_TRUE(meaning.hasValue());
        const int order = std::min(spline.degree, 3);
        for (std::size_t index = 0; index < meaning.value().spans.size(); ++index) {
            const auto& span = meaning.value().spans[index];
            for (int step = 1; step < 4; ++step) {
                const double u = span.start + ((span.end - span.start) * (step / 4.0));
                const auto boxes =
                    detail::derivativesAt(meaning.value(), u, order, detail::SpanSide::after);
                const auto exactValues = exactDerivatives(spline, span.knot, u, order);
                ASSERT_EQ(boxes.size(), exactValues.size());
                for (std::size_t j = 0; j < boxes.size(); ++j) {
                    EXPECT_TRUE(contains(boxes[j], exactValues[j])) << "order " << j;
                }
                // The first nonzero derivative, exact.
                const auto first = detail::firstDerivative(meaning.value(), index, u);
                EXPECT_TRUE(first.has_value());
                const auto derivative = first.value_or(detail::Derivative{});
                const auto all = exactDerivatives(spline, span.knot, u, derivative.order);
                EXPECT_TRUE(same(fractionOf(derivative.value), all.back()));
                for (int j = 1; j < derivative.order; ++j) {
                    const auto& vanishing = all[static_cast<std::size_t>(j)];
                    EXPECT_TRUE(isZero(vanishing.x) && isZero(vanishing.y));
                }
            }
        }
    }
}

TEST(SplineMeaning, OneSidedDerivativesAtAKnot) {
    // A cubic with the inner knot 1 repeated twice: C' is continuous there,
    // C'' is not.
    const Spline spline{
        3, {0, 0, 0, 0, 1, 1, 2, 2, 2, 2}, {{0, 0}, {1, 3}, {3, 4}, {5, 1}, {6, 5}, {8, 0}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto before = detail::derivativesAt(meaning.value(), 1.0, 2, detail::SpanSide::before);
    const auto after = detail::derivativesAt(meaning.value(), 1.0, 2, detail::SpanSide::after);
    const auto left = exactDerivatives(spline, 3, 1.0, 2);
    const auto right = exactDerivatives(spline, 5, 1.0, 2);
    for (std::size_t j = 0; j < 3; ++j) {
        EXPECT_TRUE(contains(before[j], left[j]));
        EXPECT_TRUE(contains(after[j], right[j]));
    }
    EXPECT_FALSE(same(left[2], right[2]));
}

TEST(SplineMeaning, EnvelopeContainsPointsAndDerivatives) {
    for (const auto& spline : generatedSplines()) {
        const auto meaning = detail::checkedSpline(spline, 0);
        ASSERT_TRUE(meaning.hasValue());
        const auto& data = meaning.value();
        const double from = data.first + ((data.last - data.first) / 4.0);
        const double to = data.last - ((data.last - data.first) / 8.0);
        const auto box = detail::envelope(data, from, to);
        for (int step = 0; step <= 16; ++step) {
            const double u = from + ((to - from) * (step / 16.0));
            for (const auto side : {detail::SpanSide::before, detail::SpanSide::after}) {
                const auto knot = data.spans[detail::spanAt(data, u, side)].knot;
                const auto values = exactDerivatives(spline, knot, u, 1);
                EXPECT_TRUE(contains(box.point, values[0]));
                EXPECT_TRUE(contains(box.derivative, values[1]));
            }
        }
        // A shorter stretch gives a narrower envelope.
        const auto narrow = detail::envelope(data, from, from);
        EXPECT_LE(narrow.point.x.radius, box.point.x.radius);
        EXPECT_LE(narrow.point.y.radius, box.point.y.radius);
    }
}

TEST(SplineMeaning, StretchCoefficientsEndOnTheCurve) {
    const Spline spline{2, {0, 0, 0, 2, 4, 4, 4}, {{0, 0}, {2, 4}, {6, 4}, {8, 0}}, {1, 2, 4, 1}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto coefficients = detail::stretchCoefficients(meaning.value(), 0, 0.5, 1.5);
    ASSERT_EQ(coefficients.size(), 3U);
    const auto first = evaluate(homogeneousOf(spline), 2, 0.5);
    const auto last = evaluate(homogeneousOf(spline), 2, 1.5);
    EXPECT_TRUE(contains(coefficients.front().x, first.x));
    EXPECT_TRUE(contains(coefficients.front().w, first.w));
    EXPECT_TRUE(contains(coefficients.back().y, last.y));
    EXPECT_TRUE(contains(coefficients.back().w, last.w));
}

TEST(SplineMeaning, UsedControlPointsAndClamping) {
    // The knot 0 five times for degree 3: P_0 is not used (#335).
    const Spline spline{
        3, {0, 0, 0, 0, 0, 1, 2, 2, 2, 2}, {{9, 9}, {0, 0}, {1, 2}, {3, 2}, {4, 0}, {5, 1}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto& data = meaning.value();
    EXPECT_EQ(data.firstUsed, 1U);
    EXPECT_EQ(data.lastUsed, 5U);
    EXPECT_TRUE(data.clampedStart);
    EXPECT_TRUE(data.clampedEnd);
    EXPECT_EQ(data.magnitude, 9.0);
    EXPECT_EQ(data.spans.size(), 2U);
    EXPECT_EQ(data.start.rounded.x, 0.0);
    EXPECT_EQ(data.end.rounded.x, 5.0);
    EXPECT_FALSE(data.closed);
}

// ---------------------------------------------------------------------------
// Ends, rays and corners

TEST(SplineMeaning, StationaryStartLeavesAlongTheFirstNonzeroDerivative) {
    // The curve stays at (1, -2) on [0, 1]; on [1, 3] it is the Bezier arc
    // (1, -2), (1, -2), (7, 6), (7, 6): C' = 0 and C'' = 6 (6, 8) / 4 at 1.
    const Spline spline{
        3,
        {0, 0, 0, 0, 1, 1, 1, 3, 3, 3, 4, 4, 4, 4},
        {{1, -2}, {1, -2}, {1, -2}, {1, -2}, {1, -2}, {7, 6}, {7, 6}, {7, 6}, {7, 6}, {7, 6}},
        {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto& start = meaning.value().start;
    EXPECT_EQ(start.departure, 1.0);
    EXPECT_EQ(start.derivative.order, 2);
    EXPECT_TRUE(same(fractionOf(start.velocity), FractionPoint{fraction(9.0), fraction(12.0)}));
    // The end is stationary on [3, 4]: it arrives along +C'' at 3, where the
    // arc (1, -2), (1, -2), (7, 6), (7, 6) has C'' = 6 (-6, -8) / 4 and
    // C' = 0, so the velocity is -C'' = (9, 12).
    const auto& end = meaning.value().end;
    EXPECT_EQ(end.departure, 3.0);
    EXPECT_EQ(end.derivative.order, 2);
    EXPECT_TRUE(same(fractionOf(end.velocity), FractionPoint{fraction(9.0), fraction(12.0)}));
    // The speed of both rays is |(9, 12)| = 15.
    const auto speed = detail::lengthOf(start.velocity);
    EXPECT_TRUE(contains(speed, fraction(15.0)));
    EXPECT_LE(speed.radius, 1e-13);
    // The rays: start + (u - 0) V, end + (u - 4) V.
    EXPECT_TRUE(same(fractionOf(detail::extendedPoint(meaning.value(), -0.5)),
                     FractionPoint{fraction(-3.5), fraction(-8.0)}));
    EXPECT_TRUE(same(fractionOf(detail::extendedPoint(meaning.value(), 5.0)),
                     FractionPoint{fraction(16.0), fraction(18.0)}));
}

TEST(SplineMeaning, StartWithZeroDerivativeAndNoStationaryStretch) {
    // P_0 = P_1: C'(0) = 0, C''(0) = 6 (P_2 - P_0) on [0, 1].
    const Spline spline{3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {0, 0}, {2, 1}, {4, 0}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto& start = meaning.value().start;
    EXPECT_EQ(start.departure, 0.0);
    EXPECT_EQ(start.derivative.order, 2);
    EXPECT_TRUE(same(fractionOf(start.velocity), FractionPoint{fraction(12.0), fraction(6.0)}));
    EXPECT_EQ(meaning.value().end.derivative.order, 1);
    EXPECT_TRUE(same(fractionOf(meaning.value().end.velocity),
                     FractionPoint{fraction(6.0), fraction(-3.0)}));
}

TEST(SplineMeaning, UnclampedEndsAreExact) {
    const Spline spline{
        2, {-4, -2, 0, 1, 3, 7, 10, 14}, {{0, 0}, {6, 0}, {2, 9}, {9, -4}, {2, 5}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto& data = meaning.value();
    EXPECT_FALSE(data.clampedStart);
    EXPECT_FALSE(data.clampedEnd);
    // C(0) = (2 P_0 + 4 P_1) / 6 and C(7) = (3 P_3 + 4 P_4) / 7.
    EXPECT_TRUE(same(fractionOf(data.start.point), FractionPoint{fraction(4.0), fraction(0.0)}));
    EXPECT_TRUE(same(fractionOf(data.end.point),
                     FractionPoint{fraction(5.0), fraction(8.0) / fraction(7.0)}));
    EXPECT_NEAR(data.start.rounded.x, 4.0, 1e-14);
    EXPECT_NEAR(data.end.rounded.y, 8.0 / 7.0, 1e-14);
}

TEST(SplineMeaning, ClosedUnclampedSplineHasOneSeam) {
    // A uniform periodic quadratic: the last two control points repeat the
    // first two, so the curve closes at (P_0 + P_1) / 2.
    const Spline spline{
        2, {0, 1, 2, 3, 4, 5, 6, 7, 8}, {{0, 0}, {4, 0}, {4, 4}, {0, 4}, {0, 0}, {4, 0}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    EXPECT_TRUE(meaning.value().closed);
    EXPECT_EQ(meaning.value().start.rounded.x, meaning.value().end.rounded.x);
    EXPECT_EQ(meaning.value().start.rounded.y, meaning.value().end.rounded.y);
    EXPECT_EQ(codeOf(detail::checkParameter(meaning.value(), 1.5, 1)), DiagnosisCode::outOfDomain);
    EXPECT_FALSE(detail::checkParameter(meaning.value(), 2.0, 1).has_value());
}

TEST(SplineMeaning, CornersAtKnotsRepeatedDegreeTimes) {
    // Quadratic, knot 1 repeated twice: the curve passes through P_2 = (2, 2)
    // arriving along P_2 - P_1 and leaving along P_3 - P_2.
    const Spline turn{2, {0, 0, 0, 1, 1, 2, 2, 2}, {{0, 0}, {1, 1}, {2, 2}, {3, 1}, {4, 0}}, {}};
    const auto meaning = detail::checkedSpline(turn, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto found = detail::corners(meaning.value());
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].parameter, 1.0);
    EXPECT_EQ(found[0].point.x, 2.0);
    EXPECT_EQ(found[0].point.y, 2.0);
    EXPECT_TRUE(same(fractionOf(found[0].arriving), FractionPoint{fraction(2.0), fraction(2.0)}));
    EXPECT_TRUE(same(fractionOf(found[0].leaving), FractionPoint{fraction(2.0), fraction(-2.0)}));

    // The same knots with P_1, P_2, P_3 on a line: no corner.
    const Spline straight{
        2, {0, 0, 0, 1, 1, 2, 2, 2}, {{0, 0}, {1, 1}, {2, 2}, {4, 4}, {4, 0}}, {}};
    const auto smooth = detail::checkedSpline(straight, 0);
    ASSERT_TRUE(smooth.hasValue());
    EXPECT_TRUE(detail::corners(smooth.value()).empty());

    // A reversal is a corner too.
    const Spline back{2, {0, 0, 0, 1, 1, 2, 2, 2}, {{0, 0}, {1, 1}, {2, 2}, {1, 1}, {4, 0}}, {}};
    const auto cusp = detail::checkedSpline(back, 0);
    ASSERT_TRUE(cusp.hasValue());
    EXPECT_EQ(detail::corners(cusp.value()).size(), 1U);
}

TEST(SplineMeaning, KinkIsACornerBetweenEqualControlPoints) {
    // Degree 2, knot 1 three times between P_2 = P_3 = (2, 2) (Kink, F9).
    const Spline spline{
        2, {0, 0, 0, 1, 1, 1, 2, 2, 2}, {{0, 0}, {1, 2}, {2, 2}, {2, 2}, {3, 0}, {4, 0}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto found = detail::corners(meaning.value());
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0].point.x, 2.0);
    EXPECT_TRUE(same(fractionOf(found[0].arriving), FractionPoint{fraction(2.0), fraction(0.0)}));
    EXPECT_TRUE(same(fractionOf(found[0].leaving), FractionPoint{fraction(2.0), fraction(-4.0)}));
}

TEST(SplineMeaning, CornerSkipsAStationaryStretch) {
    // Degree 1: a constant span [1, 2] at (1, 1) between two knots repeated
    // once (= p): the curve arrives along (1, 1) and leaves along (1, -1).
    const Spline spline{1, {0, 0, 1, 2, 3, 3}, {{0, 0}, {1, 1}, {1, 1}, {2, 0}}, {}};
    const auto meaning = detail::checkedSpline(spline, 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto found = detail::corners(meaning.value());
    ASSERT_EQ(found.size(), 2U);
    for (const auto& corner : found) {
        EXPECT_TRUE(same(fractionOf(corner.arriving), FractionPoint{fraction(1.0), fraction(1.0)}));
        EXPECT_TRUE(same(fractionOf(corner.leaving), FractionPoint{fraction(1.0), fraction(-1.0)}));
    }
}

TEST(SplineMeaning, RoundedPointWithinTheDeclaredError) {
    Generator random(371);
    for (int round = 0; round < 6; ++round) {
        const int degree = round < 3 ? 10 : 4;
        const auto spline = randomSpline(random, degree, static_cast<std::size_t>(degree) + 3,
                                         round % 2 == 0, round != 1);
        const auto meaning = detail::checkedSpline(spline, 0);
        ASSERT_TRUE(meaning.hasValue());
        const auto& data = meaning.value();
        for (int step = 0; step <= 4; ++step) {
            const double u = data.first + ((data.last - data.first) * (step / 4.0));
            const auto rounded = detail::roundedPointAt(data, u);
            const auto exactValue = fractionOf(detail::exactPointAt(data, u));
            const double magnitude =
                std::max({data.magnitude, std::fabs(rounded.x), std::fabs(rounded.y)});
            const Fraction bound = fraction(solid_space::geom2d::kRelativePointError * magnitude);
            const Fraction dx = fraction(rounded.x) - exactValue.x;
            const Fraction dy = fraction(rounded.y) - exactValue.y;
            EXPECT_NE(compare(dx, bound), Sign::positive);
            EXPECT_NE(compare(fraction(0.0) - dx, bound), Sign::positive);
            EXPECT_NE(compare(dy, bound), Sign::positive);
            EXPECT_NE(compare(fraction(0.0) - dy, bound), Sign::positive);
        }
    }
}

TEST(SplineMeaning, IntervalHullContainsBoth) {
    const Interval a{1.0, 0.5};
    const Interval b{-3.0, 0.25};
    const auto hull = detail::intervalHull(a, b);
    EXPECT_LE(hull.centre - hull.radius, -3.25);
    EXPECT_GE(hull.centre + hull.radius, 1.5);
    EXPECT_FALSE(solid_space::geom2d::exact::isKnown(
        detail::intervalHull(a, solid_space::geom2d::exact::unknownInterval())));
}

// ---------------------------------------------------------------------------
// Checking the data, in the order of spline.hpp

struct DataCase {
    std::string name;
    Spline spline;
    std::optional<DiagnosisCode> expected;
};

Spline base() {
    return Spline{2, {0, 0, 0, 1, 2, 2, 2}, {{0, 0}, {1, 2}, {3, 2}, {4, 0}}, {}};
}

std::vector<DataCase> dataCases() {
    constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    using enum DiagnosisCode;
    std::vector<DataCase> cases;
    const auto add = [&](std::string name, auto change, std::optional<DiagnosisCode> code) {
        Spline spline = base();
        change(spline);
        cases.push_back(DataCase{std::move(name), std::move(spline), code});
    };
    add("valid", [](Spline&) {}, std::nullopt);
    add("degree zero", [](Spline& s) { s.degree = 0; }, invalidValue);
    add("degree eleven", [](Spline& s) { s.degree = 11; }, invalidValue);
    add(
        "too few control points",
        [](Spline& s) {
            s.degree = 4;
            s.knots = {0, 0, 0, 0, 0, 1, 1, 1, 1};
        },
        invalidValue);
    add("knot count", [](Spline& s) { s.knots.push_back(2); }, invalidValue);
    add("weight count", [](Spline& s) { s.weights = {1, 1, 1}; }, invalidValue);
    add(
        "NaN knot before decreasing knots",
        [](Spline& s) {
            s.knots[0] = kNan;
            s.knots[4] = -5;
        },
        invalidValue);
    add("infinite coordinate", [](Spline& s) { s.controlPoints[1].y = kInfinity; }, invalidValue);
    add("infinite weight", [](Spline& s) { s.weights = {1, -kInfinity, 1, 1}; }, invalidValue);
    add("decreasing knots", [](Spline& s) { s.knots = {0, 0, 0, 2, 1, 2, 2}; }, invalidValue);
    add("empty useful interval", [](Spline& s) { s.knots = {0, 1, 1, 1, 1, 1, 2}; }, invalidValue);
    add(
        "inner knot four times",
        [](Spline& s) {
            s.controlPoints = {{0, 0}, {1, 2}, {1, 2}, {1, 2}, {1, 2}, {3, 2}, {4, 0}};
            s.knots = {0, 0, 0, 1, 1, 1, 1, 2, 2, 2};
        },
        invalidValue);
    add(
        "inner knot three times between different points",
        [](Spline& s) {
            s.controlPoints = {{0, 0}, {1, 2}, {2, 2}, {3, 2}, {4, 0}, {5, 0}};
            s.knots = {0, 0, 0, 1, 1, 1, 2, 2, 2};
        },
        invalidValue);
    add(
        "inner knot three times between equal points (Kink)",
        [](Spline& s) {
            s.controlPoints = {{0, 0}, {1, 2}, {2, 2}, {2, 2}, {4, 0}, {5, 0}};
            s.knots = {0, 0, 0, 1, 1, 1, 2, 2, 2};
        },
        std::nullopt);
    add(
        "end knot four times",
        [](Spline& s) {
            s.controlPoints.insert(s.controlPoints.begin(), Point2{7, 7});
            s.knots.insert(s.knots.begin(), 0.0);
        },
        std::nullopt);
    add("zero weight", [](Spline& s) { s.weights = {1, 0, 1, 1}; }, invalidValue);
    add(
        "negative weight before the domain",
        [](Spline& s) {
            s.weights = {1, -1, 1, 1};
            s.controlPoints[0].x = 0x1p51;
        },
        invalidValue);
    add(
        "coordinate beyond the domain", [](Spline& s) { s.controlPoints[3].x = 0x1p51; },
        outOfDomain);
    add(
        "knot beyond the domain", [](Spline& s) { s.knots = {0, 0, 0, 1, 0x1p51, 0x1p51, 0x1p51}; },
        outOfDomain);
    add(
        "unused coordinate beyond the domain",
        [](Spline& s) {
            s.controlPoints.insert(s.controlPoints.begin(), Point2{0x1p51, 0});
            s.knots.insert(s.knots.begin(), 0.0);
        },
        outOfDomain);
    add(
        "weight ratio at the limit", [](Spline& s) { s.weights = {1, 0x1p20, 1, 1}; },
        std::nullopt);
    add(
        "weight ratio beyond", [](Spline& s) { s.weights = {1, 0x1.0000000000001p20, 1, 1}; },
        outOfDomain);
    add(
        "domain before degeneracy",
        [](Spline& s) {
            s.controlPoints = {{1, 1}, {1, 1}, {1, 1}, {1, 1}};
            s.knots[0] = -0x1p51;
        },
        outOfDomain);
    add(
        "single point", [](Spline& s) { s.controlPoints = {{1, 1}, {1, 1}, {1, 1}, {1, 1}}; },
        degenerateCurve);
    add(
        "single point with an unused control point",
        [](Spline& s) {
            s.controlPoints = {{9, 9}, {1, 1}, {1, 1}, {1, 1}, {1, 1}};
            s.knots.insert(s.knots.begin(), 0.0);
        },
        degenerateCurve);
    return cases;
}

TEST(SplineMeaning, ChecksTheDataInOrder) {
    for (const auto& testCase : dataCases()) {
        const auto found = detail::checkSpline(testCase.spline, 3);
        EXPECT_EQ(codeOf(found), testCase.expected) << testCase.name;
        if (found) {
            EXPECT_EQ(found->input, 3U) << testCase.name;
        }
        // checkSplineData() stops before the degenerate curve.
        const auto data = detail::checkSplineData(testCase.spline, 3);
        if (testCase.expected == DiagnosisCode::degenerateCurve) {
            EXPECT_FALSE(data.has_value()) << testCase.name;
        }
    }
}

TEST(SplineMeaning, ChecksTheParameter) {
    const auto meaning = detail::checkedSpline(base(), 0);
    ASSERT_TRUE(meaning.hasValue());
    const auto& data = meaning.value();
    EXPECT_EQ(codeOf(detail::checkParameter(data, std::nan(""), 1)), DiagnosisCode::invalidValue);
    EXPECT_EQ(codeOf(detail::checkParameter(data, -std::numeric_limits<double>::infinity(), 1)),
              DiagnosisCode::invalidValue);
    EXPECT_FALSE(detail::checkParameter(data, -3.0, 1).has_value());
    EXPECT_EQ(codeOf(detail::checkParameter(data, 0x1p60, 1)), DiagnosisCode::outOfDomain);
    const auto diagnosis = detail::checkParameter(data, 0x1p60, 1);
    EXPECT_EQ(diagnosis.value_or(Diagnosis{}).input, 1U);
}

}  // namespace

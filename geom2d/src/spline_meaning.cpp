// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "spline_meaning.hpp"

#include "positions.hpp"
#include "solid_space/robust/point.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <tuple>
#include <utility>

namespace solid_space::geom2d::detail {
namespace {

using exact::Dyadic;
using exact::Interval;
using exact::intervalOf;
using robust::Sign;

// Extra width of intervalHull(), relative to the size of the bounds: far above
// the few roundings of the hull itself (2^-53 each), so the hull is outward.
constexpr double kHullPadding = 0x1p-49;
// Absolute extra width of intervalHull(), for bounds in the subnormal range.
constexpr double kHullFloor = 0x1p-1072;

std::size_t degreeOf(const Spline& spline) noexcept {
    return static_cast<std::size_t>(spline.degree);
}

bool equalPoints(Point2 a, Point2 b) noexcept {
    return a.x == b.x && a.y == b.y;
}

bool isFinitePoint(Point2 point) noexcept {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

Diagnosis diagnosis(DiagnosisCode code, std::size_t input, const char* message) {
    return Diagnosis{code, input, std::string(message)};
}

// p! / (p - j)!, at most 10! for the degrees of a spline: an exact integer.
std::int64_t fallingFactorial(std::size_t p, std::size_t j) noexcept {
    std::int64_t result = 1;
    for (std::size_t i = 0; i < j; ++i) {
        result *= static_cast<std::int64_t>(p - i);
    }
    return result;
}

// binomial(j, i), exact in a double for j <= 10 (and far beyond).
double binomial(std::size_t j, std::size_t i) noexcept {
    double result = 1.0;
    for (std::size_t k = 0; k < i; ++k) {
        result = result * static_cast<double>(j - k) / static_cast<double>(k + 1);
    }
    return result;
}

// The control points that the curve uses: P_i with u_i < u_n and
// u_(i+p+1) > u_p. They are consecutive, since the knots do not decrease.
std::pair<std::size_t, std::size_t> usedRange(const Spline& spline) noexcept {
    const auto p = degreeOf(spline);
    const auto n = spline.controlPoints.size();
    const double first = spline.knots[p];
    const double last = spline.knots[n];
    std::size_t from = 0;
    while (!(spline.knots[from + p + 1] > first)) {
        ++from;
    }
    std::size_t to = n - 1;
    while (!(spline.knots[to] < last)) {
        --to;
    }
    return {from, to};
}

std::size_t copies(const std::vector<double>& knots, double value) noexcept {
    return static_cast<std::size_t>(std::ranges::count(knots, value));
}

// ---------------------------------------------------------------------------
// Exact blossom

// The exact homogeneous value (x, y, w) / denominator, denominator positive.
struct ExactHomogeneous {
    Dyadic x;
    Dyadic y;
    Dyadic w;
    Dyadic denominator;
};

struct ExactTriple {
    Dyadic x;
    Dyadic y;
    Dyadic w;
};

// The blossom of span `knot` at (d ... d (derivatives times), u ... u), times
// p! / (p - derivatives)!: A^(derivatives)(u) of the polynomial of the span.
// The algorithm of de Boor with no division: every point of level r is kept
// multiplied by the product L_r of the knot gaps of that level (all positive,
// since the span has positive length), so the points of one level share the
// denominator L_1 ... L_r, and a point of level r is
//     (gap_i A_(i-1) + ... ) * (L_r / gap_i),
// where L_r / gap_i is the product of the other gaps.
ExactHomogeneous exactBlossom(const Spline& spline, const std::vector<double>& weights,
                              std::size_t knot, double u, std::size_t derivatives) {
    const auto p = degreeOf(spline);
    assert(knot >= p && derivatives <= p);
    const Dyadic t(u);
    std::vector<ExactTriple> level(p + 1);
    for (std::size_t index = 0; index <= p; ++index) {
        const auto i = knot - p + index;
        const Dyadic weight(weights[i]);
        level[index] = ExactTriple{Dyadic(spline.controlPoints[i].x) * weight,
                                   Dyadic(spline.controlPoints[i].y) * weight, weight};
    }
    Dyadic denominator(1.0);
    std::vector<Dyadic> gaps(p + 1);
    std::vector<Dyadic> before(p + 2);
    for (std::size_t r = 1; r <= p; ++r) {
        for (std::size_t index = r; index <= p; ++index) {
            const auto i = knot - p + index;
            gaps[index] = Dyadic(spline.knots[i + p + 1 - r]) - Dyadic(spline.knots[i]);
        }
        // before[index] = gaps[r] ... gaps[index - 1]; after runs downward.
        before[r] = Dyadic(1.0);
        for (std::size_t index = r; index <= p; ++index) {
            before[index + 1] = before[index] * gaps[index];
        }
        Dyadic after(1.0);
        for (std::size_t index = p; index >= r; --index) {
            const auto i = knot - p + index;
            const Dyadic others = before[index] * after;
            ExactTriple combined;
            if (r <= derivatives) {
                combined = ExactTriple{level[index].x - level[index - 1].x,
                                       level[index].y - level[index - 1].y,
                                       level[index].w - level[index - 1].w};
            } else {
                const Dyadic high = Dyadic(spline.knots[i + p + 1 - r]) - t;
                const Dyadic low = t - Dyadic(spline.knots[i]);
                combined = ExactTriple{(high * level[index - 1].x) + (low * level[index].x),
                                       (high * level[index - 1].y) + (low * level[index].y),
                                       (high * level[index - 1].w) + (low * level[index].w)};
            }
            level[index] =
                ExactTriple{combined.x * others, combined.y * others, combined.w * others};
            after *= gaps[index];
        }
        denominator *= before[p + 1];
    }
    const auto factor = Dyadic::fromInteger(fallingFactorial(p, derivatives));
    return ExactHomogeneous{level[p].x * factor, level[p].y * factor, level[p].w * factor,
                            denominator};
}

ExactPoint rationalPoint(Dyadic x, Dyadic y, Dyadic weight) {
    ExactPoint point;
    point.rational = ExactVector{std::move(x), std::move(y)};
    point.weight = std::move(weight);
    return point;
}

ExactPoint negated(const ExactPoint& vector) {
    return rationalPoint(-vector.rational.x, -vector.rational.y, vector.weight);
}

// origin + s * velocity, both rational (no radical), s exact.
ExactPoint alongRay(const ExactPoint& origin, const ExactPoint& velocity, const Dyadic& s) {
    const Dyadic scaled = s * origin.weight;
    return rationalPoint((origin.rational.x * velocity.weight) + (scaled * velocity.rational.x),
                         (origin.rational.y * velocity.weight) + (scaled * velocity.rational.y),
                         origin.weight * velocity.weight);
}

// ---------------------------------------------------------------------------
// Interval blossom

HomogeneousInterval intervalBlossom(const Spline& spline, const std::vector<double>& weights,
                                    std::size_t knot, std::span<const double> arguments,
                                    std::size_t derivatives) {
    const auto p = degreeOf(spline);
    assert(knot >= p && arguments.size() + derivatives == p);
    std::vector<HomogeneousInterval> level(p + 1);
    for (std::size_t index = 0; index <= p; ++index) {
        const auto i = knot - p + index;
        const Interval weight = intervalOf(weights[i]);
        level[index] = HomogeneousInterval{intervalOf(spline.controlPoints[i].x) * weight,
                                           intervalOf(spline.controlPoints[i].y) * weight, weight};
    }
    for (std::size_t r = 1; r <= p; ++r) {
        for (std::size_t index = p; index >= r; --index) {
            const auto i = knot - p + index;
            const Interval high = intervalOf(spline.knots[i + p + 1 - r]);
            const Interval low = intervalOf(spline.knots[i]);
            const Interval gap = high - low;
            const auto& left = level[index - 1];
            const auto& right = level[index];
            if (r <= derivatives) {
                level[index] = HomogeneousInterval{exact::quotient(right.x - left.x, gap),
                                                   exact::quotient(right.y - left.y, gap),
                                                   exact::quotient(right.w - left.w, gap)};
            } else {
                const Interval t = intervalOf(arguments[r - derivatives - 1]);
                const Interval toLeft = exact::quotient(high - t, gap);
                const Interval toRight = exact::quotient(t - low, gap);
                level[index] = HomogeneousInterval{(toLeft * left.x) + (toRight * right.x),
                                                   (toLeft * left.y) + (toRight * right.y),
                                                   (toLeft * left.w) + (toRight * right.w)};
            }
        }
    }
    const Interval factor = intervalOf(static_cast<double>(fallingFactorial(p, derivatives)));
    return HomogeneousInterval{level[p].x * factor, level[p].y * factor, level[p].w * factor};
}

std::vector<HomogeneousInterval> coefficients(const Spline& spline,
                                              const std::vector<double>& weights, std::size_t knot,
                                              double from, double to, std::size_t derivatives) {
    const auto p = degreeOf(spline);
    const auto count = p - derivatives;
    std::vector<HomogeneousInterval> result;
    result.reserve(count + 1);
    std::vector<double> arguments(count);
    for (std::size_t j = 0; j <= count; ++j) {
        std::fill_n(arguments.begin(), count - j, from);
        std::fill(arguments.begin() + static_cast<std::ptrdiff_t>(count - j), arguments.end(), to);
        result.push_back(intervalBlossom(spline, weights, knot, arguments, derivatives));
    }
    return result;
}

IntervalPoint projected(const HomogeneousInterval& point) {
    return IntervalPoint{exact::quotient(point.x, point.w), exact::quotient(point.y, point.w)};
}

IntervalPoint hullOf(const IntervalPoint& a, const IntervalPoint& b) {
    return IntervalPoint{intervalHull(a.x, b.x), intervalHull(a.y, b.y)};
}

// The point of the curve at u in the useful interval, rounded: the centre of
// the intervals when they are narrow enough, otherwise the exact point
// correctly rounded. Either way within kRelativePointError * M.
Point2 roundedOnCurve(const SplineMeaning& meaning, double u) {
    const auto& span = meaning.spans[spanAt(meaning, u, SpanSide::after)];
    const std::vector<double> arguments(degreeOf(meaning.spline), u);
    const auto point =
        projected(intervalBlossom(meaning.spline, meaning.weights, span.knot, arguments, 0));
    const double bound = kRelativePointError * meaning.magnitude;
    if (exact::isKnown(point.x) && exact::isKnown(point.y) && point.x.radius <= bound &&
        point.y.radius <= bound) {
        return Point2{point.x.centre, point.y.centre};
    }
    return nearestPoint(exactPointAt(meaning, u));
}

// The derivative with which the curve leaves the start of span `index`,
// skipping the constant spans after it; nothing if every span from there on
// is constant.
std::optional<std::pair<std::size_t, Derivative>> leaving(const SplineMeaning& meaning,
                                                          std::size_t index) {
    while (meaning.spans[index].constant) {
        if (index + 1 == meaning.spans.size()) {
            return std::nullopt;
        }
        ++index;
    }
    auto derivative = firstDerivative(meaning, index, meaning.spans[index].start);
    if (!derivative) {
        return std::nullopt;
    }
    return std::pair{index, std::move(*derivative)};
}

// The same for the end of span `index`, going backward.
std::optional<std::pair<std::size_t, Derivative>> arriving(const SplineMeaning& meaning,
                                                           std::size_t index) {
    while (meaning.spans[index].constant) {
        if (index == 0) {
            return std::nullopt;
        }
        --index;
    }
    auto derivative = firstDerivative(meaning, index, meaning.spans[index].end);
    if (!derivative) {
        return std::nullopt;
    }
    return std::pair{index, std::move(*derivative)};
}

// The velocity of arrival: C^(k) for k odd, -C^(k) for k even (the chord
// C(u_s) - C(u_s - h) has the sign of (-1)^(k + 1) C^(k) h^k / k!).
ExactPoint arrivalVelocity(const Derivative& derivative) {
    return derivative.order % 2 == 0 ? negated(derivative.value) : derivative.value;
}

Sign crossSign(const ExactPoint& a, const ExactPoint& b) {
    return ((a.rational.x * b.rational.y) - (a.rational.y * b.rational.x)).sign();
}

Sign dotSign(const ExactPoint& a, const ExactPoint& b) {
    return ((a.rational.x * b.rational.x) + (a.rational.y * b.rational.y)).sign();
}

}  // namespace

// ---------------------------------------------------------------------------
// Checking the data

std::optional<Diagnosis> checkSplineData(const Spline& spline, std::size_t input) {
    using enum DiagnosisCode;
    if (spline.degree < 1 || spline.degree > kMaxSplineDegree) {
        return diagnosis(invalidValue, input, "the degree of the spline is outside 1..10");
    }
    const auto p = degreeOf(spline);
    const auto n = spline.controlPoints.size();
    const auto& knots = spline.knots;
    if (n < p + 1) {
        return diagnosis(invalidValue, input,
                         "the spline has fewer than degree + 1 control points");
    }
    if (knots.size() != n + p + 1) {
        return diagnosis(invalidValue, input,
                         "the number of knots is not (control points) + degree + 1");
    }
    if (!spline.weights.empty() && spline.weights.size() != n) {
        return diagnosis(invalidValue, input,
                         "the spline has weights, but not one per control point");
    }
    const auto finite = [](double value) {
        return std::isfinite(value);
    };
    if (!std::ranges::all_of(knots, finite)) {
        return diagnosis(invalidValue, input, "a knot is NaN or infinite");
    }
    if (!std::ranges::all_of(spline.controlPoints, isFinitePoint)) {
        return diagnosis(invalidValue, input, "a coordinate of a control point is NaN or infinite");
    }
    if (!std::ranges::all_of(spline.weights, finite)) {
        return diagnosis(invalidValue, input, "a weight is NaN or infinite");
    }
    for (std::size_t i = 1; i < knots.size(); ++i) {
        if (knots[i] < knots[i - 1]) {
            return diagnosis(invalidValue, input, "the knots decrease");
        }
    }
    const double first = knots[p];
    const double last = knots[n];
    if (!(first < last)) {
        return diagnosis(invalidValue, input, "the useful interval [u_p, u_n] is empty");
    }
    for (std::size_t from = 0; from < knots.size();) {
        std::size_t to = from;
        while (to < knots.size() && knots[to] == knots[from]) {
            ++to;
        }
        const double value = knots[from];
        if (first < value && value < last) {
            if (to - from > p + 1) {
                return diagnosis(invalidValue, input,
                                 "an inner knot is repeated more than degree + 1 times");
            }
            // from > p, since knots[p] = u_p < value, and from < n, since
            // value < u_n: both control points exist.
            if (to - from == p + 1 &&
                !equalPoints(spline.controlPoints[from - 1], spline.controlPoints[from])) {
                return diagnosis(invalidValue, input,
                                 "an inner knot is repeated degree + 1 times between two "
                                 "different control points");
            }
        }
        from = to;
    }
    if (!std::ranges::all_of(spline.weights, [](double weight) { return weight > 0.0; })) {
        return diagnosis(invalidValue, input, "a weight is not greater than zero");
    }
    const auto beyond = [](double value) {
        return std::fabs(value) > robust::kMaxCoordinate;
    };
    if (std::ranges::any_of(spline.controlPoints,
                            [&](Point2 point) { return beyond(point.x) || beyond(point.y); })) {
        return diagnosis(outOfDomain, input,
                         "a coordinate of a control point is beyond robust::kMaxCoordinate");
    }
    if (std::ranges::any_of(knots, beyond)) {
        return diagnosis(outOfDomain, input, "a knot is beyond robust::kMaxCoordinate");
    }
    if (!spline.weights.empty()) {
        const auto [smallest, largest] = std::ranges::minmax(spline.weights);
        // Exact: a product by a power of two, and an overflow to infinity
        // only when no weight can be larger.
        if (largest > smallest * kMaxSplineWeightRatio) {
            return diagnosis(outOfDomain, input,
                             "the largest weight is more than kMaxSplineWeightRatio times "
                             "the smallest");
        }
    }
    return std::nullopt;
}

std::optional<Diagnosis> checkSpline(const Spline& spline, std::size_t input) {
    if (auto found = checkSplineData(spline, input)) {
        return found;
    }
    const auto range = usedRange(spline);
    const auto used =
        std::span(spline.controlPoints).subspan(range.first, range.second - range.first + 1);
    const Point2 reference = used.front();
    if (std::ranges::all_of(used,
                            [reference](Point2 point) { return equalPoints(point, reference); })) {
        return diagnosis(DiagnosisCode::degenerateCurve, input,
                         "all the control points that the curve uses are the same point");
    }
    return std::nullopt;
}

double splineMagnitude(const Spline& spline) noexcept {
    double result = 0.0;
    for (const auto point : spline.controlPoints) {
        result = std::max({result, std::fabs(point.x), std::fabs(point.y)});
    }
    return result;
}

// ---------------------------------------------------------------------------
// The prepared form

Result<SplineMeaning> checkedSpline(const Spline& spline, std::size_t input) {
    if (auto found = checkSpline(spline, input)) {
        return *found;
    }
    SplineMeaning meaning;
    meaning.spline = spline;
    const auto p = degreeOf(spline);
    const auto n = spline.controlPoints.size();
    const auto& knots = spline.knots;
    const auto& points = spline.controlPoints;
    meaning.weights = spline.weights.empty() ? std::vector<double>(n, 1.0) : spline.weights;
    meaning.first = knots[p];
    meaning.last = knots[n];
    std::tie(meaning.firstUsed, meaning.lastUsed) = usedRange(spline);
    meaning.clampedStart = copies(knots, meaning.first) >= p + 1;
    meaning.clampedEnd = copies(knots, meaning.last) >= p + 1;
    meaning.magnitude = splineMagnitude(spline);

    for (std::size_t k = p; k < n; ++k) {
        if (!(knots[k] < knots[k + 1])) {
            continue;
        }
        BezierSpan span;
        span.knot = k;
        span.start = knots[k];
        span.end = knots[k + 1];
        span.points = coefficients(spline, meaning.weights, k, span.start, span.end, 0);
        const auto local = std::span(points).subspan(k - p, p + 1);
        span.constant = std::ranges::all_of(
            local, [&](Point2 point) { return equalPoints(point, local.front()); });
        meaning.spans.push_back(std::move(span));
    }

    // The ends: exact, then the departures (the curve is not a single point,
    // so some span is not constant, and leaving() and arriving() find it).
    auto& start = meaning.start;
    start.parameter = meaning.first;
    start.point = meaning.clampedStart ? exactPoint(points[meaning.firstUsed])
                                       : exactPointAt(meaning, meaning.first);
    const auto departure = leaving(meaning, 0);
    const auto arrival = arriving(meaning, meaning.spans.size() - 1);
    if (!departure || !arrival) {
        // Unreachable: checkSpline() has rejected a curve that is one point.
        return diagnosis(DiagnosisCode::degenerateCurve, input, "the curve is a single point");
    }
    start.departure = meaning.spans[departure->first].start;
    start.derivative = departure->second;
    start.velocity = start.derivative.value;

    auto& end = meaning.end;
    end.parameter = meaning.last;
    end.point = meaning.clampedEnd ? exactPoint(points[meaning.lastUsed])
                                   : exactPointAt(meaning, meaning.last);
    end.departure = meaning.spans[arrival->first].end;
    end.derivative = arrival->second;
    end.velocity = arrivalVelocity(end.derivative);

    meaning.closed = detail::samePoint(start.point, end.point);
    start.rounded =
        meaning.clampedStart ? points[meaning.firstUsed] : roundedOnCurve(meaning, meaning.first);
    if (meaning.closed) {
        end.rounded = start.rounded;
    } else {
        end.rounded =
            meaning.clampedEnd ? points[meaning.lastUsed] : roundedOnCurve(meaning, meaning.last);
    }
    return meaning;
}

exact::Interval lengthOf(const ExactPoint& vector) {
    const Interval x = intervalOf(vector.rational.x);
    const Interval y = intervalOf(vector.rational.y);
    return exact::quotient(exact::squareRoot((x * x) + (y * y)), intervalOf(vector.weight));
}

std::optional<Diagnosis> checkParameter(const SplineMeaning& spline, double parameter,
                                        std::size_t input) {
    if (!std::isfinite(parameter)) {
        return diagnosis(DiagnosisCode::invalidValue, input, "the parameter is NaN or infinite");
    }
    if (parameter < spline.first || parameter > spline.last) {
        if (spline.closed) {
            return diagnosis(DiagnosisCode::outOfDomain, input,
                             "the parameter is outside the useful interval of a closed spline");
        }
        if (beyondDomain(extendedPoint(spline, parameter))) {
            return diagnosis(DiagnosisCode::outOfDomain, input,
                             "the point of the parameter on the extension is beyond "
                             "robust::kMaxCoordinate");
        }
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// Evaluations with a guaranteed error

std::size_t spanAt(const SplineMeaning& spline, double u, SpanSide side) {
    assert(spline.first <= u && u <= spline.last);
    const auto& spans = spline.spans;
    if (side == SpanSide::after) {
        // The last span that starts at u or before.
        const auto found = std::ranges::upper_bound(spans, u, {}, &BezierSpan::start);
        return found == spans.begin() ? 0 : static_cast<std::size_t>(found - spans.begin()) - 1;
    }
    // The first span that ends at u or after.
    const auto found = std::ranges::lower_bound(spans, u, {}, &BezierSpan::end);
    return found == spans.end() ? spans.size() - 1
                                : static_cast<std::size_t>(found - spans.begin());
}

HomogeneousInterval blossom(const SplineMeaning& spline, std::size_t span,
                            std::span<const double> arguments, int derivatives) {
    assert(derivatives >= 0);
    return intervalBlossom(spline.spline, spline.weights, spline.spans[span].knot, arguments,
                           static_cast<std::size_t>(derivatives));
}

std::vector<HomogeneousInterval> stretchCoefficients(const SplineMeaning& spline, std::size_t span,
                                                     double from, double to) {
    const auto& stretch = spline.spans[span];
    assert(stretch.start <= from && from <= to && to <= stretch.end);
    return coefficients(spline.spline, spline.weights, stretch.knot, from, to, 0);
}

std::vector<IntervalPoint> derivativesAt(const SplineMeaning& spline, double u, int order,
                                         SpanSide side) {
    assert(order >= 0);
    const auto p = degreeOf(spline.spline);
    const auto count = static_cast<std::size_t>(order);
    const auto knot = spline.spans[spanAt(spline, u, side)].knot;
    // The homogeneous derivatives A^(j)(u); zero beyond the degree.
    std::vector<HomogeneousInterval> homogeneous(count + 1, HomogeneousInterval{
                                                                intervalOf(0.0),
                                                                intervalOf(0.0),
                                                                intervalOf(0.0),
                                                            });
    for (std::size_t j = 0; j <= std::min(count, p); ++j) {
        const std::vector<double> arguments(p - j, u);
        homogeneous[j] = intervalBlossom(spline.spline, spline.weights, knot, arguments, j);
    }
    // A = W C, so A^(j) = sum_i binomial(j, i) W^(i) C^(j - i), and
    // C^(j) = (A^(j) - sum_(i >= 1) binomial(j, i) W^(i) C^(j - i)) / W.
    std::vector<IntervalPoint> result;
    result.reserve(count + 1);
    const auto& weight = homogeneous[0].w;
    for (std::size_t j = 0; j <= count; ++j) {
        Interval x = homogeneous[j].x;
        Interval y = homogeneous[j].y;
        for (std::size_t i = 1; i <= j; ++i) {
            const Interval factor = intervalOf(binomial(j, i)) * homogeneous[i].w;
            x = x - (factor * result[j - i].x);
            y = y - (factor * result[j - i].y);
        }
        result.push_back(IntervalPoint{exact::quotient(x, weight), exact::quotient(y, weight)});
    }
    return result;
}

SplineEnvelope envelope(const SplineMeaning& spline, double from, double to) {
    assert(spline.first <= from && from <= to && to <= spline.last);
    const auto firstSpan = spanAt(spline, from, SpanSide::after);
    const auto lastSpan =
        from == to ? firstSpan : std::max(firstSpan, spanAt(spline, to, SpanSide::before));
    SplineEnvelope result;
    for (std::size_t index = firstSpan; index <= lastSpan; ++index) {
        const auto& span = spline.spans[index];
        const double a = std::max(from, span.start);
        const double b = std::min(to, span.end);
        const auto points = coefficients(spline.spline, spline.weights, span.knot, a, b, 0);
        const auto speeds = coefficients(spline.spline, spline.weights, span.knot, a, b, 1);
        IntervalPoint point = projected(points.front());
        Interval weight = points.front().w;
        for (const auto& coefficient : points) {
            point = hullOf(point, projected(coefficient));
            weight = intervalHull(weight, coefficient.w);
        }
        HomogeneousInterval speed = speeds.front();
        for (const auto& coefficient : speeds) {
            speed = HomogeneousInterval{intervalHull(speed.x, coefficient.x),
                                        intervalHull(speed.y, coefficient.y),
                                        intervalHull(speed.w, coefficient.w)};
        }
        // C' = (A' - W' C) / W over the stretch, each factor by its range.
        const IntervalPoint derivative{exact::quotient(speed.x - (speed.w * point.x), weight),
                                       exact::quotient(speed.y - (speed.w * point.y), weight)};
        if (index == firstSpan) {
            result = SplineEnvelope{point, derivative};
        } else {
            result.point = hullOf(result.point, point);
            result.derivative = hullOf(result.derivative, derivative);
        }
    }
    return result;
}

exact::Interval intervalHull(const exact::Interval& a, const exact::Interval& b) {
    if (!exact::isKnown(a) || !exact::isKnown(b)) {
        return exact::unknownInterval();
    }
    const double low = std::min(a.centre - a.radius, b.centre - b.radius);
    const double high = std::max(a.centre + a.radius, b.centre + b.radius);
    const double size = std::fabs(low) + std::fabs(high);
    const double centre = 0.5 * (low + high);
    const double radius = (0.5 * (high - low)) + (size * kHullPadding) + kHullFloor;
    if (!std::isfinite(centre) || !std::isfinite(radius)) {
        return exact::unknownInterval();
    }
    return Interval{centre, radius};
}

// ---------------------------------------------------------------------------
// Exact evaluations

ExactPoint exactPointAt(const SplineMeaning& spline, double u) {
    const auto knot = spline.spans[spanAt(spline, u, SpanSide::after)].knot;
    auto value = exactBlossom(spline.spline, spline.weights, knot, u, 0);
    return rationalPoint(std::move(value.x), std::move(value.y), std::move(value.w));
}

std::optional<Derivative> firstDerivative(const SplineMeaning& spline, std::size_t span, double u) {
    const auto& stretch = spline.spans[span];
    assert(stretch.start <= u && u <= stretch.end);
    if (stretch.constant) {
        return std::nullopt;
    }
    const auto p = degreeOf(spline.spline);
    const auto point = exactBlossom(spline.spline, spline.weights, stretch.knot, u, 0);
    // With C', ..., C^(j-1) zero at u, A^(j) = W C^(j) + W^(j) C, so
    //     C^(j) = (A^(j) W - W^(j) A) / W^2,
    // and with A^(j) = a / da, A = b / db the numerator is
    // (a b.w - a.w b) / (da db): C^(j) = (a b.w - a.w b) db / (da b.w^2).
    // A nonconstant span has a nonzero one up to the degree: if A^(j) - C W^(j)
    // is zero at u for j = 0 ... p, the polynomial A - C W is zero.
    for (std::size_t j = 1; j <= p; ++j) {
        const auto slope = exactBlossom(spline.spline, spline.weights, stretch.knot, u, j);
        const Dyadic x = (slope.x * point.w) - (slope.w * point.x);
        const Dyadic y = (slope.y * point.w) - (slope.w * point.y);
        if (!x.isZero() || !y.isZero()) {
            return Derivative{static_cast<int>(j),
                              rationalPoint(x * point.denominator, y * point.denominator,
                                            slope.denominator * point.w * point.w)};
        }
    }
    return std::nullopt;  // Unreachable, as said above.
}

ExactPoint extendedPoint(const SplineMeaning& spline, double u) {
    assert(std::isfinite(u));
    if (u < spline.first) {
        assert(!spline.closed);
        return alongRay(spline.start.point, spline.start.velocity,
                        Dyadic(u) - Dyadic(spline.first));
    }
    if (u > spline.last) {
        assert(!spline.closed);
        return alongRay(spline.end.point, spline.end.velocity, Dyadic(u) - Dyadic(spline.last));
    }
    return exactPointAt(spline, u);
}

// ---------------------------------------------------------------------------
// The rounded point

Point2 roundedPointAt(const SplineMeaning& spline, double u) {
    if (u == spline.first) {
        return spline.start.rounded;
    }
    if (u == spline.last) {
        return spline.end.rounded;
    }
    if (u < spline.first || u > spline.last) {
        return nearestPoint(extendedPoint(spline, u));
    }
    return roundedOnCurve(spline, u);
}

// ---------------------------------------------------------------------------
// Corners

std::vector<SplineCorner> corners(const SplineMeaning& spline) {
    const auto p = degreeOf(spline.spline);
    const auto& knots = spline.spline.knots;
    std::vector<SplineCorner> result;
    for (std::size_t index = 0; index + 1 < spline.spans.size(); ++index) {
        const double knot = spline.spans[index].end;
        if (copies(knots, knot) < p) {
            continue;
        }
        const auto before = arriving(spline, index);
        const auto after = leaving(spline, index + 1);
        if (!before || !after) {
            continue;
        }
        auto arrival = arrivalVelocity(before->second);
        const auto& departure = after->second.value;
        if (crossSign(arrival, departure) == Sign::zero &&
            dotSign(arrival, departure) == Sign::positive) {
            continue;
        }
        const auto j =
            static_cast<std::size_t>(std::ranges::lower_bound(knots, knot) - knots.begin());
        result.push_back(
            SplineCorner{knot, spline.spline.controlPoints[j - 1], std::move(arrival), departure});
    }
    return result;
}

}  // namespace solid_space::geom2d::detail

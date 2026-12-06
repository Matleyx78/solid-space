// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

struct Homogeneous {
    double x;
    double y;
    double w;
};

Diagnosis diagnosis(DiagnosisCode code, std::size_t input, const char* message) {
    return {code, input, message};
}

Homogeneous homogeneous(const Spline& spline, std::size_t index) {
    const double weight = spline.weights.empty() ? 1.0 : spline.weights[index];
    return {spline.controlPoints[index].x * weight, spline.controlPoints[index].y * weight, weight};
}

Homogeneous mix(Homogeneous a, Homogeneous b, double alpha) {
    const double beta = 1.0 - alpha;
    return {beta * a.x + alpha * b.x, beta * a.y + alpha * b.y, beta * a.w + alpha * b.w};
}

Spline fromHomogeneous(int degree, std::vector<double> knots,
                       const std::vector<Homogeneous>& points, bool rational) {
    Spline result;
    result.degree = degree;
    result.knots = std::move(knots);
    result.controlPoints.reserve(points.size());
    if (rational) {
        result.weights.reserve(points.size());
    }
    for (const auto& point : points) {
        result.controlPoints.push_back({point.x / point.w, point.y / point.w});
        if (rational) {
            result.weights.push_back(point.w);
        }
    }
    return result;
}

std::size_t multiplicity(const std::vector<double>& knots, double parameter) {
    return static_cast<std::size_t>(std::count(knots.begin(), knots.end(), parameter));
}

Spline insertUnchecked(const Spline& spline, double parameter) {
    const int p = spline.degree;
    const std::size_t n = spline.controlPoints.size() - 1;
    const auto upper = std::upper_bound(spline.knots.begin(), spline.knots.end(), parameter);
    const std::size_t k = static_cast<std::size_t>(upper - spline.knots.begin() - 1);
    const std::size_t s = multiplicity(spline.knots, parameter);

    std::vector<double> knots = spline.knots;
    knots.insert(knots.begin() + static_cast<std::ptrdiff_t>(k + 1), parameter);
    std::vector<Homogeneous> points(n + 2);
    for (std::size_t i = 0; i <= k - static_cast<std::size_t>(p); ++i) {
        points[i] = homogeneous(spline, i);
    }
    for (std::size_t i = k - s; i <= n; ++i) {
        points[i + 1] = homogeneous(spline, i);
    }
    for (std::size_t i = k - static_cast<std::size_t>(p) + 1; i <= k - s; ++i) {
        const double alpha = (parameter - spline.knots[i]) /
                             (spline.knots[i + static_cast<std::size_t>(p)] - spline.knots[i]);
        points[i] = mix(homogeneous(spline, i - 1), homogeneous(spline, i), alpha);
    }
    return fromHomogeneous(p, std::move(knots), points, !spline.weights.empty());
}

Spline clampedPart(Spline spline, double first, double second) {
    const int p = spline.degree;
    const auto degree = static_cast<std::size_t>(p);
    while (multiplicity(spline.knots, first) < degree + 1) {
        spline = insertUnchecked(spline, first);
    }
    while (multiplicity(spline.knots, second) < degree + 1) {
        spline = insertUnchecked(spline, second);
    }
    // Keep exactly p + 1 copies at either end.  A valid spline may contain
    // additional equal end knots and therefore unused control points (#335).
    const auto firstKnot =
        std::upper_bound(spline.knots.begin(), spline.knots.end(), first) - (p + 1);
    const auto lastKnot =
        std::lower_bound(spline.knots.begin(), spline.knots.end(), second) + (p + 1);
    const std::size_t knotBegin = static_cast<std::size_t>(firstKnot - spline.knots.begin());
    const std::size_t pointBegin = knotBegin;
    std::vector<double> knots(firstKnot, lastKnot);
    const std::size_t pointCount = knots.size() - static_cast<std::size_t>(p) - 1;
    Spline result;
    result.degree = p;
    result.knots = std::move(knots);
    result.controlPoints.assign(
        spline.controlPoints.begin() + static_cast<std::ptrdiff_t>(pointBegin),
        spline.controlPoints.begin() + static_cast<std::ptrdiff_t>(pointBegin + pointCount));
    if (!spline.weights.empty()) {
        result.weights.assign(
            spline.weights.begin() + static_cast<std::ptrdiff_t>(pointBegin),
            spline.weights.begin() + static_cast<std::ptrdiff_t>(pointBegin + pointCount));
    }
    return result;
}

void scaleWeights(Spline& spline, double factor) {
    for (double& weight : spline.weights) {
        weight *= factor;
    }
}

std::optional<Diagnosis> joinClosedParts(Spline& before, Spline after, double period) {
    for (double& knot : after.knots) {
        knot += period;
    }
    if (!before.weights.empty()) {
        scaleWeights(after, before.weights.back() / after.weights.front());
        double smallest = std::numeric_limits<double>::infinity();
        double largest = 0.0;
        for (const double weight : before.weights) {
            smallest = std::min(smallest, weight);
            largest = std::max(largest, weight);
        }
        for (const double weight : after.weights) {
            smallest = std::min(smallest, weight);
            largest = std::max(largest, weight);
        }
        if (largest > kMaxSplineWeightRatio * smallest) {
            return diagnosis(DiagnosisCode::outOfDomain, 2,
                             "joined seam weights exceed the domain");
        }
    }
    const auto p = static_cast<std::size_t>(before.degree);
    before.knots.resize(before.knots.size() - (p + 1));
    before.knots.insert(before.knots.end(), after.knots.begin() + 1, after.knots.end());
    before.controlPoints.insert(before.controlPoints.end(), after.controlPoints.begin() + 1,
                                after.controlPoints.end());
    if (!before.weights.empty()) {
        before.weights.insert(before.weights.end(), after.weights.begin() + 1, after.weights.end());
    }
    return std::nullopt;
}

Result<Spline> finishPart(Spline result, const detail::SplineMeaning& meaning, double first,
                          double second) {
    result.controlPoints.front() = detail::roundedPointAt(meaning, first);
    result.controlPoints.back() = detail::roundedPointAt(meaning, second);
    return result;
}

bool constantOnInterval(const Spline& spline, double first, double last) {
    const std::size_t width = static_cast<std::size_t>(spline.degree) + 1;
    std::optional<Point2> point;
    for (std::size_t i = 0; i < spline.controlPoints.size(); ++i) {
        // A basis function is positive somewhere in the open interval exactly
        // when the interior of its support intersects that interval.
        if (spline.knots[i] >= last || spline.knots[i + width] <= first) {
            continue;
        }
        if (!point) {
            point = spline.controlPoints[i];
        } else if (spline.controlPoints[i].x != point->x || spline.controlPoints[i].y != point->y) {
            return false;
        }
    }
    return point.has_value();
}

// A portable double-double used only by the small interpolation system below.
// long double has the same precision as double on MSVC and a different precision
// on the other supported platforms, which made degree elevation platform-dependent.
struct Precise {
    double high;
    double low;

    Precise() : high(0.0), low(0.0) {}

    explicit Precise(double value) : high(value), low(0.0) {}

    Precise(double highPart, double lowPart) : high(highPart), low(lowPart) {}

    [[nodiscard]] explicit operator double() const { return high + low; }
};

Precise add(Precise left, Precise right) {
    const double sum = left.high + right.high;
    const double virtualRight = sum - left.high;
    const double error =
        (left.high - (sum - virtualRight)) + (right.high - virtualRight) + left.low + right.low;
    const double high = sum + error;
    return {high, error - (high - sum)};
}

Precise operator-(Precise value) {
    return {-value.high, -value.low};
}

Precise operator+(Precise left, Precise right) {
    return add(left, right);
}

Precise operator-(Precise left, Precise right) {
    return add(left, -right);
}

Precise operator*(Precise left, Precise right) {
    constexpr double kSplitter = 134217729.0;  // 2^27 + 1.
    const double product = left.high * right.high;
    const double leftSplit = kSplitter * left.high;
    const double leftHigh = leftSplit - (leftSplit - left.high);
    const double leftLow = left.high - leftHigh;
    const double rightSplit = kSplitter * right.high;
    const double rightHigh = rightSplit - (rightSplit - right.high);
    const double rightLow = right.high - rightHigh;
    const double error =
        ((leftHigh * rightHigh - product) + leftHigh * rightLow + leftLow * rightHigh) +
        leftLow * rightLow + left.high * right.low + left.low * right.high;
    const double high = product + error;
    return {high, error - (high - product)};
}

Precise operator/(Precise numerator, Precise denominator) {
    const double first = numerator.high / denominator.high;
    const Precise remainder = numerator - denominator * Precise(first);
    const double second = remainder.high / denominator.high;
    const Precise remainder2 = remainder - denominator * Precise(second);
    return Precise(first) + Precise(second) + Precise(remainder2.high / denominator.high);
}

Precise& operator-=(Precise& left, Precise right) {
    left = left - right;
    return left;
}

Precise& operator/=(Precise& left, Precise right) {
    left = left / right;
    return left;
}

std::vector<Precise> preciseBasis(int degree, double u, const std::vector<double>& knots,
                                  std::size_t controlCount) {
    std::vector<Precise> values(knots.size() - 1);
    for (std::size_t j = 0; j + 1 < knots.size(); ++j) {
        if ((knots[j] <= u && u < knots[j + 1]) ||
            (u == knots[controlCount] && j + 1 == controlCount)) {
            values[j] = Precise(1.0);
        }
    }
    for (std::size_t level = 1; level <= static_cast<std::size_t>(degree); ++level) {
        for (std::size_t j = 0; j + level + 1 < knots.size(); ++j) {
            Precise value;
            const double left = knots[j + level] - knots[j];
            const double right = knots[j + level + 1] - knots[j + 1];
            if (left != 0.0) {
                value = value + Precise(u - knots[j]) / Precise(left) * values[j];
            }
            if (right != 0.0) {
                value = value + Precise(knots[j + level + 1] - u) / Precise(right) * values[j + 1];
            }
            values[j] = value;
        }
    }
    return values;
}

struct PrecisePoint {
    Precise x;
    Precise y;
    Precise w;
};

PrecisePoint preciseHomogeneous(const Spline& spline, std::size_t index) {
    const Precise weight(spline.weights.empty() ? 1.0 : spline.weights[index]);
    return {Precise(spline.controlPoints[index].x) * weight,
            Precise(spline.controlPoints[index].y) * weight, weight};
}

PrecisePoint preciseEvaluate(const Spline& spline, double u) {
    PrecisePoint result;
    const auto coefficients =
        preciseBasis(spline.degree, u, spline.knots, spline.controlPoints.size());
    for (std::size_t i = 0; i < spline.controlPoints.size(); ++i) {
        const auto point = preciseHomogeneous(spline, i);
        result.x = result.x + coefficients[i] * point.x;
        result.y = result.y + coefficients[i] * point.y;
        result.w = result.w + coefficients[i] * point.w;
    }
    return result;
}

std::vector<PrecisePoint> solve(std::vector<std::vector<Precise>> precise,
                                std::vector<PrecisePoint> right) {
    const std::size_t n = right.size();
    for (std::size_t column = 0; column < n; ++column) {
        std::size_t pivot = column;
        for (std::size_t row = column + 1; row < n; ++row) {
            if (std::fabs(static_cast<double>(precise[row][column])) >
                std::fabs(static_cast<double>(precise[pivot][column]))) {
                pivot = row;
            }
        }
        std::swap(precise[column], precise[pivot]);
        std::swap(right[column], right[pivot]);
        const Precise divisor = precise[column][column];
        for (std::size_t j = column; j < n; ++j) {
            precise[column][j] /= divisor;
        }
        right[column] = {right[column].x / divisor, right[column].y / divisor,
                         right[column].w / divisor};
        for (std::size_t row = 0; row < n; ++row) {
            if (row == column) {
                continue;
            }
            const Precise factor = precise[row][column];
            for (std::size_t j = column; j < n; ++j) {
                precise[row][j] -= factor * precise[column][j];
            }
            right[row] = {right[row].x - factor * right[column].x,
                          right[row].y - factor * right[column].y,
                          right[row].w - factor * right[column].w};
        }
    }
    return right;
}

}  // namespace

Result<Spline> insertKnot(const Spline& spline, double parameter) {
    if (const auto invalid = detail::checkSpline(spline, 0)) {
        return *invalid;
    }
    if (!std::isfinite(parameter)) {
        return diagnosis(DiagnosisCode::invalidValue, 1, "the knot is not finite");
    }
    const double first = spline.knots[static_cast<std::size_t>(spline.degree)];
    const double last = spline.knots[spline.controlPoints.size()];
    if (parameter <= first || parameter >= last) {
        return diagnosis(DiagnosisCode::outOfDomain, 1,
                         "the knot is outside the open useful interval");
    }
    if (multiplicity(spline.knots, parameter) >= static_cast<std::size_t>(spline.degree)) {
        return diagnosis(DiagnosisCode::invalidValue, 1,
                         "the knot already has degree multiplicity");
    }
    return insertUnchecked(spline, parameter);
}

Result<Spline> part(const Spline& spline, SplinePosition first, SplinePosition second) {
    const auto checked = detail::checkedSpline(spline, 0);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    const auto& meaning = checked.value();
    if (const auto invalid = detail::checkParameter(meaning, first.parameter, 1)) {
        return *invalid;
    }
    if (const auto invalid = detail::checkParameter(meaning, second.parameter, 2)) {
        return *invalid;
    }
    double a = first.parameter;
    double b = second.parameter;
    // These diagnoses refer to the position that supplied the knot, so they
    // precede the ordering of the ends of an open stretch (#338).
    if (std::fabs(a) > robust::kMaxCoordinate) {
        return diagnosis(DiagnosisCode::outOfDomain, 1, "a result knot exceeds the domain");
    }
    if (std::fabs(b) > robust::kMaxCoordinate) {
        return diagnosis(DiagnosisCode::outOfDomain, 2, "a result knot exceeds the domain");
    }
    if (!meaning.closed && a > b) {
        std::swap(a, b);
    }
    if (!meaning.closed && a == b) {
        return diagnosis(DiagnosisCode::degenerateCurve, 2, "the stretch has zero length");
    }
    if (!meaning.closed && a >= meaning.first && b <= meaning.last &&
        constantOnInterval(spline, a, b)) {
        return diagnosis(DiagnosisCode::degenerateCurve, 2, "the exact stretch is a single point");
    }
    if (meaning.closed) {
        if (a == meaning.last) {
            a = meaning.first;
        }
        if (b == meaning.last) {
            b = meaning.first;
        }
        const bool constant =
            b > a ? constantOnInterval(spline, a, b)
                  : (a == meaning.last || constantOnInterval(spline, a, meaning.last)) &&
                        (b == meaning.first || constantOnInterval(spline, meaning.first, b));
        if (constant) {
            return diagnosis(DiagnosisCode::degenerateCurve, 2,
                             "the exact stretch is a single point");
        }
        if (a == meaning.first && b == meaning.first) {
            return finishPart(clampedPart(spline, meaning.first, meaning.last), meaning, a, b);
        }
        if (b > a) {
            return finishPart(clampedPart(spline, a, b), meaning, a, b);
        }
        const double shiftedEnd = b + (meaning.last - meaning.first);
        if (std::fabs(shiftedEnd) > robust::kMaxCoordinate) {
            return diagnosis(DiagnosisCode::outOfDomain, 2,
                             "a shifted knot exceeds the coordinate domain");
        }
        auto before = clampedPart(spline, a, meaning.last);
        if (b == meaning.first) {
            return finishPart(std::move(before), meaning, a, b);
        }
        auto after = clampedPart(spline, meaning.first, b);
        if (const auto failure =
                joinClosedParts(before, std::move(after), meaning.last - meaning.first)) {
            return *failure;
        }
        return finishPart(std::move(before), meaning, a, b);
    }

    const double innerA = std::max(a, meaning.first);
    const double innerB = std::min(b, meaning.last);
    Spline result = clampedPart(spline, innerA, innerB);
    const int p = spline.degree;
    if (a < meaning.first) {
        const Point2 endpoint = detail::roundedPointAt(meaning, meaning.first);
        const Point2 outer = detail::roundedPointAt(meaning, a);
        const double weight = result.weights.empty() ? 1.0 : result.weights.front();
        std::vector<Point2> ray;
        for (int i = 0; i < p; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(p);
            ray.push_back(
                {outer.x + t * (endpoint.x - outer.x), outer.y + t * (endpoint.y - outer.y)});
        }
        result.controlPoints.insert(result.controlPoints.begin(), ray.begin(), ray.end());
        if (!result.weights.empty()) {
            result.weights.insert(result.weights.begin(), static_cast<std::size_t>(p), weight);
        }
        result.knots.erase(result.knots.begin(), result.knots.begin() + p + 1);
        const auto degree = static_cast<std::size_t>(p);
        result.knots.insert(result.knots.begin(), degree + 1, a);
        result.knots.insert(result.knots.begin() + p + 1, static_cast<std::size_t>(p),
                            meaning.first);
    }
    if (b > meaning.last) {
        const Point2 endpoint = detail::roundedPointAt(meaning, meaning.last);
        const Point2 outer = detail::roundedPointAt(meaning, b);
        const double weight = result.weights.empty() ? 1.0 : result.weights.back();
        for (int i = 1; i <= p; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(p);
            result.controlPoints.push_back(
                {endpoint.x + t * (outer.x - endpoint.x), endpoint.y + t * (outer.y - endpoint.y)});
            if (!result.weights.empty()) {
                result.weights.push_back(weight);
            }
        }
        const auto degree = static_cast<std::size_t>(p);
        result.knots.resize(result.knots.size() - (degree + 1));
        result.knots.insert(result.knots.end(), static_cast<std::size_t>(p), meaning.last);
        result.knots.insert(result.knots.end(), degree + 1, b);
    }
    return finishPart(std::move(result), meaning, a, b);
}

Result<Spline> elevateDegree(const Spline& spline, int newDegree) {
    if (const auto invalid = detail::checkSpline(spline, 0)) {
        return *invalid;
    }
    if (newDegree < spline.degree || newDegree > kMaxSplineDegree) {
        return diagnosis(DiagnosisCode::invalidValue, 1,
                         "the new degree is outside the allowed range");
    }
    if (newDegree == spline.degree) {
        return spline;
    }
    const auto oldDegree = static_cast<std::size_t>(spline.degree);
    const bool clamped =
        multiplicity(spline.knots, spline.knots[oldDegree]) >= oldDegree + 1 &&
        multiplicity(spline.knots, spline.knots[spline.controlPoints.size()]) >= oldDegree + 1;
    const int increase = newDegree - spline.degree;
    const double first = spline.knots[static_cast<std::size_t>(spline.degree)];
    const double last = spline.knots[spline.controlPoints.size()];
    std::vector<double> knots;
    for (std::size_t i = 0; i < spline.knots.size();) {
        const double knot = spline.knots[i];
        std::size_t end = i + 1;
        while (end < spline.knots.size() && spline.knots[end] == knot) {
            ++end;
        }
        knots.insert(knots.end(), end - i, knot);
        if (knot >= first && knot <= last) {
            knots.insert(knots.end(), static_cast<std::size_t>(increase), knot);
        }
        i = end;
    }
    const std::size_t count = knots.size() - static_cast<std::size_t>(newDegree) - 1;
    std::vector<double> parameters(count);
    std::vector<bool> active(count, true);
    double previous = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < count; ++i) {
        const double supportFirst = std::max(first, knots[i]);
        const double supportLast =
            std::min(last, knots[i + static_cast<std::size_t>(newDegree) + 1]);
        if (supportFirst >= supportLast) {
            // Extra copies of an end knot can leave a control point unused
            // (#335).  It is not determined by the curve on its useful
            // interval and must not make the interpolation system singular.
            active[i] = false;
            continue;
        }
        if (clamped) {
            double sum = 0.0;
            for (int j = 1; j <= newDegree; ++j) {
                sum += knots[i + static_cast<std::size_t>(j)];
            }
            parameters[i] =
                std::clamp(sum / static_cast<double>(newDegree), supportFirst, supportLast);
        } else {
            const double lower = std::max(supportFirst, previous);
            parameters[i] = lower + (supportLast - lower) * 0.5;
        }
        if (parameters[i] <= previous) {
            parameters[i] = previous + (supportLast - previous) * 0.5;
        } else if (parameters[i] == supportLast) {
            parameters[i] = std::nextafter(supportLast, supportFirst);
        } else if (parameters[i] == supportFirst) {
            parameters[i] = std::nextafter(supportFirst, supportLast);
        }
        previous = parameters[i];
    }
    std::vector<std::size_t> activeIndices;
    for (std::size_t i = 0; i < count; ++i) {
        if (active[i]) {
            activeIndices.push_back(i);
        }
    }
    std::vector<std::vector<Precise>> matrix(activeIndices.size(),
                                             std::vector<Precise>(activeIndices.size()));
    std::vector<PrecisePoint> values;
    values.reserve(activeIndices.size());
    for (std::size_t row = 0; row < activeIndices.size(); ++row) {
        const auto coefficients =
            preciseBasis(newDegree, parameters[activeIndices[row]], knots, count);
        for (std::size_t column = 0; column < activeIndices.size(); ++column) {
            matrix[row][column] = coefficients[activeIndices[column]];
        }
        values.push_back(preciseEvaluate(spline, parameters[activeIndices[row]]));
    }
    const auto solved = solve(std::move(matrix), std::move(values));
    std::vector<PrecisePoint> exactPoints(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (active[i]) {
            continue;
        }
        const std::size_t source =
            i < activeIndices.front() ? i : spline.controlPoints.size() - (count - i);
        exactPoints[i] = preciseHomogeneous(spline, source);
    }
    for (std::size_t i = 0; i < activeIndices.size(); ++i) {
        exactPoints[activeIndices[i]] = solved[i];
    }
    if (!spline.weights.empty()) {
        Precise smallest = exactPoints.front().w;
        Precise largest = exactPoints.front().w;
        for (const auto& point : exactPoints) {
            if (static_cast<double>(point.w) <= 0.0) {
                return diagnosis(DiagnosisCode::outOfDomain, 1,
                                 "an exact elevated weight is not positive");
            }
            if (static_cast<double>(point.w) < static_cast<double>(smallest)) {
                smallest = point.w;
            }
            if (static_cast<double>(point.w) > static_cast<double>(largest)) {
                largest = point.w;
            }
        }
        if (static_cast<double>(largest - Precise(kMaxSplineWeightRatio) * smallest) >
            kRelativeSplineBand * static_cast<double>(largest)) {
            return diagnosis(DiagnosisCode::outOfDomain, 1,
                             "exact elevated weights exceed the domain");
        }
    }
    for (const auto& point : exactPoints) {
        const Precise exactX = point.x / point.w;
        const Precise exactY = point.y / point.w;
        const double limit = robust::kMaxCoordinate * (1.0 + kRelativeSplineBand);
        if (std::fabs(static_cast<double>(exactX)) > limit ||
            std::fabs(static_cast<double>(exactY)) > limit) {
            return diagnosis(DiagnosisCode::outOfDomain, 1,
                             "an exact elevated control point exceeds the domain");
        }
    }
    std::vector<Homogeneous> points;
    points.reserve(count);
    for (const auto& point : exactPoints) {
        points.push_back({static_cast<double>(point.x), static_cast<double>(point.y),
                          static_cast<double>(point.w)});
    }
    Spline result = fromHomogeneous(newDegree, std::move(knots), points, !spline.weights.empty());
    for (std::size_t i = 0; i < count; ++i) {
        if (!active[i]) {
            const std::size_t source =
                i < activeIndices.front() ? i : spline.controlPoints.size() - (count - i);
            result.controlPoints[i] = spline.controlPoints[source];
        }
    }
    const auto degree = static_cast<std::size_t>(newDegree);
    for (std::size_t i = degree + 1; i + degree + 1 < result.knots.size();) {
        const auto end = std::upper_bound(result.knots.begin() + static_cast<std::ptrdiff_t>(i),
                                          result.knots.end(), result.knots[i]);
        const std::size_t copies =
            static_cast<std::size_t>(end - (result.knots.begin() + static_cast<std::ptrdiff_t>(i)));
        if (copies == degree + 1) {
            const std::size_t right = i;
            result.controlPoints[right] = result.controlPoints[right - 1];
        }
        i += copies;
    }
    return result;
}

}  // namespace solid_space::geom2d

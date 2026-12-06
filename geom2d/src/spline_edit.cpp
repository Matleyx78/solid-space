// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cassert>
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

// A homogeneous coefficient (x, y, w) / denominator. Keeping the common
// denominator exact makes the inverse Boehm steps safe even when they cancel,
// and lets the domain checks use the classical coefficients before rounding.
struct ElevationPoint {
    exact::Dyadic x;
    exact::Dyadic y;
    exact::Dyadic w;
    exact::Dyadic denominator = exact::Dyadic(1.0);
    // Sorted factors of denominator. Their multiset union is a common
    // denominator without multiplying the factors already shared by two
    // coefficients: inverse insertion must not grow integers exponentially.
    std::vector<exact::Dyadic> factors;
};

ElevationPoint elevationPoint(const Spline& spline, std::size_t i) {
    const exact::Dyadic weight(spline.weights.empty() ? 1.0 : spline.weights[i]);
    return {exact::Dyadic(spline.controlPoints[i].x) * weight,
            exact::Dyadic(spline.controlPoints[i].y) * weight,
            weight,
            exact::Dyadic(1.0),
            {}};
}

// (a * left + b * right) / divisor; the divisor is positive. Retaining
// the factors of each denominator bounds their growth by the number of
// classical operations, even when the knot gaps have unrelated odd factors.
ElevationPoint combine(const ElevationPoint& left, const ElevationPoint& right,
                       const exact::Dyadic& a, const exact::Dyadic& b,
                       const exact::Dyadic& divisor) {
    assert(divisor.sign() == robust::Sign::positive);
    ElevationPoint result;
    exact::Dyadic leftScale(1.0);
    exact::Dyadic rightScale(1.0);
    if (compare(left.denominator, right.denominator) == robust::Sign::zero) {
        result.factors = left.factors;
    } else {
        std::size_t i = 0;
        std::size_t j = 0;
        while (i < left.factors.size() || j < right.factors.size()) {
            if (j == right.factors.size() ||
                (i < left.factors.size() &&
                 compare(left.factors[i], right.factors[j]) == robust::Sign::negative)) {
                rightScale *= left.factors[i];
                result.factors.push_back(left.factors[i++]);
            } else if (i == left.factors.size() ||
                       compare(left.factors[i], right.factors[j]) == robust::Sign::positive) {
                leftScale *= right.factors[j];
                result.factors.push_back(right.factors[j++]);
            } else {
                result.factors.push_back(left.factors[i++]);
                ++j;
            }
        }
    }
    const auto leftFactor = a * leftScale;
    const auto rightFactor = b * rightScale;
    result.x = leftFactor * left.x + rightFactor * right.x;
    result.y = leftFactor * left.y + rightFactor * right.y;
    result.w = leftFactor * left.w + rightFactor * right.w;
    result.denominator = divisor * left.denominator * leftScale;
    if (compare(divisor, exact::Dyadic(1.0)) != robust::Sign::zero) {
        const auto place = std::lower_bound(
            result.factors.begin(), result.factors.end(), divisor,
            [](const auto& x, const auto& y) { return compare(x, y) == robust::Sign::negative; });
        result.factors.insert(place, divisor);
    }
    return result;
}

struct ElevationSpline {
    std::size_t degree;
    std::vector<double> knots;
    std::vector<ElevationPoint> points;
};

void insertElevationKnot(ElevationSpline& spline, double parameter) {
    const auto p = spline.degree;
    const auto k = static_cast<std::size_t>(
        std::upper_bound(spline.knots.begin(), spline.knots.end(), parameter) -
        spline.knots.begin() - 1);
    const auto copies = multiplicity(spline.knots, parameter);
    const auto previous = spline.points;
    spline.points.resize(previous.size() + 1);
    for (std::size_t i = k - copies; i < previous.size(); ++i) {
        spline.points[i + 1] = previous[i];
    }
    for (std::size_t i = k - p + 1; i <= k - copies; ++i) {
        const exact::Dyadic low(spline.knots[i]);
        const exact::Dyadic high(spline.knots[i + p]);
        spline.points[i] = combine(previous[i - 1], previous[i], high - exact::Dyadic(parameter),
                                   exact::Dyadic(parameter) - low, high - low);
    }
    spline.knots.insert(spline.knots.begin() + static_cast<std::ptrdiff_t>(k + 1), parameter);
}

// Inverse of one Boehm insertion. At a useful end, the coefficients outside
// the interval are unused: reconstruct them from the used side. At an inner
// knot, reconstruct from both sides to the middle of the affected polygon.
void removeElevationKnot(ElevationSpline& spline, double parameter, double first, double last) {
    const auto found = std::upper_bound(spline.knots.begin(), spline.knots.end(), parameter);
    spline.knots.erase(found - 1);
    const auto k = static_cast<std::size_t>(
        std::upper_bound(spline.knots.begin(), spline.knots.end(), parameter) -
        spline.knots.begin() - 1);
    const auto copies = multiplicity(spline.knots, parameter);
    const auto left = k - spline.degree;
    const auto right = k - copies;
    const auto previous = spline.points;
    spline.points.resize(previous.size() - 1);
    for (std::size_t i = right; i < spline.points.size(); ++i) {
        spline.points[i] = previous[i + 1];
    }
    if (parameter == last) {
        spline.points[left] = previous[left];
    }
    const auto middle = (left + right) / 2;
    auto forwardEnd = middle;
    if (parameter == first) {
        forwardEnd = left;
    } else if (parameter == last) {
        forwardEnd = right;
    }
    for (std::size_t i = left + 1; i <= forwardEnd; ++i) {
        const exact::Dyadic low(spline.knots[i]);
        const exact::Dyadic high(spline.knots[i + spline.degree]);
        spline.points[i] = combine(previous[i], spline.points[i - 1], high - low,
                                   exact::Dyadic(parameter) - high, exact::Dyadic(parameter) - low);
    }
    const auto backwardEnd = parameter == first ? left : middle + 1;
    if (parameter != last) {
        for (std::size_t i = right; i > backwardEnd; --i) {
            const exact::Dyadic low(spline.knots[i]);
            const exact::Dyadic high(spline.knots[i + spline.degree]);
            spline.points[i - 1] =
                combine(previous[i], spline.points[i], high - low, low - exact::Dyadic(parameter),
                        high - exact::Dyadic(parameter));
        }
    }
}

std::vector<double> elevatedKnots(const Spline& spline, int increase) {
    const double first = spline.knots[static_cast<std::size_t>(spline.degree)];
    const double last = spline.knots[spline.controlPoints.size()];
    std::vector<double> knots;
    for (std::size_t i = 0; i < spline.knots.size();) {
        const double knot = spline.knots[i];
        const auto end = std::upper_bound(spline.knots.begin() + static_cast<std::ptrdiff_t>(i),
                                          spline.knots.end(), knot);
        const auto copies = static_cast<std::size_t>(end - spline.knots.begin()) - i;
        knots.insert(knots.end(), copies, knot);
        if (knot >= first && knot <= last) {
            knots.insert(knots.end(), static_cast<std::size_t>(increase), knot);
        }
        i += copies;
    }
    return knots;
}

ElevationSpline classicalElevation(const Spline& spline, std::size_t newDegree) {
    const auto p = static_cast<std::size_t>(spline.degree);
    const double first = spline.knots[p];
    const double last = spline.knots[spline.controlPoints.size()];
    ElevationSpline source{p, spline.knots, {}};
    for (std::size_t i = 0; i < spline.controlPoints.size(); ++i) {
        source.points.push_back(elevationPoint(spline, i));
    }
    // Boehm clamps both useful ends; the outer coefficients are then unused.
    for (const double end : {first, last}) {
        while (multiplicity(source.knots, end) < p + 1) {
            insertElevationKnot(source, end);
        }
    }
    std::vector<double> innerKnots;
    for (const double knot : source.knots) {
        if (knot > first && knot < last && (innerKnots.empty() || innerKnots.back() != knot)) {
            innerKnots.push_back(knot);
        }
    }
    for (const double knot : innerKnots) {
        while (multiplicity(source.knots, knot) < p) {
            insertElevationKnot(source, knot);
        }
    }
    ElevationSpline result{newDegree, std::vector<double>(newDegree + 1, first), {}};
    for (std::size_t k = p; k < source.points.size(); ++k) {
        if (source.knots[k] < first || source.knots[k + 1] > last ||
            source.knots[k] == source.knots[k + 1]) {
            continue;
        }
        std::vector<ElevationPoint> arc(source.points.begin() + static_cast<std::ptrdiff_t>(k - p),
                                        source.points.begin() + static_cast<std::ptrdiff_t>(k + 1));
        for (std::size_t degree = p + 1; degree <= newDegree; ++degree) {
            const auto previous = arc;
            arc.push_back(previous.back());
            for (std::size_t j = 1; j < degree; ++j) {
                arc[j] =
                    combine(previous[j - 1], previous[j], exact::Dyadic(static_cast<double>(j)),
                            exact::Dyadic(static_cast<double>(degree - j)),
                            exact::Dyadic(static_cast<double>(degree)));
            }
        }
        const bool shared =
            !result.points.empty() && multiplicity(source.knots, source.knots[k]) <= p;
        result.points.insert(result.points.end(), arc.begin() + (shared ? 1 : 0), arc.end());
        const double end = source.knots[k + 1];
        const auto copies =
            end == last || multiplicity(source.knots, end) == p + 1 ? newDegree + 1 : newDegree;
        result.knots.insert(result.knots.end(), copies, end);
    }
    // Recompose with the original continuity at each inner knot.
    for (const double knot : innerKnots) {
        const auto wanted = multiplicity(spline.knots, knot) + newDegree - p;
        while (multiplicity(result.knots, knot) > wanted) {
            removeElevationKnot(result, knot, first, last);
        }
    }
    const auto target = elevatedKnots(spline, static_cast<int>(newDegree - p));
    // Restore the outer knots (#339) and any overclamped, unused coefficients
    // (#335). Padding is unused until inverse insertion reconstructs it.
    const auto before = static_cast<std::size_t>(
        std::lower_bound(target.begin(), target.end(), first) - target.begin());
    const auto after = static_cast<std::size_t>(
        target.end() - std::upper_bound(target.begin(), target.end(), last));
    const auto startCopies = multiplicity(target, first);
    const auto endCopies = multiplicity(target, last);
    const auto extraStart = startCopies > newDegree + 1 ? startCopies - newDegree - 1 : 0;
    const auto extraEnd = endCopies > newDegree + 1 ? endCopies - newDegree - 1 : 0;
    result.knots.insert(result.knots.begin(), extraStart, first);
    result.knots.insert(result.knots.begin(), target.begin(),
                        target.begin() + static_cast<std::ptrdiff_t>(before));
    result.knots.insert(result.knots.end(), extraEnd, last);
    result.knots.insert(result.knots.end(), target.end() - static_cast<std::ptrdiff_t>(after),
                        target.end());
    result.points.insert(result.points.begin(), before + extraStart, ElevationPoint{});
    result.points.insert(result.points.end(), after + extraEnd, ElevationPoint{});
    while (multiplicity(result.knots, first) > startCopies) {
        removeElevationKnot(result, first, first, last);
    }
    while (multiplicity(result.knots, last) > endCopies) {
        removeElevationKnot(result, last, first, last);
    }
    assert(result.knots == target);
    // The support test of Spline also finds unused controls at an unclamped
    // repeated end. Their pairs must be restored before the exact diagnoses,
    // just like the overclamped controls of #335.
    for (std::size_t i = 0; i < result.points.size(); ++i) {
        if (target[i + newDegree + 1] <= first) {
            result.points[i] = elevationPoint(spline, i);
        } else if (target[i] >= last) {
            const auto sourceIndex = spline.controlPoints.size() - (result.points.size() - i);
            result.points[i] = elevationPoint(spline, sourceIndex);
        }
    }
    return result;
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
    auto elevated = classicalElevation(spline, static_cast<std::size_t>(newDegree));
    const auto& points = elevated.points;
    std::size_t smallest = 0;
    std::size_t largest = 0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (points[i].w.sign() != robust::Sign::positive) {
            return diagnosis(DiagnosisCode::outOfDomain, 1,
                             "an exact elevated weight is not positive");
        }
        if (compare(points[i].w * points[smallest].denominator,
                    points[smallest].w * points[i].denominator) == robust::Sign::negative) {
            smallest = i;
        }
        if (compare(points[i].w * points[largest].denominator,
                    points[largest].w * points[i].denominator) == robust::Sign::positive) {
            largest = i;
        }
    }
    if (compare(points[largest].w * points[smallest].denominator,
                exact::Dyadic(kMaxSplineWeightRatio) * points[smallest].w *
                    points[largest].denominator) == robust::Sign::positive) {
        return diagnosis(DiagnosisCode::outOfDomain, 1, "exact elevated weights exceed the domain");
    }
    const exact::Dyadic limit(robust::kMaxCoordinate);
    for (const auto& point : points) {
        if (compare(point.x.abs(), limit * point.w) == robust::Sign::positive ||
            compare(point.y.abs(), limit * point.w) == robust::Sign::positive) {
            return diagnosis(DiagnosisCode::outOfDomain, 1,
                             "an exact elevated control point exceeds the domain");
        }
    }
    Spline result{newDegree, std::move(elevated.knots), {}, {}};
    // Normalize weights before rounding so that even very small or very large
    // input weights yield representable, positive output weights.
    const auto& scale = points[largest];
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& point = points[i];
        result.controlPoints.push_back(
            {quotientToDouble(point.x, point.w), quotientToDouble(point.y, point.w)});
        if (!spline.weights.empty()) {
            result.weights.push_back(
                quotientToDouble(point.w * scale.denominator, point.denominator * scale.w));
        }
        const auto degree = static_cast<std::size_t>(newDegree);
        if (result.knots[i] >= result.knots[points.size()] ||
            result.knots[i + degree + 1] <= result.knots[degree]) {
            const std::size_t source = result.knots[i + degree + 1] <= result.knots[degree]
                                           ? i
                                           : spline.controlPoints.size() - (points.size() - i);
            result.controlPoints.back() = spline.controlPoints[source];
        }
    }
    return result;
}

}  // namespace solid_space::geom2d

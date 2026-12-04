// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/geom2d/spline_fit.hpp"
#include "spline_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace solid_space::corpus {
namespace {

// A trial evaluation in double, independent of geom2d, for entro_tolleranza
// (the PS5 card): de Boor on a fine grid of each span, then a ternary search
// around the nearest sample. Its error is far below the margin of 1e-9 times
// the tolerance, and far above the rounding of the construction.

/// Samples per knot span of the grid.
constexpr int kSamplesPerSpan = 256;
/// Steps of the ternary search around the nearest sample.
constexpr int kSearchSteps = 200;
/// The margin on the tolerance, relative to it (the PS5 card).
constexpr double kToleranceMargin = 1e-9;

robust::Point2 splinePoint(const geom2d::Spline& spline, double u) {
    const int p = spline.degree;
    const auto& knots = spline.knots;
    const std::size_t n = spline.controlPoints.size();
    std::size_t span = static_cast<std::size_t>(p);
    while (span + 1 < n && knots[span + 1] <= u) {
        ++span;
    }
    std::vector<robust::Point2> points(static_cast<std::size_t>(p) + 1);
    std::vector<double> weights(static_cast<std::size_t>(p) + 1);
    for (int j = 0; j <= p; ++j) {
        const auto index = span - static_cast<std::size_t>(p) + static_cast<std::size_t>(j);
        const double weight = spline.weights.empty() ? 1.0 : spline.weights[index];
        weights[static_cast<std::size_t>(j)] = weight;
        points[static_cast<std::size_t>(j)] = {spline.controlPoints[index].x * weight,
                                               spline.controlPoints[index].y * weight};
    }
    for (int r = 1; r <= p; ++r) {
        for (int j = p; j >= r; --j) {
            const auto index = span - static_cast<std::size_t>(p) + static_cast<std::size_t>(j);
            const double left = knots[index];
            const double right = knots[index + static_cast<std::size_t>(p - r) + 1];
            const double alpha = (u - left) / (right - left);
            const auto at = static_cast<std::size_t>(j);
            points[at] = {(1.0 - alpha) * points[at - 1].x + alpha * points[at].x,
                          (1.0 - alpha) * points[at - 1].y + alpha * points[at].y};
            weights[at] = (1.0 - alpha) * weights[at - 1] + alpha * weights[at];
        }
    }
    const auto top = static_cast<std::size_t>(p);
    return {points[top].x / weights[top], points[top].y / weights[top]};
}

double distanceFrom(const geom2d::Spline& spline, robust::Point2 q, double u) {
    const auto point = splinePoint(spline, u);
    return std::hypot(point.x - q.x, point.y - q.y);
}

double distanceToCurve(const geom2d::Spline& spline, robust::Point2 q) {
    const auto p = static_cast<std::size_t>(spline.degree);
    const auto& knots = spline.knots;
    const std::size_t n = spline.controlPoints.size();
    double best = std::numeric_limits<double>::infinity();
    double bestParameter = knots[p];
    double step = 0.0;
    for (std::size_t span = p; span < n; ++span) {
        const double start = knots[span];
        const double end = knots[span + 1];
        if (!(end > start)) {
            continue;
        }
        for (int i = 0; i <= kSamplesPerSpan; ++i) {
            const double u = start + (end - start) * i / kSamplesPerSpan;
            const double distance = distanceFrom(spline, q, u);
            if (distance < best) {
                best = distance;
                bestParameter = u;
                step = (end - start) / kSamplesPerSpan;
            }
        }
    }
    double low = std::max(knots[p], bestParameter - step);
    double high = std::min(knots[n], bestParameter + step);
    for (int i = 0; i < kSearchSteps; ++i) {
        const double first = low + (high - low) / 3.0;
        const double second = high - (high - low) / 3.0;
        if (distanceFrom(spline, q, first) < distanceFrom(spline, q, second)) {
            high = second;
        } else {
            low = first;
        }
    }
    return std::min(best, distanceFrom(spline, q, 0.5 * (low + high)));
}

/// Whether every inner fit point lies within the tolerance of the curve.
bool withinTolerance(const geom2d::Spline& spline, const geom2d::FitData& fit) {
    std::size_t count = fit.points.size();
    if (fit.closed && count >= 2 && fit.points.front().x == fit.points.back().x &&
        fit.points.front().y == fit.points.back().y) {
        --count;
    }
    const std::size_t last = fit.closed ? count : count - 1;
    const double limit = fit.tolerance * (1.0 + kToleranceMargin);
    for (std::size_t k = 1; k < last; ++k) {
        if (!(distanceToCurve(spline, fit.points[k]) <= limit)) {
            return false;
        }
    }
    return true;
}

Value writeKnots(const std::vector<double>& knots) {
    Value::List items;
    items.reserve(knots.size());
    for (const double knot : knots) {
        items.push_back(Value::number(knot));
    }
    return Value::list(std::move(items));
}

Value fitSplineOperation(const Value& input) {
    const auto fit = readFitData(field(input, "passaggio"), "passaggio");
    const auto result = geom2d::fitSpline(fit);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& spline = result.value();
    Value::Group group{
        {"spline", writeSpline(spline)},
        {"nodi", writeKnots(spline.knots)},
        {"numero_punti_di_controllo",
         Value::integer(static_cast<std::int64_t>(spline.controlPoints.size()))},
        {"inizio", writePoint(spline.controlPoints.front())},
        {"fine", writePoint(spline.controlPoints.back())},
    };
    if (fit.tolerance > 0.0) {
        group.emplace_back("entro_tolleranza", Value::boolean(withinTolerance(spline, fit)));
    }
    return Value::group(std::move(group));
}

std::size_t readIndex(const Value& value) {
    const double number = readNumber(value, "indice");
    if (!(number >= 0.0) || number != std::trunc(number) ||
        number > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
        throw std::runtime_error("indice: expected a nonnegative integer");
    }
    return static_cast<std::size_t>(number);
}

Value kinkSplineOperation(const Value& input) {
    const auto fit = readFitData(field(input, "passaggio"), "passaggio");
    const auto index = readIndex(field(input, "indice"));
    const auto result = geom2d::kinkSpline(fit, index);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"spline", writeSpline(result.value())}});
}

const Registration kFitSpline("fitSpline", fitSplineOperation);
const Registration kKinkSpline("kinkSpline", kinkSplineOperation);

}  // namespace
}  // namespace solid_space::corpus

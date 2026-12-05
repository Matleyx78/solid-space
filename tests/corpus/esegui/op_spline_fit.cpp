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
#include <utility>
#include <vector>

namespace solid_space::corpus {
namespace {

// A trial evaluation in double, independent of geom2d, for entro_tolleranza
// (the PS5 card): de Boor on a fine grid of each span, then a few Newton steps
// on the parameter from the nearest sample. Newton seeks a zero of
// f(u) = (C(u) - q) . C'(u), the derivative of half the squared distance,
// with f'(u) = |C'(u)|^2 + (C(u) - q) . C''(u); the derivatives come from de
// Boor on the derivative control points of the span, and the quotient rule for
// a rational spline. The distance kept is the smallest among the evaluated
// points, so a step that does not converge cannot make it smaller than the
// true one. Its error is far below the margin of 1e-9 times the tolerance, and
// far above the rounding of the construction.

/// Samples per knot span of the grid.
constexpr int kSamplesPerSpan = 256;
/// Newton steps from the nearest sample.
constexpr int kNewtonSteps = 8;
/// The margin on the tolerance, relative to it (the PS5 card).
constexpr double kToleranceMargin = 1e-9;

/// A point in homogeneous coordinates: (w x, w y, w).
struct Homogeneous {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
};

/// A point of the spline and its first two derivatives at a parameter.
struct Derivatives {
    robust::Point2 point;
    robust::Point2 first;
    robust::Point2 second;
};

/// The index s of the knot span [u_s, u_{s+1}) that holds u, within p..n-1.
std::size_t findSpan(const geom2d::Spline& spline, double u) {
    const auto& knots = spline.knots;
    const std::size_t n = spline.controlPoints.size();
    auto span = static_cast<std::size_t>(spline.degree);
    while (span + 1 < n && knots[span + 1] <= u) {
        ++span;
    }
    return span;
}

/// de Boor on the points of one span. The point local[j] has index
/// first + j, and knot i of the curve is knots[i + shift]: shift is m for the
/// m-th derivative curve, whose knot vector drops m knots at each end.
Homogeneous deBoor(std::vector<Homogeneous> local, const std::vector<double>& knots,
                   std::size_t first, std::size_t shift, int degree, double u) {
    for (int r = 1; r <= degree; ++r) {
        for (int j = degree; j >= r; --j) {
            const std::size_t index = first + static_cast<std::size_t>(j);
            const double left = knots[index + shift];
            const double right = knots[index + shift + static_cast<std::size_t>(degree - r) + 1];
            const double alpha = (u - left) / (right - left);
            const auto at = static_cast<std::size_t>(j);
            local[at] = {(1.0 - alpha) * local[at - 1].x + alpha * local[at].x,
                         (1.0 - alpha) * local[at - 1].y + alpha * local[at].y,
                         (1.0 - alpha) * local[at - 1].w + alpha * local[at].w};
        }
    }
    return local[static_cast<std::size_t>(degree)];
}

Derivatives evaluate(const geom2d::Spline& spline, double u) {
    const int p = spline.degree;
    const auto& knots = spline.knots;
    const std::size_t span = findSpan(spline, u);
    const std::size_t first = span - static_cast<std::size_t>(p);
    // Level m holds the control points of the m-th derivative curve that act
    // on the span: indices first..span-m, degree p-m. A level beyond the
    // degree is zero.
    std::vector<Homogeneous> level(static_cast<std::size_t>(p) + 1);
    for (std::size_t j = 0; j < level.size(); ++j) {
        const double weight = spline.weights.empty() ? 1.0 : spline.weights[first + j];
        const auto& point = spline.controlPoints[first + j];
        level[j] = {point.x * weight, point.y * weight, weight};
    }
    std::vector<Homogeneous> values(3);
    for (int m = 0; m <= std::min(p, 2); ++m) {
        const auto mIndex = static_cast<std::size_t>(m);
        values[mIndex] = deBoor(level, knots, first, mIndex, p - m, u);
        if (m == std::min(p, 2)) {
            break;
        }
        // D^{m+1}_i = (p - m) (D^m_{i+1} - D^m_i) / (u_{i+p+1} - u_{i+m+1}):
        // the denominator spans [u_s, u_{s+1}], which is not empty.
        std::vector<Homogeneous> next(level.size() - 1);
        for (std::size_t j = 0; j < next.size(); ++j) {
            const std::size_t i = first + j;
            const double factor =
                static_cast<double>(p - m) /
                (knots[i + static_cast<std::size_t>(p) + 1] - knots[i + mIndex + 1]);
            next[j] = {factor * (level[j + 1].x - level[j].x),
                       factor * (level[j + 1].y - level[j].y),
                       factor * (level[j + 1].w - level[j].w)};
        }
        level = std::move(next);
    }
    // The quotient rule for C = A / w.
    const auto& a = values[0];
    const auto& a1 = values[1];
    const auto& a2 = values[2];
    const robust::Point2 point{a.x / a.w, a.y / a.w};
    const robust::Point2 tangent{(a1.x - a1.w * point.x) / a.w, (a1.y - a1.w * point.y) / a.w};
    const robust::Point2 second{(a2.x - 2.0 * a1.w * tangent.x - a2.w * point.x) / a.w,
                                (a2.y - 2.0 * a1.w * tangent.y - a2.w * point.y) / a.w};
    return {point, tangent, second};
}

double distanceFrom(const geom2d::Spline& spline, robust::Point2 q, double u) {
    const auto point = evaluate(spline, u).point;
    return std::hypot(point.x - q.x, point.y - q.y);
}

double distanceToCurve(const geom2d::Spline& spline, robust::Point2 q) {
    const auto p = static_cast<std::size_t>(spline.degree);
    const auto& knots = spline.knots;
    const std::size_t n = spline.controlPoints.size();
    double best = std::numeric_limits<double>::infinity();
    double bestParameter = knots[p];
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
            }
        }
    }
    const double low = knots[p];
    const double high = knots[n];
    double u = bestParameter;
    for (int step = 0; step < kNewtonSteps; ++step) {
        const auto d = evaluate(spline, u);
        const double dx = d.point.x - q.x;
        const double dy = d.point.y - q.y;
        const double f = dx * d.first.x + dy * d.first.y;
        const double slope =
            d.first.x * d.first.x + d.first.y * d.first.y + dx * d.second.x + dy * d.second.y;
        if (!(slope > 0.0)) {
            break;
        }
        u = std::clamp(u - f / slope, low, high);
        best = std::min(best, distanceFrom(spline, q, u));
    }
    return best;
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

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "bernstein.hpp"
#include "exact/dyadic.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::BernsteinPolynomial;
using detail::BernsteinRange;
using detail::SplineMeaning;
using exact::Dyadic;
using robust::Sign;

struct Homogeneous {
    Dyadic x;
    Dyadic y;
    Dyadic w;

    [[nodiscard]] const Dyadic& coordinate(std::size_t axis) const noexcept {
        return axis == 0 ? x : y;
    }
};

using Controls = std::vector<Homogeneous>;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

Homogeneous blend(const Homogeneous& a, const Homogeneous& b, const Dyadic& left,
                  const Dyadic& right) {
    return {(a.x * left) + (b.x * right), (a.y * left) + (b.y * right),
            (a.w * left) + (b.w * right)};
}

Homogeneous scaled(const Homogeneous& point, const Dyadic& factor) {
    return {point.x * factor, point.y * factor, point.w * factor};
}

// Polynomial de Boor on a single PS2 span, in its local Bernstein basis.
// All coefficients at a level have a common positive denominator, which can
// be dropped at the end: it cancels in X/W and Y/W. This keeps hulls tight
// even when PS2's interval coefficients cannot resolve a very short knot
// span, or when independent errors in X and W would obscure an extremum.
Controls homogeneousControls(const SplineMeaning& meaning, const detail::BezierSpan& span) {
    const auto degree = static_cast<std::size_t>(meaning.spline.degree);
    const auto& knots = meaning.spline.knots;
    const auto start = Dyadic(span.start);
    const auto end = Dyadic(span.end);
    std::vector<Controls> level(degree + 1);
    for (std::size_t j = 0; j <= degree; ++j) {
        const auto i = span.knot - degree + j;
        const auto point = meaning.spline.controlPoints[i];
        const Dyadic weight(meaning.weights[i]);
        level[j].push_back({Dyadic(point.x) * weight, Dyadic(point.y) * weight, weight});
    }
    const Dyadic one(1.0);
    for (std::size_t r = 1; r <= degree; ++r) {
        std::vector<Dyadic> prefix(degree + 2, one);
        std::vector<Dyadic> gaps(degree + 1);
        for (std::size_t j = r; j <= degree; ++j) {
            const auto i = span.knot - degree + j;
            gaps[j] = Dyadic(knots[i + degree + 1 - r]) - Dyadic(knots[i]);
            prefix[j + 1] = prefix[j] * gaps[j];
        }
        auto suffix = one;
        for (std::size_t j = degree; j >= r; --j) {
            const auto i = span.knot - degree + j;
            const auto low = Dyadic(knots[i]);
            const auto high = Dyadic(knots[i + degree + 1 - r]);
            const auto scale = prefix[j] * suffix;
            const auto& a = level[j - 1];
            const auto& b = level[j];
            Controls next(r + 1);
            // Multiplication by a linear Bernstein factor raises the degree.
            // The common divisor r in the product formula is dropped too.
            for (std::size_t k = 0; k <= r; ++k) {
                if (k < r) {
                    const auto factor =
                        scale * Dyadic::fromInteger(static_cast<std::int64_t>(r - k));
                    next[k] = blend(a[k], b[k], (high - start) * factor, (start - low) * factor);
                }
                if (k > 0) {
                    const auto factor = scale * Dyadic::fromInteger(static_cast<std::int64_t>(k));
                    const auto term =
                        blend(a[k - 1], b[k - 1], (high - end) * factor, (end - low) * factor);
                    next[k].x += term.x;
                    next[k].y += term.y;
                    next[k].w += term.w;
                }
            }
            level[j] = std::move(next);
            suffix *= gaps[j];
        }
    }
    return std::move(level.back());
}

struct Split {
    Controls before;
    Controls after;
};

// De Casteljau with exact barycentric numerators. Multiply each extracted
// coefficient by the missing powers of the common denominator.
Split split(Controls row, const Dyadic& left, const Dyadic& right) {
    const auto total = left + right;
    const auto degree = row.size() - 1;
    Split result{Controls(row.size()), Controls(row.size())};
    std::vector<Dyadic> powers(row.size(), Dyadic(1.0));
    for (std::size_t i = 1; i <= degree; ++i) {
        powers[i] = powers[i - 1] * total;
    }
    for (std::size_t i = 0; i <= degree; ++i) {
        const auto last = degree - i;
        result.before[i] = scaled(row.front(), powers[last]);
        result.after[last] = scaled(row[last], powers[last]);
        for (std::size_t j = 0; j < last; ++j) {
            row[j] = blend(row[j], row[j + 1], left, right);
        }
    }
    return result;
}

Split bisect(const Controls& controls) {
    const Dyadic half(0.5);
    return split(controls, half, half);
}

Controls restrictTo(const Controls& controls, double low, double high) {
    const Dyadic a(low);
    const Dyadic b(high);
    const Dyadic one(1.0);
    auto tail = low > 0.0 ? split(controls, one - a, a).after : controls;
    return high < 1.0 ? split(std::move(tail), one - b, b - a).before : std::move(tail);
}

BernsteinRange projection(const Homogeneous& point, std::size_t axis) {
    const auto& value = point.coordinate(axis);
    const auto& weight = point.w;
    const double rounded = exact::quotientToDouble(value, weight);
    const auto side = exact::compare(value, Dyadic(rounded) * weight);
    return {side == Sign::negative ? std::nextafter(rounded, -kInfinity) : rounded,
            side == Sign::positive ? std::nextafter(rounded, kInfinity) : rounded};
}

BernsteinRange unite(BernsteinRange a, BernsteinRange b) {
    return {std::min(a.lower, b.lower), std::max(a.upper, b.upper)};
}

BernsteinRange hull(const Controls& controls, std::size_t axis) {
    auto range = projection(controls.front(), axis);
    for (const auto& point : std::span(controls).subspan(1)) {
        range = unite(range, projection(point, axis));
    }
    return range;
}

BernsteinRange ends(const Controls& controls, std::size_t axis) {
    return unite(projection(controls.front(), axis), projection(controls.back(), axis));
}

// The exact dyadic net remains available for refining any PS3 outcome,
// including unresolved ones. The PS3 copy is scaled by one positive weight
// to avoid overflow without altering any of the roots.
struct SpanPolynomials {
    BernsteinPolynomial x;
    BernsteinPolynomial y;
    BernsteinPolynomial w;
};

SpanPolynomials polynomials(const Controls& controls) {
    const auto& weight = std::ranges::max_element(controls, [](const auto& a, const auto& b) {
                             return exact::compare(a.w, b.w) == Sign::negative;
                         })->w;
    const auto axisPolynomial = [&](auto coordinate) {
        std::vector<exact::Interval> coefficients;
        coefficients.reserve(controls.size());
        for (const auto& point : controls) {
            const auto& value = point.*coordinate;
            const double centre = exact::quotientToDouble(value, weight);
            const double radius = std::nextafter(std::fabs(centre), kInfinity) - std::fabs(centre);
            coefficients.push_back({centre, value.isZero() ? 0.0 : radius});
        }
        return BernsteinPolynomial(0.0, 1.0, std::move(coefficients));
    };
    return {axisPolynomial(&Homogeneous::x), axisPolynomial(&Homogeneous::y),
            axisPolynomial(&Homogeneous::w)};
}

// PS3's threshold only chooses the initial cells. It does not certify a
// rectangle hit or set the accuracy of the bounding box.
std::vector<detail::BernsteinRoot> candidates(const BernsteinPolynomial& polynomial,
                                              double threshold) {
    for (const auto& coefficient : polynomial.coefficients()) {
        // A coefficient interval may straddle zero even on a flat side.
        threshold = std::max(threshold, 4.0 * coefficient.radius);
    }
    auto found = detail::roots(polynomial, threshold);
    for (auto& root : found) {
        if (root.kind == detail::BernsteinRootKind::simple) {
            root = detail::narrowed(polynomial, root, 0.0);
        }
    }
    return found;
}

BernsteinRange refinedRange(Controls initial, std::size_t axis, double error) {
    auto seen = ends(initial, axis);
    // Compare the outer hull to INWARD bounds of actual samples. Two
    // directed endpoint roundings cost at most two ulps in total.
    auto sampleLow =
        std::min(projection(initial.front(), axis).upper, projection(initial.back(), axis).upper);
    auto sampleHigh =
        std::max(projection(initial.front(), axis).lower, projection(initial.back(), axis).lower);
    std::vector<Controls> pending;
    pending.push_back(std::move(initial));
    while (!pending.empty()) {
        auto cell = std::move(pending.back());
        pending.pop_back();
        const auto outer = hull(cell, axis);
        if (sampleLow - outer.lower <= error && outer.upper - sampleHigh <= error) {
            seen = unite(seen, outer);
            continue;
        }
        auto halves = bisect(cell);
        const auto middle = projection(halves.before.back(), axis);
        sampleLow = std::min(sampleLow, middle.upper);
        sampleHigh = std::max(sampleHigh, middle.lower);
        pending.push_back(std::move(halves.after));
        pending.push_back(std::move(halves.before));
    }
    return seen;
}

BernsteinRange axisBounds(const Controls& controls, const BernsteinPolynomial& numerator,
                          const BernsteinPolynomial& weight, std::size_t axis, double magnitude) {
    auto outer = ends(controls, axis);
    const auto slope =
        (detail::derivative(numerator) * weight) - (numerator * detail::derivative(weight));
    const auto roots = candidates(slope, kRelativeSplineBand * magnitude);
    // Half the public budget leaves room for the rounding of the test
    // itself. Below the contract's scale floor, keep enough room for two
    // directed roundings even when the input coordinates are subnormal.
    constexpr double kRoundingFloor = 4.0 * std::numeric_limits<double>::denorm_min();
    const double error = std::max(kRelativePointError * magnitude / 2.0, kRoundingFloor);
    for (const auto& root : roots) {
        if (root.lower < root.upper) {
            outer = unite(outer,
                          refinedRange(restrictTo(controls, root.lower, root.upper), axis, error));
        } else if (root.lower > 0.0 && root.lower < 1.0) {
            const Dyadic parameter(root.lower);
            outer = unite(
                outer, projection(split(controls, Dyadic(1.0) - parameter, parameter).before.back(),
                                  axis));
        }
    }
    return outer;
}

AxisBox curveBounds(const SplineMeaning& meaning) {
    AxisBox box{{kInfinity, kInfinity}, {-kInfinity, -kInfinity}};
    for (const auto& span : meaning.spans) {
        const auto controls = homogeneousControls(meaning, span);
        const auto p = polynomials(controls);
        const auto x = axisBounds(controls, p.x, p.w, 0, meaning.magnitude);
        const auto y = axisBounds(controls, p.y, p.w, 1, meaning.magnitude);
        box.min = {std::min(box.min.x, x.lower), std::min(box.min.y, y.lower)};
        box.max = {std::max(box.max.x, x.upper), std::max(box.max.y, y.upper)};
    }
    return box;
}

std::optional<Diagnosis> checkCorner(Point2 point, std::size_t input) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, input,
                         "a coordinate of the point is NaN or infinite"};
    }
    if (std::fabs(point.x) > robust::kMaxCoordinate ||
        std::fabs(point.y) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, input,
                         "a coordinate of the point is beyond robust::kMaxCoordinate"};
    }
    return std::nullopt;
}

AxisBox rectangle(Point2 a, Point2 b) {
    return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

bool contains(const AxisBox& box, const Homogeneous& point) {
    const auto& weight = point.w;
    const auto between = [&](std::size_t axis, double low, double high) {
        return exact::compare(point.coordinate(axis), Dyadic(low) * weight) != Sign::negative &&
               exact::compare(point.coordinate(axis), Dyadic(high) * weight) != Sign::positive;
    };
    return between(0, box.min.x, box.max.x) && between(1, box.min.y, box.max.y);
}

bool meetsCell(Controls initial, const AxisBox& box, double cellWidth) {
    std::vector<Controls> pending;
    pending.push_back(std::move(initial));
    while (!pending.empty()) {
        auto cell = std::move(pending.back());
        pending.pop_back();
        const auto x = hull(cell, 0);
        const auto y = hull(cell, 1);
        if (x.upper < box.min.x || x.lower > box.max.x || y.upper < box.min.y ||
            y.lower > box.max.y) {
            continue;
        }
        if (contains(box, cell.front()) || contains(box, cell.back())) {
            return true;
        }
        // If a hull this small overlaps the box, the curve is at most its
        // diagonal away. The width is a quarter of delta, so even the
        // Euclidean diagonal is strictly inside the declared band.
        if (x.upper - x.lower <= cellWidth && y.upper - y.lower <= cellWidth) {
            return true;
        }
        auto halves = bisect(cell);
        pending.push_back(std::move(halves.after));
        pending.push_back(std::move(halves.before));
    }
    return false;
}

bool meetsSpan(const Controls& controls, const AxisBox& box, double delta) {
    if (contains(box, controls.front()) || contains(box, controls.back())) {
        return true;
    }
    const auto p = polynomials(controls);
    const std::array sides{std::pair{&p.x, box.min.x}, std::pair{&p.x, box.max.x},
                           std::pair{&p.y, box.min.y}, std::pair{&p.y, box.max.y}};
    // Starting outside, a hit has to cross a side. Only skip the cells
    // outside the PS3 root coverage; inside, test the full two-dimensional
    // hull instead of treating a group or unresolved cell as a crossing.
    const double width = std::max(delta / 4.0, 4.0 * std::numeric_limits<double>::denorm_min());
    for (const auto& [side, coordinate] : sides) {
        const auto equation = *side - (exact::intervalOf(coordinate) * p.w);
        for (const auto& root : candidates(equation, delta / 4.0)) {
            if (root.lower < root.upper) {
                if (meetsCell(restrictTo(controls, root.lower, root.upper), box, width)) {
                    return true;
                }
            } else if (root.lower > 0.0 && root.lower < 1.0) {
                const Dyadic parameter(root.lower);
                if (contains(box,
                             split(controls, Dyadic(1.0) - parameter, parameter).before.back())) {
                    return true;
                }
            }
        }
    }
    return false;
}

template <typename Decide>
Result<bool> withRectangle(const Spline& spline, Point2 corner, Point2 opposite, Decide decide) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    if (const auto diagnosis = checkCorner(corner, 1)) {
        return *diagnosis;
    }
    if (const auto diagnosis = checkCorner(opposite, 2)) {
        return *diagnosis;
    }
    return decide(meaning.value(), rectangle(corner, opposite));
}

}  // namespace

Result<AxisBox> bounds(const Spline& spline) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    return curveBounds(meaning.value());
}

Result<bool> meetsRectangle(const Spline& spline, Point2 corner, Point2 oppositeCorner) {
    return withRectangle(spline, corner, oppositeCorner, [](const auto& meaning, const auto& box) {
        const double magnitude =
            std::max({meaning.magnitude, std::fabs(box.min.x), std::fabs(box.min.y),
                      std::fabs(box.max.x), std::fabs(box.max.y)});
        const double delta = kRelativeSplineBand * magnitude;
        return std::ranges::any_of(meaning.spans, [&](const auto& span) {
            return meetsSpan(homogeneousControls(meaning, span), box, delta);
        });
    });
}

Result<bool> withinRectangle(const Spline& spline, Point2 corner, Point2 oppositeCorner) {
    return withRectangle(spline, corner, oppositeCorner, [](const auto& meaning, const auto& box) {
        const auto outer = curveBounds(meaning);
        return outer.min.x >= box.min.x && outer.min.y >= box.min.y && outer.max.x <= box.max.x &&
               outer.max.y <= box.max.y;
    });
}

}  // namespace solid_space::geom2d

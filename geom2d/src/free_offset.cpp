// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "bernstein.hpp"
#include "cubic_approximation.hpp"
#include "ellipse_meaning.hpp"
#include "exact/interval.hpp"
#include "exact/polynomial.hpp"
#include "free_offset_pair.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/tolerance.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::ApproximatedCurve;
using detail::CurveJet;
using detail::IntervalPoint;
using detail::ParameterSide;
using exact::Interval;

Interval constant(double value) {
    return exact::intervalOf(value);
}

Interval around(double centre, double radius) {
    return {centre, radius};
}

std::pair<Interval, Interval> cosSin(const Interval& angle) {
    const auto value = robust::sinCos(angle.centre);
    const double radius = (angle.radius * (1.0 + 0x1p-40)) + 0x1p-50;
    return {{value.cosine, radius}, {value.sine, radius}};
}

struct Values {
    IntervalPoint point;
    IntervalPoint derivative;
};

IntervalPoint hull(const IntervalPoint& first, const IntervalPoint& second) {
    return {detail::intervalHull(first.x, second.x), detail::intervalHull(first.y, second.y)};
}

// Bernstein coefficients of the homogeneous derivatives enclose C'' through
// W C'' = A'' - 2 W' C' - W'' C, including rational spans.
IntervalPoint secondDerivativeEnvelope(const detail::SplineMeaning& spline, double from, double to,
                                       const detail::SplineEnvelope& base) {
    const auto index = detail::spanAt(spline, from, detail::SpanSide::after);
    const auto degree = static_cast<std::size_t>(spline.spline.degree);
    std::vector<detail::HomogeneousInterval> derivatives;
    for (std::size_t order = 0; order <= 2; ++order) {
        detail::HomogeneousInterval range{constant(0.0), constant(0.0), constant(0.0)};
        if (order <= degree) {
            std::vector<double> arguments(degree - order, from);
            range = detail::blossom(spline, index, arguments, static_cast<int>(order));
            for (std::size_t coefficient = 0; coefficient < arguments.size(); ++coefficient) {
                arguments[coefficient] = to;
                const auto value =
                    detail::blossom(spline, index, arguments, static_cast<int>(order));
                range = {detail::intervalHull(range.x, value.x),
                         detail::intervalHull(range.y, value.y),
                         detail::intervalHull(range.w, value.w)};
            }
        }
        derivatives.push_back(range);
    }
    const auto& weight = derivatives[0].w;
    const auto twiceFirst = constant(2.0) * derivatives[1].w;
    return {exact::quotient(derivatives[2].x - (twiceFirst * base.derivative.x) -
                                (derivatives[2].w * base.point.x),
                            weight),
            exact::quotient(derivatives[2].y - (twiceFirst * base.derivative.y) -
                                (derivatives[2].w * base.point.y),
                            weight)};
}

Values splineOffsetEnvelope(const detail::SplineMeaning& spline, double distance, double from,
                            double to) {
    std::vector<std::pair<double, double>> pending{{from, to}};
    Values result;
    bool initialized = false;
    while (!pending.empty()) {
        const auto [lower, upper] = pending.back();
        pending.pop_back();
        const auto base = detail::envelope(spline, lower, upper);
        const auto second = secondDerivativeEnvelope(spline, lower, upper, base);
        const auto& first = base.derivative;
        const Interval speed = exact::squareRoot((first.x * first.x) + (first.y * first.y));
        const Interval curvature =
            exact::quotient((first.x * second.y) - (first.y * second.x), speed * speed * speed);
        const Interval stretch = constant(1.0) - (constant(distance) * curvature);
        const Values value{{base.point.x + (constant(distance) * exact::quotient(-first.y, speed)),
                            base.point.y + (constant(distance) * exact::quotient(first.x, speed))},
                           {first.x * stretch, first.y * stretch}};
        // A wide box can contain zero velocity even on a regular source
        // span. Tighten it before PS4 sees an infinite envelope.
        const double middle = lower + ((upper - lower) / 2.0);
        if ((!exact::isKnown(value.derivative.x) || !exact::isKnown(value.derivative.y)) &&
            lower < middle && middle < upper) {
            pending.emplace_back(middle, upper);
            pending.emplace_back(lower, middle);
            continue;
        }
        if (!initialized) {
            result = value;
            initialized = true;
        } else {
            result = {hull(result.point, value.point), hull(result.derivative, value.derivative)};
        }
    }
    return result;
}

struct RawPart {
    enum class Kind : std::uint8_t { spline, arc, line } kind = Kind::spline;
    double from = 0.0;
    double to = 0.0;
    Point2 center{};
    double firstAngle = 0.0;
    double angleSpan = 0.0;
    IntervalPoint lineStart{};
    IntervalPoint lineEnd{};
};

Point2 roundedVector(const detail::ExactPoint& value) {
    const auto approximation = detail::approximationOf(value);
    if (!approximation) {
        return {};
    }
    return {approximation->x.centre, approximation->y.centre};
}

// Work in the normalized parameter of each span. The homogeneous de Boor
// recursion keeps a common positive denominator, so its derivative numerators
// are exact polynomials even for rational splines and nonuniform knots.
using exact::Dyadic;
using exact::Polynomial;

struct PolynomialPoint {
    Polynomial x;
    Polynomial y;
    Polynomial w;
};

PolynomialPoint homogeneousPolynomial(const detail::SplineMeaning& spline, std::size_t index) {
    const auto& span = spline.spans[index];
    const auto degree = static_cast<std::size_t>(spline.spline.degree);
    const Polynomial parameter({Dyadic(span.start), Dyadic(span.end) - Dyadic(span.start)});
    std::vector<PolynomialPoint> level;
    for (std::size_t j = 0; j <= degree; ++j) {
        const auto i = span.knot - degree + j;
        const Dyadic weight(spline.weights[i]);
        level.push_back({Polynomial({Dyadic(spline.spline.controlPoints[i].x) * weight}),
                         Polynomial({Dyadic(spline.spline.controlPoints[i].y) * weight}),
                         Polynomial({weight})});
    }
    for (std::size_t r = 1; r <= degree; ++r) {
        std::vector<Dyadic> gaps(degree + 1);
        for (std::size_t j = r; j <= degree; ++j) {
            const auto i = span.knot - degree + j;
            gaps[j] =
                Dyadic(spline.spline.knots[i + degree + 1 - r]) - Dyadic(spline.spline.knots[i]);
        }
        for (std::size_t j = degree; j >= r; --j) {
            const auto i = span.knot - degree + j;
            Dyadic others(1.0);
            for (std::size_t k = r; k <= degree; ++k) {
                if (k != j) {
                    others *= gaps[k];
                }
            }
            const auto low = parameter - Polynomial({Dyadic(spline.spline.knots[i])});
            const auto high =
                Polynomial({Dyadic(spline.spline.knots[i + degree + 1 - r])}) - parameter;
            level[j] = {((high * level[j - 1].x) + (low * level[j].x)) * others,
                        ((high * level[j - 1].y) + (low * level[j].y)) * others,
                        ((high * level[j - 1].w) + (low * level[j].w)) * others};
        }
    }
    return level.back();
}

struct PolynomialDivision {
    Polynomial quotient;
    Polynomial remainder;
};

// Pseudo-division has no degree limit and never rounds a common zero away.
// Both coordinates use the same dividend degree and therefore the same
// positive scale lead(divisor)^(degree-deg(divisor)+1).
PolynomialDivision dividePolynomial(const Polynomial& dividend, const Polynomial& divisor,
                                    int degree) {
    std::vector<Dyadic> remainder(static_cast<std::size_t>(degree + 1));
    for (std::size_t i = 0; i < remainder.size(); ++i) {
        remainder[i] = dividend.coefficient(i);
    }
    const int shifts = degree - divisor.degree() + 1;
    std::vector<Dyadic> quotient(static_cast<std::size_t>(std::max(0, shifts)));
    for (int shift = shifts - 1; shift >= 0; --shift) {
        const auto offset = static_cast<std::size_t>(shift);
        const auto top = offset + static_cast<std::size_t>(divisor.degree());
        const auto factor = remainder[top];
        for (auto& coefficient : quotient) {
            coefficient *= divisor.leadingCoefficient();
        }
        quotient[offset] += factor;
        for (std::size_t i = 0; i < top; ++i) {
            remainder[i] *= divisor.leadingCoefficient();
        }
        for (std::size_t j = 0; j < static_cast<std::size_t>(divisor.degree()); ++j) {
            remainder[offset + j] -= factor * divisor.coefficient(j);
        }
        remainder[top] = Dyadic();
    }
    return {Polynomial(std::move(quotient)), Polynomial(std::move(remainder))};
}

Polynomial commonFactor(Polynomial a, Polynomial b) {
    while (!b.isZero()) {
        if (a.degree() < b.degree()) {
            std::swap(a, b);
        }
        if (b.isZero()) {
            break;
        }
        auto remainder = dividePolynomial(a, b, a.degree()).remainder;
        a = std::move(b);
        b = std::move(remainder);
    }
    return a.leadingCoefficient().sign() == robust::Sign::negative ? -a : a;
}

Interval rationalInterval(const Dyadic& numerator, const Dyadic& denominator) {
    const double centre = exact::quotientToDouble(numerator, denominator);
    if (!std::isfinite(centre)) {
        return exact::unknownInterval();
    }
    const auto residual = (numerator - (Dyadic(centre) * denominator)).abs();
    const double error = exact::quotientToDouble(residual, denominator.abs());
    return {centre, std::nextafter(error, std::numeric_limits<double>::infinity())};
}

detail::BernsteinPolynomial bernsteinPolynomial(const Polynomial& polynomial, const Dyadic& scale,
                                                std::size_t degree) {
    std::vector<Interval> coefficients(degree + 1, constant(0.0));
    for (std::size_t i = 0; i <= degree; ++i) {
        Interval factor = constant(1.0);
        for (std::size_t k = 0; k <= i; ++k) {
            coefficients[i] =
                coefficients[i] + (factor * rationalInterval(polynomial.coefficient(k), scale));
            if (k < i) {
                factor = exact::quotient(factor * constant(static_cast<double>(i - k)),
                                         constant(static_cast<double>(degree - k)));
            }
        }
    }
    return {0.0, 1.0, std::move(coefficients)};
}

struct RegularDirection {
    detail::BernsteinPolynomial x;
    detail::BernsteinPolynomial y;
    Polynomial factor;
    std::vector<double> cusps;
};

// A wide span can have zeros of both velocity coordinates at different
// parameters. Certify a cover before invoking the exact common factor: the
// degree-ten convex reference has this shape, and pseudo-remainders on its
// unrelated degree-nine polynomials would unnecessarily grow huge integers.
// This is only a filter. Exhausting its work budget goes to the exact path;
// it never discards a possible stationary point or declares a near zone.
bool certifiedRegularSpan(const detail::SplineMeaning& spline, std::size_t index) {
    const auto& span = spline.spans[index];
    std::vector<std::pair<double, double>> pending{{span.start, span.end}};
    constexpr std::size_t kFilterBoxes = 64;
    for (std::size_t work = 0; !pending.empty() && work < kFilterBoxes; ++work) {
        const auto [first, last] = pending.back();
        pending.pop_back();
        const auto velocity = detail::envelope(spline, first, last).derivative;
        if (exact::certainSign(velocity.x) || exact::certainSign(velocity.y)) {
            continue;
        }
        const double middle = first + (last - first) / 2.0;
        if (first >= middle || middle >= last) {
            return false;
        }
        pending.emplace_back(middle, last);
        pending.emplace_back(first, middle);
    }
    return pending.empty();
}

std::vector<std::optional<RegularDirection>> regularDirections(
    const detail::SplineMeaning& spline) {
    std::vector<std::optional<RegularDirection>> result(spline.spans.size());
    for (std::size_t i = 0; i < spline.spans.size(); ++i) {
        const auto& span = spline.spans[i];
        if (span.constant || certifiedRegularSpan(spline, i)) {
            continue;
        }
        const auto homogeneous = homogeneousPolynomial(spline, i);
        const auto vx = (homogeneous.x.derivative() * homogeneous.w) -
                        (homogeneous.x * homogeneous.w.derivative());
        const auto vy = (homogeneous.y.derivative() * homogeneous.w) -
                        (homogeneous.y * homogeneous.w.derivative());
        auto factor = commonFactor(vx, vy);
        if (factor.degree() <= 0) {
            continue;
        }
        const int degree = std::max(vx.degree(), vy.degree());
        const auto qx = dividePolynomial(vx, factor, degree).quotient;
        const auto qy = dividePolynomial(vy, factor, degree).quotient;
        Dyadic scale;
        for (const auto& q : {qx, qy}) {
            for (const auto& coefficient : q.coefficients()) {
                if (exact::compare(coefficient.abs(), scale) == robust::Sign::positive) {
                    scale = coefficient.abs();
                }
            }
        }
        const auto qDegree = static_cast<std::size_t>(std::max(qx.degree(), qy.degree()));
        RegularDirection direction{bernsteinPolynomial(qx, scale, qDegree),
                                   bernsteinPolynomial(qy, scale, qDegree),
                                   factor,
                                   {}};
        // Low-degree common factors use exact algebraic roots, including 1/3.
        // Higher degrees use PS3 on the exact common polynomial, never a
        // sampled minimum of speed. Only odd roots reverse the direction.
        if (factor.degree() <= exact::kMaxDegree) {
            for (const auto& root : exact::realRoots(factor)) {
                if ((root.multiplicity() % 2) != 0 &&
                    exact::compare(root, Dyadic(0.0)) == robust::Sign::positive &&
                    exact::compare(root, Dyadic(1.0)) == robust::Sign::negative) {
                    direction.cusps.push_back(exact::toDouble(root));
                }
            }
        } else {
            const auto polynomial = bernsteinPolynomial(factor, factor.leadingCoefficient().abs(),
                                                        static_cast<std::size_t>(factor.degree()));
            for (const auto& root : detail::roots(polynomial, 0x1p-46)) {
                if (root.lower <= 0.0 || root.upper >= 1.0) {
                    continue;
                }
                const auto narrow = detail::narrowed(polynomial, root, 0x1p-50);
                if (factor.signAt(Dyadic(narrow.lower)) != factor.signAt(Dyadic(narrow.upper))) {
                    direction.cusps.push_back(narrow.lower + ((narrow.upper - narrow.lower) / 2.0));
                }
            }
        }
        result[i] = std::move(direction);
    }
    return result;
}

// Removing the common factor before normalizing avoids division by zero at
// a cusp. Q and Q' remain bounded through its algebraic parameter. The sign
// of the factor supplies the one-sided direction; the cap is a separate part.
Values regularOffsetBox(const detail::SplineMeaning& spline, const RegularDirection& direction,
                        std::size_t index, double distance, double from, double to,
                        detail::SpanSide side) {
    const auto& span = spline.spans[index];
    const double width = span.end - span.start;
    const double a = std::clamp((from - span.start) / width, 0.0, 1.0);
    const double b = std::clamp((to - span.start) / width, 0.0, 1.0);
    const auto read = [a, b](const detail::BernsteinPolynomial& polynomial) {
        if (a == b) {
            return detail::valueAt(polynomial, a);
        }
        const auto value = detail::rangeOn(polynomial, a, b);
        return around(value.lower + ((value.upper - value.lower) / 2.0),
                      (value.upper - value.lower) / 2.0);
    };
    double probe = a + ((b - a) / 2.0);
    if (a == b) {
        // At a rounded algebraic root its sign is a rounding accident. Use
        // the adjacent side, beyond the root's one-ulp rounding interval.
        probe =
            std::clamp(probe + (side == detail::SpanSide::before ? -0x1p-46 : 0x1p-46), 0.0, 1.0);
    }
    const double sign =
        direction.factor.signAt(Dyadic(probe)) == robust::Sign::negative ? -1.0 : 1.0;
    const Interval x = read(direction.x) * constant(sign);
    const Interval y = read(direction.y) * constant(sign);
    const Interval dx =
        exact::quotient(read(detail::derivative(direction.x)) * constant(sign), constant(width));
    const Interval dy =
        exact::quotient(read(detail::derivative(direction.y)) * constant(sign), constant(width));
    const Interval speed = exact::squareRoot((x * x) + (y * y));
    const Interval dot = (x * dx) + (y * dy);
    const Interval nx = exact::quotient(-y, speed);
    const Interval ny = exact::quotient(x, speed);
    const Interval ndx =
        -exact::quotient(dy, speed) + exact::quotient(y * dot, speed * speed * speed);
    const Interval ndy =
        exact::quotient(dx, speed) - exact::quotient(x * dot, speed * speed * speed);
    const auto base = from == to
                          ? detail::SplineEnvelope{detail::derivativesAt(spline, from, 1, side)[0],
                                                   detail::derivativesAt(spline, from, 1, side)[1]}
                          : detail::envelope(spline, from, to);
    return {{base.point.x + (constant(distance) * nx), base.point.y + (constant(distance) * ny)},
            {base.derivative.x + (constant(distance) * ndx),
             base.derivative.y + (constant(distance) * ndy)}};
}

Values regularOffsetValues(const detail::SplineMeaning& spline, const RegularDirection& direction,
                           std::size_t index, double distance, double from, double to,
                           detail::SpanSide side) {
    std::vector<std::pair<double, double>> pending{{from, to}};
    Values result;
    bool initialized = false;
    while (!pending.empty()) {
        const auto [a, b] = pending.back();
        pending.pop_back();
        const auto value = regularOffsetBox(spline, direction, index, distance, a, b, side);
        const double middle = a + (b - a) / 2.0;
        if ((!exact::isKnown(value.point.x) || !exact::isKnown(value.point.y) ||
             !exact::isKnown(value.derivative.x) || !exact::isKnown(value.derivative.y)) &&
            a < middle && middle < b) {
            pending.emplace_back(middle, b);
            pending.emplace_back(a, middle);
            continue;
        }
        result = initialized ? Values{hull(result.point, value.point),
                                      hull(result.derivative, value.derivative)}
                             : value;
        initialized = true;
    }
    return result;
}

double normalizedTurn(double turn) {
    if (turn > 0.5 * kFullTurn) {
        turn -= kFullTurn;
    } else if (turn <= -0.5 * kFullTurn) {
        turn += kFullTurn;
    }
    return turn;
}

RawPart cornerArc(Point2 center, Point2 arriving, Point2 leaving, double distance, bool cusp) {
    const double arrivalLength = robust::hypot(arriving.x, arriving.y);
    const double leavingLength = robust::hypot(leaving.x, leaving.y);
    const Point2 firstNormal{-arriving.y / arrivalLength, arriving.x / arrivalLength};
    const Point2 lastNormal{-leaving.y / leavingLength, leaving.x / leavingLength};
    const Point2 firstOffset{distance * firstNormal.x, distance * firstNormal.y};
    const Point2 lastOffset{distance * lastNormal.x, distance * lastNormal.y};
    const double firstAngle = robust::atan2(firstOffset.y, firstOffset.x);
    double turn = normalizedTurn(robust::atan2(lastOffset.y, lastOffset.x) - firstAngle);
    if (cusp) {
        const Point2 through{arriving.x / arrivalLength, arriving.y / arrivalLength};
        const auto positiveMiddle = robust::sinCos(firstAngle + (0.25 * kFullTurn));
        const double positiveDot =
            (positiveMiddle.cosine * through.x) + (positiveMiddle.sine * through.y);
        turn = std::copysign(0.5 * kFullTurn, positiveDot >= 0.0 ? 1.0 : -1.0);
    }
    return {RawPart::Kind::arc, 0.0, 0.0, center, firstAngle, turn};
}

Values ellipseOffsetValues(const Ellipse& ellipse, double distance, const Interval& parameter) {
    const auto [c, s] = cosSin(parameter);
    const Interval ax = constant(ellipse.majorAxis.x);
    const Interval ay = constant(ellipse.majorAxis.y);
    const Interval bx = constant(-ellipse.ratio * ellipse.majorAxis.y);
    const Interval by = constant(ellipse.ratio * ellipse.majorAxis.x);
    const Interval x = constant(ellipse.center.x) + (ax * c) + (bx * s);
    const Interval y = constant(ellipse.center.y) + (ay * c) + (by * s);
    const Interval dx = (-ax * s) + (bx * c);
    const Interval dy = (-ay * s) + (by * c);
    if (distance == 0.0) {
        return {{x, y}, {dx, dy}};
    }
    const Interval speed = exact::squareRoot((dx * dx) + (dy * dy));
    const Interval nx = exact::quotient(-dy, speed);
    const Interval ny = exact::quotient(dx, speed);
    const Interval determinant =
        constant(ellipse.ratio * ((ellipse.majorAxis.x * ellipse.majorAxis.x) +
                                  (ellipse.majorAxis.y * ellipse.majorAxis.y)));
    const Interval curvature = exact::quotient(determinant, speed * speed * speed);
    const Interval stretch = constant(1.0) - (constant(distance) * curvature);
    return {{x + (constant(distance) * nx), y + (constant(distance) * ny)},
            {dx * stretch, dy * stretch}};
}

ApproximatedCurve ellipseCurve(const Ellipse& ellipse, double distance, bool whole) {
    ApproximatedCurve curve;
    curve.first = ellipse.startParameter;
    curve.last = whole ? ellipse.startParameter + kFullTurn : ellipse.endParameter;
    if (curve.last <= curve.first) {
        curve.last += kFullTurn;
    }
    curve.closed = whole;
    curve.jet = [ellipse, distance](double u, ParameterSide) {
        const auto value = ellipseOffsetValues(ellipse, distance, constant(u));
        return CurveJet{value.point, value.derivative};
    };
    const auto enclosure = [ellipse, distance](double from, double to) {
        std::vector<std::pair<double, double>> pending{{from, to}};
        Values result;
        bool initialized = false;
        while (!pending.empty()) {
            const auto [a, b] = pending.back();
            pending.pop_back();
            const double middle = a + ((b - a) / 2.0);
            const double radius = std::max(middle - a, b - middle) * (1.0 + 0x1p-40);
            const auto value = ellipseOffsetValues(ellipse, distance, around(middle, radius));
            if ((!exact::isKnown(value.point.x) || !exact::isKnown(value.point.y) ||
                 !exact::isKnown(value.derivative.x) || !exact::isKnown(value.derivative.y)) &&
                a < middle && middle < b) {
                pending.emplace_back(middle, b);
                pending.emplace_back(a, middle);
                continue;
            }
            result = initialized ? Values{hull(result.point, value.point),
                                          hull(result.derivative, value.derivative)}
                                 : value;
            initialized = true;
        }
        return result;
    };
    curve.envelope = [enclosure](double from, double to) {
        return enclosure(from, to).point;
    };
    curve.derivativeEnvelope = [enclosure](double from, double to) {
        return enclosure(from, to).derivative;
    };
    const auto start = ellipseOffsetValues(ellipse, distance, constant(curve.first)).point;
    const auto end = ellipseOffsetValues(ellipse, distance, constant(curve.last)).point;
    curve.start = {start.x.centre, start.y.centre};
    curve.end = whole ? curve.start : Point2{end.x.centre, end.y.centre};
    return curve;
}

ApproximatedCurve ellipseCurve(const Ellipse& ellipse, double distance, double first, double last) {
    Ellipse piece = ellipse;
    piece.startParameter = first;
    piece.endParameter = last;
    return ellipseCurve(piece, distance, false);
}

double ellipseArcSize(const Ellipse& ellipse, bool whole) {
    const double major = robust::hypot(ellipse.majorAxis.x, ellipse.majorAxis.y);
    if (whole) {
        return 2.0 * major;
    }
    const double first = ellipse.startParameter;
    double last = ellipse.endParameter;
    if (last <= first) {
        last += kFullTurn;
    }
    const double bx = -ellipse.ratio * ellipse.majorAxis.y;
    const double by = ellipse.ratio * ellipse.majorAxis.x;
    std::vector<double> parameters{first, last};
    for (const double base :
         {robust::atan2(bx, ellipse.majorAxis.x), robust::atan2(by, ellipse.majorAxis.y)}) {
        for (int halfTurn = -4; halfTurn <= 4; ++halfTurn) {
            const double parameter = base + (static_cast<double>(halfTurn) * 0.5 * kFullTurn);
            if (first < parameter && parameter < last) {
                parameters.push_back(parameter);
            }
        }
    }
    double minX = std::numeric_limits<double>::infinity();
    double minY = minX;
    double maxX = -minX;
    double maxY = -minX;
    for (const double parameter : parameters) {
        const auto value = robust::sinCos(parameter);
        const double x =
            ellipse.center.x + (ellipse.majorAxis.x * value.cosine) + (bx * value.sine);
        const double y =
            ellipse.center.y + (ellipse.majorAxis.y * value.cosine) + (by * value.sine);
        minX = std::min(minX, x);
        minY = std::min(minY, y);
        maxX = std::max(maxX, x);
        maxY = std::max(maxY, y);
    }
    return std::max(maxX - minX, maxY - minY);
}

Values splineOffsetValues(const detail::SplineMeaning& spline, double distance, double u,
                          detail::SpanSide side) {
    const auto derivatives = detail::derivativesAt(spline, u, 2, side);
    auto point = derivatives[0];
    auto first = derivatives[1];
    const auto& second = derivatives[2];
    // Endpoint distance circles graze a regular offset. Use the exact PS2
    // point and velocity for their jets: a high-degree floating de Boor
    // evaluation can otherwise leave an error floor wider than delta, and
    // subdivision cannot isolate the known tangent contact.
    if (const auto value = detail::approximationOf(detail::exactPointAt(spline, u))) {
        point = {value->x, value->y};
    }
    const auto index = detail::spanAt(spline, u, side);
    if (const auto derivative = detail::firstDerivative(spline, index, u);
        derivative && derivative->order == 1) {
        if (const auto value = detail::approximationOf(derivative->value)) {
            first = {value->x, value->y};
        }
    }
    IntervalPoint direction = first;
    Interval speed = exact::squareRoot((first.x * first.x) + (first.y * first.y));
    if (!exact::isKnown(speed) || speed.centre <= speed.radius) {
        const auto derivative = detail::firstDerivative(spline, index, u);
        if (derivative) {
            if (const auto approximation = detail::approximationOf(derivative->value)) {
                direction = {approximation->x, approximation->y};
            }
            if (side == detail::SpanSide::before && (derivative->order % 2) == 0) {
                direction.x = -direction.x;
                direction.y = -direction.y;
            }
            speed = exact::squareRoot((direction.x * direction.x) + (direction.y * direction.y));
        }
    }
    const Interval cross = (first.x * second.y) - (first.y * second.x);
    const Interval curvature = exact::quotient(cross, speed * speed * speed);
    const Interval stretch = constant(1.0) - (constant(distance) * curvature);
    return {{point.x + (constant(distance) * exact::quotient(-direction.y, speed)),
             point.y + (constant(distance) * exact::quotient(direction.x, speed))},
            {first.x * stretch, first.y * stretch}};
}

ApproximatedCurve splineCurve(const detail::SplineMeaning& spline, double distance) {
    const auto directions = regularDirections(spline);
    std::vector<RawPart> parts;
    std::vector<std::pair<double, RawPart>> additions;
    const auto addKnotArc = [&](std::size_t before, std::size_t after, double parameter) {
        const auto arriving = detail::firstDerivative(spline, before, spline.spans[before].end);
        const auto leaving = detail::firstDerivative(spline, after, spline.spans[after].start);
        if (!arriving || !leaving) {
            return;
        }
        // The arrival chord has sign (-1)^(order + 1). Compare exact
        // directions at every knot, including stationary low-multiplicity
        // knots, before rounding the vectors used to construct the arc.
        auto a = arriving->value.rational;
        if ((arriving->order % 2) == 0) {
            a.x = -a.x;
            a.y = -a.y;
        }
        const auto& b = leaving->value.rational;
        const auto cross = ((a.x * b.y) - (a.y * b.x)).sign();
        const auto dot = ((a.x * b.x) + (a.y * b.y)).sign();
        if (cross == robust::Sign::zero && dot == robust::Sign::positive) {
            return;
        }
        auto arrival = roundedVector(arriving->value);
        if ((arriving->order % 2) == 0) {
            arrival = {-arrival.x, -arrival.y};
        }
        additions.emplace_back(
            parameter, cornerArc(detail::roundedPointAt(spline, parameter), arrival,
                                 roundedVector(leaving->value), distance,
                                 cross == robust::Sign::zero && dot == robust::Sign::negative));
    };
    std::optional<std::size_t> previous;
    for (std::size_t index = 0; index < spline.spans.size(); ++index) {
        if (spline.spans[index].constant) {
            continue;
        }
        if (previous) {
            addKnotArc(*previous, index, spline.spans[*previous].end);
        }
        previous = index;
    }
    if (spline.closed && previous) {
        const auto first =
            std::ranges::find_if(spline.spans, [](const auto& span) { return !span.constant; });
        addKnotArc(*previous, static_cast<std::size_t>(first - spline.spans.begin()), spline.last);
    }
    for (std::size_t index = 0; index < directions.size(); ++index) {
        if (!directions[index]) {
            continue;
        }
        const auto& direction = *directions[index];
        const auto& span = spline.spans[index];
        for (const double root : direction.cusps) {
            const double cusp = span.start + (root * (span.end - span.start));
            const double probe = std::min(root, 1.0 - root) * 0x1p-20;
            const auto x = detail::valueAt(direction.x, root);
            const auto y = detail::valueAt(direction.y, root);
            const double sign =
                direction.factor.signAt(Dyadic(root - probe)) == robust::Sign::negative ? -1.0
                                                                                        : 1.0;
            const Point2 arriving{sign * x.centre, sign * y.centre};
            const Point2 leaving{-arriving.x, -arriving.y};
            additions.emplace_back(cusp, cornerArc(detail::roundedPointAt(spline, cusp), arriving,
                                                   leaving, distance, true));
        }
    }
    std::ranges::sort(additions, {}, &std::pair<double, RawPart>::first);
    const auto appendSource = [&](double from, double to) {
        double start = from;
        for (std::size_t index = 0; index < directions.size(); ++index) {
            const auto& span = spline.spans[index];
            if (span.end <= from || to <= span.start || !directions[index] ||
                directions[index]->x.degree() != 0 || directions[index]->y.degree() != 0) {
                continue;
            }
            const double first = std::max(from, span.start);
            const double last = std::min(to, span.end);
            if (start < first) {
                parts.push_back({RawPart::Kind::spline, start, first});
            }
            // Constant reduced direction proves this source stretch is a
            // monotone straight segment (cusps already split it). Traverse
            // its exact offset uniformly: a stationary source parameter at
            // the joint must not make PS4 subdivide a zero-speed diagonal.
            RawPart line;
            line.kind = RawPart::Kind::line;
            line.lineStart = regularOffsetValues(spline, *directions[index], index, distance, first,
                                                 first, detail::SpanSide::after)
                                 .point;
            line.lineEnd = regularOffsetValues(spline, *directions[index], index, distance, last,
                                               last, detail::SpanSide::before)
                               .point;
            parts.push_back(line);
            start = last;
        }
        if (start < to) {
            parts.push_back({RawPart::Kind::spline, start, to});
        }
    };
    double source = spline.first;
    for (const auto& [parameter, arc] : additions) {
        if (parameter > source) {
            appendSource(source, parameter);
        }
        parts.push_back(arc);
        source = parameter;
    }
    if (source < spline.last) {
        appendSource(source, spline.last);
    }

    // PS4 balances parameter widths. Giving a microscopic arc a full unit
    // interval makes a near-smooth DXF seam take exponentially many cells.
    // Scale its parameter with its turn, retaining every arc and keeping
    // enough representable parameters even after thousands of parts.
    constexpr double kMinimumArcParameterUlps = 16.0;
    std::vector<double> divisions{0.0};
    for (const auto& part : parts) {
        const double floor = kMinimumArcParameterUlps * std::numeric_limits<double>::epsilon() *
                             std::max(1.0, divisions.back());
        const double width = part.kind == RawPart::Kind::arc
                                 ? std::clamp(std::fabs(part.angleSpan), floor, 1.0)
                                 : 1.0;
        divisions.push_back(divisions.back() + width);
    }
    const auto partIndex = [divisions, count = parts.size()](double u) {
        const auto upper = std::ranges::upper_bound(divisions, u);
        return std::min(static_cast<std::size_t>(upper - divisions.begin() - 1), count - 1);
    };
    ApproximatedCurve curve;
    curve.first = 0.0;
    curve.last = divisions.back();
    curve.closed = spline.closed;
    curve.breaks.assign(divisions.begin() + 1, divisions.end() - 1);
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const auto& part = parts[index];
        if (part.kind != RawPart::Kind::spline) {
            continue;
        }
        for (const auto& span : spline.spans) {
            if (part.from < span.end && span.end < part.to) {
                curve.breaks.push_back(divisions[index] +
                                       (divisions[index + 1] - divisions[index]) *
                                           ((span.end - part.from) / (part.to - part.from)));
            }
        }
    }
    std::ranges::sort(curve.breaks);
    curve.jet = [&spline, distance, parts, directions, divisions, partIndex](double u,
                                                                             ParameterSide side) {
        std::size_t index = partIndex(u);
        if (side == ParameterSide::before && u == divisions[index] && index != 0) {
            --index;
        }
        const auto& part = parts[index];
        const double width = divisions[index + 1] - divisions[index];
        const double local = std::clamp((u - divisions[index]) / width, 0.0, 1.0);
        if (part.kind == RawPart::Kind::line) {
            const auto dx = part.lineEnd.x - part.lineStart.x;
            const auto dy = part.lineEnd.y - part.lineStart.y;
            return CurveJet{
                {part.lineStart.x + (constant(local) * dx),
                 part.lineStart.y + (constant(local) * dy)},
                {exact::quotient(dx, constant(width)), exact::quotient(dy, constant(width))}};
        }
        if (part.kind == RawPart::Kind::arc) {
            const double angle = part.firstAngle + (local * part.angleSpan);
            const auto value = robust::sinCos(angle);
            const double radius = std::fabs(distance);
            return CurveJet{{constant(part.center.x + (radius * value.cosine)),
                             constant(part.center.y + (radius * value.sine))},
                            {constant(-radius * part.angleSpan * value.sine / width),
                             constant(radius * part.angleSpan * value.cosine / width)}};
        }
        const double parameter = part.from + (local * (part.to - part.from));
        const auto spanSide =
            side == ParameterSide::before ? detail::SpanSide::before : detail::SpanSide::after;
        const auto span = detail::spanAt(spline, parameter, spanSide);
        auto value = directions[span]
                         ? regularOffsetValues(spline, *directions[span], span, distance, parameter,
                                               parameter, spanSide)
                         : splineOffsetValues(spline, distance, parameter, spanSide);
        value.derivative.x = value.derivative.x * constant((part.to - part.from) / width);
        value.derivative.y = value.derivative.y * constant((part.to - part.from) / width);
        return CurveJet{value.point, value.derivative};
    };
    const auto enclosure = [&spline, distance, parts, directions, divisions, partIndex](double from,
                                                                                        double to) {
        const auto index = partIndex(from);
        const auto& part = parts[index];
        const double width = divisions[index + 1] - divisions[index];
        const double localFrom = std::clamp((from - divisions[index]) / width, 0.0, 1.0);
        const double localTo = std::clamp((to - divisions[index]) / width, 0.0, 1.0);
        if (part.kind == RawPart::Kind::line) {
            const auto dx = part.lineEnd.x - part.lineStart.x;
            const auto dy = part.lineEnd.y - part.lineStart.y;
            const auto parameter = detail::intervalHull(constant(localFrom), constant(localTo));
            return Values{
                {part.lineStart.x + (parameter * dx), part.lineStart.y + (parameter * dy)},
                {exact::quotient(dx, constant(width)), exact::quotient(dy, constant(width))}};
        }
        if (part.kind == RawPart::Kind::arc) {
            const double middle = (localFrom + localTo) / 2.0;
            const double half = (localTo - localFrom) / 2.0;
            const auto [c, s] = cosSin(around(part.firstAngle + (middle * part.angleSpan),
                                              std::fabs(half * part.angleSpan)));
            const auto radius = constant(std::fabs(distance));
            const auto speed = radius * constant(part.angleSpan / width);
            return Values{
                {constant(part.center.x) + (radius * c), constant(part.center.y) + (radius * s)},
                {-speed * s, speed * c}};
        }
        const double sourceFrom = part.from + (localFrom * (part.to - part.from));
        const double sourceTo = part.from + (localTo * (part.to - part.from));
        const auto span = detail::spanAt(spline, sourceFrom, detail::SpanSide::after);
        auto value = directions[span]
                         ? regularOffsetValues(spline, *directions[span], span, distance,
                                               sourceFrom, sourceTo, detail::SpanSide::after)
                         : splineOffsetEnvelope(spline, distance, sourceFrom, sourceTo);
        value.derivative.x = value.derivative.x * constant((part.to - part.from) / width);
        value.derivative.y = value.derivative.y * constant((part.to - part.from) / width);
        return value;
    };
    curve.envelope = [enclosure](double from, double to) {
        return enclosure(from, to).point;
    };
    curve.derivativeEnvelope = [enclosure](double from, double to) {
        return enclosure(from, to).derivative;
    };
    const auto start = splineOffsetValues(spline, distance, spline.first, detail::SpanSide::after);
    const auto end = splineOffsetValues(spline, distance, spline.last, detail::SpanSide::before);
    curve.start = {start.point.x.centre, start.point.y.centre};
    curve.end = spline.closed ? curve.start : Point2{end.point.x.centre, end.point.y.centre};
    return curve;
}

ApproximatedCurve curvePiece(const ApproximatedCurve& raw, double first, double last) {
    ApproximatedCurve piece = raw;
    piece.first = first;
    piece.last = last;
    piece.closed = false;
    std::erase_if(piece.breaks, [first, last](double u) { return u <= first || u >= last; });
    const auto start = raw.jet(first, ParameterSide::after).point;
    const auto end = raw.jet(last, ParameterSide::before).point;
    piece.start = {start.x.centre, start.y.centre};
    piece.end = {end.x.centre, end.y.centre};
    return piece;
}

ApproximatedCurve translatedCurve(const ApproximatedCurve& local, Point2 origin) {
    ApproximatedCurve curve = local;
    const auto translate = [origin](IntervalPoint point) {
        return IntervalPoint{point.x + constant(origin.x), point.y + constant(origin.y)};
    };
    curve.jet = [local, translate](double u, ParameterSide side) {
        auto value = local.jet(u, side);
        value.point = translate(value.point);
        return value;
    };
    curve.envelope = [local, translate](double a, double b) {
        return translate(local.envelope(a, b));
    };
    curve.start = {origin.x + local.start.x, origin.y + local.start.y};
    curve.end = {origin.x + local.end.x, origin.y + local.end.y};
    return curve;
}

detail::OffsetPairCurve pairCurve(const ApproximatedCurve& raw) {
    detail::OffsetPairCurve curve;
    curve.first = raw.first;
    curve.last = raw.last;
    curve.breaks = raw.breaks;
    curve.evaluate = [raw](double u) {
        const auto value = raw.jet(u, u == raw.last ? ParameterSide::before : ParameterSide::after);
        return detail::OffsetPairEnclosure{value.point.x, value.point.y, value.derivative.x,
                                           value.derivative.y};
    };
    curve.enclose = [raw](double lower, double upper) {
        // Unlike PS14, PS4 also asks for the hull across breaks when proving
        // injectivity at the diagonal. Include both one-sided derivatives.
        Values result;
        double from = lower;
        bool initialized = false;
        const auto append = [&](double to) {
            const Values value{raw.envelope(from, to), raw.derivativeEnvelope(from, to)};
            if (!initialized) {
                result = value;
                initialized = true;
            } else {
                result = {hull(result.point, value.point),
                          hull(result.derivative, value.derivative)};
            }
            from = to;
        };
        for (const double split : raw.breaks) {
            if (from < split && split < upper) {
                append(split);
            }
        }
        append(upper);
        return detail::OffsetPairEnclosure{result.point.x, result.point.y, result.derivative.x,
                                           result.derivative.y};
    };
    return curve;
}

using ParameterRange = std::pair<double, double>;

// A source point is a witness for removing an entire raw box when that box
// lies inside its open distance disk. This optimization never chooses a cut:
// the boundaries are found by PS4 below, including endpoint distance circles.
template <class Source>
std::vector<ParameterRange> crossingRanges(const Source& source, const detail::OffsetPairCurve& raw,
                                           double distance, double delta) {
    std::vector<ParameterRange> pending{{raw.first, raw.last}};
    std::vector<ParameterRange> ranges;
    while (!pending.empty()) {
        const auto [first, last] = pending.back();
        pending.pop_back();
        const auto box = raw.enclose(first, last);
        const double middle = first + ((last - first) / 2.0);
        const auto point = raw.evaluate(middle);
        const auto foot = nearest(source, {point.x.centre, point.y.centre});
        if (foot.hasValue()) {
            const auto dx = box.x - constant(foot.value().point.x);
            const auto dy = box.y - constant(foot.value().point.y);
            const auto x = constant(std::fabs(dx.centre)) + constant(dx.radius);
            const auto y = constant(std::fabs(dy.centre)) + constant(dy.radius);
            // The returned foot is rounded within 2^-48 M in each coordinate.
            // delta/8 covers its Euclidean rounding error (M <= N).
            const auto limit = constant(std::fabs(distance)) - constant(delta / 8.0);
            if (exact::certainSign(limit) == robust::Sign::positive &&
                exact::certainSign((limit * limit) - (x * x) - (y * y)) == robust::Sign::positive) {
                continue;
            }
        }
        const bool injective =
            exact::certainSign(box.dx).has_value() || exact::certainSign(box.dy).has_value();
        if (!injective && first < middle && middle < last) {
            pending.emplace_back(middle, last);
            pending.emplace_back(first, middle);
            continue;
        }
        if (!ranges.empty() && ranges.back().second == first) {
            ranges.back().second = last;
        } else {
            ranges.emplace_back(first, last);
        }
    }
    return ranges;
}

// A distance circle needs only one parameter. Solving its tangency with
// PS4 as two curves makes the already-known contact at the source's own end
// unnecessarily expensive on high degrees. Isolate the zeros of
// g(u)=|r(u)-end|^2-d^2 with point and derivative intervals instead. A group
// is only a candidate cut; rule 2 still decides all returned intervals.
std::vector<double> endpointCuts(const detail::OffsetPairCurve& raw, Point2 end, double distance,
                                 double delta) {
    const auto valueAt = [&](double u) {
        const auto point = raw.evaluate(u);
        const auto x = point.x - constant(end.x);
        const auto y = point.y - constant(end.y);
        return x * x + y * y - constant(distance) * constant(distance);
    };
    std::vector<double> divisions{raw.first};
    divisions.insert(divisions.end(), raw.breaks.begin(), raw.breaks.end());
    divisions.push_back(raw.last);
    std::vector<ParameterRange> pending;
    for (std::size_t i = 1; i < divisions.size(); ++i) {
        pending.emplace_back(divisions[i - 1], divisions[i]);
    }
    std::vector<double> cuts;
    const double band = std::fabs(distance) * delta;
    while (!pending.empty()) {
        const auto [first, last] = pending.back();
        pending.pop_back();
        const double middle = first + (last - first) / 2.0;
        const auto box = raw.enclose(first, last);
        const auto x = box.x - constant(end.x);
        const auto y = box.y - constant(end.y);
        const auto direct = x * x + y * y - constant(distance) * constant(distance);
        if (exact::certainSign(direct)) {
            continue;
        }
        const auto slope = constant(2.0) * (x * box.dx + y * box.dy);
        const auto atMiddle = valueAt(middle);
        const auto mean = atMiddle + slope * around(0.0, std::max(middle - first, last - middle));
        if (exact::certainSign(mean)) {
            continue;
        }
        const auto sign = exact::certainSign(slope);
        if (sign) {
            const auto firstSign = exact::certainSign(valueAt(first));
            const auto lastSign = exact::certainSign(valueAt(last));
            if (firstSign && firstSign == lastSign) {
                continue;
            }
        }
        const double diameter = robust::hypot(std::fabs(box.dx.centre) + box.dx.radius,
                                              std::fabs(box.dy.centre) + box.dy.radius) *
                                (last - first);
        // Both interval tests are certificates, not sampling estimates. The
        // narrow g band corresponds to less than delta in distance. Keeping
        // a regular offset is still mandatory and is decided below.
        if ((exact::isKnown(mean) && std::fabs(mean.centre) + mean.radius < band) ||
            diameter <= delta / 8.0 || first >= middle || middle >= last) {
            cuts.push_back(first);
            cuts.push_back(middle);
            cuts.push_back(last);
            continue;
        }
        if (!exact::isKnown(direct) || !exact::isKnown(slope)) {
            cuts.push_back(first);
            cuts.push_back(last);
            continue;
        }
        pending.emplace_back(middle, last);
        pending.emplace_back(first, middle);
    }
    return cuts;
}

// PS4 gives every possible change of the closest source point: another
// normal offset, a corner arc, or the distance circle of an open end. Split
// there and apply rule 2 on each interval. Artificial range boundaries only
// reduce PS4's work and are merged away; they never become piece ends.
template <class Source>
std::vector<ParameterRange> keptRanges(const Source& source, double magnitude, double distance,
                                       const ApproximatedCurve& raw,
                                       const std::vector<Point2>& ends) {
    auto curve = pairCurve(raw);
    const double delta = kRelativeSplineBand * std::max(magnitude, std::fabs(distance));
    curve.ranges = crossingRanges(source, curve, distance, delta);
    if (curve.ranges.empty()) {
        return {};
    }
    std::vector<double> cuts{raw.first, raw.last};
    cuts.insert(cuts.end(), raw.breaks.begin(), raw.breaks.end());
    const auto add = [&cuts](double lower, double upper) {
        cuts.push_back(lower + ((upper - lower) / 2.0));
    };
    for (const auto& outcome : detail::solveOffsetPair(curve, delta)) {
        if (outcome.kind == detail::OffsetPairKind::unresolved &&
            outcome.reason == detail::OffsetPairReason::infiniteEnvelope) {
            // Overflow is outside real use. Keep the candidate cell's ends;
            // it is not a near zone and does not authorize deleting a tail.
            cuts.push_back(outcome.box.firstLower);
            cuts.push_back(outcome.box.secondUpper);
            continue;
        }
        add(outcome.box.firstLower, outcome.box.firstUpper);
        add(outcome.box.secondLower, outcome.box.secondUpper);
        if (outcome.kind == detail::OffsetPairKind::nearStretch) {
            add(outcome.last.firstLower, outcome.last.firstUpper);
            add(outcome.last.secondLower, outcome.last.secondUpper);
        }
    }
    // Endpoint disks are needed even when the raw curve is injective: the
    // L-shaped regression ends on the disk of the short last side's end.
    for (const auto end : ends) {
        const auto found = endpointCuts(curve, end, distance, delta);
        cuts.insert(cuts.end(), found.begin(), found.end());
    }
    // The omitted boxes are strictly inside distance disks. Their boundaries
    // help classification but cannot themselves be final cuts.
    for (const auto& range : curve.ranges) {
        cuts.push_back(range.first);
        cuts.push_back(range.second);
    }
    std::ranges::sort(cuts);
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    const auto removed = [&](double u, ParameterSide side) {
        const auto p = raw.jet(u, side).point;
        const auto foot = nearest(source, {p.x.centre, p.y.centre});
        return foot.hasValue() && foot.value().distance < std::fabs(distance) - delta / 2.0;
    };
    std::vector<ParameterRange> kept;
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        if (cuts[i - 1] >= cuts[i]) {
            continue;
        }
        std::vector<ParameterRange> pending{{cuts[i - 1], cuts[i]}};
        while (!pending.empty()) {
            const auto [first, last] = pending.back();
            pending.pop_back();
            const double middle = first + (last - first) / 2.0;
            const bool before = removed(first, ParameterSide::after);
            const bool inside = removed(middle, ParameterSide::after);
            const bool after = removed(last, ParameterSide::before);
            // PS4 isolates normal contacts; this bracket additionally handles
            // changes at an end or a corner. Refine the change itself, never
            // use the boundary of a box discarded as a near stretch.
            if ((before != inside || inside != after) && first < middle && middle < last) {
                const auto a = raw.jet(first, ParameterSide::after).point;
                const auto b = raw.jet(last, ParameterSide::before).point;
                if (robust::hypot(a.x.centre - b.x.centre, a.y.centre - b.y.centre) > delta / 8.0) {
                    pending.emplace_back(middle, last);
                    pending.emplace_back(first, middle);
                    continue;
                }
            }
            if (inside) {
                continue;
            }
            if (!kept.empty() && kept.back().second == first) {
                kept.back().second = last;
            } else {
                kept.emplace_back(first, last);
            }
        }
    }
    return kept;
}

Result<SplineOffset> approximate(const ApproximatedCurve& curve, double tolerance) {
    const auto result = detail::approximateWithCubics(curve, tolerance, kMaxOffsetControlPoints);
    if (result.outcome != detail::CubicApproximationOutcome::done) {
        return SplineOffset{OffsetOutcome::failed, {}};
    }
    return SplineOffset{OffsetOutcome::done, {result.spline}};
}

bool exactPieceOutOfDomain(const ApproximatedCurve& curve, double tolerance) {
    std::vector<double> parameters{curve.first};
    parameters.insert(parameters.end(), curve.breaks.begin(), curve.breaks.end());
    parameters.push_back(curve.last);
    std::vector<ParameterRange> pending;
    for (std::size_t i = 1; i < parameters.size(); ++i) {
        pending.emplace_back(parameters[i - 1], parameters[i]);
    }
    const double limit = robust::kMaxCoordinate + tolerance;
    while (!pending.empty()) {
        const auto [first, last] = pending.back();
        pending.pop_back();
        const auto box = curve.envelope(first, last);
        if (exact::isKnown(box.x) && exact::isKnown(box.y) &&
            std::fabs(box.x.centre) + box.x.radius <= limit &&
            std::fabs(box.y.centre) + box.y.radius <= limit) {
            continue;
        }
        const double middle = first + ((last - first) / 2.0);
        for (const auto parameter : {first, middle, last}) {
            const auto side = parameter == last ? ParameterSide::before : ParameterSide::after;
            const auto point = curve.jet(parameter, side).point;
            if (std::fabs(point.x.centre) - point.x.radius > limit ||
                std::fabs(point.y.centre) - point.y.radius > limit) {
                return true;
            }
        }
        if (first < middle && middle < last) {
            pending.emplace_back(middle, last);
            pending.emplace_back(first, middle);
        }
    }
    return false;
}

// Unwrap a retained interval through the seam before giving it to PS14.
ApproximatedCurve cyclicPiece(const ApproximatedCurve& raw, double first, double last) {
    if (last <= raw.last) {
        return curvePiece(raw, first, last);
    }
    const double period = raw.last - raw.first;
    ApproximatedCurve piece = raw;
    piece.first = first;
    piece.last = last;
    piece.closed = false;
    piece.breaks.clear();
    for (const double split : raw.breaks) {
        if (split > first) {
            piece.breaks.push_back(split);
        }
    }
    piece.breaks.push_back(raw.last);
    for (const double split : raw.breaks) {
        if (split + period < last) {
            piece.breaks.push_back(split + period);
        }
    }
    piece.jet = [raw, period](double u, ParameterSide side) {
        if (u > raw.last || (u == raw.last && side == ParameterSide::after)) {
            u -= period;
        }
        return raw.jet(u, side);
    };
    piece.envelope = [raw, period](double a, double b) {
        if (a >= raw.last) {
            a -= period;
            b -= period;
        }
        return raw.envelope(a, b);
    };
    piece.derivativeEnvelope = [raw, period](double a, double b) {
        if (a >= raw.last) {
            a -= period;
            b -= period;
        }
        return raw.derivativeEnvelope(a, b);
    };
    const auto start = piece.jet(first, ParameterSide::after).point;
    const auto end = piece.jet(last, ParameterSide::before).point;
    piece.start = {start.x.centre, start.y.centre};
    piece.end = {end.x.centre, end.y.centre};
    return piece;
}

Result<SplineOffset> approximateRanges(const ApproximatedCurve& raw,
                                       std::vector<ParameterRange> ranges, double tolerance) {
    if (ranges.empty()) {
        return SplineOffset{OffsetOutcome::vanished, {}};
    }
    if (ranges.size() == 1 && ranges.front().first == raw.first &&
        ranges.front().second == raw.last) {
        if (exactPieceOutOfDomain(raw, tolerance)) {
            return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
        }
        return approximate(raw, tolerance);
    }
    if (raw.closed && ranges.size() > 1 && ranges.front().first == raw.first &&
        ranges.back().second == raw.last) {
        const ParameterRange seam{ranges.back().first,
                                  ranges.front().second + raw.last - raw.first};
        ranges.erase(ranges.begin());
        ranges.pop_back();
        ranges.push_back(seam);
    }
    std::vector<ApproximatedCurve> pieces;
    for (const auto& [first, last] : ranges) {
        auto piece = cyclicPiece(raw, first, last);
        if (exactPieceOutOfDomain(piece, tolerance)) {
            return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
        }
        pieces.push_back(std::move(piece));
    }
    SplineOffset result{OffsetOutcome::done, {}};
    for (const auto& piece : pieces) {
        auto approximation = approximate(piece, tolerance * 15.0 / 16.0);
        if (!approximation.hasValue() || approximation.value().outcome != OffsetOutcome::done) {
            return SplineOffset{OffsetOutcome::failed, {}};
        }
        result.pieces.push_back(approximation.value().pieces.front());
    }
    return result;
}

// A small circle translated near kMaxCoordinate can have T below one ulp
// of its centre. Rounding ordinary Hermite controls then destroys T. Fit on
// that coordinate's actual grid instead, certify the radial polynomial, and
// pass the local polynomial pieces through PS14 before translating them.
// This path is only needed when the entire circle fits inside the endpoint
// rounding error, so its cardinal starting point satisfies the end contract.
double cubicValue(const std::array<double, 4>& controls, double t) {
    const double v = 1.0 - t;
    return v * v * v * controls[0] + 3.0 * v * v * t * controls[1] + 3.0 * v * t * t * controls[2] +
           t * t * t * controls[3];
}

std::optional<std::array<Point2, 4>> gridCircleSpan(double radius, double centre, double first,
                                                    double last, double tolerance) {
    const double firstY = std::sqrt(std::max(0.0, radius * radius - first * first));
    const double lastY = std::sqrt(std::max(0.0, radius * radius - last * last));
    const double grid = std::nextafter(centre, std::numeric_limits<double>::infinity()) - centre;
    const auto rounded = [centre](double x) {
        return (centre + x) - centre;
    };
    double best = std::numeric_limits<double>::infinity();
    std::array<Point2, 4> controls{};
    for (int a = -2; a <= 2; ++a) {
        for (int b = -2; b <= 2; ++b) {
            const std::array<double, 4> x{first, rounded((2.0 * first + last) / 3.0) + a * grid,
                                          rounded((first + 2.0 * last) / 3.0) + b * grid, last};
            if (first < x[1] || x[1] < x[2] || x[2] < last) {
                continue;
            }
            // Interpolate the ordinate at 1/3 and 2/3, then minimize the
            // radial residual. Sampling only guides the fit; the Bernstein
            // certificate below decides whether it can be returned.
            const auto target = [radius, &x](double t) {
                const double value = cubicValue(x, t);
                return std::sqrt(std::max(0.0, radius * radius - value * value));
            };
            const double aY = target(1.0 / 3.0) - (8.0 * firstY + lastY) / 27.0;
            const double bY = target(2.0 / 3.0) - (firstY + 8.0 * lastY) / 27.0;
            std::array<double, 4> y{firstY, 3.0 * aY - 1.5 * bY, 3.0 * bY - 1.5 * aY, lastY};
            const auto error = [&x, radius](const std::array<double, 4>& ordinate) {
                double result = 0.0;
                for (int j = 1; j < 64; ++j) {
                    const double t = static_cast<double>(j) / 64.0;
                    const double px = cubicValue(x, t);
                    const double py = cubicValue(ordinate, t);
                    result = std::max(result, std::fabs(px * px + py * py - radius * radius));
                }
                return result;
            };
            double value = error(y);
            double step = radius / 8.0;
            for (int iteration = 0; iteration < 160 && step > radius * 0x1p-44; ++iteration) {
                auto next = y;
                double improved = value;
                for (int dy1 = -1; dy1 <= 1; ++dy1) {
                    for (int dy2 = -1; dy2 <= 1; ++dy2) {
                        auto trial = y;
                        trial[1] += static_cast<double>(dy1) * step;
                        trial[2] += static_cast<double>(dy2) * step;
                        const double score = error(trial);
                        if (score < improved) {
                            improved = score;
                            next = trial;
                        }
                    }
                }
                if (improved < value) {
                    y = next;
                    value = improved;
                } else {
                    step /= 2.0;
                }
            }
            if (value < best) {
                best = value;
                for (std::size_t j = 0; j < 4; ++j) {
                    controls.at(j) = {x.at(j), y.at(j)};
                }
            }
        }
    }
    if (best > radius * tolerance) {
        return std::nullopt;
    }
    return controls;
}

bool certifyCircle(const Spline& local, double radius, double tolerance) {
    const auto meaning = detail::checkedSpline(local, 0);
    if (!meaning.hasValue()) {
        return false;
    }
    const double bound = 2.0 * radius * tolerance - tolerance * tolerance;
    for (const auto& span : meaning.value().spans) {
        std::vector<Interval> x;
        std::vector<Interval> y;
        for (const auto& point : span.points) {
            x.push_back(point.x);
            y.push_back(point.y);
        }
        const detail::BernsteinPolynomial px(0.0, 1.0, std::move(x));
        const detail::BernsteinPolynomial py(0.0, 1.0, std::move(y));
        const detail::BernsteinPolynomial r2(0.0, 1.0, {constant(radius) * constant(radius)});
        const auto residual = px * px + py * py - r2;
        const auto angular = px * detail::derivative(py) - py * detail::derivative(px);
        std::vector<ParameterRange> pending{{0.0, 1.0}};
        while (!pending.empty()) {
            const auto [a, b] = pending.back();
            pending.pop_back();
            const auto range = detail::rangeOn(residual, a, b);
            const auto turn = detail::rangeOn(angular, a, b);
            // Each quadrant is monotone in angle; together their radial
            // projections cover the circle in both directions.
            if (range.lower > -bound && range.upper < bound && turn.lower >= 0.0) {
                continue;
            }
            const double m = a + (b - a) / 2.0;
            if (a >= m || m >= b || b - a < 0x1p-24) {
                return false;
            }
            pending.emplace_back(m, b);
            pending.emplace_back(a, m);
        }
    }
    return true;
}

std::optional<SplineOffset> gridCircle(const Ellipse& ellipse, double distance, double tolerance) {
    if (ellipse.ratio != 1.0) {
        return std::nullopt;
    }
    const double radius = robust::hypot(ellipse.majorAxis.x, ellipse.majorAxis.y) - distance;
    const bool swapped = std::fabs(ellipse.center.y) > std::fabs(ellipse.center.x);
    const double centre = swapped ? ellipse.center.y : ellipse.center.x;
    const double other = swapped ? ellipse.center.x : ellipse.center.y;
    if (!(radius > 0.0) || 2.0 * radius > kRelativeNearestError * std::fabs(centre) ||
        std::fabs(std::nextafter(other, std::numeric_limits<double>::infinity()) - other) >
            tolerance / 64.0) {
        return std::nullopt;
    }
    const double middle = (centre + 0.625 * radius) - centre;
    if (middle <= 0.0 || middle >= radius) {
        return std::nullopt;
    }
    const auto firstSpan = gridCircleSpan(radius, centre, radius, middle, tolerance * 2.0);
    const auto lastSpan = gridCircleSpan(radius, centre, middle, 0.0, tolerance * 2.0);
    if (!firstSpan || !lastSpan) {
        return std::nullopt;
    }
    std::vector<Point2> quarter(firstSpan->begin(), firstSpan->end());
    quarter.insert(quarter.end(), lastSpan->begin() + 1, lastSpan->end());
    Spline fit;
    fit.degree = 3;
    for (int quadrant = 0; quadrant < 4; ++quadrant) {
        for (std::size_t j = 0; j < quarter.size(); ++j) {
            if (quadrant != 0 && j == 0) {
                continue;
            }
            const auto q = quarter[(quadrant % 2) != 0 ? quarter.size() - 1 - j : j];
            fit.controlPoints.push_back(
                {quadrant == 1 || quadrant == 2 ? -q.x : q.x, quadrant >= 2 ? -q.y : q.y});
        }
    }
    fit.knots.insert(fit.knots.end(), 4, 0.0);
    for (int j = 1; j < 8; ++j) {
        fit.knots.insert(fit.knots.end(), 3, static_cast<double>(j));
    }
    fit.knots.insert(fit.knots.end(), 4, 8.0);
    const auto meaning = detail::checkedSpline(fit, 0);
    if (!meaning.hasValue()) {
        return std::nullopt;
    }
    ApproximatedCurve curve;
    curve.first = 0.0;
    curve.last = 8.0;
    curve.closed = true;
    curve.start = fit.controlPoints.front();
    for (int j = 1; j < 8; ++j) {
        curve.breaks.push_back(static_cast<double>(j));
    }
    curve.jet = [&meaning](double u, ParameterSide side) {
        const auto values = detail::derivativesAt(
            meaning.value(), u, 1,
            side == ParameterSide::before ? detail::SpanSide::before : detail::SpanSide::after);
        return CurveJet{values[0], values[1]};
    };
    curve.envelope = [&meaning](double a, double b) {
        return detail::envelope(meaning.value(), a, b).point;
    };
    curve.derivativeEnvelope = [&meaning](double a, double b) {
        return detail::envelope(meaning.value(), a, b).derivative;
    };
    auto approximation =
        detail::approximateWithCubics(curve, tolerance / 16.0, kMaxOffsetControlPoints);
    if (approximation.outcome != detail::CubicApproximationOutcome::done) {
        return std::nullopt;
    }
    auto result = std::move(approximation.spline);
    Spline check = result;
    for (std::size_t j = 0; j < result.controlPoints.size(); ++j) {
        const auto q = result.controlPoints[j];
        const Point2 physical{centre + q.x, other + q.y};
        if (std::fabs(physical.x) > robust::kMaxCoordinate ||
            std::fabs(physical.y) > robust::kMaxCoordinate) {
            return std::nullopt;
        }
        result.controlPoints[j] = swapped ? Point2{physical.y, physical.x} : physical;
        check.controlPoints[j] = {physical.x - centre, physical.y - other};
    }
    if (!certifyCircle(check, radius, tolerance)) {
        return std::nullopt;
    }
    if (swapped) {  // Swapping the axes reverses the orientation.
        std::ranges::reverse(result.controlPoints);
    }
    return SplineOffset{OffsetOutcome::done, {std::move(result)}};
}

std::optional<Diagnosis> checkDistance(double distance) {
    if (!std::isfinite(distance)) {
        return Diagnosis{DiagnosisCode::invalidValue, 1, {}};
    }
    if (std::fabs(distance) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
    }
    return std::nullopt;
}

}  // namespace

Result<SplineOffset> offsetCurve(const Ellipse& ellipse, double distance) {
    const auto meaning = detail::checkedEllipse(ellipse, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    if (const auto diagnosis = checkDistance(distance)) {
        return *diagnosis;
    }
    if (distance == 0.0) {
        return SplineOffset{OffsetOutcome::failed, {}};
    }
    const bool whole = meaning.value().unitArc.span == detail::ArcSpan::whole;
    const double major = robust::hypot(ellipse.majorAxis.x, ellipse.majorAxis.y);
    const double minor = major * ellipse.ratio;
    if (whole && distance >= minor) {
        return SplineOffset{OffsetOutcome::vanished, {}};
    }
    const double size = std::max(std::fabs(distance), ellipseArcSize(ellipse, whole));
    const double tolerance = kRelativeOffsetSplineTolerance * size;

    const double minimumRadius = (minor * minor) / major;
    if (whole && distance > minimumRadius && distance < minor) {
        const double speed = distance * major / minor;
        const double sineSquared =
            ((speed * speed) - (minor * minor)) / ((major * major) - (minor * minor));
        const double sine = std::sqrt(std::clamp(sineSquared, 0.0, 1.0));
        const double alpha = robust::atan2(sine, std::sqrt(std::max(0.0, 1.0 - sineSquared)));

        struct Stretch {
            double first;
            double last;
        };

        const double first = ellipse.startParameter;
        double last = whole ? first + kFullTurn : ellipse.endParameter;
        if (last <= first) {
            last += kFullTurn;
        }
        std::vector<Stretch> stretches;
        const auto append = [&](double lower, double upper) {
            lower = std::max(lower, first);
            upper = std::min(upper, last);
            if (lower < upper) {
                stretches.push_back({lower, upper});
            }
        };
        const int firstTurn = static_cast<int>(std::floor(first / kFullTurn)) - 1;
        const int lastTurn = static_cast<int>(std::floor(last / kFullTurn)) + 1;
        for (int turn = firstTurn; turn <= lastTurn; ++turn) {
            const double origin = static_cast<double>(turn) * kFullTurn;
            append(origin + alpha, origin + (0.5 * kFullTurn) - alpha);
            append(origin + (0.5 * kFullTurn) + alpha, origin + kFullTurn - alpha);
        }
        if (whole && stretches.size() >= 2 && stretches.front().first == first &&
            stretches.back().last == last) {
            const Stretch seam{stretches.back().first, stretches.front().last + kFullTurn};
            stretches.erase(stretches.begin());
            stretches.pop_back();
            stretches.push_back(seam);
        }
        SplineOffset result{OffsetOutcome::done, {}};
        for (const auto& stretch : stretches) {
            const auto exact = ellipseCurve(ellipse, distance, stretch.first, stretch.last);
            if (exactPieceOutOfDomain(exact, tolerance)) {
                return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
            }
            auto piece = approximate(exact, tolerance);
            if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
                return SplineOffset{OffsetOutcome::failed, {}};
            }
            result.pieces.push_back(piece.value().pieces.front());
        }
        return result;
    }
    const auto raw = ellipseCurve(ellipse, distance, whole);
    if (!whole && distance > minimumRadius) {
        const auto sourceEnds = endpoints(ellipse).value();
        auto ranges = keptRanges(
            ellipse, std::max({std::fabs(ellipse.center.x), std::fabs(ellipse.center.y), major}),
            distance, raw, {sourceEnds.start, sourceEnds.end});
        return approximateRanges(raw, std::move(ranges), tolerance);
    }
    auto result = approximateRanges(raw, {{raw.first, raw.last}}, tolerance);
    if (whole && result.hasValue() && result.value().outcome == OffsetOutcome::failed) {
        if (auto circle = gridCircle(ellipse, distance, tolerance)) {
            return *circle;
        }
    }
    return result;
}

Result<SplineOffset> offsetCurve(const Spline& spline, double distance) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    if (const auto diagnosis = checkDistance(distance)) {
        return *diagnosis;
    }
    if (distance == 0.0) {
        return SplineOffset{OffsetOutcome::failed, {}};
    }
    const auto boundsResult = bounds(spline);
    if (!boundsResult.hasValue()) {
        return boundsResult.diagnosis();
    }
    const auto& box = boundsResult.value();
    const double size =
        std::max({std::fabs(distance), box.max.x - box.min.x, box.max.y - box.min.y});
    const double tolerance = kRelativeOffsetSplineTolerance * size;
    // Distance searches use a local origin when absolute coordinates dwarf
    // the curve. This keeps nearest() queries in its input domain even when
    // an exact offset later needs the result-domain diagnosis.
    const double magnitude = detail::splineMagnitude(spline);
    Point2 origin{};
    Spline source = spline;
    if (magnitude > size * 0x1p30) {
        origin = spline.controlPoints.front();
        for (auto& point : source.controlPoints) {
            point.x -= origin.x;
            point.y -= origin.y;
        }
    }
    const auto localMeaning = detail::checkedSpline(source, 0);
    if (!localMeaning.hasValue()) {
        return localMeaning.diagnosis();
    }
    const auto local = splineCurve(localMeaning.value(), distance);
    const auto raw = translatedCurve(local, origin);
    std::vector<Point2> ends;
    if (!localMeaning.value().closed) {
        const auto sourceEnds = endpoints(source).value();
        ends = {sourceEnds.start, sourceEnds.end};
    }
    auto ranges = keptRanges(source, detail::splineMagnitude(source), distance, local, ends);
    return approximateRanges(raw, std::move(ranges), tolerance);
}

}  // namespace solid_space::geom2d

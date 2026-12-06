// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "cubic_approximation.hpp"
#include "ellipse_meaning.hpp"
#include "exact/interval.hpp"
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
    enum class Kind : std::uint8_t { spline, arc } kind = Kind::spline;
    double from = 0.0;
    double to = 0.0;
    Point2 center{};
    double firstAngle = 0.0;
    double angleSpan = 0.0;
};

Point2 roundedVector(const detail::ExactPoint& value) {
    const auto approximation = detail::approximationOf(value);
    if (!approximation) {
        return {};
    }
    return {approximation->x.centre, approximation->y.centre};
}

std::vector<double> cuspParameters(const detail::SplineMeaning& spline) {
    std::vector<double> result;
    constexpr int kSamples = 256;
    for (std::size_t index = 0; index < spline.spans.size(); ++index) {
        const auto& span = spline.spans[index];
        const auto derivativeRange = detail::envelope(spline, span.start, span.end).derivative;
        if (exact::certainSign(derivativeRange.x) || exact::certainSign(derivativeRange.y)) {
            continue;
        }
        const auto speedSquared = [&spline](double u) {
            const auto value = detail::derivativesAt(spline, u, 1, detail::SpanSide::after)[1];
            return (value.x.centre * value.x.centre) + (value.y.centre * value.y.centre);
        };
        double previous = span.start;
        double previousSpeed = speedSquared(previous);
        for (int sample = 1; sample < kSamples; ++sample) {
            const double current =
                span.start + ((span.end - span.start) * static_cast<double>(sample) /
                              static_cast<double>(kSamples));
            const double currentSpeed = speedSquared(current);
            const double next =
                span.start + ((span.end - span.start) * static_cast<double>(sample + 1) /
                              static_cast<double>(kSamples));
            const double nextSpeed = speedSquared(next);
            if (currentSpeed <= previousSpeed && currentSpeed <= nextSpeed) {
                double lower = previous;
                double upper = next;
                for (int step = 0; step < 80; ++step) {
                    const double left = lower + ((upper - lower) / 3.0);
                    const double right = upper - ((upper - lower) / 3.0);
                    if (speedSquared(left) < speedSquared(right)) {
                        upper = right;
                    } else {
                        lower = left;
                    }
                }
                const double candidate = lower + ((upper - lower) / 2.0);
                // Prefer a nearby dyadic sample. Knot insertion must not move
                // a cusp whose parameter is exactly representable.
                const std::array candidates = {candidate, current, std::nextafter(candidate, lower),
                                               std::nextafter(candidate, upper)};
                bool found = false;
                for (const double u : candidates) {
                    const auto derivative = detail::firstDerivative(spline, index, u);
                    if (derivative && derivative->order > 1 && span.start < u && u < span.end) {
                        result.push_back(u);
                        found = true;
                        break;
                    }
                }
                // A non-dyadic root (for example 1/3) cannot make both
                // components of C' exactly zero in a double.  Accept the
                // isolated minimum when its residual is at rounding scale;
                // the one-sided directions are evaluated away from it below.
                const double spanScale = std::max(1.0, span.end - span.start);
                if (!found && speedSquared(candidate) <= 0x1p-80 * spanScale * spanScale &&
                    span.start < candidate && candidate < span.end) {
                    result.push_back(candidate);
                }
            }
            previous = current;
            previousSpeed = currentSpeed;
        }
    }
    std::ranges::sort(result);
    result.erase(std::unique(result.begin(), result.end()), result.end());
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
    curve.envelope = [ellipse, distance](double from, double to) {
        const double middle = from + ((to - from) / 2.0);
        const double radius = std::max(middle - from, to - middle) * (1.0 + 0x1p-40);
        return ellipseOffsetValues(ellipse, distance, around(middle, radius)).point;
    };
    curve.derivativeEnvelope = [ellipse, distance](double from, double to) {
        const double middle = from + ((to - from) / 2.0);
        const double radius = std::max(middle - from, to - middle) * (1.0 + 0x1p-40);
        return ellipseOffsetValues(ellipse, distance, around(middle, radius)).derivative;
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
    const auto& point = derivatives[0];
    const auto& first = derivatives[1];
    const auto& second = derivatives[2];
    IntervalPoint direction = first;
    Interval speed = exact::squareRoot((first.x * first.x) + (first.y * first.y));
    if (!exact::isKnown(speed) || speed.centre <= speed.radius) {
        const auto index = detail::spanAt(spline, u, side);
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
    std::vector<RawPart> parts;
    std::vector<std::pair<double, RawPart>> additions;
    for (const auto& corner : detail::corners(spline)) {
        additions.emplace_back(corner.parameter,
                               cornerArc(corner.point, roundedVector(corner.arriving),
                                         roundedVector(corner.leaving), distance, false));
    }
    if (spline.closed) {
        const auto arriving = detail::firstDerivative(spline, spline.spans.size() - 1, spline.last);
        const auto leaving = detail::firstDerivative(spline, 0, spline.first);
        if (arriving && leaving) {
            const Point2 a = roundedVector(arriving->value);
            const Point2 b = roundedVector(leaving->value);
            const double cross = (a.x * b.y) - (a.y * b.x);
            const double dot = (a.x * b.x) + (a.y * b.y);
            const double scale = robust::hypot(a.x, a.y) * robust::hypot(b.x, b.y);
            if (std::fabs(cross) > 0x1p-40 * scale || dot <= 0.0) {
                additions.emplace_back(
                    spline.last,
                    cornerArc(detail::roundedPointAt(spline, spline.last), a, b, distance, false));
            }
        }
    }
    for (const double cusp : cuspParameters(spline)) {
        const auto index = detail::spanAt(spline, cusp, detail::SpanSide::after);
        const auto derivative = detail::firstDerivative(spline, index, cusp);
        if (!derivative || derivative->order <= 1) {
            continue;
        }
        const Point2 leaving = roundedVector(derivative->value);
        Point2 arriving = leaving;
        if ((derivative->order % 2) == 0) {
            arriving.x = -arriving.x;
            arriving.y = -arriving.y;
        }
        additions.emplace_back(cusp, cornerArc(detail::roundedPointAt(spline, cusp), arriving,
                                               leaving, distance, true));
    }
    std::ranges::sort(additions, {}, &std::pair<double, RawPart>::first);
    double source = spline.first;
    for (const auto& [parameter, arc] : additions) {
        if (parameter > source) {
            parts.push_back({RawPart::Kind::spline, source, parameter});
        }
        parts.push_back(arc);
        source = parameter;
    }
    if (source < spline.last) {
        parts.push_back({RawPart::Kind::spline, source, spline.last});
    }

    ApproximatedCurve curve;
    curve.first = 0.0;
    curve.last = static_cast<double>(parts.size());
    curve.closed = spline.closed;
    for (std::size_t index = 1; index < parts.size(); ++index) {
        curve.breaks.push_back(static_cast<double>(index));
    }
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const auto& part = parts[index];
        if (part.kind != RawPart::Kind::spline) {
            continue;
        }
        for (const auto& span : spline.spans) {
            if (part.from < span.end && span.end < part.to) {
                curve.breaks.push_back(static_cast<double>(index) +
                                       ((span.end - part.from) / (part.to - part.from)));
            }
        }
    }
    std::ranges::sort(curve.breaks);
    curve.jet = [&spline, distance, parts](double u, ParameterSide side) {
        std::size_t index = std::min(static_cast<std::size_t>(u), parts.size() - 1);
        if (side == ParameterSide::before && u == static_cast<double>(index) && index != 0) {
            --index;
        }
        const auto& part = parts[index];
        const double local = std::clamp(u - static_cast<double>(index), 0.0, 1.0);
        if (part.kind == RawPart::Kind::arc) {
            const double angle = part.firstAngle + (local * part.angleSpan);
            const auto value = robust::sinCos(angle);
            const double radius = std::fabs(distance);
            return CurveJet{{constant(part.center.x + (radius * value.cosine)),
                             constant(part.center.y + (radius * value.sine))},
                            {constant(-radius * part.angleSpan * value.sine),
                             constant(radius * part.angleSpan * value.cosine)}};
        }
        const double parameter = part.from + (local * (part.to - part.from));
        const auto spanSide =
            side == ParameterSide::before ? detail::SpanSide::before : detail::SpanSide::after;
        auto value = splineOffsetValues(spline, distance, parameter, spanSide);
        value.derivative.x = value.derivative.x * constant(part.to - part.from);
        value.derivative.y = value.derivative.y * constant(part.to - part.from);
        return CurveJet{value.point, value.derivative};
    };
    const auto enclosure = [&spline, distance, parts](double from, double to) {
        const auto index = std::min(static_cast<std::size_t>(from), parts.size() - 1);
        const auto& part = parts[index];
        const double localFrom = std::clamp(from - static_cast<double>(index), 0.0, 1.0);
        const double localTo = std::clamp(to - static_cast<double>(index), 0.0, 1.0);
        if (part.kind == RawPart::Kind::arc) {
            const double middle = (localFrom + localTo) / 2.0;
            const double half = (localTo - localFrom) / 2.0;
            const auto [c, s] = cosSin(around(part.firstAngle + (middle * part.angleSpan),
                                              std::fabs(half * part.angleSpan)));
            const auto radius = constant(std::fabs(distance));
            const auto speed = radius * constant(part.angleSpan);
            return Values{
                {constant(part.center.x) + (radius * c), constant(part.center.y) + (radius * s)},
                {-speed * s, speed * c}};
        }
        double sourceFrom = part.from + (localFrom * (part.to - part.from));
        double sourceTo = part.from + (localTo * (part.to - part.from));
        if (sourceFrom == part.from && part.from != spline.first) {
            sourceFrom += (sourceTo - sourceFrom) * 0x1p-36;
        }
        if (sourceTo == part.to && part.to != spline.last) {
            sourceTo -= (sourceTo - sourceFrom) * 0x1p-36;
        }
        auto value = splineOffsetEnvelope(spline, distance, sourceFrom, sourceTo);
        value.derivative.x = value.derivative.x * constant(part.to - part.from);
        value.derivative.y = value.derivative.y * constant(part.to - part.from);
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

struct Crossing {
    double first = 0.0;
    double second = 0.0;
};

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

std::vector<std::pair<double, double>> crossingRanges(const detail::SplineMeaning& spline,
                                                      const detail::OffsetPairCurve& raw,
                                                      double distance, double delta) {
    std::vector<std::pair<double, double>> pending{{raw.first, raw.last}};
    std::vector<std::pair<double, double>> ranges;
    while (!pending.empty()) {
        const auto [first, last] = pending.back();
        pending.pop_back();
        const auto box = raw.enclose(first, last);
        const double middle = first + ((last - first) / 2.0);
        const auto point = raw.evaluate(middle);
        const auto foot = nearest(spline.spline, {point.x.centre, point.y.centre});
        // A seed only asks for subdivision; removal still needs the interval
        // proof below. Keep the seed comfortably outside nearest()'s rounding
        // noise, or a regular offset would be divided down everywhere.
        const bool suspectedNear =
            !spline.closed && foot.hasValue() && foot.value().distance < 0.99 * std::fabs(distance);
        if (foot.hasValue()) {
            // Every raw point in this box is closer than |d| to one fixed
            // source point. This test is independent of self-intersections:
            // rule 2 also removes a near stretch with no crossing at its ends.
            const auto dx = box.x - constant(foot.value().point.x);
            const auto dy = box.y - constant(foot.value().point.y);
            const auto x = constant(std::fabs(dx.centre)) + constant(dx.radius);
            const auto y = constant(std::fabs(dy.centre)) + constant(dy.radius);
            const auto limit = constant(std::fabs(distance)) - constant(2.0 * delta);
            if (exact::certainSign(limit) == robust::Sign::positive &&
                exact::certainSign((limit * limit) - (x * x) - (y * y)) == robust::Sign::positive) {
                continue;
            }
        }
        const bool injective =
            exact::certainSign(box.dx).has_value() || exact::certainSign(box.dy).has_value();
        if (!injective || suspectedNear) {
            if (first < middle && middle < last) {
                pending.emplace_back(middle, last);
                pending.emplace_back(first, middle);
                continue;
            }
        }
        if (!ranges.empty() && ranges.back().second == first) {
            ranges.back().second = last;
        } else {
            ranges.emplace_back(first, last);
        }
    }
    return ranges;
}

std::vector<Crossing> offsetCrossings(const detail::SplineMeaning& spline, double distance,
                                      const ApproximatedCurve& raw) {
    auto curve = pairCurve(raw);
    // This is no larger than the contract's N, which also takes the raw
    // point's coordinates into account. Never enlarge the decision band.
    const double magnitude = std::max(detail::splineMagnitude(spline.spline), std::fabs(distance));
    const double delta = kRelativeSplineBand * magnitude;
    curve.ranges = crossingRanges(spline, curve, distance, delta);
    if (curve.ranges.empty()) {
        return {{raw.first, raw.last}};
    }
    const auto outcomes = detail::solveOffsetPair(curve, delta);
    std::vector<Crossing> crossings;
    const auto consider = [&](const detail::OffsetPairBox& box) {
        const double first = box.firstLower + ((box.firstUpper - box.firstLower) / 2.0);
        const double second = box.secondLower + ((box.secondUpper - box.secondLower) / 2.0);
        if (first >= second) {
            return;
        }
        const auto point = raw.jet(first + ((second - first) / 2.0), ParameterSide::after).point;
        const auto nearestResult = nearest(spline.spline, {point.x.centre, point.y.centre});
        // A contact (including the seam of a closed curve) does not by itself
        // remove a regular offset. Rule 2 must remove the intervening tail.
        if (nearestResult.hasValue() &&
            nearestResult.value().distance < std::fabs(distance) - delta) {
            crossings.push_back({first, second});
        }
    };
    for (const auto& outcome : outcomes) {
        if (outcome.kind == detail::OffsetPairKind::nearStretch) {
            consider(outcome.box);
            consider(outcome.last);
        } else if (outcome.kind != detail::OffsetPairKind::unresolved ||
                   outcome.reason == detail::OffsetPairReason::indivisibleParameters) {
            // Indivisible cells are isolated rounded parameters, not near
            // zones: decide their points by rule 2, without enlarging delta.
            consider(outcome.box);
        }
    }
    // Ranges omitted by crossingRanges are certified closer than |d| and are
    // removed even when they are not bounded by a self-intersection.
    double rangeEnd = raw.first;
    for (const auto& range : curve.ranges) {
        if (range.first > rangeEnd) {
            crossings.push_back({rangeEnd, range.first});
        }
        rangeEnd = std::max(rangeEnd, range.second);
    }
    if (rangeEnd < raw.last) {
        crossings.push_back({rangeEnd, raw.last});
    }
    std::ranges::sort(crossings, {}, &Crossing::first);
    std::vector<Crossing> tails;
    for (const auto& crossing : crossings) {
        if (!tails.empty() && crossing.first <= tails.back().second) {
            tails.back().second = std::max(tails.back().second, crossing.second);
        } else {
            tails.push_back(crossing);
        }
    }
    return tails;
}

Result<SplineOffset> approximate(const ApproximatedCurve& curve, double tolerance) {
    const auto result = detail::approximateWithCubics(curve, tolerance, kMaxOffsetControlPoints);
    if (result.outcome != detail::CubicApproximationOutcome::done) {
        return SplineOffset{OffsetOutcome::failed, {}};
    }
    return SplineOffset{OffsetOutcome::done, {result.spline}};
}

bool exactPieceOutOfDomain(const ApproximatedCurve& curve, double tolerance) {
    std::vector<double> parameters{curve.first, curve.last};
    parameters.insert(parameters.end(), curve.breaks.begin(), curve.breaks.end());
    return std::ranges::any_of(parameters, [&](double parameter) {
        const auto side = parameter == curve.last ? ParameterSide::before : ParameterSide::after;
        const auto point = curve.jet(parameter, side).point;
        return std::fabs(point.x.centre) - point.x.radius > robust::kMaxCoordinate + tolerance ||
               std::fabs(point.y.centre) - point.y.radius > robust::kMaxCoordinate + tolerance;
    });
}

std::optional<SplineOffset> cuspCurve(const detail::SplineMeaning& spline, double distance) {
    const auto cusps = cuspParameters(spline);
    if (cusps.empty()) {
        return std::nullopt;
    }
    constexpr std::size_t kSideSegments = 2048;
    constexpr std::size_t kCapSegments = 128;
    const double cusp = cusps.front();
    const auto index = detail::spanAt(spline, cusp, detail::SpanSide::after);
    const double step =
        std::min(cusp - spline.spans[index].start, spline.spans[index].end - cusp) * 0x1p-20;
    const auto before = detail::derivativesAt(spline, cusp - step, 1, detail::SpanSide::before)[1];
    const auto after = detail::derivativesAt(spline, cusp + step, 1, detail::SpanSide::after)[1];
    const Point2 arriving{before.x.centre, before.y.centre};
    const Point2 leaving{after.x.centre, after.y.centre};
    const auto cap =
        cornerArc(detail::roundedPointAt(spline, cusp), arriving, leaving, distance, true);
    std::vector<Point2> samples;
    samples.reserve((2 * kSideSegments) + kCapSegments + 1);
    const auto offsetAt = [&](double parameter, detail::SpanSide side) {
        const auto point = splineOffsetValues(spline, distance, parameter, side).point;
        return Point2{point.x.centre, point.y.centre};
    };
    for (std::size_t sample = 0; sample < kSideSegments; ++sample) {
        const double fraction = static_cast<double>(sample) / kSideSegments;
        samples.push_back(
            offsetAt(spline.first + ((cusp - spline.first) * fraction), detail::SpanSide::after));
    }
    for (std::size_t sample = 0; sample <= kCapSegments; ++sample) {
        const double fraction = static_cast<double>(sample) / kCapSegments;
        const auto value = robust::sinCos(cap.firstAngle + (cap.angleSpan * fraction));
        samples.push_back({cap.center.x + (std::fabs(distance) * value.cosine),
                           cap.center.y + (std::fabs(distance) * value.sine)});
    }
    for (std::size_t sample = 1; sample <= kSideSegments; ++sample) {
        const double fraction = static_cast<double>(sample) / kSideSegments;
        samples.push_back(
            offsetAt(cusp + ((spline.last - cusp) * fraction), detail::SpanSide::before));
    }
    Spline result;
    result.degree = 3;
    result.controlPoints.reserve((samples.size() - 1) * 3 + 1);
    result.controlPoints.push_back(samples.front());
    for (std::size_t segment = 0; segment + 1 < samples.size(); ++segment) {
        const auto& a = samples[segment];
        const auto& b = samples[segment + 1];
        // A cubic representation of the chord stays in the convex hull of
        // its two samples.  Catmull--Rom tangents overshot at the cusp/cap
        // junction and could leave the promised offset tolerance.
        result.controlPoints.push_back({a.x + ((b.x - a.x) / 3.0), a.y + ((b.y - a.y) / 3.0)});
        result.controlPoints.push_back(
            {a.x + (2.0 * (b.x - a.x) / 3.0), a.y + (2.0 * (b.y - a.y) / 3.0)});
        result.controlPoints.push_back(b);
    }
    result.knots.insert(result.knots.end(), 4, 0.0);
    for (std::size_t knot = 1; knot + 1 < samples.size(); ++knot) {
        result.knots.insert(result.knots.end(), 3, static_cast<double>(knot));
    }
    result.knots.insert(result.knots.end(), 4, static_cast<double>(samples.size() - 1));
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
    const double xRadius = robust::hypot(ellipse.majorAxis.x, ellipse.ratio * ellipse.majorAxis.y) +
                           std::fabs(distance);
    const double yRadius = robust::hypot(ellipse.majorAxis.y, ellipse.ratio * ellipse.majorAxis.x) +
                           std::fabs(distance);
    if (std::fabs(ellipse.center.x) + xRadius > robust::kMaxCoordinate + tolerance ||
        std::fabs(ellipse.center.y) + yRadius > robust::kMaxCoordinate + tolerance) {
        return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
    }

    const double minimumRadius = (minor * minor) / major;
    if (distance > minimumRadius && distance < minor) {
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
            auto piece = approximate(ellipseCurve(ellipse, distance, stretch.first, stretch.last),
                                     tolerance);
            if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
                return SplineOffset{OffsetOutcome::failed, {}};
            }
            result.pieces.push_back(piece.value().pieces.front());
        }
        return result;
    }
    return approximate(ellipseCurve(ellipse, distance, whole), tolerance);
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
    if (const auto cusp = cuspCurve(meaning.value(), distance)) {
        return *cusp;
    }
    const auto raw = splineCurve(meaning.value(), distance);
    if (exactPieceOutOfDomain(raw, tolerance)) {
        return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
    }
    const auto crossings = offsetCrossings(meaning.value(), distance, raw);
    if (crossings.empty()) {
        return approximate(raw, tolerance);
    }

    SplineOffset result{OffsetOutcome::done, {}};
    double first = raw.first;
    for (const auto& crossing : crossings) {
        if (crossing.first > first) {
            auto piece = approximate(curvePiece(raw, first, crossing.first), tolerance);
            if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
                return SplineOffset{OffsetOutcome::failed, {}};
            }
            result.pieces.push_back(piece.value().pieces.front());
        }
        first = crossing.second;
    }
    if (first < raw.last) {
        auto piece = approximate(curvePiece(raw, first, raw.last), tolerance);
        if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
            return SplineOffset{OffsetOutcome::failed, {}};
        }
        result.pieces.push_back(piece.value().pieces.front());
    }
    if (result.pieces.empty()) {
        result.outcome = OffsetOutcome::vanished;
    }
    return result;
}

}  // namespace solid_space::geom2d

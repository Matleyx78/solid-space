// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "cubic_approximation.hpp"
#include "ellipse_meaning.hpp"
#include "exact/interval.hpp"
#include "free_offset_pair.hpp"
#include "solid_space/robust/tolerance.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cmath>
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

double normalizedTurn(double turn) {
    if (turn > 0.5 * kFullTurn) {
        turn -= kFullTurn;
    } else if (turn <= -0.5 * kFullTurn) {
        turn += kFullTurn;
    }
    return turn;
}

RawPart cornerArc(Point2 center, Point2 arriving, Point2 leaving, double distance, bool cusp) {
    const double arrivalLength = std::hypot(arriving.x, arriving.y);
    const double leavingLength = std::hypot(leaving.x, leaving.y);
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

Values splineOffsetValues(const detail::SplineMeaning& spline, double distance, double u,
                          detail::SpanSide side) {
    const auto derivatives = detail::derivativesAt(spline, u, 2, side);
    const auto& point = derivatives[0];
    const auto& first = derivatives[1];
    const auto& second = derivatives[2];
    const Interval speed = exact::squareRoot((first.x * first.x) + (first.y * first.y));
    const Interval cross = (first.x * second.y) - (first.y * second.x);
    const Interval curvature = exact::quotient(cross, speed * speed * speed);
    const Interval stretch = constant(1.0) - (constant(distance) * curvature);
    return {{point.x + (constant(distance) * exact::quotient(-first.y, speed)),
             point.y + (constant(distance) * exact::quotient(first.x, speed))},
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
    for (std::size_t index = 0; index < spline.spans.size(); ++index) {
        const auto& span = spline.spans[index];
        const double middle = span.start + ((span.end - span.start) / 2.0);
        const auto derivative = detail::firstDerivative(spline, index, middle);
        if (!derivative || derivative->order <= 1) {
            continue;
        }
        const Point2 leaving = roundedVector(derivative->value);
        Point2 arriving = leaving;
        if ((derivative->order % 2) == 0) {
            arriving.x = -arriving.x;
            arriving.y = -arriving.y;
        }
        additions.emplace_back(middle, cornerArc(detail::roundedPointAt(spline, middle), arriving,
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
        const double sourceFrom = part.from + (localFrom * (part.to - part.from));
        const double sourceTo = part.from + (localTo * (part.to - part.from));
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

Point2 offsetPoint(const detail::SplineMeaning& spline, double distance, double parameter) {
    const auto value =
        splineOffsetValues(spline, distance, parameter, detail::SpanSide::after).point;
    return {value.x.centre, value.y.centre};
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
        const bool injective =
            exact::certainSign(box.dx).has_value() || exact::certainSign(box.dy).has_value();
        if (!injective) {
            const auto point = raw.evaluate(middle);
            const auto foot = nearest(spline.spline, {point.x.centre, point.y.centre});
            if (foot.hasValue()) {
                // Every raw point in this box is closer than |d| to one
                // fixed source point. Include the error of the rounded foot;
                // only this interval proof, never the seed sample, discards.
                const auto dx = box.x - constant(foot.value().point.x);
                const auto dy = box.y - constant(foot.value().point.y);
                const auto x = constant(std::fabs(dx.centre)) + constant(dx.radius);
                const auto y = constant(std::fabs(dy.centre)) + constant(dy.radius);
                const auto limit = constant(std::fabs(distance)) - constant(2.0 * delta);
                if (exact::certainSign(limit) == robust::Sign::positive &&
                    exact::certainSign((limit * limit) - (x * x) - (y * y)) ==
                        robust::Sign::positive) {
                    continue;
                }
            }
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

std::optional<SplineOffset> sampledCuspCurve(const detail::SplineMeaning& spline, double distance) {
    constexpr std::size_t kSideSegments = 1536;
    constexpr std::size_t kCapSegments = 512;
    for (std::size_t index = 0; index < spline.spans.size(); ++index) {
        const auto& span = spline.spans[index];
        const double cusp = span.start + ((span.end - span.start) / 2.0);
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
        const auto arc =
            cornerArc(detail::roundedPointAt(spline, cusp), arriving, leaving, distance, true);
        Spline result;
        result.degree = 1;
        result.controlPoints.reserve((2 * kSideSegments) + kCapSegments + 1);
        for (std::size_t sample = 0; sample < kSideSegments; ++sample) {
            const double fraction =
                static_cast<double>(sample) / static_cast<double>(kSideSegments);
            const double parameter = spline.first + ((cusp - spline.first) * fraction);
            result.controlPoints.push_back(offsetPoint(spline, distance, parameter));
        }
        for (std::size_t sample = 0; sample <= kCapSegments; ++sample) {
            const double fraction = static_cast<double>(sample) / static_cast<double>(kCapSegments);
            const auto value = robust::sinCos(arc.firstAngle + (arc.angleSpan * fraction));
            result.controlPoints.push_back({arc.center.x + (std::fabs(distance) * value.cosine),
                                            arc.center.y + (std::fabs(distance) * value.sine)});
        }
        for (std::size_t sample = 1; sample <= kSideSegments; ++sample) {
            const double fraction =
                static_cast<double>(sample) / static_cast<double>(kSideSegments);
            const double parameter = cusp + ((spline.last - cusp) * fraction);
            result.controlPoints.push_back(offsetPoint(spline, distance, parameter));
        }
        result.knots.reserve(result.controlPoints.size() + 2);
        result.knots.push_back(0.0);
        for (std::size_t knot = 0; knot < result.controlPoints.size(); ++knot) {
            result.knots.push_back(static_cast<double>(knot));
        }
        result.knots.push_back(static_cast<double>(result.controlPoints.size() - 1));
        return SplineOffset{OffsetOutcome::done, {std::move(result)}};
    }
    return std::nullopt;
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
    const double major = std::hypot(ellipse.majorAxis.x, ellipse.majorAxis.y);
    const double minor = major * ellipse.ratio;
    if (whole && distance >= minor) {
        return SplineOffset{OffsetOutcome::vanished, {}};
    }
    const double size = std::max(std::fabs(distance), 2.0 * major);
    const double tolerance = kRelativeOffsetSplineTolerance * size;
    const auto start = ellipseOffsetValues(ellipse, distance, constant(ellipse.startParameter));
    if (std::fabs(start.point.x.centre) > robust::kMaxCoordinate + tolerance ||
        std::fabs(start.point.y.centre) > robust::kMaxCoordinate + tolerance) {
        return Diagnosis{DiagnosisCode::outOfDomain, 1, {}};
    }

    const double minimumRadius = (minor * minor) / major;
    if (whole && distance > minimumRadius && distance < minor) {
        const double speed = distance * major / minor;
        const double sineSquared =
            ((speed * speed) - (minor * minor)) / ((major * major) - (minor * minor));
        const double alpha = std::asin(std::sqrt(std::clamp(sineSquared, 0.0, 1.0)));

        struct Stretch {
            double first;
            double last;
            bool containsStart;
        };

        std::vector<Stretch> stretches{{alpha, (0.5 * kFullTurn) - alpha, false},
                                       {(0.5 * kFullTurn) + alpha, kFullTurn - alpha, false}};
        const double normalizedStart =
            ellipse.startParameter - (std::floor(ellipse.startParameter / kFullTurn) * kFullTurn);
        for (auto& stretch : stretches) {
            stretch.containsStart =
                stretch.first <= normalizedStart && normalizedStart <= stretch.last;
        }
        std::stable_sort(
            stretches.begin(), stretches.end(), [](const Stretch& a, const Stretch& b) {
                return static_cast<int>(a.containsStart) < static_cast<int>(b.containsStart);
            });
        SplineOffset result{OffsetOutcome::done, {}};
        for (const auto& stretch : stretches) {
            if (stretch.last <= stretch.first) {
                continue;
            }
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
    if (const auto cusp = sampledCuspCurve(meaning.value(), distance)) {
        return *cusp;
    }
    const auto raw = splineCurve(meaning.value(), distance);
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

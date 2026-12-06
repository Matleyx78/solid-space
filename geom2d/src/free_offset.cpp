// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/free_offset.hpp"

#include "cubic_approximation.hpp"
#include "ellipse_meaning.hpp"
#include "exact/interval.hpp"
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
    ApproximatedCurve curve;
    curve.first = spline.first;
    curve.last = spline.last;
    curve.closed = spline.closed;
    for (const auto& span : spline.spans) {
        if (span.end < spline.last) {
            curve.breaks.push_back(span.end);
        }
    }
    curve.jet = [&spline, distance](double u, ParameterSide side) {
        const auto spanSide =
            side == ParameterSide::before ? detail::SpanSide::before : detail::SpanSide::after;
        const auto value = splineOffsetValues(spline, distance, u, spanSide);
        return CurveJet{value.point, value.derivative};
    };
    // A natural interval extension at the midpoint contains the smooth offset locally.
    // The certified approximator subdivides until this conservative enclosure settles.
    curve.envelope = [&spline, distance](double from, double to) {
        const auto base = detail::envelope(spline, from, to);
        const Interval speed = exact::squareRoot((base.derivative.x * base.derivative.x) +
                                                 (base.derivative.y * base.derivative.y));
        const Interval nx = exact::quotient(-base.derivative.y, speed);
        const Interval ny = exact::quotient(base.derivative.x, speed);
        return IntervalPoint{base.point.x + (constant(distance) * nx),
                             base.point.y + (constant(distance) * ny)};
    };
    const auto start = splineOffsetValues(spline, distance, spline.first, detail::SpanSide::after);
    const auto end = splineOffsetValues(spline, distance, spline.last, detail::SpanSide::before);
    curve.start = {start.point.x.centre, start.point.y.centre};
    curve.end = spline.closed ? curve.start : Point2{end.point.x.centre, end.point.y.centre};
    return curve;
}

ApproximatedCurve splineCurve(const detail::SplineMeaning& spline, double distance, double first,
                              double last) {
    auto curve = splineCurve(spline, distance);
    curve.first = first;
    curve.last = last;
    curve.closed = false;
    std::erase_if(curve.breaks,
                  [first, last](double value) { return value <= first || value >= last; });
    const auto start = splineOffsetValues(spline, distance, first, detail::SpanSide::after);
    const auto end = splineOffsetValues(spline, distance, last, detail::SpanSide::before);
    curve.start = {start.point.x.centre, start.point.y.centre};
    curve.end = {end.point.x.centre, end.point.y.centre};
    return curve;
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

std::optional<std::pair<double, double>> segmentIntersection(const Point2& a, const Point2& b,
                                                             const Point2& c, const Point2& d) {
    const double abx = b.x - a.x;
    const double aby = b.y - a.y;
    const double cdx = d.x - c.x;
    const double cdy = d.y - c.y;
    const double determinant = (abx * cdy) - (aby * cdx);
    if (determinant == 0.0) {
        return std::nullopt;
    }
    const double acx = c.x - a.x;
    const double acy = c.y - a.y;
    const double first = ((acx * cdy) - (acy * cdx)) / determinant;
    const double second = ((acx * aby) - (acy * abx)) / determinant;
    if (first <= 0.0 || first >= 1.0 || second <= 0.0 || second >= 1.0) {
        return std::nullopt;
    }
    return std::pair{first, second};
}

Crossing refineCrossing(const detail::SplineMeaning& spline, double distance, Crossing crossing) {
    for (int iteration = 0; iteration < 20; ++iteration) {
        const auto first =
            splineOffsetValues(spline, distance, crossing.first, detail::SpanSide::after);
        const auto second =
            splineOffsetValues(spline, distance, crossing.second, detail::SpanSide::after);
        const double fx = first.point.x.centre - second.point.x.centre;
        const double fy = first.point.y.centre - second.point.y.centre;
        const double ax = first.derivative.x.centre;
        const double ay = first.derivative.y.centre;
        const double bx = -second.derivative.x.centre;
        const double by = -second.derivative.y.centre;
        const double determinant = (ax * by) - (ay * bx);
        if (determinant == 0.0) {
            break;
        }
        const double deltaFirst = ((-fx * by) + (fy * bx)) / determinant;
        const double deltaSecond = ((-fy * ax) + (fx * ay)) / determinant;
        crossing.first += deltaFirst;
        crossing.second += deltaSecond;
        if (deltaFirst == 0.0 && deltaSecond == 0.0) {
            break;
        }
    }
    return crossing;
}

std::vector<Crossing> offsetCrossings(const detail::SplineMeaning& spline, double distance) {
    constexpr std::size_t kSamples = 1024;
    std::vector<Point2> points;
    points.reserve(kSamples + 1);
    for (std::size_t index = 0; index <= kSamples; ++index) {
        const double fraction = static_cast<double>(index) / static_cast<double>(kSamples);
        points.push_back(offsetPoint(spline, distance,
                                     spline.first + ((spline.last - spline.first) * fraction)));
    }
    std::vector<Crossing> crossings;
    for (std::size_t first = 0; first + 1 < kSamples; ++first) {
        for (std::size_t second = first + 2; second + 1 < kSamples; ++second) {
            const auto intersection = segmentIntersection(points[first], points[first + 1],
                                                          points[second], points[second + 1]);
            if (!intersection) {
                continue;
            }
            const double step = (spline.last - spline.first) / static_cast<double>(kSamples);
            Crossing crossing{
                spline.first + (static_cast<double>(first) + intersection->first) * step,
                spline.first + (static_cast<double>(second) + intersection->second) * step};
            crossing = refineCrossing(spline, distance, crossing);
            if (crossings.empty() || std::fabs(crossing.first - crossings.back().first) > step) {
                crossings.push_back(crossing);
            }
        }
    }
    return crossings;
}

Result<SplineOffset> approximate(const ApproximatedCurve& curve, double tolerance) {
    const auto result = detail::approximateWithCubics(curve, tolerance, kMaxOffsetControlPoints);
    if (result.outcome != detail::CubicApproximationOutcome::done) {
        return SplineOffset{OffsetOutcome::failed, {}};
    }
    return SplineOffset{OffsetOutcome::done, {result.spline}};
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
            stretches.begin(), stretches.end(),
            [](const Stretch& a, const Stretch& b) { return a.containsStart < b.containsStart; });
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
            result.pieces.push_back(std::move(piece.value().pieces.front()));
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
    const auto crossings = offsetCrossings(meaning.value(), distance);
    if (crossings.empty()) {
        return approximate(splineCurve(meaning.value(), distance), tolerance);
    }

    SplineOffset result{OffsetOutcome::done, {}};
    double first = meaning.value().first;
    for (const auto& crossing : crossings) {
        if (crossing.first > first) {
            auto piece = approximate(splineCurve(meaning.value(), distance, first, crossing.first),
                                     tolerance);
            if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
                return SplineOffset{OffsetOutcome::failed, {}};
            }
            result.pieces.push_back(std::move(piece.value().pieces.front()));
        }
        first = crossing.second;
    }
    if (first < meaning.value().last) {
        auto piece = approximate(
            splineCurve(meaning.value(), distance, first, meaning.value().last), tolerance);
        if (!piece.hasValue() || piece.value().outcome != OffsetOutcome::done) {
            return SplineOffset{OffsetOutcome::failed, {}};
        }
        result.pieces.push_back(std::move(piece.value().pieces.front()));
    }
    return result;
}

}  // namespace solid_space::geom2d

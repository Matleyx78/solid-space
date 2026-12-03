// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "ellipse_meaning.hpp"
#include "solid_space/geom2d/arc_length.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace solid_space::geom2d {
namespace {

struct EllipseData {
    double semiMajor;
    double semiMinor;
    double start;
    double sweep;
    bool whole;
};

std::optional<Diagnosis> checkDistance(double distance) {
    if (!std::isfinite(distance)) {
        return Diagnosis{DiagnosisCode::invalidValue, 1, "the distance is NaN or infinite"};
    }
    if (std::fabs(distance) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 1,
                         "the distance is beyond robust::kMaxCoordinate"};
    }
    return std::nullopt;
}

std::optional<Diagnosis> readEllipseData(const Ellipse& ellipse, EllipseData& result) {
    const auto meaning = detail::checkedEllipse(ellipse, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    const auto& arc = meaning.value().unitArc;
    const double start =
        robust::atan2(arc.startDirection.y.toDouble(), arc.startDirection.x.toDouble());
    const bool whole = arc.span == detail::ArcSpan::whole;
    double sweep = kFullTurn;
    if (!whole) {
        const double startX = arc.startDirection.x.toDouble();
        const double startY = arc.startDirection.y.toDouble();
        const double endX = arc.endDirection.x.toDouble();
        const double endY = arc.endDirection.y.toDouble();
        sweep = robust::atan2(startX * endY - startY * endX, startX * endX + startY * endY);
        if (sweep <= 0.0) {
            sweep += kFullTurn;
        }
    }
    const double semiMajor = robust::hypot(ellipse.majorAxis.x, ellipse.majorAxis.y);
    result = EllipseData{semiMajor, ellipse.ratio * semiMajor, start, sweep, whole};
    return std::nullopt;
}

double speed(const EllipseData& data, double parameter) {
    const auto [sine, cosine] = robust::sinCos(parameter);
    return robust::hypot(data.semiMajor * sine, data.semiMinor * cosine);
}

double simpson(const EllipseData& data, double from, double to) {
    const double middle = (from + to) * 0.5;
    return (to - from) * (speed(data, from) + 4.0 * speed(data, middle) + speed(data, to)) / 6.0;
}

double integrateInterval(const EllipseData& data, double from, double to, double tolerance) {
    if (from == to) {
        return 0.0;
    }

    struct Interval {
        double from;
        double to;
        double estimate;
        double tolerance;
    };

    std::vector<Interval> pending;
    pending.reserve(64);
    pending.push_back({from, to, simpson(data, from, to), tolerance});
    double result = 0.0;
    while (!pending.empty()) {
        const Interval interval = pending.back();
        pending.pop_back();
        const double middle = (interval.from + interval.to) * 0.5;
        const double left = simpson(data, interval.from, middle);
        const double right = simpson(data, middle, interval.to);
        const double refined = left + right;
        const double correction = (refined - interval.estimate) / 15.0;
        if (std::fabs(correction) <= interval.tolerance || middle == interval.from ||
            middle == interval.to) {
            result += refined + correction;
        } else {
            const double childTolerance = interval.tolerance * 0.5;
            pending.push_back({middle, interval.to, right, childTolerance});
            pending.push_back({interval.from, middle, left, childTolerance});
        }
    }
    return result;
}

double integrate(const EllipseData& data, double from, double to) {
    if (from == to) {
        return 0.0;
    }
    // Split at every vertex: on each resulting interval the speed is smooth
    // in its interior, including for arbitrarily small positive ratios. The
    // accumulated Simpson corrections are limited to 2^-46*a, sixteen times
    // below the public length allowance for one integration.
    constexpr double kToleranceFactor = 0x1p-46;
    std::vector<double> cuts{from};
    const int firstVertexIndex = static_cast<int>(std::floor(from / kQuarterTurn));
    for (int index = firstVertexIndex; index <= firstVertexIndex + 5; ++index) {
        const double vertex = static_cast<double>(index) * kQuarterTurn;
        if (vertex > from) {
            if (vertex >= to) {
                break;
            }
            cuts.push_back(vertex);
        }
    }
    cuts.push_back(to);

    const double tolerance = kToleranceFactor * data.semiMajor;
    double result = 0.0;
    for (std::size_t index = 1; index < cuts.size(); ++index) {
        result += integrateInterval(data, cuts[index - 1], cuts[index],
                                    tolerance * (cuts[index] - cuts[index - 1]) / (to - from));
    }
    return result;
}

double wrapParameter(double parameter) {
    while (parameter < 0.0) {
        parameter += kFullTurn;
    }
    while (parameter >= kFullTurn) {
        parameter -= kFullTurn;
    }
    return parameter;
}

double parameterAtLength(const EllipseData& data, double distance, double perimeter) {
    double remainder = distance - std::floor(distance / perimeter) * perimeter;
    if (remainder < 0.0) {
        remainder += perimeter;
    }
    if (remainder >= perimeter) {
        remainder -= perimeter;
    }
    double low = 0.0;
    double high = kFullTurn;
    for (int iteration = 0; iteration < 48; ++iteration) {
        const double middle = (low + high) * 0.5;
        if (integrate(data, data.start, data.start + middle) < remainder) {
            low = middle;
        } else {
            high = middle;
        }
    }
    return wrapParameter(data.start + (low + high) * 0.5);
}

double wrapDistance(double distance, double perimeter) {
    double result = distance - std::floor(distance / perimeter) * perimeter;
    if (result < 0.0) {
        result += perimeter;
    }
    if (result >= perimeter) {
        result -= perimeter;
    }
    return result;
}

}  // namespace

Result<double> length(const Ellipse& ellipse) {
    EllipseData data{};
    if (const auto diagnosis = readEllipseData(ellipse, data)) {
        return *diagnosis;
    }
    return integrate(data, data.start, data.start + data.sweep);
}

Result<EllipseStation> pointAtDistance(const Ellipse& ellipse, MeasuredFrom from, double distance) {
    EllipseData value{};
    if (const auto diagnosis = readEllipseData(ellipse, value)) {
        return *diagnosis;
    }
    if (const auto diagnosis = checkDistance(distance)) {
        return *diagnosis;
    }
    const double arcLength = integrate(value, value.start, value.start + value.sweep);
    const double perimeter = integrate(value, value.start, value.start + kFullTurn);
    const double fromStart = from == MeasuredFrom::start ? distance : arcLength - distance;
    const double parameter = parameterAtLength(value, fromStart, perimeter);
    const auto [sine, cosine] = robust::sinCos(parameter);
    const Point2 minor{-ellipse.ratio * ellipse.majorAxis.y, ellipse.ratio * ellipse.majorAxis.x};
    const Point2 point{ellipse.center.x + cosine * ellipse.majorAxis.x + sine * minor.x,
                       ellipse.center.y + cosine * ellipse.majorAxis.y + sine * minor.y};

    Location location = Location::inside;
    if (!value.whole) {
        const double onCarrier = wrapDistance(fromStart, perimeter);
        if (onCarrier == 0.0) {
            location = Location::atStart;
        } else if (onCarrier == arcLength) {
            location = Location::atEnd;
        } else if (onCarrier > arcLength) {
            location = Location::afterEnd;
        }
    }
    return EllipseStation{point, parameter, location};
}

Result<double> area(const Ellipse& ellipse) {
    EllipseData value{};
    if (const auto diagnosis = readEllipseData(ellipse, value)) {
        return *diagnosis;
    }
    if (value.whole) {
        return 0.5 * kFullTurn * value.semiMajor * value.semiMinor;
    }
    // Affine maps multiply the unit-circle segment area by det(F) = a*b.
    return 0.5 * value.semiMajor * value.semiMinor *
           (value.sweep - robust::sinCos(value.sweep).sine);
}

}  // namespace solid_space::geom2d

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/spline_fit.hpp"

#include <cmath>
#include <set>

namespace solid_space::geom2d {

Result<Polyline> toPolyline(const Spline& spline, int precision) {
    const auto box = bounds(spline);
    if (!box.hasValue()) {
        return box.diagnosis();
    }
    if (precision < 0 || precision > 99) {
        return Diagnosis{DiagnosisCode::invalidValue, 1, "precision is outside 0..99"};
    }
    const double diagonal =
        std::hypot(box.value().max.x - box.value().min.x, box.value().max.y - box.value().min.y);
    const double tolerance =
        0.004 * diagonal * std::pow(10.0, -static_cast<double>(precision) / 21.0);
    const auto p = static_cast<std::size_t>(spline.degree);
    const double first = spline.knots[p];
    const double last = spline.knots[spline.controlPoints.size()];
    std::set<double> parameters;
    for (const double knot : spline.knots) {
        if (knot >= first && knot <= last) {
            parameters.insert(knot);
        }
    }
    for (int pass = 0; pass < 14; ++pass) {
        bool changed = false;
        const std::vector<double> current(parameters.begin(), parameters.end());
        for (std::size_t i = 1; i < current.size(); ++i) {
            const double a = current[i - 1];
            const double b = current[i];
            const double middle = a + 0.5 * (b - a);
            if (middle == a || middle == b) {
                continue;
            }
            const auto pa = pointAt(spline, a);
            const auto pb = pointAt(spline, b);
            const auto pm = pointAt(spline, middle);
            if (!pa.hasValue()) {
                return pa.diagnosis();
            }
            if (!pb.hasValue()) {
                return pb.diagnosis();
            }
            if (!pm.hasValue()) {
                return pm.diagnosis();
            }
            const double dx = pb.value().x - pa.value().x;
            const double dy = pb.value().y - pa.value().y;
            const double length = std::hypot(dx, dy);
            const double distance =
                length == 0.0 ? std::hypot(pm.value().x - pa.value().x, pm.value().y - pa.value().y)
                              : std::fabs(dx * (pa.value().y - pm.value().y) -
                                          (pa.value().x - pm.value().x) * dy) /
                                    length;
            if (distance > tolerance) {
                parameters.insert(middle);
                changed = true;
            }
        }
        if (!changed) {
            break;
        }
    }
    Polyline result;
    for (const double parameter : parameters) {
        const auto point = pointAt(spline, parameter);
        if (!point.hasValue()) {
            return point.diagnosis();
        }
        result.vertices.push_back({point.value(), 0.0});
    }
    const auto closed = isClosed(spline);
    if (!closed.hasValue()) {
        return closed.diagnosis();
    }
    result.closed = closed.value();
    if (result.closed && result.vertices.size() > 1) {
        result.vertices.pop_back();
    }
    return result;
}

}  // namespace solid_space::geom2d

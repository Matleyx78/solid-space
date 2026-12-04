// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The ends and the point of a spline (spline.hpp; stage 0.4, package PS2):
// the parts of spline_meaning.hpp and nothing else.

#include "solid_space/geom2d/spline.hpp"

#include "spline_meaning.hpp"

namespace solid_space::geom2d {

Result<double> magnitude(const Spline& spline) {
    if (auto diagnosis = detail::checkSplineData(spline, 0)) {
        return *diagnosis;
    }
    return detail::splineMagnitude(spline);
}

Result<bool> isClosed(const Spline& spline) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    return meaning.value().closed;
}

Result<Endpoints> endpoints(const Spline& spline) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    return Endpoints{meaning.value().start.rounded, meaning.value().end.rounded};
}

Result<Point2> pointAt(const Spline& spline, double parameter) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    if (auto diagnosis = detail::checkParameter(meaning.value(), parameter, 1)) {
        return *diagnosis;
    }
    return detail::roundedPointAt(meaning.value(), parameter);
}

}  // namespace solid_space::geom2d

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "ellipse_meaning.hpp"
#include "exact/quadratic.hpp"
#include "solid_space/geom2d/any_curve.hpp"

#include <algorithm>

namespace solid_space::geom2d {
namespace {

using detail::ExactVector;
using exact::Dyadic;

Dyadic squared(const Dyadic& value) {
    return value * value;
}

Dyadic normSquared(const ExactVector& value) {
    return squared(value.x) + squared(value.y);
}

bool atMost(const Dyadic& first, const Dyadic& second) {
    return exact::compare(first, second) != robust::Sign::positive;
}

bool vectorsNear(const ExactVector& first, const ExactVector& second, const Dyadic& limit) {
    return atMost(normSquared({first.x - second.x, first.y - second.y}), squared(limit));
}

bool lengthsNear(const ExactVector& first, const ExactVector& second, const Dyadic& limit) {
    const auto a = normSquared(first);
    const auto b = normSquared(second);
    return exact::signOf(a + b - squared(limit), Dyadic(-2.0), a * b) != robust::Sign::positive;
}

}  // namespace

Result<bool> onSameEllipse(const Ellipse& first, const Ellipse& second,
                           const robust::TolerancePolicy& policy) {
    const auto a = detail::checkedEllipse(first, 0);
    if (!a.hasValue()) {
        return a.diagnosis();
    }
    const auto b = detail::checkedEllipse(second, 1);
    if (!b.hasValue()) {
        return b.diagnosis();
    }
    const auto epsilon =
        Dyadic(policy.epsilon(std::max(detail::anyMagnitude(first), detail::anyMagnitude(second))));
    const auto& x = a.value().support;
    const auto& y = b.value().support;
    if (!vectorsNear(x.center, y.center, epsilon)) {
        return false;
    }
    const bool same =
        vectorsNear(x.major, y.major, epsilon) && vectorsNear(x.minor, y.minor, epsilon);
    const bool reversed =
        vectorsNear({x.major.x + y.major.x, x.major.y + y.major.y}, {}, epsilon) &&
        vectorsNear({x.minor.x + y.minor.x, x.minor.y + y.minor.y}, {}, epsilon);
    const bool circular = lengthsNear(x.major, x.minor, epsilon) &&
                          lengthsNear(y.major, y.minor, epsilon) &&
                          lengthsNear(x.major, y.major, epsilon);
    return same || reversed || circular;
}

}  // namespace solid_space::geom2d

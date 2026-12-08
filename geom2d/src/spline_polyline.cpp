// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "bernstein.hpp"
#include "solid_space/geom2d/spline_fit.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace solid_space::geom2d {
namespace {

constexpr std::array<double, 100> kPrecisionFactors{
    0x1.0000000000000p+0, 0x1.cad43d144f2e7p-1, 0x1.9b2e0d40f1c40p-1, 0x1.707aa3f9e1202p-1,
    // This correctly rounded table entry merely resembles inv_sqrt3.
    0x1.4a36736ba6290p-1, 0x1.27eb972fac27ap-1,  // NOLINT(modernize-use-std-numbers)
    0x1.093069178d379p-1, 0x1.db4c7760bcff3p-2, 0x1.a9f06d266dd5ap-2, 0x1.7db4a2009c6e3p-2,
    0x1.5610cf3ec992bp-2, 0x1.328ad5278c8f6p-2, 0x1.12b542ba56564p-2, 0x1.ec5c09079ccd2p-3,
    0x1.b93a6cec0b3b2p-3, 0x1.8b682a4336476p-3, 0x1.6258161b37a38p-3, 0x1.3d8bae850cea2p-3,
    0x1.1c9194d504805p-3, 0x1.fe0860b99e503p-4, 0x1.c910ead65233dp-4, 0x1.999999999999ap-4,
    0x1.6f1030dd0c252p-4, 0x1.48f1a433f49ccp-4, 0x1.26c8832e4db35p-4, 0x1.082b8f8951ba6p-4,
    0x1.d978f1e5e03f6p-5, 0x1.a84d74f27b8bfp-5, 0x1.7c3d2c4d63ff6p-5, 0x1.54c05751f177bp-5,
    0x1.315d4e66e38b5p-5, 0x1.11a70c323adbbp-5, 0x1.ea77bb727a7f2p-6, 0x1.b7886ac3bd56dp-6,
    0x1.89e33a6c7d70fp-6, 0x1.60fb8a566f626p-6, 0x1.3c53550291d2dp-6, 0x1.1b79ab48f94fap-6,
    0x1.fc12b0d4e1769p-7, 0x1.c74f548807339p-7, 0x1.9806b3c7b1d9ep-7, 0x1.6da722450e8fdp-7,
    0x1.47ae147ae147bp-7, 0x1.25a68d7da3511p-7, 0x1.0727b68ff6e3cp-7, 0x1.d7a7384a15ebcp-8,
    0x1.a6ac18dbb5f6cp-8, 0x1.7ac727eb19cc5p-8, 0x1.53712a5b9609cp-8, 0x1.3030f03de998fp-8,
    0x1.1099df74c12c9p-8, 0x1.e8954a3e38df2p-9, 0x1.b5d81383915f8p-9, 0x1.885fc92861ff5p-9,
    0x1.5fa0556964454p-9, 0x1.3b1c2ebd31272p-9, 0x1.1a62d511f2b54p-9, 0x1.fa1eee6a82eaap-10,
    0x1.c58f7874c218fp-10, 0x1.96755a43e7924p-10, 0x1.6c3f76d338f61p-10, 0x1.466bc30627e18p-10,
    0x1.2485b5040ba62p-10, 0x1.0624dd2f1a9fcp-10, 0x1.d5d748c9054e8p-11, 0x1.a50c574cbe394p-11,
    0x1.7952936e77efdp-11, 0x1.522347162b2bdp-11, 0x1.2f05b988e1704p-11, 0x1.0f8dbb7c7807dp-11,
    0x1.e6b4b396428e5p-12, 0x1.b42965879b7a8p-12, 0x1.86ddd4fe93e5bp-12, 0x1.5e467602dab2dp-12,
    0x1.39e63a86b4cc4p-12, 0x1.194d11211d043p-12, 0x1.f82d17951b71dp-13, 0x1.c3d154e984554p-13,
    0x1.94e58b8868bbbp-13, 0x1.6ad92d2a34e0cp-13, 0x1.452aae9cb941dp-13, 0x1.2365f8a8fa5e7p-13,
    0x1.0523026b531adp-13, 0x1.d40921a012a36p-14, 0x1.a36e2eb1c432dp-14, 0x1.77df6d6d9dd86p-14,
    0x1.50d6ac3d64fb0p-14, 0x1.2ddba9252cbf8p-14, 0x1.0e829f44ef564p-14, 0x1.e4d5f5a7cf1a0p-15,
    0x1.b27c5f2d8cd94p-15, 0x1.855d5c78353f1p-15, 0x1.5cedead2e2c80p-15, 0x1.38b177320feaap-15,
    0x1.18385e68aef57p-15, 0x1.f63d2a712146cp-16, 0x1.c214e834fb3a7p-16, 0x1.93574610e2c1ep-16,
    0x1.697443ee03770p-16, 0x1.43ead606ba2fcp-16};

detail::BernsteinPolynomial polynomial(double start, double end,
                                       const std::vector<exact::Interval>& coefficients) {
    return {start, end, coefficients};
}

double largestDistance(const detail::SplineMeaning& meaning, const Spline& spline, double a,
                       double b) {
    const auto pa = pointAt(spline, a).value();
    const auto pb = pointAt(spline, b).value();
    const double dx = pb.x - pa.x;
    const double dy = pb.y - pa.y;
    const double length = robust::hypot(dx, dy);
    double largest = 0.0;
    for (const auto& span : meaning.spans) {
        if (span.end <= a || span.start >= b) {
            continue;
        }
        std::vector<exact::Interval> xs;
        std::vector<exact::Interval> ys;
        std::vector<exact::Interval> ws;
        xs.reserve(span.points.size());
        ys.reserve(span.points.size());
        ws.reserve(span.points.size());
        for (const auto& point : span.points) {
            xs.push_back(point.x);
            ys.push_back(point.y);
            ws.push_back(point.w);
        }
        auto x = polynomial(span.start, span.end, xs);
        auto y = polynomial(span.start, span.end, ys);
        auto w = polynomial(span.start, span.end, ws);
        const double lo = std::max(a, span.start);
        const double hi = std::min(b, span.end);
        x = detail::restricted(x, lo, hi);
        y = detail::restricted(y, lo, hi);
        w = detail::restricted(w, lo, hi);
        const exact::Interval px(pa.x);
        const exact::Interval py(pa.y);
        const exact::Interval ix(dx);
        const exact::Interval iy(dy);
        const auto fromStartX = x - px * w;
        const auto fromStartY = y - py * w;
        const auto numerator = ix * fromStartY - iy * fromStartX;
        const auto stationary =
            detail::derivative(numerator) * w - numerator * detail::derivative(w);
        const auto velocityX = detail::derivative(x) * w - x * detail::derivative(w);
        const auto velocityY = detail::derivative(y) * w - y * detail::derivative(w);
        const auto startStationary = fromStartX * velocityX + fromStartY * velocityY;
        const auto fromEndX = x - exact::Interval(pb.x) * w;
        const auto fromEndY = y - exact::Interval(pb.y) * w;
        const auto endStationary = fromEndX * velocityX + fromEndY * velocityY;
        std::vector<double> candidates{lo, hi};
        for (const auto* condition : {&stationary, &startStationary, &endStationary}) {
            for (const auto& root : detail::roots(*condition, 0.0)) {
                const auto narrow = detail::narrowed(*condition, root, (hi - lo) * 0x1p-40);
                candidates.push_back(narrow.lower);
                candidates.push_back(narrow.lower + 0.5 * (narrow.upper - narrow.lower));
                candidates.push_back(narrow.upper);
            }
        }
        for (const double parameter : candidates) {
            const auto point = pointAt(spline, parameter).value();
            const double squared = length * length;
            const double along =
                squared == 0.0
                    ? 0.0
                    : std::clamp(((point.x - pa.x) * dx + (point.y - pa.y) * dy) / squared, 0.0,
                                 1.0);
            const double distance =
                robust::hypot(point.x - (pa.x + along * dx), point.y - (pa.y + along * dy));
            largest = std::max(largest, distance);
        }
    }
    return largest;
}

}  // namespace

Result<Polyline> toPolyline(const Spline& spline, int precision) {
    const auto box = bounds(spline);
    if (!box.hasValue()) {
        return box.diagnosis();
    }
    if (precision < 0 || precision > 99) {
        return Diagnosis{DiagnosisCode::invalidValue, 1, "precision is outside 0..99"};
    }
    const double diagonal =
        robust::hypot(box.value().max.x - box.value().min.x, box.value().max.y - box.value().min.y);
    const double tolerance =
        0.004 * diagonal * kPrecisionFactors.at(static_cast<std::size_t>(precision));
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    const auto p = static_cast<std::size_t>(spline.degree);
    const double first = spline.knots[p];
    const double last = spline.knots[spline.controlPoints.size()];
    std::set<double> parameters;
    for (const double knot : spline.knots) {
        if (knot >= first && knot <= last) {
            parameters.insert(knot);
        }
    }
    for (;;) {
        bool changed = false;
        const std::vector<double> current(parameters.begin(), parameters.end());
        for (std::size_t i = 1; i < current.size(); ++i) {
            const double a = current[i - 1];
            const double b = current[i];
            const double middle = a + 0.5 * (b - a);
            if (middle == a || middle == b) {
                continue;
            }
            if (largestDistance(meaning.value(), spline, a, b) > tolerance * (1.0 - 1e-12)) {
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

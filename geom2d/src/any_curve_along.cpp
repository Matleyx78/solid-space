// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "carriers.hpp"
#include "solid_space/geom2d/any_curve.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d {
namespace {

struct PendingCut {
    AnyCut cut;
    detail::ExactCommonPoint exact;
    double band = 0.0;
    double order = 0.0;
};

double orderOnHost(const AnyCurve& host, const AnyPosition& position) {
    if (const auto* ellipse = std::get_if<Ellipse>(&host)) {
        double value = position.parameter - detail::reducedParameter(ellipse->startParameter);
        if (value < 0.0) {
            value += kFullTurn;
        }
        return value;
    }
    return position.parameter;
}

bool sameDouble(double first, double second) {
    return std::bit_cast<std::uint64_t>(first) == std::bit_cast<std::uint64_t>(second);
}

bool sameExact(const PendingCut& first, const PendingCut& second, const AnyCurve& host) {
    const auto* a = std::get_if<detail::ExactPoint>(&first.exact);
    const auto* b = std::get_if<detail::ExactPoint>(&second.exact);
    if (a != nullptr && b != nullptr) {
        return detail::samePoint(*a, *b);
    }
    const auto* rootA = std::get_if<detail::EllipseRoot>(&first.exact);
    const auto* rootB = std::get_if<detail::EllipseRoot>(&second.exact);
    if (std::holds_alternative<Ellipse>(host) && rootA != nullptr && rootB != nullptr &&
        rootA->input == 0 && rootB->input == 0) {
        return exact::compare(rootA->parameter, rootB->parameter) == robust::Sign::zero;
    }
    return sameDouble(first.cut.point.x, second.cut.point.x) &&
           sameDouble(first.cut.point.y, second.cut.point.y);
}

bool sameSplinePassage(const PendingCut& first, const PendingCut& second) {
    const double coordinate =
        std::max({std::fabs(first.cut.point.x), std::fabs(first.cut.point.y),
                  std::fabs(second.cut.point.x), std::fabs(second.cut.point.y)});
    const double band = 2.0 * std::max({first.band, second.band, kRelativeSplineBand * coordinate});
    const double dx = first.cut.point.x - second.cut.point.x;
    const double dy = first.cut.point.y - second.cut.point.y;
    if (std::hypot(dx, dy) > band) {
        return false;
    }
    const double parameterScale = std::max(
        {1.0, std::fabs(first.cut.onHost.parameter), std::fabs(second.cut.onHost.parameter)});
    return std::fabs(first.cut.onHost.parameter - second.cut.onHost.parameter) <=
           2.0 * kRelativeNearestError * parameterScale;
}

bool before(const PendingCut& first, const PendingCut& second) {
    if (first.cut.onHost.location != second.cut.onHost.location) {
        return first.cut.onHost.location < second.cut.onHost.location;
    }
    return first.order < second.order;
}

bool before(const AnyCutterOverlap& first, const AnyCutterOverlap& second, const AnyCurve& host) {
    const auto& a = first.overlap.from.onFirst;
    const auto& b = second.overlap.from.onFirst;
    if (a.location != b.location) {
        return a.location < b.location;
    }
    const double ao = orderOnHost(host, a);
    const double bo = orderOnHost(host, b);
    return ao < bo || (ao == bo && first.cutter < second.cutter);
}

}  // namespace

AnyCurve toAnyCurve(const Curve& curve) {
    return std::visit([](const auto& value) -> AnyCurve { return value; }, curve);
}

Result<AnyHostIntersections> intersectAlong(const AnyCurve& host, Extension hostExtension,
                                            std::span<const AnyCurve> cutters,
                                            Extension cutterExtension) {
    if (const auto diagnosis = detail::checkAnyCurve(host, 0)) {
        return *diagnosis;
    }

    AnyHostIntersections result;
    std::vector<PendingCut> pending;
    const bool splineHost = std::holds_alternative<Spline>(host);
    for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
        auto pair = detail::intersectPair(host, hostExtension, cutters[cutter], cutterExtension);
        if (!pair.hasValue()) {
            auto diagnosis = pair.diagnosis();
            diagnosis.input = cutter + 1;
            result.skipped.push_back({cutter, std::move(diagnosis)});
            continue;
        }
        const auto& value = pair.value();
        result.omittedBeyondDomain += value.intersections.omittedBeyondDomain;
        for (std::size_t point = 0; point < value.intersections.points.size(); ++point) {
            const auto& found = value.intersections.points[point];
            PendingCut item;
            item.cut.point = found.point;
            item.cut.onHost = found.onFirst;
            item.cut.cutters.push_back({cutter, found.contact, found.onSecond});
            if (value.exact) {
                item.exact = value.exactPoints[point];
            }
            item.band = value.band;
            item.order = orderOnHost(host, found.onFirst);
            pending.push_back(std::move(item));
        }
        for (const auto& overlap : value.intersections.overlaps) {
            result.overlaps.push_back({cutter, overlap});
        }
    }

    std::stable_sort(pending.begin(), pending.end(),
                     [](const PendingCut& a, const PendingCut& b) { return before(a, b); });
    std::vector<PendingCut> representatives;
    for (auto& item : pending) {
        std::size_t match = representatives.size();
        for (std::size_t i = 0; i < representatives.size(); ++i) {
            if (representatives[i].cut.onHost.location != item.cut.onHost.location) {
                continue;
            }
            const bool banded = splineHost || representatives[i].band != 0.0 || item.band != 0.0;
            if ((!banded && sameExact(representatives[i], item, host)) ||
                (banded && sameSplinePassage(representatives[i], item))) {
                match = i;
                break;
            }
        }
        if (match == representatives.size()) {
            representatives.push_back(item);
            result.cuts.push_back(std::move(item.cut));
        } else {
            result.cuts[match].cutters.push_back(item.cut.cutters.front());
        }
    }
    std::stable_sort(result.overlaps.begin(), result.overlaps.end(),
                     [&host](const auto& a, const auto& b) { return before(a, b, host); });
    return result;
}

}  // namespace solid_space::geom2d

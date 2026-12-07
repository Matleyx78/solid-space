// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "free_offset_pair.hpp"

#include "curve_pair.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

CurveEnclosure enclosureOf(const OffsetPairEnclosure& value) {
    return {{value.x, value.y}, {value.dx, value.dy}};
}

OffsetPairBox boxOf(const ParameterBox& box) {
    return {box.first.lower, box.first.upper, box.second.lower, box.second.upper};
}

OffsetPairKind kindOf(PairOutcomeKind kind) {
    switch (kind) {
        case PairOutcomeKind::crossing:
            return OffsetPairKind::crossing;
        case PairOutcomeKind::nearZone:
            return OffsetPairKind::nearZone;
        case PairOutcomeKind::nearStretch:
            return OffsetPairKind::nearStretch;
        case PairOutcomeKind::unresolved:
            return OffsetPairKind::unresolved;
    }
    return OffsetPairKind::unresolved;
}

OffsetPairReason reasonOf(UnresolvedReason reason) {
    switch (reason) {
        case UnresolvedReason::none:
            return OffsetPairReason::none;
        case UnresolvedReason::indivisibleParameters:
            return OffsetPairReason::indivisibleParameters;
        case UnresolvedReason::infiniteEnvelope:
            return OffsetPairReason::infiniteEnvelope;
    }
    return OffsetPairReason::none;
}

}  // namespace

std::vector<OffsetPairOutcome> solveOffsetPair(const OffsetPairCurve& raw, double delta) {
    PairCurve curve;
    curve.start = curve.lowerLimit = raw.first;
    curve.end = curve.upperLimit = raw.last;
    curve.breaks = raw.breaks;
    curve.enclose = [&raw](ParameterRange range) {
        return enclosureOf(raw.enclose(range.lower, range.upper));
    };
    curve.evaluate = [&raw](double u) {
        return enclosureOf(raw.evaluate(u));
    };
    auto ranges = raw.ranges;
    if (ranges.empty()) {
        ranges.emplace_back(raw.first, raw.last);
    }
    const auto restricted = [&curve](double first, double last) {
        PairCurve piece = curve;
        piece.start = piece.lowerLimit = first;
        piece.end = piece.upperLimit = last;
        std::erase_if(piece.breaks, [first, last](double u) { return u <= first || u >= last; });
        return piece;
    };
    std::vector<PairOutcome> outcomes;
    for (std::size_t first = 0; first < ranges.size(); ++first) {
        const auto a = restricted(ranges[first].first, ranges[first].second);
        for (std::size_t second = first; second < ranges.size(); ++second) {
            const auto b = restricted(ranges[second].first, ranges[second].second);
            auto found = solveCurvePair(a, b, {delta, delta, first == second});
            outcomes.insert(outcomes.end(), found.begin(), found.end());
        }
    }
    std::vector<OffsetPairOutcome> result;
    result.reserve(outcomes.size());
    for (const auto& outcome : outcomes) {
        OffsetPairOutcome value;
        value.kind = kindOf(outcome.kind);
        value.box = boxOf(outcome.box);
        value.last = boxOf(outcome.last);
        value.reason = reasonOf(outcome.reason);
        for (const auto& zone : outcome.zones) {
            value.zones.push_back(boxOf(zone));
        }
        result.push_back(std::move(value));
    }
    return result;
}

}  // namespace solid_space::geom2d::detail

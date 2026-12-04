// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// intersect() of any_curve.hpp (stage 0.4, package PS8; ADR 0021): the result
// of intersectPair() (any_pairs.hpp), which checks the two inputs in order and
// sends each pair to its way (any_pairs.cpp, spline_pairs.cpp).
//
// Here too solvePaths() of any_pairs.hpp: solveCurvePair() of curve_pair.hpp
// (PS4) on the neutral types of any_pairs.hpp, for spline_pairs.cpp, which
// cannot include curve_pair.hpp with spline_meaning.hpp (both declare
// IntervalPoint). The data are copied as they are.

#include "solid_space/geom2d/any_curve.hpp"

#include "any_pairs.hpp"
#include "curve_pair.hpp"

#include <utility>
#include <vector>

namespace solid_space::geom2d {

namespace detail {
namespace {

PathBox pathBox(const ParameterBox& box) {
    return PathBox{box.first.lower, box.first.upper, box.second.lower, box.second.upper};
}

PathOutcomeKind pathKind(PairOutcomeKind kind) {
    switch (kind) {
        case PairOutcomeKind::crossing:
            return PathOutcomeKind::crossing;
        case PairOutcomeKind::nearZone:
            return PathOutcomeKind::nearZone;
        case PairOutcomeKind::nearStretch:
            return PathOutcomeKind::nearStretch;
        case PairOutcomeKind::unresolved:
            return PathOutcomeKind::unresolved;
    }
    return PathOutcomeKind::unresolved;
}

CurveEnclosure enclosureOf(const PathEnclosure& enclosure) {
    return CurveEnclosure{IntervalPoint{enclosure.x, enclosure.y},
                          IntervalPoint{enclosure.dx, enclosure.dy}};
}

PairCurve pairCurve(const PathCurve& curve) {
    PairCurve result;
    result.start = curve.start;
    result.end = curve.end;
    result.breaks = curve.breaks;
    result.lowerLimit = curve.lowerLimit;
    result.upperLimit = curve.upperLimit;
    result.enclose = [&curve](ParameterRange range) {
        return enclosureOf(curve.enclose(range.lower, range.upper));
    };
    result.evaluate = [&curve](double parameter) {
        return enclosureOf(curve.evaluate(parameter));
    };
    return result;
}

}  // namespace

std::vector<PathOutcome> solvePaths(const PathCurve& first, const PathCurve& second,
                                    double threshold, double minimumStretch) {
    CurvePairOptions options;
    options.threshold = threshold;
    options.minimumStretch = minimumStretch;
    const auto outcomes = solveCurvePair(pairCurve(first), pairCurve(second), options);
    std::vector<PathOutcome> result;
    result.reserve(outcomes.size());
    for (const auto& outcome : outcomes) {
        PathOutcome path;
        path.kind = pathKind(outcome.kind);
        path.box = pathBox(outcome.box);
        for (const auto& zone : outcome.zones) {
            path.zones.push_back(pathBox(zone));
        }
        path.group = outcome.group;
        result.push_back(std::move(path));
    }
    return result;
}

}  // namespace detail

Result<AnyIntersections> intersect(const AnyCurve& first, Extension firstExtension,
                                   const AnyCurve& second, Extension secondExtension) {
    auto pair = detail::intersectPair(first, firstExtension, second, secondExtension);
    if (!pair.hasValue()) {
        return pair.diagnosis();
    }
    return pair.value().intersections;
}

}  // namespace solid_space::geom2d

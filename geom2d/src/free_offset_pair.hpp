// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// PS2 and PS4 both declare detail::IntervalPoint. Keep their headers in
// separate translation units and carry PS4's self-intersection outcomes
// unchanged through these neutral types (including unresolved reasons).

#include "exact/interval.hpp"

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {

struct OffsetPairEnclosure {
    exact::Interval x;
    exact::Interval y;
    exact::Interval dx;
    exact::Interval dy;
};

struct OffsetPairCurve {
    double first = 0.0;
    double last = 0.0;
    std::vector<double> breaks;
    std::function<OffsetPairEnclosure(double, double)> enclose;
    std::function<OffsetPairEnclosure(double)> evaluate;
    // Closed parameter ranges still needing a search. Gaps have already
    // been certified removed by offset rule 2. Empty means the full domain.
    std::vector<std::pair<double, double>> ranges;
};

struct OffsetPairBox {
    double firstLower = 0.0;
    double firstUpper = 0.0;
    double secondLower = 0.0;
    double secondUpper = 0.0;
};

enum class OffsetPairKind : std::uint8_t { crossing, nearZone, nearStretch, unresolved };
enum class OffsetPairReason : std::uint8_t { none, indivisibleParameters, infiniteEnvelope };

struct OffsetPairOutcome {
    OffsetPairKind kind = OffsetPairKind::crossing;
    OffsetPairBox box;
    OffsetPairBox last;
    std::vector<OffsetPairBox> zones;
    OffsetPairReason reason = OffsetPairReason::none;
};

// PS4 with sameCurve=true, threshold=minimumStretch=delta; the diagonal is
// excluded by certified injectivity, never by a fixed parameter separation.
[[nodiscard]] std::vector<OffsetPairOutcome> solveOffsetPair(const OffsetPairCurve& raw,
                                                             double delta);

}  // namespace solid_space::geom2d::detail

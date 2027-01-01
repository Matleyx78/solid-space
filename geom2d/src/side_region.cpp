// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The sides of a region and their index (side_region.hpp).

#include "side_region.hpp"

#include "solid_space/robust/point.hpp"
#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <variant>

namespace solid_space::geom2d::detail {

// A box is convex, so its four corners answer for it: orient2d() is exact, and
// needs them within the domain.
bool isApart(const LineMeaning& line, const Box& box) {
    const auto kept = [](double value) {
        return std::clamp(value, -robust::kMaxCoordinate, robust::kMaxCoordinate);
    };
    const Box inside{kept(box.minX), kept(box.minY), kept(box.maxX), kept(box.maxY)};
    const auto at = [&line](double x, double y) {
        return robust::orient2d(line.start, line.end, {x, y});
    };
    const Sign sign = at(inside.minX, inside.minY);
    return sign != Sign::zero && at(inside.maxX, inside.minY) == sign &&
           at(inside.maxX, inside.maxY) == sign && at(inside.minX, inside.maxY) == sign;
}

SideRegion::SideRegion(std::span<const LoopSides> loops) : m_loops(loops) {
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    for (std::size_t loop = 0; loop < loops.size(); ++loop) {
        for (std::size_t side = 0; side < loops[loop].sides.size(); ++side) {
            m_sides.push_back({loop, side});
        }
    }
    m_leaves = std::bit_ceil(std::max(m_sides.size(), std::size_t{1}));
    m_boxes.assign(2 * m_leaves, Box{kInfinity, kInfinity, -kInfinity, -kInfinity});
    m_arcs.resize(m_sides.size());
    for (std::size_t i = 0; i < m_sides.size(); ++i) {
        const LoopSide& current = side(m_sides[i]);
        m_boxes[m_leaves + i] = current.box;
        if (const auto* spline =
                std::get_if<std::shared_ptr<const SplineMeaning>>(&current.carrier)) {
            m_arcs[i] = splineArcs(**spline, current.firstParameter, current.secondParameter);
        }
    }
    for (std::size_t node = m_leaves - 1; node >= 1; --node) {
        m_boxes[node] = boxHull(m_boxes[2 * node], m_boxes[(2 * node) + 1]);
    }
}

}  // namespace solid_space::geom2d::detail

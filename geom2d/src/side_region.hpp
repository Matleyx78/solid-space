// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

// The sides of a region, indexed for many questions. Internal to geom2d:
// nothing here is part of the public contract. Stage 0.5, package PS12; the
// parity along a host (PS14) and at a sample (PS15) ask it which sides matter.
//
// A region is some loops already checked (loop_sides.hpp), taken together with
// the even-odd rule. Every traversal counts: two equal loops, or a stretch run
// twice, are all visited, and cancel (#507).
//
// The index holds the boxes of the sides, which contain all of each side, with
// its gaps and the boxes of its vertices. So a question about the plane (a line,
// a half-line) may leave out a side by its box alone, and nothing is lost: what
// is left out is decided by the caller, who knows what the box answers for.

#include "carriers.hpp"
#include "loop_sides.hpp"
#include "positions.hpp"
#include "spline_arcs.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

/// A side of a region: sides[side] of loop `loop`.
struct SideRef {
    std::size_t loop = 0;
    std::size_t side = 0;

    friend bool operator==(const SideRef&, const SideRef&) = default;
};

/// True when the box lies strictly on one side of the line: nothing in it has
/// height zero over the line, and all of it has the same sign. Exact for the
/// part of the box within robust::kMaxCoordinate, which is what counts: boxes
/// are rounded outwards, and that of a side at the end of the domain goes one
/// double beyond it, but its points do not. Precondition: the ends of the line
/// are distinct and within the domain, and the box has a point in it.
[[nodiscard]] bool isApart(const LineMeaning& line, const Box& box);

/// Some loops, with the arcs of their splines ready. It refers to the loops,
/// which must outlive it and not change.
class SideRegion {
public:
    explicit SideRegion(std::span<const LoopSides> loops);

    [[nodiscard]] std::span<const LoopSides> loops() const { return m_loops; }

    [[nodiscard]] const LoopSide& side(SideRef ref) const {
        return m_loops[ref.loop].sides[ref.side];
    }

    /// Calls visit(SideRef, std::span<const SplineArc>) for the sides whose box
    /// is wanted, in the order of the loops and, in each, of its sides. The
    /// arcs are those of a spline side, in its order, and none for the other
    /// carriers. wanted(const Box&) is also asked about boxes that contain
    /// those of many sides: it must be true for a box that contains a wanted
    /// one.
    template <typename Wanted, typename Visit>
    void visit(Wanted wanted, Visit visit) const {
        std::vector<std::size_t> pending{1};
        while (!pending.empty()) {
            const std::size_t node = pending.back();
            pending.pop_back();
            if (m_boxes[node].minX > m_boxes[node].maxX || !wanted(m_boxes[node])) {
                continue;
            }
            if (node >= m_leaves) {
                visit(m_sides[node - m_leaves],
                      std::span<const SplineArc>(m_arcs[node - m_leaves]));
                continue;
            }
            pending.push_back((2 * node) + 1);
            pending.push_back(2 * node);
        }
    }

private:
    std::span<const LoopSides> m_loops;
    std::vector<SideRef> m_sides;
    // For each of m_sides, the arcs of a spline; none for the other carriers.
    std::vector<std::vector<SplineArc>> m_arcs;
    // A complete binary tree over m_leaves sides (a power of two): node 1 is
    // the root, the children of node k are 2k and 2k + 1, and every node holds
    // the hull of the boxes of its sides; a leaf without a side is empty.
    // Consecutive sides of a loop are close to each other, so a question leaves
    // out most of them at once.
    std::vector<Box> m_boxes;
    std::size_t m_leaves = 1;
};

}  // namespace solid_space::geom2d::detail

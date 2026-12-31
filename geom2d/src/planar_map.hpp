// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

#include <cstddef>
#include <span>
#include <vector>

namespace solid_space::geom2d::detail {

struct PlanarPiece {
    std::size_t from = 0;
    std::size_t to = 0;
};

/// The topology of pieces embedded in the plane, given their rotation order.
/// Each piece p has two darts: 2p from its first vertex to its second, and
/// 2p + 1 in reverse. The two vertices of a piece may coincide.
class PlanarMap {
public:
    PlanarMap() = default;

    /// The size of outgoing is the vertex count, including isolated vertices.
    /// Each endpoint must be a vertex index, and each dart must occur exactly
    /// once, at its tail. Each list must give the outgoing darts in the
    /// counterclockwise order of the embedding.
    PlanarMap(std::vector<PlanarPiece> pieces, std::vector<std::vector<std::size_t>> outgoing);

    [[nodiscard]] std::size_t dartCount() const noexcept { return 2 * m_pieces.size(); }

    [[nodiscard]] static std::size_t pieceOf(std::size_t dart) noexcept { return dart / 2; }

    [[nodiscard]] static std::size_t twin(std::size_t dart) noexcept { return dart ^ 1U; }

    [[nodiscard]] static bool reversed(std::size_t dart) noexcept { return (dart & 1U) != 0; }

    [[nodiscard]] std::size_t tail(std::size_t dart) const;
    [[nodiscard]] std::size_t head(std::size_t dart) const;
    [[nodiscard]] std::span<const std::size_t> around(std::size_t vertex) const;

    /// The next dart along the face on the left: the clockwise predecessor
    /// of the twin at the dart's head.
    [[nodiscard]] std::size_t next(std::size_t dart) const;

    /// A cycle starts at its lowest dart index and follows next(). Cycles
    /// are numbered by their first dart.
    [[nodiscard]] std::size_t cycleCount() const noexcept { return m_cycleStart.size(); }

    [[nodiscard]] std::span<const std::size_t> cycle(std::size_t c) const;
    [[nodiscard]] std::size_t cycleOf(std::size_t dart) const;

    /// Groups contain pieces joined by common vertices. They are numbered
    /// by their lowest piece index. Isolated vertices give no group.
    [[nodiscard]] std::size_t groupCount() const noexcept { return m_groupCount; }

    [[nodiscard]] std::size_t groupOfPiece(std::size_t piece) const;

    /// Omit pieces whose two darts belong to this cycle. Trace the remaining
    /// closed walks in cycle order, starting each at its first dart in the
    /// cycle and following the clockwise predecessor among the remaining
    /// pieces. Split each walk at repeated vertices and return the loops in
    /// closing order. Empty when every piece of the cycle is omitted.
    [[nodiscard]] std::vector<std::vector<std::size_t>> simpleLoops(std::size_t c) const;

private:
    void buildCycles();
    void buildGroups();

    std::vector<PlanarPiece> m_pieces;
    std::vector<std::vector<std::size_t>> m_outgoing;
    std::vector<std::size_t> m_aroundIndex;
    std::vector<std::size_t> m_cycleDarts;
    std::vector<std::size_t> m_cycleStart;
    std::vector<std::size_t> m_cycleOfDart;
    std::vector<std::size_t> m_groupOfPiece;
    std::size_t m_groupCount = 0;
};

}  // namespace solid_space::geom2d::detail

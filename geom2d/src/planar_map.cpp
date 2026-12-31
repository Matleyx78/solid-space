// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "planar_map.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <map>
#include <utility>

namespace solid_space::geom2d::detail {
namespace {

constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

}  // namespace

PlanarMap::PlanarMap(std::vector<PlanarPiece> pieces,
                     std::vector<std::vector<std::size_t>> outgoing)
    : m_pieces(std::move(pieces)),
      m_outgoing(std::move(outgoing)),
      m_aroundIndex(dartCount(), kNone) {
    for (std::size_t vertex = 0; vertex < m_outgoing.size(); ++vertex) {
        const auto darts = around(vertex);
        for (std::size_t index = 0; index < darts.size(); ++index) {
            const std::size_t dart = darts[index];
            assert(dart < dartCount() && tail(dart) == vertex);
            assert(m_aroundIndex[dart] == kNone && "a dart must occur once");
            m_aroundIndex[dart] = index;
        }
    }
    assert(std::ranges::find(m_aroundIndex, kNone) == m_aroundIndex.end());
    buildCycles();
    buildGroups();
}

std::size_t PlanarMap::tail(std::size_t dart) const {
    const PlanarPiece& piece = m_pieces.at(pieceOf(dart));
    return reversed(dart) ? piece.to : piece.from;
}

std::size_t PlanarMap::head(std::size_t dart) const {
    return tail(twin(dart));
}

std::span<const std::size_t> PlanarMap::around(std::size_t vertex) const {
    return m_outgoing.at(vertex);
}

std::size_t PlanarMap::next(std::size_t dart) const {
    const auto darts = around(head(dart));
    const std::size_t back = m_aroundIndex.at(twin(dart));
    return darts[back == 0 ? darts.size() - 1 : back - 1];
}

std::span<const std::size_t> PlanarMap::cycle(std::size_t c) const {
    const std::size_t begin = m_cycleStart.at(c);
    const std::size_t end = c + 1 < cycleCount() ? m_cycleStart[c + 1] : m_cycleDarts.size();
    return std::span<const std::size_t>(m_cycleDarts).subspan(begin, end - begin);
}

std::size_t PlanarMap::cycleOf(std::size_t dart) const {
    return m_cycleOfDart.at(dart);
}

void PlanarMap::buildCycles() {
    m_cycleOfDart.assign(dartCount(), kNone);
    m_cycleDarts.reserve(dartCount());
    for (std::size_t first = 0; first < dartCount(); ++first) {
        if (m_cycleOfDart[first] != kNone) {
            continue;
        }
        const std::size_t c = cycleCount();
        m_cycleStart.push_back(m_cycleDarts.size());
        for (std::size_t dart = first; m_cycleOfDart[dart] == kNone; dart = next(dart)) {
            m_cycleOfDart[dart] = c;
            m_cycleDarts.push_back(dart);
        }
    }
}

std::size_t PlanarMap::groupOfPiece(std::size_t piece) const {
    return m_groupOfPiece.at(piece);
}

void PlanarMap::buildGroups() {
    m_groupOfPiece.assign(m_pieces.size(), kNone);
    std::vector<bool> visited(m_outgoing.size(), false);
    std::vector<std::size_t> pending;
    const auto visit = [&](std::size_t vertex) {
        if (!visited[vertex]) {
            visited[vertex] = true;
            pending.push_back(vertex);
        }
    };
    for (std::size_t piece = 0; piece < m_pieces.size(); ++piece) {
        if (m_groupOfPiece[piece] != kNone) {
            continue;
        }
        visit(m_pieces[piece].from);
        while (!pending.empty()) {
            const std::size_t vertex = pending.back();
            pending.pop_back();
            for (const std::size_t dart : around(vertex)) {
                m_groupOfPiece[pieceOf(dart)] = m_groupCount;
                visit(head(dart));
            }
        }
        ++m_groupCount;
    }
}

std::vector<std::vector<std::size_t>> PlanarMap::simpleLoops(std::size_t c) const {
    // Leaving out a piece with the face on both sides may cut the cycle into
    // several closed walks (a bridge between two contours): each dart left
    // goes on to the first dart left of the cycle met turning clockwise
    // around its head, which is next() once those pieces are gone.
    const auto left = [&](std::size_t dart) {
        return cycleOf(dart) == c && cycleOf(twin(dart)) != c;
    };
    const auto following = [&](std::size_t dart) {
        const std::span<const std::size_t> darts = around(head(dart));
        const std::size_t back = m_aroundIndex[twin(dart)];
        for (std::size_t turn = 1; turn <= darts.size(); ++turn) {
            const std::size_t candidate = darts[(back + darts.size() - turn) % darts.size()];
            if (cycleOf(candidate) != c || cycleOf(twin(candidate)) != c) {
                assert(left(candidate) && "the face goes on along a dart of its cycle");
                return candidate;
            }
        }
        assert(false && "a dart left has a following dart");
        return dart;
    };

    std::vector<std::vector<std::size_t>> loops;
    std::vector<bool> visited(dartCount(), false);
    for (const std::size_t first : cycle(c)) {
        if (!left(first) || visited[first]) {
            continue;
        }
        // One closed walk, split into simple loops at every vertex it passes
        // again: the vertices the open path leaves, with the position of
        // their dart.
        std::vector<std::size_t> path;
        std::map<std::size_t, std::size_t> open;
        for (std::size_t dart = first; !visited[dart]; dart = following(dart)) {
            visited[dart] = true;
            const std::size_t from = tail(dart);
            if (const auto found = open.find(from); found != open.end()) {
                const std::size_t begin = found->second;
                for (std::size_t k = begin; k < path.size(); ++k) {
                    open.erase(tail(path[k]));
                }
                loops.emplace_back(path.begin() + static_cast<std::ptrdiff_t>(begin), path.end());
                path.resize(begin);
            }
            open.emplace(from, path.size());
            path.push_back(dart);
        }
        loops.push_back(std::move(path));
    }
    return loops;
}

}  // namespace solid_space::geom2d::detail

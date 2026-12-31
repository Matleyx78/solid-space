// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "planar_map.hpp"

#include "arrangement.hpp"
#include "curve_meaning.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::Segment;
using solid_space::geom2d::detail::Arrangement;
using solid_space::geom2d::detail::ArrangementCurve;
using solid_space::geom2d::detail::meaningOf;
using solid_space::geom2d::detail::PlanarMap;
using solid_space::geom2d::detail::PlanarPiece;

using Darts = std::vector<std::size_t>;
using Loops = std::vector<Darts>;

Darts cycleDarts(const PlanarMap& map, std::size_t cycle) {
    const auto darts = map.cycle(cycle);
    return {darts.begin(), darts.end()};
}

TEST(PlanarMap, TriangleTracesEachSideInDartOrder) {
    const PlanarMap map({{0, 1}, {1, 2}, {2, 0}}, {{0, 5}, {2, 1}, {4, 3}});

    ASSERT_EQ(map.cycleCount(), 2U);
    EXPECT_EQ(cycleDarts(map, 0), (Darts{0, 2, 4}));
    EXPECT_EQ(cycleDarts(map, 1), (Darts{1, 5, 3}));
    EXPECT_EQ(map.simpleLoops(0), (Loops{{0, 2, 4}}));
    EXPECT_EQ(map.simpleLoops(1), (Loops{{1, 5, 3}}));
    EXPECT_EQ(map.groupCount(), 1U);

    for (std::size_t dart = 0; dart < map.dartCount(); ++dart) {
        const auto twin = PlanarMap::twin(dart);
        EXPECT_EQ(PlanarMap::twin(twin), dart);
        EXPECT_EQ(PlanarMap::pieceOf(dart), PlanarMap::pieceOf(twin));
        EXPECT_EQ(map.head(dart), map.tail(twin));
        EXPECT_EQ(map.head(dart), map.tail(map.next(dart)));
        EXPECT_EQ(map.cycleOf(dart), dart % 2);
    }
}

TEST(PlanarMap, SharedVertexSplitsOuterCycleInClosingOrder) {
    const PlanarMap map({{0, 1}, {1, 2}, {2, 0}, {0, 3}, {3, 4}, {4, 0}},
                        {{0, 5, 6, 11}, {2, 1}, {4, 3}, {8, 7}, {10, 9}});

    ASSERT_EQ(map.cycleCount(), 3U);
    EXPECT_EQ(cycleDarts(map, 1), (Darts{1, 11, 9, 7, 5, 3}));
    EXPECT_EQ(map.simpleLoops(1), (Loops{{11, 9, 7}, {1, 5, 3}}));
    EXPECT_EQ(map.groupCount(), 1U);
}

TEST(PlanarMap, BridgeConnectsGroupsButLeavesTwoOuterLoops) {
    const PlanarMap map({{0, 1}, {1, 2}, {2, 0}, {3, 4}, {4, 5}, {5, 3}, {2, 3}},
                        {{0, 5}, {2, 1}, {4, 3, 12}, {6, 11, 13}, {8, 7}, {10, 9}});

    ASSERT_EQ(map.cycleCount(), 3U);
    EXPECT_EQ(cycleDarts(map, 1), (Darts{1, 5, 12, 11, 9, 7, 13, 3}));
    EXPECT_EQ(map.simpleLoops(1), (Loops{{1, 5, 3}, {11, 9, 7}}));
    EXPECT_EQ(map.groupCount(), 1U);
    EXPECT_EQ(map.groupOfPiece(3), map.groupOfPiece(0));
    EXPECT_EQ(map.groupOfPiece(6), map.groupOfPiece(0));
}

TEST(PlanarMap, OpenBranchInsideFaceIsOmittedFromItsLoop) {
    const PlanarMap map({{0, 1}, {1, 2}, {2, 0}, {0, 3}}, {{0, 6, 5}, {2, 1}, {4, 3}, {7}});

    ASSERT_EQ(map.cycleCount(), 2U);
    EXPECT_EQ(cycleDarts(map, 0), (Darts{0, 2, 4, 6, 7}));
    EXPECT_EQ(map.simpleLoops(0), (Loops{{0, 2, 4}}));
    EXPECT_EQ(map.simpleLoops(1), (Loops{{1, 5, 3}}));
}

TEST(PlanarMap, CircleAtOneVertexGivesTwoSingleDartLoops) {
    const PlanarMap map({{0, 0}}, {{0, 1}});

    ASSERT_EQ(map.cycleCount(), 2U);
    EXPECT_EQ(map.simpleLoops(0), (Loops{{0}}));
    EXPECT_EQ(map.simpleLoops(1), (Loops{{1}}));
    EXPECT_EQ(map.groupCount(), 1U);
}

TEST(PlanarMap, SingleSegmentHasOneCycleAndNoLoop) {
    const PlanarMap map({{1, 2}}, {{}, {0}, {1}});

    ASSERT_EQ(map.cycleCount(), 1U);
    EXPECT_EQ(cycleDarts(map, 0), (Darts{0, 1}));
    EXPECT_TRUE(map.simpleLoops(0).empty());
    EXPECT_EQ(map.groupCount(), 1U);
    EXPECT_EQ(map.groupOfPiece(0), 0U);
}

TEST(PlanarMap, DisjointGroupsAreNumberedByFirstPiece) {
    const PlanarMap map({{2, 3}, {0, 1}, {3, 4}}, {{2}, {3}, {0}, {4, 1}, {5}});

    EXPECT_EQ(map.groupCount(), 2U);
    EXPECT_EQ(map.groupOfPiece(0), 0U);
    EXPECT_EQ(map.groupOfPiece(1), 1U);
    EXPECT_EQ(map.groupOfPiece(2), 0U);
}

PlanarMap rectangularGrid(std::size_t columns, std::size_t rows) {
    // At each vertex the slots run east, north, west, south.
    constexpr auto kNone = static_cast<std::size_t>(-1);
    std::vector<std::array<std::size_t, 4>> rotation(columns * rows, {kNone, kNone, kNone, kNone});
    std::vector<PlanarPiece> pieces;
    const auto add = [&](std::size_t from, std::size_t to, std::size_t direction) {
        const std::size_t dart = 2 * pieces.size();
        rotation[from].at(direction) = dart;
        rotation[to].at(direction + 2) = PlanarMap::twin(dart);
        pieces.push_back({from, to});
    };
    for (std::size_t y = 0; y < rows; ++y) {
        for (std::size_t x = 0; x < columns; ++x) {
            const std::size_t from = y * columns + x;
            if (x + 1 < columns) {
                add(from, from + 1, 0);
            }
            if (y + 1 < rows) {
                add(from, from + columns, 1);
            }
        }
    }

    std::vector<Darts> outgoing(rotation.size());
    for (std::size_t vertex = 0; vertex < rotation.size(); ++vertex) {
        for (const std::size_t dart : rotation[vertex]) {
            if (dart != kNone) {
                outgoing[vertex].push_back(dart);
            }
        }
    }
    return {std::move(pieces), std::move(outgoing)};
}

TEST(PlanarMap, GeneratedGridsSatisfyEulerAndPartitionDarts) {
    for (const std::size_t columns : {2U, 3U, 8U}) {
        for (const std::size_t rows : {2U, 4U, 9U}) {
            const auto map = rectangularGrid(columns, rows);
            ASSERT_EQ(map.groupCount(), 1U);
            EXPECT_EQ(columns * rows + map.cycleCount(), map.dartCount() / 2 + 2);

            std::vector<bool> visited(map.dartCount(), false);
            for (std::size_t c = 0; c < map.cycleCount(); ++c) {
                const auto darts = map.cycle(c);
                ASSERT_FALSE(darts.empty());
                for (std::size_t index = 0; index < darts.size(); ++index) {
                    const std::size_t dart = darts[index];
                    ASSERT_LT(dart, visited.size());
                    EXPECT_FALSE(visited[dart]);
                    visited[dart] = true;
                    EXPECT_LE(darts.front(), dart);
                    EXPECT_EQ(map.cycleOf(dart), c);
                    EXPECT_EQ(map.next(dart), darts[(index + 1) % darts.size()]);
                }
            }
            EXPECT_EQ(visited, std::vector<bool>(map.dartCount(), true));
        }
    }
}

TEST(PlanarMapArrangement, DuplicateWithoutPiecesKeepsOriginalCurveGroup) {
    const Segment shared{{0.0, 0.0}, {1.0, 0.0}};
    const Segment separate{{2.0, 0.0}, {3.0, 0.0}};
    const std::array curves{
        ArrangementCurve{meaningOf(shared), {}, {}, 2},
        ArrangementCurve{meaningOf(separate), {}, {}, 1},
        ArrangementCurve{meaningOf(shared), {}, {}, 0},
    };
    const Arrangement arrangement(curves);

    ASSERT_EQ(arrangement.pieces().size(), 2U);
    EXPECT_EQ(arrangement.pieces()[0].curve, 1U);
    EXPECT_EQ(arrangement.pieces()[1].curve, 2U);
    EXPECT_EQ(arrangement.groupCount(), 2U);
    EXPECT_EQ(arrangement.groupOfCurve(0), 0U);
    EXPECT_EQ(arrangement.groupOfCurve(1), 1U);
    EXPECT_EQ(arrangement.groupOfCurve(2), 0U);
}

}  // namespace

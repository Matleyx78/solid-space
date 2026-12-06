// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_curve.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace solid_space::geom2d {
namespace {

TEST(AnyIntersectAlong, PreservesCurveResults) {
    const Curve host = Segment{{0.0, 0.0}, {4.0, 0.0}};
    const std::array<Curve, 2> plain{Segment{{1.0, -1.0}, {1.0, 1.0}},
                                     Segment{{3.0, -1.0}, {3.0, 1.0}}};
    const std::array<AnyCurve, 2> cutters{toAnyCurve(plain[0]), toAnyCurve(plain[1])};
    const auto expected = intersectAlong(host, Extension::none, plain, Extension::none);
    const auto actual = intersectAlong(toAnyCurve(host), Extension::none, cutters, Extension::none);
    ASSERT_TRUE(expected.hasValue());
    ASSERT_TRUE(actual.hasValue());
    ASSERT_EQ(actual.value().cuts.size(), expected.value().cuts.size());
    for (std::size_t i = 0; i < expected.value().cuts.size(); ++i) {
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].point.x, expected.value().cuts[i].point.x);
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].point.y, expected.value().cuts[i].point.y);
        EXPECT_DOUBLE_EQ(actual.value().cuts[i].onHost.parameter,
                         expected.value().cuts[i].onHost.station);
    }
}

TEST(AnyIntersectAlong, OrdersEllipseFromItsStart) {
    const Ellipse host{{0.0, 0.0}, {2.0, 0.0}, 0.5, kFullTurn / 2.0, kFullTurn / 2.0};
    const std::array<AnyCurve, 1> cutters{Segment{{0.0, -2.0}, {0.0, 2.0}}};
    const auto result = intersectAlong(host, Extension::none, cutters, Extension::none);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().cuts.size(), 2U);
    EXPECT_GT(result.value().cuts[0].onHost.parameter, result.value().cuts[1].onHost.parameter);
}

TEST(AnyIntersectAlong, PreservesExactCurveOrderWhenStationsTie) {
    const double d = 0x1.b9f8e63bdaf17p+0;
    const double radius = std::sqrt(10.0);
    const double height = std::sqrt((radius * radius) - 9.0);
    const Curve host = Segment{{0.0, 0.0}, {10.0, 0.0}};
    const std::array<Curve, 2> plain{Segment{{d, -1.0}, {d, 1.0}},
                                     Circle{{d - 3.0, height}, radius}};
    const std::array<AnyCurve, 2> cutters{toAnyCurve(plain[0]), toAnyCurve(plain[1])};
    const auto expected = intersectAlong(host, Extension::none, plain, Extension::none).value();
    const auto actual =
        intersectAlong(toAnyCurve(host), Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(actual.cuts.size(), expected.cuts.size());
    for (std::size_t i = 0; i < expected.cuts.size(); ++i) {
        EXPECT_EQ(std::bit_cast<std::uint64_t>(actual.cuts[i].point.x),
                  std::bit_cast<std::uint64_t>(expected.cuts[i].point.x));
        ASSERT_EQ(actual.cuts[i].cutters.size(), expected.cuts[i].cutters.size());
        EXPECT_EQ(actual.cuts[i].cutters.front().cutter, expected.cuts[i].cutters.front().cutter);
    }
}

TEST(AnyIntersectAlong, DeterministicallyPreservesEachPlainPair) {
    const Curve host = Segment{{-20.0, 0.0}, {20.0, 0.0}};
    for (int seed = 1; seed <= 32; ++seed) {
        const double x = static_cast<double>((seed * 17) % 31) - 15.0;
        const Curve plainCutter = Segment{{x, -2.0}, {x, 2.0}};
        const std::array<AnyCurve, 1> cutter{toAnyCurve(plainCutter)};
        const auto pair = intersect(toAnyCurve(host), Extension::none, cutter[0], Extension::none);
        const auto along =
            intersectAlong(toAnyCurve(host), Extension::none, cutter, Extension::none);
        ASSERT_TRUE(pair.hasValue());
        ASSERT_TRUE(along.hasValue());
        ASSERT_EQ(along.value().cuts.size(), pair.value().points.size());
        ASSERT_EQ(along.value().cuts.size(), 1U);
        EXPECT_EQ(std::bit_cast<std::uint64_t>(along.value().cuts[0].point.x),
                  std::bit_cast<std::uint64_t>(pair.value().points[0].point.x));
        EXPECT_EQ(along.value().cuts[0].cutters[0].cutter, 0U);
    }
}

TEST(AnyIntersectAlong, KeepsDistinctPointsFromOneEllipseCutter) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const std::array<AnyCurve, 1> cutters{Circle{{-4.0, 5.0}, 5.0}};
    const auto pair = intersect(host, Extension::none, cutters[0], Extension::none).value();
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(along.cuts.size(), pair.points.size());
    ASSERT_EQ(along.cuts.size(), 2U);
    for (std::size_t i = 0; i < along.cuts.size(); ++i) {
        EXPECT_DOUBLE_EQ(along.cuts[i].point.x, pair.points[i].point.x);
        EXPECT_DOUBLE_EQ(along.cuts[i].point.y, pair.points[i].point.y);
        ASSERT_EQ(along.cuts[i].cutters.size(), 1U);
        EXPECT_EQ(along.cuts[i].cutters[0].cutter, 0U);
    }
}

TEST(AnyIntersectAlong, MergesOnlyTheSharedPointOfTwoCutters) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const std::array<AnyCurve, 2> cutters{Segment{{-5.0, 0.0}, {5.0, 0.0}},
                                          Circle{{-4.0, 5.0}, 5.0}};
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(along.cuts.size(), 3U);
    const std::array<Point2, 3> points{{{4.0, 0.0}, {0.0, 2.0}, {-4.0, 0.0}}};
    const std::array<std::vector<std::size_t>, 3> cutterIndices{{{0U}, {1U}, {0U, 1U}}};
    for (std::size_t i = 0; i < along.cuts.size(); ++i) {
        EXPECT_DOUBLE_EQ(along.cuts[i].point.x, points.at(i).x);
        EXPECT_DOUBLE_EQ(along.cuts[i].point.y, points.at(i).y);
        ASSERT_EQ(along.cuts[i].cutters.size(), cutterIndices.at(i).size());
        for (std::size_t j = 0; j < cutterIndices.at(i).size(); ++j) {
            EXPECT_EQ(along.cuts[i].cutters[j].cutter, cutterIndices.at(i).at(j));
        }
    }
}

TEST(AnyIntersectAlong, MergesOnlyTheCommonRootOfTwoEllipses) {
    const AnyCurve host = Circle{{0.0, 0.0}, 5.0};
    const std::array<AnyCurve, 2> cutters{Ellipse{{0.0, -4.0}, {0.0, 10.0}, 0.5},
                                          Ellipse{{-3.0, 0.0}, {10.0, 0.0}, 0.5}};
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    ASSERT_EQ(along.cuts.size(), 7U);
    const std::array<std::vector<std::size_t>, 7> expected{
        {{0U, 1U}, {1U}, {0U}, {0U}, {1U}, {1U}, {0U}}};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        ASSERT_EQ(along.cuts[i].cutters.size(), expected.at(i).size());
        for (std::size_t j = 0; j < expected.at(i).size(); ++j) {
            EXPECT_EQ(along.cuts[i].cutters[j].cutter, expected.at(i).at(j));
        }
    }
    EXPECT_DOUBLE_EQ(along.cuts[0].point.x, 3.0);
    EXPECT_DOUBLE_EQ(along.cuts[0].point.y, 4.0);
}

TEST(AnyIntersectAlong, DoesNotMergeRoundedEllipseRoots) {
    const AnyCurve host = Circle{{0.0, 0.0}, 5.0};
    const std::array<AnyCurve, 2> cutters{
        Ellipse{{3.0, 0.0}, {0.0, 4.0}, 0.5},
        Ellipse{{3.0, 0x1p-60}, {0.0, 4.0}, 0.5},
    };
    const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
    const auto sameRoundedPoint =
        std::count_if(along.cuts.begin(), along.cuts.end(),
                      [](const auto& cut) { return cut.point.x == 3.0 && cut.point.y == 4.0; });
    EXPECT_EQ(sameRoundedPoint, 2);
}

TEST(AnyIntersectAlong, DeterministicallyOrdersAndPreservesEllipsePairs) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    for (int i = 1; i < 2000; ++i) {
        const double d = -3.5 + (7.0 * static_cast<double>(i) / 2000.0);
        const double e = std::nextafter(d, std::numeric_limits<double>::infinity());
        const std::array<AnyCurve, 2> cutters{Segment{{d, 0.5}, {d, 3.0}},
                                              Segment{{e, 0.5}, {e, 3.0}}};
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        ASSERT_EQ(along.cuts.size(), 2U);
        EXPECT_EQ(along.cuts[0].cutters[0].cutter, 1U);
        EXPECT_EQ(along.cuts[1].cutters[0].cutter, 0U);
        for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
            const auto pair =
                intersect(host, Extension::none, cutters.at(cutter), Extension::none).value();
            ASSERT_EQ(pair.points.size(), 1U);
            const auto found =
                std::find_if(along.cuts.begin(), along.cuts.end(), [cutter](const auto& cut) {
                    return cut.cutters.size() == 1U && cut.cutters[0].cutter == cutter;
                });
            ASSERT_NE(found, along.cuts.end());
            EXPECT_DOUBLE_EQ(found->point.x, pair.points[0].point.x);
            EXPECT_DOUBLE_EQ(found->point.y, pair.points[0].point.y);
        }
    }
}

TEST(AnyIntersectAlong, OrdersMixedExactFormsIndependentlyOfCutterOrder) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    for (int i = 1; i < 2000; ++i) {
        SCOPED_TRACE(i);
        if (i == 1000) {
            continue;
        }
        const double d = -3.5 + (7.0 * static_cast<double>(i) / 2000.0);
        const double y = 2.0 * std::sqrt(1.0 - ((d * d) / 16.0));
        const AnyCurve segment = Segment{{d, 0.5}, {d, 3.0}};
        const AnyCurve circle = Circle{{d - 10.0, y}, 10.0};
        const std::array<AnyCurve, 2> forward{segment, circle};
        const std::array<AnyCurve, 2> reverse{circle, segment};
        const auto a = intersectAlong(host, Extension::none, forward, Extension::none).value();
        const auto b = intersectAlong(host, Extension::none, reverse, Extension::none).value();
        ASSERT_EQ(a.cuts.size(), b.cuts.size());
        for (std::size_t cut = 0; cut < a.cuts.size(); ++cut) {
            EXPECT_EQ(std::bit_cast<std::uint64_t>(a.cuts[cut].point.x),
                      std::bit_cast<std::uint64_t>(b.cuts[cut].point.x));
            EXPECT_EQ(std::bit_cast<std::uint64_t>(a.cuts[cut].point.y),
                      std::bit_cast<std::uint64_t>(b.cuts[cut].point.y));
            ASSERT_EQ(a.cuts[cut].cutters.size(), b.cuts[cut].cutters.size());
            std::vector<std::size_t> mapped;
            for (const auto& contact : b.cuts[cut].cutters) {
                mapped.push_back(1U - contact.cutter);
            }
            std::ranges::sort(mapped);
            for (std::size_t contact = 0; contact < mapped.size(); ++contact) {
                EXPECT_EQ(a.cuts[cut].cutters[contact].cutter, mapped[contact]);
            }
        }
    }
}

TEST(AnyIntersectAlong, MergesEachSharedPointOfTwoCircles) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const AnyCurve first = Circle{{-4.0, 5.0}, 5.0};
    const AnyCurve second = Circle{{-1.5, 0.0}, 2.5};
    const std::array<std::array<AnyCurve, 2>, 2> orders{std::array<AnyCurve, 2>{first, second},
                                                        std::array<AnyCurve, 2>{second, first}};
    for (std::size_t order = 0; order < orders.size(); ++order) {
        const auto& cutters = orders.at(order);
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        ASSERT_EQ(along.cuts.size(), 3U);
        const std::array<Point2, 3> points{{{0.0, 2.0}, {-4.0, 0.0}, {0.0, -2.0}}};
        const std::array<std::size_t, 3> contacts{2U, 2U, 1U};
        for (std::size_t i = 0; i < points.size(); ++i) {
            EXPECT_DOUBLE_EQ(along.cuts[i].point.x, points.at(i).x);
            EXPECT_DOUBLE_EQ(along.cuts[i].point.y, points.at(i).y);
            ASSERT_EQ(along.cuts[i].cutters.size(), contacts.at(i));
            if (contacts.at(i) == 2U) {
                EXPECT_EQ(along.cuts[i].cutters[0].cutter, 0U);
                EXPECT_EQ(along.cuts[i].cutters[1].cutter, 1U);
            } else {
                EXPECT_EQ(along.cuts[i].cutters[0].cutter, 1U - order);
            }
        }
    }
}

TEST(AnyIntersectAlong, MergesSharedEllipseRootsFromSegmentAndCircle) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const AnyCurve segment = Segment{{-5.0, 1.0}, {5.0, 1.0}};
    const AnyCurve circle = Circle{{0.0, -1.0}, 4.0};
    for (const auto& cutters :
         {std::array<AnyCurve, 2>{segment, circle}, std::array<AnyCurve, 2>{circle, segment}}) {
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        ASSERT_EQ(along.cuts.size(), 4U);
        const double sharedX = std::sqrt(12.0);
        const double circleX = std::sqrt(140.0) / 3.0;
        const std::array<Point2, 4> points{
            {{sharedX, 1.0}, {-sharedX, 1.0}, {-circleX, -1.0 / 3.0}, {circleX, -1.0 / 3.0}}};
        for (std::size_t i = 0; i < points.size(); ++i) {
            EXPECT_DOUBLE_EQ(along.cuts[i].point.x, points.at(i).x);
            EXPECT_DOUBLE_EQ(along.cuts[i].point.y, points.at(i).y);
            ASSERT_EQ(along.cuts[i].cutters.size(), i < 2U ? 2U : 1U);
            if (i < 2U) {
                EXPECT_EQ(along.cuts[i].cutters[0].cutter, 0U);
                EXPECT_EQ(along.cuts[i].cutters[1].cutter, 1U);
            }
        }
    }
}

TEST(AnyIntersectAlong, MergesSharedPointFromSegmentAndEllipse) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    const AnyCurve segment = Segment{{4.5, -2.0}, {-4.5, -2.0}};
    const AnyCurve ellipse = Ellipse{{0.5, -3.0}, {2.0, 1.0}, 0.5};
    for (const auto& cutters :
         {std::array<AnyCurve, 2>{segment, ellipse}, std::array<AnyCurve, 2>{ellipse, segment}}) {
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        const auto shared = std::ranges::find_if(
            along.cuts, [](const auto& cut) { return cut.point.x == 0.0 && cut.point.y == -2.0; });
        ASSERT_NE(shared, along.cuts.end());
        ASSERT_EQ(shared->cutters.size(), 2U);
        EXPECT_EQ(shared->cutters[0].cutter, 0U);
        EXPECT_EQ(shared->cutters[1].cutter, 1U);
        EXPECT_EQ(std::ranges::count_if(
                      along.cuts,
                      [](const auto& cut) { return cut.point.x == 0.0 && cut.point.y == -2.0; }),
                  1);
    }
}

TEST(AnyIntersectAlong, DeterministicallyPreservesEveryCurvedCutterPoint) {
    const AnyCurve host = Ellipse{{0.0, 0.0}, {4.0, 0.0}, 0.5};
    for (int seed = -4; seed <= 4; ++seed) {
        const double offset = static_cast<double>(seed) * 0.5;
        const std::array<AnyCurve, 2> cutters{Circle{{offset, -1.0}, 4.0},
                                              Ellipse{{offset, -3.0}, {2.0, 1.0}, 0.5}};
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
            const auto pair = intersect(host, Extension::none, cutters.at(cutter), Extension::none);
            ASSERT_TRUE(pair.hasValue());
            std::size_t occurrences = 0;
            for (const auto& cut : along.cuts) {
                const auto count = std::ranges::count_if(
                    cut.cutters,
                    [cutter](const auto& contact) { return contact.cutter == cutter; });
                EXPECT_LE(count, 1);
                if (count == 1) {
                    ++occurrences;
                }
            }
            EXPECT_EQ(occurrences, pair.value().points.size());
        }
    }
}

TEST(AnyIntersectAlong, MergesEllipseRootsExactlyOnCircleAndArcHosts) {
    const AnyCurve ellipse = Ellipse{{0.0, -4.0}, {0.0, 10.0}, 0.5};
    const std::array<AnyCurve, 2> hosts{Circle{{0.0, 0.0}, 5.0}, Arc{{0.0, 0.0}, 5.0, 0.3, 5.5}};
    const std::array<AnyCurve, 2> firstCutters{Circle{{0.0, 4.0}, 3.0},
                                               Segment{{-5.0, 4.0}, {5.0, 4.0}}};
    for (const auto& host : hosts) {
        const std::size_t expectedCuts = std::holds_alternative<Circle>(host) ? 4U : 3U;
        for (const auto& first : firstCutters) {
            for (std::size_t order = 0; order < 2U; ++order) {
                const std::array<AnyCurve, 2> cutters =
                    order == 0U ? std::array<AnyCurve, 2>{first, ellipse}
                                : std::array<AnyCurve, 2>{ellipse, first};
                const auto along =
                    intersectAlong(host, Extension::none, cutters, Extension::none).value();
                ASSERT_EQ(along.cuts.size(), expectedCuts);
                const std::array<Point2, 2> shared{{{3.0, 4.0}, {-3.0, 4.0}}};
                for (std::size_t i = 0; i < shared.size(); ++i) {
                    EXPECT_DOUBLE_EQ(along.cuts[i].point.x, shared.at(i).x);
                    EXPECT_DOUBLE_EQ(along.cuts[i].point.y, shared.at(i).y);
                    ASSERT_EQ(along.cuts[i].cutters.size(), 2U);
                    EXPECT_EQ(along.cuts[i].cutters[0].cutter, 0U);
                    EXPECT_EQ(along.cuts[i].cutters[1].cutter, 1U);
                }
                for (std::size_t i = 2U; i < along.cuts.size(); ++i) {
                    ASSERT_EQ(along.cuts[i].cutters.size(), 1U);
                    EXPECT_EQ(along.cuts[i].cutters[0].cutter, 1U - order);
                    EXPECT_DOUBLE_EQ(along.cuts[i].point.y, -4.0 / 3.0);
                }
            }
        }
    }
}

TEST(AnyIntersectAlong, DeterministicallyPreservesCuttersOnCircleHost) {
    const AnyCurve host = Circle{{0.0, 0.0}, 5.0};
    for (int seed = -4; seed <= 4; ++seed) {
        const double offset = static_cast<double>(seed) * 0.5;
        const std::array<AnyCurve, 3> cutters{Circle{{offset, 4.0}, 3.0},
                                              Segment{{-6.0, offset}, {6.0, offset}},
                                              Ellipse{{offset, -4.0}, {0.0, 10.0}, 0.5}};
        const auto along = intersectAlong(host, Extension::none, cutters, Extension::none).value();
        for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
            const auto pair = intersect(host, Extension::none, cutters.at(cutter), Extension::none);
            ASSERT_TRUE(pair.hasValue());
            std::size_t occurrences = 0;
            for (const auto& cut : along.cuts) {
                const auto count = std::ranges::count_if(
                    cut.cutters,
                    [cutter](const auto& contact) { return contact.cutter == cutter; });
                EXPECT_LE(count, 1);
                occurrences += static_cast<std::size_t>(count);
            }
            EXPECT_EQ(occurrences, pair.value().points.size());
        }
    }
}

struct ExpectedEllipseCut {
    Point2 point;
    std::vector<std::size_t> cutters;
    Location onHost = Location::inside;
    Contact contact = Contact::crossing;
};

void expectEllipseCuts(const AnyCurve& host, const std::array<AnyCurve, 2>& cutters,
                       const std::vector<ExpectedEllipseCut>& expected, double magnitude) {
    const auto result = intersectAlong(host, Extension::none, cutters, Extension::none);
    ASSERT_TRUE(result.hasValue());
    const auto& along = result.value();
    ASSERT_EQ(along.cuts.size(), expected.size());
    EXPECT_TRUE(along.overlaps.empty());
    EXPECT_TRUE(along.skipped.empty());
    EXPECT_EQ(along.omittedBeyondDomain, 0U);
    const double pointError = kRelativePointError * magnitude;
    for (std::size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE(i);
        const auto& cut = along.cuts[i];
        const auto& wanted = expected[i];
        EXPECT_NEAR(cut.point.x, wanted.point.x, pointError);
        EXPECT_NEAR(cut.point.y, wanted.point.y, pointError);
        EXPECT_EQ(cut.onHost.location, wanted.onHost);
        ASSERT_EQ(cut.cutters.size(), wanted.cutters.size());
        for (std::size_t j = 0; j < wanted.cutters.size(); ++j) {
            const auto index = wanted.cutters[j];
            const auto& contact = cut.cutters[j];
            EXPECT_EQ(contact.cutter, index);
            EXPECT_EQ(contact.contact, wanted.contact);
            // The analytic point and cutter list decide the cut. The
            // unchanged pair operation supplies its complete positions.
            const auto pair = intersect(host, Extension::none, cutters.at(index), Extension::none);
            ASSERT_TRUE(pair.hasValue());
            const auto found = std::ranges::find_if(pair.value().points, [&](const auto& point) {
                return std::fabs(point.point.x - wanted.point.x) <= pointError &&
                       std::fabs(point.point.y - wanted.point.y) <= pointError;
            });
            ASSERT_NE(found, pair.value().points.end());
            EXPECT_EQ(cut.onHost.location, found->onFirst.location);
            EXPECT_EQ(contact.onCutter.location, found->onSecond.location);
            EXPECT_EQ(std::bit_cast<std::uint64_t>(contact.onCutter.parameter),
                      std::bit_cast<std::uint64_t>(found->onSecond.parameter));
            EXPECT_NEAR(cut.onHost.parameter, found->onFirst.parameter,
                        kRelativeStationError * std::max(magnitude, found->onFirst.parameter));
        }
    }
}

TEST(AnyIntersectAlong, MergesReversedEllipseRootsOnEveryCircularHost) {
    const AnyCurve ellipse = Ellipse{{-3.0, 0.0}, {10.0, 0.0}, 0.5};
    const AnyCurve reversed = Ellipse{{-3.0, 0.0}, {-10.0, 0.0}, 0.5};
    const std::array<AnyCurve, 3> hosts{Circle{{0.0, 0.0}, 5.0}, Arc{{0.0, 0.0}, 5.0, 0.3, 5.5},
                                        PolylineSegment{{5.0, 0.0}, {-5.0, 0.0}, 1.0}};
    // Eliminating y from x^2 + y^2 = 25 and
    // (x + 3)^2 / 100 + y^2 / 25 = 1 gives x = 3 or -1.
    const double height = std::sqrt(24.0);
    for (std::size_t h = 0; h < hosts.size(); ++h) {
        SCOPED_TRACE(h);
        std::vector<ExpectedEllipseCut> expected{{{3.0, 4.0}, {0U, 1U}},
                                                 {{-1.0, height}, {0U, 1U}}};
        if (h < 2U) {
            expected.push_back({{-1.0, -height}, {0U, 1U}});
            expected.push_back({{3.0, -4.0}, {0U, 1U}});
        }
        for (const auto& cutters : {std::array<AnyCurve, 2>{ellipse, reversed},
                                    std::array<AnyCurve, 2>{reversed, ellipse}}) {
            expectEllipseCuts(hosts.at(h), cutters, expected, 20.0);
        }
    }
}

TEST(AnyIntersectAlong, DeterministicallyCountsAndComparesTwoEllipseCuts) {
    for (int seed = 0; seed < 64; ++seed) {
        SCOPED_TRACE(seed);
        const double scale = std::ldexp(1.0, (seed % 7) - 3);
        const Point2 center{static_cast<double>((seed * 17) % 19) * 0.5,
                            static_cast<double>((seed * 11) % 23) * -0.5};
        const bool sameEllipse = seed % 2 == 0;
        const AnyCurve first =
            Ellipse{{center.x - 3.0 * scale, center.y}, {10.0 * scale, 0.0}, 0.5};
        const AnyCurve second = Ellipse{
            {center.x + (sameEllipse ? -3.0 : 3.0) * scale, center.y}, {-10.0 * scale, 0.0}, 0.5};
        const std::array<AnyCurve, 2> hosts{Circle{center, 5.0 * scale},
                                            Arc{center, 5.0 * scale, 0.3, 5.5}};
        for (const auto& host : hosts) {
            for (std::size_t order = 0; order < 2U; ++order) {
                SCOPED_TRACE(order);
                const std::array<AnyCurve, 2> cutters =
                    order == 0U ? std::array<AnyCurve, 2>{first, second}
                                : std::array<AnyCurve, 2>{second, first};
                const double height = std::sqrt(24.0);
                // The mirrored ellipse has x = -3 or 1. Its four points
                // are disjoint from the first ellipse's x = 3 or -1.
                std::vector<ExpectedEllipseCut> expected;
                const auto add = [&](double x, double y, std::size_t cutter) {
                    expected.push_back({{center.x + x * scale, center.y + y * scale},
                                        sameEllipse ? std::vector<std::size_t>{0U, 1U}
                                                    : std::vector<std::size_t>{cutter}});
                };
                add(3.0, 4.0, order);
                if (!sameEllipse) {
                    add(1.0, height, 1U - order);
                }
                add(-1.0, height, order);
                if (!sameEllipse) {
                    add(-3.0, 4.0, 1U - order);
                    add(-3.0, -4.0, 1U - order);
                }
                add(-1.0, -height, order);
                if (!sameEllipse) {
                    add(1.0, -height, 1U - order);
                }
                add(3.0, -4.0, order);
                expectEllipseCuts(host, cutters, expected,
                                  std::max({20.0 * scale, std::fabs(center.x) + 10.0 * scale,
                                            std::fabs(center.y) + 10.0 * scale}));
            }
        }
    }
}

TEST(AnyIntersectAlong, MergesRootsAtTheMissingCircleParameter) {
    const AnyCurve host = Circle{{0.0, 0.0}, 5.0};
    const AnyCurve ellipse = Ellipse{{0.0, 0.0}, {0.0, 10.0}, 0.5};
    const AnyCurve reversed = Ellipse{{0.0, 0.0}, {0.0, -10.0}, 0.5};
    for (const auto& cutters :
         {std::array<AnyCurve, 2>{ellipse, reversed}, std::array<AnyCurve, 2>{reversed, ellipse}}) {
        expectEllipseCuts(host, cutters,
                          {{{5.0, 0.0}, {0U, 1U}, Location::inside, Contact::touching},
                           {{-5.0, 0.0}, {0U, 1U}, Location::inside, Contact::touching}},
                          20.0);
    }
}

TEST(AnyIntersectAlong, MergesRootsOnACurvedPieceWithANonDyadicCenter) {
    const AnyCurve host = PolylineSegment{{0.0, 0.0}, {10.0, 0.0}, 0.75};
    const AnyCurve ellipse = Ellipse{{5.0, 0.0}, {5.0, 0.0}, 0.5};
    const AnyCurve reversed = Ellipse{{5.0, 0.0}, {-5.0, 0.0}, 0.5};
    // The host's centre is (5, 35/24), its radius 125/24. Eliminating
    // (x - 5)^2 with the ellipse gives y = 0 or -35/36, hence four cuts.
    const double offset = 25.0 * std::sqrt(11.0) / 18.0;
    const std::vector<ExpectedEllipseCut> expected{{{0.0, 0.0}, {0U, 1U}, Location::atStart},
                                                   {{5.0 - offset, -35.0 / 36.0}, {0U, 1U}},
                                                   {{5.0 + offset, -35.0 / 36.0}, {0U, 1U}},
                                                   {{10.0, 0.0}, {0U, 1U}, Location::atEnd}};
    for (const auto& cutters :
         {std::array<AnyCurve, 2>{ellipse, reversed}, std::array<AnyCurve, 2>{reversed, ellipse}}) {
        expectEllipseCuts(host, cutters, expected, 20.0);
    }
}

}  // namespace
}  // namespace solid_space::geom2d

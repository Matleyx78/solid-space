// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <numbers>
#include <thread>
#include <variant>
#include <vector>

namespace {
namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;
using geom2d::AnyCurve;
using geom2d::AnyFillet;
using geom2d::Curve;
using geom2d::Point2;

// A regression must fail even if fillet never returns. An elapsed-time
// assertion after the call alone would leave the CI blocked until its timeout.
class FilletDeadline {
public:
    explicit FilletDeadline(std::chrono::seconds limit = std::chrono::seconds(2))
        : m_watchdog([this, limit] {
              std::unique_lock lock(m_mutex);
              if (!m_finished.wait_for(lock, limit, [this] { return m_done; })) {
                  static_cast<void>(std::fputs("fillet exceeded the liveness deadline\n", stderr));
                  std::abort();
              }
          }) {}

    ~FilletDeadline() {
        {
            const std::lock_guard lock(m_mutex);
            m_done = true;
        }
        m_finished.notify_one();
        m_watchdog.join();
    }

    FilletDeadline(const FilletDeadline&) = delete;
    FilletDeadline& operator=(const FilletDeadline&) = delete;
    FilletDeadline(FilletDeadline&&) = delete;
    FilletDeadline& operator=(FilletDeadline&&) = delete;

private:
    std::mutex m_mutex;
    std::condition_variable m_finished;
    bool m_done = false;
    std::thread m_watchdog;
};

AnyCurve widen(const Curve& curve) {
    return std::visit([](const auto& value) -> AnyCurve { return value; }, curve);
}

void sameBits(double first, double second) {
    EXPECT_EQ(std::bit_cast<std::uint64_t>(first), std::bit_cast<std::uint64_t>(second));
}

void samePointBits(Point2 first, Point2 second) {
    sameBits(first.x, second.x);
    sameBits(first.y, second.y);
}

void nearPoint(Point2 first, Point2 second, double error) {
    EXPECT_LE(robust::hypot(first.x - second.x, first.y - second.y), error);
}

TEST(AnyFillet, OrdinaryPairsDelegateEveryMeaningfulFieldBitForBit) {
    // Deterministic generated translations and scales, and every pair of
    // alternatives of curves.hpp. The corpus independently fixes the old fillet.
    for (int sample = 0; sample < 8; ++sample) {
        const double scale = std::ldexp(1.0, sample - 4);
        const Point2 origin{13.0 * sample, -7.0 * sample};
        const auto point = [&](double x, double y) {
            return Point2{origin.x + scale * x, origin.y + scale * y};
        };
        const std::array<Curve, 4> curves{
            geom2d::Segment{point(0.0, 0.0), point(10.0, 0.0)},
            geom2d::Arc{point(3.0, 4.0), 2.0 * scale, 0.2, -2.0},
            geom2d::Circle{point(5.0, 1.0), 1.5 * scale},
            geom2d::PolylineSegment{point(2.0, -3.0), point(7.0, 2.0), 0.4}};
        for (const auto& first : curves) {
            for (const auto& second : curves) {
                const Point2 pickFirst = point(2.0, -1.0);
                const Point2 pickSecond = point(6.0, 4.0);
                const auto old = geom2d::fillet(first, pickFirst, second, pickSecond, scale);
                const auto any =
                    geom2d::fillet(widen(first), pickFirst, widen(second), pickSecond, scale);
                ASSERT_EQ(old.hasValue(), any.hasValue());
                if (!old.hasValue()) {
                    EXPECT_EQ(old.diagnosis().code, any.diagnosis().code);
                    EXPECT_EQ(old.diagnosis().input, any.diagnosis().input);
                    continue;
                }
                const auto& a = old.value();
                const auto& b = any.value();
                ASSERT_EQ(a.outcome, b.outcome);
                if (a.outcome != geom2d::TangencyOutcome::found) {
                    continue;
                }
                samePointBits(a.center, b.center);
                sameBits(a.radius, b.radius);
                samePointBits(a.onFirst.point, b.onFirst.point);
                samePointBits(a.onSecond.point, b.onSecond.point);
                EXPECT_EQ(a.onFirst.position.location, b.onFirst.position.location);
                EXPECT_EQ(a.onSecond.position.location, b.onSecond.position.location);
                sameBits(a.onFirst.position.station, b.onFirst.position.parameter);
                sameBits(a.onSecond.position.station, b.onSecond.position.parameter);
                EXPECT_EQ(a.keepFirst, b.keepFirst);
                EXPECT_EQ(a.keepSecond, b.keepSecond);
                EXPECT_EQ(a.semicircle, b.semicircle);
                samePointBits(a.arc.center, b.arc.center);
                sameBits(a.arc.radius, b.arc.radius);
                sameBits(a.arc.startAngle, b.arc.startAngle);
                sameBits(a.arc.sweep, b.arc.sweep);
                sameBits(a.bulge, b.bulge);
            }
        }
    }
}

void checkSwap(const AnyCurve& curveA, Point2 nearA, const AnyCurve& curveB, Point2 nearB,
               double radius, const AnyFillet& forward, double error) {
    const auto backward = geom2d::fillet(curveB, nearB, curveA, nearA, radius);
    ASSERT_TRUE(backward.hasValue());
    const auto& result = backward.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    nearPoint(forward.center, result.center, 2.0 * error);
    nearPoint(forward.onFirst.point, result.onSecond.point, 2.0 * error);
    nearPoint(forward.onSecond.point, result.onFirst.point, 2.0 * error);
    EXPECT_EQ(forward.keepFirst, result.keepSecond);
    EXPECT_EQ(forward.keepSecond, result.keepFirst);
    EXPECT_EQ(forward.onFirst.position.location, result.onSecond.position.location);
    EXPECT_EQ(forward.onSecond.position.location, result.onFirst.position.location);
}

TEST(AnyFillet, GeneratedSplineCirclesAreTangentOnTheShownSidesAndSwap) {
    for (int sample = 0; sample < 12; ++sample) {
        const double scale = std::ldexp(1.0, sample - 5);
        const Point2 origin{3.0 * scale, -7.0 * scale};
        const auto point = [&](double x, double y) {
            return Point2{origin.x + scale * x, origin.y + scale * y};
        };
        const geom2d::Spline spline{
            2, {0, 0, 0, 1, 1, 1}, {point(0, 0), point(4, 4), point(8, 0)}, {}};
        const geom2d::Segment segment{point(5, -4), point(5, 6)};
        const Point2 pickFirst = point(1, 0.875);
        const Point2 pickSecond = point(5, 5);
        const auto answer =
            geom2d::fillet(AnyCurve{spline}, pickFirst, AnyCurve{segment}, pickSecond, scale);
        ASSERT_TRUE(answer.hasValue());
        const auto& result = answer.value();
        ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
        const double error = geom2d::kRelativeNearestError * 16.0 * scale;
        const auto at = geom2d::pointAt(spline, result.onFirst.position.parameter);
        ASSERT_TRUE(at.hasValue());
        nearPoint(at.value(), result.onFirst.point, 2.0 * error);
        const auto meaning = geom2d::detail::checkedSpline(spline, 0).value();
        const auto values = geom2d::detail::derivativesAt(
            meaning, result.onFirst.position.parameter, 1, geom2d::detail::SpanSide::after);
        const Point2 tangent{values[1].x.centre, values[1].y.centre};
        const Point2 radial{result.center.x - result.onFirst.point.x,
                            result.center.y - result.onFirst.point.y};
        EXPECT_LE(std::fabs((tangent.x * radial.x) + (tangent.y * radial.y)),
                  4.0 * error * robust::hypot(tangent.x, tangent.y));
        EXPECT_GT((tangent.x * radial.y) - (tangent.y * radial.x), 0.0);
        EXPECT_LT(result.center.x, segment.start.x);
        EXPECT_LE(std::fabs(result.onSecond.point.x - segment.start.x), error);
        EXPECT_LE(std::fabs(robust::hypot(radial.x, radial.y) - scale), 2.0 * error);
        EXPECT_LE(std::fabs(robust::hypot(result.center.x - result.onSecond.point.x,
                                          result.center.y - result.onSecond.point.y) -
                            scale),
                  2.0 * error);
        checkSwap(spline, pickFirst, segment, pickSecond, scale, result, error);
    }
}

TEST(AnyFillet, GeneratedEllipseCirclesAreTangentAndSwap) {
    for (int sample = 0; sample < 8; ++sample) {
        const double scale = std::ldexp(1.0, sample - 4);
        const geom2d::Ellipse ellipse{{0, 0}, {6.0 * scale, 0}, 0.5, 0, geom2d::kFullTurn};
        const geom2d::Segment segment{{5.0 * scale, -6.0 * scale}, {5.0 * scale, 6.0 * scale}};
        const Point2 pickFirst{0, -3.0 * scale};
        const Point2 pickSecond{5.0 * scale, 6.0 * scale};
        const auto answer =
            geom2d::fillet(AnyCurve{ellipse}, pickFirst, AnyCurve{segment}, pickSecond, scale);
        ASSERT_TRUE(answer.hasValue());
        const auto& result = answer.value();
        ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
        const double error = geom2d::kRelativeNearestError * 6.0 * scale;
        const auto nearest = geom2d::nearest(ellipse, result.onFirst.point);
        ASSERT_TRUE(nearest.hasValue());
        nearPoint(nearest.value().point, result.onFirst.point, 2.0 * error);
        const Point2 radial{result.center.x - result.onFirst.point.x,
                            result.center.y - result.onFirst.point.y};
        const Point2 tangent{-4.0 * result.onFirst.point.y, result.onFirst.point.x};
        EXPECT_LE(std::fabs((tangent.x * radial.x) + (tangent.y * radial.y)),
                  4.0 * error * robust::hypot(tangent.x, tangent.y));
        EXPECT_LT((tangent.x * radial.y) - (tangent.y * radial.x), 0.0);
        EXPECT_LE(std::fabs(robust::hypot(radial.x, radial.y) - scale), 2.0 * error);
        checkSwap(ellipse, pickFirst, segment, pickSecond, scale, result, error);
    }
}

TEST(AnyFillet, AStartRayHasNoArbitraryParameterCutoff) {
    const geom2d::Spline spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const geom2d::Segment segment{{-100, -200}, {-100, 100}};
    const auto result =
        geom2d::fillet(AnyCurve{spline}, {1, 0.875}, AnyCurve{segment}, {-100, 0}, 1);
    ASSERT_TRUE(result.hasValue());
    ASSERT_EQ(result.value().outcome, geom2d::TangencyOutcome::found);
    EXPECT_EQ(result.value().onFirst.position.location, geom2d::Location::beforeStart);
    EXPECT_LT(result.value().onFirst.position.parameter, -10.0);
    EXPECT_EQ(result.value().keepFirst, geom2d::KeptPart::toEnd);
}

TEST(AnyFillet, InputOrderAndBothPickDomainsAreCheckedBeforeConstruction) {
    const AnyCurve ellipse = geom2d::Ellipse{{0, 0}, {6, 0}, 0.5};
    const AnyCurve segment = geom2d::Segment{{5, -6}, {5, 6}};
    const double outside =
        std::nextafter(robust::kMaxCoordinate, std::numeric_limits<double>::infinity());
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const auto first = geom2d::fillet(ellipse, {outside, 0}, segment, {nan, 0}, 1);
    ASSERT_FALSE(first.hasValue());
    EXPECT_EQ(first.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
    EXPECT_EQ(first.diagnosis().input, 3U);
    const auto second = geom2d::fillet(ellipse, {0, -3}, segment, {0, outside}, 1);
    ASSERT_FALSE(second.hasValue());
    EXPECT_EQ(second.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
    EXPECT_EQ(second.diagnosis().input, 4U);
}

TEST(AnyFillet, ZeroRadiusDoesNotChooseAPartWhenTheSplinePickIsTheCorner) {
    const AnyCurve spline = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const AnyCurve segment = geom2d::Segment{{4, -2}, {4, 4}};
    const auto result = geom2d::fillet(spline, {4, 2}, segment, {4, 4}, 0);
    ASSERT_TRUE(result.hasValue());
    EXPECT_EQ(result.value().outcome, geom2d::TangencyOutcome::ambiguousPick);
}

TEST(AnyFillet, StationaryStartUsesItsFirstNonzeroDerivative) {
    const AnyCurve spline =
        geom2d::Spline{3, {0, 0, 0, 0, 1, 1, 1, 1}, {{0, 0}, {0, 0}, {0, 0}, {8, 0}}, {}};
    const AnyCurve segment = geom2d::Segment{{4, -2}, {4, 4}};
    const auto answer = geom2d::fillet(spline, {2, 0}, segment, {4, 2}, 1);
    ASSERT_TRUE(answer.hasValue());
    const auto& result = answer.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    const double error = 8.0 * geom2d::kRelativeNearestError;
    nearPoint(result.center, {3, 1}, error);
    nearPoint(result.onFirst.point, {3, 0}, error);
    nearPoint(result.onSecond.point, {4, 1}, error);
}

TEST(AnyFillet, IdenticalExtendedCurvesHaveAContinuumOnTheSameSide) {
    const AnyCurve ellipse = geom2d::Ellipse{{0, 0}, {6, 0}, 0.5};
    const auto a = geom2d::fillet(ellipse, {0, 5}, ellipse, {5, 5}, 1);
    ASSERT_TRUE(a.hasValue());
    EXPECT_EQ(a.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
    const AnyCurve spline = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const auto b = geom2d::fillet(spline, {2, 3}, spline, {6, 3}, 1);
    ASSERT_TRUE(b.hasValue());
    EXPECT_EQ(b.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
}

TEST(AnyFillet, StraightSplinesRetainTheCircularEnclosingCandidates) {
    const Curve circle = geom2d::Circle{{0, 0}, 1};
    const Curve line = geom2d::Segment{{2, -10}, {2, 10}};
    const AnyCurve spline = geom2d::Spline{1, {0, 0, 1, 1}, {{2, -10}, {2, 10}}, {}};
    for (const double radius : {0.5, 1.0, 3.0}) {
        for (const double y : {-4.0, 4.0}) {
            const Point2 nearCircle{0, y};
            const Point2 nearLine{2, y};
            const auto old = geom2d::fillet(circle, nearCircle, line, nearLine, radius);
            const auto any = geom2d::fillet(widen(circle), nearCircle, spline, nearLine, radius);
            ASSERT_TRUE(old.hasValue());
            ASSERT_TRUE(any.hasValue());
            if (radius == 0.5) {
                // The two loci touch: existence and the diameter tie are in
                // the band. With a returned candidate its points still have
                // to meet the declared construction error.
                ASSERT_TRUE(any.value().outcome == geom2d::TangencyOutcome::none ||
                            any.value().outcome == geom2d::TangencyOutcome::found);
                if (any.value().outcome == geom2d::TangencyOutcome::none) {
                    continue;
                }
                nearPoint(any.value().center, {1.5, 0}, 16.0 * geom2d::kRelativeNearestError);
                continue;
            }
            ASSERT_EQ(old.value().outcome, any.value().outcome);
            if (old.value().outcome == geom2d::TangencyOutcome::found) {
                nearPoint(old.value().center, any.value().center,
                          16.0 * geom2d::kRelativeNearestError);
                nearPoint(old.value().onFirst.point, any.value().onFirst.point,
                          16.0 * geom2d::kRelativeNearestError);
                EXPECT_EQ(old.value().keepFirst, any.value().keepFirst);
                EXPECT_EQ(old.value().keepSecond, any.value().keepSecond);
            }
        }
    }
}

TEST(AnyFillet, AFilletMayEncloseAnOrdinaryCarryingCircle) {
    const AnyCurve circle = geom2d::Circle{{0, 0}, 1};
    const AnyCurve spline = geom2d::Spline{1, {0, 0, 1, 1}, {{2, -10}, {2, 10}}, {}};
    const auto answer = geom2d::fillet(circle, {0, -1}, spline, {2, 2}, 3);
    ASSERT_TRUE(answer.hasValue());
    const auto& result = answer.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    const double root = std::numbers::sqrt3;
    const double error = 10.0 * geom2d::kRelativeNearestError;
    nearPoint(result.center, {-1, root}, error);
    nearPoint(result.onFirst.point, {0.5, -0.5 * root}, error);
    nearPoint(result.onSecond.point, {2, root}, error);
}

TEST(AnyFillet, CircleSideFollowsLocalCurvatureRatherThanItsCenter) {
    const AnyCurve ellipse = geom2d::Ellipse{{0, 0}, {10, 0}, 0.2};
    const AnyCurve line = geom2d::Segment{{8.05, -5}, {8.05, 5}};
    const auto answer = geom2d::fillet(ellipse, {9.5, 0}, line, {8.05, 0.1}, 1);
    ASSERT_TRUE(answer.hasValue());
    const auto& result = answer.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    const double error = 1e-9;
    nearPoint(result.center, {9.05, 0.2756179641}, error);
    nearPoint(result.onFirst.point, {9.6332091433, -0.5367040749}, error);
}

TEST(AnyFillet, SplineCircleSideFollowsLocalCurvatureRatherThanItsCenter) {
    const AnyCurve spline = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const AnyCurve line = geom2d::Segment{{-20, -7.97}, {30, -7.97}};
    const auto answer = geom2d::fillet(spline, {2.88, 1.8}, line, {4.23, -7.97}, 5);
    ASSERT_TRUE(answer.hasValue());
    const auto& result = answer.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    constexpr double kError = 1e-9;
    nearPoint(result.center, {4.2403856970, -2.97}, kError);
    nearPoint(result.onFirst.point, {2.0432781173, 1.5214049342}, kError);
}

TEST(AnyFillet, EquivalentCarriersGiveInfinitelyManyCirclesImmediately) {
    const auto infinitelyMany = [](const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                                   Point2 pickSecond, double radius) {
        const FilletDeadline deadline;
        const auto answer = geom2d::fillet(first, pickFirst, second, pickSecond, radius);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
    };
    infinitelyMany(geom2d::Ellipse{{0, 0}, {6, 0}, 0.5}, {0, 1},
                   geom2d::Ellipse{{0, 0}, {-6, 0}, 0.5}, {1, 1}, 1);
    infinitelyMany(geom2d::Ellipse{{0, 0}, {6, 0}, 1}, {0, 1}, geom2d::Circle{{0, 0}, 6}, {1, 1},
                   1);
    infinitelyMany(geom2d::Ellipse{{0, 0}, {6, 0}, 1}, {0, 4.5}, geom2d::Circle{{0, 0}, 4},
                   {0, 5.5}, 1);

    const geom2d::Spline spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const geom2d::Spline scaled{2, {0, 0, 0, 2, 2, 2}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const geom2d::Spline reversed{2, {0, 0, 0, 1, 1, 1}, {{8, 0}, {4, 4}, {0, 0}}, {}};
    infinitelyMany(spline, {2, 3}, scaled, {6, 3}, 0.5);
    infinitelyMany(spline, {2, 0.5}, reversed, {6, 0.5}, 0.5);
}

TEST(AnyFillet, AlternateAndBandCloseCarriersReturnWithoutSubdivision) {
    const auto infinitelyMany = [](const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                                   Point2 pickSecond, double radius) {
        const FilletDeadline deadline;
        const auto answer = geom2d::fillet(first, pickFirst, second, pickSecond, radius);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
    };

    const geom2d::Spline rational{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {1, 0.5, 1}};
    const geom2d::Spline scaledWeights{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {2, 1, 2}};
    infinitelyMany(rational, {2, 3}, scaledWeights, {6, 3}, 0.5);

    const geom2d::Spline parabola{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const geom2d::Spline inserted{2, {0, 0, 0, 0.5, 1, 1, 1}, {{0, 0}, {2, 2}, {6, 2}, {8, 0}}, {}};
    infinitelyMany(parabola, {2, 3}, inserted, {6, 3}, 0.5);

    infinitelyMany(geom2d::Ellipse{{0, 0}, {0.3, 0}, 1}, {0, 0.25}, geom2d::Circle{{0, 0}, 0.1},
                   {0, 0.15}, 0.1);
    infinitelyMany(geom2d::Ellipse{{0, 0}, {6, 0}, 0.5}, {0, 1},
                   geom2d::Ellipse{{0, 0}, {6, 0}, std::nextafter(0.5, 1.0)}, {1, 1}, 1);

    const geom2d::Spline thirds{2, {0, 0, 0, 1, 3, 3, 3}, {{0, 0}, {2, 4}, {6, 4}, {8, 0}}, {}};
    const geom2d::Spline tenths{
        2, {0, 0, 0, 0.1, 0.3, 0.3, 0.3}, {{0, 0}, {2, 4}, {6, 4}, {8, 0}}, {}};
    infinitelyMany(thirds, {2, 2.5}, tenths, {6, 2.5}, 0.5);
}

TEST(AnyFillet, ParabolaAndItsExactFirstHalfShareAnOffsetStretch) {
    const AnyCurve whole = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    const AnyCurve half = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {2, 2}, {4, 2}}, {}};
    for (const bool swapped : {false, true}) {
        const FilletDeadline deadline;
        const auto answer = swapped ? geom2d::fillet(half, {1, 2}, whole, {6, 3}, 0.5)
                                    : geom2d::fillet(whole, {3, 3}, half, {1, 2}, 0.5);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
    }
}

TEST(AnyFillet, RationalReparametrizationSharesAnOffsetStretch) {
    const AnyCurve first =
        geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {1, 0.5, 1}};
    const AnyCurve second =
        geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {1, 1, 4}};
    const FilletDeadline deadline;
    const auto answer = geom2d::fillet(first, {2, 3}, second, {6, 3}, 0.5);
    ASSERT_TRUE(answer.hasValue());
    EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
}

TEST(AnyFillet, InteriorOverlapsSurviveReversalTranslationAndDifferentParameterSpeeds) {
    for (const double scale : {0.25, 4.0}) {
        const auto point = [scale](double x, double y) {
            return Point2{16.0 + scale * x, -8.0 + scale * y};
        };
        const AnyCurve whole =
            geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {point(0, 0), point(4, 4), point(8, 0)}, {}};
        // de Casteljau on [1/4,3/4], then the exact rational parameter
        // change w_i -> w_i*2^i, and reversal. No whole-domain samples match.
        const AnyCurve interior = geom2d::Spline{
            2, {0, 0, 0, 1, 1, 1}, {point(6, 1.5), point(4, 2.5), point(2, 1.5)}, {4, 2, 1}};
        const FilletDeadline deadline;
        const auto answer = geom2d::fillet(whole, point(3, 3), interior, point(5, 3), 0.5 * scale);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::infinitelyMany);
    }
}

TEST(AnyFillet, APartialBandCloseStretchDoesNotNeedIdenticalCarriers) {
    const AnyCurve whole = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    constexpr double kShift = 2.0 * geom2d::kRelativeSplineBand;
    const AnyCurve close = geom2d::Spline{2,
                                          {0, 0, 0, 1, 1, 1},
                                          {{2, 1.5 + kShift}, {4, 2.5 + kShift}, {6, 1.5 + kShift}},
                                          {1, 2, 4}};
    const FilletDeadline deadline;
    const auto answer = geom2d::fillet(whole, {3, 3}, close, {5, 3}, 0.5);
    ASSERT_TRUE(answer.hasValue());
}

TEST(AnyFillet, CircleAndRationalQuarterReturnWithinTheBand) {
    const AnyCurve circle = geom2d::Circle{{0, 0}, 6};
    const AnyCurve quarter = geom2d::Spline{
        2, {0, 0, 0, 1, 1, 1}, {{6, 0}, {6, 6}, {0, 6}}, {1, std::numbers::sqrt2 / 2.0, 1}};
    const FilletDeadline deadline;
    const auto answer = geom2d::fillet(circle, {4, 4}, quarter, {3.5, 4.5}, 1);
    // The irrational weight is rounded: the band's outcome is deliberately free.
    ASSERT_TRUE(answer.hasValue());
}

TEST(AnyFillet, EllipseAndRationalQuarterReturnWithinTheBand) {
    const AnyCurve ellipse = geom2d::Ellipse{{0, 0}, {6, 0}, 0.5};
    const AnyCurve quarter = geom2d::Spline{
        2, {0, 0, 0, 1, 1, 1}, {{6, 0}, {6, 3}, {0, 3}}, {1, std::numbers::sqrt2 / 2.0, 1}};
    const FilletDeadline deadline;
    const auto answer = geom2d::fillet(ellipse, {4, 1.5}, quarter, {3, 2}, 0.5);
    ASSERT_TRUE(answer.hasValue());
}

TEST(AnyFillet, InclinedBandCloseCircularStretchReturnsPromptly) {
    // A short rational arc around 45 degrees, including separations near
    // the edge of delta. Neither Cartesian coordinate measures its normal gap.
    constexpr double kFrom = 13.0 / 32.0;
    constexpr double kTo = 27.0 / 64.0;
    constexpr double kW0 = 1.0 + kFrom * kFrom;
    constexpr double kW1 = 1.0 + kFrom * kTo;
    constexpr double kW2 = 1.0 + kTo * kTo;
    for (const double fraction : {0.75, 0.99, 1.0}) {
        const double radius = 6.0 + 6.0 * fraction * geom2d::kRelativeSplineBand;
        const AnyCurve arc =
            geom2d::Spline{2,
                           {0, 0, 0, 1, 1, 1},
                           {{radius * (1.0 - kFrom * kFrom) / kW0, radius * 2.0 * kFrom / kW0},
                            {radius * (1.0 - kFrom * kTo) / kW1, radius * (kFrom + kTo) / kW1},
                            {radius * (1.0 - kTo * kTo) / kW2, radius * 2.0 * kTo / kW2}},
                           {kW0, kW1, kW2}};
        const FilletDeadline deadline;
        const auto answer =
            geom2d::fillet(AnyCurve{geom2d::Circle{{0, 0}, 6}}, {4, 4}, arc, {4, 4}, 1);
        ASSERT_TRUE(answer.hasValue());
    }
}

// Release checks the performance regression; Debug and the sanitizer build
// still have a hard liveness limit, allowing for their unoptimized arithmetic.
#if defined(__SANITIZE_ADDRESS__)
constexpr bool kAddressSanitizer = true;
#elif defined(__has_feature)
constexpr bool kAddressSanitizer = __has_feature(address_sanitizer);
#else
constexpr bool kAddressSanitizer = false;
#endif

#ifdef NDEBUG
constexpr auto kCrossingDeadline = std::chrono::seconds(2);
constexpr auto kSeparatedDeadline = std::chrono::seconds(5);
// The three searches take about 6 s in all on an idle machine. The limit is wall
// clock time for each of them, and 10 s were too few on a busy Windows runner of
// the CI: 30 s still stop a search that does not end.
constexpr auto kTransverseDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 30);
#else
constexpr auto kCrossingDeadline = std::chrono::seconds(60);
constexpr auto kSeparatedDeadline = std::chrono::seconds(60);
constexpr auto kTransverseDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 60);
#endif

TEST(AnyFillet, ATransverseCellDoesNotHideTheNearestCandidate) {
    // Independent values from raccordo-qualsiasi-ellisse-pezzo and its swapped
    // corpus case: the first crossing visited is the more distant candidate.
    const AnyCurve ellipse = geom2d::Ellipse{{0, 0}, {6, 0}, 0.5};
    const AnyCurve piece = geom2d::PolylineSegment{{-8, 4}, {-3, -4}, -0.3};
    for (const bool swapped : {false, true}) {
        SCOPED_TRACE(swapped);
        const FilletDeadline deadline(kSeparatedDeadline);
        const auto answer = swapped ? geom2d::fillet(piece, {-4.3, 0.75}, ellipse, {-6, 0}, 1)
                                    : geom2d::fillet(ellipse, {-6, 0}, piece, {-4.3, 0.75}, 1);
        ASSERT_TRUE(answer.hasValue());
        ASSERT_EQ(answer.value().outcome, geom2d::TangencyOutcome::found);
        nearPoint(answer.value().center, {-4.99918512144277, -0.02856054909177138}, 4.6e-13);
    }
}

// These cases search all offset branches and repeatedly subtract almost
// equal algebraic anchors. Keep a hard limit in every configuration, with
// room for unoptimized and instrumented interval arithmetic.
#ifdef NDEBUG
constexpr auto kBracketedTransverseDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 20);
#else
constexpr auto kBracketedTransverseDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 120);
#endif

// Exact inputs and the independent centre are from the round-six review.
// These crossings used to leave a certified cell in the midpoint Newton
// iteration, then spend more than 600/300 seconds enumerating PS4 cells.
TEST(AnyFillet, TransverseQuadraticCrossingSurvivesADivergingMidpointNewton) {
    const geom2d::Spline first{2,
                               {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                               {{0x1.c5dffe7de9292p+2, 0x1.ff2d6f97e1df7p+2},
                                {0x1.9cb864f794f31p+2, 0x1.f481ab44d409ap+2},
                                {0x1.03488d194914ep+1, 0x1.1a48352adf463p+1},
                                {0x1.d5301404544aap+2, 0x1.7d3ae0580e17ep+2},
                                {0x1.823c8b33e0703p+2, 0x1.30a2ce80a6ea3p+1}},
                               {}};
    const geom2d::Spline second{2,
                                {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                                {{0x1.c5e00b366efeep+2, 0x1.ff2d6b8127bd1p+2},
                                 {0x1.9cb871d435ee8p+2, 0x1.f481a6a2d9e3fp+2},
                                 {0x1.0348b0526cce2p+1, 0x1.1a48246b481bap+1},
                                 {0x1.d53022748a182p+2, 0x1.7d3adc7523e09p+2},
                                 {0x1.823c9caaa0d9ap+2, 0x1.30a2c4897a62ep+1}},
                                {}};
    // This exact review fixture is not an approximation of 1/sqrt(pi).
    // NOLINTNEXTLINE(modernize-use-std-numbers)
    constexpr double kRadius = 0.56376211664321507;
    const FilletDeadline deadline(kBracketedTransverseDeadline);
    const auto answer =
        geom2d::fillet(AnyCurve{first}, {2.1807070268521791, 3.2438733396882107}, AnyCurve{second},
                       {4.079570416412639, 5.9386910906639354}, kRadius);
    ASSERT_TRUE(answer.hasValue());
    ASSERT_EQ(answer.value().outcome, geom2d::TangencyOutcome::found);
    // The independently refined centre is compared within the header's
    // construction error, kRelativeNearestError times the input magnitude.
    const double error = geom2d::kRelativeNearestError * 8.0;
    nearPoint(answer.value().center, {3.506529816718235, 3.8556003445261187}, error);
}

TEST(AnyFillet, TransverseCubicCrossingSurvivesADivergingMidpointNewton) {
    const geom2d::Spline first{3,
                               {0, 0, 0, 0, 0.5, 1, 1, 1, 1},
                               {{0x1.e590ecc38f17ap+2, 0x1.ed974eb451fb8p+1},
                                {0x1.1e20db9aa12d2p+2, 0x1.916155f839496p-1},
                                {0x1.f8dcbe311562ap+1, 0x1.1e8b153fa37cdp+1},
                                {0x1.81a923c6a7e9fp+2, 0x1.39e4c8deee297p-4},
                                {0x1.5b1660de9059fp-1, 0x1.77bd911f6ce89p+0}},
                               {}};
    const geom2d::Spline second{3,
                                {0, 0, 0, 0, 0.5, 1, 1, 1, 1},
                                {{0x1.e590edd73fd0dp+2, 0x1.ed974f2025c6p+1},
                                 {0x1.1e20dfb9770c7p+2, 0x1.91613ef524788p-1},
                                 {0x1.f8dcc38ceb3e9p+1, 0x1.1e8b0e73cf0a5p+1},
                                 {0x1.81a92898df208p+2, 0x1.39e473608a7p-4},
                                 {0x1.5b167c69ed4ddp-1, 0x1.77bd76964971cp+0}},
                                {}};
    const FilletDeadline deadline(kBracketedTransverseDeadline);
    const auto answer =
        geom2d::fillet(AnyCurve{first}, {4.5944970019588931, 6.6884757186890562}, AnyCurve{second},
                       {0.62592280802183398, 7.6109472513079739}, 0.85656580132354287);
    ASSERT_TRUE(answer.hasValue());
}

TEST(AnyFillet, CertifiedTransverseSplineCellsReturnPromptly) {
    struct Case {
        geom2d::Spline first;
        geom2d::Spline second;
        Point2 firstPick;
        Point2 secondPick;
        double radius;
        bool outcomeIsFixed;
    };

    const std::vector<Case> cases{{{2,
                                    {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                                    {{0x1.5922181bcda04p+2, 0x1.bed5fe577775bp-2},
                                     {0x1.638b8e8853631p+1, 0x1.e8e216b0f2c1cp+2},
                                     {0x1.18b20211df26ap+2, 0x1.350687d4bbe28p+2},
                                     {0x1.5416b1ffa408p+0, 0x1.1453d66fe32b5p+1},
                                     {0x1.0be3d68c62d41p+1, 0x1.8b0e2b2ad9728p+2}},
                                    {}},
                                   {2,
                                    {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                                    {{0x1.592248f36d6e9p+2, 0x1.bedf898db96adp-2},
                                     {0x1.638a33b121e2bp+1, 0x1.e8e25eb1894c9p+2},
                                     {0x1.18b1ab5f6d409p+2, 0x1.35070175f1de7p+2},
                                     {0x1.5416a0c149f08p+0, 0x1.14540cff9ab39p+1},
                                     {0x1.0be2d630fe9ccp+1, 0x1.8b0e5e098242fp+2}},
                                    {}},
                                   {3.1714998433229327, 5.0324570325975522},
                                   {2.5894324343263362, 4.7234076535512024},
                                   0.99177076996611269,
                                   true},
                                  {{3,
                                    {0, 0, 0, 0, 0.5, 1, 1, 1, 1},
                                    {{0x1.5fc6a55618f03p+2, 0x1.0d8af810ecb52p+2},
                                     {0x1.20f044f14de06p+2, 0x1.5c28e34f60f4bp+2},
                                     {0x1.52d1440d71316p+2, 0x1.de2b9fbde67fbp+2},
                                     {0x1.073a8c66b3274p+1, 0x1.9501c6735ff09p+0},
                                     {0x1.0a2aa7c0b52b7p+2, 0x1.a872df1775819p+0}},
                                    {}},
                                   {3,
                                    {0, 0, 0, 0, 0.5, 1, 1, 1, 1},
                                    {{0x1.5fc6a76b4a34fp+2, 0x1.0d8afad338c14p+2},
                                     {0x1.20f0464898936p+2, 0x1.5c28e579e4068p+2},
                                     {0x1.52d1442ab0c13p+2, 0x1.de2ba260e5564p+2},
                                     {0x1.073a93be1b2a8p+1, 0x1.9501c92d57f04p+0},
                                     {0x1.0a2aab60ab99bp+2, 0x1.a872e6e57b9dcp+0}},
                                    {}},
                                   {7.7475725426782196, 2.6283292612310101},
                                   {7.3830405892336186, 1.942598922187956},
                                   0.30042054730686724,
                                   false},
                                  {{2,
                                    {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                                    {{0x1.7c4ee21bbc253p+2, 0x1.0c283b0c30b4dp+0},
                                     {0x1.02bf478c02b94p+2, 0x1.4f1aa7c3471d6p-2},
                                     {0x1.774ceca303444p-1, 0x1.6fbfd59058f7p+2},
                                     {0x1.0a7e2e192b121p+2, 0x1.8a35c8b6ea866p+0},
                                     {0x1.63f5c97c89901p+0, 0x1.44e66af320388p+2}},
                                    {}},
                                   {2,
                                    {0, 0, 0, 1.0 / 3, 2.0 / 3, 1, 1, 1},
                                    {{0x1.7c4ee142a3c66p+2, 0x1.0c2819fc33c8bp+0},
                                     {0x1.02bf4581a5689p+2, 0x1.4f1a55d4127e9p-2},
                                     {0x1.774d24160e3bfp-1, 0x1.6fbfd5ec499afp+2},
                                     {0x1.0a7e2e10c5a08p+2, 0x1.8a35b36deda14p+0},
                                     {0x1.63f5e0c6f7d58p+0, 0x1.44e66a38679c1p+2}},
                                    {}},
                                   {5.8098713064201029, 5.7223927104718291},
                                   {3.1669132003418694, 7.9493745630833805},
                                   0.80200008031320791,
                                   false}};

    for (const auto& item : cases) {
        // All branches must be searched, including candidates farther from
        // the picks. Unoptimized, instrumented arithmetic needs more time
        // than the separated-pair checks, which discard entire branches.
        const FilletDeadline deadline(kTransverseDeadline);
        const auto answer = geom2d::fillet(AnyCurve{item.first}, item.firstPick,
                                           AnyCurve{item.second}, item.secondPick, item.radius);
        ASSERT_TRUE(answer.hasValue());
        if (item.outcomeIsFixed) {
            EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::found);
        }
    }
}

TEST(AnyFillet, SmallAngleCrossingsDoNotEnumerateBandCells) {
    const geom2d::Spline parabola{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    for (const double angle : {1e-3, 1e-4, 1e-5}) {
        SCOPED_TRACE(angle);
        auto rotated = parabola;
        const auto rotation = robust::sinCos(angle);
        for (auto& point : rotated.controlPoints) {
            const double x = point.x - 4.0;
            const double y = point.y - 2.0;
            point = {4.0 + rotation.cosine * x - rotation.sine * y,
                     2.0 + rotation.sine * x + rotation.cosine * y};
        }
        const FilletDeadline deadline(kCrossingDeadline);
        const auto answer =
            geom2d::fillet(AnyCurve{parabola}, {3, 3}, AnyCurve{rotated}, {5, 3}, 0.5);
        ASSERT_TRUE(answer.hasValue());
        ASSERT_EQ(answer.value().outcome, geom2d::TangencyOutcome::found);
        // Reflection about the angle bisector puts the centre near the
        // vertex, displaced by -r*angle/2 in x (review round four).
        nearPoint(answer.value().center, {4.0 - 0.25 * angle, 2.5}, angle * angle);
    }
}

TEST(AnyFillet, SeparatedRationalSubarcsReturnPromptlyOnBothSidesOfDelta) {
    const AnyCurve parabola = geom2d::Spline{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    // All entries in the first two rows of the second table, plus the two
    // larger separations from the first table of review round four.
    for (const double k : {12.0, 16.0, 32.0, 100.0, 1000.0, 1e6, 1e9, 1e10}) {
        SCOPED_TRACE(k);
        const double shift = k * geom2d::kRelativeSplineBand;
        const AnyCurve subarc =
            geom2d::Spline{2,
                           {0, 0, 0, 1, 1, 1},
                           {{2, 1.5 + shift}, {4, 2.5 + shift}, {6, 1.5 + shift}},
                           {1, 2, 4}};
        const FilletDeadline deadline(k >= 1e9 ? kCrossingDeadline : kSeparatedDeadline);
        const auto answer = geom2d::fillet(parabola, {3, 3}, subarc, {5, 3}, 0.5);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::none);
    }
}

TEST(AnyFillet, TranslatedParabolasJustBeyondDeltaReturnPromptly) {
    const geom2d::Spline parabola{2, {0, 0, 0, 1, 1, 1}, {{0, 0}, {4, 4}, {8, 0}}, {}};
    for (const double k : {16.0, 100.0, 1e4}) {
        SCOPED_TRACE(k);
        auto translated = parabola;
        for (auto& point : translated.controlPoints) {
            point.y += k * geom2d::kRelativeSplineBand;
        }
        const FilletDeadline deadline(kSeparatedDeadline);
        const auto answer =
            geom2d::fillet(AnyCurve{parabola}, {2, 3}, AnyCurve{translated}, {6, 3}, 0.5);
        ASSERT_TRUE(answer.hasValue());
        EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::none);
    }
}

TEST(AnyFillet, ConicAndScaledRationalQuarterJustBeyondDeltaReturnPromptly) {
    for (const bool ellipse : {false, true}) {
        const std::vector<double> separations =
            ellipse ? std::vector<double>{4, 1000} : std::vector<double>{1.5, 2, 8, 1000};
        for (const double k : separations) {
            SCOPED_TRACE(ellipse);
            SCOPED_TRACE(k);
            const double factor = 1.0 + k * geom2d::kRelativeSplineBand;
            const double x = 6.0 * factor;
            const double y = (ellipse ? 3.0 : 6.0) * factor;
            const AnyCurve conic = ellipse ? AnyCurve{geom2d::Ellipse{{0, 0}, {6, 0}, 0.5}}
                                           : AnyCurve{geom2d::Circle{{0, 0}, 6}};
            const AnyCurve quarter = geom2d::Spline{
                2, {0, 0, 0, 1, 1, 1}, {{x, 0}, {x, y}, {0, y}}, {1, std::numbers::sqrt2 / 2.0, 1}};
            const FilletDeadline deadline(kSeparatedDeadline);
            const auto answer =
                geom2d::fillet(conic, ellipse ? Point2{4, 1.5} : Point2{4, 4}, quarter,
                               ellipse ? Point2{3, 2} : Point2{3.5, 4.5}, ellipse ? 0.5 : 1.0);
            ASSERT_TRUE(answer.hasValue());
            EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::none);
        }
    }
}

TEST(AnyFillet, AStationaryInitialSpanUsesTheDepartureTangent) {
    // The same parabola as RS16a, preceded by a constant span. Its start
    // ray still leaves u=0, with the velocity at departure u=1 (#336).
    const AnyCurve spline =
        geom2d::Spline{2, {0, 0, 0, 1, 1, 2, 2, 2}, {{0, 0}, {0, 0}, {0, 0}, {4, 4}, {8, 0}}, {}};
    const AnyCurve line = geom2d::Segment{{-3, -10}, {-3, 10}};
    const auto answer = geom2d::fillet(spline, {1, 0.875}, line, {-3, 0}, 1);
    ASSERT_TRUE(answer.hasValue());
    const auto& result = answer.value();
    ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
    const double error = 10.0 * geom2d::kRelativeNearestError;
    nearPoint(result.center, {-2, -2.0 + std::numbers::sqrt2}, error);
    EXPECT_EQ(result.onFirst.position.location, geom2d::Location::beforeStart);
    EXPECT_NEAR(result.onFirst.position.parameter, (-2.0 + 0.5 * std::numbers::sqrt2) / 8.0, error);
    EXPECT_EQ(result.keepFirst, geom2d::KeptPart::toEnd);
}

TEST(AnyFillet, TheClosedSeamUsesBothOneSidedTangents) {
    // At the seam the incoming tangent is (4,0), the outgoing (-4,2).
    // (1,0.3) projects to that seam and shows opposite sides (#351).
    const AnyCurve spline =
        geom2d::Spline{1, {0, 0, 1, 2, 3, 3}, {{0, 0}, {-4, 2}, {-4, 0}, {0, 0}}, {}};
    const AnyCurve line = geom2d::Segment{{1, -3}, {1, 3}};
    const auto answer = geom2d::fillet(spline, {-2, 1}, line, {1, 0.3}, 1);
    ASSERT_TRUE(answer.hasValue());
    EXPECT_EQ(answer.value().outcome, geom2d::TangencyOutcome::ambiguousPick);
}

TEST(AnyFillet, AReturnedBulgeMidpointIsExactlyInsideTheDataDomain) {
    // Rule #353 permits either outcome in this boundary band, but with
    // found the midpoint reconstructed from the returned doubles must be
    // in the domain, including values less than half an ulp beyond it.
    const Point2 center{robust::kMaxCoordinate - 1000.0, 0};
    const auto direction = robust::sinCos(0.5);
    const geom2d::exact::Dyadic limit(robust::kMaxCoordinate);
    for (int sample = 0; sample <= 40; ++sample) {
        const double radius = 999.8 + (0.01 * sample);
        const Point2 ellipseCenter{center.x - (3000.0 - radius) * direction.cosine,
                                   (3000.0 - radius) * direction.sine};
        const AnyCurve ellipse = geom2d::Ellipse{ellipseCenter, {3000, 0}, 1};
        const Point2 nearEllipse{center.x + radius * direction.cosine, -radius * direction.sine};
        const Point2 nearLine{nearEllipse.x, radius * direction.sine};
        const AnyCurve line = geom2d::Segment{
            nearLine,
            {nearLine.x - 5000.0 * direction.sine, nearLine.y + 5000.0 * direction.cosine}};
        const auto answer = geom2d::fillet(ellipse, nearEllipse, line, nearLine, radius);
        if (!answer.hasValue()) {
            EXPECT_EQ(answer.diagnosis().code, geom2d::DiagnosisCode::outOfDomain);
            EXPECT_EQ(answer.diagnosis().input, 2U);
            continue;
        }
        const auto& result = answer.value();
        ASSERT_EQ(result.outcome, geom2d::TangencyOutcome::found);
        const auto middle = geom2d::detail::arcMidpoint(
            geom2d::PolylineSegment{result.onFirst.point, result.onSecond.point, result.bulge});
        EXPECT_NE((middle.x - limit).sign(), robust::Sign::positive) << sample;
        EXPECT_NE((middle.x + limit).sign(), robust::Sign::negative) << sample;
        EXPECT_NE((middle.y - limit).sign(), robust::Sign::positive) << sample;
        EXPECT_NE((middle.y + limit).sign(), robust::Sign::negative) << sample;
    }
}
}  // namespace

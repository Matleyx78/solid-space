// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// fillet() of any_tangency.hpp with the point of tangency on the border of a
// piece of curve: an end of a spline, a knot, a stationary end, the end of
// the stretch of a line that the search looks at (ADR 0025, PS19). Each call
// runs under a watchdog, so a return of the defect fails the test instead of
// blocking the CI.

#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/elementary.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace geom2d = solid_space::geom2d;
namespace robust = solid_space::robust;
using geom2d::AnyCurve;
using geom2d::AnyFillet;
using geom2d::Location;
using geom2d::Point2;
using geom2d::Segment;
using geom2d::Spline;
using geom2d::TangencyOutcome;

// The limit of one call (PS19, "Test richiesti"): Release checks that the
// defect is gone; Debug and the sanitizers only check that the call ends.
#if defined(__SANITIZE_ADDRESS__)
constexpr bool kAddressSanitizer = true;
#elif defined(__has_feature)
constexpr bool kAddressSanitizer = __has_feature(address_sanitizer);
#else
constexpr bool kAddressSanitizer = false;
#endif

#ifdef NDEBUG
constexpr auto kDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 2);
#else
constexpr auto kDeadline = std::chrono::seconds(kAddressSanitizer ? 300 : 60);
#endif

// A regression must fail even if fillet never returns: an elapsed-time
// assertion after the call would leave the CI blocked until its timeout.
class FilletDeadline {
public:
    explicit FilletDeadline(std::chrono::seconds limit)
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

// A diagnosis is a failure; the answer is then an empty AnyFillet (none),
// which fails the checks of the outcome that follow.
AnyFillet filletWithin(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                       Point2 pickSecond, double radius) {
    const FilletDeadline deadline(kDeadline);
    const auto answer = geom2d::fillet(first, pickFirst, second, pickSecond, radius);
    if (!answer.hasValue()) {
        ADD_FAILURE() << "unexpected diagnosis " << answer.diagnosis().message;
        return AnyFillet{};
    }
    return answer.value();
}

double distance(Point2 a, Point2 b) {
    return robust::hypot(a.x - b.x, a.y - b.y);
}

void nearPoint(Point2 actual, Point2 expected, double error) {
    EXPECT_LE(distance(actual, expected), error)
        << "(" << actual.x << ", " << actual.y << ") instead of (" << expected.x << ", "
        << expected.y << ")";
}

// The same data moved: the knots shifted, rational weights, a scale and a
// translation (PS19, "Test richiesti"). The weights are 1, 1/2, 1 for three
// control points and 1, 1/2, 1/2, 1 for four: with positive weights the ends,
// the tangents at the ends and the image of a straight spline do not change.
struct Variant {
    const char* name = "";
    double knotShift = 0.0;
    bool rational = false;
    double scale = 1.0;
    Point2 offset{};

    [[nodiscard]] Point2 point(Point2 p) const {
        return {(p.x * scale) + offset.x, (p.y * scale) + offset.y};
    }
};

const std::vector<Variant>& variants() {
    static const std::vector<Variant> kAll{
        {"as given", 0.0, false, 1.0, {0.0, 0.0}},     {"knots 1..2", 1.0, false, 1.0, {0.0, 0.0}},
        {"knots -1..0", -1.0, false, 1.0, {0.0, 0.0}}, {"rational", 0.0, true, 1.0, {0.0, 0.0}},
        {"scale 1e-3", 0.0, false, 1e-3, {0.0, 0.0}},  {"scale 1e4", 0.0, false, 1e4, {0.0, 0.0}},
        {"translated", 0.0, false, 1.0, {1e5, 5e4}},
    };
    return kAll;
}

// A clamped spline with no inner knots: one Bezier span on [0, 1].
Spline bezier(std::vector<Point2> points) {
    const int degree = static_cast<int>(points.size()) - 1;
    std::vector<double> knots(points.size(), 0.0);
    knots.insert(knots.end(), points.size(), 1.0);
    return Spline{degree, std::move(knots), std::move(points), {}};
}

Spline reversed(Spline spline) {
    std::ranges::reverse(spline.controlPoints);
    return spline;
}

Spline moved(const Spline& spline, const Variant& variant) {
    Spline result = spline;
    for (auto& knot : result.knots) {
        knot += variant.knotShift;
    }
    for (auto& point : result.controlPoints) {
        point = variant.point(point);
    }
    if (variant.rational && result.controlPoints.size() > 2) {
        result.weights.assign(result.controlPoints.size(), 0.5);
        result.weights.front() = 1.0;
        result.weights.back() = 1.0;
    }
    return result;
}

// The largest coordinate of the data, for the errors of the contract.
double magnitudeOf(const std::vector<Point2>& points, double radius) {
    double result = radius;
    for (const auto& p : points) {
        result = std::max({result, std::fabs(p.x), std::fabs(p.y)});
    }
    return result;
}

// kRelativeNearestError * max(N, |p|) for the returned points, doubled for
// the comparison with a value computed apart.
double errorFor(double magnitude) {
    return 2.0 * geom2d::kRelativeNearestError * magnitude;
}

// Swapping the inputs swaps the results (PS19, "Test richiesti").
void expectSwapped(const AnyFillet& direct, const AnyFillet& swapped, double error) {
    ASSERT_EQ(direct.outcome, swapped.outcome);
    if (direct.outcome != TangencyOutcome::found) {
        return;
    }
    nearPoint(swapped.center, direct.center, error);
    nearPoint(swapped.onFirst.point, direct.onSecond.point, error);
    nearPoint(swapped.onSecond.point, direct.onFirst.point, error);
    EXPECT_EQ(swapped.onFirst.position.location, direct.onSecond.position.location);
    EXPECT_EQ(swapped.onSecond.position.location, direct.onFirst.position.location);
    EXPECT_EQ(swapped.keepFirst, direct.keepSecond);
    EXPECT_EQ(swapped.keepSecond, direct.keepFirst);
}

// An independent reference for a Bezier span and the segment from (0, 0)
// on the y axis, both picks showing the side x > 0 of the segment and the
// side above the span: the centres lie on x = r, at C(u) + r n(u) with n the
// unit normal pointing up. Long double, with the roots of x(u) - r bracketed
// on a fine grid and bisected; the candidate nearest the picks.
struct Reference {
    Point2 center;
    Point2 onSpline;
    Point2 onSegment;
};

std::optional<Reference> reference(const std::vector<Point2>& points, double radius,
                                   Point2 pickSpline, Point2 pickSegment) {
    using Real = long double;
    const auto jet = [&points](Real u) {
        std::vector<std::pair<Real, Real>> work;
        work.reserve(points.size());
        for (const auto& p : points) {
            work.emplace_back(p.x, p.y);
        }
        const std::size_t n = work.size() - 1;
        std::pair<Real, Real> velocity{0, 0};
        for (std::size_t level = 1; level <= n; ++level) {
            if (level == n) {
                velocity = {static_cast<Real>(n) * (work[1].first - work[0].first),
                            static_cast<Real>(n) * (work[1].second - work[0].second)};
            }
            for (std::size_t i = 0; i + level <= n; ++i) {
                work[i] = {((1 - u) * work[i].first) + (u * work[i + 1].first),
                           ((1 - u) * work[i].second) + (u * work[i + 1].second)};
            }
        }
        return std::pair{work[0], velocity};
    };
    const auto centre = [&](Real u) {
        const auto [point, velocity] = jet(u);
        const Real speed = std::hypot(velocity.first, velocity.second);
        Real nx = -velocity.second / speed;
        Real ny = velocity.first / speed;
        if (ny < 0) {
            nx = -nx;
            ny = -ny;
        }
        return std::pair{std::pair{point.first + (radius * nx), point.second + (radius * ny)},
                         point};
    };
    const auto gap = [&](Real u) {
        return centre(u).first.first - radius;
    };
    std::optional<Reference> best;
    Real bestScore = std::numeric_limits<Real>::infinity();
    constexpr int kSteps = 4096;
    for (int i = 0; i < kSteps; ++i) {
        Real lo = (static_cast<Real>(i) + 0.5L) / kSteps;
        Real hi = (static_cast<Real>(i) + 1.5L) / kSteps;
        if (i + 1 == kSteps || (gap(lo) > 0) == (gap(hi) > 0)) {
            continue;
        }
        for (int step = 0; step < 200; ++step) {
            const Real middle = (lo + hi) / 2;
            if ((gap(middle) > 0) == (gap(lo) > 0)) {
                lo = middle;
            } else {
                hi = middle;
            }
        }
        const auto [c, p] = centre((lo + hi) / 2);
        const Reference value{{radius, static_cast<double>(c.second)},
                              {static_cast<double>(p.first), static_cast<double>(p.second)},
                              {0.0, static_cast<double>(c.second)}};
        const Real score =
            std::pow(p.first - pickSpline.x, 2) + std::pow(p.second - pickSpline.y, 2) +
            std::pow(Real{0} - pickSegment.x, 2) + std::pow(c.second - pickSegment.y, 2);
        if (score < bestScore) {
            bestScore = score;
            best = value;
        }
    }
    return best;
}

// The fillet of a spline with the segment (0,0)-(0,10), picked as in the
// table of #482: the spline in (8,0), the segment in (0,8). Swapped too.
struct Picked {
    AnyFillet direct;
    AnyFillet swapped;
};

Picked withSegment(const Spline& spline, const Variant& variant, double radius) {
    const Segment segment{variant.point({0, 0}), variant.point({0, 10})};
    const Point2 pickSpline = variant.point({8, 0});
    const Point2 pickSegment = variant.point({0, 8});
    return {filletWithin(spline, pickSpline, segment, pickSegment, radius),
            filletWithin(segment, pickSegment, spline, pickSpline, radius)};
}

// The fillet consumes the spline whole: found, centre (10, 10), tangency in
// (10, 0) read at the end of the spline (ADR 0025, point 3).
void expectConsumed(const Spline& base, bool startAtTangency) {
    for (const auto& variant : variants()) {
        SCOPED_TRACE(variant.name);
        const Spline spline = moved(base, variant);
        const double radius = 10.0 * variant.scale;
        const double error =
            errorFor(magnitudeOf({variant.point({0, 0}), variant.point({0, 10}),
                                  variant.point({10, 10}), variant.point({10, -3})},
                                 radius));
        const auto answer = withSegment(spline, variant, radius);
        const auto& value = answer.direct;
        ASSERT_EQ(value.outcome, TangencyOutcome::found);
        nearPoint(value.center, variant.point({10, 10}), error);
        nearPoint(value.onFirst.point, variant.point({10, 0}), error);
        nearPoint(value.onSecond.point, variant.point({0, 10}), error);
        EXPECT_EQ(value.onFirst.position.location,
                  startAtTangency ? Location::atStart : Location::atEnd);
        EXPECT_EQ(value.onFirst.position.parameter,
                  startAtTangency ? spline.knots.front() : spline.knots.back());
        expectSwapped(value, answer.swapped, error);
    }
}

// A fillet away from the ends of a Bezier span against the segment, compared
// with the independent reference.
void expectReference(const std::vector<Point2>& points, double radius) {
    const auto expected = reference(points, radius, {8, 0}, {0, 8});
    if (!expected) {
        FAIL() << "no reference centre";
    }
    const Reference& centre = *expected;
    const auto answer = withSegment(bezier(points), variants().front(), radius);
    const auto& value = answer.direct;
    ASSERT_EQ(value.outcome, TangencyOutcome::found);
    const double error = errorFor(magnitudeOf(points, std::max(radius, 10.0)));
    nearPoint(value.center, centre.center, error);
    nearPoint(value.onFirst.point, centre.onSpline, error);
    nearPoint(value.onSecond.point, centre.onSegment, error);
    expectSwapped(value, answer.swapped, error);
}

struct TableRow {
    const char* name;
    std::vector<Point2> points;
    bool straight;
};

// The table of #482: the spline (as given and reversed) against the segment.
const std::vector<TableRow>& table() {
    static const std::vector<TableRow> kRows{
        {"straight degree 1", {{10, 0}, {0, 0}}, true},
        {"straight degree 2", {{10, 0}, {5, 0}, {0, 0}}, true},
        {"straight degree 3", {{10, 0}, {7, 0}, {3, 0}, {0, 0}}, true},
        {"curved degree 2", {{10, 0}, {5, 0}, {0, -2}}, false},
        {"curved degree 3", {{10, 0}, {7, 0}, {3, -1}, {0, -3}}, false},
    };
    return kRows;
}

TEST(AnyFilletEnds, TheTableOf482AnswersWithTheContract) {
    for (const auto& row : table()) {
        for (const bool reverse : {false, true}) {
            SCOPED_TRACE(std::string(row.name) + (reverse ? ", reversed" : ""));
            auto points = row.points;
            if (reverse) {
                std::ranges::reverse(points);
            }
            // Radius 10: the tangency is the end (10, 0), the spline is
            // consumed whole, under every variant.
            expectConsumed(bezier(points), !reverse);
            for (const double radius : {9.9, 5.0, 1.0}) {
                SCOPED_TRACE(radius);
                if (!row.straight) {
                    expectReference(points, radius);
                    continue;
                }
                const auto answer = withSegment(bezier(points), variants().front(), radius);
                const auto& value = answer.direct;
                ASSERT_EQ(value.outcome, TangencyOutcome::found);
                const double error = errorFor(10.0);
                nearPoint(value.center, {radius, radius}, error);
                nearPoint(value.onFirst.point, {radius, 0}, error);
                nearPoint(value.onSecond.point, {0, radius}, error);
                EXPECT_EQ(value.onFirst.position.location, Location::inside);
                expectSwapped(value, answer.swapped, error);
            }
        }
    }
}

TEST(AnyFilletEnds, TwoSplinesConsumedWhole) {
    const Spline first = bezier({{10, 0}, {5, 0}, {0, -2}});
    const Spline second = bezier({{0, 10}, {0, 5}, {-2, 0}});
    const auto direct = filletWithin(first, {8, 0}, second, {0, 8}, 10);
    const auto swapped = filletWithin(second, {0, 8}, first, {8, 0}, 10);
    ASSERT_EQ(direct.outcome, TangencyOutcome::found);
    const double error = errorFor(10.0);
    nearPoint(direct.center, {10, 10}, error);
    nearPoint(direct.onFirst.point, {10, 0}, error);
    nearPoint(direct.onSecond.point, {0, 10}, error);
    EXPECT_EQ(direct.onFirst.position.location, Location::atStart);
    EXPECT_EQ(direct.onSecond.position.location, Location::atStart);
    EXPECT_EQ(direct.onFirst.position.parameter, 0.0);
    EXPECT_EQ(direct.onSecond.position.parameter, 0.0);
    expectSwapped(direct, swapped, error);
}

TEST(AnyFilletEnds, StationaryEnds) {
    // The first two control points are the same point: the velocity of the
    // spline vanishes at the tangency (10, 0). Curved, the normal turns
    // there; straight, the locus of the centres folds onto itself.
    const std::vector<Point2> curved{{10, 0}, {10, 0}, {5, 0}, {0, -2}};
    const std::vector<Point2> straight{{10, 0}, {10, 0}, {0, 0}, {0, 0}};
    for (const bool reverse : {false, true}) {
        SCOPED_TRACE(reverse ? "reversed" : "as given");
        auto points = curved;
        if (reverse) {
            std::ranges::reverse(points);
        }
        expectConsumed(bezier(points), !reverse);
        expectReference(points, 5.0);
    }
    expectConsumed(bezier(straight), true);
    for (const auto& variant : variants()) {
        SCOPED_TRACE(variant.name);
        const double radius = 5.0 * variant.scale;
        const auto answer = withSegment(moved(bezier(straight), variant), variant, radius);
        const auto& value = answer.direct;
        ASSERT_EQ(value.outcome, TangencyOutcome::found);
        const double error = errorFor(magnitudeOf(
            {variant.point({0, 0}), variant.point({10, 10}), variant.point({10, 0})}, radius));
        nearPoint(value.center, variant.point({5, 5}), error);
        nearPoint(value.onFirst.point, variant.point({5, 0}), error);
        nearPoint(value.onSecond.point, variant.point({0, 5}), error);
        expectSwapped(value, answer.swapped, error);
    }
    // The other variants of the curved spline with the radius 5: found, with
    // a circle of the radius through the two points of tangency.
    for (const auto& variant : variants()) {
        SCOPED_TRACE(variant.name);
        const double radius = 5.0 * variant.scale;
        const auto answer = withSegment(moved(bezier(curved), variant), variant, radius);
        const auto& value = answer.direct;
        ASSERT_EQ(value.outcome, TangencyOutcome::found);
        const double error = errorFor(magnitudeOf(
            {variant.point({0, 0}), variant.point({10, 10}), variant.point({10, -2})}, radius));
        EXPECT_NEAR(distance(value.center, value.onFirst.point), radius, 2.0 * error);
        EXPECT_NEAR(distance(value.center, value.onSecond.point), radius, 2.0 * error);
        EXPECT_NEAR(value.onSecond.point.x, variant.offset.x, error);
        expectSwapped(value, answer.swapped, error);
    }
}

TEST(AnyFilletEnds, TheRadiusJustBelowAndAboveTheEnd) {
    // The spline of degree 1 of #482: the tangency at (r, 0) lies on the
    // spline below 10 and beyond its start, on its ray, above 10, farther than
    // delta from the end: there the fillet would turn back (rule 5).
    for (const bool reverse : {false, true}) {
        SCOPED_TRACE(reverse ? "reversed" : "as given");
        Spline spline = bezier({{10, 0}, {0, 0}});
        if (reverse) {
            spline = reversed(spline);
        }
        const auto below = withSegment(spline, variants().front(), 10.0 - 1e-6);
        ASSERT_EQ(below.direct.outcome, TangencyOutcome::found);
        nearPoint(below.direct.center, {10.0 - 1e-6, 10.0 - 1e-6}, errorFor(10.0));
        EXPECT_EQ(below.direct.onFirst.position.location, Location::inside);
        expectSwapped(below.direct, below.swapped, errorFor(10.0));
        const auto above = withSegment(spline, variants().front(), 10.0 + 1e-6);
        EXPECT_EQ(above.direct.outcome, TangencyOutcome::radiusTooLarge);
        EXPECT_EQ(above.swapped.outcome, TangencyOutcome::radiusTooLarge);
    }
}

TEST(AnyFilletEnds, NoTangencyBeyondACorner) {
    // A spline of degree 1 with a corner in (10, 0): the tangency on its
    // first piece would be beyond the corner with the radii 10.1 and 12, and
    // the wider pieces of the search must not make one there (rule 3).
    const Spline spline{1, {0, 0, 1, 2, 2}, {{0, 0}, {10, 0}, {10, -10}}, {}};
    const Segment segment{{0, 0}, {0, 20}};
    for (const double radius : {10.1, 12.0, 9.0}) {
        SCOPED_TRACE(radius);
        const auto direct = filletWithin(spline, {8, 0}, segment, {0, 8}, radius);
        const auto swapped = filletWithin(segment, {0, 8}, spline, {8, 0}, radius);
        if (radius > 10.0) {
            EXPECT_EQ(direct.outcome, TangencyOutcome::none);
            EXPECT_EQ(swapped.outcome, TangencyOutcome::none);
            continue;
        }
        ASSERT_EQ(direct.outcome, TangencyOutcome::found);
        nearPoint(direct.center, {9, 9}, errorFor(20.0));
        nearPoint(direct.onFirst.point, {9, 0}, errorFor(20.0));
        expectSwapped(direct, swapped, errorFor(20.0));
    }
}

}  // namespace

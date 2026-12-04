// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The cases of nearest() (spline.hpp), tangentsFrom() and perpendicularFeet()
// (any_tangency.hpp): stage 0.4, package PS7.
//
// The properties of the cases in the band (the PS7 card, "Casi di verifica")
// compare the result with a datum of the case, so the operation reads them from
// the expected result of its own case (the one whose input it was given):
// - "distanza_minima", the exact distance d* from the curve: the operation
//   gives that same datum back when the returned distance lies between
//   d* - error and d* + 2 error, and the distance otherwise, so the case fails
//   with both numbers;
// - "sulla_curva": true when pointAt() of the returned parameter lies within
//   the error of the returned point (computed, not read);
// - "contiene", a point with a tolerance: the operation gives back the
//   returned point nearest to it (as the snap of AutoCAD takes the one nearest
//   the cursor, ADR 0022, "I casi della richiesta"), which the comparison then
//   checks against the tolerance.
// The error is kRelativeNearestError * N, with N the largest of the magnitude
// of the spline and of the coordinates of the point.

#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace solid_space::corpus {
namespace {

// The datum `key` of the expected result of the case whose input is `input`;
// nothing outside the table of the cases (the tests below).
const Value* expectedDatum(const Value& input, std::string_view key) {
    for (const auto& testCase : cases()) {
        if (&testCase.input == &input) {
            return testCase.expected.kind() == Value::Kind::group ? testCase.expected.find(key)
                                                                  : nullptr;
        }
    }
    return nullptr;
}

double nearestError(const geom2d::Spline& spline, geom2d::Point2 point) {
    const auto magnitude = geom2d::magnitude(spline);
    if (!magnitude.hasValue()) {
        throw std::runtime_error("the operation succeeded on a spline without a magnitude");
    }
    return geom2d::kRelativeNearestError *
           std::max({magnitude.value(), std::fabs(point.x), std::fabs(point.y)});
}

Value nearestOperation(const Value& input) {
    const auto spline = readSpline(field(input, "spline"));
    const auto point = readPoint(field(input, "punto"), "punto");
    const auto result = geom2d::nearest(spline, point);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& nearest = result.value();
    const double error = nearestError(spline, point);
    Value::Group output{
        {"punto", writePoint(nearest.point)},
        {"distanza", Value::number(nearest.distance)},
        {"posizione", writeSplinePosition(nearest.position)},
    };
    const auto onCurve = geom2d::pointAt(spline, nearest.position.parameter);
    bool within = false;
    if (onCurve.hasValue()) {
        const double dx = onCurve.value().x - nearest.point.x;
        const double dy = onCurve.value().y - nearest.point.y;
        within = std::sqrt((dx * dx) + (dy * dy)) <= error;
    }
    output.emplace_back("sulla_curva", Value::boolean(within));
    if (const auto* minimum = expectedDatum(input, "distanza_minima")) {
        const auto exact = minimum->representable();
        const bool inBand = exact.has_value() && nearest.distance >= *exact - error &&
                            nearest.distance <= *exact + (2.0 * error);
        output.emplace_back("distanza_minima", inBand ? *minimum : Value::number(nearest.distance));
    }
    return Value::group(std::move(output));
}

Value writeSplinePoint(const geom2d::SplinePoint& point) {
    return Value::group(
        {{"punto", writePoint(point.point)}, {"posizione", writeSplinePosition(point.position)}});
}

// The returned point nearest to `target`, the points of the stretches
// included; nothing when there is none.
std::optional<geom2d::Point2> nearestReturned(const geom2d::SplineSolutions& solutions,
                                              geom2d::Point2 target) {
    std::optional<geom2d::Point2> best;
    double bestDistance = std::numeric_limits<double>::infinity();
    const auto consider = [&](geom2d::Point2 candidate) {
        const double distance = std::hypot(candidate.x - target.x, candidate.y - target.y);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    };
    for (const auto& point : solutions.points) {
        consider(point.point);
    }
    for (const auto& stretch : solutions.stretches) {
        consider(stretch.from.point);
        consider(stretch.to.point);
    }
    return best;
}

template <typename Function>
Value solutionsOperation(const Value& input, Function function) {
    const auto spline = readSpline(field(input, "spline"));
    const auto point = readPoint(field(input, "punto"), "punto");
    const auto result = function(point, spline);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& solutions = result.value();
    Value::List points;
    for (const auto& solution : solutions.points) {
        points.push_back(writeSplinePoint(solution));
    }
    Value::List stretches;
    for (const auto& stretch : solutions.stretches) {
        stretches.push_back(Value::group({{"intera", Value::boolean(stretch.whole)},
                                          {"da", writeSplinePoint(stretch.from)},
                                          {"a", writeSplinePoint(stretch.to)}}));
    }
    Value::Group output{{"punti", Value::list(std::move(points))},
                        {"tratti", Value::list(std::move(stretches))}};
    if (const auto* target = expectedDatum(input, "contiene")) {
        const auto* const list = target->kind() == Value::Kind::list ? &target->asList() : nullptr;
        if (list == nullptr || list->size() != 2) {
            throw std::runtime_error("contiene: expected a point");
        }
        const geom2d::Point2 wanted{(*list)[0].asNumber(), (*list)[1].asNumber()};
        if (const auto found = nearestReturned(solutions, wanted)) {
            output.emplace_back("contiene", writePoint(*found));
        } else {
            output.emplace_back("contiene", Value::list({}));
        }
    }
    return Value::group(std::move(output));
}

Value tangentsFromOperation(const Value& input) {
    return solutionsOperation(input, [](geom2d::Point2 point, const geom2d::Spline& spline) {
        return geom2d::tangentsFrom(point, spline);
    });
}

Value perpendicularFeetOperation(const Value& input) {
    return solutionsOperation(input, [](geom2d::Point2 point, const geom2d::Spline& spline) {
        return geom2d::perpendicularFeet(point, spline);
    });
}

const Registration kSplineNearest("splineNearest", nearestOperation);
const Registration kSplineTangentsFrom("splineTangentsFrom", tangentsFromOperation);
const Registration kSplinePerpendicularFeet("splinePerpendicularFeet", perpendicularFeetOperation);

// Outside the table of the cases there is no expected datum: the operation
// gives the result and "sulla_curva" only.
TEST(SplineNearestOperation, InputOutsideTheTable) {
    const auto input = Value::group({
        {"spline", Value::group({{"grado", Value::integer(1)},
                                 {"nodi", Value::list({Value::number(0.0), Value::number(0.0),
                                                       Value::number(1.0), Value::number(1.0)})},
                                 {"punti_di_controllo",
                                  Value::list({writePoint({0.0, 0.0}), writePoint({4.0, 0.0})})}})},
        {"punto", writePoint({1.0, 3.0})},
    });
    const auto output = nearestOperation(input);
    ASSERT_NE(output.find("sulla_curva"), nullptr);
    EXPECT_TRUE(output.find("sulla_curva")->asBoolean());
    EXPECT_EQ(output.find("distanza_minima"), nullptr);
    const auto feet = perpendicularFeetOperation(input);
    EXPECT_EQ(feet.find("contiene"), nullptr);
    ASSERT_NE(feet.find("punti"), nullptr);
    EXPECT_EQ(feet.find("punti")->asList().size(), 1U);
}

}  // namespace
}  // namespace solid_space::corpus

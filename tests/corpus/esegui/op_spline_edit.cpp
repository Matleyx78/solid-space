// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

#include <string_view>
#include <utility>

namespace solid_space::corpus {
namespace {

const Value* expectedDatum(const Value& input, std::string_view key) {
    for (const auto& testCase : cases()) {
        if (&testCase.input == &input) {
            return testCase.expected.find(key);
        }
    }
    return nullptr;
}

Value writeSplineResult(const geom2d::Result<geom2d::Spline>& result, const Value& input) {
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& spline = result.value();
    const auto ends = geom2d::endpoints(spline);
    Value::List knots;
    for (const double knot : spline.knots) {
        knots.push_back(Value::number(knot));
    }
    Value::Group output{{"grado", Value::integer(spline.degree)},
                        {"nodi", Value::list(std::move(knots))},
                        {"numero_punti_di_controllo",
                         Value::integer(static_cast<int>(spline.controlPoints.size()))}};
    if (ends.hasValue()) {
        output.emplace_back("inizio", writePoint(ends.value().start));
        output.emplace_back("fine", writePoint(ends.value().end));
    }
    if (const auto* expectedPoints = expectedDatum(input, "punti_ai_parametri")) {
        Value::List points;
        for (const auto& expectedPoint : expectedPoints->asList()) {
            const auto& parameter = field(expectedPoint, "parametro");
            const double u = parameter.kind() == Value::Kind::exact
                                 ? parameter.representable().value()
                                 : readNumber(parameter, "parametro");
            const auto point = geom2d::pointAt(spline, u);
            if (!point.hasValue()) {
                return writeDiagnosis(point.diagnosis());
            }
            points.push_back(Value::group(
                {{"parametro", Value::number(u)}, {"punto", writePoint(point.value())}}));
        }
        output.emplace_back("punti_ai_parametri", Value::list(std::move(points)));
    }
    if (expectedDatum(input, "punti_di_controllo") != nullptr) {
        Value::List points;
        for (const auto point : spline.controlPoints) {
            points.push_back(writePoint(point));
        }
        output.emplace_back("punti_di_controllo", Value::list(std::move(points)));
    }
    return Value::group(std::move(output));
}

Value partOperation(const Value& input) {
    return writeSplineResult(geom2d::part(readSpline(field(input, "spline")),
                                          readSplinePosition(field(input, "prima"), "prima"),
                                          readSplinePosition(field(input, "seconda"), "seconda")),
                             input);
}

Value insertOperation(const Value& input) {
    return writeSplineResult(geom2d::insertKnot(readSpline(field(input, "spline")),
                                                readNumber(field(input, "parametro"), "parametro")),
                             input);
}

Value elevateOperation(const Value& input) {
    return writeSplineResult(
        geom2d::elevateDegree(readSpline(field(input, "spline")),
                              spline_data_detail::readDegree(field(input, "grado"), "grado")),
        input);
}

const Registration kPart("splinePart", partOperation);
const Registration kInsert("splineInsertKnot", insertOperation);
const Registration kElevate("splineElevateDegree", elevateOperation);

}  // namespace
}  // namespace solid_space::corpus

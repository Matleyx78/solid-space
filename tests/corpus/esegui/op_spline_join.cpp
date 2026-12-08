// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/robust/elementary.hpp"
#include "spline_data.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace solid_space::corpus {
namespace {

double segmentDistance(robust::Point2 point, robust::Point2 a, robust::Point2 b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double squared = dx * dx + dy * dy;
    const double parameter =
        squared == 0.0
            ? 0.0
            : std::clamp(((point.x - a.x) * dx + (point.y - a.y) * dy) / squared, 0.0, 1.0);
    return robust::hypot(point.x - (a.x + parameter * dx), point.y - (a.y + parameter * dy));
}

double polylineDistance(robust::Point2 point, const geom2d::Polyline& polyline) {
    double result = std::numeric_limits<double>::infinity();
    for (std::size_t i = 1; i < polyline.vertices.size(); ++i) {
        result = std::min(result, segmentDistance(point, polyline.vertices[i - 1].position,
                                                  polyline.vertices[i].position));
    }
    if (polyline.closed && polyline.vertices.size() > 1) {
        result = std::min(result, segmentDistance(point, polyline.vertices.back().position,
                                                  polyline.vertices.front().position));
    }
    return result;
}

Value joinOperation(const Value& input) {
    std::vector<geom2d::ChainPiece> pieces;
    const auto& values = field(input, "pezzi").asList();
    pieces.reserve(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) {
        pieces.push_back(readChainPiece(values[i], "pezzi[" + std::to_string(i) + "]"));
    }
    const auto result = geom2d::joinToSpline(pieces);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    Value::Group output{{"spline", writeSpline(result.value())}};
    const auto closed = geom2d::isClosed(result.value());
    if (closed.hasValue()) {
        output.emplace_back("chiusa", Value::boolean(closed.value()));
    }
    return Value::group(std::move(output));
}

Value polylineOperation(const Value& input) {
    const auto spline = readSpline(field(input, "spline"));
    const int precision = spline_data_detail::readDegree(field(input, "precisione"), "precisione");
    const auto result = geom2d::toPolyline(spline, precision);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    const auto& polyline = result.value();
    bool verticesOnCurve = true;
    for (const auto& vertex : polyline.vertices) {
        const auto found = geom2d::nearest(spline, vertex.position);
        verticesOnCurve = verticesOnCurve && found.hasValue() &&
                          found.value().distance <= geom2d::kRelativeNearestError;
    }
    const auto box = geom2d::bounds(spline).value();
    const double diagonal = robust::hypot(box.max.x - box.min.x, box.max.y - box.min.y);
    const double tolerance =
        0.004 * diagonal * std::pow(10.0, -static_cast<double>(precision) / 21.0);
    bool withinTolerance = true;
    const auto first = static_cast<std::size_t>(spline.degree);
    const auto last = spline.controlPoints.size();
    for (std::size_t span = first; span < last; ++span) {
        if (spline.knots[span] == spline.knots[span + 1]) {
            continue;
        }
        for (int sample = 0; sample <= 256; ++sample) {
            const double parameter =
                spline.knots[span] +
                (spline.knots[span + 1] - spline.knots[span]) * static_cast<double>(sample) / 256.0;
            const auto point = geom2d::pointAt(spline, parameter).value();
            withinTolerance =
                withinTolerance && polylineDistance(point, polyline) <= tolerance * (1.0 + 1e-9);
        }
    }
    return Value::group(
        {{"chiusa", Value::boolean(polyline.closed)},
         {"primo_vertice", writePoint(polyline.vertices.front().position)},
         {"ultimo_vertice", writePoint(polyline.vertices.back().position)},
         {"vertici_sulla_curva", Value::boolean(verticesOnCurve)},
         {"entro_tolleranza", Value::boolean(withinTolerance)},
         {"numero_vertici", Value::integer(static_cast<int>(polyline.vertices.size()))}});
}

const Registration kJoin("joinToSpline", joinOperation);
const Registration kPolyline("toPolyline", polylineOperation);

}  // namespace
}  // namespace solid_space::corpus

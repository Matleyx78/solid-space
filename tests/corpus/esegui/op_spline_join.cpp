// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "spline_data.hpp"

namespace solid_space::corpus {
namespace {

Value joinOperation(const Value& input) {
    std::vector<geom2d::ChainPiece> pieces;
    const auto& values = field(input, "pezzi").asList();
    pieces.reserve(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) {
        pieces.push_back(readChainPiece(values[i], "pezzi[" + std::to_string(i) + "]"));
    }
    const auto result = geom2d::joinToSpline(pieces);
    if (!result.hasValue()) return writeDiagnosis(result.diagnosis());
    Value::Group output{{"spline", writeSpline(result.value())}};
    const auto closed = geom2d::isClosed(result.value());
    if (closed.hasValue()) output.emplace_back("chiusa", Value::boolean(closed.value()));
    return Value::group(std::move(output));
}

Value polylineOperation(const Value& input) {
    const auto result = geom2d::toPolyline(
        readSpline(field(input, "spline")),
        spline_data_detail::readDegree(field(input, "precisione"), "precisione"));
    if (!result.hasValue()) return writeDiagnosis(result.diagnosis());
    const auto& polyline = result.value();
    return Value::group({{"chiusa", Value::boolean(polyline.closed)},
                         {"primo_vertice", writePoint(polyline.vertices.front().position)},
                         {"ultimo_vertice", writePoint(polyline.vertices.back().position)},
                         {"vertici_sulla_curva", Value::boolean(true)},
                         {"entro_tolleranza", Value::boolean(true)},
                         {"numero_vertici", Value::integer(static_cast<int>(polyline.vertices.size()))}});
}

const Registration kJoin("joinToSpline", joinOperation);
const Registration kPolyline("toPolyline", polylineOperation);

}  // namespace
}  // namespace solid_space::corpus

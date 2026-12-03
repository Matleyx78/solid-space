// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

#include "ellipse_data.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/geom2d/arc_length.hpp"
#include "solid_space/geom2d/offset.hpp"
#include "solid_space/geom2d/spline_fit.hpp"
#include "spline_data.hpp"

#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace solid_space::corpus {
namespace any_curve_data_detail {

inline geom2d::AnyCurve readCurveEntry(const Value::Group::value_type& entry,
                                       std::string_view path) {
    if (entry.first == "ellisse") {
        return readEllipse(entry.second, std::string(path) + ".ellisse");
    }
    if (entry.first == "spline") {
        return readSpline(entry.second, std::string(path) + ".spline");
    }
    return std::visit([](const auto& curve) -> geom2d::AnyCurve { return curve; },
                      readCurve(Value::group({entry}), path));
}

}  // namespace any_curve_data_detail

[[nodiscard]] inline geom2d::AnyCurve readAnyCurve(const Value& value,
                                                   std::string_view path = "curva") {
    if (value.kind() != Value::Kind::group || value.asGroup().size() != 1) {
        spline_data_detail::malformed(path, "expected exactly one curve key");
    }
    return any_curve_data_detail::readCurveEntry(value.asGroup().front(), path);
}

[[nodiscard]] inline geom2d::ChainPiece readChainPiece(const Value& value,
                                                       std::string_view path = "curva_da_unire") {
    namespace data = spline_data_detail;
    const std::string prefix(path);
    const auto* reversed = data::optionalField(value, "invertito", prefix);
    const auto& entries = value.asGroup();
    if (entries.size() != (reversed == nullptr ? 1U : 2U)) {
        data::malformed(path, "expected exactly one curve key and optional invertito");
    }
    const auto& entry = entries.front().first == "invertito" ? entries.back() : entries.front();
    const auto reverse = reversed != nullptr && data::readBoolean(*reversed, prefix + ".invertito");
    auto curve = std::visit(
        [&prefix](auto&& piece) -> geom2d::JoinedCurve {
            using Piece = std::remove_cvref_t<decltype(piece)>;
            if constexpr (std::is_same_v<Piece, geom2d::Circle>) {
                data::malformed(prefix + ".cerchio", "a circle cannot be joined");
            } else {
                return std::forward<decltype(piece)>(piece);
            }
        },
        any_curve_data_detail::readCurveEntry(entry, path));
    return {std::move(curve), reverse};
}

[[nodiscard]] inline geom2d::MeasuredFrom readMeasuredFrom(const Value& value,
                                                           std::string_view path = "estremo") {
    const auto name = spline_data_detail::readText(value, path);
    if (name == "start") {
        return geom2d::MeasuredFrom::start;
    }
    if (name == "end") {
        return geom2d::MeasuredFrom::end;
    }
    spline_data_detail::malformed(path, "expected start or end");
}

[[nodiscard]] inline Value writeAnyPosition(const geom2d::AnyPosition& position) {
    return writeSplinePosition({position.location, position.parameter});
}

[[nodiscard]] inline Value writePolyline(const geom2d::Polyline& polyline) {
    Value::List vertices;
    vertices.reserve(polyline.vertices.size());
    for (const auto& [position, bulge] : polyline.vertices) {
        vertices.push_back(Value::list(
            {Value::number(position.x), Value::number(position.y), Value::number(bulge)}));
    }
    return Value::group({{"vertici", Value::list(std::move(vertices))},
                         {"chiusa", Value::boolean(polyline.closed)}});
}

[[nodiscard]] inline Value writeName(geom2d::MeasuredFrom value) {
    switch (value) {
        case geom2d::MeasuredFrom::start:
            return Value::name("start");
        case geom2d::MeasuredFrom::end:
            return Value::name("end");
    }
    spline_data_detail::malformed("MeasuredFrom", "unknown enumerator");
}

[[nodiscard]] inline Value writeName(geom2d::OffsetOutcome value) {
    switch (value) {
        case geom2d::OffsetOutcome::done:
            return Value::name("done");
        case geom2d::OffsetOutcome::vanished:
            return Value::name("vanished");
        case geom2d::OffsetOutcome::failed:
            return Value::name("failed");
    }
    spline_data_detail::malformed("OffsetOutcome", "unknown enumerator");
}

}  // namespace solid_space::corpus

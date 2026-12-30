// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

#include "any_curve_data.hpp"
#include "solid_space/geom2d/any_region.hpp"

#include <algorithm>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace solid_space::corpus {
namespace any_region_data_detail {

namespace data = spline_data_detail;

inline void checkKeys(const Value& value, const std::string& path,
                      std::initializer_list<std::string_view> keys) {
    if (value.kind() != Value::Kind::group) {
        data::malformed(path, "expected a group");
    }
    for (const auto& entry : value.asGroup()) {
        if (std::ranges::find(keys, entry.first) == keys.end()) {
            data::malformed(path + "." + entry.first, "unexpected contour key");
        }
    }
}

inline geom2d::CurveLoopPiece readLoopPiece(const Value& value, const std::string& path) {
    const auto* reversed = data::optionalField(value, "invertito", path);
    const Value::Group::value_type* curve = nullptr;
    for (const auto& entry : value.asGroup()) {
        if (entry.first == "invertito") {
            continue;
        }
        if (curve != nullptr) {
            data::malformed(path + "." + entry.first, "expected exactly one curve key");
        }
        curve = &entry;
    }
    if (curve == nullptr) {
        data::malformed(path, "missing curve key");
    }
    const bool reverse = reversed != nullptr && data::readBoolean(*reversed, path + ".invertito");
    return {any_curve_data_detail::readCurveEntry(*curve, path), reverse};
}

}  // namespace any_region_data_detail

[[nodiscard]] inline geom2d::CurveLoop readCurveLoop(const Value& value,
                                                     std::string_view path = "contorno") {
    namespace format = any_region_data_detail;
    const std::string prefix(path);
    format::checkKeys(value, prefix, {"lati"});
    return {spline_data_detail::readList<geom2d::CurveLoopPiece>(
        spline_data_detail::requiredField(value, "lati", prefix), prefix + ".lati",
        format::readLoopPiece)};
}

[[nodiscard]] inline geom2d::AnyLoop readAnyLoop(const Value& value,
                                                 std::string_view path = "contorno") {
    namespace format = any_region_data_detail;
    namespace data = spline_data_detail;
    const std::string prefix(path);
    if (data::optionalField(value, "lati", prefix) != nullptr) {
        return readCurveLoop(value, path);
    }
    if (value.find("cerchio") != nullptr) {
        format::checkKeys(value, prefix, {"cerchio"});
        return std::get<geom2d::Circle>(readCurve(value, path));
    }
    format::checkKeys(value, prefix, {"vertici", "chiusa"});
    auto polyline = readPolyline(value, path);
    if (!polyline.closed) {
        data::malformed(prefix + ".chiusa", "expected true for a contour");
    }
    return polyline;
}

[[nodiscard]] inline Value writeEllipse(const geom2d::Ellipse& ellipse) {
    return Value::group({{"centro", writePoint(ellipse.center)},
                         {"asse_maggiore", writePoint(ellipse.majorAxis)},
                         {"rapporto", Value::number(ellipse.ratio)},
                         {"parametro_iniziale", Value::number(ellipse.startParameter)},
                         {"parametro_finale", Value::number(ellipse.endParameter)}});
}

namespace any_region_data_detail {

inline Value::Group writeCurveFields(const geom2d::AnyCurve& curve) {
    return std::visit(
        [](const auto& shape) -> Value::Group {
            using Shape = std::decay_t<decltype(shape)>;
            if constexpr (std::is_same_v<Shape, geom2d::Ellipse>) {
                Value::Group fields;
                fields.emplace_back("ellisse", writeEllipse(shape));
                return fields;
            } else if constexpr (std::is_same_v<Shape, geom2d::Spline>) {
                Value::Group fields;
                fields.emplace_back("spline", writeSpline(shape));
                return fields;
            } else {
                return writeCurve(shape).asGroup();
            }
        },
        curve);
}

}  // namespace any_region_data_detail

[[nodiscard]] inline Value writeAnyCurve(const geom2d::AnyCurve& curve) {
    return Value::group(any_region_data_detail::writeCurveFields(curve));
}

[[nodiscard]] inline Value writeCurveLoop(const geom2d::CurveLoop& loop) {
    Value::List pieces;
    pieces.reserve(loop.pieces.size());
    for (const auto& piece : loop.pieces) {
        auto fields = any_region_data_detail::writeCurveFields(piece.curve);
        fields.emplace_back("invertito", Value::boolean(piece.reversed));
        pieces.push_back(Value::group(std::move(fields)));
    }
    return Value::group({{"lati", Value::list(std::move(pieces))}});
}

[[nodiscard]] inline Value writeAnyLoop(const geom2d::AnyLoop& loop) {
    return std::visit(
        [](const auto& shape) {
            using Shape = std::decay_t<decltype(shape)>;
            if constexpr (std::is_same_v<Shape, geom2d::Circle>) {
                return writeCurve(shape);
            } else if constexpr (std::is_same_v<Shape, geom2d::Polyline>) {
                // A loop closes the polyline regardless of the stored flag.
                return shape.closed ? writePolyline(shape) : writePolyline({shape.vertices, true});
            } else {
                return writeCurveLoop(shape);
            }
        },
        loop);
}

}  // namespace solid_space::corpus

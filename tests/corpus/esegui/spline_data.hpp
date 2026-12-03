// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#pragma once

#include "plane_data.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/geom2d/spline_fit.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solid_space::corpus {
namespace spline_data_detail {

[[noreturn]] inline void malformed(std::string_view path, std::string_view reason) {
    throw std::runtime_error(std::string(path) + ": " + std::string(reason));
}

inline const Value* optionalField(const Value& value, std::string_view key,
                                  const std::string& path) {
    if (value.kind() != Value::Kind::group) {
        malformed(path, "expected a group");
    }
    return value.find(key);
}

inline const Value& requiredField(const Value& value, std::string_view key,
                                  const std::string& path) {
    const auto* member = optionalField(value, key, path);
    if (member == nullptr) {
        malformed(path + "." + std::string(key), "missing key");
    }
    return *member;
}

inline bool readBoolean(const Value& value, std::string_view path) {
    if (value.kind() != Value::Kind::boolean) {
        malformed(path, "expected a boolean");
    }
    return value.asBoolean();
}

inline std::string_view readText(const Value& value, std::string_view path) {
    if (value.kind() != Value::Kind::name && value.kind() != Value::Kind::text) {
        malformed(path, "expected a name");
    }
    return value.asString();
}

inline int readDegree(const Value& value, std::string_view path) {
    // The writer uses an exact integer; generated inputs use numbers or hex text.
    const auto number =
        value.kind() == Value::Kind::exact
            ? value.representable().value_or(std::numeric_limits<double>::quiet_NaN())
            : readNumber(value, path);
    if (number != std::trunc(number) || number < std::numeric_limits<int>::min() ||
        number > std::numeric_limits<int>::max()) {
        malformed(path, "expected an integer representable as int");
    }
    return static_cast<int>(number);
}

template <class T, class Reader>
std::vector<T> readList(const Value& value, const std::string& path, Reader read) {
    if (value.kind() != Value::Kind::list) {
        malformed(path, "expected a list");
    }
    const auto& items = value.asList();
    std::vector<T> result;
    result.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        result.push_back(read(items[i], path + "[" + std::to_string(i) + "]"));
    }
    return result;
}

inline geom2d::Location readLocation(const Value& value, std::string_view path) {
    const auto name = readText(value, path);
    if (name == "beforeStart") {
        return geom2d::Location::beforeStart;
    }
    if (name == "atStart") {
        return geom2d::Location::atStart;
    }
    if (name == "inside") {
        return geom2d::Location::inside;
    }
    if (name == "atEnd") {
        return geom2d::Location::atEnd;
    }
    if (name == "afterEnd") {
        return geom2d::Location::afterEnd;
    }
    malformed(path, "unknown Location name");
}

inline geom2d::KnotParameterization readKnotParameterization(const Value& value,
                                                             std::string_view path) {
    const auto name = readText(value, path);
    if (name == "chord") {
        return geom2d::KnotParameterization::chord;
    }
    if (name == "squareRoot") {
        return geom2d::KnotParameterization::squareRoot;
    }
    if (name == "uniform") {
        return geom2d::KnotParameterization::uniform;
    }
    malformed(path, "unknown KnotParameterization name");
}

inline Value writeNumbers(const std::vector<double>& numbers) {
    Value::List items;
    items.reserve(numbers.size());
    for (const double number : numbers) {
        items.push_back(Value::number(number));
    }
    return Value::list(std::move(items));
}

}  // namespace spline_data_detail

[[nodiscard]] inline geom2d::Spline readSpline(const Value& value,
                                               std::string_view path = "spline") {
    namespace data = spline_data_detail;
    const std::string prefix(path);
    geom2d::Spline result;
    result.degree =
        data::readDegree(data::requiredField(value, "grado", prefix), prefix + ".grado");
    result.knots = data::readList<double>(data::requiredField(value, "nodi", prefix),
                                          prefix + ".nodi", readNumber);
    result.controlPoints =
        data::readList<robust::Point2>(data::requiredField(value, "punti_di_controllo", prefix),
                                       prefix + ".punti_di_controllo", readPoint);
    if (const auto* weights = data::optionalField(value, "pesi", prefix)) {
        result.weights = data::readList<double>(*weights, prefix + ".pesi", readNumber);
    }
    return result;
}

[[nodiscard]] inline geom2d::SplinePosition readSplinePosition(
    const Value& value, std::string_view path = "posizione") {
    namespace data = spline_data_detail;
    const std::string prefix(path);
    return {
        data::readLocation(data::requiredField(value, "posizione", prefix), prefix + ".posizione"),
        readNumber(data::requiredField(value, "parametro", prefix), prefix + ".parametro")};
}

[[nodiscard]] inline geom2d::FitData readFitData(const Value& value,
                                                 std::string_view path = "dati_di_passaggio") {
    namespace data = spline_data_detail;
    const std::string prefix(path);
    geom2d::FitData result;
    result.points = data::readList<robust::Point2>(data::requiredField(value, "punti", prefix),
                                                   prefix + ".punti", readPoint);
    result.knots = data::readKnotParameterization(data::requiredField(value, "nodi", prefix),
                                                  prefix + ".nodi");
    if (const auto* tangent = data::optionalField(value, "tangente_iniziale", prefix)) {
        result.startTangent = readPoint(*tangent, prefix + ".tangente_iniziale");
    }
    if (const auto* tangent = data::optionalField(value, "tangente_finale", prefix)) {
        result.endTangent = readPoint(*tangent, prefix + ".tangente_finale");
    }
    if (const auto* closed = data::optionalField(value, "chiusa", prefix)) {
        result.closed = data::readBoolean(*closed, prefix + ".chiusa");
    }
    if (const auto* tolerance = data::optionalField(value, "tolleranza", prefix)) {
        result.tolerance = readNumber(*tolerance, prefix + ".tolleranza");
    }
    return result;
}

[[nodiscard]] inline Value writeSpline(const geom2d::Spline& spline) {
    Value::List points;
    points.reserve(spline.controlPoints.size());
    for (const auto point : spline.controlPoints) {
        points.push_back(writePoint(point));
    }
    return Value::group({{"grado", Value::integer(spline.degree)},
                         {"nodi", spline_data_detail::writeNumbers(spline.knots)},
                         {"punti_di_controllo", Value::list(std::move(points))},
                         {"pesi", spline_data_detail::writeNumbers(spline.weights)}});
}

[[nodiscard]] inline Value writeSplinePosition(const geom2d::SplinePosition& position) {
    return Value::group({{"posizione", writeName(position.location)},
                         {"parametro", Value::number(position.parameter)}});
}

[[nodiscard]] inline Value writeName(geom2d::KnotParameterization value) {
    switch (value) {
        case geom2d::KnotParameterization::chord:
            return Value::name("chord");
        case geom2d::KnotParameterization::squareRoot:
            return Value::name("squareRoot");
        case geom2d::KnotParameterization::uniform:
            return Value::name("uniform");
    }
    spline_data_detail::malformed("KnotParameterization", "unknown enumerator");
}

}  // namespace solid_space::corpus

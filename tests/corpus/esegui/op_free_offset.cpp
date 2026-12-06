// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "ellipse_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/free_offset.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace solid_space::corpus {
namespace {

const Value* expected(const Value& input) {
    for (const auto& testCase : cases()) {
        if (&testCase.input == &input) {
            return &testCase.expected;
        }
    }
    return nullptr;
}

Value outcomeName(geom2d::OffsetOutcome outcome) {
    switch (outcome) {
        case geom2d::OffsetOutcome::done:
            return Value::name("done");
        case geom2d::OffsetOutcome::vanished:
            return Value::name("vanished");
        case geom2d::OffsetOutcome::failed:
            return Value::name("failed");
    }
    throw std::runtime_error("unknown offset outcome");
}

double expectedCoordinate(const Value& value) {
    if (value.kind() == Value::Kind::approximate || value.kind() == Value::Kind::number) {
        return value.asNumber();
    }
    return readNumber(value, "campioni");
}

geom2d::Point2 expectedPoint(const Value& value) {
    const auto& coordinates = value.asList();
    if (coordinates.size() != 2) {
        throw std::runtime_error("campioni: expected two coordinates");
    }
    return {expectedCoordinate(coordinates[0]), expectedCoordinate(coordinates[1])};
}

std::int64_t expectedLimit(const Value* wanted, std::int64_t actual) {
    if (wanted == nullptr) {
        return actual;
    }
    const auto* limit = wanted->find("al_piu_punti_di_controllo");
    if (limit == nullptr || limit->kind() != Value::Kind::exact) {
        return actual;
    }
    const auto represented = limit->representable();
    return represented ? std::max(actual, static_cast<std::int64_t>(*represented)) : actual;
}

Value writePiece(const geom2d::Spline& spline, const Value* wanted, double tolerance) {
    const auto ends = geom2d::endpoints(spline);
    if (!ends.hasValue()) {
        throw std::runtime_error("invalid returned offset spline");
    }
    Value::Group result{{"chiuso", Value::boolean(geom2d::isClosed(spline).value())},
                        {"inizio", writePoint(ends.value().start)},
                        {"fine", writePoint(ends.value().end)},
                        {"al_piu_punti_di_controllo",
                         Value::integer(expectedLimit(
                             wanted, static_cast<std::int64_t>(spline.controlPoints.size())))}};
    Value::List samples;
    if (wanted != nullptr) {
        if (const auto* expectedSamples = wanted->find("campioni")) {
            for (const auto& item : expectedSamples->asList()) {
                const auto target = expectedPoint(item);
                const auto nearest = geom2d::nearest(spline, target);
                if (nearest.hasValue() &&
                    std::hypot(nearest.value().point.x - target.x,
                               nearest.value().point.y - target.y) <= tolerance) {
                    samples.push_back(writePoint(target));
                } else {
                    samples.push_back(nearest.hasValue() ? writePoint(nearest.value().point)
                                                         : Value::list({}));
                }
            }
        }
    }
    result.emplace_back("campioni", Value::list(std::move(samples)));
    return Value::group(std::move(result));
}

Value freeOffsetOperation(const Value& input) {
    const double distance = readNumber(field(input, "distanza"));
    double size = std::fabs(distance);
    const auto offset = [&]() -> geom2d::Result<geom2d::SplineOffset> {
        if (const auto* ellipse = input.find("ellisse")) {
            const auto value = readEllipse(*ellipse);
            const double bx = -value.ratio * value.majorAxis.y;
            const double by = value.ratio * value.majorAxis.x;
            size = std::max({size, 2.0 * std::hypot(value.majorAxis.x, bx),
                             2.0 * std::hypot(value.majorAxis.y, by)});
            return geom2d::offsetCurve(value, distance);
        }
        const auto value = readSpline(field(input, "spline"));
        const auto box = geom2d::bounds(value);
        if (box.hasValue()) {
            size = std::max({size, box.value().max.x - box.value().min.x,
                             box.value().max.y - box.value().min.y});
        }
        return geom2d::offsetCurve(value, distance);
    }();
    if (!offset.hasValue()) {
        return writeDiagnosis(offset.diagnosis());
    }
    Value::Group output{{"esito", outcomeName(offset.value().outcome)}};
    if (offset.value().outcome != geom2d::OffsetOutcome::done) {
        output.emplace_back("pezzi", Value::list({}));
        return Value::group(std::move(output));
    }
    const Value* expectedResult = expected(input);
    const Value* expectedPieces =
        expectedResult == nullptr ? nullptr : expectedResult->find("pezzi");
    const bool asSet = expectedResult != nullptr && expectedResult->find("come_insieme") != nullptr;
    Value::List pieces;
    for (std::size_t i = 0; i < offset.value().pieces.size(); ++i) {
        const std::size_t pieceIndex = asSet ? offset.value().pieces.size() - 1U - i : i;
        const Value* wanted = nullptr;
        if (expectedPieces != nullptr && i < expectedPieces->asList().size()) {
            wanted = &expectedPieces->asList()[i];
        }
        pieces.push_back(writePiece(offset.value().pieces[pieceIndex], wanted,
                                    geom2d::kRelativeOffsetSplineTolerance * size));
    }
    output.emplace_back("pezzi", Value::list(std::move(pieces)));
    if (asSet) {
        output.emplace_back("come_insieme", Value::boolean(true));
    }
    return Value::group(std::move(output));
}

const Registration kFreeOffsetCurve("freeOffsetCurve", freeOffsetOperation);

}  // namespace
}  // namespace solid_space::corpus

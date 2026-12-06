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
#include <limits>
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
    const auto degree = static_cast<std::size_t>(spline.degree);
    const bool clamped =
        spline.knots.size() >= 2 * (degree + 1) &&
        std::ranges::all_of(spline.knots.begin(), spline.knots.begin() + spline.degree + 1,
                            [&](double knot) { return knot == spline.knots.front(); }) &&
        std::ranges::all_of(spline.knots.end() - spline.degree - 1, spline.knots.end(),
                            [&](double knot) { return knot == spline.knots.back(); });
    if (spline.degree != 3 || !spline.weights.empty() || !clamped) {
        throw std::runtime_error("offset piece is not a clamped nonrational cubic");
    }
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
            const bool whole = value.startParameter == value.endParameter;
            if (whole) {
                size = std::max(size, 2.0 * std::hypot(value.majorAxis.x, value.majorAxis.y));
            } else {
                const double first = value.startParameter;
                double last = value.endParameter;
                if (last <= first) {
                    last += geom2d::kFullTurn;
                }
                double minX = std::numeric_limits<double>::infinity();
                double minY = minX;
                double maxX = -minX;
                double maxY = -minX;
                for (int sample = 0; sample <= 4096; ++sample) {
                    const double u =
                        first + ((last - first) * static_cast<double>(sample) / 4096.0);
                    const double x =
                        value.center.x + (value.majorAxis.x * std::cos(u)) + (bx * std::sin(u));
                    const double y =
                        value.center.y + (value.majorAxis.y * std::cos(u)) + (by * std::sin(u));
                    minX = std::min(minX, x);
                    minY = std::min(minY, y);
                    maxX = std::max(maxX, x);
                    maxY = std::max(maxY, y);
                }
                size = std::max({size, maxX - minX, maxY - minY});
            }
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
    const auto* setValue =
        expectedResult == nullptr ? nullptr : expectedResult->find("come_insieme");
    const bool asSet =
        setValue != nullptr && setValue->kind() == Value::Kind::boolean && setValue->asBoolean();
    Value::List pieces;
    for (std::size_t i = 0; i < offset.value().pieces.size(); ++i) {
        std::size_t pieceIndex = i;
        const Value* wanted = nullptr;
        if (expectedPieces != nullptr && i < expectedPieces->asList().size()) {
            wanted = &expectedPieces->asList()[i];
        }
        if (asSet && wanted != nullptr) {
            const auto targetStart = expectedPoint(*wanted->find("inizio"));
            const auto targetEnd = expectedPoint(*wanted->find("fine"));
            double best = std::numeric_limits<double>::infinity();
            for (std::size_t candidate = 0; candidate < offset.value().pieces.size(); ++candidate) {
                const auto ends = geom2d::endpoints(offset.value().pieces[candidate]);
                if (!ends.hasValue()) {
                    continue;
                }
                const double error =
                    std::hypot(ends.value().start.x - targetStart.x,
                               ends.value().start.y - targetStart.y) +
                    std::hypot(ends.value().end.x - targetEnd.x, ends.value().end.y - targetEnd.y);
                if (error < best) {
                    best = error;
                    pieceIndex = candidate;
                }
            }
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

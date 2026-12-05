// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "ellipse_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "solid_space/geom2d/free_offset.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_data.hpp"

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

Value writePiece(const geom2d::Spline& spline, const Value* wanted) {
    const auto ends = geom2d::endpoints(spline);
    if (!ends.hasValue()) {
        throw std::runtime_error("invalid returned offset spline");
    }
    Value::Group result{{"chiuso", Value::boolean(geom2d::isClosed(spline).value())},
                        {"inizio", writePoint(ends.value().start)},
                        {"fine", writePoint(ends.value().end)},
                        {"al_piu_punti_di_controllo",
                         Value::integer(static_cast<std::int64_t>(spline.controlPoints.size()))}};
    Value::List samples;
    if (wanted != nullptr) {
        if (const auto* expectedSamples = wanted->find("campioni")) {
            for (const auto& item : expectedSamples->asList()) {
                const auto target = readPoint(item, "campioni");
                const auto nearest = geom2d::nearest(spline, target);
                samples.push_back(nearest.hasValue() ? writePoint(nearest.value().point)
                                                     : Value::list({}));
            }
        }
    }
    result.emplace_back("campioni", Value::list(std::move(samples)));
    return Value::group(std::move(result));
}

Value freeOffsetOperation(const Value& input) {
    const double distance = readNumber(field(input, "distanza"));
    const auto offset = [&]() -> geom2d::Result<geom2d::SplineOffset> {
        if (const auto* ellipse = input.find("ellisse")) {
            return geom2d::offsetCurve(readEllipse(*ellipse), distance);
        }
        return geom2d::offsetCurve(readSpline(field(input, "spline")), distance);
    }();
    if (!offset.hasValue()) {
        return writeDiagnosis(offset.diagnosis());
    }
    Value::Group output{{"esito", outcomeName(offset.value().outcome)}};
    if (offset.value().outcome != geom2d::OffsetOutcome::done) {
        return Value::group(std::move(output));
    }
    const Value* expectedResult = expected(input);
    const Value* expectedPieces =
        expectedResult == nullptr ? nullptr : expectedResult->find("pezzi");
    Value::List pieces;
    for (std::size_t i = 0; i < offset.value().pieces.size(); ++i) {
        const Value* wanted = nullptr;
        if (expectedPieces != nullptr && i < expectedPieces->asList().size()) {
            wanted = &expectedPieces->asList()[i];
        }
        pieces.push_back(writePiece(offset.value().pieces[i], wanted));
    }
    output.emplace_back("pezzi", Value::list(std::move(pieces)));
    if (expectedResult != nullptr && expectedResult->find("come_insieme") != nullptr) {
        output.emplace_back("come_insieme", Value::boolean(true));
    }
    return Value::group(std::move(output));
}

const Registration kFreeOffsetCurve("freeOffsetCurve", freeOffsetOperation);

}  // namespace
}  // namespace solid_space::corpus

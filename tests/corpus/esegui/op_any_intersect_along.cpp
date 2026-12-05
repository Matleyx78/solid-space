// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The cases of intersectAlong() (stage 0.2, package P11; references
// [0.2-R11]). Every case also calls intersect for each cutter alone and fails
// unless that cutter's points and stretches in the result have the same bits
// as the pair call (intersection.hpp, intersectAlong: "Each cutter alone gives
// the same points"), and unless a cutter is skipped exactly when the pair call
// gives a diagnosis about it.

#include "any_curve_data.hpp"
#include "operations.hpp"
#include "solid_space/geom2d/any_curve.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace solid_space::corpus {
namespace {

using geom2d::AnyCurve;
using geom2d::AnyHostIntersections;
using geom2d::AnyIntersectionPoint;
using geom2d::AnyOverlap;
using geom2d::AnyOverlapEnd;
using geom2d::AnyPosition;
using geom2d::Extension;

bool sameBits(double a, double b) {
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

bool sameBits(robust::Point2 a, robust::Point2 b) {
    return sameBits(a.x, b.x) && sameBits(a.y, b.y);
}

bool sameBits(const AnyPosition& a, const AnyPosition& b) {
    return a.location == b.location && sameBits(a.parameter, b.parameter);
}

bool sameBits(const AnyOverlapEnd& a, const AnyOverlapEnd& b) {
    return sameBits(a.point, b.point) && sameBits(a.onFirst, b.onFirst) &&
           sameBits(a.onSecond, b.onSecond);
}

bool sameBits(const AnyOverlap& a, const AnyOverlap& b) {
    return a.whole == b.whole && sameBits(a.from, b.from) && sameBits(a.to, b.to);
}

[[noreturn]] void differs(std::size_t cutter, const std::string& what) {
    throw std::runtime_error("intersectAlong differs from intersect for cutter " +
                             std::to_string(cutter) + ": " + what);
}

// The points of one cutter, in the order of the cuts.
std::vector<AnyIntersectionPoint> pointsOf(const AnyHostIntersections& result, std::size_t cutter) {
    std::vector<AnyIntersectionPoint> points;
    for (const auto& cut : result.cuts) {
        for (const auto& contact : cut.cutters) {
            if (contact.cutter == cutter) {
                points.push_back(
                    AnyIntersectionPoint{cut.point, contact.contact, cut.onHost, contact.onCutter});
            }
        }
    }
    return points;
}

std::vector<AnyOverlap> overlapsOf(const AnyHostIntersections& result, std::size_t cutter) {
    std::vector<AnyOverlap> overlaps;
    for (const auto& overlap : result.overlaps) {
        if (overlap.cutter == cutter) {
            overlaps.push_back(overlap.overlap);
        }
    }
    return overlaps;
}

const geom2d::SkippedCutter* skippedOf(const AnyHostIntersections& result, std::size_t cutter) {
    for (const auto& skipped : result.skipped) {
        if (skipped.cutter == cutter) {
            return &skipped;
        }
    }
    return nullptr;
}

void checkCutter(const AnyHostIntersections& result, std::size_t cutter,
                 const geom2d::Result<geom2d::AnyIntersections>& pair) {
    const auto* skipped = skippedOf(result, cutter);
    if (!pair.hasValue()) {
        if (skipped == nullptr || skipped->diagnosis.code != pair.diagnosis().code ||
            skipped->diagnosis.input != cutter + 1) {
            differs(cutter, "the pair call gives a diagnosis, the cutter is not skipped as such");
        }
        return;
    }
    if (skipped != nullptr) {
        differs(cutter, "skipped, but the pair call gives a value");
    }
    const auto points = pointsOf(result, cutter);
    const auto& expected = pair.value().points;
    if (points.size() != expected.size()) {
        differs(cutter, "a different number of points");
    }
    for (std::size_t k = 0; k < points.size(); ++k) {
        const auto& a = points[k];
        const auto& b = expected[k];
        if (!sameBits(a.point, b.point) || a.contact != b.contact ||
            !sameBits(a.onFirst, b.onFirst) || !sameBits(a.onSecond, b.onSecond)) {
            differs(cutter, "point " + std::to_string(k));
        }
    }
    const auto overlaps = overlapsOf(result, cutter);
    const auto& expectedAnyOverlaps = pair.value().overlaps;
    if (overlaps.size() != expectedAnyOverlaps.size()) {
        differs(cutter, "a different number of overlaps");
    }
    for (std::size_t k = 0; k < overlaps.size(); ++k) {
        if (!sameBits(overlaps[k], expectedAnyOverlaps[k])) {
            differs(cutter, "overlap " + std::to_string(k));
        }
    }
}

// Each cutter alone, and the count of the points beyond the domain.
void checkPairs(const AnyCurve& host, Extension hostPart, const std::vector<AnyCurve>& cutters,
                Extension cutterPart, const AnyHostIntersections& result) {
    std::size_t omitted = 0;
    for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
        const auto pair = geom2d::intersect(host, hostPart, cutters[cutter], cutterPart);
        checkCutter(result, cutter, pair);
        if (pair.hasValue()) {
            omitted += pair.value().omittedBeyondDomain;
        }
    }
    if (omitted != result.omittedBeyondDomain) {
        throw std::runtime_error("intersectAlong: omittedBeyondDomain is not the sum");
    }
}

Value index(std::size_t value) {
    return Value::integer(static_cast<std::int64_t>(value));
}

Value writeEnd(const AnyOverlapEnd& end) {
    return Value::group({{"punto", writePoint(end.point)},
                         {"sulla_prima", writeAnyPosition(end.onFirst)},
                         {"sulla_seconda", writeAnyPosition(end.onSecond)}});
}

const Value* expectedOf(const Value& input) {
    for (const auto& testCase : cases()) {
        if (&testCase.input == &input) {
            return &testCase.expected;
        }
    }
    return nullptr;
}

geom2d::Point2 expectedPoint(const Value& value) {
    return {value.asList()[0].asNumber(), value.asList()[1].asNumber()};
}

Value writeResult(const Value& input, const AnyHostIntersections& result) {
    Value::List cuts;
    for (const auto& cut : result.cuts) {
        Value::List contacts;
        for (const auto& contact : cut.cutters) {
            contacts.push_back(
                Value::group({{"tagliente", index(contact.cutter)},
                              {"contatto", writeName(contact.contact)},
                              {"sul_tagliente", writeAnyPosition(contact.onCutter)}}));
        }
        cuts.push_back(Value::group({{"punto", writePoint(cut.point)},
                                     {"sull_ospite", writeAnyPosition(cut.onHost)},
                                     {"taglienti", Value::list(std::move(contacts))}}));
    }
    Value::List overlaps;
    for (const auto& overlap : result.overlaps) {
        overlaps.push_back(Value::group({{"tagliente", index(overlap.cutter)},
                                         {"intera", Value::boolean(overlap.overlap.whole)},
                                         {"da", writeEnd(overlap.overlap.from)},
                                         {"a", writeEnd(overlap.overlap.to)}}));
    }
    Value::List skipped;
    for (const auto& cutter : result.skipped) {
        // writeDiagnosis wraps the fields in "diagnosi", as a whole result.
        auto diagnosis = writeDiagnosis(cutter.diagnosis);
        skipped.push_back(Value::group(
            {{"indice", index(cutter.cutter)}, {"diagnosi", *diagnosis.find("diagnosi")}}));
    }
    Value::Group group{{"tagli", Value::list(std::move(cuts))},
                       {"sovrapposizioni", Value::list(std::move(overlaps))},
                       {"scartati", Value::list(std::move(skipped))},
                       {"omessi_fuori_dominio", index(result.omittedBeyondDomain)}};
    const auto* expected = expectedOf(input);
    if (expected != nullptr) {
        if (const auto* contains = expected->find("contiene")) {
            const auto target = expectedPoint(*contains);
            geom2d::Point2 nearest{std::numeric_limits<double>::infinity(),
                                   std::numeric_limits<double>::infinity()};
            double best = std::numeric_limits<double>::infinity();
            for (const auto& cut : result.cuts) {
                const double distance = std::hypot(cut.point.x - target.x, cut.point.y - target.y);
                if (distance < best) {
                    best = distance;
                    nearest = cut.point;
                }
            }
            group.emplace_back("contiene", writePoint(nearest));
        }
        if (const auto* most = expected->find("al_piu")) {
            const auto limit = static_cast<std::int64_t>(*most->representable());
            const auto count = static_cast<std::int64_t>(result.cuts.size());
            group.emplace_back("al_piu", Value::integer(std::max(count, limit)));
        }
    }
    return Value::group(std::move(group));
}

std::vector<AnyCurve> readCutters(const Value& value) {
    if (value.kind() != Value::Kind::list) {
        throw std::runtime_error("taglienti: expected a list of curves");
    }
    std::vector<AnyCurve> cutters;
    const auto& items = value.asList();
    cutters.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        cutters.push_back(readAnyCurve(items[i], "taglienti[" + std::to_string(i) + "]"));
    }
    return cutters;
}

Value intersectAlongOperation(const Value& input) {
    const auto host = readAnyCurve(field(input, "curva"), "curva");
    const auto hostPart = readExtension(field(input, "prolunga"), "prolunga");
    const auto cutters = readCutters(field(input, "taglienti"));
    const auto cutterPart = readExtension(field(input, "prolunga_taglienti"), "prolunga_taglienti");
    const auto result = geom2d::intersectAlong(host, hostPart, cutters, cutterPart);
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    checkPairs(host, hostPart, cutters, cutterPart, result.value());
    return writeResult(input, result.value());
}

robust::TolerancePolicy policyOf(const Value& input) {
    const auto policy = robust::TolerancePolicy::forUnit(
        readNumber(field(input, "unita_in_metri"), "unita_in_metri"));
    if (!policy.hasValue()) {
        throw std::runtime_error("unita_in_metri: invalid unit: " + policy.diagnosis().message);
    }
    return policy.value();
}

Value sameEllipseOperation(const Value& input) {
    const auto first = readEllipse(field(input, "prima"), "prima");
    const auto second = readEllipse(field(input, "seconda"), "seconda");
    const auto result = geom2d::onSameEllipse(first, second, policyOf(input));
    if (!result.hasValue()) {
        return writeDiagnosis(result.diagnosis());
    }
    return Value::group({{"risposta", Value::boolean(result.value())}});
}

const Registration kIntersectAlong("anyIntersectAlong", intersectAlongOperation);
const Registration kSameEllipse("onSameEllipse", sameEllipseOperation);

}  // namespace
}  // namespace solid_space::corpus

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "value.hpp"

#include "any_curve_data.hpp"
#include "any_region_data.hpp"
#include "operations.hpp"
#include "plane_data.hpp"
#include "spline_data.hpp"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <chrono>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <variant>

namespace solid_space::corpus {
namespace {

void expectScalar(const Value& expected, const Value& equal, const Value& different) {
    EXPECT_TRUE(compare(expected, equal).empty());
    const auto expectedGroup = Value::group({{"result", expected}});
    const auto actualGroup = Value::group({{"result", different}});
    const auto differences = compare(expectedGroup, actualGroup);
    ASSERT_EQ(differences.size(), 1U);
    EXPECT_TRUE(differences.front().starts_with("result:")) << differences.front();
}

TEST(CorpusValue, ComparesScalarsAndReportsPaths) {
    expectScalar(Value::boolean(true), Value::boolean(true), Value::boolean(false));
    expectScalar(Value::number(2), Value::number(2), Value::number(3));
    expectScalar(Value::exact("1/2", 0.5), Value::number(0.5), Value::number(0.25));
    expectScalar(Value::approximate(1, 0.125), Value::number(1.125), Value::number(1.25));
    expectScalar(Value::name("left"), Value::name("left"), Value::name("right"));
    expectScalar(Value::text("text"), Value::text("text"), Value::text("other"));
    expectScalar(Value::exact("1/3"), Value::exact("1/3"), Value::number(1.0 / 3.0));
    EXPECT_TRUE(compare(Value::exact("0", 0.0), Value::number(-0.0)).empty());
    EXPECT_FALSE(compare(Value::exact("1/2", 0.5), Value::exact("2/4", 0.5)).empty());
    EXPECT_FALSE(compare(Value::name("left"), Value::text("left")).empty());
    const auto infinite = Value::number(std::numeric_limits<double>::infinity());
    const auto nan = Value::number(std::numeric_limits<double>::quiet_NaN());
    EXPECT_FALSE(compare(Value::approximate(1, 0.1), infinite).empty());
    EXPECT_FALSE(compare(Value::approximate(1, 0.1), nan).empty());
}

TEST(CorpusValue, ComparesNestedListsAndPartialGroups) {
    const auto expectedPoint = Value::list({Value::integer(2), Value::integer(3)});
    const auto expectedItem = Value::group({{"punto", expectedPoint}});
    const auto expectedList = Value::list({Value::boolean(true), expectedItem});
    const auto expected = Value::group({{"punti", expectedList}});
    EXPECT_TRUE(compare(expected, expected).empty());
    const auto actualPoint = Value::list({Value::number(9), Value::number(3)});
    const auto actualItem = Value::group({{"punto", actualPoint}});
    const auto actualList = Value::list({Value::boolean(true), actualItem});
    const auto actual = Value::group({{"extra", Value::text("ignored")}, {"punti", actualList}});
    const auto differences = compare(expected, actual);
    ASSERT_EQ(differences.size(), 1U);
    EXPECT_TRUE(differences[0].starts_with("punti[1].punto[0]:"));
    EXPECT_FALSE(compare(expected, Value::group({})).empty());
    EXPECT_FALSE(compare(Value::list({}), Value::list({Value::integer(1)})).empty());
    EXPECT_FALSE(compare(Value::list({}), Value::boolean(false)).empty());
}

TEST(CorpusValue, IntegerRepresentabilityDoesNotRoundExpectedIntegers) {
    EXPECT_TRUE(compare(Value::integer(3), Value::number(3)).empty());
    EXPECT_FALSE(Value::integer(9007199254740993LL).representable().has_value());
    EXPECT_TRUE(Value::integer(9007199254740994LL).representable().has_value());
    const auto minimum = Value::integer(std::numeric_limits<std::int64_t>::min());
    const auto maximum = Value::integer(std::numeric_limits<std::int64_t>::max());
    EXPECT_TRUE(minimum.representable().has_value());
    EXPECT_FALSE(maximum.representable().has_value());
}

TEST(CorpusValue, CanonicalNumbersIncludeSpecialValuesAndEscapeText) {
    EXPECT_EQ(canonicalText(Value::number(0.5)), "0x1.0000000000000p-1");
    EXPECT_EQ(canonicalText(Value::number(-0.0)), "-0x0.0000000000000p+0");
    EXPECT_EQ(canonicalText(Value::number(std::numeric_limits<double>::denorm_min())),
              "0x0.0000000000001p-1022");
    EXPECT_EQ(canonicalText(Value::number(std::numeric_limits<double>::infinity())), "inf");
    EXPECT_EQ(canonicalText(Value::number(-std::numeric_limits<double>::infinity())), "-inf");
    EXPECT_EQ(canonicalText(Value::number(std::numeric_limits<double>::quiet_NaN())), "nan");
    const auto escaped = Value::text("\n\"\\");
    const auto left = Value::name("left");
    const auto items = Value::list({Value::boolean(true), Value::integer(3), left, escaped});
    EXPECT_EQ(canonicalText(Value::group({{"a", items}})),
              "{\"a\":[true,exact(\"3\"),name(\"left\"),\"\\x0a\\x22\\x5c\"]}");
    EXPECT_EQ(canonicalText(Value::approximate(1, 0.5)),
              "approx(0x1.0000000000000p+0,0x1.0000000000000p-1)");
}

TEST(CorpusPlaneData, ReadsNumbersAndNamesWithoutGeometryFunctions) {
    EXPECT_EQ(readNumber(Value::text("0x1.0000000000001p+0")), 0x1.0000000000001p+0);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(readNumber(Value::text("-0x0p+0"))),
              std::bit_cast<std::uint64_t>(-0.0));
    EXPECT_EQ(readNumber(Value::text("-0x1p-1074")), -std::numeric_limits<double>::denorm_min());
    EXPECT_EQ(readNumber(Value::text("inf")), std::numeric_limits<double>::infinity());
    EXPECT_EQ(readNumber(Value::text("-inf")), -std::numeric_limits<double>::infinity());
    const double nan = readNumber(Value::text("nan"));
    EXPECT_NE(nan, nan);
    EXPECT_EQ(readExtension(Value::text("extended")), geom2d::Extension::extended);
    EXPECT_EQ(readExtension(Value::text("none")), geom2d::Extension::none);
    EXPECT_THROW(static_cast<void>(readExtension(Value::text("bad"))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(readNumber(Value::text("3.5"))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(readNumber(Value::text("0x1p+0junk"))), std::runtime_error);
}

TEST(CorpusPlaneData, RoundTripsEveryCurveAndReadsPolyline) {
    const std::array<geom2d::Curve, 4> curves = {
        geom2d::Segment{{1, 2}, {3, 4}},
        geom2d::Arc{{1, 2}, 3, 4, 5},
        geom2d::Circle{{1, 2}, 3},
        geom2d::PolylineSegment{{1, 2}, {3, 4}, 0.5},
    };
    for (const auto& curve : curves) {
        const auto value = writeCurve(curve);
        EXPECT_TRUE(compare(value, writeCurve(readCurve(value))).empty());
    }
    const auto vertex = Value::list({Value::number(1), Value::number(2), Value::number(0.5)});
    const auto vertices = Value::list({vertex});
    const auto data = Value::group({{"vertici", vertices}, {"chiusa", Value::boolean(true)}});
    const auto polyline = readPolyline(data);
    ASSERT_EQ(polyline.vertices.size(), 1U);
    EXPECT_EQ(polyline.vertices[0].position.x, 1);
    EXPECT_EQ(polyline.vertices[0].position.y, 2);
    EXPECT_EQ(polyline.vertices[0].bulge, 0.5);
    EXPECT_TRUE(polyline.closed);
}

TEST(CorpusPlaneData, ReportsMalformedDataWithKeyPaths) {
    const auto center = writePoint({0, 0});
    const auto data = Value::group({{"centro", center}, {"raggio", Value::text("oops")}});
    try {
        static_cast<void>(readCurve(Value::group({{"cerchio", data}})));
        FAIL() << "Malformed radius accepted";
    } catch (const std::runtime_error& error) {
        EXPECT_NE(std::string(error.what()).find("curva.cerchio.raggio"), std::string::npos);
    }
    EXPECT_THROW(static_cast<void>(readPoint(Value::list({}))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(readCurve(Value::group({}))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(readPolyline(Value::group({}))), std::runtime_error);
    EXPECT_THROW(static_cast<void>(field(Value::group({}), "missing")), std::runtime_error);
}

TEST(CorpusPlaneData, WritesPositionsDiagnosesAndEnumeratorNames) {
    const auto position = writePosition({geom2d::Location::atStart, 0});
    EXPECT_EQ(position.find("posizione")->asString(), "atStart");
    EXPECT_EQ(position.find("stazione")->asNumber(), 0);
    const geom2d::Diagnosis source = {geom2d::DiagnosisCode::outOfDomain, 2, "x"};
    const auto diagnosis = writeDiagnosis(source);
    EXPECT_EQ(diagnosis.find("diagnosi")->find("codice")->asString(), "outOfDomain");
    EXPECT_EQ(diagnosis.find("diagnosi")->find("dato")->asString(), "2");
    const auto robustDiagnosis = writeDiagnosis(robust::Diagnosis{});
    EXPECT_EQ(robustDiagnosis.find("diagnosi")->find("dato"), nullptr);
    EXPECT_EQ(writeName(geom2d::Contact::sameCurve).asString(), "sameCurve");
    EXPECT_EQ(writeName(geom2d::Side::right).asString(), "right");
}

template <class Read>
void expectMalformed(Read read, std::string_view path) {
    try {
        read();
        ADD_FAILURE() << "Malformed data accepted at " << path;
    } catch (const std::runtime_error& error) {
        EXPECT_TRUE(std::string_view(error.what()).starts_with(std::string(path) + ":"))
            << error.what();
    }
}

Value ellipseData() {
    return Value::group({{"centro", writePoint({1, 2})},
                         {"asse_maggiore", writePoint({3, 0})},
                         {"rapporto", Value::number(0.5)},
                         {"parametro_iniziale", Value::number(1)},
                         {"parametro_finale", Value::number(2)}});
}

Value::Group splineFields(Value degree = Value::number(1)) {
    return {{"grado", std::move(degree)},
            {"nodi", Value::list({Value::text("-0x0p+0"), Value::number(0),
                                  Value::text("0x1.0000000000001p+0"),
                                  Value::text("0x1.0000000000001p+0")})},
            {"punti_di_controllo", Value::list({writePoint({0, 0}), writePoint({2, 1})})}};
}

TEST(CorpusAnyRegionData, ReadsAndWritesEverySideInOrderWithExactDoubles) {
    constexpr double kNextAfterOne = 0x1.0000000000001p+0;
    const auto start = Value::list({Value::text("-0x0p+0"), Value::text("0x1.0000000000001p+0")});
    const auto segment = Value::group({{"inizio", start}, {"fine", writePoint({2, 3})}});
    const auto arc = writeCurve(geom2d::Arc{{1, 2}, 3, 0.5, 1.5});
    const auto circle = writeCurve(geom2d::Circle{{1, 2}, 3});
    const auto piece = writeCurve(geom2d::PolylineSegment{{1, 2}, {3, 4}, 0.25});
    auto ellipse = ellipseData().asGroup();
    ellipse.back().second = Value::text("0x1.0000000000001p+0");
    const auto inputSpline = Value::group(splineFields(Value::text("0x1p+0")));
    const auto input = Value::group(
        {{"lati", Value::list({Value::group({{"segmento", segment}}), arc, circle, piece,
                               Value::group({{"invertito", Value::boolean(true)},
                                             {"ellisse", Value::group(std::move(ellipse))}}),
                               Value::group({{"spline", inputSpline}})})}});

    const auto expectedEllipse = Value::group({{"centro", writePoint({1, 2})},
                                               {"asse_maggiore", writePoint({3, 0})},
                                               {"rapporto", Value::number(0.5)},
                                               {"parametro_iniziale", Value::number(1)},
                                               {"parametro_finale", Value::number(kNextAfterOne)}});
    const geom2d::Spline spline{1, {-0.0, 0, kNextAfterOne, kNextAfterOne}, {{0, 0}, {2, 1}}, {}};
    const std::array expectedCurves = {writeCurve(geom2d::Segment{{-0.0, kNextAfterOne}, {2, 3}}),
                                       arc,
                                       circle,
                                       piece,
                                       Value::group({{"ellisse", expectedEllipse}}),
                                       Value::group({{"spline", writeSpline(spline)}})};

    const auto loop = readCurveLoop(input);
    ASSERT_EQ(loop.pieces.size(), expectedCurves.size());
    const auto written = writeCurveLoop(loop);
    const auto* writtenSides = written.find("lati");
    ASSERT_NE(writtenSides, nullptr);
    const auto& sides = writtenSides->asList();
    ASSERT_EQ(sides.size(), expectedCurves.size());
    for (std::size_t i = 0; i < expectedCurves.size(); ++i) {
        SCOPED_TRACE(i);
        const auto& expected = expectedCurves.at(i);
        EXPECT_EQ(canonicalText(writeAnyCurve(loop.pieces[i].curve)), canonicalText(expected));
        const bool reversed = expected.find("ellisse") != nullptr;
        EXPECT_EQ(loop.pieces[i].reversed, reversed);
        auto fields = expected.asGroup();
        fields.emplace_back("invertito", Value::boolean(reversed));
        EXPECT_EQ(canonicalText(sides[i]), canonicalText(Value::group(std::move(fields))));
    }
    EXPECT_EQ(canonicalText(writeCurveLoop(readCurveLoop(written))), canonicalText(written));
}

TEST(CorpusAnyRegionData, ReadsAndWritesEveryContourFormIncludingEmptySides) {
    const auto circle = Value::group(
        {{"cerchio",
          Value::group({{"centro", writePoint({-0.0, 2})}, {"raggio", Value::text("0x1.8p+1")}})}});
    const auto vertex =
        Value::list({Value::text("-0x0p+0"), Value::number(2), Value::text("0x1p-2")});
    const auto polyline =
        Value::group({{"vertici", Value::list({vertex})}, {"chiusa", Value::boolean(true)}});
    const auto empty = Value::group({{"lati", Value::list({})}});
    const auto circleLoop = readAnyLoop(circle);
    const auto polylineLoop = readAnyLoop(polyline);
    const auto emptyLoop = readAnyLoop(empty);
    EXPECT_TRUE(std::holds_alternative<geom2d::Circle>(circleLoop));
    EXPECT_TRUE(std::holds_alternative<geom2d::Polyline>(polylineLoop));
    ASSERT_TRUE(std::holds_alternative<geom2d::CurveLoop>(emptyLoop));
    EXPECT_TRUE(std::get<geom2d::CurveLoop>(emptyLoop).pieces.empty());
    EXPECT_EQ(canonicalText(writeAnyLoop(circleLoop)),
              canonicalText(writeCurve(geom2d::Circle{{-0.0, 2}, 3})));
    EXPECT_EQ(canonicalText(writeAnyLoop(polylineLoop)),
              canonicalText(writePolyline({{{{-0.0, 2}, 0.25}}, true})));
    EXPECT_EQ(canonicalText(writeAnyLoop(emptyLoop)), canonicalText(empty));
    for (const auto& loop : {circleLoop, polylineLoop, emptyLoop}) {
        const auto written = writeAnyLoop(loop);
        EXPECT_EQ(canonicalText(writeAnyLoop(readAnyLoop(written))), canonicalText(written));
    }
}

TEST(CorpusAnyRegionData, WritesFalseForUnclosedPolyline) {
    const auto written = writeAnyLoop(geom2d::Polyline{{{{-0.0, 2}, 0.25}}, false});
    const auto* closed = written.find("chiusa");
    ASSERT_NE(closed, nullptr);
    ASSERT_EQ(closed->kind(), Value::Kind::boolean);
    EXPECT_FALSE(closed->asBoolean());
}

TEST(CorpusAnyRegionData, ReportsMalformedContourKeysAndSideIndices) {
    const auto segment = writeCurve(geom2d::Segment{{0, 0}, {1, 2}});
    const auto badSide = [&](Value::Group fields, std::string_view path) {
        const auto input =
            Value::group({{"lati", Value::list({segment, Value::group(std::move(fields))})}});
        expectMalformed([&] { static_cast<void>(readCurveLoop(input, "bordo")); }, path);
    };
    const auto circle = writeCurve(geom2d::Circle{{1, 2}, 3});
    badSide({segment.asGroup().front(), circle.asGroup().front()}, "bordo.lati[1].cerchio");
    badSide({{"invertito", Value::boolean(false)}}, "bordo.lati[1]");
    badSide({{"sconosciuta", Value::boolean(false)}}, "bordo.lati[1].sconosciuta");
    badSide({segment.asGroup().front(), {"invertito", Value::number(1)}},
            "bordo.lati[1].invertito");
    expectMalformed(
        [] { static_cast<void>(readCurveLoop(Value::group({{"lati", Value::boolean(false)}}))); },
        "contorno.lati");
    expectMalformed(
        [&] {
            static_cast<void>(
                readAnyLoop(Value::group({circle.asGroup().front(), {"lati", Value::list({})}})));
        },
        "contorno.cerchio");
    expectMalformed(
        [] {
            static_cast<void>(readAnyLoop(
                Value::group({{"vertici", Value::list({})}, {"chiusa", Value::boolean(false)}})));
        },
        "contorno.chiusa");
}

TEST(CorpusSplineData, ReadsEllipseAndReportsBadEllipseFields) {
    const auto ellipse = readEllipse(ellipseData());
    EXPECT_EQ(ellipse.center.x, 1);
    EXPECT_EQ(ellipse.center.y, 2);
    EXPECT_EQ(ellipse.majorAxis.x, 3);
    EXPECT_EQ(ellipse.majorAxis.y, 0);
    EXPECT_EQ(ellipse.ratio, 0.5);
    EXPECT_EQ(ellipse.startParameter, 1);
    EXPECT_EQ(ellipse.endParameter, 2);
    expectMalformed([] { static_cast<void>(readEllipse(Value::group({}))); }, "ingresso.centro");
}

TEST(CorpusSplineData, ReadsAndWritesSplineWithoutChangingDoubleBits) {
    auto fields = splineFields(Value::text("0x1p+0"));
    constexpr double kNextAfterOne = 0x1.0000000000001p+0;
    EXPECT_TRUE(readSpline(Value::group(fields)).weights.empty());
    fields.emplace_back("pesi",
                        Value::list({Value::text("0x1.0000000000001p+0"), Value::number(2)}));
    const auto spline = readSpline(Value::group(std::move(fields)));
    EXPECT_EQ(spline.degree, 1);
    ASSERT_EQ(spline.knots.size(), 4U);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(spline.knots.front()),
              std::bit_cast<std::uint64_t>(-0.0));
    EXPECT_EQ(std::bit_cast<std::uint64_t>(spline.knots.back()),
              std::bit_cast<std::uint64_t>(kNextAfterOne));
    ASSERT_EQ(spline.weights.size(), 2U);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(spline.weights.front()),
              std::bit_cast<std::uint64_t>(kNextAfterOne));

    const auto expected = Value::group(
        {{"grado", Value::integer(1)},
         {"nodi", Value::list({Value::number(-0.0), Value::number(0), Value::number(kNextAfterOne),
                               Value::number(kNextAfterOne)})},
         {"punti_di_controllo", Value::list({writePoint({0, 0}), writePoint({2, 1})})},
         {"pesi", Value::list({Value::number(kNextAfterOne), Value::number(2)})}});
    const auto written = writeSpline(spline);
    EXPECT_EQ(canonicalText(written), canonicalText(expected));
    EXPECT_EQ(canonicalText(writeSpline(readSpline(written))), canonicalText(expected));

    const auto nonrational = writeSpline(readSpline(Value::group(splineFields())));
    ASSERT_NE(nonrational.find("pesi"), nullptr);
    EXPECT_TRUE(nonrational.find("pesi")->asList().empty());
    EXPECT_TRUE(readSpline(nonrational).weights.empty());
}

TEST(CorpusSplineData, ReportsMalformedSplineWithKeyPaths) {
    expectMalformed([] { static_cast<void>(readSpline(Value::group({}), "seconda_spline")); },
                    "seconda_spline.grado");
    const std::array invalidDegrees = {
        Value::number(1.5), Value::number(std::numeric_limits<double>::infinity()),
        Value::number(2.0 * std::numeric_limits<int>::max()), Value::text("not a number")};
    for (const auto& degree : invalidDegrees) {
        expectMalformed([&] { static_cast<void>(readSpline(Value::group(splineFields(degree)))); },
                        "spline.grado");
    }
    auto fields = splineFields();
    fields.emplace_back("pesi", Value::boolean(false));
    expectMalformed([&] { static_cast<void>(readSpline(Value::group(fields))); }, "spline.pesi");
    fields.back().second = Value::list({Value::boolean(false)});
    expectMalformed([&] { static_cast<void>(readSpline(Value::group(fields))); }, "spline.pesi[0]");
}

TEST(CorpusSplineData, ReadsWritesAndChecksPositions) {
    using geom2d::Location;
    const std::array locations = {
        std::pair{"beforeStart", Location::beforeStart}, std::pair{"atStart", Location::atStart},
        std::pair{"inside", Location::inside}, std::pair{"atEnd", Location::atEnd},
        std::pair{"afterEnd", Location::afterEnd}};
    for (const auto& [name, location] : locations) {
        const auto input =
            Value::group({{"posizione", Value::text(name)}, {"parametro", Value::number(0.25)}});
        const auto parsed = readSplinePosition(input);
        EXPECT_EQ(parsed.location, location);
        EXPECT_EQ(parsed.parameter, 0.25);
        const auto expected =
            Value::group({{"posizione", Value::name(name)}, {"parametro", Value::number(0.25)}});
        const auto spline = writeSplinePosition(parsed);
        const auto any = writeAnyPosition({location, 0.25});
        EXPECT_EQ(canonicalText(spline), canonicalText(expected));
        EXPECT_EQ(canonicalText(any), canonicalText(expected));
        EXPECT_EQ(readSplinePosition(spline).location, location);
        EXPECT_EQ(readSplinePosition(spline).parameter, 0.25);
        EXPECT_EQ(readSplinePosition(any).location, location);
        EXPECT_EQ(readSplinePosition(any).parameter, 0.25);
    }
    const auto badLocation = Value::group({{"posizione", Value::text("unknown")}});
    expectMalformed([&] { static_cast<void>(readSplinePosition(badLocation, "sulla_prima")); },
                    "sulla_prima.posizione");
    const auto noParameter = Value::group({{"posizione", Value::text("inside")}});
    expectMalformed([&] { static_cast<void>(readSplinePosition(noParameter, "sulla_prima")); },
                    "sulla_prima.parametro");
}

TEST(CorpusSplineData, ReadsFitDataAndKeepsOptionalDefaults) {
    using geom2d::KnotParameterization;
    const auto points = Value::list({writePoint({0, 0}), writePoint({2, 1})});
    const auto minimal =
        readFitData(Value::group({{"punti", points}, {"nodi", Value::text("chord")}}));
    ASSERT_EQ(minimal.points.size(), 2U);
    EXPECT_EQ(minimal.points.back().x, 2);
    EXPECT_EQ(minimal.points.back().y, 1);
    EXPECT_EQ(minimal.knots, KnotParameterization::chord);
    EXPECT_FALSE(minimal.startTangent.has_value());
    EXPECT_FALSE(minimal.endTangent.has_value());
    EXPECT_FALSE(minimal.closed);
    EXPECT_EQ(minimal.tolerance, 0);

    const std::array knotNames = {std::pair{"chord", KnotParameterization::chord},
                                  std::pair{"squareRoot", KnotParameterization::squareRoot},
                                  std::pair{"uniform", KnotParameterization::uniform}};
    for (const auto& [name, knots] : knotNames) {
        const auto written = writeName(knots);
        EXPECT_EQ(written.kind(), Value::Kind::name);
        EXPECT_EQ(written.asString(), name);
        const auto data = readFitData(Value::group({{"punti", points},
                                                    {"nodi", written},
                                                    {"tangente_iniziale", writePoint({1, 0})},
                                                    {"tangente_finale", writePoint({0, 1})},
                                                    {"chiusa", Value::boolean(true)},
                                                    {"tolleranza", Value::text("0x1p-1")}}));
        EXPECT_EQ(data.knots, knots);
        EXPECT_TRUE(data.startTangent.has_value());
        const auto start = data.startTangent.value_or(robust::Point2{});
        EXPECT_EQ(start.x, 1);
        EXPECT_EQ(start.y, 0);
        EXPECT_TRUE(data.endTangent.has_value());
        const auto end = data.endTangent.value_or(robust::Point2{});
        EXPECT_EQ(end.x, 0);
        EXPECT_EQ(end.y, 1);
        EXPECT_TRUE(data.closed);
        EXPECT_EQ(data.tolerance, 0.5);
    }
    const auto unknown = Value::group({{"punti", points}, {"nodi", Value::text("unknown")}});
    expectMalformed([&] { static_cast<void>(readFitData(unknown, "passaggio")); },
                    "passaggio.nodi");
    const auto wrongBoolean = Value::group(
        {{"punti", points}, {"nodi", Value::text("chord")}, {"chiusa", Value::number(1)}});
    expectMalformed([&] { static_cast<void>(readFitData(wrongBoolean, "passaggio")); },
                    "passaggio.chiusa");
}

TEST(CorpusAnyCurveData, ReadsAllCurveAlternatives) {
    const std::array<geom2d::Curve, 4> curves = {
        geom2d::Segment{{1, 2}, {3, 4}}, geom2d::Arc{{1, 2}, 3, 4, 5}, geom2d::Circle{{1, 2}, 3},
        geom2d::PolylineSegment{{1, 2}, {3, 4}, 0.5}};
    for (const auto& curve : curves) {
        const auto written = writeCurve(curve);
        const auto actual = readAnyCurve(written);
        std::visit(
            [&](const auto& piece) {
                using Piece = std::remove_cvref_t<decltype(piece)>;
                const auto* read = std::get_if<Piece>(&actual);
                ASSERT_NE(read, nullptr);
                EXPECT_EQ(canonicalText(writeCurve(*read)), canonicalText(written));
            },
            curve);
    }
    const auto ellipse = readAnyCurve(Value::group({{"ellisse", ellipseData()}}));
    ASSERT_TRUE(std::holds_alternative<geom2d::Ellipse>(ellipse));
    EXPECT_EQ(std::get<geom2d::Ellipse>(ellipse).ratio, 0.5);
    const auto spline = readAnyCurve(Value::group({{"spline", Value::group(splineFields())}}));
    ASSERT_TRUE(std::holds_alternative<geom2d::Spline>(spline));
    EXPECT_EQ(std::get<geom2d::Spline>(spline).degree, 1);
}

TEST(CorpusAnyCurveData, ValidatesCurveTagAndReportsNestedPath) {
    const auto two =
        Value::group({{"ellisse", ellipseData()}, {"spline", Value::group(splineFields())}});
    expectMalformed([&] { static_cast<void>(readAnyCurve(two, "prima")); }, "prima");
    const auto unknown = Value::group({{"sconosciuta", Value::group({})}});
    expectMalformed([&] { static_cast<void>(readAnyCurve(unknown, "prima")); },
                    "prima.sconosciuta");
    const auto badSpline = Value::group({{"spline", Value::group({})}});
    expectMalformed([&] { static_cast<void>(readAnyCurve(badSpline, "prima")); },
                    "prima.spline.grado");
}

TEST(CorpusAnyCurveData, ReadsChainAndRejectsCirclesAndNonBooleanReversal) {
    const auto segment = writeCurve(geom2d::Segment{{1, 2}, {3, 4}});
    const auto forward = readChainPiece(segment);
    EXPECT_FALSE(forward.reversed);
    ASSERT_TRUE(std::holds_alternative<geom2d::Segment>(forward.curve));
    EXPECT_EQ(std::get<geom2d::Segment>(forward.curve).end.x, 3);

    const auto reverse = readChainPiece(Value::group(
        {{"invertito", Value::boolean(true)}, {"spline", Value::group(splineFields())}}));
    EXPECT_TRUE(reverse.reversed);
    ASSERT_TRUE(std::holds_alternative<geom2d::Spline>(reverse.curve));
    EXPECT_EQ(std::get<geom2d::Spline>(reverse.curve).degree, 1);

    const auto circle = writeCurve(geom2d::Circle{{1, 2}, 3});
    expectMalformed([&] { static_cast<void>(readChainPiece(circle, "catena[0]")); },
                    "catena[0].cerchio");
    const auto badFlag =
        Value::group({segment.asGroup().front(), {"invertito", Value::text("true")}});
    expectMalformed([&] { static_cast<void>(readChainPiece(badFlag, "catena[0]")); },
                    "catena[0].invertito");
}

TEST(CorpusAnyCurveData, ReadsAndWritesMeasuredFromNamesAndWritesOffsetNames) {
    using geom2d::MeasuredFrom;
    const std::array ends = {std::pair{"start", MeasuredFrom::start},
                             std::pair{"end", MeasuredFrom::end}};
    for (const auto& [name, end] : ends) {
        EXPECT_EQ(readMeasuredFrom(Value::text(name)), end);
        const auto written = writeName(end);
        EXPECT_EQ(written.kind(), Value::Kind::name);
        EXPECT_EQ(written.asString(), name);
        EXPECT_EQ(readMeasuredFrom(written), end);
    }
    expectMalformed([] { static_cast<void>(readMeasuredFrom(Value::text("middle"))); }, "estremo");
    expectMalformed([] { static_cast<void>(readMeasuredFrom(Value::boolean(false))); }, "estremo");

    using geom2d::OffsetOutcome;
    const std::array outcomes = {std::pair{"done", OffsetOutcome::done},
                                 std::pair{"vanished", OffsetOutcome::vanished},
                                 std::pair{"failed", OffsetOutcome::failed}};
    for (const auto& [name, outcome] : outcomes) {
        const auto written = writeName(outcome);
        EXPECT_EQ(written.kind(), Value::Kind::name);
        EXPECT_EQ(written.asString(), name);
    }
}

TEST(CorpusAnyCurveData, WritesPolylineInInputForm) {
    const auto input = Value::group(
        {{"vertici",
          Value::list({Value::list({Value::number(1), Value::number(2), Value::number(0.5)}),
                       Value::list({Value::number(3), Value::number(4), Value::number(-0.0)})})},
         {"chiusa", Value::boolean(true)}});
    const auto written = writePolyline(readPolyline(input));
    EXPECT_EQ(canonicalText(written), canonicalText(input));
    EXPECT_EQ(canonicalText(writePolyline(readPolyline(written))), canonicalText(input));
}

class CorpusResults : public testing::Test {
protected:
    void SetUp() override {
        // A unique directory also separates independently running ctest processes.
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto name = "ss-corpus-" + std::to_string(nonce);
        m_directory = std::filesystem::temp_directory_path() / name;
        std::filesystem::create_directory(m_directory);
        m_file = m_directory / "results.txt";
    }

    void TearDown() override { std::filesystem::remove_all(m_directory); }

    static Case fixture(std::string id, int pending = 0, std::string operation = "fixture") {
        auto input = Value::group({{"operazione", Value::text(std::move(operation))}});
        return {std::move(id), "robust", pending, std::move(input), Value::group({})};
    }

    static std::string contents(const std::filesystem::path& file) {
        // Copy through rdbuf: GCC 13 at -O3 reports a false -Wnull-dereference
        // inside libstdc++ when building a string from istreambuf_iterator.
        const std::ifstream stream(file, std::ios::binary);
        std::ostringstream buffer;
        buffer << stream.rdbuf();
        return std::move(buffer).str();
    }

    [[nodiscard]] const std::filesystem::path& resultsFile() const { return m_file; }

private:
    std::filesystem::path m_directory;
    std::filesystem::path m_file;
};

Value fixtureOperation(const Value& /*input*/) {
    return Value::number(-0.0);
}

const Registration kFixtureOperation("fixture", fixtureOperation);

Value malformedOperation(const Value& input) {
    return Value::number(readNumber(field(input, "missing")));
}

const Registration kMalformedOperation("malformedFixture", malformedOperation);

TEST_F(CorpusResults, SortsRowsSkipsPendingAndIgnoresExpectedMismatch) {
    const std::array table = {fixture("z"), fixture("pending", 35, "unregistered"), fixture("a")};
    EXPECT_EQ(writeResults(table, resultsFile()), 0);
    std::string expected = "# casi: 2\n";
    expected += "robust/a -0x0.0000000000000p+0\n";
    expected += "robust/z -0x0.0000000000000p+0\n";
    EXPECT_EQ(contents(resultsFile()), expected);
    EXPECT_FALSE(std::filesystem::exists(resultsFile().string() + ".tmp"));
    EXPECT_EQ(writeResults(table, resultsFile()), 0);
}

TEST_F(CorpusResults, MissingOperationProducesErrorAndNoPublishedFile) {
    const std::array table = {fixture("missing", 0, "unregistered")};
    EXPECT_EQ(writeResults(table, resultsFile()), 1);
    EXPECT_FALSE(std::filesystem::exists(resultsFile()));
    EXPECT_NE(contents(resultsFile().string() + ".tmp").find("robust/missing ERRORE"),
              std::string::npos);
}

TEST_F(CorpusResults, MalformedInputProducesErrorAndPreservesPreviousCompleteFile) {
    EXPECT_EQ(writeResults({}, resultsFile()), 0);
    const std::array table = {fixture("bad", 0, "malformedFixture")};
    EXPECT_EQ(writeResults(table, resultsFile()), 1);
    EXPECT_EQ(contents(resultsFile()), "# casi: 0\n");
    EXPECT_NE(contents(resultsFile().string() + ".tmp").find("ingresso.missing"),
              std::string::npos);
}

TEST_F(CorpusResults, RejectsOtherOptionsAndEmptyFileName) {
    const auto option = "--ss-results=" + resultsFile().string();
    const std::array<std::string_view, 2> arguments = {option, "--gtest_filter=*"};
    EXPECT_EQ(runResults({}, arguments), 2);
    const std::array<std::string_view, 1> empty = {"--ss-results="};
    EXPECT_EQ(runResults({}, empty), 2);
    EXPECT_FALSE(std::filesystem::exists(resultsFile()));
    const std::array<std::string_view, 1> valid = {option};
    EXPECT_EQ(runResults({}, valid), 0);
    EXPECT_EQ(contents(resultsFile()), "# casi: 0\n");
}

TEST(CorpusRegistration, DuplicateOperationIsReported) {
    // Run in a child process so the intentional duplicate cannot affect any
    // other test, regardless of GoogleTest ordering or ctest parallelism.
    EXPECT_EXIT(
        {
            const Registration duplicate("fixture", fixtureOperation);
            std::_Exit(registrationErrors().empty() ? 1 : 0);
        },
        testing::ExitedWithCode(0), "");
}

}  // namespace
}  // namespace solid_space::corpus

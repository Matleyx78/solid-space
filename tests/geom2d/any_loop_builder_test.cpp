// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The loops returned by detectBoundary among curves of any kind
// (any_loop_builder.hpp), from stretches written by hand: the data of issues
// #508, #509 and #510, of the first minutes of PR #511 and of H1 and H2 of
// autocad-retini-curvi.dxf. The reference cases of RS10b-RS10d go through
// detectBoundary (PS10).

#include "any_loop_builder.hpp"

#include "any_pairs.hpp"
#include "arrangement.hpp"
#include "boundary_rule.hpp"
#include "carriers.hpp"
#include "positions.hpp"
#include "region_parts.hpp"
#include "solid_space/geom2d/any_region.hpp"
#include "solid_space/geom2d/boundary.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "solid_space/robust/tolerance.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using Loop = std::vector<FoundStretch>;
using Curves = std::vector<AnyCurve>;

// --- Stretches by hand -----------------------------------------------------------

FoundVertex at(std::size_t place, Point2 point) {
    return {place, point, 0.0, exactPoint(point)};
}

FoundVertex near(std::size_t place, Point2 point, double error) {
    return {place, point, error, std::nullopt};
}

FoundPassage direction(bool reversed) {
    return {{}, {}, reversed};
}

FoundStretch straight(const FoundVertex& start, std::size_t curve, bool reversed = false) {
    FoundStretch stretch;
    stretch.start = start;
    stretch.curve = curve;
    stretch.passages = {direction(reversed)};
    return stretch;
}

FoundStretch link(const FoundVertex& start, std::size_t low, std::size_t high) {
    FoundStretch stretch;
    stretch.start = start;
    stretch.source = FoundSource::link;
    stretch.curve = low;
    stretch.otherCurve = high;
    return stretch;
}

FoundStretch extension(const FoundVertex& start, std::size_t curve, bool reversed) {
    FoundStretch stretch = straight(start, curve, reversed);
    stretch.source = FoundSource::extension;
    return stretch;
}

FoundStretch circular(const FoundVertex& start, std::size_t curve, const Circle& circle,
                      bool counterclockwise, bool aboveHalfTurn) {
    FoundStretch stretch = straight(start, curve, !counterclockwise);
    const CurveMeaning meaning = meaningOf(circle);
    stretch.circle = FoundCircle{std::get<ArcMeaning>(meaning.support).circle, counterclockwise};
    stretch.aboveHalfTurn = aboveHalfTurn;
    return stretch;
}

AnyPosition inside(double parameter) {
    return {Location::inside, parameter};
}

const AnyPosition kStart{Location::atStart, 0.0};
const AnyPosition kEnd{Location::atEnd, 0.0};

FoundStretch elliptical(const FoundVertex& start, std::size_t curve, AnyPosition from,
                        AnyPosition to, bool aboveHalfTurn, bool reversed = false) {
    FoundStretch stretch;
    stretch.start = start;
    stretch.curve = curve;
    stretch.passages = {{{from, 0}, {to, 0}, reversed}};
    stretch.aboveHalfTurn = aboveHalfTurn;
    return stretch;
}

// A passage of a spline of the tests, whose parameters are multiples of 1/2 up
// to `last`: the place is twice the parameter.
FoundPassage passage(double from, double to, double last, bool reversed = false) {
    const auto end = [&](double parameter) {
        AnyPosition position = inside(parameter);
        if (parameter == 0.0) {
            position.location = Location::atStart;
        } else if (parameter == last) {
            position.location = Location::atEnd;
        }
        return PassageEnd{position, static_cast<std::size_t>(2.0 * parameter)};
    };
    return {end(from), end(to), reversed};
}

FoundStretch splined(const FoundVertex& start, std::size_t curve,
                     std::vector<FoundPassage> passages) {
    FoundStretch stretch;
    stretch.start = start;
    stretch.curve = curve;
    stretch.passages = std::move(passages);
    return stretch;
}

// The spline of degree 1 through some points, with knots 0, 0, 1, 2, ...
Spline chain(std::vector<Point2> points) {
    Spline spline;
    spline.degree = 1;
    spline.knots.push_back(0.0);
    for (std::size_t k = 0; k < points.size(); ++k) {
        spline.knots.push_back(static_cast<double>(k));
    }
    spline.knots.push_back(spline.knots.back());
    spline.controlPoints = std::move(points);
    return spline;
}

// --- Reading a result --------------------------------------------------------------

void write(std::ostream& out, Point2 point) {
    out << '(' << point.x << ' ' << point.y << ')';
}

void write(std::ostream& out, const AnyCurve& curve) {
    if (const auto* segment = std::get_if<Segment>(&curve)) {
        out << "segment ";
        write(out, segment->start);
        write(out, segment->end);
    } else if (const auto* piece = std::get_if<PolylineSegment>(&curve)) {
        out << "arc ";
        write(out, piece->start);
        write(out, piece->end);
        out << piece->bulge;
    } else if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        out << "ellipse ";
        write(out, ellipse->center);
        write(out, ellipse->majorAxis);
        out << ellipse->ratio << ' ' << ellipse->startParameter << ' ' << ellipse->endParameter;
    } else if (const auto* spline = std::get_if<Spline>(&curve)) {
        out << "spline " << spline->degree;
        for (const double knot : spline->knots) {
            out << ' ' << knot;
        }
        for (const Point2 point : spline->controlPoints) {
            write(out, point);
        }
        for (const double weight : spline->weights) {
            out << ' ' << weight;
        }
    } else {
        out << "unexpected";
    }
}

std::string bitsOf(const AnyCurve& curve) {
    std::ostringstream out;
    out << std::hexfloat;
    write(out, curve);
    return out.str();
}

// Every double of a loop and its origins, with no rounding.
std::string bitsOf(const AnyLoop& loop, std::span<const LoopPieceOrigin> origins) {
    std::ostringstream out;
    out << std::hexfloat;
    if (const auto* circle = std::get_if<Circle>(&loop)) {
        out << "circle ";
        write(out, circle->center);
        out << circle->radius << '\n';
    } else if (const auto* polyline = std::get_if<Polyline>(&loop)) {
        out << "polyline " << polyline->closed << '\n';
        for (const PolylineVertex& vertex : polyline->vertices) {
            write(out, vertex.position);
            out << vertex.bulge << '\n';
        }
    } else if (const auto* pieces = std::get_if<CurveLoop>(&loop)) {
        for (const CurveLoopPiece& piece : pieces->pieces) {
            write(out, piece.curve);
            out << ' ' << piece.reversed << '\n';
        }
    }
    for (const LoopPieceOrigin& origin : origins) {
        out << static_cast<int>(origin.source) << ' ' << origin.curve << ' ' << origin.otherCurve
            << ' ' << origin.reversed << '\n';
    }
    return out.str();
}

std::string bitsOf(const BuiltAnyLoop& built) {
    std::ostringstream out;
    out << std::hexfloat << bitsOf(built.region.loop, built.region.origins);
    for (const SequencePoint& point : built.sequence) {
        write(out, point.point);
    }
    return out.str();
}

std::vector<CurveLoopPiece> piecesOf(const BuiltAnyLoop& built) {
    const auto* loop = std::get_if<CurveLoop>(&built.region.loop);
    if (loop == nullptr) {
        ADD_FAILURE() << "not a CurveLoop";
        return {};
    }
    return loop->pieces;
}

Endpoints endsOf(const CurveLoopPiece& piece) {
    Endpoints ends;
    if (const auto* segment = std::get_if<Segment>(&piece.curve)) {
        ends = {segment->start, segment->end};
    } else if (const auto* arc = std::get_if<PolylineSegment>(&piece.curve)) {
        ends = {arc->start, arc->end};
    } else if (const auto* ellipse = std::get_if<Ellipse>(&piece.curve)) {
        ends = endpoints(*ellipse).value();
    } else if (const auto* spline = std::get_if<Spline>(&piece.curve)) {
        ends = endpoints(*spline).value();
    }
    if (piece.reversed) {
        std::swap(ends.start, ends.end);
    }
    return ends;
}

double distance(Point2 a, Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// The check of nestContours and clipToRegion on a piece of a CurveLoop: for a
// circular one, also of its whole circle.
bool passesTheChecks(const AnyCurve& curve) {
    if (checkAnyCurve(curve, 0).has_value()) {
        return false;
    }
    const auto* arc = std::get_if<PolylineSegment>(&curve);
    return arc == nullptr ||
           checkedLoopPieces(Polyline{{{arc->start, arc->bulge}, {arc->end, 0.0}}, true}, 0)
               .hasValue();
}

// Builds a loop from every one of its stretches: the result is the same, its
// pieces pass the checks of a loop, its origins and its sequence have
// one entry per piece, and no joint is longer than `joint` (the longest link
// or extension that a joint stands for) plus the error of any_region.hpp.
std::optional<BuiltAnyLoop> tryBuild(const Curves& curves, Loop loop, double joint) {
    const AnyLoopBuilder builder(curves);
    const std::optional<BuiltAnyLoop> built = builder.build(loop);
    for (std::size_t k = 1; k < loop.size(); ++k) {
        std::rotate(loop.begin(), loop.begin() + 1, loop.end());
        const std::optional<BuiltAnyLoop> turned = builder.build(loop);
        EXPECT_EQ(built.has_value(), turned.has_value());
        if (built && turned) {
            EXPECT_EQ(bitsOf(*built), bitsOf(*turned)) << "turned by " << k;
        }
    }
    if (!built) {
        return built;
    }
    const auto* pieces = std::get_if<CurveLoop>(&built->region.loop);
    if (pieces == nullptr) {
        return built;
    }
    double magnitude = 0.0;
    for (const AnyCurve& curve : curves) {
        magnitude = std::max(magnitude, anyMagnitude(curve));
    }
    const std::size_t count = pieces->pieces.size();
    EXPECT_GT(count, 0U);
    EXPECT_EQ(built->region.origins.size(), count);
    EXPECT_EQ(built->sequence.size(), count);
    for (std::size_t k = 0; k < count; ++k) {
        EXPECT_TRUE(passesTheChecks(pieces->pieces[k].curve)) << "piece " << k;
        const Endpoints here = endsOf(pieces->pieces[k]);
        const Endpoints next = endsOf(pieces->pieces[(k + 1) % count]);
        EXPECT_LE(distance(here.end, next.start), joint + 2.0 * kRelativeLoopError * magnitude)
            << "after piece " << k;
        if (k < built->sequence.size()) {
            EXPECT_LE(distance(here.start, built->sequence[k].point),
                      2.0 * kRelativeLoopError * magnitude);
        }
    }
    return built;
}

BuiltAnyLoop build(const Curves& curves, const Loop& loop, double joint = 0.0) {
    auto built = tryBuild(curves, loop, joint);
    if (!built) {
        ADD_FAILURE() << "no loop";
        return {};
    }
    return std::move(*built);
}

void expectOrigin(const LoopPieceOrigin& origin, LoopPieceSource source, std::size_t curve,
                  std::size_t otherCurve, bool reversed) {
    EXPECT_EQ(origin.source, source);
    EXPECT_EQ(origin.curve, curve);
    EXPECT_EQ(origin.otherCurve, otherCurve);
    EXPECT_EQ(origin.reversed, reversed);
}

void expectSegment(const CurveLoopPiece& piece, Point2 start, Point2 end) {
    EXPECT_FALSE(piece.reversed);
    EXPECT_EQ(bitsOf(piece.curve), bitsOf(AnyCurve{Segment{start, end}}));
}

// --- H1 and H2 -----------------------------------------------------------------------

TEST(AnyLoopBuilder, H1IsTwoPiecesWithOneJoint) {
    // The parameter written in the drawing, three doubles below pi: the gap
    // comes from there, so std::numbers::pi would be another case.
    // NOLINTNEXTLINE(modernize-use-std-numbers)
    const Ellipse ellipse{{40.0, 30.0}, {25.0, 0.0}, 0.48, 0.0, 3.141592653589792};
    const Curves curves{ellipse, Segment{{15.0, 30.0}, {65.0, 30.0}}};
    const Point2 end = endpoints(ellipse).value().end;
    // The gap of the drawing: the arc does not end at the double (15, 30).
    ASSERT_NE(end.y, 30.0);
    const Loop loop{elliptical(at(2, {65.0, 30.0}), 0, kStart, kEnd, false), link(at(1, end), 0, 1),
                    straight(at(0, {15.0, 30.0}), 1)};
    const BuiltAnyLoop built = build(curves, loop, 2e-14);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 2U);
    expectSegment(pieces[0], {15.0, 30.0}, {65.0, 30.0});
    EXPECT_EQ(bitsOf(pieces[1].curve), bitsOf(AnyCurve{ellipse}));
    EXPECT_FALSE(pieces[1].reversed);
    expectOrigin(built.region.origins[0], LoopPieceSource::curve, 1, 1, false);
    expectOrigin(built.region.origins[1], LoopPieceSource::curve, 0, 0, false);
}

TEST(AnyLoopBuilder, H2IsFourPiecesWithTheWholeSplineReversed) {
    Spline spline;
    spline.degree = 3;
    spline.knots = {0.0,
                    0.0,
                    0.0,
                    0.0,
                    23.43074902771996,
                    44.97140825625797,
                    64.18078096855651,
                    90.80783487994521,
                    90.80783487994521,
                    90.80783487994521,
                    90.80783487994521};
    spline.controlPoints = {{110.0, 30.0},
                            {114.309756152886, 39.27202897357496},
                            {122.581613070779, 57.06813953927583},
                            {145.2733803154982, 30.85892177262961},
                            {162.6002463675264, 63.06812442312062},
                            {170.4436509808552, 42.15104112114423},
                            {175.0, 30.0}};
    const Curves curves{spline, Segment{{175.0, 30.0}, {175.0, 15.0}},
                        Segment{{175.0, 15.0}, {110.0, 15.0}},
                        Segment{{110.0, 15.0}, {110.0, 30.0}}};
    const Loop loop{straight(at(1, {110.0, 30.0}), 3, true),
                    straight(at(0, {110.0, 15.0}), 2, true),
                    straight(at(2, {175.0, 15.0}), 1, true),
                    splined(at(3, {175.0, 30.0}), 0, {{{kStart, 0}, {kEnd, 1}, true}})};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 4U);
    expectSegment(pieces[0], {110.0, 15.0}, {175.0, 15.0});
    expectSegment(pieces[1], {175.0, 15.0}, {175.0, 30.0});
    EXPECT_EQ(bitsOf(pieces[2].curve), bitsOf(AnyCurve{spline}));
    EXPECT_TRUE(pieces[2].reversed);
    expectSegment(pieces[3], {110.0, 30.0}, {110.0, 15.0});
    expectOrigin(built.region.origins[0], LoopPieceSource::curve, 2, 2, true);
    expectOrigin(built.region.origins[2], LoopPieceSource::curve, 0, 0, true);
}

// --- Splines: the seam (#508) ----------------------------------------------------------

// The figure eight of #508: it crosses itself at (0, 0), parameters 1/2 and
// 5/2; the right eye runs clockwise along the spline, the left one
// counterclockwise and through the seam.
Spline eight() {
    return chain({{-2.0, -1.0}, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, {-2.0, -1.0}});
}

TEST(AnyLoopBuilder, AnEyeIsOnePiece) {
    const Curves curves{eight()};
    const Loop loop{splined(at(1, {0.0, 0.0}), 0, {passage(0.5, 2.5, 4.0, true)})};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_TRUE(pieces[0].reversed);
    const auto& piece = std::get<Spline>(pieces[0].curve);
    EXPECT_EQ(piece.knots, (std::vector<double>{0.5, 0.5, 1.0, 2.0, 2.5, 2.5}));
    const Endpoints ends = endpoints(piece).value();
    EXPECT_EQ(distance(ends.start, {0.0, 0.0}), 0.0);
    EXPECT_EQ(distance(ends.end, {0.0, 0.0}), 0.0);
}

TEST(AnyLoopBuilder, AnEyeThroughTheSeamIsTwoPieces) {
    const Curves curves{eight()};
    const Loop loop{splined(at(1, {0.0, 0.0}), 0, {passage(2.5, 4.0, 4.0)}),
                    splined(at(0, {-2.0, -1.0}), 0, {passage(0.0, 0.5, 4.0)})};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_FALSE(pieces[0].reversed);
    EXPECT_FALSE(pieces[1].reversed);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots, (std::vector<double>{0.0, 0.0, 0.5, 0.5}));
    EXPECT_EQ(std::get<Spline>(pieces[1].curve).knots,
              (std::vector<double>{2.5, 2.5, 3.0, 4.0, 4.0}));
}

TEST(AnyLoopBuilder, AWholeClosedSplineKeepsItsDoubles) {
    // A square from its corner (4, 4), touched from outside at (0, 2).
    const Spline square = chain({{4.0, 4.0}, {0.0, 4.0}, {0.0, 0.0}, {4.0, 0.0}, {4.0, 4.0}});
    const Curves curves{square};
    const Loop loop{splined(at(1, {4.0, 4.0}), 0, {passage(0.0, 1.5, 4.0)}),
                    splined(at(0, {0.0, 2.0}), 0, {passage(1.5, 4.0, 4.0)})};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_EQ(bitsOf(pieces[0].curve), bitsOf(AnyCurve{square}));
    // For a single closed piece, its start.
    EXPECT_EQ(distance(built.sequence[0].point, {4.0, 4.0}), 0.0);
}

TEST(AnyLoopBuilder, ATouchedSplineIsNotDivided) {
    // Touched at (5, 5) and extended past its end: the piece is still the
    // whole spline, and the extension a joint.
    const Spline spline = chain({{10.0, 0.0}, {5.0, 5.0}, {1e-7, 1e-7}});
    const Curves curves{spline, Segment{{0.0, 0.0}, {10.0, 0.0}}};
    const Loop loop{straight(at(0, {0.0, 0.0}), 1),
                    splined(at(3, {10.0, 0.0}), 0, {passage(0.0, 1.0, 2.0)}),
                    splined(at(2, {5.0, 5.0}), 0, {passage(1.0, 2.0, 2.0)}),
                    extension(at(1, {1e-7, 1e-7}), 0, false)};
    const auto pieces = piecesOf(build(curves, loop, 2e-7));
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_EQ(bitsOf(pieces[1].curve), bitsOf(AnyCurve{spline}));
}

// --- Splines: the traversals (#509) -------------------------------------------------------

TEST(AnyLoopBuilder, TheTraversalThatGoesOnWins) {
    const Curves curves{chain({{0.0, 0.0}, {10.0, 0.0}, {0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}}),
                        Segment{{10.0, 10.0}, {0.0, 0.0}}};
    std::vector<FoundPassage> repeated{passage(0.0, 1.0, 4.0), passage(1.0, 2.0, 4.0, true),
                                       passage(2.0, 3.0, 4.0)};
    for (int order = 0; order < 3; ++order) {
        std::rotate(repeated.begin(), repeated.begin() + 1, repeated.end());
        const Loop loop{splined(at(0, {0.0, 0.0}), 0, repeated),
                        splined(at(1, {10.0, 0.0}), 0, {passage(3.0, 4.0, 4.0)}),
                        straight(at(2, {10.0, 10.0}), 1)};
        const auto pieces = piecesOf(build(curves, loop));
        ASSERT_EQ(pieces.size(), 2U);
        EXPECT_FALSE(pieces[0].reversed);
        EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
                  (std::vector<double>{2.0, 2.0, 3.0, 4.0, 4.0}));
    }
}

TEST(AnyLoopBuilder, ALoopRunTwiceIsReturnedOnce) {
    // Counterclockwise from (4, 0), which is not the smallest vertex.
    const std::vector<Point2> once{{4.0, 0.0}, {4.0, 4.0}, {0.0, 4.0}, {0.0, 0.0}};
    std::vector<Point2> twice = once;
    twice.insert(twice.end(), once.begin(), once.end());
    twice.push_back(once.front());
    for (const bool reversed : {false, true}) {
        if (reversed) {
            std::reverse(twice.begin(), twice.end());
        }
        const Curves curves{chain(twice)};
        Loop loop;
        const std::vector<std::size_t> places{2, 3, 1, 0};
        for (std::size_t side = 0; side < 4; ++side) {
            const auto from = static_cast<double>(reversed ? 3 - side : side);
            loop.push_back(splined(at(places[side], once[side]), 0,
                                   {passage(from + 4.0, from + 5.0, 8.0, reversed),
                                    passage(from, from + 1.0, 8.0, reversed)}));
        }
        const auto pieces = piecesOf(build(curves, loop));
        ASSERT_EQ(pieces.size(), 1U);
        EXPECT_EQ(pieces[0].reversed, reversed);
        EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
                  (std::vector<double>{0.0, 0.0, 1.0, 2.0, 3.0, 4.0, 4.0}));
    }
}

TEST(AnyLoopBuilder, ATieGoesToTheFirstTraversal) {
    // Minutes of PR #511: [0, 1] against the spline and [1, 2] along it.
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{5.0, -10.0};
    const Curves curves{chain({a, b, a, {-5.0, 5.0}}), Segment{a, c}, Segment{c, b}};
    const Loop loop{straight(at(0, a), 1), straight(at(1, c), 2),
                    splined(at(2, b), 0, {passage(1.0, 2.0, 3.0), passage(0.0, 1.0, 3.0, true)})};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_TRUE(pieces[2].reversed);
    EXPECT_EQ(std::get<Spline>(pieces[2].curve).knots, (std::vector<double>{0.0, 0.0, 1.0, 1.0}));
    expectOrigin(built.region.origins[2], LoopPieceSource::curve, 0, 0, true);
}

TEST(AnyLoopBuilder, PartlySharedTraversalsChooseStretchByStretch) {
    // Three stretches AB, BC, CD and D back to A by a segment. The spline runs
    // ABC, then (away from the loop) BCD: the two chains have two stretches
    // each and share BC, which goes to the first of them.
    const Point2 a{0.0, 0.0};
    const Point2 b{4.0, 0.0};
    const Point2 c{8.0, 0.0};
    const Point2 d{8.0, 4.0};
    const Curves curves{chain({a, b, c, {6.0, -5.0}, b, c, d}), Segment{d, a}};
    const Loop loop{
        splined(at(0, a), 0, {passage(0.0, 1.0, 6.0)}),
        splined(at(1, b), 0, {passage(4.0, 5.0, 6.0), passage(1.0, 2.0, 6.0)}),
        splined(at(2, c), 0, {passage(5.0, 6.0, 6.0)}),
        straight(at(3, d), 1),
    };
    const auto pieces = piecesOf(build(curves, loop));
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
              (std::vector<double>{0.0, 0.0, 1.0, 2.0, 2.0}));
    EXPECT_EQ(std::get<Spline>(pieces[1].curve).knots, (std::vector<double>{5.0, 5.0, 6.0, 6.0}));
}

TEST(AnyLoopBuilder, ThreePartlySharedTraversalsChooseStretchByStretch) {
    // The spline runs BC three times: alone, then as BCD, then as ABC. The
    // chains have one, two and two stretches: BC goes to neither the first
    // passage nor the last, but to the first of the two longest, and AB is
    // left alone.
    const Point2 a{0.0, 0.0};
    const Point2 b{4.0, 0.0};
    const Point2 c{8.0, 0.0};
    const Point2 d{8.0, 4.0};
    const Point2 low{6.0, -5.0};
    const Point2 lower{10.0, -5.0};
    const Segment closing{d, a};
    const Curves tied{chain({b, c, low, b, c, d, lower, a, b, c}), closing};
    std::vector<FoundPassage> shared{passage(0.0, 1.0, 9.0), passage(3.0, 4.0, 9.0),
                                     passage(8.0, 9.0, 9.0)};
    for (int order = 0; order < 3; ++order) {
        std::rotate(shared.begin(), shared.begin() + 1, shared.end());
        const auto pieces = piecesOf(build(
            tied, {splined(at(0, a), 0, {passage(7.0, 8.0, 9.0)}), splined(at(1, b), 0, shared),
                   splined(at(2, c), 0, {passage(4.0, 5.0, 9.0)}), straight(at(3, d), 1)}));
        ASSERT_EQ(pieces.size(), 3U);
        EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
                  (std::vector<double>{7.0, 7.0, 8.0, 8.0}));
        EXPECT_EQ(std::get<Spline>(pieces[1].curve).knots,
                  (std::vector<double>{3.0, 3.0, 4.0, 5.0, 5.0}));
    }

    // The third passage is now the whole ABCD: the longest chain takes all.
    const Curves longest{chain({b, c, low, b, c, d, lower, a, b, c, d}), closing};
    const auto pieces = piecesOf(
        build(longest,
              {splined(at(0, a), 0, {passage(7.0, 8.0, 10.0)}),
               splined(at(1, b), 0,
                       {passage(0.0, 1.0, 10.0), passage(3.0, 4.0, 10.0), passage(8.0, 9.0, 10.0)}),
               splined(at(2, c), 0, {passage(4.0, 5.0, 10.0), passage(9.0, 10.0, 10.0)}),
               straight(at(3, d), 1)}));
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
              (std::vector<double>{7.0, 7.0, 8.0, 9.0, 10.0, 10.0}));
}

// --- Splines: where they rest -----------------------------------------------------------------

TEST(AnyLoopBuilder, ARestDoesNotDivideASpline) {
    // The spline stays at B along [1, 2]: AB and BC follow each other all the
    // same, and the piece is the whole spline.
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{10.0, 10.0};
    const Curves forward{chain({a, b, b, c}), Segment{c, a}};
    const Curves backward{chain({c, b, b, a}), Segment{c, a}};
    const auto expectWhole = [](const Curves& curves, const Loop& loop, bool reversed) {
        const auto pieces = piecesOf(build(curves, loop));
        ASSERT_EQ(pieces.size(), 2U);
        EXPECT_EQ(bitsOf(pieces[0].curve), bitsOf(curves[0]));
        EXPECT_EQ(pieces[0].reversed, reversed);
    };
    expectWhole(forward,
                {splined(at(0, a), 0, {passage(0.0, 1.0, 3.0)}),
                 splined(at(1, b), 0, {passage(2.0, 3.0, 3.0)}), straight(at(2, c), 1)},
                false);
    expectWhole(backward,
                {splined(at(0, a), 0, {passage(2.0, 3.0, 3.0, true)}),
                 splined(at(1, b), 0, {passage(0.0, 1.0, 3.0, true)}), straight(at(2, c), 1)},
                true);

    // The parameters of B may be any of the rest, or miss it by a rounding.
    for (const double arrival : {std::nextafter(1.0, 0.0), 1.25}) {
        for (const double departure : {1.75, std::nextafter(2.0, 3.0)}) {
            FoundPassage first = passage(0.0, 1.0, 3.0);
            FoundPassage second = passage(2.0, 3.0, 3.0);
            first.to.position.parameter = arrival;
            second.from.position.parameter = departure;
            expectWhole(forward,
                        {splined(at(0, a), 0, {first}), splined(at(1, b), 0, {second}),
                         straight(at(2, c), 1)},
                        false);
        }
    }
}

TEST(AnyLoopBuilder, TheSizeOfTheWeightsChangesNothing) {
    // Equal weights of any size, and weights with the largest ratio: the
    // products with the coordinates may leave the doubles.
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{10.0, 10.0};
    const auto weighted = [](std::vector<Point2> points, double first, double others) {
        Spline spline = chain(std::move(points));
        spline.weights.assign(spline.controlPoints.size(), others);
        spline.weights.front() = first;
        return spline;
    };
    const double smallest = std::numeric_limits<double>::denorm_min();
    const std::vector<std::pair<double, double>> scales{
        {1.0, 1.0},           {0x1p1023, 0x1p1023}, {0x1p-1020, 0x1p-1020}, {smallest, smallest},
        {0x1p1023, 0x1p1003}, {0x1p1003, 0x1p1023}, {0x1p-1022, 0x1p-1002}};
    for (const auto& [first, others] : scales) {
        SCOPED_TRACE(first);
        // The whole spline of ARestDoesNotDivideASpline, with exact parameters
        // and, for equal weights, with rounded ones: at the largest ratio the
        // next double is a point too far from B to stand for it.
        const Curves rest{weighted({a, b, b, c}, first, others), Segment{c, a}};
        const bool equal = first == others;
        for (const double arrival : {1.0, equal ? std::nextafter(1.0, 0.0) : 1.0}) {
            for (const double departure : {2.0, equal ? std::nextafter(2.0, 3.0) : 2.0}) {
                FoundPassage before = passage(0.0, 1.0, 3.0);
                FoundPassage after = passage(2.0, 3.0, 3.0);
                before.to.position.parameter = arrival;
                after.from.position.parameter = departure;
                const auto pieces =
                    piecesOf(build(rest, {splined(at(0, a), 0, {before}),
                                          splined(at(1, b), 0, {after}), straight(at(2, c), 1)}));
                ASSERT_EQ(pieces.size(), 2U);
                EXPECT_EQ(bitsOf(pieces[0].curve), bitsOf(rest[0]));
            }
        }

        // A part of the spline, up to the middle of its last span.
        const Point2 middle{10.0, 5.0};
        const Curves cut{rest[0], Segment{middle, a}};
        const auto part = piecesOf(build(
            cut, {splined(at(0, a), 0, {passage(0.0, 1.0, 3.0)}),
                  splined(at(1, b), 0, {passage(2.0, 2.5, 3.0)}), straight(at(2, middle), 1)}));
        ASSERT_EQ(part.size(), 2U);
        const auto& piece = std::get<Spline>(part[0].curve);
        EXPECT_EQ(piece.knots, (std::vector<double>{0.0, 0.0, 1.0, 2.0, 2.5, 2.5}));
        EXPECT_EQ(piece.weights, (std::vector<double>{first, others, others, others}));
        EXPECT_EQ(distance(endpoints(piece).value().end, middle), 0.0);

        // A stretch within the band, 10 * 2^-44, is still a joint.
        const Point2 above{10.0, 0x1p-46};
        const Curves shortest{Segment{a, b}, weighted({b, above}, first, others), Segment{above, c},
                              Segment{c, a}};
        const Loop triangle{straight(at(0, a), 0), splined(at(1, b), 1, {passage(0.0, 1.0, 1.0)}),
                            straight(at(2, above), 2), straight(at(3, c), 3)};
        EXPECT_EQ(piecesOf(build(shortest, triangle)).size(), 3U);
    }
}

TEST(AnyLoopBuilder, ACutKeepsTheRatiosOfTheWeights) {
    // Cut at 1/2, the weights (1, 3, 3) become (1, 2, 5/2): times the smallest
    // double, 5/2 has no double, and rounding it would move the curve.
    const auto weighted = [](double size) {
        return Spline{2,
                      {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
                      {{0.0, 0.0}, {0.0, 12.0}, {12.0, 12.0}},
                      {size, 3.0 * size, 3.0 * size}};
    };
    const Spline reference = weighted(1.0);
    const Point2 origin{0.0, 0.0};
    const Point2 corner{12.0, 12.0};
    const Point2 middle = pointAt(reference, 0.5).value();
    const double tolerance = 12.0 * kRelativeLoopError;
    const auto cutOf = [&](const Spline& spline) {
        const Curves curves{spline, Segment{origin, middle}};
        const auto pieces = piecesOf(build(
            curves, {straight(at(0, origin), 1),
                     splined(near(1, middle, tolerance), 0, {passage(0.0, 0.5, 1.0, true)})}));
        EXPECT_EQ(pieces.size(), 2U);
        return pieces.size() == 2 ? std::get<Spline>(pieces[1].curve) : Spline{};
    };
    const Spline expected = cutOf(reference);
    ASSERT_EQ(expected.weights, (std::vector<double>{1.0, 2.0, 2.5}));

    const double smallest = std::numeric_limits<double>::denorm_min();
    for (const double size : {smallest, 2.0 * smallest, 0x1p-1022, 0x1p1021}) {
        SCOPED_TRACE(size);
        const Spline spline = weighted(size);
        const Spline cut = cutOf(spline);
        ASSERT_EQ(cut.weights.size(), 3U);
        EXPECT_EQ(cut.weights[1], 2.0 * cut.weights[0]);
        EXPECT_EQ(cut.weights[2], 2.5 * cut.weights[0]);
        // The size of the data, wherever it holds the three weights.
        EXPECT_EQ(cut.weights[0] == size, size != smallest);
        for (int k = 0; k <= 64; ++k) {
            const double parameter = k / 128.0;
            const Point2 point = pointAt(cut, parameter).value();
            EXPECT_LE(distance(point, pointAt(expected, parameter).value()), tolerance);
            EXPECT_LE(distance(point, pointAt(reference, parameter).value()), tolerance);
        }

        // The whole spline keeps the doubles of the data at any size.
        const Curves curves{spline, Segment{origin, corner}};
        const auto whole =
            piecesOf(build(curves, {straight(at(0, origin), 1),
                                    splined(at(1, corner), 0, {passage(0.0, 1.0, 1.0, true)})}));
        ASSERT_EQ(whole.size(), 2U);
        EXPECT_EQ(bitsOf(whole[1].curve), bitsOf(curves[0]));
    }
}

TEST(AnyLoopBuilder, AnEyeOutsideTheLoopIsNoRest) {
    // Between AB and BC the spline runs an eye that the loop does not, with a
    // rest inside it, and comes back to B.
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{10.0, 10.0};
    const Point2 far{15.0, -5.0};
    const Curves curves{chain({a, b, far, far, {15.0, 0.0}, b, c}), Segment{c, a}};
    const auto pieces = piecesOf(
        build(curves, {splined(at(0, a), 0, {passage(0.0, 1.0, 6.0)}),
                       splined(at(1, b), 0, {passage(5.0, 6.0, 6.0)}), straight(at(2, c), 1)}));
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots, (std::vector<double>{0.0, 0.0, 1.0, 1.0}));
    EXPECT_EQ(std::get<Spline>(pieces[1].curve).knots, (std::vector<double>{5.0, 5.0, 6.0, 6.0}));
}

TEST(AnyLoopBuilder, ARestAtAnEndBelongsToThePiece) {
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{10.0, 10.0};
    const Curves curves{chain({a, a, b, c, c}), Segment{c, a}};
    const auto whole = piecesOf(
        build(curves, {splined(at(0, a), 0, {passage(1.0, 2.0, 4.0)}),
                       splined(at(1, b), 0, {passage(2.0, 3.0, 4.0)}), straight(at(2, c), 1)}));
    ASSERT_EQ(whole.size(), 2U);
    EXPECT_EQ(bitsOf(whole[0].curve), bitsOf(curves[0]));

    // Only from A to B, then back by a triangle.
    const Curves partly{curves[0], Segment{b, {0.0, 5.0}}, Segment{{0.0, 5.0}, a}};
    const auto part =
        piecesOf(build(partly, {splined(at(0, a), 0, {passage(1.0, 2.0, 4.0)}),
                                straight(at(2, b), 1), straight(at(1, {0.0, 5.0}), 2)}));
    ASSERT_EQ(part.size(), 3U);
    EXPECT_EQ(std::get<Spline>(part[0].curve).knots,
              (std::vector<double>{0.0, 0.0, 1.0, 2.0, 2.0}));
}

TEST(AnyLoopBuilder, ARestAtTheSeamKeepsTheSplit) {
    // The figure eight of #508, resting at its start along [0, 1]: the eye
    // through the seam is still two pieces, and the whole spline one.
    const Point2 seam{-2.0, -1.0};
    const Curves eye{chain({seam, seam, {2.0, 1.0}, {2.0, -1.0}, {-2.0, 1.0}, seam})};
    const auto pieces =
        piecesOf(build(eye, {splined(at(1, {0.0, 0.0}), 0, {passage(3.5, 5.0, 5.0)}),
                             splined(at(0, seam), 0, {passage(1.0, 1.5, 5.0)})}));
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
              (std::vector<double>{0.0, 0.0, 1.0, 1.5, 1.5}));
    EXPECT_EQ(std::get<Spline>(pieces[1].curve).knots,
              (std::vector<double>{3.5, 3.5, 4.0, 5.0, 5.0}));

    const Point2 corner{4.0, 4.0};
    const Curves square{chain({corner, corner, {0.0, 4.0}, {0.0, 0.0}, {4.0, 0.0}, corner})};
    const auto whole =
        piecesOf(build(square, {splined(at(1, corner), 0, {passage(1.0, 2.5, 5.0)}),
                                splined(at(0, {0.0, 2.0}), 0, {passage(2.5, 5.0, 5.0)})}));
    ASSERT_EQ(whole.size(), 1U);
    EXPECT_EQ(bitsOf(whole[0].curve), bitsOf(square[0]));
}

TEST(AnyLoopBuilder, ATraversalGoesOnThroughARest) {
    // The triangle of #509 with a rest at B before BC.
    const Point2 a{0.0, 0.0};
    const Point2 b{10.0, 0.0};
    const Point2 c{10.0, 10.0};
    const Curves curves{chain({a, b, a, b, b, c}), Segment{c, a}};
    const auto pieces = piecesOf(build(
        curves,
        {splined(at(0, a), 0,
                 {passage(0.0, 1.0, 5.0), passage(1.0, 2.0, 5.0, true), passage(2.0, 3.0, 5.0)}),
         splined(at(1, b), 0, {passage(4.0, 5.0, 5.0)}), straight(at(2, c), 1)}));
    ASSERT_EQ(pieces.size(), 2U);
    EXPECT_FALSE(pieces[0].reversed);
    EXPECT_EQ(std::get<Spline>(pieces[0].curve).knots,
              (std::vector<double>{2.0, 2.0, 3.0, 4.0, 5.0, 5.0}));
}

// --- Chains of links and extensions (#510) ---------------------------------------------------

TEST(AnyLoopBuilder, AChainOfTwoLinksIsKept) {
    const Point2 p{-0.75e-6, 0.0};
    const Point2 q{0.75e-6, 0.0};
    const Point2 r{0.0, 0.5e-6};
    const Curves curves{chain({{-10.0, -10.0}, {10.0, -10.0}}),
                        Segment{{10.0, -10.0}, {10.0, 0.0}},
                        Segment{{10.0, 0.0}, q},
                        Segment{p, {-10.0, 0.0}},
                        Segment{{-10.0, 0.0}, {-10.0, -10.0}},
                        Segment{r, {0.0, 10.0}}};
    const auto base = splined(at(0, {-10.0, -10.0}), 0, {passage(0.0, 1.0, 1.0)});
    const auto right = straight(at(5, {10.0, -10.0}), 1);
    const auto top = straight(at(6, {10.0, 0.0}), 2);
    const auto rest = straight(at(2, p), 3);
    const auto left = straight(at(1, {-10.0, 0.0}), 4);
    const BuiltAnyLoop built =
        build(curves, {base, right, top, link(at(4, q), 2, 5), link(at(3, r), 3, 5), rest, left});
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 7U);
    expectSegment(pieces[3], q, r);
    expectSegment(pieces[4], r, p);
    expectOrigin(built.region.origins[3], LoopPieceSource::link, 2, 5, false);
    expectOrigin(built.region.origins[4], LoopPieceSource::link, 3, 5, false);

    // A single link of the same gap is a joint.
    const BuiltAnyLoop single =
        build(curves, {base, right, top, link(at(4, q), 2, 3), rest, left}, 1.5e-6);
    EXPECT_EQ(piecesOf(single).size(), 5U);

    // The same chain in one straight line, split by a crossing: a joint.
    const BuiltAnyLoop straightChain = build(
        curves, {base, right, top, link(at(4, q), 2, 3), link(at(3, {0.0, 0.0}), 2, 3), rest, left},
        1.5e-6);
    EXPECT_EQ(piecesOf(straightChain).size(), 5U);
}

TEST(AnyLoopBuilder, ConsecutiveExtensionsAreKept) {
    // Minutes of PR #511: two mirrored splines extended to one point.
    const Point2 e1{-7e-7, -7e-7};
    const Point2 e2{7e-7, -7e-7};
    const Point2 p{0.0, 0.0};
    const Spline first = chain({{-10.0, 0.0}, {-1.0, -1.0}, e1});
    const Spline second = chain({{10.0, 0.0}, {1.0, -1.0}, e2});
    const Curves curves{first,
                        second,
                        Segment{{0.0, -2.0}, {0.0, 2.0}},
                        Segment{{-10.0, 0.0}, {-10.0, -10.0}},
                        Segment{{-10.0, -10.0}, {10.0, -10.0}},
                        Segment{{10.0, -10.0}, {10.0, 0.0}}};
    const Loop loop{straight(at(0, {-10.0, -10.0}), 4),
                    straight(at(5, {10.0, -10.0}), 5),
                    splined(at(6, {10.0, 0.0}), 1, {passage(0.0, 2.0, 2.0)}),
                    extension(at(4, e2), 1, false),
                    extension(at(3, p), 0, true),
                    splined(at(2, e1), 0, {passage(0.0, 2.0, 2.0, true)}),
                    straight(at(1, {-10.0, 0.0}), 3)};
    const BuiltAnyLoop built = build(curves, loop);
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 7U);
    EXPECT_EQ(bitsOf(pieces[2].curve), bitsOf(AnyCurve{second}));
    expectSegment(pieces[3], e2, p);
    expectSegment(pieces[4], p, e1);
    EXPECT_EQ(bitsOf(pieces[5].curve), bitsOf(AnyCurve{first}));
    EXPECT_TRUE(pieces[5].reversed);
    expectOrigin(built.region.origins[3], LoopPieceSource::curve, 1, 1, false);
    expectOrigin(built.region.origins[4], LoopPieceSource::curve, 0, 0, true);
}

TEST(AnyLoopBuilder, ThreeEndsWithinTheBandAreOneJoint) {
    // The corner of the minutes of PR #511, delta about 1e-11.
    const Point2 p{175.0, 15.0};
    const Point2 q{175.0, 15.0 + 2.1e-14};
    const Point2 r{175.0 - 0x1p-45, 15.0 + 1.06e-14};
    const Curves curves{chain({{175.0, 30.0}, {110.0, 30.0}}),
                        Segment{{110.0, 30.0}, {110.0, 15.0}}, Segment{{110.0, 15.0}, p},
                        Segment{q, {175.0, 30.0}}, Segment{r, {150.0, 20.0}}};
    const Loop loop{straight(at(0, {110.0, 15.0}), 2),
                    link(at(3, p), 2, 4),
                    link(at(2, r), 3, 4),
                    straight(at(4, q), 3),
                    splined(at(5, {175.0, 30.0}), 0, {passage(0.0, 1.0, 1.0)}),
                    straight(at(1, {110.0, 30.0}), 1)};
    EXPECT_EQ(piecesOf(build(curves, loop)).size(), 4U);
}

TEST(AnyLoopBuilder, AShortStretchBetweenTwoLinksIsNotListed) {
    // Second minutes of PR #511: the chain is read between the two listed
    // pieces, the short stretch included; the links are kept, not the stretch.
    // The stretch is 2^-46 long and delta at x = 16 is 2^-40.
    const Point2 q{16.0 + 0x1p-20, 0.0};
    const Point2 s{16.0 + 0x1p-46, 0x1p-21};
    const Point2 r{16.0, 0x1p-21};
    const Point2 p{16.0 - 0x1p-20, 0.0};
    const Curves curves{chain({{0.0, -10.0}, {32.0, -10.0}, {32.0, 0.0}, q}), Segment{r, s},
                        Segment{p, {0.0, -10.0}}};
    const Loop loop{splined(at(0, {0.0, -10.0}), 0, {passage(0.0, 3.0, 3.0)}), link(at(4, q), 0, 1),
                    straight(at(3, s), 1, true), link(at(2, r), 1, 2), straight(at(1, p), 2)};
    const auto pieces = piecesOf(build(curves, loop));
    ASSERT_EQ(pieces.size(), 4U);
    expectSegment(pieces[1], q, s);
    expectSegment(pieces[2], r, p);
}

// --- Short pieces ------------------------------------------------------------------------------

TEST(AnyLoopBuilder, AStretchWithinTheBandIsAJoint) {
    // delta = 2^-44 * 1024 = 2^-34: a last span of 2^-35 is a joint, one of
    // 2^-32 is a piece.
    const double corner = 1024.0;
    for (const bool listed : {false, true}) {
        const Point2 end{corner, listed ? 0x1p-32 : 0x1p-35};
        const Curves curves{Segment{{0.0, 0.0}, {corner, 0.0}}, chain({{corner, 0.0}, end}),
                            chain({end, {0.0, 512.0}}), Segment{{0.0, 512.0}, {0.0, 0.0}}};
        const Loop loop{straight(at(0, {0.0, 0.0}), 0),
                        splined(at(2, {corner, 0.0}), 1, {passage(0.0, 1.0, 1.0)}),
                        splined(at(3, end), 2, {passage(0.0, 1.0, 1.0)}),
                        straight(at(1, {0.0, 512.0}), 3)};
        EXPECT_EQ(piecesOf(build(curves, loop)).size(), listed ? 4U : 3U);
    }
}

TEST(AnyLoopBuilder, AClosedPieceIsMeasuredByItsFarthestPoint) {
    // An eye has both ends at one vertex, and is no joint for that.
    const Curves curves{chain({{1024.0, 0.0}, {1025.0, 0.0}, {1024.0, 1.0}, {1024.0, 0.0}})};
    const Loop loop{splined(at(0, {1024.0, 0.0}), 0, {passage(0.0, 3.0, 3.0)})};
    EXPECT_EQ(piecesOf(build(curves, loop)).size(), 1U);
}

TEST(AnyLoopBuilder, ALoopWithinTheBandIsNotReturned) {
    const double x = 1024.0;
    const Point2 b{x + 0x1p-40, 0.0};
    const Point2 c{x, 0x1p-40};
    const Curves curves{chain({{x, 0.0}, b}), Segment{b, c}, Segment{c, {x, 0.0}},
                        Ellipse{{x, 0.0}, {0x1p-40, 0.0}, 0.5, 0.0, kFullTurn}};
    const Loop triangle{splined(at(0, {x, 0.0}), 0, {passage(0.0, 1.0, 1.0)}),
                        straight(at(2, b), 1), straight(at(1, c), 2)};
    EXPECT_FALSE(tryBuild(curves, triangle, 0.0).has_value());
    const Loop ellipse{elliptical(at(0, {x - 0x1p-40, 0.0}), 3, inside(2.0 * kQuarterTurn),
                                  inside(2.0 * kQuarterTurn), true)};
    EXPECT_FALSE(tryBuild(curves, ellipse, 0.0).has_value());
}

// --- Ellipses ---------------------------------------------------------------------------------

FoundVertex onEllipse(std::size_t place, const Ellipse& ellipse, double parameter) {
    const robust::SinCos turn = robust::sinCos(parameter);
    const Point2 a = ellipse.majorAxis;
    return near(place,
                {ellipse.center.x + turn.cosine * a.x - ellipse.ratio * turn.sine * a.y,
                 ellipse.center.y + turn.cosine * a.y + ellipse.ratio * turn.sine * a.x},
                1e-13);
}

TEST(AnyLoopBuilder, AWholeEllipseKeepsItsDoubles) {
    const Ellipse ellipse{{1.0, 2.0}, {5.0, 1.0}, 0.5, 1.0, 1.0 + kFullTurn};
    const Curves curves{ellipse};
    const FoundVertex first = onEllipse(0, ellipse, 3.0);
    const FoundVertex second = onEllipse(1, ellipse, 0.5);
    const BuiltAnyLoop built =
        build(curves, {elliptical(first, 0, inside(3.0), inside(0.5), true),
                       elliptical(second, 0, inside(0.5), inside(3.0), false)});
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_EQ(bitsOf(pieces[0].curve), bitsOf(AnyCurve{ellipse}));
    // One vertex only, or its start alone.
    EXPECT_EQ(bitsOf(build(curves, {elliptical(first, 0, inside(3.0), inside(3.0), true)})),
              bitsOf(built));
    EXPECT_EQ(
        bitsOf(build(curves, {elliptical(onEllipse(0, ellipse, 1.0), 0, kStart, kStart, true)})),
        bitsOf(built));
}

TEST(AnyLoopBuilder, ATouchedEllipseIsNotDivided) {
    // The upper part of an ellipse above a chord, touched at parameter 2.
    const Ellipse ellipse{{0.0, 0.0}, {5.0, 0.0}, 0.5, 0.0, kFullTurn};
    const FoundVertex right = onEllipse(2, ellipse, 0.5);
    const FoundVertex top = onEllipse(1, ellipse, 2.0);
    const FoundVertex left = onEllipse(0, ellipse, 2.5);
    const Curves curves{ellipse, Segment{left.point, right.point}};
    const auto pieces = piecesOf(
        build(curves, {elliptical(right, 0, inside(0.5), inside(2.0), false),
                       elliptical(top, 0, inside(2.0), inside(2.5), false), straight(left, 1)}));
    ASSERT_EQ(pieces.size(), 2U);
    Ellipse expected = ellipse;
    expected.startParameter = 0.5;
    expected.endParameter = 2.5;
    EXPECT_EQ(bitsOf(pieces[1].curve), bitsOf(AnyCurve{expected}));
}

TEST(AnyLoopBuilder, AnEllipseRunClockwiseIsReversed) {
    // A bite: the loop runs the ellipse against its direction. An end of the
    // data keeps its parameter, beyond a turn as given.
    const Ellipse arc{{0.0, 0.0}, {5.0, 0.0}, 0.5, 7.0, 9.0};
    const Endpoints ends = endpoints(arc).value();
    const FoundVertex left = onEllipse(1, arc, 8.5 - kFullTurn);
    const Point2 far{-20.0, 40.0};
    const Curves curves{arc, Segment{ends.start, far}, Segment{far, left.point}};
    const BuiltAnyLoop built =
        build(curves, {straight(at(2, ends.start), 1), straight(at(0, far), 2),
                       elliptical(left, 0, kStart, inside(8.5 - kFullTurn), false, true)});
    const auto pieces = piecesOf(built);
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_TRUE(pieces[1].reversed);
    const auto& piece = std::get<Ellipse>(pieces[1].curve);
    EXPECT_EQ(piece.startParameter, 7.0);
    EXPECT_EQ(piece.endParameter, 8.5 - kFullTurn);
    expectOrigin(built.region.origins[1], LoopPieceSource::curve, 0, 0, true);
}

TEST(AnyLoopBuilder, AnArcClosedByItsLinkIsItself) {
    // H3 of the drawing: the whole turn misses by one double.
    const Ellipse arc{{40.0, 30.0}, {25.0, 0.0}, 0.48, 0.0, 6.283185307179585};
    const Endpoints ends = endpoints(arc).value();
    const auto pieces = piecesOf(build(
        {arc}, {elliptical(at(1, ends.start), 0, kStart, kEnd, true), link(at(0, ends.end), 0, 0)},
        1e-13));
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_EQ(bitsOf(pieces[0].curve), bitsOf(AnyCurve{arc}));

    // The same with its two ends in one vertex, and touched at parameter 3.
    const auto closed =
        build({arc}, {elliptical(near(1, ends.start, 1e-13), 0, kStart, inside(3.0), false),
                      elliptical(onEllipse(0, arc, 3.0), 0, inside(3.0), kEnd, true)});
    ASSERT_EQ(piecesOf(closed).size(), 1U);
    EXPECT_EQ(bitsOf(piecesOf(closed)[0].curve), bitsOf(AnyCurve{arc}));
    EXPECT_EQ(distance(closed.sequence[0].point, ends.start), 0.0);
}

TEST(AnyLoopBuilder, AnArcExtendedToAWholeTurnIsTheWholeEllipse) {
    const Ellipse arc{{0.0, 0.0}, {5.0, 0.0}, 0.5, 0.1, 6.1};
    const AnyPosition met{Location::afterEnd, 6.2};
    const auto pieces =
        piecesOf(build({arc}, {elliptical(onEllipse(0, arc, 6.2), 0, met, met, true)}));
    ASSERT_EQ(pieces.size(), 1U);
    const auto& piece = std::get<Ellipse>(pieces[0].curve);
    EXPECT_EQ(piece.startParameter, 6.2);
    EXPECT_EQ(piece.endParameter, 6.2);

    // Two vertices whose parameters come out of order by their rounding.
    const double after = std::nextafter(6.2, 7.0);
    const FoundVertex first = onEllipse(0, arc, 6.2);
    const Curves curves{arc, Segment{first.point, first.point}};
    const auto almost =
        piecesOf(build(curves, {elliptical(first, 0, met, {Location::afterEnd, after}, true),
                                straight(near(1, first.point, 1e-13), 1)}));
    ASSERT_EQ(almost.size(), 1U);
    const auto& whole = std::get<Ellipse>(almost[0].curve);
    EXPECT_EQ(whole.startParameter, whole.endParameter);
}

TEST(AnyLoopBuilder, AThinArcIsMeasuredByItsFarthestPoint) {
    // The ends of the arc are 2^-37 apart (less than delta, 2^-34), its
    // vertex one half away from them.
    const Ellipse thin{{0.0, 0.0}, {1024.0, 0.0}, 0x1p-43, 0.0, kFullTurn};
    const double turn = 0x1p-5;
    const FoundVertex low = onEllipse(0, thin, kFullTurn - turn);
    const FoundVertex high = onEllipse(1, thin, turn);
    const Curves curves{thin, Segment{high.point, low.point}};
    const auto pieces =
        piecesOf(build(curves, {elliptical(low, 0, inside(kFullTurn - turn), inside(turn), false),
                                straight(high, 1)}));
    ASSERT_EQ(pieces.size(), 1U);
    EXPECT_TRUE(std::holds_alternative<Ellipse>(pieces[0].curve));
}

// --- The first vertex ---------------------------------------------------------------------------

TEST(AnyLoopBuilder, EqualDoublesFollowTheirPlaces) {
    // Two vertices of a loop that touches itself but for their last bits.
    const Point2 pinch{0.0, 0.0};
    const std::vector<Point2> corners{pinch, {4.0, -4.0}, {4.0, -1.0},
                                      pinch, {4.0, 1.0},  {4.0, 4.0}};
    for (const bool mixed : {false, true}) {
        for (const std::size_t smaller : {std::size_t{0}, std::size_t{3}}) {
            Curves curves;
            Loop loop;
            for (std::size_t k = 0; k < corners.size(); ++k) {
                const Point2 next = corners[(k + 1) % corners.size()];
                std::size_t place = k + 2;
                if (corners[k].x == 0.0) {
                    place = k == smaller ? 0 : 1;
                }
                const FoundVertex vertex = near(place, corners[k], 1e-15);
                if (mixed && k == 1) {
                    curves.emplace_back(chain({corners[k], next}));
                    loop.push_back(splined(vertex, k, {passage(0.0, 1.0, 1.0)}));
                } else {
                    curves.emplace_back(Segment{corners[k], next});
                    loop.push_back(straight(vertex, k));
                }
            }
            const BuiltAnyLoop built = build(curves, loop);
            ASSERT_EQ(std::holds_alternative<CurveLoop>(built.region.loop), mixed);
            ASSERT_EQ(built.region.origins.size(), corners.size());
            EXPECT_EQ(built.region.origins[0].curve, smaller);
        }
    }
}

TEST(AnyLoopBuilder, TheMiddleOfAnArcMayComeFirst) {
    // Three quarters of a circle and more, opening to the right: its middle
    // (-5, 0) comes before every vertex.
    const Circle circle{{0.0, 0.0}, 5.0};
    const Point2 up{3.0, 4.0};
    const Point2 down{3.0, -4.0};
    const Curves curves{circle, chain({down, {9.0, 0.0}, up})};
    for (const bool exact : {true, false}) {
        const auto vertex = [&](std::size_t place, Point2 point) {
            return exact ? at(place, point) : near(place, point, 1e-13);
        };
        const BuiltAnyLoop built =
            build(curves, {circular(vertex(1, up), 0, circle, true, true),
                           splined(vertex(0, down), 1, {passage(0.0, 2.0, 2.0)})});
        const auto pieces = piecesOf(built);
        ASSERT_EQ(pieces.size(), 3U);
        const auto& lower = std::get<PolylineSegment>(pieces[0].curve);
        const auto& upper = std::get<PolylineSegment>(pieces[2].curve);
        EXPECT_EQ(distance(lower.start, {-5.0, 0.0}), 0.0);
        EXPECT_EQ(distance(upper.end, {-5.0, 0.0}), 0.0);
        EXPECT_EQ(distance(lower.end, down), 0.0);
        // Each half turns by theta = pi - atan(4/3), with tan(theta / 2) = 2:
        // tan(theta / 4) is the positive root of t^2 + t - 1.
        const double bulge = (std::sqrt(5.0) - 1.0) / 2.0;
        EXPECT_NEAR(lower.bulge, bulge, 1e-15);
        EXPECT_NEAR(upper.bulge, bulge, 1e-15);
        EXPECT_EQ(built.sequence[0].middle.has_value(), exact);
    }
    // Opening to the left the middle is the last point.
    const Curves mirrored{circle, chain({{-3.0, 4.0}, {-9.0, 0.0}, {-3.0, -4.0}})};
    const auto pieces =
        piecesOf(build(mirrored, {circular(at(0, {-3.0, -4.0}), 0, circle, true, true),
                                  splined(at(1, {-3.0, 4.0}), 1, {passage(0.0, 2.0, 2.0)})}));
    ASSERT_EQ(pieces.size(), 3U);
    EXPECT_EQ(distance(std::get<PolylineSegment>(pieces[0].curve).start, {-3.0, -4.0}), 0.0);
}

TEST(AnyLoopBuilder, SequencesOrderTheLoops) {
    const Curves curves{
        Circle{{5.0, 0.0}, 5.0}, chain({{0.0, 0.0}, {1.0, 0.0}, {0.0, 1.0}, {0.0, 0.0}}),
        Ellipse{{5.0, 1.0}, {5.0, 0.0}, 0.5, 2.0 * kQuarterTurn, 2.0 * kQuarterTurn}};
    const auto& circle = std::get<Circle>(curves[0]);
    // Both start at the point (0, 0): the Circle has no vertex there.
    const BuiltAnyLoop round = build(curves, {circular(at(7, {10.0, 0.0}), 0, circle, true, true)});
    const BuiltAnyLoop triangle =
        build(curves, {splined(at(3, {0.0, 0.0}), 1, {passage(0.0, 3.0, 3.0)})});
    ASSERT_TRUE(std::holds_alternative<Circle>(round.region.loop));
    EXPECT_EQ(compareSequences(round, triangle), Sign::zero);
    // Exactly the same abscissa but for the rounding of pi, then a larger
    // ordinate; without exact forms the band treats the abscissas as equal.
    BuiltAnyLoop ellipse =
        build(curves, {elliptical(near(4, {0.0, 1.0}, 1e-13), 2, kStart, kStart, true)});
    ASSERT_EQ(ellipse.sequence.size(), 1U);
    ellipse.sequence[0].exact.reset();
    EXPECT_EQ(compareSequences(round, ellipse), Sign::negative);
    EXPECT_EQ(compareSequences(ellipse, triangle), Sign::positive);
    // A shorter sequence first.
    BuiltAnyLoop longer = triangle;
    longer.sequence.push_back(ellipse.sequence[0]);
    EXPECT_EQ(compareSequences(triangle, longer), Sign::negative);
    EXPECT_EQ(compareSequences(longer, triangle), Sign::positive);
    // Places first: they say what equal doubles do not.
    BuiltAnyLoop later = triangle;
    later.sequence[0].place = 9;
    EXPECT_EQ(compareSequences(triangle, later), Sign::negative);
}

// --- Loops without new curves: those of boundary.hpp ---------------------------

// A small deterministic generator (a linear congruential one).
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    // A double in [low, high) with 30 random bits.
    double uniform(double low, double high) {
        m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
        return low + (high - low) * (static_cast<double>(m_state >> 34U) * 0x1p-30);
    }

private:
    std::uint64_t m_state;
};

// The contour of the face of a point, as detectBoundary of boundary.hpp finds
// it, given to the builder as the arrangement of PS7 will.
std::optional<Loop> contourOf(const BoundaryRule& rule, std::span<const ArrangementCurve> given,
                              const Arrangement& arrangement, Point2 picked) {
    const auto face = arrangement.faceOf(exactPoint(picked));
    if (!face) {
        return std::nullopt;
    }
    for (const auto& darts : arrangement.simpleLoops(*face)) {
        if (!arrangement.counterclockwise(darts)) {
            continue;
        }
        Loop loop;
        for (const std::size_t dart : darts) {
            const std::size_t tail = arrangement.tail(dart);
            const std::size_t head = arrangement.head(dart);
            const std::size_t curve = arrangement.pieces()[Arrangement::pieceOf(dart)].curve;
            const FoundVertex start{tail, arrangement.roundedVertex(tail), 0.0,
                                    arrangement.vertex(tail)};
            if (curve >= rule.curves.size()) {
                const RuleLink& joined = rule.links[curve - rule.curves.size()];
                loop.push_back(link(start, joined.lowCurve, joined.highCurve));
                continue;
            }
            const RuleCurve& source = rule.curves[curve];
            FoundStretch stretch =
                straight(start, source.input, Arrangement::reversed(dart) != source.againstInput);
            if (const auto* arc = std::get_if<ArcMeaning>(&given[curve].meaning.support)) {
                const bool turn =
                    (arc->turn == Turn::counterclockwise) != Arrangement::reversed(dart);
                stretch.circle = FoundCircle{arc->circle, turn};
                const Point2 centre{quotientToDouble(arc->circle.centerX, arc->circle.weight),
                                    quotientToDouble(arc->circle.centerY, arc->circle.weight)};
                const Point2 a = arrangement.roundedVertex(tail);
                const Point2 b = arrangement.roundedVertex(head);
                const double cross =
                    (a.x - centre.x) * (b.y - centre.y) - (a.y - centre.y) * (b.x - centre.x);
                stretch.aboveHalfTurn = tail == head || (turn ? cross < 0.0 : cross > 0.0);
            }
            loop.push_back(std::move(stretch));
        }
        return loop;
    }
    return std::nullopt;
}

// Compares the contours of some points with those of boundary.hpp, bit for bit,
// and returns those there are.
std::vector<BuiltAnyLoop> sameAsToday(const std::vector<Curve>& curves,
                                      const std::vector<Point2>& points) {
    const robust::TolerancePolicy policy = robust::TolerancePolicy::forUnit(1e-3).value();
    const BoundaryRule rule = applyRule(curves, policy);
    const auto given = arrangementCurves(rule, curves.size());
    const Arrangement arrangement(given);
    Curves any;
    for (const Curve& curve : curves) {
        any.push_back(toAnyCurve(curve));
    }
    std::vector<BuiltAnyLoop> result;
    for (const Point2 picked : points) {
        const auto today = detectBoundary(picked, curves, policy);
        if (!today.hasValue() || today.value().outcome != BoundaryOutcome::enclosed) {
            continue;
        }
        const auto loop = contourOf(rule, given, arrangement, picked);
        if (!loop) {
            ADD_FAILURE() << "no contour";
            continue;
        }
        result.push_back(build(any, *loop));
        const RegionLoop& expected = today.value().loops.front();
        AnyLoop expectedLoop;
        std::visit([&](const auto& data) { expectedLoop = data; }, expected.loop);
        EXPECT_EQ(bitsOf(result.back().region.loop, result.back().region.origins),
                  bitsOf(expectedLoop, expected.origins));
    }
    return result;
}

// --- Circular pieces at the border of the domain ---------------------------------

TEST(AnyLoopBuilder, ACircularPieceStaysWithinTheDomain) {
    // The circle touches x = K: the bulge 1/5 is no double, and the nearest one
    // would take the middle of the arc beyond K.
    const double k = robust::kMaxCoordinate;
    const Circle circle{{k - 1664.0, 0.0}, 1664.0};
    const Point2 low{k - 128.0, -640.0};
    const Point2 high{k - 128.0, 640.0};
    const Curves curves{circle, chain({high, {k - 2000.0, 0.0}, low})};
    ASSERT_FALSE(passesTheChecks(PolylineSegment{low, high, 0.2}));
    const auto pieces =
        piecesOf(build(curves, {circular(at(0, low), 0, circle, true, false),
                                splined(at(1, high), 1, {passage(0.0, 2.0, 2.0)})}));
    ASSERT_EQ(pieces.size(), 2U);
    const auto& arc = std::get<PolylineSegment>(pieces[0].curve);
    EXPECT_EQ(distance(arc.start, low), 0.0);
    EXPECT_EQ(distance(arc.end, high), 0.0);
    EXPECT_NEAR(arc.bulge, 0.2, 1e-14);
}

TEST(AnyLoopBuilder, CirclesThatTouchTheBorderStayWithinTheDomain) {
    // Circles that touch one, two or four sides of the domain, with arcs of
    // any place and length down to the band, run both ways. tryBuild() checks
    // the pieces; here, the distance of an undivided one from the exact arc.
    const double k = robust::kMaxCoordinate;
    const double bound = kRelativeLoopError * k;
    Generator random(545);
    std::size_t otherBulge = 0;
    std::size_t movedEnds = 0;
    for (int n = 0; n < 400; ++n) {
        const double radius = n % 4 == 0 ? k : std::floor(std::ldexp(1.0, 12 + n % 37) * 1.375);
        const double free = std::floor(random.uniform(-0.5, 0.5) * (k - radius));
        const Circle circle{{k - radius, n % 4 == 1 ? radius - k : free}, radius};
        const double from = random.uniform(-kFullTurn, kFullTurn);
        const double shortest = std::min(1.0, 4.0 * bound / radius);
        const double turn = n % 3 == 0 ? shortest : random.uniform(shortest, 6.0);
        const bool aboveHalfTurn = turn > 2.0 * kQuarterTurn;
        // Every fifth time the ends miss the circle, as a vertex on a spline may.
        const double error = n % 5 == 0 ? 4.0 : 0.0;
        const auto pointAt = [&](double angle) {
            const robust::SinCos direction = robust::sinCos(angle);
            const double x = circle.center.x + radius * direction.cosine;
            const double y = circle.center.y + radius * direction.sine;
            return Point2{std::clamp(x + random.uniform(-error, error), -k, k),
                          std::clamp(y + random.uniform(-error, error), -k, k)};
        };
        const bool counterclockwise = n / 4 % 2 == 0;
        const Point2 start = pointAt(counterclockwise ? from : from + turn);
        const Point2 end = pointAt(counterclockwise ? from + turn : from);
        const Curves curves{circle, chain({end, start})};
        const auto pieces = piecesOf(build(
            curves, {circular(near(0, start, 8.0), 0, circle, counterclockwise, aboveHalfTurn),
                     splined(near(1, end, 8.0), 1, {passage(0.0, 1.0, 1.0)})}));
        ASSERT_FALSE(pieces.empty());
        if (aboveHalfTurn) {
            continue;
        }
        const auto* arc = std::get_if<PolylineSegment>(&pieces[0].curve);
        ASSERT_NE(arc, nullptr) << n;
        EXPECT_LE(distance(arc->start, start), bound) << n;
        EXPECT_LE(distance(arc->end, end), bound) << n;
        const ExactVector middle = arcMidpoint(*arc);
        EXPECT_LE(distance({middle.x.toDouble(), middle.y.toDouble()}, pointAt(from + turn / 2.0)),
                  bound)
            << n;
        const double bulge = arcBulge(start, end, circle.center, circle.radius, counterclockwise);
        const bool moved = distance(arc->start, start) + distance(arc->end, end) > 0.0;
        movedEnds += moved ? 1 : 0;
        otherBulge += !moved && arc->bulge != bulge ? 1 : 0;
    }
    // Both corrections are reached.
    EXPECT_GT(otherBulge, 20U);
    EXPECT_GT(movedEnds, 20U);
}

TEST(AnyLoopBuilder, AHalfTurnStaysWithinTheDomain) {
    // Half of the circle that touches the four sides: the rounded ends turn by
    // more than half a turn, and no circle through both fits.
    const double k = robust::kMaxCoordinate;
    const Circle circle{{0.0, 0.0}, k};
    const Spline spline =
        chain({{k / 2.0, -k / 2.0}, {0.0, -k}, {k / 4.0, 0.0}, {0.0, k}, {k / 2.0, k / 2.0}});
    const Point2 up{8.0, k};
    const Point2 down{8.0, -k};
    // The end with the larger error moves, the end of the stretch at a tie.
    for (const double error : {8.0, 16.0}) {
        const Loop loop{circular(near(1, up, error), 0, circle, true, false),
                        splined(near(0, down, 8.0), 1, {passage(1.0, 3.0, 4.0)})};
        const auto pieces = piecesOf(build({circle, spline}, loop));
        ASSERT_EQ(pieces.size(), 2U);
        const auto& arc = std::get<PolylineSegment>(pieces[1].curve);
        EXPECT_EQ(arc.bulge, 1.0);
        EXPECT_LE(distance(arc.start, {0.0, k}), 8.5);
        EXPECT_LE(distance(arc.end, {0.0, -k}), 8.5);
        EXPECT_LE(distance(error > 8.0 ? arc.end : arc.start, error > 8.0 ? down : up), 0.5);
    }
}

TEST(AnyLoopBuilder, StretchesOfAboutHalfATurnStayWithinTheDomain) {
    // Circles as in CirclesThatTouchTheBorderStayWithinTheDomain, with the
    // errors of the ends up to the largest that any_region.hpp allows.
    const double k = robust::kMaxCoordinate;
    const double largest = kRelativeNearestError * k;
    // What a circle moved inside adds to the error of an end.
    const double inside = kRelativePointError * k;
    Generator random(522);
    std::size_t halves = 0;
    for (int n = 0; n < 400; ++n) {
        const double radius = n % 3 == 0 ? k : std::floor(std::ldexp(1.0, 14 + n % 35) * 1.375);
        const double free = std::floor(random.uniform(-0.5, 0.5) * (k - radius));
        const Circle circle{{k - radius, n % 3 == 1 ? radius - k : free}, radius};
        // Towards a side that the circle touches, or anywhere.
        const double from = n % 2 == 0 ? kQuarterTurn * std::floor(random.uniform(0.0, 4.0))
                                       : random.uniform(0.0, kFullTurn);
        const double turn =
            2.0 * kQuarterTurn - (n % 5 == 0 ? 0.0 : random.uniform(0.0, 2.0 * largest / radius));
        const bool counterclockwise = n / 2 % 2 == 0;
        const auto exactAt = [&](double angle) {
            const robust::SinCos direction = robust::sinCos(angle);
            return Point2{circle.center.x + radius * direction.cosine,
                          circle.center.y + radius * direction.sine};
        };
        const auto roundedAt = [&](Point2 exact, double error) {
            const robust::SinCos direction = robust::sinCos(random.uniform(0.0, kFullTurn));
            const double length = random.uniform(0.0, error);
            return Point2{std::clamp(exact.x + length * direction.cosine, -k, k),
                          std::clamp(exact.y + length * direction.sine, -k, k)};
        };
        const Point2 exactStart = exactAt(counterclockwise ? from : from + turn);
        const Point2 exactEnd = exactAt(counterclockwise ? from + turn : from);
        const double startError = random.uniform(1.0, largest);
        const double endError = random.uniform(1.0, largest);
        const Point2 start = roundedAt(exactStart, startError);
        const Point2 end = roundedAt(exactEnd, endError);
        const Curves curves{circle, chain({end, start})};
        const auto pieces = piecesOf(
            build(curves, {circular(near(0, start, startError), 0, circle, counterclockwise, false),
                           splined(near(1, end, endError), 1, {passage(0.0, 1.0, 1.0)})}));
        ASSERT_EQ(pieces.size(), 2U);
        const auto& arc = std::get<PolylineSegment>(pieces[0].curve);
        EXPECT_LE(distance(arc.start, exactStart), startError + inside) << n;
        EXPECT_LE(distance(arc.end, exactEnd), endError + inside) << n;
        const ExactVector middle = arcMidpoint(arc);
        EXPECT_LE(distance({middle.x.toDouble(), middle.y.toDouble()}, exactAt(from + turn / 2.0)),
                  2.0 * largest + inside)
            << n;
        halves += std::fabs(arc.bulge) == 1.0 ? 1 : 0;
    }
    EXPECT_GT(halves, 40U);
}

TEST(AnyLoopBuilder, WithoutNewCurvesTheLoopsAreThoseOfToday) {
    // Whole circles, given as a Circle and as an Arc run clockwise; a circle
    // cut by a line; a gap closed by a link.
    const std::vector<Point2> picked{{1.0, 2.0}};
    EXPECT_EQ(sameAsToday({Circle{{1.0, 2.0}, 3.0}}, picked).size(), 1U);
    EXPECT_EQ(sameAsToday({Arc{{1.0, 2.0}, 3.0, 0.5, -kFullTurn}}, picked).size(), 1U);
    EXPECT_EQ(
        sameAsToday({Circle{{0.0, 0.0}, 5.0}, Segment{{3.0, -9.0}, {3.0, 9.0}}}, picked).size(),
        1U);
    EXPECT_EQ(sameAsToday({Segment{{0.0, 0.0}, {5.0, 0.0}}, Segment{{5.0, 1e-7}, {1.0, 4.0}},
                           Segment{{1.0, 4.0}, {0.0, 0.0}}},
                          picked)
                  .size(),
              1U);
    // Three quarters of a circle open to the right, as in the mixed loop above:
    // the polyline starts at the middle of the arc.
    const auto middle =
        sameAsToday({Circle{{0.0, 0.0}, 5.0}, Segment{{3.0, -9.0}, {3.0, 9.0}}}, {{0.0, 0.0}});
    ASSERT_EQ(middle.size(), 1U);
    EXPECT_FALSE(middle[0].sequence[0].place.has_value());
}

// Ten drawings, a deterministic mix of lines, circles, arcs and pieces of
// polyline, with two points each. In four tests, which run at the same time:
// with the sanitizers a drawing takes more than a second.
void compareMixedDrawings(std::uint64_t seed) {
    Generator random(seed);
    std::size_t compared = 0;
    for (int drawing = 0; drawing < 10; ++drawing) {
        std::vector<Curve> curves;
        const auto point = [&] {
            const double x = random.uniform(-10.0, 10.0);
            const double y = random.uniform(-10.0, 10.0);
            return Point2{x, y};
        };
        for (int k = 0; k < 4; ++k) {
            const Point2 a = point();
            const Point2 b = point();
            const Point2 c = point();
            const double radius = random.uniform(1.0, 8.0);
            const double angle = random.uniform(0.0, 6.0);
            curves.emplace_back(Segment{a, b});
            curves.emplace_back(Circle{c, radius});
            curves.emplace_back(Arc{a, radius, angle, 5.0});
            curves.emplace_back(PolylineSegment{b, c, random.uniform(-2.0, 2.0)});
        }
        const Point2 first = point();
        const Point2 second = point();
        compared += sameAsToday(curves, {first, second}).size();
    }
    // Enough points are enclosed for the comparison to say something.
    EXPECT_GT(compared, 7U);
}

TEST(AnyLoopBuilder, MixedDrawingsAreThoseOfTodayA) {
    compareMixedDrawings(522);
}

TEST(AnyLoopBuilder, MixedDrawingsAreThoseOfTodayB) {
    compareMixedDrawings(523);
}

TEST(AnyLoopBuilder, MixedDrawingsAreThoseOfTodayC) {
    compareMixedDrawings(524);
}

TEST(AnyLoopBuilder, MixedDrawingsAreThoseOfTodayD) {
    compareMixedDrawings(525);
}

}  // namespace
}  // namespace solid_space::geom2d::detail

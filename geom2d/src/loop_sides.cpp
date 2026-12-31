// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The sides of a closed loop (loop_sides.hpp).
//
// Why the path is exact. A stretch lies on its carrier exactly: its two ends
// are points of the carrier written with at most one square root (a double of
// the data, ellipsePoint() and pointInDirection() of an exact direction) or
// exact points of a spline (exactPointAt()). The vertices are exact points, and
// a gap is the segment between two exact points. Nothing here is read from a
// rounded value, but where endpoints() itself rounds, and that value is then a
// datum of the path.
//
// The boxes. Along an arc of an ellipse run counterclockwise, x and y have
// their extremes at the ends of the arc or where the tangent is vertical or
// horizontal: F(u, v) = center + u major + v minor has the largest x on the
// unit circle in the direction (major.x, minor.x), the smallest in the
// opposite one, and the same for y. So the box of the arc is the hull of its
// ends and of those among the four points that lie strictly inside it, all
// exact points; boxOfPoint() contains each. The box of a stretch of a spline is
// the part of its envelope() within the box of the control points: both contain
// every point of the stretch. The envelope is the tighter one, but its
// intervals say nothing where the weights times the coordinates overflow, and
// little or nothing where they are near the subnormal numbers, though only the
// ratios of the weights count; the box of the control points is always finite.

#include "loop_sides.hpp"

#include "any_pairs.hpp"
#include "ellipse_conic.hpp"
#include "exact/interval.hpp"
#include "exact/quadratic.hpp"
#include "positions.hpp"
#include "region_parts.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// The bits of the direction that stands for an end given as a root: beyond
// those of a double, so that the gap to the vertex is as short as the vertex.
constexpr std::int64_t kBoundBits = 80;
// The bits lost by the comparison of two approximated directions.
constexpr std::int64_t kSpareBits = 10;

const Dyadic kOne{1.0};

Dyadic dot(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.x) + (a.y * b.y);
}

Dyadic cross(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.y) - (a.y * b.x);
}

ExactVector negated(const ExactVector& a) {
    return {-a.x, -a.y};
}

// The sign of a cross or a dot product of two vectors with a radical each: with
// a = r + q sqrt(d) and b = s + t sqrt(e),
//     a x b = (r x s + q x s sqrt(d)) + (r x t + q x t sqrt(d)) sqrt(e).
template <typename Product>
Sign productSign(const RadicalVector& a, const RadicalVector& b, Product product) {
    return exact::signOf(exact::QuadraticNumber{product(a.rational, b.rational),
                                                product(a.radical, b.rational), a.radicand},
                         exact::QuadraticNumber{product(a.rational, b.radical),
                                                product(a.radical, b.radical), a.radicand},
                         b.radicand);
}

Sign crossOf(const RadicalVector& a, const RadicalVector& b) {
    return productSign(a, b, cross);
}

Sign dotOf(const RadicalVector& a, const RadicalVector& b) {
    return productSign(a, b, dot);
}

SideSpot spotBetween(const RadicalVector& first, const RadicalVector& second,
                     const RadicalVector& direction) {
    const auto sector = sectorOf(crossOf(first, direction), dotOf(first, direction));
    if (sector == TurnSector::zero) {
        return SideSpot::atFirst;
    }
    const auto end = sectorOf(crossOf(first, second), dotOf(first, second));
    switch (compareTurns(sector, end, crossOf(direction, second))) {
        case Sign::negative:
            return SideSpot::inside;
        case Sign::zero:
            return SideSpot::atSecond;
        case Sign::positive:
            break;
    }
    return SideSpot::off;
}

// --- Boxes --------------------------------------------------------------------

double lowerOf(const Interval& value) {
    return exact::isKnown(value) ? std::nextafter(value.centre - value.radius, -kInfinity)
                                 : -kInfinity;
}

double upperOf(const Interval& value) {
    return exact::isKnown(value) ? std::nextafter(value.centre + value.radius, kInfinity)
                                 : kInfinity;
}

Box boxOfIntervals(const Interval& x, const Interval& y) {
    return Box{lowerOf(x), lowerOf(y), upperOf(x), upperOf(y)};
}

// The box of the control points that the curve uses. The weights are positive,
// so every point of the curve is a convex combination of them, whatever the
// scale of the weights; their coordinates are doubles, so the box is exact.
Box controlBox(const SplineMeaning& spline) {
    const auto& points = spline.spline.controlPoints;
    const Point2 first = points[spline.firstUsed];
    Box box{first.x, first.y, first.x, first.y};
    for (std::size_t i = spline.firstUsed + 1; i <= spline.lastUsed; ++i) {
        box = boxHull(box, Box{points[i].x, points[i].y, points[i].x, points[i].y});
    }
    return box;
}

// The box of the points of a spline between two parameters: what the envelope
// and the control box have in common. Along an axis where the envelope says
// nothing it is the control box.
Box boxOfSpline(const SplineMeaning& spline, double from, double to) {
    const auto around = envelope(spline, from, to).point;
    const auto tight = boxOfIntervals(around.x, around.y);
    const auto sure = controlBox(spline);
    return Box{std::max(tight.minX, sure.minX), std::max(tight.minY, sure.minY),
               std::min(tight.maxX, sure.maxX), std::min(tight.maxY, sure.maxY)};
}

// The box of a stretch of a circle or of an ellipse, and its turns.
void boundArc(LoopSide& side) {
    std::array<ExactVector, 2> widest{ExactVector{kOne, Dyadic()}, ExactVector{Dyadic(), kOne}};
    if (const auto* ellipse = std::get_if<EllipseSupport>(&side.carrier)) {
        widest = {ExactVector{ellipse->major.x, ellipse->minor.x},
                  ExactVector{ellipse->major.y, ellipse->minor.y}};
    }
    side.box = boxHull(boxOfPoint(side.first), boxOfPoint(side.second));
    for (std::size_t axis = 0; axis < widest.size(); ++axis) {
        for (const auto& direction : {negated(widest.at(axis)), widest.at(axis)}) {
            auto point = pointInDirection(side.carrier, direction);
            if (spotOnArc(side, point) != SideSpot::inside) {
                continue;
            }
            side.box = boxHull(side.box, boxOfPoint(point));
            if (axis == 1) {
                side.turns.push_back(std::move(point));
            }
        }
    }
    // The lowest point is found first; on a stretch that is not whole the
    // highest may come before it.
    if (!side.whole && side.turns.size() == 2 &&
        spotBetween(directionOf(side.carrier, side.first), directionOf(side.carrier, side.turns[0]),
                    directionOf(side.carrier, side.turns[1])) == SideSpot::inside) {
        std::swap(side.turns[0], side.turns[1]);
    }
}

// --- Finishing a side ------------------------------------------------------------

std::optional<Box> gapBox(const LoopVertex& vertex, const ExactPoint& end) {
    if (!vertex.box && samePoint(vertex.point, end)) {
        return std::nullopt;
    }
    const auto box = boxHull(boxOfPoint(vertex.point), boxOfPoint(end));
    return vertex.box ? boxHull(box, *vertex.box) : box;
}

// Fills the turns, the gaps and the boxes of a side whose carrier, ends and
// vertices are set.
void finish(LoopSide& side, std::span<const LoopVertex> vertices) {
    if (const auto* spline = std::get_if<std::shared_ptr<const SplineMeaning>>(&side.carrier)) {
        side.box = boxHull(boxHull(boxOfPoint(side.first), boxOfPoint(side.second)),
                           boxOfSpline(**spline, side.firstParameter, side.secondParameter));
    } else if (std::holds_alternative<LineMeaning>(side.carrier)) {
        side.box = boxHull(boxOfPoint(side.first), boxOfPoint(side.second));
    } else {
        boundArc(side);
    }
    if (side.whole) {
        return;
    }
    side.firstGap = gapBox(vertices[side.firstVertex()], side.first);
    side.secondGap = gapBox(vertices[side.secondVertex()], side.second);
    for (const auto& gap : {side.firstGap, side.secondGap}) {
        if (gap) {
            side.box = boxHull(side.box, *gap);
        }
    }
}

// --- The pieces of a loop ----------------------------------------------------------

// A piece before it has vertices: the side, and its two ends as endpoints()
// gives them, in the direction of the carrier.
struct Piece {
    LoopSide side;
    Point2 firstEnd;
    Point2 secondEnd;

    [[nodiscard]] Point2 entry() const { return side.reversed ? secondEnd : firstEnd; }

    [[nodiscard]] Point2 exit() const { return side.reversed ? firstEnd : secondEnd; }
};

AnyCurve anyOf(const Curve& curve) {
    return std::visit([](const auto& c) { return AnyCurve{c}; }, curve);
}

// The side of a curve of curves.hpp that is not a point, its data and its
// carrier checked.
Piece pieceOf(const CurveMeaning& meaning, std::size_t index, bool reversed) {
    Piece piece;
    piece.side.piece = index;
    piece.side.curve = anyOf(meaning.curve);
    piece.side.reversed = reversed;
    if (const auto* line = std::get_if<LineMeaning>(&meaning.support)) {
        piece.side.carrier = *line;
        piece.side.first = exactPoint(line->start);
        piece.side.second = exactPoint(line->end);
        piece.firstEnd = line->start;
        piece.secondEnd = line->end;
        return piece;
    }
    const auto& arc = std::get<ArcMeaning>(meaning.support);
    piece.side.carrier = arc.circle;
    piece.side.whole = arc.span == ArcSpan::whole || arc.span == ArcSpan::circle;
    if (const auto* bulged = std::get_if<PolylineSegment>(&meaning.curve)) {
        // The circle passes exactly through the doubles of the data.
        piece.firstEnd = bulged->start;
        piece.secondEnd = bulged->end;
        piece.side.first = exactPoint(bulged->start);
        piece.side.second = exactPoint(bulged->end);
    } else {
        piece.side.first = startPoint(meaning);
        piece.side.second = endPoint(meaning);
        piece.firstEnd = nearestPoint(piece.side.first);
        piece.secondEnd = nearestPoint(piece.side.second);
    }
    if (arc.turn == Turn::clockwise) {
        piece.side.clockwise = true;
        piece.side.reversed = !reversed;
        std::swap(piece.side.first, piece.side.second);
        std::swap(piece.firstEnd, piece.secondEnd);
    }
    return piece;
}

Piece pieceOf(const EllipseMeaning& meaning) {
    Piece piece;
    piece.side.carrier = meaning.support;
    piece.side.whole = meaning.unitArc.span == ArcSpan::whole;
    piece.side.first = ellipsePoint(meaning.support, meaning.unitArc.startDirection);
    piece.side.second = ellipsePoint(meaning.support, meaning.unitArc.endDirection);
    piece.firstEnd = nearestPoint(piece.side.first);
    piece.secondEnd = nearestPoint(piece.side.second);
    return piece;
}

Piece pieceOf(SplineMeaning meaning) {
    Piece piece;
    piece.side.whole = meaning.closed;
    piece.side.first = meaning.start.point;
    piece.side.second = meaning.end.point;
    piece.side.firstParameter = meaning.first;
    piece.side.secondParameter = meaning.last;
    piece.firstEnd = meaning.start.rounded;
    piece.secondEnd = meaning.end.rounded;
    piece.side.carrier = std::make_shared<const SplineMeaning>(std::move(meaning));
    return piece;
}

// True when |centre| / weight + sqrt(reachSquared) / weight, along one axis,
// stays within the domain. Exact.
bool axisFits(const Dyadic& centre, const Dyadic& reachSquared, const Dyadic& weight) {
    const auto room = (Dyadic(robust::kMaxCoordinate) * weight) - centre.abs();
    return room.sign() != Sign::negative && compare(room * room, reachSquared) != Sign::negative;
}

Diagnosis beyond(std::size_t input) {
    return Diagnosis{DiagnosisCode::outOfDomain, input,
                     "the carrying circle or ellipse exceeds the coordinate domain"};
}

using CheckedPiece = Result<std::optional<Piece>>;

CheckedPiece checkedCurve(const Curve& curve, std::size_t index, bool reversed, std::size_t input) {
    auto checked = checkedMeaning(curve, input, Degenerate::accept);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    const auto& meaning = checked.value();
    if (const auto* arc = std::get_if<ArcMeaning>(&meaning.support)) {
        const auto& circle = arc->circle;
        if (!axisFits(circle.centerX, circle.radiusSquared, circle.weight) ||
            !axisFits(circle.centerY, circle.radiusSquared, circle.weight)) {
            return beyond(input);
        }
    }
    if (meaning.degenerate) {
        return std::optional<Piece>{};
    }
    return std::optional<Piece>{pieceOf(meaning, index, reversed)};
}

CheckedPiece checkedEllipsePiece(const Ellipse& ellipse, std::size_t input) {
    if (auto problem = checkEllipseData(ellipse, input)) {
        return std::move(*problem);
    }
    // The extent along x is sqrt(a.x^2 + b.x^2), with b = ratio (-a.y, a.x);
    // along y likewise.
    const auto axis = exactVector(ellipse.majorAxis);
    const Dyadic ratio{ellipse.ratio};
    const ExactVector minor{ratio * axis.y, ratio * axis.x};
    if (!axisFits(Dyadic(ellipse.center.x), (axis.x * axis.x) + (minor.x * minor.x), kOne) ||
        !axisFits(Dyadic(ellipse.center.y), (axis.y * axis.y) + (minor.y * minor.y), kOne)) {
        return beyond(input);
    }
    const auto checked = checkedEllipse(ellipse, input);
    if (!checked.hasValue()) {
        // The data are valid, so the ellipse is a point.
        return std::optional<Piece>{};
    }
    return std::optional<Piece>{pieceOf(checked.value())};
}

CheckedPiece checkedSplinePiece(const Spline& spline, std::size_t input) {
    // The curve lies in the hull of its control points, which are checked.
    if (auto problem = checkSplineData(spline, input)) {
        return std::move(*problem);
    }
    auto checked = checkedSpline(spline, input);
    if (!checked.hasValue()) {
        return std::optional<Piece>{};
    }
    return std::optional<Piece>{pieceOf(std::move(checked).value())};
}

CheckedPiece checkedPiece(const CurveLoopPiece& piece, std::size_t index, std::size_t input) {
    const auto placed = [&](CheckedPiece checked) {
        if (checked.hasValue() && checked.value()) {
            auto found = std::move(checked).value();
            found->side.piece = index;
            found->side.curve = piece.curve;
            found->side.reversed = piece.reversed;
            return CheckedPiece{std::move(found)};
        }
        return checked;
    };
    return std::visit(
        [&](const auto& curve) -> CheckedPiece {
            using Kind = std::decay_t<decltype(curve)>;
            if constexpr (std::is_same_v<Kind, Ellipse>) {
                return placed(checkedEllipsePiece(curve, input));
            } else if constexpr (std::is_same_v<Kind, Spline>) {
                return placed(checkedSplinePiece(curve, input));
            } else {
                return checkedCurve(Curve{curve}, index, piece.reversed, input);
            }
        },
        piece.curve);
}

bool samePlace(Point2 a, Point2 b) {
    return a.x == b.x && a.y == b.y;
}

// The pieces in the order of the loop, with the vertices and the joints.
LoopSides joined(std::vector<Piece> pieces) {
    LoopSides loop;
    const auto count = pieces.size();
    // The vertex where each piece begins, and the joint before it.
    loop.vertices.push_back({exactPoint(pieces.front().entry()), std::nullopt});
    for (std::size_t i = 0; i < count; ++i) {
        const Point2 exit = pieces[i].exit();
        const Point2 next = pieces[(i + 1) % count].entry();
        const bool last = i + 1 == count;
        auto& side = pieces[i].side;
        side.from = loop.vertices.size() - 1;
        const bool joint = !samePlace(exit, next);
        if (joint || !last) {
            side.to = loop.vertices.size();
            loop.vertices.push_back({exactPoint(exit), std::nullopt});
        }
        loop.sides.push_back(std::move(side));
        if (joint) {
            LoopSide segment;
            segment.curve = Segment{exit, next};
            segment.carrier = LineMeaning{exit, next};
            segment.first = exactPoint(exit);
            segment.second = exactPoint(next);
            segment.from = loop.vertices.size() - 1;
            if (!last) {
                segment.to = loop.vertices.size();
                loop.vertices.push_back({exactPoint(next), std::nullopt});
            }
            loop.sides.push_back(std::move(segment));
        }
    }
    for (auto& side : loop.sides) {
        finish(side, loop.vertices);
    }
    return loop;
}

Result<LoopSides> checkedSimple(const Loop& loop, std::size_t input) {
    auto checked = checkedLoopPieces(loop, input);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    std::vector<Piece> pieces;
    for (const auto& piece : checked.value().pieces) {
        pieces.push_back(pieceOf(piece.meaning, piece.index, false));
    }
    return joined(std::move(pieces));
}

// --- Bounds -----------------------------------------------------------------------

Point2 centreOf(const Box& box) {
    return {(0.5 * box.minX) + (0.5 * box.maxX), (0.5 * box.minY) + (0.5 * box.maxY)};
}

// The foot on a line of a point of doubles: S + ((P - S) . U) / (U . U) U.
ExactPoint footOn(const LineMeaning& line, Point2 point) {
    const auto start = exactVector(line.start);
    const ExactVector along{Dyadic(line.end.x) - start.x, Dyadic(line.end.y) - start.y};
    const ExactVector offset{Dyadic(point.x) - start.x, Dyadic(point.y) - start.y};
    const auto weight = dot(along, along);
    const auto reach = dot(offset, along);
    ExactPoint foot;
    foot.rational = {(start.x * weight) + (along.x * reach),
                     (start.y * weight) + (along.y * reach)};
    foot.weight = weight;
    return foot;
}

// A dyadic direction for an end that is not an exact point; nothing for one
// that is.
std::optional<ExactVector> standIn(const SideCarrier& carrier, const CurveBound& bound,
                                   std::int64_t bits) {
    if (const auto* root = std::get_if<EllipseParameter>(&bound)) {
        return approximated(directionOf(carrier, *root), bits);
    }
    if (const auto* box = std::get_if<Box>(&bound)) {
        return approximated(directionOf(carrier, exactPoint(centreOf(*box))), bits);
    }
    return std::nullopt;
}

// The two ends of a stretch of a circle or of an ellipse. An approximated
// direction must keep the order of the ends, so the bits grow until the two
// directions are farther apart than their errors.
std::array<ExactPoint, 2> arcEnds(const SideStretch& stretch) {
    const std::array<const CurveBound*, 2> bounds{&stretch.first,
                                                  stretch.whole ? &stretch.first : &stretch.second};
    std::array<ExactPoint, 2> ends;
    for (std::int64_t bits = kBoundBits;; bits *= 2) {
        std::array<ExactVector, 2> directions;
        for (std::size_t i = 0; i < 2; ++i) {
            if (const auto direction = standIn(stretch.carrier, *bounds.at(i), bits)) {
                directions.at(i) = *direction;
                ends.at(i) = pointInDirection(stretch.carrier, *direction);
            } else {
                ends.at(i) = std::get<ExactPoint>(*bounds.at(i));
                directions.at(i) = approximated(directionOf(stretch.carrier, ends.at(i)), bits);
            }
        }
        const auto turn = cross(directions[0], directions[1]);
        const auto size = dot(directions[0], directions[0]) * dot(directions[1], directions[1]);
        const bool roots = std::holds_alternative<EllipseParameter>(*bounds[0]) ||
                           std::holds_alternative<EllipseParameter>(*bounds[1]);
        const bool apart =
            dot(directions[0], directions[1]).sign() != Sign::positive ||
            compare((turn * turn).timesPowerOfTwo(2 * (bits - kSpareBits)), size) == Sign::positive;
        if (stretch.whole || !roots || apart) {
            return ends;
        }
    }
}

double parameterOf(const SplineMeaning& spline, const CurveBound& bound) {
    const auto& range = std::get<SplineParameter>(bound);
    const double middle = range.lower + (0.5 * (range.upper - range.lower));
    return std::clamp(middle, spline.first, spline.last);
}

LoopSide sideOf(SideStretch stretch) {
    LoopSide side;
    side.piece = stretch.piece;
    side.whole = stretch.whole;
    side.reversed = stretch.reversed;
    side.from = stretch.from;
    side.to = stretch.to;
    if (const auto* line = std::get_if<LineMeaning>(&stretch.carrier)) {
        const auto endOf = [&](const CurveBound& bound) {
            const auto* box = std::get_if<Box>(&bound);
            return box != nullptr ? footOn(*line, centreOf(*box)) : std::get<ExactPoint>(bound);
        };
        side.first = endOf(stretch.first);
        side.second = endOf(stretch.second);
    } else if (const auto* held =
                   std::get_if<std::shared_ptr<const SplineMeaning>>(&stretch.carrier)) {
        const auto& spline = **held;
        side.firstParameter = stretch.whole ? spline.first : parameterOf(spline, stretch.first);
        side.secondParameter =
            stretch.whole ? spline.last
                          : std::max(side.firstParameter, parameterOf(spline, stretch.second));
        side.first = extendedPoint(spline, side.firstParameter);
        side.second = extendedPoint(spline, side.secondParameter);
    } else {
        auto ends = arcEnds(stretch);
        side.first = std::move(ends[0]);
        side.second = std::move(ends[1]);
    }
    side.carrier = std::move(stretch.carrier);
    return side;
}

Dyadic largest(const ExactVector& vector) {
    const auto x = vector.x.abs();
    const auto y = vector.y.abs();
    return compare(x, y) == Sign::negative ? y : x;
}

ExactVector plus(const ExactVector& a, const ExactVector& b) {
    return {a.x + b.x, a.y + b.y};
}

ExactVector times(const ExactVector& a, const Dyadic& factor) {
    return {a.x * factor, a.y * factor};
}

}  // namespace

Box boxOfPoint(const ExactPoint& point) {
    if (const auto intervals = approximationOf(point)) {
        return boxOfIntervals(intervals->x, intervals->y);
    }
    // Correctly rounded, so the exact value lies between the two neighbours.
    const Point2 near = nearestPoint(point);
    return Box{std::nextafter(near.x, -kInfinity), std::nextafter(near.y, -kInfinity),
               std::nextafter(near.x, kInfinity), std::nextafter(near.y, kInfinity)};
}

Box boxHull(const Box& a, const Box& b) noexcept {
    return Box{std::min(a.minX, b.minX), std::min(a.minY, b.minY), std::max(a.maxX, b.maxX),
               std::max(a.maxY, b.maxY)};
}

RadicalVector directionOf(const SideCarrier& carrier, const ExactPoint& point) {
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        // (P - C) times both weights, which are positive.
        return {{(point.rational.x * circle->weight) - (circle->centerX * point.weight),
                 (point.rational.y * circle->weight) - (circle->centerY * point.weight)},
                times(point.radical, circle->weight),
                point.radicand};
    }
    // The inverse of F times the determinant and the weight, both positive:
    // q = (q x minor, major x q) / determinant on the axes.
    const auto& ellipse = std::get<EllipseSupport>(carrier);
    const ExactVector offset{point.rational.x - (ellipse.center.x * point.weight),
                             point.rational.y - (ellipse.center.y * point.weight)};
    return {{cross(offset, ellipse.minor), cross(ellipse.major, offset)},
            {cross(point.radical, ellipse.minor), cross(ellipse.major, point.radical)},
            point.radicand};
}

RootVector directionOf(const SideCarrier& carrier, const EllipseParameter& point) {
    const auto form = rationalForm(point.ellipse);
    auto trace = std::holds_alternative<CircleSupport>(carrier)
                     ? traceOfCircle(form, std::get<CircleSupport>(carrier))
                     : traceOfEllipse(form, std::get<EllipseSupport>(carrier));
    return {std::move(trace.directionX), std::move(trace.directionY), point.root};
}

// The error of r + q S for S = floorSqrt(d, k) is below |q| S 2^(1 - k): k
// doubles until that is at most 2^-bits of the result, which is not zero, so
// it ends.
ExactVector approximated(const RadicalVector& direction, std::int64_t bits) {
    if (direction.radicand.isZero()) {
        return direction.rational;
    }
    const auto radical = largest(direction.radical);
    for (std::int64_t k = bits;; k *= 2) {
        const auto root = floorSqrt(direction.radicand, k);
        auto result = plus(direction.rational, times(direction.radical, root));
        if (compare((radical * root).timesPowerOfTwo(1 - k),
                    largest(result).timesPowerOfTwo(-bits)) != Sign::positive) {
            return result;
        }
    }
}

// The polynomials have degree at most two: between l and u each differs from
// its value at l by at most |P(u) - P(l)| + |c| (u - l)^2, with c its
// coefficient of degree two. The interval shrinks until that is at most 2^-bits
// of the value, which is not zero at the root.
ExactVector approximated(const RootVector& direction, std::int64_t bits) {
    const auto valueAt = [&direction](const Dyadic& s) {
        return ExactVector{direction.x.evaluate(s), direction.y.evaluate(s)};
    };
    const auto bend = largest(ExactVector{direction.x.coefficient(2), direction.y.coefficient(2)});
    auto root = direction.root;
    for (std::int64_t k = bits;; k *= 2) {
        root = exact::narrowed(root, kOne.timesPowerOfTwo(-k));
        auto low = valueAt(root.lower());
        if (root.isExact()) {
            return low;
        }
        const auto high = valueAt(root.upper());
        const auto width = root.upper() - root.lower();
        const auto error = largest({high.x - low.x, high.y - low.y}) + (bend * width * width);
        if (compare(error, largest(low).timesPowerOfTwo(-bits)) != Sign::positive) {
            return low;
        }
    }
}

ExactPoint pointInDirection(const SideCarrier& carrier, const ExactVector& direction) {
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        return pointInDirection(*circle, direction);
    }
    return ellipsePoint(std::get<EllipseSupport>(carrier), direction);
}

SideSpot spotOnArc(const LoopSide& side, const ExactPoint& point) {
    if (side.whole) {
        return SideSpot::inside;
    }
    return spotBetween(directionOf(side.carrier, side.first),
                       directionOf(side.carrier, side.second), directionOf(side.carrier, point));
}

Result<LoopSides> checkedLoopSides(const AnyLoop& loop, std::size_t input) {
    if (const auto* circle = std::get_if<Circle>(&loop)) {
        return checkedSimple(Loop{*circle}, input);
    }
    if (const auto* polyline = std::get_if<Polyline>(&loop)) {
        return checkedSimple(Loop{*polyline}, input);
    }
    const auto& given = std::get<CurveLoop>(loop).pieces;
    std::vector<Piece> pieces;
    pieces.reserve(given.size());
    for (std::size_t i = 0; i < given.size(); ++i) {
        auto checked = checkedPiece(given[i], i, input);
        if (!checked.hasValue()) {
            auto problem = checked.diagnosis();
            problem.message = "piece " + std::to_string(i) + ": " + problem.message;
            return problem;
        }
        if (auto piece = std::move(checked).value()) {
            pieces.push_back(std::move(*piece));
        }
    }
    if (pieces.empty()) {
        return degenerateDiagnosis(input);
    }
    return joined(std::move(pieces));
}

LoopSides loopFromStretches(std::vector<LoopVertex> vertices, std::vector<SideStretch> stretches) {
    assert(!stretches.empty() && "a loop needs a side");
    LoopSides loop;
    loop.vertices = std::move(vertices);
    loop.sides.reserve(stretches.size());
    for (auto& stretch : stretches) {
        assert((loop.sides.empty() || loop.sides.back().to == stretch.from) &&
               "the sides follow each other");
        loop.sides.push_back(sideOf(std::move(stretch)));
        finish(loop.sides.back(), loop.vertices);
    }
    assert(loop.sides.back().to == loop.sides.front().from && "the loop is closed");
    return loop;
}

}  // namespace solid_space::geom2d::detail

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The loops returned by detectBoundary among curves of any kind
// (any_loop_builder.hpp; stage 0.5, package PS9).

#include "any_loop_builder.hpp"

#include "any_pairs.hpp"
#include "boundary_rule.hpp"
#include "ellipse_meaning.hpp"
#include "exact/tower.hpp"
#include "solid_space/geom2d/ellipse.hpp"
#include "solid_space/geom2d/region.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>
#include <utility>
#include <variant>

namespace solid_space::geom2d::detail {
namespace {

using exact::Tower;
using exact::TowerNumber;

constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

double largestCoordinate(Point2 point) {
    return std::max(std::fabs(point.x), std::fabs(point.y));
}

// --- Exact points in a tower of square roots -----------------------------------
//
// As boundary.cpp: the middle of a split stretch has nested radicals.

// A point of a tower: (x / weight, y / weight), with a positive weight.
struct TowerPoint {
    TowerNumber x;
    TowerNumber y;
    TowerNumber weight;
};

TowerNumber rootOf(Tower& tower, const TowerNumber& radicand) {
    // At most three roots for each of the two middles compared, one for each
    // of the three points of a distance: within exact::kMaxTowerRoots.
    const auto root = tower.squareRoot(radicand);
    assert(root.has_value() && "at most six roots are needed");
    return root.value_or(TowerNumber());
}

// The numerators (a + b sqrt(d)) of the coordinates of an exact point.
std::pair<TowerNumber, TowerNumber> numerators(Tower& tower, const ExactPoint& point) {
    const TowerNumber root = rootOf(tower, TowerNumber(point.radicand));
    return {TowerNumber(point.rational.x) + root * point.radical.x,
            TowerNumber(point.rational.y) + root * point.radical.y};
}

// The middle of the stretch from F to T of a circle with centre c / w and
// squared radius rho / w^2, turning by more than half a turn: opposite to
// S = F + T - 2 C from the centre, C - r S / |S|. With S = S' / D, D the
// product of the weights, and N = |S'|^2:
//     C - r S / |S| = (c N - S' sqrt(rho N)) / (w N).
TowerPoint middleInTower(Tower& tower, const ExactMiddle& middle) {
    const auto [px, py] = numerators(tower, middle.from);
    const auto [qx, qy] = numerators(tower, middle.to);
    const CircleSupport& circle = middle.circle;
    const Dyadic& wf = middle.from.weight;
    const Dyadic& wt = middle.to.weight;
    const Dyadic& w = circle.weight;
    const Dyadic both = (wf * wt).timesPowerOfTwo(1);
    const TowerNumber sx = px * (wt * w) + qx * (wf * w) - TowerNumber(circle.centerX * both);
    const TowerNumber sy = py * (wt * w) + qy * (wf * w) - TowerNumber(circle.centerY * both);
    const TowerNumber norm = tower.product(sx, sx) + tower.product(sy, sy);
    const TowerNumber root = rootOf(tower, norm * circle.radiusSquared);
    return {circle.centerX * norm - tower.product(sx, root),
            circle.centerY * norm - tower.product(sy, root), norm * w};
}

// Nothing when the point has no exact form.
std::optional<TowerPoint> inTower(Tower& tower, const SequencePoint& point) {
    if (point.middle) {
        return middleInTower(tower, *point.middle);
    }
    if (point.exact) {
        const auto [x, y] = numerators(tower, *point.exact);
        return TowerPoint{x, y, TowerNumber(point.exact->weight)};
    }
    return std::nullopt;
}

// The sign of a - b, zero when they are closer than `margin`.
Sign roundedSign(double a, double b, double margin) {
    const double difference = a - b;
    if (std::fabs(difference) <= margin) {
        return Sign::zero;
    }
    return difference < 0.0 ? Sign::negative : Sign::positive;
}

// --- The band ------------------------------------------------------------------

// The exact form of a vertex, or its rounded point (band).
ExactPoint exactForm(const FoundVertex& vertex) {
    return vertex.exact ? *vertex.exact : exactPoint(vertex.point);
}

// True when |p - a| <= delta, exactly.
bool withinOfPoint(const ExactPoint& p, const ExactPoint& a, double delta) {
    Tower tower;
    const auto [px, py] = numerators(tower, p);
    const auto [ax, ay] = numerators(tower, a);
    const TowerNumber dx = px * a.weight - ax * p.weight;
    const TowerNumber dy = py * a.weight - ay * p.weight;
    const Dyadic reach = Dyadic(delta) * p.weight * a.weight;
    return tower.sign(tower.product(dx, dx) + tower.product(dy, dy) - TowerNumber(reach * reach)) !=
           Sign::positive;
}

// True when the distance from p to the segment from a to b is at most delta,
// exactly. With the common weight W = wp wa wb, d = b - a and v = p - a: the
// nearest point is an end when v . d is outside (0, |d|^2), and otherwise the
// distance is |d x v| / |d|.
bool withinOfSegment(const ExactPoint& p, const ExactPoint& a, const ExactPoint& b, double delta) {
    Tower tower;
    const auto [px, py] = numerators(tower, p);
    const auto [ax, ay] = numerators(tower, a);
    const auto [bx, by] = numerators(tower, b);
    const Dyadic toP = a.weight * b.weight;
    const Dyadic toA = p.weight * b.weight;
    const Dyadic toB = p.weight * a.weight;
    const TowerNumber dx = bx * toB - ax * toA;
    const TowerNumber dy = by * toB - ay * toA;
    const TowerNumber vx = px * toP - ax * toA;
    const TowerNumber vy = py * toP - ay * toA;
    const TowerNumber along = tower.product(vx, dx) + tower.product(vy, dy);
    if (tower.sign(along) != Sign::positive) {
        return withinOfPoint(p, a, delta);
    }
    const TowerNumber norm = tower.product(dx, dx) + tower.product(dy, dy);
    if (tower.sign(along - norm) != Sign::negative) {
        return withinOfPoint(p, b, delta);
    }
    const TowerNumber cross = tower.product(dx, vy) - tower.product(dy, vx);
    const Dyadic reach = Dyadic(delta) * p.weight * toP;
    return tower.sign(tower.product(cross, cross) - norm * (reach * reach)) != Sign::positive;
}

// True when two vertices are certainly farther apart than delta: a quick
// answer for almost every stretch. The roundings here are far below delta.
bool farApart(const FoundVertex& a, const FoundVertex& b, double delta) {
    const double distance =
        std::max(std::fabs(a.point.x - b.point.x), std::fabs(a.point.y - b.point.y));
    return distance > 3.0 * delta + a.error + b.error;
}

// True when every point of the box lies within delta of an end of the curve in
// it. The farthest corner is at most sqrt(2) times farther than the farthest
// point of the curve: the factor is within the band.
bool boxWithin(const AxisBox& box, Point2 end, double delta) {
    const double dx = std::max(std::fabs(box.min.x - end.x), std::fabs(box.max.x - end.x));
    const double dy = std::max(std::fabs(box.min.y - end.y), std::fabs(box.max.y - end.y));
    return dx * dx + dy * dy <= delta * delta;
}

// --- Parameters of an ellipse ----------------------------------------------------

// The turn from one parameter to another, counterclockwise, in [0, 2 pi).
double turnBetween(double from, double to) {
    const double turn = reducedParameter(to) - reducedParameter(from);
    return turn < 0.0 ? turn + kFullTurn : turn;
}

// The same with the rounding of the parameters undone: a stretch almost as long
// as a whole turn may look like nothing, and the other way round.
double certainTurn(double from, double to, bool aboveHalfTurn) {
    const double turn = turnBetween(from, to);
    if (aboveHalfTurn && turn < kQuarterTurn) {
        return kFullTurn;
    }
    if (!aboveHalfTurn && turn > kThreeQuarterTurn) {
        return 0.0;
    }
    return turn;
}

// An arc of an ellipse: from a parameter to another, turning by `turn`.
struct EllipseArc {
    double from = 0.0;
    double to = 0.0;
    double turn = 0.0;
};

// True when every point of the arc lies within delta of its end at parameter
// `end`. In the frame of the two axes, which are orthogonal, the largest
// differences of the coordinates bound the distance within a factor sqrt(2):
// the factor is within the band.
bool arcWithin(const Ellipse& ellipse, const EllipseArc& arc, double end, double delta) {
    const robust::SinCos origin = robust::sinCos(end);
    double alongMajor = 0.0;
    double alongMinor = 0.0;
    const auto reach = [&](double cosine, double sine) {
        alongMajor = std::max(alongMajor, std::fabs(cosine - origin.cosine));
        alongMinor = std::max(alongMinor, std::fabs(sine - origin.sine));
    };
    const robust::SinCos first = robust::sinCos(arc.from);
    const robust::SinCos last = robust::sinCos(arc.to);
    reach(first.cosine, first.sine);
    reach(last.cosine, last.sine);
    // The ends of the two axes on the arc, where a coordinate is largest.
    if (turnBetween(arc.from, 0.0) < arc.turn) {
        reach(1.0, 0.0);
    }
    if (turnBetween(arc.from, kQuarterTurn) < arc.turn) {
        reach(0.0, 1.0);
    }
    if (turnBetween(arc.from, 2.0 * kQuarterTurn) < arc.turn) {
        reach(-1.0, 0.0);
    }
    if (turnBetween(arc.from, kThreeQuarterTurn) < arc.turn) {
        reach(0.0, -1.0);
    }
    const double major = std::sqrt(ellipse.majorAxis.x * ellipse.majorAxis.x +
                                   ellipse.majorAxis.y * ellipse.majorAxis.y);
    const double dx = major * alongMajor;
    const double dy = major * ellipse.ratio * alongMinor;
    return dx * dx + dy * dy <= delta * delta;
}

// --- Resting splines ---------------------------------------------------------------

// The ends of the useful interval of a spline.
double startParameter(const Spline& spline) {
    return spline.knots[static_cast<std::size_t>(spline.degree)];
}

double endParameter(const Spline& spline) {
    return spline.knots[spline.controlPoints.size()];
}

double parameterOf(const Spline& spline, const AnyPosition& position) {
    if (position.location == Location::atStart) {
        return startParameter(spline);
    }
    return position.location == Location::atEnd ? endParameter(spline) : position.parameter;
}

// The exponent of the largest weight of a spline, 0 without weights.
int weightExponent(const Spline& spline) {
    if (spline.weights.empty()) {
        return 0;
    }
    return std::ilogb(*std::max_element(spline.weights.begin(), spline.weights.end()));
}

// The same curve with all its weights multiplied by a power of two. Weights may
// have any size (spline.hpp, kMaxSplineWeightRatio): with the largest one in
// [1, 2) their products with the coordinates do not overflow, and bringing them
// there is exact.
Spline scaledWeights(Spline spline, int exponent) {
    for (double& weight : spline.weights) {
        weight = std::ldexp(weight, exponent);
    }
    return spline;
}

// A cut piece with the size of the weights of the data back, when that is
// exact. The weights of a cut are new doubles: near the smallest double the size
// of the data may not hold them, and rounding them there would change their
// ratios, that is the curve. The piece then keeps the scaled weights, which
// stand for the same curve.
Spline withWeightsOfData(Spline scaled, int exponent) {
    Spline restored = scaledWeights(scaled, exponent);
    if (scaledWeights(restored, -exponent).weights == scaled.weights) {
        return restored;
    }
    return scaled;
}

// True when a spline rests at one point between two parameters low <= high: a
// knot span with all its control points equal, where the curve is exactly
// constant, meets [low, high], and what else lies between them is within
// delta of that point. That remainder is only the rounding of the
// parameters, which may fall just outside the span: only there is the curve
// measured, and not on the spans that rest at the same point.
bool restsBetween(const Spline& spline, double low, double high) {
    const auto degree = static_cast<std::size_t>(spline.degree);
    std::optional<Point2> rest;
    for (std::size_t k = degree; k < spline.controlPoints.size() && !rest; ++k) {
        const double start = spline.knots[k];
        const double end = spline.knots[k + 1];
        if (!(start < end) || end < low || high < start) {
            continue;
        }
        const Point2 last = spline.controlPoints[k];
        const auto others = std::span(spline.controlPoints).subspan(k - degree, degree);
        if (std::all_of(others.begin(), others.end(),
                        [&](Point2 point) { return point.x == last.x && point.y == last.y; })) {
            rest = last;
        }
    }
    if (!rest) {
        return false;
    }
    const auto checked = checkedSpline(scaledWeights(spline, -weightExponent(spline)), 0);
    assert(checked.hasValue() && "the curves of a loop are valid");
    if (!checked.hasValue()) {
        return false;
    }
    const SplineMeaning& meaning = checked.value();
    const double delta = kRelativeSplineBand * meaning.magnitude;
    return std::all_of(meaning.spans.begin(), meaning.spans.end(), [&](const BezierSpan& span) {
        const double from = std::max(low, span.start);
        const double to = std::min(high, span.end);
        const Point2 control = spline.controlPoints[span.knot];
        if (!(from < to) || (span.constant && control.x == rest->x && control.y == rest->y)) {
            return true;
        }
        const auto [x, y] = envelope(meaning, from, to).point;
        const AxisBox box{{x.centre - x.radius, y.centre - y.radius},
                          {x.centre + x.radius, y.centre + y.radius}};
        return boxWithin(box, *rest, delta);
    });
}

// --- The loop --------------------------------------------------------------------

enum class Kind : std::uint8_t {
    straight,
    circular,
    ellipse,
    spline,
    // Links and spline extensions: listed only when a chain keeps them.
    connector,
};

// A stretch of the loop being built, with its kind and the passage chosen.
struct Stretch {
    const FoundStretch* found = nullptr;
    Kind kind = Kind::straight;
    std::size_t passage = 0;

    [[nodiscard]] const FoundPassage& chosen() const { return found->passages[passage]; }
};

// Consecutive stretches that form one piece, or one connector.
struct Unit {
    std::size_t first = 0;
    std::size_t count = 1;
    // Every stretch of the loop, each following the one before, the first one
    // included: a whole turn of an ellipse.
    bool wholeTurn = false;
    bool listed = false;
    // The piece of an ellipse or of a spline.
    CurveLoopPiece piece;
    // The start of the piece when it is not the vertex of the first stretch.
    std::optional<SequencePoint> ownStart;
};

// A piece of the CurveLoop, with its place along the loop: 2 k for the start
// of stretch k, 2 k + 1 for its middle.
struct Listed {
    std::size_t slot = 0;
    CurveLoopPiece piece;
    LoopPieceOrigin origin;
    SequencePoint start;
};

SequencePoint sequencePoint(const FoundVertex& vertex) {
    SequencePoint point;
    point.point = vertex.point;
    point.error =
        vertex.exact ? kRelativePointError * largestCoordinate(vertex.point) : vertex.error;
    point.place = vertex.place;
    point.exact = vertex.exact;
    return point;
}

// A circular stretch in one or two segments (boundary.hpp: two of equal angle
// above half a turn), with their bulges.
struct CircularParts {
    double firstBulge = 0.0;
    std::optional<SequencePoint> middle;
    double secondBulge = 0.0;
};

// The centre and the radius of a circle, rounded.
Circle roundedCircle(const CircleSupport& support) {
    return {{quotientToDouble(support.centerX, support.weight),
             quotientToDouble(support.centerY, support.weight)},
            std::sqrt(quotientToDouble(support.radiusSquared, support.weight * support.weight))};
}

CircularParts circularParts(const FoundCircle& circle, const FoundVertex& from,
                            const FoundVertex& to, bool split) {
    const CircleSupport& support = circle.support;
    const auto [centre, radius] = roundedCircle(support);
    const bool counterclockwise = circle.counterclockwise;
    CircularParts parts;
    if (!split) {
        parts.firstBulge = arcBulge(from.point, to.point, centre, radius, counterclockwise);
        return parts;
    }
    SequencePoint middle;
    middle.point = stretchMiddle(support, from.point, to.point, counterclockwise);
    // The direction of the middle has a length of at least 2 r before it is
    // normalized (stretchMiddle()), and the ends move it by at most twice the
    // sum of their errors: the middle moves by at most that sum.
    middle.error = from.error + to.error +
                   kRelativePointError *
                       std::max({largestCoordinate(from.point), largestCoordinate(centre), radius});
    if (from.exact && to.exact) {
        middle.middle = ExactMiddle{support, *from.exact, *to.exact};
    }
    parts.firstBulge = arcBulge(from.point, middle.point, centre, radius, counterclockwise);
    parts.secondBulge = arcBulge(middle.point, to.point, centre, radius, counterclockwise);
    parts.middle = std::move(middle);
    return parts;
}

// --- Circular pieces within the domain ---------------------------------------------
//
// A circular piece of a CurveLoop is checked with its whole circle
// (any_region.hpp, "Checking a loop"), read from its rounded ends and bulge. It
// may leave the domain by a rounding where the exact circle touches the border,
// and by much more on the far side of a short piece.

constexpr double kMaxCoordinate = robust::kMaxCoordinate;

// True when the piece and its whole circle are within the domain, exactly.
bool withinDomain(const PolylineSegment& piece) {
    if (checkData(piece, 0)) {
        return false;
    }
    const CurveMeaning meaning = meaningOf(piece);
    const auto* arc = std::get_if<ArcMeaning>(&meaning.support);
    if (arc == nullptr) {
        return true;
    }
    const CircleSupport& circle = arc->circle;
    const Dyadic x = circle.centerX.abs();
    const Dyadic y = circle.centerY.abs();
    const Dyadic room =
        Dyadic(kMaxCoordinate) * circle.weight - (compare(x, y) == Sign::positive ? x : y);
    return room.sign() != Sign::negative &&
           compare(room * room, circle.radiusSquared) != Sign::negative;
}

// The sizes of the bulges whose whole circle is within the domain.
struct BulgeRange {
    double low = 0.0;
    double high = std::numeric_limits<double>::infinity();
};

// Restricts the range to the bulges whose circle does not pass one side of the
// domain. With u the direction of that side, n the unit vector from the chord
// to the arc, c the chord and P, Q the ends, the circle of bulge b > 0 reaches
//     (P + Q) . u / 2 + c / 4 ((1 - n . u) / b + (1 + n . u) b)
// along u. That is at most K between the two roots of
//     (c + t) b^2 - 2 W b + (c - t) = 0,  W = 2 K - (P + Q) . u,  t = c n . u,
// and (c + t) (c - t) = e^2, with e the component of the chord along u: so
// nothing below cancels. `along` is t, `across` |e|, `width` W. False when no
// bulge is left.
bool restrictRange(BulgeRange& range, double chord, double along, double across,
                   const Dyadic& width) {
    const double below = (width - Dyadic(across)).toDouble();
    const double above = (width + Dyadic(across)).toDouble();
    if (below < 0.0 || !(above > 0.0)) {
        return false;
    }
    const double sum = width.toDouble() + std::sqrt(below * above);
    const double larger = chord + std::fabs(along);
    const double smaller = across * across / larger;
    const bool towards = along > 0.0;
    range.low = std::max(range.low, (towards ? smaller : larger) / sum);
    const double leading = towards ? larger : smaller;
    if (leading > 0.0) {
        range.high = std::min(range.high, sum / leading);
    }
    return true;
}

// The piece with the nearest bulge that keeps its whole circle within the
// domain; nothing when there is none, or when the arc would move by more than
// kRelativePointError * K. It moves by the change of its sagitta,
// chord * bulge / 2.
std::optional<PolylineSegment> fittedBulge(const PolylineSegment& piece) {
    if (withinDomain(piece)) {
        return piece;
    }
    const double dx = piece.end.x - piece.start.x;
    const double dy = piece.end.y - piece.start.y;
    const double chord = std::sqrt(dx * dx + dy * dy);
    const double turn = std::copysign(1.0, piece.bulge);
    const Dyadic sumX = Dyadic(piece.start.x) + Dyadic(piece.end.x);
    const Dyadic sumY = Dyadic(piece.start.y) + Dyadic(piece.end.y);
    const Dyadic twice(2.0 * kMaxCoordinate);
    BulgeRange range;
    if (!restrictRange(range, chord, turn * dy, std::fabs(dx), twice - sumX) ||
        !restrictRange(range, chord, -turn * dy, std::fabs(dx), twice + sumX) ||
        !restrictRange(range, chord, -turn * dx, std::fabs(dy), twice - sumY) ||
        !restrictRange(range, chord, turn * dx, std::fabs(dy), twice + sumY)) {
        return std::nullopt;
    }
    // The bounds are rounded within a few units of 2^-53.
    range.low *= 1.0 + 0x1p-49;
    range.high *= 1.0 - 0x1p-49;
    if (!(range.low <= range.high)) {
        return std::nullopt;
    }
    const double size = std::fabs(piece.bulge);
    const double fitted = std::clamp(size, range.low, range.high);
    PolylineSegment result = piece;
    result.bulge = turn * fitted;
    if (0.5 * chord * std::fabs(fitted - size) > kRelativePointError * kMaxCoordinate ||
        !withinDomain(result)) {
        return std::nullopt;
    }
    return result;
}

// The circular piece to return: the one given almost always; near the border
// of the domain the same with another bulge or, when no bulge is enough, with
// its ends brought onto a circle smaller by at most kRelativePointError * K / 2.
// The ends then leave their vertices, and joints of the CurveLoop fill the gaps.
//
// The stretch turns by at most half a turn, but its rounded ends may turn by
// more: the piece is then half of the smaller circle. The end with the smaller
// error stays (`keepsStart` says which), and the other one goes opposite to it.
// With a and b the angles by which the end that stays and the other one pass
// their exact points, and t <= pi the exact turn, the rounded turn t + a + b is
// above pi, so 0 <= pi - t < a + b: the end that moves goes from b to
// pi - t - a, in [-a, b), no farther from its exact point than the larger of
// the two errors.
PolylineSegment fittedPiece(const PolylineSegment& piece, const FoundCircle& found,
                            bool keepsStart) {
    if (const auto fitted = fittedBulge(piece)) {
        return *fitted;
    }
    const Circle circle = roundedCircle(found.support);
    const Point2 centre = circle.center;
    const double fromX = piece.start.x - centre.x;
    const double fromY = piece.start.y - centre.y;
    const double toX = piece.end.x - centre.x;
    const double toY = piece.end.y - centre.y;
    const double cross = fromX * toY - fromY * toX;
    // The ends of a short stretch may be out of order by their errors as well,
    // but on the same side of the centre.
    const double dot = fromX * toX + fromY * toY;
    const bool aboveHalfTurn = dot < 0.0 && (found.counterclockwise ? cross < 0.0 : cross > 0.0);
    for (const double step : {0x1p-52, 0x1p-51, 0x1p-50, kRelativePointError / 2.0}) {
        const double radius = circle.radius - step * kMaxCoordinate;
        const auto inside = [&](Point2 point) {
            const double dx = point.x - centre.x;
            const double dy = point.y - centre.y;
            const double scale = radius / std::sqrt(dx * dx + dy * dy);
            return Point2{centre.x + scale * dx, centre.y + scale * dy};
        };
        const auto opposite = [&](Point2 point) {
            return Point2{centre.x - (point.x - centre.x), centre.y - (point.y - centre.y)};
        };
        Point2 start = inside(piece.start);
        Point2 end = inside(piece.end);
        double bulge = 0.0;
        if (aboveHalfTurn) {
            if (keepsStart) {
                end = opposite(start);
            } else {
                start = opposite(end);
            }
            bulge = found.counterclockwise ? 1.0 : -1.0;
        } else {
            bulge = arcBulge(start, end, centre, radius, found.counterclockwise);
        }
        if (const auto fitted = fittedBulge({start, end, bulge})) {
            return *fitted;
        }
    }
    return piece;
}

// The start of a piece, which fittedPiece() may have moved.
SequencePoint movedTo(SequencePoint start, Point2 point) {
    start.error += std::fabs(point.x - start.point.x) + std::fabs(point.y - start.point.y);
    start.point = point;
    return start;
}

class Assembly {
public:
    Assembly(std::span<const AnyCurve> curves, std::span<const FoundStretch> loop);

    [[nodiscard]] std::optional<BuiltAnyLoop> build();

private:
    [[nodiscard]] std::size_t size() const { return m_stretches.size(); }

    [[nodiscard]] const Stretch& at(std::size_t k) const { return m_stretches[k % size()]; }

    [[nodiscard]] const FoundVertex& vertex(std::size_t k) const { return at(k).found->start; }

    [[nodiscard]] Kind kindOf(const FoundStretch& stretch) const;
    [[nodiscard]] static LoopPieceOrigin originOf(const Stretch& stretch);
    [[nodiscard]] std::optional<BuiltAnyLoop> wholeCircle() const;
    [[nodiscard]] BuiltAnyLoop polyline() const;
    [[nodiscard]] std::size_t smallestSlot() const;
    [[nodiscard]] bool follows(const Stretch& a, const FoundPassage& p, const Stretch& b,
                               const FoundPassage& q) const;
    [[nodiscard]] double magnitudeOfUnit(const Unit& unit) const;
    [[nodiscard]] double deltaOf(const Unit& unit) const;
    void choosePassages();
    void makeUnits();
    void makePiece(Unit& unit) const;
    void makeEllipse(Unit& unit, const Ellipse& given) const;
    void makeSpline(Unit& unit, const Spline& given) const;
    [[nodiscard]] bool isShort(const Unit& unit) const;
    [[nodiscard]] bool isJoint(std::size_t firstUnit, std::size_t count) const;
    void keepChains();
    void list(const Unit& unit, std::vector<Listed>& listed) const;

    std::span<const AnyCurve> m_curves;
    // From the vertex of smallest place.
    std::vector<Stretch> m_stretches;
    std::vector<Unit> m_units;
};

Assembly::Assembly(std::span<const AnyCurve> curves, std::span<const FoundStretch> loop)
    : m_curves(curves) {
    assert(!loop.empty() && "a loop has at least one stretch");
    const auto smallest = std::min_element(
        loop.begin(), loop.end(),
        [](const FoundStretch& a, const FoundStretch& b) { return a.start.place < b.start.place; });
    const auto offset = static_cast<std::size_t>(smallest - loop.begin());
    m_stretches.reserve(loop.size());
    for (std::size_t k = 0; k < loop.size(); ++k) {
        const FoundStretch& found = loop[(offset + k) % loop.size()];
        assert((found.source == FoundSource::link) == found.passages.empty() &&
               "a link has no passage, any other stretch has one");
        m_stretches.push_back(Stretch{&found, kindOf(found), 0});
    }
}

Kind Assembly::kindOf(const FoundStretch& stretch) const {
    if (stretch.source != FoundSource::curve) {
        return Kind::connector;
    }
    if (std::holds_alternative<Ellipse>(m_curves[stretch.curve])) {
        return Kind::ellipse;
    }
    if (std::holds_alternative<Spline>(m_curves[stretch.curve])) {
        return Kind::spline;
    }
    return stretch.circle ? Kind::circular : Kind::straight;
}

LoopPieceOrigin Assembly::originOf(const Stretch& stretch) {
    const FoundStretch& found = *stretch.found;
    if (found.source == FoundSource::link) {
        return {LoopPieceSource::link, found.curve, found.otherCurve, false};
    }
    return {LoopPieceSource::curve, found.curve, found.curve, stretch.chosen().reversed};
}

// --- Loops without an ellipse or a spline ------------------------------------------

// A whole input circle, credited with every stretch of the loop.
std::optional<BuiltAnyLoop> Assembly::wholeCircle() const {
    const std::size_t index = at(0).found->curve;
    for (const Stretch& stretch : m_stretches) {
        if (stretch.kind != Kind::circular || stretch.found->curve != index) {
            return std::nullopt;
        }
    }
    Circle circle;
    if (const auto* given = std::get_if<Circle>(&m_curves[index])) {
        circle = *given;
    } else if (const auto* arc = std::get_if<Arc>(&m_curves[index])) {
        const CurveMeaning meaning = meaningOf(*arc);
        const auto* turning = std::get_if<ArcMeaning>(&meaning.support);
        if (turning == nullptr || turning->span != ArcSpan::whole) {
            return std::nullopt;
        }
        circle = Circle{arc->center, arc->radius};
    } else {
        return std::nullopt;
    }
    BuiltAnyLoop built;
    built.region.loop = circle;
    built.region.origins.push_back(originOf(at(0)));
    SequencePoint west;
    west.point = Point2{circle.center.x - circle.radius, circle.center.y};
    west.error = kRelativePointError * std::max(largestCoordinate(circle.center), circle.radius);
    ExactPoint exact;
    exact.rational =
        ExactVector{Dyadic(circle.center.x) - Dyadic(circle.radius), Dyadic(circle.center.y)};
    west.exact = std::move(exact);
    built.sequence.push_back(std::move(west));
    return built;
}

BuiltAnyLoop Assembly::polyline() const {
    BuiltAnyLoop built;
    std::vector<PolylineVertex> vertices;
    std::vector<LoopPieceOrigin>& origins = built.region.origins;
    std::vector<SequencePoint>& sequence = built.sequence;
    const std::size_t smallest = smallestSlot();
    std::ptrdiff_t start = 0;
    for (std::size_t k = 0; k < size(); ++k) {
        const Stretch& stretch = at(k);
        const FoundVertex& from = vertex(k);
        CircularParts parts;
        if (stretch.kind == Kind::circular && stretch.found->circle) {
            parts = circularParts(*stretch.found->circle, from, vertex(k + 1),
                                  stretch.found->aboveHalfTurn);
        }
        vertices.push_back({from.point, parts.firstBulge});
        origins.push_back(originOf(stretch));
        sequence.push_back(sequencePoint(from));
        if (parts.middle) {
            if (2 * k + 1 == smallest) {
                start = static_cast<std::ptrdiff_t>(vertices.size());
            }
            vertices.push_back({parts.middle->point, parts.secondBulge});
            origins.push_back(originOf(stretch));
            sequence.push_back(*parts.middle);
        }
    }
    std::rotate(vertices.begin(), vertices.begin() + start, vertices.end());
    std::rotate(origins.begin(), origins.begin() + start, origins.end());
    std::rotate(sequence.begin(), sequence.begin() + start, sequence.end());
    built.region.loop = Polyline{std::move(vertices), true};
    return built;
}

// The slot (see Listed) of the smallest vertex. The first stretch starts at the
// vertex of smallest place, so only the middles are compared.
std::size_t Assembly::smallestSlot() const {
    std::size_t slot = 0;
    SequencePoint best = sequencePoint(vertex(0));
    for (std::size_t k = 0; k < size(); ++k) {
        const FoundStretch& found = *at(k).found;
        if (at(k).kind != Kind::circular || !found.circle || !found.aboveHalfTurn) {
            continue;
        }
        CircularParts parts = circularParts(*found.circle, vertex(k), vertex(k + 1), true);
        if (parts.middle && compareSequencePoints(*parts.middle, best) == Sign::negative) {
            best = std::move(*parts.middle);
            slot = 2 * k + 1;
        }
    }
    return slot;
}

// --- Traversals and union --------------------------------------------------------

// True when passage q of stretch b goes on along the curve where passage p of
// the stretch a before it ends, in the same direction: at the same place, or
// where the spline leaves the vertex after resting there. The places grow
// along the spline, so a rest never joins the two sides of the seam.
bool Assembly::follows(const Stretch& a, const FoundPassage& p, const Stretch& b,
                       const FoundPassage& q) const {
    if (a.kind != b.kind || a.found->curve != b.found->curve || p.reversed != q.reversed) {
        return false;
    }
    if (a.kind == Kind::ellipse) {
        // The stretches share a vertex, and an ellipse passes there once.
        return true;
    }
    if (a.kind != Kind::spline) {
        return false;
    }
    const PassageEnd& arrival = p.reversed ? q.to : p.to;
    const PassageEnd& departure = p.reversed ? p.from : q.from;
    if (arrival.place >= departure.place) {
        return arrival.place == departure.place;
    }
    const auto& spline = std::get<Spline>(m_curves[a.found->curve]);
    return restsBetween(spline, parameterOf(spline, arrival.position),
                        parameterOf(spline, departure.position));
}

void Assembly::choosePassages() {
    const std::size_t count = size();
    // The passages of all the stretches are nodes, numbered one after the
    // other: offsets[k] is the first of stretch k.
    std::vector<std::size_t> offsets(count + 1, 0);
    bool choice = false;
    for (std::size_t k = 0; k < count; ++k) {
        const std::size_t passages = at(k).found->passages.size();
        offsets[k + 1] = offsets[k] + passages;
        choice = choice || passages > 1;
    }
    if (!choice) {
        return;
    }
    // The passage that goes on after each one: at most one, since a parameter,
    // or a rest of the spline, is the start of one passage only.
    const std::size_t nodes = offsets.back();
    std::vector<std::size_t> next(nodes, kNone);
    std::vector<bool> hasPrevious(nodes, false);
    for (std::size_t k = 0; k < count; ++k) {
        const std::size_t after = (k + 1) % count;
        const auto& passages = at(k).found->passages;
        const auto& following = at(after).found->passages;
        if (at(k).kind != Kind::spline) {
            continue;
        }
        for (std::size_t p = 0; p < passages.size(); ++p) {
            for (std::size_t q = 0; q < following.size(); ++q) {
                if (follows(at(k), passages[p], at(after), following[q])) {
                    next[offsets[k] + p] = offsets[after] + q;
                    hasPrevious[offsets[after] + q] = true;
                }
            }
        }
    }
    // The length of the chain of each passage. The places grow, or decrease,
    // along a chain, so it never closes on itself; it may turn around the loop
    // more than once, and one turn is all that a piece can hold.
    std::vector<std::size_t> length(nodes, 1);
    for (std::size_t node = 0; node < nodes; ++node) {
        if (hasPrevious[node]) {
            continue;
        }
        std::size_t links = 0;
        for (std::size_t n = node; n != kNone; n = next[n]) {
            ++links;
        }
        for (std::size_t n = node; n != kNone; n = next[n]) {
            length[n] = std::min(links, count);
        }
    }
    for (std::size_t k = 0; k < count; ++k) {
        const auto& passages = at(k).found->passages;
        std::size_t best = 0;
        for (std::size_t p = 1; p < passages.size(); ++p) {
            const std::size_t a = length[offsets[k] + p];
            const std::size_t b = length[offsets[k] + best];
            if (a > b || (a == b && passages[p].from.place < passages[best].from.place)) {
                best = p;
            }
        }
        m_stretches[k].passage = best;
    }
}

void Assembly::makeUnits() {
    const std::size_t count = size();
    // Whether stretch k goes on the one before.
    std::vector<bool> joined(count, false);
    for (std::size_t k = 0; k < count; ++k) {
        const Stretch& before = at(k + count - 1);
        const Stretch& here = at(k);
        joined[k] = here.kind != Kind::connector && before.kind != Kind::connector &&
                    follows(before, before.chosen(), here, here.chosen());
    }
    const auto begin = std::find(joined.begin(), joined.end(), false);
    if (begin == joined.end()) {
        // Only an ellipse: the places of a spline never close.
        Unit whole;
        whole.count = count;
        whole.wholeTurn = true;
        m_units.push_back(std::move(whole));
        return;
    }
    const auto start = static_cast<std::size_t>(begin - joined.begin());
    for (std::size_t n = 0; n < count; ++n) {
        const std::size_t k = (start + n) % count;
        if (joined[k]) {
            ++m_units.back().count;
            continue;
        }
        Unit unit;
        unit.first = k;
        m_units.push_back(std::move(unit));
    }
}

// --- Pieces ------------------------------------------------------------------------

// The largest magnitude of the curves of a unit.
double Assembly::magnitudeOfUnit(const Unit& unit) const {
    const FoundStretch& found = *at(unit.first).found;
    const double magnitude = anyMagnitude(m_curves[found.curve]);
    if (found.source != FoundSource::link) {
        return magnitude;
    }
    return std::max(magnitude, anyMagnitude(m_curves[found.otherCurve]));
}

double Assembly::deltaOf(const Unit& unit) const {
    return kRelativeSplineBand *
           std::max({magnitudeOfUnit(unit), largestCoordinate(vertex(unit.first).point),
                     largestCoordinate(vertex(unit.first + unit.count).point)});
}

void Assembly::makePiece(Unit& unit) const {
    const Stretch& first = at(unit.first);
    if (first.kind == Kind::connector) {
        return;
    }
    const AnyCurve& curve = m_curves[first.found->curve];
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        makeEllipse(unit, *ellipse);
    } else if (const auto* spline = std::get_if<Spline>(&curve)) {
        makeSpline(unit, *spline);
    } else {
        unit.listed = !isShort(unit);
    }
}

// A straight or circular stretch all of whose points are within delta of one
// of its ends. The point farthest from an end is the other end up to half a
// turn, and the point opposite to it on the circle above.
bool Assembly::isShort(const Unit& unit) const {
    const FoundStretch& found = *at(unit.first).found;
    const double delta = deltaOf(unit);
    if (found.circle && found.aboveHalfTurn) {
        const CircleSupport& circle = found.circle->support;
        const Dyadic reach = Dyadic(delta) * circle.weight;
        return compare(circle.radiusSquared.timesPowerOfTwo(2), reach * reach) != Sign::positive;
    }
    const FoundVertex& from = vertex(unit.first);
    const FoundVertex& to = vertex(unit.first + 1);
    return !farApart(from, to, delta) && withinOfPoint(exactForm(from), exactForm(to), delta);
}

void Assembly::makeEllipse(Unit& unit, const Ellipse& given) const {
    const bool reversed = at(unit.first).chosen().reversed;
    unit.piece = CurveLoopPiece{given, reversed};
    const auto checked = checkedEllipse(given, 0);
    assert(checked.hasValue() && "the curves of a loop are valid");
    if (!checked.hasValue()) {
        return;
    }
    const EllipseMeaning& meaning = checked.value();
    const bool wholeInput = meaning.unitArc.span == ArcSpan::whole;
    const auto parameterOf = [&](const AnyPosition& position) {
        if (position.location == Location::atStart) {
            return given.startParameter;
        }
        if (position.location == Location::atEnd) {
            return wholeInput ? given.startParameter : given.endParameter;
        }
        return position.parameter;
    };
    // The stretches of the unit in the direction of the ellipse, by their
    // number along the loop.
    const auto along = [&](std::size_t n) {
        return unit.first + (reversed ? unit.count - 1 - n : n);
    };
    const AnyPosition& from = at(along(0)).chosen().from.position;
    const AnyPosition& to = at(along(unit.count - 1)).chosen().to.position;
    const double delta = deltaOf(unit);

    if (unit.wholeTurn) {
        Ellipse whole = given;
        if (wholeInput) {
            SequencePoint start;
            start.exact = ellipsePoint(meaning.support, meaning.unitArc.startDirection);
            start.point = roundedPoint(*start.exact);
            start.error =
                kRelativePointError * std::max(anyMagnitude(given), largestCoordinate(start.point));
            unit.ownStart = std::move(start);
        } else {
            // An arc extended over its whole ellipse starts at the smallest
            // vertex; one whose two ends are a single vertex is the whole
            // curve, and starts there.
            whole.startParameter = parameterOf(from);
            whole.endParameter = whole.startParameter;
            for (std::size_t n = 0; n < unit.count; ++n) {
                const std::size_t next = along((n + 1) % unit.count);
                if (at(along(n)).chosen().to.position.location == Location::atEnd &&
                    at(next).chosen().from.position.location == Location::atStart) {
                    whole = given;
                    unit.ownStart = sequencePoint(vertex(reversed ? next + 1 : next));
                }
            }
        }
        const EllipseArc arc{whole.startParameter, whole.startParameter, kFullTurn};
        unit.listed = !arcWithin(given, arc, arc.from, delta);
        unit.piece.curve = whole;
        return;
    }

    EllipseArc arc{parameterOf(from), parameterOf(to), 0.0};
    for (std::size_t n = 0; n < unit.count; ++n) {
        const Stretch& stretch = at(along(n));
        arc.turn +=
            certainTurn(parameterOf(stretch.chosen().from.position),
                        parameterOf(stretch.chosen().to.position), stretch.found->aboveHalfTurn);
    }
    unit.listed = farApart(vertex(unit.first), vertex(unit.first + unit.count), delta) ||
                  !(arcWithin(given, arc, arc.from, delta) || arcWithin(given, arc, arc.to, delta));
    if (!wholeInput && from.location == Location::atStart && to.location == Location::atEnd) {
        return;
    }
    // Almost a whole turn, with the ends out of order by their rounding: the
    // same parameter twice is the whole ellipse.
    if (arc.turn > kThreeQuarterTurn && turnBetween(arc.from, arc.to) < kQuarterTurn) {
        arc.to = arc.from;
    }
    Ellipse piece = given;
    piece.startParameter = arc.from;
    piece.endParameter = arc.to;
    unit.piece.curve = piece;
}

void Assembly::makeSpline(Unit& unit, const Spline& given) const {
    const Stretch& first = at(unit.first);
    const Stretch& last = at(unit.first + unit.count - 1);
    const bool reversed = first.chosen().reversed;
    const AnyPosition& from = (reversed ? last : first).chosen().from.position;
    const AnyPosition& to = (reversed ? first : last).chosen().to.position;
    unit.piece = CurveLoopPiece{given, reversed};
    // Where the spline rests at an end of the data, the piece that leaves that
    // rest, or arrives at it, has that end.
    const double start = startParameter(given);
    const double end = endParameter(given);
    const bool fromStart =
        from.location == Location::atStart || restsBetween(given, start, from.parameter);
    const bool toEnd = to.location == Location::atEnd || restsBetween(given, to.parameter, end);
    if (!fromStart || !toEnd) {
        const double low = fromStart ? start : from.parameter;
        const double high = toEnd ? end : to.parameter;
        // Two places with one parameter: no double lies between them, and
        // part() would read the whole curve of a closed spline.
        if (!(low < high)) {
            return;
        }
        // The doubles of part() on the data, wherever its products with the
        // weights stay within the normal range.
        const int exponent = weightExponent(given);
        auto piece = part(scaledWeights(given, -exponent),
                          SplinePosition{fromStart ? Location::atStart : from.location, low},
                          SplinePosition{toEnd ? Location::atEnd : to.location, high});
        if (!piece.hasValue()) {
            // Within the useful interval and never through the seam, the only
            // diagnosis is that the stretch is exactly a point.
            assert(piece.diagnosis().code == DiagnosisCode::degenerateCurve);
            return;
        }
        unit.piece.curve = withWeightsOfData(std::move(piece).value(), exponent);
    }
    const double delta = deltaOf(unit);
    const FoundVertex& tail = vertex(unit.first);
    const FoundVertex& head = vertex(unit.first + unit.count);
    unit.listed = true;
    if (farApart(tail, head, delta)) {
        return;
    }
    if (const auto box = bounds(std::get<Spline>(unit.piece.curve)); box.hasValue()) {
        unit.listed = !boxWithin(box.value(), tail.point, delta) &&
                      !boxWithin(box.value(), head.point, delta);
    }
}

// --- Chains ------------------------------------------------------------------------

// True when the straight joint between the ends of a chain of units stands for
// it: every vertex between them is within the local delta of the joint. The
// distance from a segment is a convex function, so the vertices speak for every
// point of the links and extensions.
bool Assembly::isJoint(std::size_t firstUnit, std::size_t count) const {
    const auto unitAt = [&](std::size_t n) -> const Unit& {
        return m_units[(firstUnit + n) % m_units.size()];
    };
    const Unit& last = unitAt(count - 1);
    const FoundVertex& from = vertex(unitAt(0).first);
    const FoundVertex& to = vertex(last.first + last.count);
    double magnitude = largestCoordinate(to.point);
    for (std::size_t n = 0; n < count; ++n) {
        magnitude = std::max({magnitude, magnitudeOfUnit(unitAt(n)),
                              largestCoordinate(vertex(unitAt(n).first).point)});
    }
    const double delta = kRelativeSplineBand * magnitude;
    for (std::size_t n = 1; n < count; ++n) {
        if (!withinOfSegment(exactForm(vertex(unitAt(n).first)), exactForm(from), exactForm(to),
                             delta)) {
            return false;
        }
    }
    return true;
}

// Lists the links and the extensions of the chains that no joint stands for.
void Assembly::keepChains() {
    const std::size_t count = m_units.size();
    std::vector<bool> listed(count, false);
    for (std::size_t u = 0; u < count; ++u) {
        listed[u] = m_units[u].listed;
    }
    const auto keep = [&](std::size_t firstUnit, std::size_t length) {
        if (length == 0 || isJoint(firstUnit, length)) {
            return;
        }
        for (std::size_t n = 0; n < length; ++n) {
            Unit& unit = m_units[(firstUnit + n) % count];
            unit.listed = at(unit.first).kind == Kind::connector;
        }
    };
    const auto anchor = std::find(listed.begin(), listed.end(), true);
    if (anchor == listed.end()) {
        // No piece for a joint to lie between: the chain is the whole loop,
        // from its smallest vertex.
        keep(0, count);
        return;
    }
    const auto base = static_cast<std::size_t>(anchor - listed.begin());
    std::size_t length = 0;
    for (std::size_t n = 1; n <= count; ++n) {
        if (listed[(base + n) % count]) {
            keep(base + n - length, length);
            length = 0;
        } else {
            ++length;
        }
    }
}

void Assembly::list(const Unit& unit, std::vector<Listed>& listed) const {
    const Stretch& stretch = at(unit.first);
    const FoundVertex& from = vertex(unit.first);
    const FoundVertex& to = vertex(unit.first + unit.count);
    const LoopPieceOrigin origin = originOf(stretch);
    const std::size_t slot = 2 * unit.first;
    if (stretch.kind == Kind::ellipse || stretch.kind == Kind::spline) {
        listed.push_back(
            {slot, unit.piece, origin, unit.ownStart ? *unit.ownStart : sequencePoint(from)});
        return;
    }
    if (stretch.kind != Kind::circular || !stretch.found->circle) {
        listed.push_back(
            {slot, {Segment{from.point, to.point}, false}, origin, sequencePoint(from)});
        return;
    }
    const CircularParts parts =
        circularParts(*stretch.found->circle, from, to, stretch.found->aboveHalfTurn);
    const auto add = [&](std::size_t place, SequencePoint start, const SequencePoint& end,
                         double bulge) {
        const PolylineSegment piece{start.point, end.point, bulge};
        const bool keepsStart = start.error <= end.error;
        const PolylineSegment fitted = fittedPiece(piece, *stretch.found->circle, keepsStart);
        listed.push_back({place, {fitted, false}, origin, movedTo(std::move(start), fitted.start)});
    };
    const SequencePoint last = sequencePoint(to);
    add(slot, sequencePoint(from), parts.middle ? *parts.middle : last, parts.firstBulge);
    if (parts.middle) {
        add(slot + 1, *parts.middle, last, parts.secondBulge);
    }
}

std::optional<BuiltAnyLoop> Assembly::build() {
    const bool curved =
        std::any_of(m_stretches.begin(), m_stretches.end(), [](const Stretch& stretch) {
            return stretch.kind == Kind::ellipse || stretch.kind == Kind::spline ||
                   stretch.found->source == FoundSource::extension;
        });
    if (!curved) {
        auto circle = wholeCircle();
        if (circle) {
            return circle;
        }
        return polyline();
    }

    choosePassages();
    makeUnits();
    for (Unit& unit : m_units) {
        makePiece(unit);
    }
    keepChains();

    // The units are in the order of their first stretch, so the slots grow.
    std::vector<Listed> listed;
    for (const Unit& unit : m_units) {
        if (unit.listed) {
            list(unit, listed);
        }
    }
    if (listed.empty()) {
        return std::nullopt;
    }
    const std::size_t smallest = smallestSlot();
    const auto start = std::find_if(listed.begin(), listed.end(),
                                    [&](const Listed& piece) { return piece.slot >= smallest; });
    if (start != listed.end()) {
        std::rotate(listed.begin(), start, listed.end());
    }

    BuiltAnyLoop built;
    CurveLoop loop;
    for (Listed& piece : listed) {
        loop.pieces.push_back(std::move(piece.piece));
        built.region.origins.push_back(piece.origin);
        built.sequence.push_back(std::move(piece.start));
    }
    built.region.loop = std::move(loop);
    return built;
}

}  // namespace

Sign compareSequencePoints(const SequencePoint& a, const SequencePoint& b) {
    if (a.place && b.place) {
        if (*a.place == *b.place) {
            return Sign::zero;
        }
        return *a.place < *b.place ? Sign::negative : Sign::positive;
    }
    if (a.exact && b.exact) {
        const Sign x = compareX(*a.exact, *b.exact);
        return x != Sign::zero ? x : compareY(*a.exact, *b.exact);
    }
    Tower tower;
    const auto pa = inTower(tower, a);
    const auto pb = inTower(tower, b);
    if (pa && pb) {
        const Sign x =
            tower.sign(tower.product(pa->x, pb->weight) - tower.product(pb->x, pa->weight));
        if (x != Sign::zero) {
            return x;
        }
        return tower.sign(tower.product(pa->y, pb->weight) - tower.product(pb->y, pa->weight));
    }
    const double margin = a.error + b.error;
    const Sign x = roundedSign(a.point.x, b.point.x, margin);
    return x != Sign::zero ? x : roundedSign(a.point.y, b.point.y, margin);
}

Sign compareSequences(const BuiltAnyLoop& a, const BuiltAnyLoop& b) {
    const std::size_t count = std::min(a.sequence.size(), b.sequence.size());
    for (std::size_t k = 0; k < count; ++k) {
        const Sign order = compareSequencePoints(a.sequence[k], b.sequence[k]);
        if (order != Sign::zero) {
            return order;
        }
    }
    if (a.sequence.size() == b.sequence.size()) {
        return Sign::zero;
    }
    return a.sequence.size() < b.sequence.size() ? Sign::negative : Sign::positive;
}

AnyLoopBuilder::AnyLoopBuilder(std::span<const AnyCurve> curves) : m_curves(curves) {}

std::optional<BuiltAnyLoop> AnyLoopBuilder::build(std::span<const FoundStretch> loop) const {
    return Assembly(m_curves, loop).build();
}

}  // namespace solid_space::geom2d::detail

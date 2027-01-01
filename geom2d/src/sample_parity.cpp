// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The parity at a sample (sample_parity.hpp).
//
// Which sides matter. A side is skipped only when its box lies above, below or
// on the left of the sample, where the half-line does not go.
//
// The arcs beside a sample. Between two turns (loop_sides.hpp) the height of an
// arc run counterclockwise is monotone: it goes up on the right of the diameter
// through the lowest and the highest point of its carrier, and down on the
// left. At the height of the sample the carrier has a point on each side of
// the diameter. A sample inside the carrier has the right one on its right and
// the left one on its left; one outside has both on its right when it lies on
// the left of the diameter, and neither otherwise. A sample on the carrier but
// not on the arc is one of the two points, and the arc passes through the
// other, if through any.

#include "sample_parity.hpp"

#include "ellipse_meaning.hpp"
#include "exact/quadratic.hpp"
#include "positions.hpp"
#include "spline_meaning.hpp"
#include "spline_over_line.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using HeldSpline = std::shared_ptr<const SplineMeaning>;

// Around a sample, a stretch of a spline smaller than kNearFraction * delta is
// not divided further.
constexpr double kNearFraction = 0.125;
// The same for data near zero, where delta is no longer a normal double.
constexpr double kLeastStretch = 0x1p-1000;
// A sample on a spline counts with the points within kGrowth * delta of it.
constexpr double kGrowth = 0.25;
// The first precision of the point chosen between two bounds.
constexpr std::int64_t kFirstBits = 60;

const Dyadic kOne{1.0};

Dyadic dot(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.x) + (a.y * b.y);
}

Dyadic cross(const ExactVector& a, const ExactVector& b) {
    return (a.x * b.y) - (a.y * b.x);
}

ExactVector scaled(const ExactVector& a, const Dyadic& factor) {
    return {a.x * factor, a.y * factor};
}

ExactVector plus(const ExactVector& a, const ExactVector& b) {
    return {a.x + b.x, a.y + b.y};
}

ExactVector minus(const ExactVector& a, const ExactVector& b) {
    return {a.x - b.x, a.y - b.y};
}

ExactVector alongOf(const LineMeaning& line) {
    return minus(exactVector(line.end), exactVector(line.start));
}

bool opposite(Sign a, Sign b) {
    return a != Sign::zero && b != Sign::zero && a != b;
}

bool splittable(double lower, double upper) {
    const double middle = lower + (0.5 * (upper - lower));
    return lower < middle && middle < upper;
}

// The whole ellipse, for meetEllipseLine().
EllipseMeaning wholeEllipse(const EllipseSupport& support) {
    const ExactVector start{kOne, Dyadic()};
    return {support,
            {CircleSupport{{}, {}, kOne, kOne}, Turn::counterclockwise, ArcSpan::whole, start,
             start, TurnSector::zero}};
}

// --- The sample -----------------------------------------------------------------

// What a leg does to the parity of a sample.
enum class Passage : std::uint8_t {
    even,
    odd,
    on,
    near,
};

Passage passageOf(bool odd) {
    return odd ? Passage::odd : Passage::even;
}

// A sample: a point, a box that contains it, and whether the box stands for the
// sample (every point of it) or only bounds the point.
struct Sample {
    const ExactPoint& point;
    Box around;
    bool grown = false;

    // True when the point lies above the sample, as the half-line sees it.
    [[nodiscard]] bool below(const ExactPoint& other) const {
        return compareY(other, point) == Sign::positive;
    }

    // True when nothing in the box can lie on the half-line or on the sample.
    [[nodiscard]] bool misses(const Box& box) const {
        return box.maxY < around.minY || box.minY > around.maxY || box.maxX < around.minX;
    }

    // True when the box lies on the right of the sample: only the heights of
    // the two ends of a path in it matter.
    [[nodiscard]] bool leftOf(const Box& box) const { return box.minX > around.maxX; }

    [[nodiscard]] bool touches(const Box& box) const { return !misses(box) && !leftOf(box); }
};

// Counterclockwise.
std::array<Point2, 4> cornersOf(const Box& box) {
    return {
        {{box.minX, box.minY}, {box.maxX, box.minY}, {box.maxX, box.maxY}, {box.minX, box.maxY}}};
}

// The centre of a circle or an ellipse.
ExactPoint centreOfCarrier(const SideCarrier& carrier) {
    ExactPoint centre;
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        centre.rational = {circle->centerX, circle->centerY};
        centre.weight = circle->weight;
    } else {
        centre.rational = std::get<EllipseSupport>(carrier).center;
    }
    return centre;
}

Passage passGap(const Sample& sample, const Box& box, const ExactPoint& a, const ExactPoint& b) {
    if (sample.misses(box)) {
        return Passage::even;
    }
    if (sample.leftOf(box)) {
        return passageOf(sample.below(a) != sample.below(b));
    }
    return Passage::near;
}

// The sample is known to touch the box of the side, here and below.
Passage passLine(const Sample& sample, const LineMeaning& line, const LoopSide& side) {
    if (sample.grown && !isApart(line, sample.around)) {
        return Passage::near;
    }
    const auto place = lineSign(line, sample.point);
    if (place == Sign::zero &&
        !opposite(compareX(side.first, sample.point), compareX(sample.point, side.second)) &&
        !opposite(compareY(side.first, sample.point), compareY(sample.point, side.second))) {
        return Passage::on;
    }
    const bool up = sample.below(side.second);
    if (sample.below(side.first) == up) {
        return Passage::even;
    }
    return passageOf(place == (up ? Sign::positive : Sign::negative));
}

bool within(const Box& box, const ExactPoint& point) {
    const auto low = exactPoint({box.minX, box.minY});
    const auto high = exactPoint({box.maxX, box.maxY});
    return compareX(point, low) != Sign::negative && compareY(point, low) != Sign::negative &&
           compareX(point, high) != Sign::positive && compareY(point, high) != Sign::positive;
}

// True when an arc has a point in the box of the sample: one of its ends is
// there, or it crosses an edge of the box. Exact.
bool meetsArc(const Sample& sample, const LoopSide& side) {
    if (within(sample.around, side.first)) {
        return true;
    }
    const auto corners = cornersOf(sample.around);
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const LineMeaning edge{corners.at(i), corners.at((i + 1) % corners.size())};
        if (edge.start.x == edge.end.x && edge.start.y == edge.end.y) {
            continue;
        }
        const auto meets = [&](const ExactPoint& point) {
            return within(sample.around, point) && spotOnArc(side, point) != SideSpot::off;
        };
        if (const auto* circle = std::get_if<CircleSupport>(&side.carrier)) {
            const auto meeting = meet(Carrier{edge}, Carrier{*circle});
            if (std::ranges::any_of(meeting.found(),
                                    [&](const auto& found) { return meets(found.point); })) {
                return true;
            }
        } else {
            const auto meeting =
                meetEllipseLine(wholeEllipse(std::get<EllipseSupport>(side.carrier)), edge);
            if (std::ranges::any_of(meeting.found(),
                                    [&](const auto& found) { return meets(found.point); })) {
                return true;
            }
        }
    }
    return false;
}

// Negative inside the carrier, zero on it, positive outside.
Sign outsideSign(const SideCarrier& carrier, const ExactPoint& point) {
    if (const auto* circle = std::get_if<CircleSupport>(&carrier)) {
        return circleSign(*circle, point);
    }
    return ellipseSign(std::get<EllipseSupport>(carrier), point);
}

// True on the left of the diameter through the lowest and the highest point of
// the carrier: F(major.y, minor.y) is the direction of the highest one.
bool leftOfDiameter(const SideCarrier& carrier, const ExactPoint& point) {
    if (std::holds_alternative<CircleSupport>(carrier)) {
        return compareX(point, centreOfCarrier(carrier)) == Sign::negative;
    }
    const auto& ellipse = std::get<EllipseSupport>(carrier);
    const auto up =
        plus(scaled(ellipse.major, ellipse.major.y), scaled(ellipse.minor, ellipse.minor.y));
    const auto offset = minus(point.rational, scaled(ellipse.center, point.weight));
    return exact::signOf(cross(up, offset), cross(up, point.radical), point.radicand) ==
           Sign::positive;
}

Passage passArc(const Sample& sample, const LoopSide& side) {
    if (sample.grown && meetsArc(sample, side)) {
        return Passage::near;
    }
    const auto place = outsideSign(side.carrier, sample.point);
    if (place == Sign::zero && spotOnArc(side, sample.point) != SideSpot::off) {
        return Passage::on;
    }
    const bool left = leftOfDiameter(side.carrier, sample.point);
    const bool rightHalf = place == Sign::negative || left;
    const bool leftHalf = place == Sign::positive && left;
    std::vector<const ExactPoint*> nodes;
    if (side.whole) {
        nodes = {&side.turns.front(), &side.turns.back(), &side.turns.front()};
    } else {
        nodes.push_back(&side.first);
        for (const auto& turn : side.turns) {
            nodes.push_back(&turn);
        }
        nodes.push_back(&side.second);
    }
    bool odd = false;
    bool from = sample.below(*nodes.front());
    for (std::size_t i = 1; i < nodes.size(); ++i) {
        const bool to = sample.below(*nodes[i]);
        if (from != to && (to ? rightHalf : leftHalf)) {
            odd = !odd;
        }
        from = to;
    }
    return passageOf(odd);
}

Passage passSpline(const Sample& sample, const SplineMeaning& spline,
                   std::span<const SplineArc> arcs) {
    const double magnitude =
        std::max({spline.magnitude, std::fabs(sample.around.minX), std::fabs(sample.around.maxX),
                  std::fabs(sample.around.minY), std::fabs(sample.around.maxY)});
    const double least = std::max(kNearFraction * kRelativeSplineBand * magnitude, kLeastStretch);
    bool odd = false;
    // The stretches still to be divided, each by its exact control points: the
    // halves shrink to a point whatever the knots, so the division ends.
    std::vector<std::vector<ExactControl>> pending;
    // False when the stretch in the box is too small to be divided.
    const auto pass = [&](const std::vector<ExactControl>& controls, const Box& box) {
        if (sample.misses(box)) {
            return true;
        }
        if (sample.leftOf(box)) {
            odd = odd != (sample.below(pointOf(controls.front())) !=
                          sample.below(pointOf(controls.back())));
            return true;
        }
        if (std::max(box.maxX - box.minX, box.maxY - box.minY) <= least) {
            return false;
        }
        pending.push_back(controls);
        return true;
    };
    for (const auto& arc : arcs) {
        if (!pass(arc.controls, arc.box)) {
            return Passage::near;
        }
        while (!pending.empty()) {
            const auto halves = halvesOf(std::move(pending.back()));
            pending.pop_back();
            for (const auto& half : halves) {
                if (!pass(half, boxOfControls(half))) {
                    return Passage::near;
                }
            }
        }
    }
    return passageOf(odd);
}

Passage passSide(const Sample& sample, const LoopSides& loop, const LoopSide& side,
                 std::span<const SplineArc> arcs) {
    const auto& firstVertex = loop.vertices[side.firstVertex()].point;
    const auto& secondVertex = loop.vertices[side.secondVertex()].point;
    if (sample.leftOf(side.box)) {
        return passageOf(sample.below(firstVertex) != sample.below(secondVertex));
    }
    Passage result = Passage::even;
    if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
        result = passLine(sample, *line, side);
    } else if (const auto* spline = std::get_if<HeldSpline>(&side.carrier)) {
        result = passSpline(sample, **spline, arcs);
    } else {
        result = passArc(sample, side);
    }
    const auto join = [&result](Passage gap) {
        if (result == Passage::on || gap == Passage::even) {
            return;
        }
        if (gap == Passage::near || result == Passage::near) {
            result = Passage::near;
            return;
        }
        result = passageOf(result == Passage::even);
    };
    if (side.firstGap) {
        join(passGap(sample, *side.firstGap, firstVertex, side.first));
    }
    if (side.secondGap) {
        join(passGap(sample, *side.secondGap, secondVertex, side.second));
    }
    return result;
}

// --- A point strictly between two bounds -----------------------------------------

// The number (rational + radical sqrt(radicand)) / weight along a line, a
// distance from its start times the length of its vector.
struct LineNumber {
    Dyadic rational;
    Dyadic radical;
    Dyadic radicand;
    Dyadic weight = Dyadic(1.0);
};

Sign compareNumbers(const LineNumber& a, const LineNumber& b) {
    return exact::signOf(exact::QuadraticNumber{(a.rational * b.weight) - (b.rational * a.weight),
                                                a.radical * b.weight, a.radicand},
                         exact::QuadraticNumber{-(b.radical * a.weight), Dyadic(), a.radicand},
                         b.radicand);
}

class LineChooser {
public:
    using Bound = LineNumber;

    explicit LineChooser(const LineMeaning& line)
        : m_start(exactVector(line.start)), m_along(alongOf(line)) {}

    // Two numbers, in order, with the bound between them: the ends of the
    // stretch of the line in a box, or the point itself.
    struct Range {
        Bound low;
        Bound high;
    };

    // Nothing when the line does not meet the box, against what a bound is.
    [[nodiscard]] std::optional<Range> rangeOf(const CurveBound& bound) const {
        const auto* box = std::get_if<Box>(&bound);
        if (box == nullptr) {
            const auto& point = std::get<ExactPoint>(bound);
            const Bound number{dot(minus(point.rational, scaled(m_start, point.weight)), m_along),
                               dot(point.radical, m_along), point.radicand, point.weight};
            return Range{number, number};
        }
        std::optional<Range> range;
        if (!clip(range, m_start.x, m_along.x, box->minX, box->maxX) ||
            !clip(range, m_start.y, m_along.y, box->minY, box->maxY)) {
            return std::nullopt;
        }
        return range;
    }

    // The two numbers between two bounds, nothing when they may be the same.
    [[nodiscard]] static std::optional<std::pair<Bound, Bound>> gapOf(const Range& a,
                                                                      const Range& b) {
        if (compareNumbers(a.high, b.low) == Sign::negative) {
            return std::pair{a.high, b.low};
        }
        if (compareNumbers(b.high, a.low) == Sign::negative) {
            return std::pair{a.low, b.high};
        }
        return std::nullopt;
    }

    // The middle of two approximations, as fine as it takes for it to lie
    // strictly between the exact numbers.
    [[nodiscard]] static std::optional<Bound> between(const Bound& a, const Bound& b) {
        const auto order = compareNumbers(a, b);
        if (order == Sign::zero) {
            return std::nullopt;
        }
        for (std::int64_t bits = kFirstBits;; bits *= 2) {
            Bound middle;
            middle.rational = (near(a, bits) * b.weight) + (near(b, bits) * a.weight);
            middle.weight = (a.weight * b.weight).timesPowerOfTwo(1);
            if (compareNumbers(a, middle) == order && compareNumbers(middle, b) == order) {
                return middle;
            }
        }
    }

    [[nodiscard]] ExactPoint pointAt(const Bound& bound) const {
        const auto weight = bound.weight * dot(m_along, m_along);
        ExactPoint point;
        point.rational = plus(scaled(m_start, weight), scaled(m_along, bound.rational));
        point.weight = weight;
        return point;
    }

private:
    // Keeps of the range the numbers with least <= start + number along / |U|^2
    // <= most, for one coordinate. False when none is left.
    [[nodiscard]] bool clip(std::optional<Range>& range, const Dyadic& start, const Dyadic& along,
                            double least, double most) const {
        if (along.isZero()) {
            return compare(Dyadic(least), start) != Sign::positive &&
                   compare(start, Dyadic(most)) != Sign::positive;
        }
        const bool rising = along.sign() == Sign::positive;
        const auto length = dot(m_along, m_along);
        const auto numberAt = [&](double value) {
            const auto number = (Dyadic(value) - start) * length;
            return Bound{rising ? number : -number, {}, {}, along.abs()};
        };
        Range next{numberAt(rising ? least : most), numberAt(rising ? most : least)};
        if (range) {
            if (compareNumbers(next.low, range->low) == Sign::negative) {
                next.low = range->low;
            }
            if (compareNumbers(next.high, range->high) == Sign::positive) {
                next.high = range->high;
            }
        }
        range = next;
        return compareNumbers(next.low, next.high) != Sign::positive;
    }

    static Dyadic near(const Bound& bound, std::int64_t bits) {
        return bound.radicand.isZero()
                   ? bound.rational
                   : bound.rational + (bound.radical * floorSqrt(bound.radicand, bits));
    }

    ExactVector m_start;
    ExactVector m_along;
};

class ArcChooser {
public:
    using Bound = std::variant<ExactVector, RadicalVector, RootVector>;

    explicit ArcChooser(const SideCarrier& carrier) : m_carrier(carrier) {}

    // Two directions, less than half a turn apart counterclockwise, with the
    // one of the bound between them: the directions between which the box is
    // seen from the centre, those of two of its corners, or the one of the
    // point itself.
    struct Range {
        Bound low;
        Bound high;
        bool wide = false;
    };

    // Nothing for a box that holds the centre.
    [[nodiscard]] std::optional<Range> rangeOf(const CurveBound& bound) const {
        if (const auto* root = std::get_if<EllipseParameter>(&bound)) {
            const Bound direction = directionOf(m_carrier, *root);
            return Range{direction, direction};
        }
        const auto* box = std::get_if<Box>(&bound);
        if (box == nullptr) {
            const Bound direction = directionOf(m_carrier, std::get<ExactPoint>(bound));
            return Range{direction, direction};
        }
        if (within(*box, centreOfCarrier(m_carrier))) {
            return std::nullopt;
        }
        // The box is convex, so its directions span less than half a turn, and
        // the sign of the cross product orders them.
        const auto corners = cornersOf(*box);
        auto low = directionOf(m_carrier, exactPoint(corners.front())).rational;
        auto high = low;
        for (const auto& corner : corners) {
            const auto direction = directionOf(m_carrier, exactPoint(corner)).rational;
            if (crossSign(direction, low) == Sign::positive) {
                low = direction;
            }
            if (crossSign(high, direction) == Sign::positive) {
                high = direction;
            }
        }
        return Range{low, high, true};
    }

    // True when two bounds may be the same point: of two ranges of less than
    // half a turn that meet, one holds an end of the other.
    [[nodiscard]] static bool mayMeet(const Range& a, const Range& b) {
        return holds(a, b.low) || holds(a, b.high) || holds(b, a.low) || holds(b, a.high);
    }

    // A direction strictly inside the turn from a to b, or nothing when one of
    // them is dyadic and the other is the same direction. Near the middle of it
    // lie the sum of the two
    // unit vectors, for less than half a turn, its opposite for more, and the
    // left of a about half a turn. A candidate d is accepted when, from d, b
    // comes in a sector before the one of a, which is exact; the middle always
    // passes, so a fine enough approximation of it does.
    [[nodiscard]] static std::optional<Bound> between(const Bound& a, const Bound& b) {
        if (isSame(a, b) || isSame(b, a)) {
            return std::nullopt;
        }
        for (std::int64_t bits = kFirstBits;; bits *= 2) {
            const auto near = nearOf(a, bits);
            const auto far = nearOf(b, bits);
            const Point2 nearUnit = unitOf(near);
            const Point2 farUnit = unitOf(far);
            const auto sum = plus(unitScaled(near), unitScaled(far));
            const ExactVector left{-near.y, near.x};
            const bool wide = (nearUnit.x * farUnit.x) + (nearUnit.y * farUnit.y) < -0.5;
            const auto back = scaled(sum, -kOne);
            const std::array candidates =
                wide ? std::array{left, sum, back} : std::array{sum, back, left};
            for (const auto& candidate : candidates) {
                if (candidate.x.isZero() && candidate.y.isZero()) {
                    continue;
                }
                const auto rounded = exactVector(unitOf(candidate));
                for (const auto& direction : {rounded, candidate}) {
                    if (accepts(direction, a, b)) {
                        return direction;
                    }
                }
            }
        }
    }

    // About half a turn away from a, so never the same direction.
    [[nodiscard]] static Bound opposite(const Bound& a) {
        return scaled(nearOf(a, kFirstBits), -kOne);
    }

    [[nodiscard]] ExactPoint pointAt(const Bound& bound) const {
        return pointInDirection(m_carrier, std::get<ExactVector>(bound));
    }

private:
    // Only the range of a box can hold more than its bound.
    static bool holds(const Range& range, const Bound& bound) {
        if (!range.wide) {
            return false;
        }
        const auto fromLow = sectorFrom(std::get<ExactVector>(range.low), bound);
        const auto fromHigh = sectorFrom(std::get<ExactVector>(range.high), bound);
        return fromLow < TurnSector::half &&
               (fromHigh == TurnSector::zero || fromHigh > TurnSector::half);
    }

    static ExactVector nearOf(const Bound& bound, std::int64_t bits) {
        if (const auto* direction = std::get_if<ExactVector>(&bound)) {
            return *direction;
        }
        if (const auto* direction = std::get_if<RadicalVector>(&bound)) {
            return approximated(*direction, bits);
        }
        return approximated(std::get<RootVector>(bound), bits);
    }

    // The vector over its largest coordinate, in doubles, and then over its
    // length: a unit vector within a few roundings.
    static Point2 unitOf(const ExactVector& vector) {
        const auto x = vector.x.abs();
        const auto y = vector.y.abs();
        const auto largest = compare(x, y) == Sign::negative ? y : x;
        const Point2 inBox{quotientToDouble(vector.x, largest),
                           quotientToDouble(vector.y, largest)};
        const double length = std::sqrt((inBox.x * inBox.x) + (inBox.y * inBox.y));
        return {inBox.x / length, inBox.y / length};
    }

    // The exact vector over a double near its length: the same direction,
    // with a length close to one.
    static ExactVector unitScaled(const ExactVector& vector) {
        const Point2 unit = unitOf(vector);
        const bool useX = std::fabs(unit.x) >= std::fabs(unit.y);
        const auto& large = useX ? vector.x : vector.y;
        const double factor = quotientToDouble(Dyadic(useX ? unit.x : unit.y), large);
        return scaled(vector, Dyadic(factor));
    }

    static TurnSector sectorFrom(const ExactVector& reference, const Bound& bound) {
        if (const auto* direction = std::get_if<ExactVector>(&bound)) {
            return sectorOf(crossSign(reference, *direction), dotSign(reference, *direction));
        }
        if (const auto* direction = std::get_if<RadicalVector>(&bound)) {
            return sectorOf(
                exact::signOf(cross(reference, direction->rational),
                              cross(reference, direction->radical), direction->radicand),
                exact::signOf(dot(reference, direction->rational),
                              dot(reference, direction->radical), direction->radicand));
        }
        const auto& direction = std::get<RootVector>(bound);
        return sectorOf(exact::signAt((reference.x * direction.y) - (reference.y * direction.x),
                                      direction.root),
                        exact::signAt((reference.x * direction.x) + (reference.y * direction.y),
                                      direction.root));
    }

    // Whether a is dyadic and b is the same direction.
    static bool isSame(const Bound& a, const Bound& b) {
        const auto* direction = std::get_if<ExactVector>(&a);
        if (const auto* radical = std::get_if<RadicalVector>(&a);
            radical != nullptr && radical->radicand.isZero()) {
            direction = &radical->rational;
        }
        return direction != nullptr && sectorFrom(*direction, b) == TurnSector::zero;
    }

    static bool accepts(const ExactVector& direction, const Bound& a, const Bound& b) {
        const auto toA = sectorFrom(direction, a);
        const auto toB = sectorFrom(direction, b);
        return toB != TurnSector::zero && toB < toA;
    }

    const SideCarrier& m_carrier;
};

// A parameter of a spline counted from the start of a part, through the start
// of a closed spline.
class SplineChooser {
public:
    using Bound = double;

    explicit SplineChooser(const SplineMeaning& spline) : m_spline(spline) {}

    [[nodiscard]] static std::optional<Bound> between(Bound a, Bound b) {
        if (!splittable(a, b)) {
            return std::nullopt;
        }
        return a + (0.5 * (b - a));
    }

    [[nodiscard]] double parameterAt(Bound bound) const {
        return bound <= m_spline.last ? bound
                                      : std::clamp(m_spline.first + (bound - m_spline.last),
                                                   m_spline.first, m_spline.last);
    }

    [[nodiscard]] ExactPoint pointAt(Bound bound) const {
        return exactPointAt(m_spline, parameterAt(bound));
    }

private:
    const SplineMeaning& m_spline;
};

template <typename Chooser>
using Gaps = std::vector<std::pair<typename Chooser::Bound, typename Chooser::Bound>>;

// The answers at the points between pairs of bounds: the middle of each pair,
// then the middles of the two halves, and so on. The first certain one, or the
// first of all.
template <typename Chooser, typename Ask>
SampleAnswer firstCertain(const Chooser& chooser, Gaps<Chooser> gaps, Ask ask) {
    std::optional<SampleAnswer> uncertain;
    for (std::size_t i = 0; i < kPartSamples && i < gaps.size(); ++i) {
        const auto middle = chooser.between(gaps[i].first, gaps[i].second);
        if (!middle) {
            continue;
        }
        const SampleAnswer answer = ask(chooser.pointAt(*middle));
        if (answer.state == SampleState::outside || answer.state == SampleState::inside) {
            return answer;
        }
        if (!uncertain) {
            uncertain = answer;
        }
        if (gaps.size() < kPartSamples) {
            const auto gap = gaps[i];
            gaps.emplace_back(gap.first, *middle);
            gaps.emplace_back(*middle, gap.second);
        }
    }
    return uncertain.value_or(SampleAnswer{SampleState::near, std::nullopt});
}

SampleAnswer sampled(const SideRegion& region, const ExactPoint& point, const Box& around,
                     bool grown) {
    const Sample asked{point, around, grown};
    bool odd = false;
    std::optional<SideRef> on;
    std::optional<SideRef> near;
    region.visit([&asked](const Box& box) { return !asked.misses(box); },
                 [&](SideRef ref, std::span<const SplineArc> arcs) {
                     const auto& loop = region.loops()[ref.loop];
                     switch (passSide(asked, loop, loop.sides[ref.side], arcs)) {
                         case Passage::even:
                             break;
                         case Passage::odd:
                             odd = !odd;
                             break;
                         case Passage::on:
                             on = on.value_or(ref);
                             break;
                         case Passage::near:
                             near = near.value_or(ref);
                             break;
                     }
                 });
    if (on) {
        return {SampleState::on, on};
    }
    if (near) {
        return {SampleState::near, near};
    }
    return {odd ? SampleState::inside : SampleState::outside, std::nullopt};
}

}  // namespace

SampleAnswer sampleAt(const SideRegion& region, Point2 point) {
    return sampled(region, exactPoint(point), Box{point.x, point.y, point.x, point.y}, false);
}

SampleAnswer sampleAt(const SideRegion& region, const ExactPoint& point) {
    return sampled(region, point, boxOfPoint(point), false);
}

SampleAnswer sampleAt(const SideRegion& region, const LoopVertex& vertex) {
    if (!vertex.box) {
        return sampleAt(region, vertex.point);
    }
    return sampled(region, vertex.point, boxHull(*vertex.box, boxOfPoint(vertex.point)), true);
}

SampleAnswer samplePart(const SideRegion& region, const OpenPart& part) {
    const CurveBound& from = part.backward && !part.wholeTurn ? part.to : part.from;
    const CurveBound& to = part.backward || part.wholeTurn ? part.from : part.to;
    const SampleAnswer unknown{SampleState::near, std::nullopt};
    if (const auto* held = std::get_if<HeldSpline>(&part.carrier)) {
        const auto& spline = **held;
        const auto& before = std::get<SplineParameter>(from);
        const auto& after = std::get<SplineParameter>(to);
        const bool shared = before.lower <= after.upper && after.lower <= before.upper;
        double end = after.lower;
        if (part.wholeTurn || after.upper < before.lower) {
            // Through the start of a closed spline.
            if (!spline.closed) {
                return unknown;
            }
            end = spline.last + (after.lower - spline.first);
        } else if (shared) {
            return unknown;
        }
        const double reach = kGrowth * kRelativeSplineBand * spline.magnitude;
        const auto ask = [&](const ExactPoint& point) {
            const auto box = boxOfPoint(point);
            return sampled(
                region, point,
                Box{box.minX - reach, box.minY - reach, box.maxX + reach, box.maxY + reach}, true);
        };
        return firstCertain(SplineChooser(spline), {{before.upper, end}}, ask);
    }
    const auto ask = [&](const ExactPoint& point) {
        return sampleAt(region, point);
    };
    if (const auto* line = std::get_if<LineMeaning>(&part.carrier)) {
        const LineChooser chooser(*line);
        const auto first = chooser.rangeOf(from);
        const auto second = chooser.rangeOf(to);
        if (!first || !second) {
            return unknown;
        }
        const auto gap = LineChooser::gapOf(*first, *second);
        return gap ? firstCertain(chooser, {*gap}, ask) : unknown;
    }
    const ArcChooser chooser(part.carrier);
    const auto first = chooser.rangeOf(from);
    if (!first) {
        return unknown;
    }
    if (part.wholeTurn) {
        // Out of the range, which is less than half a turn.
        const auto opposite = ArcChooser::opposite(first->high);
        return firstCertain(chooser, {{first->high, opposite}, {opposite, first->low}}, ask);
    }
    const auto second = chooser.rangeOf(to);
    if (!second || ArcChooser::mayMeet(*first, *second)) {
        return unknown;
    }
    return firstCertain(chooser, {{first->high, second->low}}, ask);
}

}  // namespace solid_space::geom2d::detail

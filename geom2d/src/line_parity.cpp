// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The parity along a straight host (line_parity.hpp).
//
// Which sides matter. A side is skipped only when its box lies strictly on one
// side of the line (isApart()): all its nodes have one sign and it has no zero.
//
// The crossings of a circle or an ellipse. Let the line enter the disc at X0
// and leave it at X1. Counterclockwise, the curve passes from the left of the
// line to its right at X0 and back at X1 (on the unit circle and the x axis,
// X0 = (-1, 0) and X1 = (1, 0); an affine map with a positive determinant keeps
// this). So at an end of the stretch that is X0 or X1 the sign of the height
// next to it is known, and a stretch that touches the line lies on the side of
// its centre.
//
// The crossing of a gap. Between P1 = p / v and P2 = (q + r sqrt(d)) / w, with
// heights H1 / v and (a + b sqrt(d)) / w of opposite signs, the point of height
// zero is (P1 h2 - P2 h1) / (h2 - h1), that is
//     ((p a - q H1) + (p b - r H1) sqrt(d)) / ((v a - w H1) + v b sqrt(d)),
// and the root leaves the denominator by its conjugate.
//
// Crossings that may be the same (LineWalk::settle()). Each crossing has a reach
// along the line, and two may be the same one when the intervals of their
// reaches overlap. The reach of a crossing of a spline of magnitude M is its
// error, kCrossingError M, plus kLeftOut M: a spline may leave out an even
// number of crossings that lie within 2 kLeftOut M of each other, which another
// writing of the same spline gives. A node of height zero inside a spline is
// exact, and its reach is kLeftOut M alone. Any other crossing has reach zero:
// two of these are never the same one, unless they are the same point.
// - Two writings of the same points give the same crossings but for those left
//   out, so the crossings of two loops that are the same set of points can all
//   be taken two by two with overlapping intervals.
// - The pairs are then chosen so that they are as many as possible: each time
//   the interval I that ends first, with the one that ends first among those
//   that overlap it. The intervals that overlap I all contain its end, so the
//   one that ends first, J, overlaps no other interval that the rest of them do
//   not overlap as well: some largest choice contains the pair of I and J. So
//   when all can be paired, all are, and nothing is left of the two loops.
// - Both crossings of a pair leave the parity. A rounded one goes to the place
//   of the one with the smaller reach: at most its own error, the two reaches
//   and the rounding of the places away from the exact crossing,
//     (1.25 + 2 (1.25 + 0.25 + 0.15) + 0.18) 2^-48 M < 5 * 2^-48 M.
//   It is a shift of the spline far below delta = 2^-44 M.
// - Two crossings left without a pair do not overlap. One of a spline goes to
//   the nearest exact cut within its reach, if any.

#include "line_parity.hpp"

#include "curve_meaning.hpp"
#include "ellipse_meaning.hpp"
#include "positions.hpp"
#include "spline_over_line.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// Half of the distance, over the magnitude of the spline, within which
// stretchesOverLine() may leave out an even number of crossings together
// (kLocated in spline_over_line.cpp).
constexpr double kLeftOut = 0x1p-50;
// The room for comparing the places of two crossings in doubles. An interval is
// rounded twice and the place of the other crossing once more, each time by at
// most 2^-53 M along an axis, where a length of the line is at least 1 / sqrt(2)
// of itself: 4.5 / sqrt(2) > 3.
constexpr double kPlaceRoom = 0x1.2p-51;
// The reaches (see the top of this file) over the magnitude of the spline.
constexpr double kCrossingReach = kCrossingError + kLeftOut + kPlaceRoom;
constexpr double kNodeReach = kLeftOut + kPlaceRoom;

const Dyadic kOne{1.0};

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

// The crossing of a gap (see the top of this file): `near` has no radical.
ExactPoint crossingOf(const LineMeaning& line, const ExactPoint& near, const ExactPoint& far) {
    const auto along = alongOf(line);
    const auto start = exactVector(line.start);
    const auto nearHeight = cross(along, minus(near.rational, scaled(start, near.weight)));
    const auto a = cross(along, minus(far.rational, scaled(start, far.weight)));
    const auto b = cross(along, far.radical);
    ExactPoint point;
    point.rational = minus(scaled(near.rational, a), scaled(far.rational, nearHeight));
    point.radical = minus(scaled(near.rational, b), scaled(far.radical, nearHeight));
    point.radicand = far.radicand;
    point.weight = (near.weight * a) - (far.weight * nearHeight);
    const auto root = near.weight * b;
    if (!root.isZero() && !far.radicand.isZero()) {
        const auto norm = (point.weight * point.weight) - (root * root * far.radicand);
        if (norm.isZero()) {
            // sqrt(d) = weight / root exactly: (r + q sqrt(d)) / (2 weight).
            point.rational =
                plus(scaled(point.rational, root), scaled(point.radical, point.weight));
            point.radical = {};
            point.weight = (point.weight * root).timesPowerOfTwo(1);
        } else {
            const auto rational = minus(scaled(point.rational, point.weight),
                                        scaled(point.radical, root * far.radicand));
            point.radical =
                minus(scaled(point.radical, point.weight), scaled(point.rational, root));
            point.rational = rational;
            point.weight = norm;
        }
    }
    if (point.radical.x.isZero() && point.radical.y.isZero()) {
        point.radicand = {};
    }
    if (point.weight.sign() == Sign::negative) {
        point.rational = scaled(point.rational, -kOne);
        point.radical = scaled(point.radical, -kOne);
        point.weight = -point.weight;
    }
    return point;
}

// The whole ellipse, for meetEllipseLine().
EllipseMeaning wholeEllipse(const EllipseSupport& support) {
    const ExactVector start{kOne, Dyadic()};
    return {support,
            {CircleSupport{{}, {}, kOne, kOne}, Turn::counterclockwise, ArcSpan::whole, start,
             start, TurnSector::zero}};
}

// The crossings of the two moved lines (line_parity.hpp, at the top), collected
// leg by leg.
class LineWalk {
public:
    explicit LineWalk(const LineMeaning& line)
        : m_line(line), m_host(meaningOf(Segment{line.start, line.end})) {
        const double dx = line.end.x - line.start.x;
        const double dy = line.end.y - line.start.y;
        m_upright = std::fabs(dy) > std::fabs(dx);
        const double slope = m_upright ? dx / dy : dy / dx;
        m_perLength = 1.0 / std::sqrt(1.0 + (slope * slope));
        m_increasing = (m_upright ? dy : dx) > 0.0;
    }

    // `arcs` are those of the side, for a spline.
    void add(const LoopSides& loop, const LoopSide& side, std::span<const SplineArc> arcs) {
        if (const auto* line = std::get_if<LineMeaning>(&side.carrier)) {
            const auto first = signOf(side.first);
            const auto second = signOf(side.second);
            addLeg(side.first, first, side.second, second);
            if (opposite(first, second)) {
                cross(meet(Carrier{m_line}, Carrier{*line}).points[0].point);
            }
        } else if (const auto* spline =
                       std::get_if<std::shared_ptr<const SplineMeaning>>(&side.carrier)) {
            addSpline(side, **spline, arcs);
        } else {
            addArc(side);
        }
        if (side.firstGap) {
            addGap(loop.vertices[side.firstVertex()].point, side.first);
        }
        if (side.secondGap) {
            addGap(loop.vertices[side.secondVertex()].point, side.second);
        }
    }

    [[nodiscard]] LineParts finished(bool bounded) {
        if (bounded) {
            touch(exactPoint(m_line.start));
            m_cuts.back().start = true;
            touch(exactPoint(m_line.end));
            m_cuts.back().end = true;
        }
        sort();
        join(false);
        if (m_widest > 0.0) {
            settle();
            sort();
        }
        join(true);
        LineParts parts;
        bool left = false;
        bool right = false;
        bool open = !bounded;
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            Flip& flip = m_cuts[i];
            left = left != flip.left;
            right = right != flip.right;
            open = open || flip.start;
            if (!open) {
                continue;
            }
            parts.cuts.push_back(std::move(flip.cut));
            if (flip.end || i + 1 == m_cuts.size()) {
                break;
            }
            parts.classes.push_back(classOf(left, right));
        }
        assert((bounded || (!left && !right)) &&
               "a closed path is crossed an even number of times");
        return parts;
    }

private:
    // A cut, and which of the two moved lines is crossed there.
    struct Flip {
        LineCut cut;
        bool left = false;
        bool right = false;
        // How far along the line the same crossing may be (see the top of this
        // file); infinite where no line is crossed.
        double reach = kInfinity;
        bool start = false;
        bool end = false;

        [[nodiscard]] bool crossesBoth() const { return left && right; }
    };

    // The interval of a crossing along the axis of the line, and its place among
    // the cuts.
    struct Span {
        double lower = 0.0;
        double upper = 0.0;
        double reach = 0.0;
        std::size_t cut = 0;
    };

    static PartClass classOf(bool left, bool right) {
        if (left == right) {
            return left ? PartClass::inside : PartClass::outside;
        }
        return left ? PartClass::boundaryLeft : PartClass::boundaryRight;
    }

    [[nodiscard]] Sign signOf(const ExactPoint& point) const { return lineSign(m_line, point); }

    void touch(const ExactPoint& point) { m_cuts.push_back({.cut = {point, false}}); }

    void cross(const ExactPoint& point) {
        m_cuts.push_back({.cut = {point, false}, .left = true, .right = true, .reach = 0.0});
    }

    void crossSpline(const ExactPoint& point, double magnitude) {
        const double reach = kCrossingReach * magnitude;
        m_cuts.push_back({.cut = {point, true}, .left = true, .right = true, .reach = reach});
        m_widest = std::max(m_widest, reach);
    }

    // A leg leaves (or reaches) a node of height zero toward heights of the
    // given sign: it crosses the line moved to that side.
    void leave(const ExactPoint& node, Sign beside, double reach) {
        m_cuts.push_back({.cut = {node, false},
                          .left = beside == Sign::positive,
                          .right = beside == Sign::negative,
                          .reach = reach});
        m_widest = std::max(m_widest, reach);
    }

    // The crossings of a leg at its nodes: those within it are the caller's.
    void addLeg(const ExactPoint& a, Sign signA, const ExactPoint& b, Sign signB,
                double reach = 0.0) {
        if (signA == Sign::zero && signB != Sign::zero) {
            leave(a, signB, reach);
        } else if (signB == Sign::zero && signA != Sign::zero) {
            leave(b, signA, reach);
        } else if (signA == Sign::zero) {
            touch(a);
            touch(b);
        }
    }

    void addGap(const ExactPoint& vertex, const ExactPoint& end) {
        if (vertex.radicand.isZero()) {
            addStraight(vertex, end);
        } else if (end.radicand.isZero()) {
            addStraight(end, vertex);
        } else {
            // Through a point of doubles, so that each half has one radical.
            const auto middle = exactPoint(nearestPoint(vertex));
            addStraight(middle, vertex);
            addStraight(middle, end);
        }
    }

    // The segment between two points, the first without a radical.
    void addStraight(const ExactPoint& plain, const ExactPoint& other) {
        const auto atPlain = signOf(plain);
        const auto atOther = signOf(other);
        addLeg(plain, atPlain, other, atOther);
        if (opposite(atPlain, atOther)) {
            cross(crossingOf(m_line, plain, other));
        }
    }

    void addArc(const LoopSide& side) {
        std::array<ExactPoint, 2> points;
        std::size_t count = 0;
        ExactPoint centre;
        if (const auto* circle = std::get_if<CircleSupport>(&side.carrier)) {
            centre.rational = {circle->centerX, circle->centerY};
            centre.weight = circle->weight;
            const auto meeting = meet(Carrier{m_line}, Carrier{*circle});
            for (const auto& found : meeting.found()) {
                points.at(count++) = found.point;
            }
        } else {
            const auto& ellipse = std::get<EllipseSupport>(side.carrier);
            centre.rational = ellipse.center;
            const auto meeting = meetEllipseLine(wholeEllipse(ellipse), m_line);
            for (const auto& found : meeting.found()) {
                points.at(count++) = found.point;
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto& point = points.at(i);
            const auto spot = spotOnArc(side, point);
            if (spot == SideSpot::off) {
                continue;
            }
            if (spot == SideSpot::inside) {
                if (count == 1) {
                    touch(point);
                } else {
                    cross(point);
                }
                continue;
            }
            if (count == 1) {
                leave(point, signOf(centre), 0.0);
                continue;
            }
            // The curve reaches X0 from the left and leaves it to the right;
            // at X1 the other way round.
            const bool leavesLeft = (i == 1) == (spot == SideSpot::atFirst);
            leave(point, leavesLeft ? Sign::positive : Sign::negative, 0.0);
        }
    }

    // Consecutive nodes of height zero are the same point, or the two ends of a
    // stretch along the host (stretchesOverLine()).
    void addSpline(const LoopSide& side, const SplineMeaning& spline,
                   std::span<const SplineArc> arcs) {
        HeightNode last{signOf(side.first), side.first};
        const auto step = [&](const HeightNode& next) {
            addLeg(last.point, last.sign, next.point, next.sign, kNodeReach * spline.magnitude);
            last = next;
        };
        for (const auto& stretch : stretchesOverLine(m_line, arcs, spline.magnitude)) {
            step(stretch.from);
            if (stretch.crossing) {
                crossSpline(stretch.crossing->point, spline.magnitude);
            }
            step(stretch.to);
        }
        step(HeightNode{signOf(side.second), side.second});
    }

    // In the exact order along the host; of the same point, the exact cuts come
    // first.
    void sort() {
        std::ranges::stable_sort(m_cuts, [this](const Flip& a, const Flip& b) {
            const auto order = compareAlong(m_host, a.cut.point, b.cut.point);
            return order == Sign::negative ||
                   (order == Sign::zero && !a.cut.rounded && b.cut.rounded);
        });
    }

    // Makes one cut of those at the same point: of the exact ones only, or of
    // all. They are in order.
    void join(bool all) {
        std::vector<Flip> joined;
        joined.reserve(m_cuts.size());
        for (auto& flip : m_cuts) {
            if (joined.empty() || (!all && flip.cut.rounded) ||
                !samePoint(joined.back().cut.point, flip.cut.point)) {
                joined.push_back(std::move(flip));
                continue;
            }
            Flip& last = joined.back();
            last.cut.rounded = last.cut.rounded && flip.cut.rounded;
            last.left = last.left != flip.left;
            last.right = last.right != flip.right;
            last.reach = std::min(last.reach, flip.reach);
            last.start = last.start || flip.start;
            last.end = last.end || flip.end;
        }
        m_cuts = std::move(joined);
    }

    // The coordinate of a point along the axis nearest to the line, in the
    // direction of the line.
    [[nodiscard]] double placeOf(const ExactPoint& point) const {
        const auto rounded = nearestPoint(point);
        const double along = m_upright ? rounded.y : rounded.x;
        return m_increasing ? along : -along;
    }

    // Takes two by two the crossings that may be the same (see the top of this
    // file). The cuts are in order along the host, the exact ones joined; they
    // are not in order any more at the end.
    void settle() {
        std::vector<double> places;
        std::vector<bool> exact;
        std::vector<Span> spans;
        places.reserve(m_cuts.size());
        exact.reserve(m_cuts.size());
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            const Flip& flip = m_cuts[i];
            const double place = placeOf(flip.cut.point);
            places.push_back(place);
            exact.push_back(!flip.cut.rounded);
            if (flip.crossesBoth()) {
                const double half = flip.reach * m_perLength;
                spans.push_back({place - half, place + half, flip.reach, i});
            }
        }
        std::ranges::sort(spans, [](const Span& a, const Span& b) {
            return std::tie(a.upper, a.reach, a.cut) < std::tie(b.upper, b.reach, b.cut);
        });
        std::vector<bool> paired(spans.size());
        for (std::size_t a = 0; a < spans.size(); ++a) {
            // Beyond this end no interval starts early enough.
            const double last = spans[a].upper + (4.0 * m_widest);
            for (std::size_t b = a + 1; !paired[a] && b < spans.size() && spans[b].upper <= last;
                 ++b) {
                if (!paired[b] && spans[b].lower <= spans[a].upper &&
                    (spans[a].reach > 0.0 || spans[b].reach > 0.0)) {
                    paired[a] = true;
                    paired[b] = true;
                    cancel(spans[a], spans[b]);
                }
            }
            if (!paired[a] && !exact[spans[a].cut]) {
                moveToExact(spans[a], places, exact);
            }
        }
    }

    // Both crossings leave the parity; the cuts that are exact stay.
    void cancel(const Span& a, const Span& b) {
        const bool first = a.reach <= b.reach;
        Flip& kept = m_cuts[first ? a.cut : b.cut];
        Flip& moved = m_cuts[first ? b.cut : a.cut];
        kept.left = kept.right = false;
        moved.left = moved.right = false;
        if (moved.cut.rounded) {
            moved.cut = kept.cut;
        }
    }

    void moveToExact(const Span& span, const std::vector<double>& places,
                     const std::vector<bool>& exact) {
        const double place = places[span.cut];
        std::optional<std::size_t> nearest;
        for (std::size_t k = span.cut; k > 0 && places[k - 1] >= span.lower; --k) {
            if (exact[k - 1]) {
                nearest = k - 1;
                break;
            }
        }
        for (std::size_t k = span.cut + 1; k < places.size() && places[k] <= span.upper; ++k) {
            if (exact[k]) {
                if (!nearest || places[k] - place < place - places[*nearest]) {
                    nearest = k;
                }
                break;
            }
        }
        if (nearest) {
            m_cuts[span.cut].cut = m_cuts[*nearest].cut;
        }
    }

    LineMeaning m_line;
    CurveMeaning m_host;
    // The axis nearest to the line, whether its coordinate grows along the line,
    // and by how much for a unit of length.
    bool m_upright = false;
    bool m_increasing = true;
    double m_perLength = 1.0;
    // The largest reach of a crossing of a spline; zero without any.
    double m_widest = 0.0;
    std::vector<Flip> m_cuts;
};

}  // namespace

LineParts lineParts(const SideRegion& region, const LineMeaning& host, Extension extension) {
    assert((host.start.x != host.end.x || host.start.y != host.end.y) && "the host is not a point");
    // Always from the lesser end, so that the points do not depend on the
    // direction of the host.
    const bool turned =
        host.end.x < host.start.x || (host.end.x == host.start.x && host.end.y < host.start.y);
    const LineMeaning line = turned ? LineMeaning{host.end, host.start} : host;
    LineWalk walk(line);
    region.visit([&line](const Box& box) { return !isApart(line, box); },
                 [&](SideRef ref, std::span<const SplineArc> arcs) {
                     walk.add(region.loops()[ref.loop], region.side(ref), arcs);
                 });
    auto parts = walk.finished(extension == Extension::none);
    if (turned) {
        std::ranges::reverse(parts.cuts);
        std::ranges::reverse(parts.classes);
        for (auto& part : parts.classes) {
            if (part == PartClass::boundaryLeft) {
                part = PartClass::boundaryRight;
            } else if (part == PartClass::boundaryRight) {
                part = PartClass::boundaryLeft;
            }
        }
    }
    return parts;
}

}  // namespace solid_space::geom2d::detail

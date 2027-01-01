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
// Crossings that may be the same (LineWalk::settle()). Two curves with a common
// stretch, but written in two ways, cross the line at one point, for which two
// places are computed: at most the sum of their errors apart. A crossing that
// close to a cut with a smaller error, or to one already settled, takes its
// place. It moves by at most twice its own error and the room for comparing
// the two in doubles, so it stays within (3 * 1.25 + 0.125) * 2^-48 M of the
// exact one, less than 4 * 2^-48 M. So the common stretch is shifted together,
// and its traversals cancel or add up as if it were written once. Two crossings
// of different curves may be joined as well: that too is a shift of the splines
// far below delta = 2^-44 N.
//
// The crossing of a gap. Between P1 = p / v and P2 = (q + r sqrt(d)) / w, with
// heights H1 / v and (a + b sqrt(d)) / w of opposite signs, the point of height
// zero is (P1 h2 - P2 h1) / (h2 - h1), that is
//     ((p a - q H1) + (p b - r H1) sqrt(d)) / ((v a - w H1) + v b sqrt(d)),
// and the root leaves the denominator by its conjugate.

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
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// Two crossings that may be the same are compared with this room, in parts of M,
// for the roundings of their places.
constexpr double kPlaceRoom = 0x1p-51;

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

// The crossings of the two moved lines (line_parity.hpp, "The line"), collected
// leg by leg.
class LineWalk {
public:
    explicit LineWalk(const LineMeaning& line)
        : m_line(line), m_host(meaningOf(Segment{line.start, line.end})) {}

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
        settle();
        LineParts parts;
        bool left = false;
        bool right = false;
        bool open = !bounded;
        for (std::size_t i = 0; i < m_cuts.size();) {
            Flip flip = std::move(m_cuts[i]);
            for (++i; i < m_cuts.size() && samePoint(flip.cut.point, m_cuts[i].cut.point); ++i) {
                const Flip& other = m_cuts[i];
                flip.cut.rounded = flip.cut.rounded && other.cut.rounded;
                flip.left = flip.left != other.left;
                flip.right = flip.right != other.right;
                flip.start = flip.start || other.start;
                flip.end = flip.end || other.end;
            }
            left = left != flip.left;
            right = right != flip.right;
            open = open || flip.start;
            if (!open) {
                continue;
            }
            parts.cuts.push_back(std::move(flip.cut));
            if (flip.end || i == m_cuts.size()) {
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
        // The error of a rounded cut; zero for an exact one.
        double error = 0.0;
        bool start = false;
        bool end = false;
    };

    static PartClass classOf(bool left, bool right) {
        if (left == right) {
            return left ? PartClass::inside : PartClass::outside;
        }
        return left ? PartClass::boundaryLeft : PartClass::boundaryRight;
    }

    [[nodiscard]] Sign signOf(const ExactPoint& point) const { return lineSign(m_line, point); }

    void touch(ExactPoint point) { m_cuts.push_back({{std::move(point), false}, false, false}); }

    void cross(ExactPoint point, double error = 0.0) {
        m_cuts.push_back({{std::move(point), error > 0.0}, true, true, error});
    }

    // A leg leaves (or reaches) a node of height zero toward heights of the
    // given sign: it crosses the line moved to that side.
    void leave(const ExactPoint& node, Sign beside) {
        m_cuts.push_back({{node, false}, beside == Sign::positive, beside == Sign::negative});
    }

    // The crossings of a leg at its nodes: those within it are the caller's.
    void addLeg(const ExactPoint& a, Sign signA, const ExactPoint& b, Sign signB) {
        if (signA == Sign::zero && signB != Sign::zero) {
            leave(a, signB);
        } else if (signB == Sign::zero && signA != Sign::zero) {
            leave(b, signA);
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
                leave(point, signOf(centre));
                continue;
            }
            // The curve reaches X0 from the left and leaves it to the right;
            // at X1 the other way round.
            const bool leavesLeft = (i == 1) == (spot == SideSpot::atFirst);
            leave(point, leavesLeft ? Sign::positive : Sign::negative);
        }
    }

    void addSpline(const LoopSide& side, const SplineMeaning& spline,
                   std::span<const SplineArc> arcs) {
        HeightNode last{signOf(side.first), side.first};
        for (const auto& stretch : stretchesOverLine(m_line, arcs, spline.magnitude)) {
            step(last, stretch.from);
            if (stretch.crossing) {
                cross(stretch.crossing->point, stretch.crossing->error);
            }
            step(last, stretch.to);
        }
        step(last, HeightNode{signOf(side.second), side.second});
    }

    // Consecutive nodes of height zero are the same point, or the two ends of a
    // stretch along the host (stretchesOverLine()).
    void step(HeightNode& last, const HeightNode& next) {
        addLeg(last.point, last.sign, next.point, next.sign);
        last = next;
    }

    // Moves the crossings that may be the same to one place (see the top of
    // this file). The cuts are in order along the host, and again at the end.
    // The ones with the smaller errors are settled first, so the exact ones
    // stay where they are.
    void settle() {
        std::vector<std::size_t> order;
        std::vector<Point2> places;
        double widest = 0.0;
        places.reserve(m_cuts.size());
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            places.push_back(nearestPoint(m_cuts[i].cut.point));
            widest = std::max(widest, m_cuts[i].error);
            if (m_cuts[i].cut.rounded) {
                order.push_back(i);
            }
        }
        if (order.empty()) {
            return;
        }
        std::ranges::stable_sort(order, [this](std::size_t a, std::size_t b) {
            return m_cuts[a].error < m_cuts[b].error;
        });
        std::vector<bool> settled(m_cuts.size());
        for (std::size_t i = 0; i < m_cuts.size(); ++i) {
            settled[i] = !m_cuts[i].cut.rounded;
        }
        for (const std::size_t i : order) {
            const double own = m_cuts[i].error * (1.0 + (kPlaceRoom / kCrossingError));
            std::optional<std::size_t> nearest;
            double least = kInfinity;
            // False when k, and all those beyond it, are too far.
            const auto look = [&](std::size_t k) {
                const double dx = places[k].x - places[i].x;
                const double dy = places[k].y - places[i].y;
                const double distance = std::sqrt((dx * dx) + (dy * dy));
                if (settled[k] && distance <= own + m_cuts[k].error && distance < least) {
                    least = distance;
                    nearest = k;
                }
                return distance <= own + (4.0 * widest);
            };
            for (std::size_t k = i; k > 0 && look(k - 1); --k) {
            }
            for (std::size_t k = i + 1; k < m_cuts.size() && look(k); ++k) {
            }
            settled[i] = true;
            if (nearest) {
                m_cuts[i].cut = m_cuts[*nearest].cut;
                m_cuts[i].error = m_cuts[*nearest].error;
                places[i] = places[*nearest];
            }
        }
        sort();
    }

    void sort() {
        std::ranges::stable_sort(m_cuts, [this](const Flip& a, const Flip& b) {
            return compareAlong(m_host, a.cut.point, b.cut.point) == Sign::negative;
        });
    }

    LineMeaning m_line;
    CurveMeaning m_host;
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

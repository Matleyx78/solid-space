// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// A spline with itself (stage 0.5, package PS5; ADR 0026). Internal:
// spline_self.hpp, used by PS7 and PS8.
//
// Notation. delta is the band of the judgement (spline_self.hpp, "Band"), h =
// delta the threshold of the near zones (kNearFraction).
//
// The monotone stretches. On a span, with A = (X, Y, W) its homogeneous
// polynomial, x' = Px / W^2 with Px = X' W - X W' (X' alone without weights),
// and the same for y. Px is a polynomial in the Bernstein basis, built from
// blossoms (spline_meaning.hpp) with bernstein.hpp; its family holds the exact
// one. roots() gives its simple roots, each with a certain change of sign, and
// groups where |Px| < t. With t = sag Wmin^2 / length (length the width of the
// span, Wmin a lower bound of W) x moves by less than the sag along all the
// groups of the span together, since |x'| < sag / length there. Between the
// outcomes Px has no root and so one sign, read at the middle. x turns where
// two consecutive known signs differ: the exact Px changes sign between them,
// so the interval between the two is certified to hold a turn, and it is
// either the interval of a simple root or made of groups. Between two turns
// the known signs agree, so x is monotone but for what it moves in the groups,
// less than the sag. The threshold must stay above the radii of the
// coefficients, or roots() would divide down to the doubles (bernstein.hpp,
// "The end"): a stretch whose radii are too large because the weights vary
// along it is divided first, and then the threshold is raised to
// kRadiusFactor times the largest radius; the sag grows with it, and the box of
// the stretch with the sag.
// Two divisions closer than the merge along the curve (the largest of
// kMergeFraction * delta and of the sags; a cusp inside a span is a turn of x
// and of y at once) become one, and one that close to a knot becomes the knot:
// the coordinate goes back by that much more, which the box takes too.
//
// A stretch does not meet itself. If C(s) = C(t), s < t, on one stretch, each
// coordinate goes back to its value at s after moving away from it, and it
// never goes back by more than g, the sag and the merge: so on [s, t] it stays
// within g of x(s), and the loop between s and t has all its points within
// sqrt(2) g of the meeting, a loop within the band (spline_self.hpp).
//
// The same holds for a run of stretches, on at most two spans, along which one
// coordinate goes on in one direction (goesOn()): its goings back add up to 2 g
// at most, about delta / 2, so no two of its stretches meet but in the band.
// Only the pairs beyond that are looked at: consecutive stretches that turn
// back in both coordinates (a corner, a cusp, a reversal), and stretches apart.
//
// The pairs. Every other pair of stretches whose boxes are not farther apart
// than delta / 4 is searched, in two steps, unless the two arcs lie on one line.
//
// 0. Two arcs on one line (sharedOnLine()). When the control points of both
// are on one line, so are the arcs, which are in the hulls of theirs, and each
// runs along it in one direction, for it is monotone. Their common points are
// those where their intervals on the line overlap: one shared piece, that ends
// where the first of the two arcs ends, and no other meeting. No search is
// needed, and the one below would be slow: on a line any two polynomials give
// the same points with parameters that no affine map relates, so nearPairs()
// divides them until they are tiny. An overlap no longer than delta is left to
// the two steps, which are fast on it.
//
// 1. Clear crossings (clearCrossings()). The two arcs are divided in halves,
// the longer part first. Two parts whose hulls (the control points of the
// part, which hold it) are farther than delta / 4 apart along some axis have no
// common point. For two parts with their derivatives in the boxes A and B, if
// a x b is not zero for any a in A and b in B they have at most one common
// point: from C(u1) = C(v1) and C(u2) = C(v2),
//     (u1 - u2) a = C(u1) - C(u2) = C(v1) - C(v2) = (v1 - v2) b
// with a a mean of C' on the first part, so in A, and b one in B (a box is
// convex); then (u1 - u2) a x b = 0 and u1 = u2, and (v1 - v2) b = 0 with b not
// zero. When that point is the junction of two consecutive arcs there is no
// meeting. Otherwise Newton steps look for it and certify() proves it: the
// boxes are first grown to take the parameters of the certified solution, which
// may lie just outside the part, so the solution of the part and the
// certified one are the same. A solution near an end of its arc, an angle below
// kClearSine, or too many parts send the whole pair to step 2.
//
// Two arcs that share a stretch (betweenEnds(), apartAlong()) come before step 2: the
// comparison of coefficients is fast only when a simple map relates their
// parameters, and an arc run back at another speed may have none. As in
// "Repeated stretches" below, such a stretch goes from an end of one of the arcs
// to an end of one of them. So the ends that lie on the other arc are found
// first (with fewer than two there is no such stretch), and then the points of
// each arc between them are compared with the other one (farthestFrom()). Let p be
// the degree of the arc, q that of the other, and f = 0 the equation of the
// other, homogeneous of degree q at most: the arc gives a polynomial
// F = f(X, Y, W) of degree at most n = p q in its parameter, zero where the arcs
// meet, so two arcs of different curves have n common points at most. The points
// compared are the n + 1 or more of cos(k pi / m), m >= n a power of two, where a
// polynomial that is small is small everywhere between them too (within a factor
// of about 4). But the distance goes with f at the point itself, F / W^q: where W
// is far smaller than at the points compared, a small F says nothing of it (a
// weight that grows by 2^19 along the arc puts all those points next to one end).
// So the arc is divided first until its weights are even (evenBeziers()), W^q
// changing by a factor below (1 + 2 / q)^q < e^2 on each part, and every part has
// its own m + 1 points. Most of that change is only a matter of speed: with the
// parameter t = r s / (1 - s + r s) the part is the same curve in s, of the same
// degree p, and its control point i takes the factor r^i (and all of them a common
// one, that changes nothing). With r^p the ratio of the first weight to the last
// the ends are even
// (evenEnds()): weights in a geometric progression need no division at all, and the
// others far fewer. Everything above holds in the new parameter. Both arcs are
// compared with the other: the outcome does not depend on which comes first.
// All within kSharedFraction * delta: the arcs run together there, at any speed.
// The point to compare with needs no search, for the other arc is monotone: it is
// the one at the same place along the diagonal of the quadrant where that arc
// runs, a coordinate that only grows along it, found by Newton steps kept in an
// interval, in doubles (samePlace()). It is at most sqrt(2) times farther than
// the nearest one, about, which is sought only when that is too far, and decides.
// Beyond the shared stretch they have no other common point: each runs along it
// in one direction, for it is monotone, so what is left of the one is before
// it and what is left of the other after it, or an arc has nothing left.
// An arc run many times is compared once for each run and not for each pair of
// them (SharedArcs): when two arcs are within d1 and d2 of a third one, each along
// the stretch between the ends found for the two, a point of the one is within d1
// of a point of the third, and this within d2 of a point of the other. So they are
// within d1 + d2 of each other, which is enough when it is within kSharedFraction *
// delta: the search of a place ends only at half of that, so that it often is.
// (Next to the ends of the stretch the point of the third arc may lie beyond what
// was compared, by less than delta / 2: the ends themselves are near.)
//
// 2. Near branches (searchArcs()): nearPairs() (spline_pairs_near.hpp, PS18),
// which compares the coefficients of two arcs, and what makes a stretch run
// twice, or two branches a few delta apart, a matter of a few cells. It reads
// from a SplineMeaning only the spans, the bounds of the parameters and the
// control points of the spans (through blossoms), so it serves two arcs of the
// same spline as it serves two splines. When it finds no aligned cell, the
// solver of two curves takes the two arcs, as in PS8. (With `sameCurve` that
// solver would divide a repeated stretch into cells sqrt(delta / curvature)
// long, ADR 0024: it is not used.) Both are fast only on what they were made
// for, and an arc of one curve against another is not always that:
// - Where an end of an arc is an end of the other (consecutive arcs, arcs that
//   go on into the same point) the common point is known, and next to it, at a
//   cusp, the solver would divide its cells down to the doubles. The two tips,
//   up to kTipFraction * delta from the point, lie within delta of each other:
//   they are a near zone as they are, and only the rest is searched. A common
//   point of a tip and of the rest of the other arc encloses, with the shared
//   end, two branches that stay within delta / 2 of it (both arcs are
//   monotone): it is that same meeting, in the band.
// - Two such arcs often lie on the two sides of the common point along x or y: the
//   curve goes on through a division, or another of its runs does. Each is
//   monotone, so one is never beyond the point on the side of the other by more
//   than the sag and the merge, 3 delta / 16; with an end up to kSameEndFraction *
//   delta from the point, what is farther than kSideFraction * delta from it on one
//   arc is at least delta / 4 from the other. So they are near only in what is left
//   of both, which is a near zone as it is when it is within delta of the point
//   (onTwoSides()): no search is needed.
// - Where the curve slows down (towards a cusp or a fold) a cell as large as a
//   fraction of delta still has millions of doubles in it, and the solver
//   reaches them all when the roundings leave it undecided. So the arcs are
//   taken in parts, each tiny or run at speeds within a ratio kEvenSpeeds, and
//   each part gets parameters of its own: as wide as its length, up to a common
//   unit, and so far from zero that a step between two doubles moves the point
//   by about kGridFraction * delta (gridOf()). A cell that size has then a few
//   doubles, and the solver, which divides the wider interval of parameters,
//   divides the longer part.
// - A part no longer than kShortFactor * delta (next to a stop, where the
//   parts above get shorter and shorter) may leave the stop in the direction of
//   the other arc: it runs then along it for tens of delta, at a speed that no
//   affine map relates to the other's, and the solver would reach all the
//   doubles of both. It is taken in steps of delta / 4 instead
//   (searchShort()): since the other part is monotone, what it has in the box
//   of half-width delta / 2 around a step is one interval, found by bisection,
//   and the two are a near zone. A common point is within delta / 4 of its
//   step, and the sags take less than the rest: no meeting is lost. A clear
//   crossing there is certified later, from its group.
// - The roundings of the coefficients of a part, moved near the origin, are
//   those of numbers as large as the part and not as the coordinates; the parts
//   are short enough (kLocalErrorFraction) for them to be well below the
//   distance between the two thresholds, delta / 4 and h.
// The part given to the search is a rounded one (localArc()). Its control
// points are within `error` of the exact ones, for the radii of the intervals
// and the subtractions; a point of a rational arc is a mean of its control
// points with weights w_i B_i, and a relative change e of the weights moves it
// by at most 2 e times the size of the part (2^-51 and 4 e cover both and the
// roundings of these bounds). So each point is within `error` of the exact
// point of the same parameter, and both thresholds are grown by the errors of
// the two parts: what the search discards is farther than delta / 4 apart on
// the exact arcs too. A crossing that it finds is one of the rounded arcs: it
// counts only when certify() proves it on the curve itself, and is a near zone
// otherwise. A ray is a spline of degree one from the rounded end to the
// rounded far end.
//
// What comes out of a pair: certified crossings (exactly one solution each),
// near zones by groups that touch, and unresolved cells, which count as zones
// when their points are within h. Beyond them the two arcs have no common
// point: every meeting of the curve is in one of them, for some pair.
//
// Repeated stretches. As in spline_pairs.cpp: a group of near zones of a pair
// whose interior points are all within kSharedFraction * delta of the other
// arc, and which is longer than delta, is a shared piece when both its ends are
// ends of arcs. Two arcs that share a stretch exactly are analytic, so they
// part only where one of them ends: an end of the piece is the end of one of
// the two arcs, and the nearest point to it on the other (the group itself
// overshoots by up to h, and is not used). A crossing at a small angle, a
// tangency or a corner has zones as long, but its samples leave the other arc,
// or its ends are no ends of arcs: the solver promises only that a zone holds
// the common points, and may cut it well before the branches part, where they
// are still within kSharedFraction * delta. The pieces of consecutive pairs
// that go on from each other are joined; the ends of what remains divide the
// parameters, together with their images through the pieces, until nothing new
// appears. A point of the plane has at most one passage on a stretch, so an end
// gives at most one division to each: the divisions are finitely many, as many
// as the curve needs, also when some pieces contradict each other within the
// band. The intervals between them are then the traversals: two that a piece
// puts in correspondence may be traversals of one stretch. Since they are
// intervals of one partition of the parameters, they never overlap.
//
// To be near is not transitive: many branches, each within the band of the next
// one, may be many delta apart from the first to the last. So the intervals that
// the pieces relate are divided in groups where every two are within
// kGroupFraction * delta of each other (nearGroups()): the nearest two are put
// together first, and a group takes another only when all their members are
// near. Traversals that run one stretch exactly are at the distance of the
// roundings, so they come first and are never divided; which of the others go
// together is free (the band). An interval left alone is not repeated. The
// distance is taken between points of the arcs themselves, on parameters of their
// own from 0 to 1 (Spacing), and not at doubles of the parameter of the curve: far
// from zero a step between two of these may be so long that the curve bends along
// it by far more than the band ("The steps of the parameters" below).
//
// Meetings. The zones that are not shared pieces are grouped again across the
// pairs, where they touch along the curve on both branches: a crossing at a
// knot or at a division is at the corner of four pairs. For a closed spline
// they are grouped around the seam too: there a zone (u, v) next to v = u_n goes
// on into the zone (v, u) next to u = u_p, so a group is laid on parameters
// that go round the curve (Track). A group is:
// - nothing, when it reaches the diagonal: a zone whose two intervals are the
//   same passage (within delta along the curve) is the common point of
//   consecutive stretches, and what is near it is two branches that part;
// - nothing, when it touches the end of a shared piece (the ends of a repeated
//   stretch are not meetings);
// - a crossing, when one branch is on opposite sides of the other at the two
//   ends of the group. Outside the group the branches are at least about
//   delta / 4 apart, so the sides are certain; the side is read from the
//   nearest point, with the tangents on both sides of it (at a corner a point
//   whose nearest point is the corner lies on the outer side, and both tangents
//   say so). The solution is then sought by Newton steps and certified, when it
//   is regular, by a Krawczyk step of its own (certify());
// - a contact, when the branches come within kContactFraction * delta: at an end
//   of the spline first, then at a knot or division, then at the closest pair
//   found;
// - nothing otherwise: two near branches (free).
//
// The steps of the parameters. Far from zero a step between two doubles of the
// parameter may move the point by as much as the band (a small curve with
// knots near 2000): no double is then the parameter of a common point. The
// distances that are compared with fractions of delta are taken less what one
// step of each parameter makes up for (Track::gap()), where that is not
// negligible. A zone found on the parameters of its own of a part is rounded
// outwards on those of the curve (LocalArc::lowerAt()): two branches that cross at a
// small angle are near each other for a few steps only, and the zone must hold the
// crossing for its ends to be on opposite sides.
//
// Determinism (ADR 0008, point 5): the operations of exact/interval.hpp, the
// four operations, std::sqrt, std::fabs and std::nextafter, and the exact
// std::frexp and std::ldexp; a fixed order of the pairs, of the zones and of
// the divisions; no trigonometry.

#include "spline_self.hpp"

#include "any_pairs.hpp"
#include "bernstein.hpp"
#include "exact/interval.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "spline_pairs_near.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;
using robust::Sign;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// The sag of a monotone stretch, as a fraction of delta.
constexpr double kSagFraction = 0.125;
// The threshold of the groups of a derivative, over the largest radius of its
// coefficients.
constexpr double kRadiusFactor = 4.0;
// The weights of a stretch vary too much for its radii beyond this ratio, down
// to this many halvings of the span.
constexpr double kWeightRatio = 1.25;
constexpr int kMaxWeightDepth = 24;
// Divisions closer than this fraction of delta along the curve are one.
constexpr double kMergeFraction = 0.0625;
// The threshold of the near zones (h) and the distance of the boxes beyond
// which a pair is discarded.
constexpr double kNearFraction = 1.0;
constexpr double kFarFraction = 0.25;
// A group of near zones is a shared piece when its interior points are within
// this fraction of delta of the other arc; the number of those points.
constexpr double kSharedFraction = 0.125;
constexpr int kSharedSamples = 5;
// The least number of steps between the points compared along two curved arcs.
constexpr std::size_t kLeastSharedSteps = 8;
// The halvings of an arc for its weights to be even there, and the steps to find
// the point of a monotone arc at a place, known within this fraction of the
// distance allowed.
constexpr int kMaxCompareDepth = 60;
constexpr int kEvenBits = 7;
constexpr int kPlaceSteps = 64;
constexpr double kPlaceFraction = 0x1p-4;
// Two arcs are on one line when their control points are within this fraction of
// delta of it, and known within this other one.
constexpr double kStraightFraction = 0.0625;
constexpr double kStraightErrorFraction = 0.25;
// Two parts this short are a near zone without a search.
constexpr double kTinyFraction = 0.125;
// A part no longer than this many delta is taken in steps this long (a fraction
// of delta) against another one, without the search for near branches.
constexpr double kShortFactor = 256.0;
constexpr double kStepFraction = 0.25;
// Two ends of arcs closer than this are one point, and the length of the tips
// of the two arcs there.
constexpr double kSameEndFraction = 0.125;
constexpr double kTipFraction = 0.25;
// Of two arcs on the two sides of a common end, what is farther than this fraction
// of delta from it along the coordinate that parts them is not near the other arc.
constexpr double kSideFraction = 0.75;
// Zones closer than this fraction of delta along the curve touch.
constexpr double kTouchFraction = 0.125;
// Two branches within this fraction of delta are in contact.
constexpr double kContactFraction = 0.125;
// Within the roundings of a point: a parameter this near a knot is the knot.
constexpr double kRoundingFraction = 0.03125;
// The pieces of consecutive pairs go on from each other within this many
// delta, and breaks of the traversals this near are one.
constexpr double kJoinFactor = 4.0;
constexpr double kBreakFactor = 2.0;
// The solver certifies crossings down to an angle of about 2^-8: around one,
// the branches are within h of each other for less than this many delta. A
// contact or an uncertified crossing that near is the same meeting, seen from
// the next pair of stretches.
constexpr double kSameMeetingFactor = 512.0;
// Steps of the parameters that move no point by more than this fraction of delta
// are negligible.
constexpr double kFineStep = 0x1p-6;
// Samples of a stretch when the nearest point is sought, and Newton steps
// (enough for the linear convergence at a stationary point).
constexpr int kNearestSamples = 4;
constexpr int kNewtonSteps = 40;
// The parts of a pair looked at before it goes to the search for near branches,
// and the halvings of an arc.
constexpr int kMaxClearCells = 192;
constexpr int kMaxPartDepth = 8;
// The parts for the search for near branches: the ratio of their speeds, the
// halvings, the most that a step of their parameter moves the point (a fraction
// of delta), and the largest exponent of their first parameter.
constexpr double kEvenSpeeds = 64.0;
constexpr double kLocalErrorFraction = 0.0625;
constexpr int kMaxEvenDepth = 60;
constexpr double kGridFraction = 0.125;
constexpr int kMaxGrid = 48;
constexpr int kLeastSteps = 2;
// The least sine of a clear angle, as for the certified crossings of the solver
// (kSameMeetingFactor): below it two branches may be a repeated stretch or run
// within the band for long.
constexpr double kClearSine = 0x1p-8;
// Growths of the box of the Krawczyk step.
constexpr int kCertifySteps = 16;
// A tangent shorter than this fraction of the chord speed is replaced by a
// chord, over this fraction of the stretch.
constexpr double kSlowTangent = 0x1p-16;
constexpr double kChordFraction = 0x1p-6;
// The traversals of one repeated stretch are within this fraction of delta of
// each other: more than kSharedFraction, so that the two of a piece always are.
constexpr double kGroupFraction = 0.25;
// The weights are even within this ratio in the parts where those points are sought.
constexpr double kEvenWeights = 2.0;
// The most points of a traversal where its distance from the others is taken.
constexpr std::size_t kGroupSamples = 8;

// --- Numbers ----------------------------------------------------------------

double below(double value) {
    return std::nextafter(value, -kInfinity);
}

double above(double value) {
    return std::nextafter(value, kInfinity);
}

double lowerOf(const Interval& value) {
    return exact::isKnown(value) ? below(value.centre - value.radius) : -kInfinity;
}

double upperOf(const Interval& value) {
    return exact::isKnown(value) ? above(value.centre + value.radius) : kInfinity;
}

double magnitudeAbove(const Interval& value) {
    return std::max(std::fabs(lowerOf(value)), std::fabs(upperOf(value)));
}

double middleOf(double lo, double hi) {
    return lo + ((hi - lo) * 0.5);
}

double norm(double x, double y) {
    return std::sqrt((x * x) + (y * y));
}

double distance(Point2 a, Point2 b) {
    return norm(a.x - b.x, a.y - b.y);
}

double cross(Point2 a, Point2 b) {
    return (a.x * b.y) - (a.y * b.x);
}

double dot(Point2 a, Point2 b) {
    return (a.x * b.x) + (a.y * b.y);
}

Point2 minus(Point2 a, Point2 b) {
    return {a.x - b.x, a.y - b.y};
}

int signOf(Sign sign) {
    if (sign == Sign::zero) {
        return 0;
    }
    return sign == Sign::positive ? 1 : -1;
}

struct Box {
    double minX = kInfinity;
    double maxX = -kInfinity;
    double minY = kInfinity;
    double maxY = -kInfinity;

    void include(Point2 p) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }

    void include(const Interval& x, const Interval& y) {
        include(Point2{lowerOf(x), lowerOf(y)});
        include(Point2{upperOf(x), upperOf(y)});
    }

    [[nodiscard]] double diagonal() const { return norm(maxX - minX, maxY - minY); }

    [[nodiscard]] bool fartherThan(double r, const Box& other) const {
        return minX - other.maxX > r || other.minX - maxX > r || minY - other.maxY > r ||
               other.minY - maxY > r;
    }
};

Box boxOf(Point2 a, Point2 b) {
    Box box;
    box.include(a);
    box.include(b);
    return box;
}

// --- The curve on parameters that go beyond the useful interval ----------------

struct Local {
    Point2 point;
    Point2 first;
    Point2 second;
};

struct Nearest {
    double parameter = 0.0;
    double distance = kInfinity;
};

// A parameter with its point.
struct Passage {
    double parameter = 0.0;
    Point2 point;
};

// The curve with its rays (an open spline), or around itself (a closed one: a
// parameter below u_p or above u_n is read one period away).
class Track {
public:
    Track(const SplineMeaning& spline, const SelfRays& rays)
        : m_spline(&spline),
          m_period(spline.last - spline.first),
          m_lowest(rays.start.value_or(spline.first)),
          m_highest(rays.end.value_or(spline.last)) {
        for (const bool atEnd : {false, true}) {
            const auto& end = atEnd ? spline.end : spline.start;
            auto& ray = atEnd ? m_endRay : m_startRay;
            const auto weight = exact::intervalOf(end.point.weight);
            const auto speed = exact::intervalOf(end.velocity.weight);
            ray.x = exact::quotient(exact::intervalOf(end.point.rational.x), weight);
            ray.y = exact::quotient(exact::intervalOf(end.point.rational.y), weight);
            ray.dx = exact::quotient(exact::intervalOf(end.velocity.rational.x), speed);
            ray.dy = exact::quotient(exact::intervalOf(end.velocity.rational.y), speed);
            ray.parameter = end.parameter;
        }
        // The largest motion of a point for one step of its parameter.
        double speed = 0.0;
        for (const auto& span : spline.spans) {
            const auto d = envelope(spline, span.start, span.end).derivative;
            speed = std::max(speed, norm(magnitudeAbove(d.x), magnitudeAbove(d.y)));
        }
        const double largest = std::max(std::fabs(m_lowest), std::fabs(m_highest)) + m_period;
        const double step = speed * (above(largest) - largest);
        if (!(step <= kFineStep * kRelativeSplineBand * spline.magnitude)) {
            m_largestStep = step;
        }
    }

    [[nodiscard]] const SplineMeaning& spline() const { return *m_spline; }

    [[nodiscard]] bool closed() const { return m_spline->closed; }

    [[nodiscard]] double period() const { return m_period; }

    [[nodiscard]] double lowest() const { return m_lowest; }

    [[nodiscard]] double highest() const { return m_highest; }

    // How far a point may move for one step of its parameter, zero when that is
    // negligible everywhere (parameters far from zero may have steps as large
    // as the band).
    [[nodiscard]] double largestStep() const { return m_largestStep; }

    // The motion of the point of u for one step of u, or zero.
    [[nodiscard]] Point2 stepAt(double u) const {
        if (m_largestStep == 0.0) {
            return {0.0, 0.0};
        }
        const auto slope = localAt(u, u >= m_highest ? SpanSide::before : SpanSide::after).first;
        const double step = above(std::fabs(u)) - std::fabs(u);
        return {slope.x * step, slope.y * step};
    }

    // The length of that motion.
    [[nodiscard]] double slackOf(double u) const {
        const auto step = stepAt(u);
        return norm(step.x, step.y);
    }

    // The distance between the points of u and of v, or of u and p, less what
    // one step of each parameter may make up for.
    [[nodiscard]] double gap(double u, double v) const {
        return reduced(minus(at(u), at(v)), stepAt(u), stepAt(v));
    }

    [[nodiscard]] double gap(double u, Point2 p) const {
        return reduced(minus(at(u), p), stepAt(u), {0.0, 0.0});
    }

    // A point with its motion for one step of its parameter, or zero.
    struct Foot {
        Point2 point;
        Point2 step;
    };

    // The same distance between two such points.
    [[nodiscard]] static double gap(const Foot& a, const Foot& b) {
        return reduced(minus(a.point, b.point), a.step, b.step);
    }

    // The parameters where the stretches meet, in order.
    void setCuts(const std::vector<MonotoneStretch>& stretches) {
        m_cuts.clear();
        m_cuts.push_back(stretches.front().from);
        for (const auto& s : stretches) {
            m_cuts.push_back(s.to);
        }
        if (closed()) {
            std::vector<double> around;
            for (const double shift : {-m_period, 0.0, m_period}) {
                for (const double cut : m_cuts) {
                    around.push_back(cut + shift);
                }
            }
            std::sort(around.begin(), around.end());
            around.erase(std::unique(around.begin(), around.end()), around.end());
            m_cuts = std::move(around);
        }
        m_cutPoints.clear();
        for (const double cut : m_cuts) {
            m_cutPoints.push_back(at(cut));
        }
    }

    // The parameter in the useful interval, for a closed spline.
    [[nodiscard]] double wrapped(double u) const {
        if (!closed()) {
            return u;
        }
        if (u < m_spline->first) {
            return std::clamp(u + m_period, m_spline->first, m_spline->last);
        }
        if (u > m_spline->last) {
            return std::clamp(u - m_period, m_spline->first, m_spline->last);
        }
        return u;
    }

    // Intervals around the exact point.
    [[nodiscard]] IntervalPoint intervalsAt(double u) const {
        const double w = wrapped(u);
        if (w < m_spline->first) {
            return along(m_startRay, w);
        }
        if (w > m_spline->last) {
            return along(m_endRay, w);
        }
        return derivativesAt(*m_spline, w, 0, SpanSide::after).front();
    }

    [[nodiscard]] Point2 at(double u) const {
        const auto p = intervalsAt(u);
        return {p.x.centre, p.y.centre};
    }

    // The point and the first two derivatives on one side of u, in doubles.
    [[nodiscard]] Local localAt(double u, SpanSide side) const {
        double w = wrapped(u);
        if (closed()) {
            if (w == m_spline->first && side == SpanSide::before) {
                w = m_spline->last;
            } else if (w == m_spline->last && side == SpanSide::after) {
                w = m_spline->first;
            }
        }
        const bool onStart =
            w < m_spline->first || (w == m_spline->first && side == SpanSide::before && !closed());
        const bool onEnd =
            w > m_spline->last || (w == m_spline->last && side == SpanSide::after && !closed());
        if (onStart || onEnd) {
            const auto& ray = onStart ? m_startRay : m_endRay;
            const auto p = along(ray, w);
            return {{p.x.centre, p.y.centre}, {ray.dx.centre, ray.dy.centre}, {0.0, 0.0}};
        }
        const auto d = derivativesAt(*m_spline, w, 2, side);
        return {{d[0].x.centre, d[0].y.centre},
                {d[1].x.centre, d[1].y.centre},
                {d[2].x.centre, d[2].y.centre}};
    }

    // A box that holds every first derivative on [lo, hi], both one-sided ones
    // at its knots.
    [[nodiscard]] IntervalPoint slopesOn(double lo, double hi) const {
        std::optional<IntervalPoint> result;
        const auto add = [&result](const IntervalPoint& d) {
            result = result
                         ? IntervalPoint{intervalHull(result->x, d.x), intervalHull(result->y, d.y)}
                         : d;
        };
        forCurveParts(lo, hi,
                      [&](double a, double b) { add(envelope(*m_spline, a, b).derivative); });
        if (!closed() && lo < m_spline->first) {
            add({m_startRay.dx, m_startRay.dy});
        }
        if (!closed() && hi > m_spline->last) {
            add({m_endRay.dx, m_endRay.dy});
        }
        return result.value_or(IntervalPoint{exact::unknownInterval(), exact::unknownInterval()});
    }

    // The diagonal of the box of the control points of the curve on [a, b], in
    // doubles (their centres: the roundings of the coefficients would hide a
    // stretch as short as delta / 16). Beyond `most` it may be only that of a
    // part of them.
    [[nodiscard]] double extent(double a, double b, double most) const {
        if (!(a < b)) {
            return 0.0;
        }
        if (closed() && b - a >= m_period) {
            return kInfinity;
        }
        Box box;
        box.include(at(a));
        box.include(at(b));
        forCurveParts(a, b, [&](double lo, double hi) {
            const auto from = spanAt(*m_spline, lo, SpanSide::after);
            const auto to = std::max(from, spanAt(*m_spline, hi, SpanSide::before));
            for (auto i = from; i <= to && box.diagonal() <= most; ++i) {
                const auto& span = m_spline->spans[i];
                for (const auto& c : stretchCoefficients(*m_spline, i, std::max(lo, span.start),
                                                         std::min(hi, span.end))) {
                    box.include(Point2{c.x.centre / c.w.centre, c.y.centre / c.w.centre});
                }
            }
        });
        return box.diagonal();
    }

    // Whether the curve between a and b, in either order, stays within r.
    [[nodiscard]] bool within(double a, double b, double r) const {
        const double lo = std::min(a, b);
        const double hi = std::max(a, b);
        return lo == hi || within(lo, at(lo), hi, at(hi), r);
    }

    // The same with the points of lo < hi.
    [[nodiscard]] bool within(double lo, Point2 p, double hi, Point2 q, double r) const {
        const double most = r + slackOf(lo) + slackOf(hi);
        return distance(p, q) <= most && !(leaves(lo, p, r) < hi) && extent(lo, hi, most) <= most;
    }

    // The first cut after u, whose point is p, that is farther than r from p,
    // whatever the steps of the parameters; infinity when there is none. No
    // passage beyond it is the same as u within r.
    [[nodiscard]] double leaves(double u, Point2 p, double r) const {
        const double most = r + (2.0 * m_largestStep);
        for (auto k = stretchAt(u); k < m_cuts.size(); ++k) {
            if (distance(p, m_cutPoints[k]) > most) {
                return m_cuts[k];
            }
        }
        return kInfinity;
    }

    // The same, also through the start of a closed spline.
    [[nodiscard]] bool samePassage(double a, double b, double r) const {
        return samePassage(passageAt(a), passageAt(b), r);
    }

    [[nodiscard]] bool samePassage(const Passage& a, const Passage& b, double r) const {
        const auto& lo = a.parameter <= b.parameter ? a : b;
        const auto& hi = a.parameter <= b.parameter ? b : a;
        return lo.parameter == hi.parameter ||
               within(lo.parameter, lo.point, hi.parameter, hi.point, r) ||
               (closed() && within(hi.parameter, hi.point, lo.parameter + m_period, lo.point, r));
    }

    [[nodiscard]] Passage passageAt(double u) const { return {u, at(u)}; }

    [[nodiscard]] bool isCut(double u) const {
        return std::binary_search(m_cuts.begin(), m_cuts.end(), u);
    }

    // The place among the cuts of the stretch that holds u, the later of the two
    // at a cut.
    [[nodiscard]] std::size_t stretchAt(double u) const {
        return static_cast<std::size_t>(
            std::distance(m_cuts.begin(), std::upper_bound(m_cuts.begin(), m_cuts.end(), u)));
    }

    // The cut nearest to u within r along the curve, or u.
    [[nodiscard]] double snapped(double u, double r) const {
        const auto next = std::lower_bound(m_cuts.begin(), m_cuts.end(), u);
        if (next != m_cuts.end() && *next == u) {
            return u;
        }
        double best = u;
        double reach = kInfinity;
        const auto consider = [&](double cut) {
            const double most = r + slackOf(cut) + slackOf(u);
            if (distance(at(cut), at(u)) > most) {
                return;
            }
            const double length = extent(std::min(u, cut), std::max(u, cut), most);
            if (length <= most && length < reach) {
                best = cut;
                reach = length;
            }
        };
        if (next != m_cuts.begin()) {
            consider(*std::prev(next));
        }
        if (next != m_cuts.end()) {
            consider(*next);
        }
        return best;
    }

    // [lo, hi] divided at the cuts.
    [[nodiscard]] std::vector<double> dividedAtCuts(double lo, double hi) const {
        std::vector<double> result{lo};
        for (auto it = std::upper_bound(m_cuts.begin(), m_cuts.end(), lo);
             it != m_cuts.end() && *it < hi; ++it) {
            result.push_back(*it);
        }
        if (hi > lo) {
            result.push_back(hi);
        }
        return result;
    }

    // The point of [lo, hi] nearest to p: on every stretch the best of some
    // samples, then Newton steps within the stretch.
    [[nodiscard]] Nearest nearest(Point2 p, double lo, double hi) const {
        Nearest best{lo, distance(at(lo), p)};
        // An end that is exactly the point needs no search, which is at its
        // slowest where the curve stops there.
        if (best.distance == 0.0) {
            return best;
        }
        if (distance(at(hi), p) == 0.0) {
            return {hi, 0.0};
        }
        const auto bounds = dividedAtCuts(lo, hi);
        for (std::size_t i = 0; i + 1 < bounds.size(); ++i) {
            const auto here = nearestOnStretch(p, bounds[i], bounds[i + 1]);
            if (here.distance < best.distance) {
                best = here;
            }
        }
        if (m_largestStep > 0.0) {
            best.distance = gap(best.parameter, p);
        }
        return best;
    }

    // The direction of the curve on one side of u, not zero unless the curve
    // does not move there: the derivative, or a short chord where the curve
    // is slow. Nothing beyond an end.
    [[nodiscard]] std::optional<Point2> tangentAt(double u, SpanSide side) const {
        const bool before = side == SpanSide::before;
        if (!closed() && (before ? u <= m_lowest : u >= m_highest)) {
            return std::nullopt;
        }
        double other = before ? u - m_period : u + m_period;
        const auto next = before ? std::lower_bound(m_cuts.begin(), m_cuts.end(), u)
                                 : std::upper_bound(m_cuts.begin(), m_cuts.end(), u);
        if (before && next != m_cuts.begin()) {
            other = *std::prev(next);
        } else if (!before && next != m_cuts.end()) {
            other = *next;
        }
        const double length = std::fabs(other - u);
        const auto slope = localAt(u, side).first;
        const auto here = at(u);
        const auto chord = before ? minus(here, at(other)) : minus(at(other), here);
        if (norm(slope.x, slope.y) * length > kSlowTangent * norm(chord.x, chord.y)) {
            return slope;
        }
        const double step = u + ((other - u) * kChordFraction);
        return before ? minus(here, at(step)) : minus(at(step), here);
    }

    // The side of p with respect to the curve on [lo, hi]: 1 on the left, -1 on
    // the right, 0 when it is not certain (p on the curve within `noise`, or
    // beyond a free end).
    [[nodiscard]] int sideOf(Point2 p, double lo, double hi, double noise) const {
        const auto foot = nearest(p, lo, hi);
        if (!(foot.distance > noise)) {
            return 0;
        }
        const double u = foot.parameter;
        const auto d = minus(p, at(u));
        const auto arriving = tangentAt(u, SpanSide::before);
        const auto leaving = tangentAt(u, SpanSide::after);
        const auto beyondEnd = [&](const std::optional<Point2>& t, double sense) {
            return t && sense * dot(d, *t) > 0x1p-10 * foot.distance * norm(t->x, t->y);
        };
        if ((!arriving && beyondEnd(leaving, -1.0)) || (!leaving && beyondEnd(arriving, 1.0))) {
            return 0;
        }
        const auto turn = [&](const std::optional<Point2>& t) {
            if (!t) {
                return 0;
            }
            const double c = cross(*t, d);
            if (!(std::fabs(c) > noise * norm(t->x, t->y))) {
                return 0;
            }
            return c > 0.0 ? 1 : -1;
        };
        const int one = turn(arriving);
        const int two = turn(leaving);
        if (one * two < 0) {
            return 0;
        }
        return one != 0 ? one : two;
    }

private:
    struct Ray {
        double parameter = 0.0;
        Interval x;
        Interval y;
        Interval dx;
        Interval dy;
    };

    // The least |e + s a + t b| for s and t in [-1, 1], about.
    static double reduced(Point2 e, Point2 a, Point2 b) {
        for (int round = 0; round < 4; ++round) {
            for (const auto& way : {a, b}) {
                const double square = dot(way, way);
                if (square > 0.0) {
                    const double s = std::clamp(-dot(e, way) / square, -1.0, 1.0);
                    e = {e.x + (s * way.x), e.y + (s * way.y)};
                }
            }
        }
        return norm(e.x, e.y);
    }

    static IntervalPoint along(const Ray& ray, double u) {
        const auto t = exact::intervalOf(u) - exact::intervalOf(ray.parameter);
        return {ray.x + (t * ray.dx), ray.y + (t * ray.dy)};
    }

    // Calls visit(a, b) on the parts of [lo, hi] on the curve, in its own
    // parameters.
    template <typename Visit>
    void forCurveParts(double lo, double hi, const Visit& visit) const {
        const double first = m_spline->first;
        const double last = m_spline->last;
        const auto part = [&](double shift) {
            const double a = std::clamp(lo - shift, first, last);
            const double b = std::clamp(hi - shift, first, last);
            if (a < b) {
                visit(a, b);
            }
        };
        if (closed()) {
            part(-m_period);
        }
        part(0.0);
        if (closed()) {
            part(m_period);
        }
    }

    [[nodiscard]] Nearest nearestOnStretch(Point2 p, double a, double b) const {
        std::array<Nearest, kNearestSamples + 1> samples;
        for (int k = 0; k <= kNearestSamples; ++k) {
            const double part = static_cast<double>(k) / kNearestSamples;
            const double u = k == kNearestSamples ? b : a + ((b - a) * part);
            samples.at(static_cast<std::size_t>(k)) = {u, distance(at(u), p)};
        }
        const auto nearer = [](const Nearest& one, const Nearest& two) {
            return one.distance < two.distance;
        };
        const auto first = static_cast<std::size_t>(std::distance(
            samples.begin(), std::min_element(samples.begin(), samples.end(), nearer)));
        const auto before = first == 0 ? first : first - 1;
        const auto after = std::min(first + 1, samples.size() - 1);
        const auto sample = samples.at(first);
        auto best = sample;
        improve(p, samples.at(before).parameter, samples.at(after).parameter, best);
        if (best.parameter != sample.parameter || best.distance == 0.0) {
            return best;
        }
        // The sample itself is a minimum: next to a cusp a tiny one may hide
        // the nearest point, which is then between it and a sample beside it.
        for (const auto& [from, side] : {std::pair{before, true}, std::pair{after, false}}) {
            if (from == first) {
                continue;
            }
            auto other = samples.at(from);
            const double beside = other.parameter;
            improve(p, side ? beside : sample.parameter, side ? sample.parameter : beside, other);
            best = std::min(best, other, nearer);
        }
        return best;
    }

    // Newton steps on the distance from p, within [lo, hi], where the distance
    // has a minimum around best: a bisection where a step is not good (at a
    // stationary point the distance has no slope, wherever p is).
    void improve(Point2 p, double lo, double hi, Nearest& best) const {
        const double end = hi;
        double u = best.parameter;
        // The ends where the distance is known to grow outwards.
        bool lowSeen = false;
        bool highSeen = false;
        for (int step = 0; step < kNewtonSteps && lo < hi; ++step) {
            const auto local = localAt(u, u == end ? SpanSide::before : SpanSide::after);
            const auto e = minus(local.point, p);
            const double d = norm(e.x, e.y);
            if (d < best.distance) {
                best = {u, d};
            }
            const double speed = dot(local.first, local.first);
            const double pull = dot(e, local.first);
            if (d == 0.0 || (pull == 0.0 && speed > 0.0)) {
                return;
            }
            if (pull > 0.0) {
                hi = u;
                highSeen = true;
            } else if (pull < 0.0) {
                lo = u;
                lowSeen = true;
            }
            const double slope = speed + dot(e, local.second);
            double next = u - (pull / (slope > 0.0 ? slope : speed));
            if (pull == 0.0 || !std::isfinite(next) || (lowSeen && next <= lo) ||
                (highSeen && next >= hi)) {
                next = middleOf(lo, hi);
            }
            next = std::clamp(next, lo, hi);
            if (next == u) {
                return;
            }
            u = next;
        }
        const double d = distance(at(u), p);
        if (d < best.distance) {
            best = {u, d};
        }
    }

    const SplineMeaning* m_spline;
    double m_period;
    double m_lowest;
    double m_highest;
    double m_largestStep = 0.0;
    Ray m_startRay;
    Ray m_endRay;
    std::vector<double> m_cuts;
    std::vector<Point2> m_cutPoints;
};

// --- The monotone stretches ------------------------------------------------------

struct Turn {
    ParameterInterval interval;
    double cut = 0.0;
};

// The turns of a coordinate along a span.
struct Turns {
    // The sign of the derivative before the first turn, 0 when it is never
    // known (the coordinate moves by less than the sag).
    int sign = 0;
    std::vector<Turn> list;
    double sag = 0.0;
    // The last sign seen, and up to where.
    int last = 0;
    double until = 0.0;

    // The sign known on [lo, hi], after everything seen so far.
    void see(int known, double lo, double hi) {
        if (last == 0) {
            sign = known;
        } else if (known != last) {
            list.push_back(Turn{{until, lo}, middleOf(until, lo)});
        }
        last = known;
        until = hi;
    }
};

// The coordinates of a homogeneous stretch as polynomials.
struct Slopes {
    BernsteinPolynomial x;
    BernsteinPolynomial y;
    double weightBelow = 1.0;
    double weightAbove = 1.0;
};

BernsteinPolynomial polynomialOf(double lo, double hi,
                                 const std::vector<HomogeneousInterval>& points,
                                 Interval HomogeneousInterval::*coordinate) {
    std::vector<Interval> values;
    values.reserve(points.size());
    for (const auto& p : points) {
        values.push_back(p.*coordinate);
    }
    return {lo, hi, std::move(values)};
}

// The numerators of x' and y' on [lo, hi] of a span (see the top of this file).
Slopes slopesOf(const SplineMeaning& spline, std::size_t span, double lo, double hi) {
    const auto rest = static_cast<std::size_t>(spline.spline.degree) - 1;
    std::vector<HomogeneousInterval> derivative;
    std::vector<double> arguments(rest);
    for (std::size_t j = 0; j <= rest; ++j) {
        for (std::size_t k = 0; k < rest; ++k) {
            arguments[k] = k < rest - j ? lo : hi;
        }
        derivative.push_back(blossom(spline, span, arguments, 1));
    }
    auto dx = polynomialOf(lo, hi, derivative, &HomogeneousInterval::x);
    auto dy = polynomialOf(lo, hi, derivative, &HomogeneousInterval::y);
    if (spline.spline.weights.empty()) {
        return {std::move(dx), std::move(dy)};
    }
    const auto points = stretchCoefficients(spline, span, lo, hi);
    const auto x = polynomialOf(lo, hi, points, &HomogeneousInterval::x);
    const auto y = polynomialOf(lo, hi, points, &HomogeneousInterval::y);
    const auto w = polynomialOf(lo, hi, points, &HomogeneousInterval::w);
    const auto dw = polynomialOf(lo, hi, derivative, &HomogeneousInterval::w);
    const auto weights = range(w);
    return {(dx * w) - (x * dw), (dy * w) - (y * dw), weights.lower, weights.upper};
}

double largestRadius(const BernsteinPolynomial& p) {
    double largest = 0.0;
    for (const auto& c : p.coefficients()) {
        largest = std::max(largest, exact::isKnown(c) ? c.radius : kInfinity);
    }
    return largest;
}

// Reads the signs of a derivative on one part of a span, in order.
void readSigns(const BernsteinPolynomial& p, double threshold, Turns& turns) {
    const auto gap = [&](double a, double b) {
        if (!(a < b)) {
            return;
        }
        if (const auto sign = exact::certainSign(valueAt(p, middleOf(a, b)))) {
            turns.see(signOf(*sign), a, b);
        }
    };
    double until = p.lower();
    for (const auto& root : roots(p, threshold)) {
        gap(until, root.lower);
        until = root.upper;
        if (root.kind != BernsteinRootKind::simple) {
            continue;
        }
        const auto found = narrowed(p, root, 0.0);
        const int slope = signOf(found.slope);
        // At an end of the part the polynomial says nothing beyond it.
        if (found.upper > p.lower()) {
            turns.see(-slope, found.lower, found.lower);
        }
        if (found.lower < p.upper()) {
            turns.see(slope, found.upper, found.upper);
        }
    }
    gap(until, p.upper());
}

struct SpanTurns {
    Turns x;
    Turns y;
};

SpanTurns turnsOf(const SplineMeaning& spline, std::size_t index, double delta) {
    struct Task {
        double lo;
        double hi;
        int depth;
    };

    SpanTurns result;
    const auto& span = spline.spans[index];
    const auto degree = static_cast<std::size_t>(spline.spline.degree);
    // A coordinate that is the same double in every control point is constant.
    bool movesX = false;
    bool movesY = false;
    const auto origin = spline.spline.controlPoints[span.knot - degree];
    for (std::size_t i = span.knot - degree; i <= span.knot; ++i) {
        movesX = movesX || spline.spline.controlPoints[i].x != origin.x;
        movesY = movesY || spline.spline.controlPoints[i].y != origin.y;
    }
    const double length = span.end - span.start;
    std::vector<Task> tasks{{span.start, span.end, 0}};
    while (!tasks.empty()) {
        const auto task = tasks.back();
        tasks.pop_back();
        const auto slopes = slopesOf(spline, index, task.lo, task.hi);
        const double middle = middleOf(task.lo, task.hi);
        const bool uneven = !(slopes.weightAbove <= kWeightRatio * slopes.weightBelow);
        if (uneven && task.depth < kMaxWeightDepth && task.lo < middle && middle < task.hi) {
            tasks.push_back({middle, task.hi, task.depth + 1});
            tasks.push_back({task.lo, middle, task.depth + 1});
            continue;
        }
        const double scale = slopes.weightBelow * slopes.weightBelow / length;
        const auto read = [&](const BernsteinPolynomial& p, Turns& turns) {
            const double threshold =
                std::max(kSagFraction * delta * scale, kRadiusFactor * largestRadius(p));
            turns.sag = std::max(turns.sag, threshold / scale);
            readSigns(p, threshold, turns);
        };
        if (movesX) {
            read(slopes.x, result.x);
        }
        if (movesY) {
            read(slopes.y, result.y);
        }
    }
    return result;
}

// The direction of a coordinate on a stretch that starts at `from`.
int directionFrom(const Turns& turns, double from) {
    int sign = turns.sign;
    for (const auto& turn : turns.list) {
        if (turn.cut <= from) {
            sign = -sign;
        }
    }
    return sign;
}

void setBox(MonotoneStretch& stretch, const Track& track, double growX, double growY) {
    Box box;
    for (const double u : {stretch.from, stretch.to}) {
        const auto p = track.intervalsAt(u);
        box.include(p.x, p.y);
    }
    stretch.minX = below(box.minX - growX);
    stretch.maxX = above(box.maxX + growX);
    stretch.minY = below(box.minY - growY);
    stretch.maxY = above(box.maxY + growY);
}

void appendSpan(const Track& track, std::size_t index, double delta,
                std::vector<MonotoneStretch>& stretches) {
    const auto& spline = track.spline();
    const auto& span = spline.spans[index];
    MonotoneStretch stretch;
    stretch.span = index;
    stretch.from = span.start;
    stretch.to = span.end;
    stretch.start = {span.start, span.start};
    stretch.end = {span.end, span.end};
    if (span.constant) {
        stretch.constant = true;
        setBox(stretch, track, 0.0, 0.0);
        stretches.push_back(stretch);
        return;
    }
    auto turns = turnsOf(spline, index, delta);
    std::vector<Turn*> all;
    for (auto* list : {&turns.x.list, &turns.y.list}) {
        for (auto& turn : *list) {
            all.push_back(&turn);
        }
    }
    std::stable_sort(all.begin(), all.end(),
                     [](const Turn* a, const Turn* b) { return a->cut < b->cut; });
    const double merge = std::max({kMergeFraction * delta, turns.x.sag, turns.y.sag});
    std::vector<Turn> cuts;
    for (auto* turn : all) {
        if (track.within(span.start, turn->cut, merge)) {
            turn->cut = span.start;
        } else if (track.within(turn->cut, span.end, merge)) {
            turn->cut = span.end;
        } else if (!cuts.empty() && track.within(cuts.back().cut, turn->cut, merge)) {
            auto& last = cuts.back();
            last.interval.lower = std::min(last.interval.lower, turn->interval.lower);
            last.interval.upper = std::max(last.interval.upper, turn->interval.upper);
            turn->cut = last.cut;
        } else {
            cuts.push_back(*turn);
        }
    }
    cuts.push_back(Turn{{span.end, span.end}, span.end});
    for (const auto& cut : cuts) {
        stretch.to = cut.cut;
        stretch.end = cut.interval;
        stretch.alongX = directionFrom(turns.x, stretch.from);
        stretch.alongY = directionFrom(turns.y, stretch.from);
        setBox(stretch, track, turns.x.sag + merge, turns.y.sag + merge);
        stretches.push_back(stretch);
        stretch.from = stretch.to;
        stretch.start = stretch.end;
    }
}

int directionOf(double value) {
    if (value == 0.0) {
        return 0;
    }
    return value > 0.0 ? 1 : -1;
}

MonotoneStretch rayStretch(const Track& track, SelfPart part) {
    const auto& spline = track.spline();
    const bool atEnd = part == SelfPart::endRay;
    MonotoneStretch stretch;
    stretch.part = part;
    stretch.span = atEnd ? spline.spans.size() - 1 : 0;
    stretch.from = atEnd ? spline.last : track.lowest();
    stretch.to = atEnd ? track.highest() : spline.first;
    stretch.start = {stretch.from, stretch.from};
    stretch.end = {stretch.to, stretch.to};
    const auto velocity = track.localAt(atEnd ? stretch.to : stretch.from, SpanSide::after).first;
    stretch.alongX = directionOf(velocity.x);
    stretch.alongY = directionOf(velocity.y);
    setBox(stretch, track, 0.0, 0.0);
    return stretch;
}

std::vector<MonotoneStretch> stretchesOf(const Track& track, double delta) {
    std::vector<MonotoneStretch> result;
    const auto& spline = track.spline();
    if (track.lowest() < spline.first) {
        result.push_back(rayStretch(track, SelfPart::startRay));
    }
    for (std::size_t i = 0; i < spline.spans.size(); ++i) {
        appendSpan(track, i, delta, result);
    }
    if (track.highest() > spline.last) {
        result.push_back(rayStretch(track, SelfPart::endRay));
    }
    return result;
}

// --- The pairs of stretches ------------------------------------------------------

// Fills the description of a spline with one span, [first, last], after its
// data.
void describe(SplineMeaning& arc, std::size_t knot, double first, double last) {
    arc.first = first;
    arc.last = last;
    arc.lastUsed = arc.spline.controlPoints.size() - 1;
    arc.magnitude = splineMagnitude(arc.spline);
    BezierSpan span;
    span.knot = knot;
    span.start = first;
    span.end = last;
    arc.spans.push_back(span);
    arc.spans.front().points = stretchCoefficients(arc, 0, first, last);
}

// A stretch as a spline of its own (see the top of this file). Only the fields
// that nearPairs(), envelope(), derivativesAt() and stretchCoefficients() read
// are set: the ends (SplineEnd) are not.
SplineMeaning arcOf(const Track& track, const MonotoneStretch& stretch) {
    SplineMeaning arc;
    std::size_t knot = 1;
    if (stretch.part == SelfPart::curve) {
        const auto& spline = track.spline();
        const auto degree = static_cast<std::size_t>(spline.spline.degree);
        const auto from = spline.spans[stretch.span].knot - degree;
        knot = degree;
        arc.spline.degree = spline.spline.degree;
        for (std::size_t i = from; i <= from + degree; ++i) {
            arc.spline.controlPoints.push_back(spline.spline.controlPoints[i]);
            arc.weights.push_back(spline.weights[i]);
        }
        if (!spline.spline.weights.empty()) {
            arc.spline.weights = arc.weights;
        }
        for (std::size_t i = from; i <= from + (2 * degree) + 1; ++i) {
            arc.spline.knots.push_back(spline.spline.knots[i]);
        }
    } else {
        arc.spline.degree = 1;
        arc.spline.knots = {stretch.from, stretch.from, stretch.to, stretch.to};
        arc.spline.controlPoints = {track.at(stretch.from), track.at(stretch.to)};
        arc.weights = {1.0, 1.0};
    }
    describe(arc, knot, stretch.from, stretch.to);
    return arc;
}

PathCurve pathOf(const SplineMeaning& arc) {
    PathCurve curve;
    curve.start = arc.first;
    curve.end = arc.last;
    curve.lowerLimit = arc.first;
    curve.upperLimit = arc.last;
    const auto* s = &arc;
    curve.enclose = [s](double lo, double hi) {
        const auto e = envelope(*s, lo, hi);
        return PathEnclosure{e.point.x, e.point.y, e.derivative.x, e.derivative.y};
    };
    curve.evaluate = [s](double u) {
        const auto d = derivativesAt(*s, u, 1, SpanSide::after);
        return PathEnclosure{d[0].x, d[0].y, d[1].x, d[1].y};
    };
    return curve;
}

// Whether the stretches from i to j (indices into `moving`, going round a
// closed spline when j < i) go on in one direction, on at most two spans (see
// the top of this file).
bool goesOn(const std::vector<MonotoneStretch>& stretches, const std::vector<std::size_t>& moving,
            std::size_t i, std::size_t j) {
    struct Way {
        int along = 0;
        bool same = true;

        void take(int next) {
            same = same && along * next >= 0;
            along = along == 0 ? next : along;
        }
    };

    Way x;
    Way y;
    int spans = 1;
    for (std::size_t k = i;; k = (k + 1) % moving.size()) {
        const auto& here = stretches[moving[k]];
        x.take(here.alongX);
        y.take(here.alongY);
        if (k == j) {
            break;
        }
        const auto& next = stretches[moving[(k + 1) % moving.size()]];
        if (next.span != here.span || next.part != here.part) {
            ++spans;
        }
        if (spans > 2 || (!x.same && !y.same)) {
            return false;
        }
    }
    return (x.same && x.along != 0) || (y.same && y.along != 0);
}

double gapOf(const MonotoneStretch& a, const MonotoneStretch& b) {
    const double x = std::max({0.0, a.minX - b.maxX, b.minX - a.maxX});
    const double y = std::max({0.0, a.minY - b.maxY, b.minY - a.maxY});
    return norm(x, y);
}

// The band of a pair (spline_self.hpp, "Band").
double bandOf(const MonotoneStretch& a, const MonotoneStretch& b, double magnitude) {
    if (a.part != SelfPart::curve || b.part != SelfPart::curve) {
        for (const double c : {std::max(a.minX, b.minX), std::min(a.maxX, b.maxX),
                               std::max(a.minY, b.minY), std::min(a.maxY, b.maxY)}) {
            magnitude = std::max(magnitude, std::fabs(c));
        }
    }
    return kRelativeSplineBand * magnitude;
}

struct Zone {
    PathBox box;
    double delta = 0.0;
};

// A stretch shared by two arcs: [a0, a1] on the first, and the parameters that
// correspond to its two ends on the second (b0 > b1 when it runs against).
struct Piece {
    double a0 = 0.0;
    double a1 = 0.0;
    double b0 = 0.0;
    double b1 = 0.0;
    double delta = 0.0;

    [[nodiscard]] bool reversed() const { return b0 > b1; }

    [[nodiscard]] double lowB() const { return std::min(b0, b1); }

    [[nodiscard]] double highB() const { return std::max(b0, b1); }
};

struct Search {
    std::vector<Zone> crossings;
    std::vector<Zone> zones;
    std::vector<Piece> pieces;
};

void extend(PathBox& box, const PathBox& other) {
    box.firstLower = std::min(box.firstLower, other.firstLower);
    box.firstUpper = std::max(box.firstUpper, other.firstUpper);
    box.secondLower = std::min(box.secondLower, other.secondLower);
    box.secondUpper = std::max(box.secondUpper, other.secondUpper);
}

// The group of zones as a shared piece, when it is one (see the top).
std::optional<Piece> sharedPiece(const Track& track, const PathBox& box, double delta) {
    const auto origin = track.at(box.firstLower);
    double spread = distance(origin, track.at(box.firstUpper));
    double firstFoot = 0.0;
    double lastFoot = 0.0;
    for (int i = 1; i <= kSharedSamples; ++i) {
        const double u = box.firstLower + ((box.firstUpper - box.firstLower) *
                                           (static_cast<double>(i) / (kSharedSamples + 1)));
        const auto p = track.at(u);
        spread = std::max(spread, distance(origin, p));
        const auto foot = track.nearest(p, box.secondLower, box.secondUpper);
        if (!(foot.distance <= kSharedFraction * delta)) {
            return std::nullopt;
        }
        if (i == 1) {
            firstFoot = foot.parameter;
        }
        lastFoot = foot.parameter;
    }
    if (!(spread > delta)) {
        return std::nullopt;
    }
    const bool reversed = firstFoot > lastFoot;
    // At each end, the parameter of the arc that ends there and its nearest
    // point on the other: the pair whose points are nearer.
    const auto endOf = [&](double u, double v) {
        const auto onSecond = track.nearest(track.at(u), box.secondLower, box.secondUpper);
        const auto onFirst = track.nearest(track.at(v), box.firstLower, box.firstUpper);
        const auto pair = onSecond.distance <= onFirst.distance ? std::pair{u, onSecond.parameter}
                                                                : std::pair{onFirst.parameter, v};
        return std::pair{track.snapped(pair.first, delta), track.snapped(pair.second, delta)};
    };
    const auto low = endOf(box.firstLower, reversed ? box.secondUpper : box.secondLower);
    const auto high = endOf(box.firstUpper, reversed ? box.secondLower : box.secondUpper);
    const bool ordered =
        low.first < high.first && (reversed ? high.second < low.second : low.second < high.second);
    const auto arcEnds = [&](const std::pair<double, double>& at) {
        return track.isCut(at.first) || track.isCut(at.second);
    };
    if (!ordered || !arcEnds(low) || !arcEnds(high)) {
        return std::nullopt;
    }
    return Piece{low.first, high.first, low.second, high.second, delta};
}

// --- The groups of near zones ------------------------------------------------------

// A zone with the points at the ends of its intervals.
struct Placed {
    PathBox box;
    Point2 firstLow;
    Point2 firstHigh;
    Point2 secondLow;
    Point2 secondHigh;
    // Where the curve has left the upper end of each interval (Track::leaves()):
    // beyond, no zone touches this one.
    double firstLeft = kInfinity;
    double secondLeft = kInfinity;
    // How far each of those points may move for one step of its parameter
    // (Track::slackOf()).
    double firstLowSlack = 0.0;
    double firstHighSlack = 0.0;
    double secondLowSlack = 0.0;
    double secondHighSlack = 0.0;
};

struct ZoneGroup {
    std::vector<Placed> zones;
    PathBox box;
    double delta = 0.0;
};

Placed withSlack(const Track& track, Placed zone) {
    zone.firstLowSlack = track.slackOf(zone.box.firstLower);
    zone.firstHighSlack = track.slackOf(zone.box.firstUpper);
    zone.secondLowSlack = track.slackOf(zone.box.secondLower);
    zone.secondHighSlack = track.slackOf(zone.box.secondUpper);
    return zone;
}

Placed placed(const Track& track, const PathBox& box) {
    Placed zone;
    zone.box = box;
    zone.firstLow = track.at(box.firstLower);
    zone.firstHigh = track.at(box.firstUpper);
    zone.secondLow = track.at(box.secondLower);
    zone.secondHigh = track.at(box.secondUpper);
    return withSlack(track, zone);
}

// The zone seen with its branches swapped, the first one moved by `one` and the
// second by `two` around a closed spline.
Placed swappedZone(const Track& track, const Placed& z, double one, double two) {
    Placed zone;
    zone.box = {z.box.secondLower + one, z.box.secondUpper + one, z.box.firstLower + two,
                z.box.firstUpper + two};
    zone.firstLow = z.secondLow;
    zone.firstHigh = z.secondHigh;
    zone.secondLow = z.firstLow;
    zone.secondHigh = z.firstHigh;
    zone.firstLeft = z.secondLeft + one;
    zone.secondLeft = z.firstLeft + two;
    return withSlack(track, zone);
}

// Whether two zones touch along the curve, within r, on both branches.
bool touch(const Track& track, const Placed& a, const Placed& b, double r) {
    const auto& p = a.box;
    const auto& q = b.box;
    if (q.firstLower > a.firstLeft || p.firstLower > b.firstLeft || q.secondLower > a.secondLeft ||
        p.secondLower > b.secondLeft) {
        return false;
    }
    // Far points are left out as Track::within() would, without computing again
    // how far a step moves each of them.
    const auto next = [&](double lo, Point2 low, double lowSlack, double hi, Point2 high,
                          double highSlack) {
        return distance(low, high) <= r + lowSlack + highSlack &&
               track.within(lo, low, hi, high, r);
    };
    const auto first = [&](const Placed& before, const Placed& after) {
        return next(before.box.firstUpper, before.firstHigh, before.firstHighSlack,
                    after.box.firstLower, after.firstLow, after.firstLowSlack);
    };
    const auto second = [&](const Placed& before, const Placed& after) {
        return next(before.box.secondUpper, before.secondHigh, before.secondHighSlack,
                    after.box.secondLower, after.secondLow, after.secondLowSlack);
    };
    const bool firstMeets = p.firstLower <= q.firstUpper && q.firstLower <= p.firstUpper;
    if (!firstMeets && !(p.firstUpper < q.firstLower ? first(a, b) : first(b, a))) {
        return false;
    }
    const bool secondMeets = p.secondLower <= q.secondUpper && q.secondLower <= p.secondUpper;
    return secondMeets || (p.secondUpper < q.secondLower ? second(a, b) : second(b, a));
}

// The groups of zones that touch, also around the seam of a closed spline when
// `around` says so.
std::vector<ZoneGroup> groupsOf(const Track& track, const std::vector<Zone>& zones, bool around) {
    double most = 0.0;
    for (const auto& z : zones) {
        most = std::max(most, kTouchFraction * z.delta);
    }
    // Each zone, then the same zone around the seam.
    std::vector<std::vector<Placed>> forms;
    forms.reserve(zones.size());
    for (const auto& z : zones) {
        auto here = placed(track, z.box);
        here.firstLeft = track.leaves(z.box.firstUpper, here.firstHigh, most);
        here.secondLeft = track.leaves(z.box.secondUpper, here.secondHigh, most);
        forms.push_back({here});
        if (around) {
            forms.back().push_back(swappedZone(track, here, -track.period(), 0.0));
            forms.back().push_back(swappedZone(track, here, 0.0, track.period()));
        }
    }
    std::vector<bool> taken(zones.size(), false);
    std::vector<ZoneGroup> groups;
    for (std::size_t start = 0; start < zones.size(); ++start) {
        if (taken[start]) {
            continue;
        }
        taken[start] = true;
        const auto& whole = forms[start].front();
        ZoneGroup group{{whole}, whole.box, zones[start].delta};
        for (std::size_t k = 0; k < group.zones.size(); ++k) {
            const auto from = group.zones[k];
            for (std::size_t i = 0; i < zones.size(); ++i) {
                if (taken[i]) {
                    continue;
                }
                const double r = kTouchFraction * zones[i].delta;
                for (const auto& form : forms[i]) {
                    if (touch(track, from, form, r)) {
                        taken[i] = true;
                        group.zones.push_back(form);
                        extend(group.box, form.box);
                        group.delta = std::max(group.delta, zones[i].delta);
                        break;
                    }
                }
            }
        }
        groups.push_back(std::move(group));
    }
    return groups;
}

// --- Regular common points -----------------------------------------------------------

struct Pair {
    double u = 0.0;
    double v = 0.0;
    double distance = kInfinity;
};

// A common point of the two branches in a box: Newton steps from (u, v), kept
// within the box; the parameters with the smallest distance.
Pair refined(const Track& track, const PathBox& box, double u, double v) {
    Pair best{u, v, distance(track.at(u), track.at(v))};
    for (int step = 0; step < kNewtonSteps; ++step) {
        const auto p = track.localAt(u, u == box.firstUpper ? SpanSide::before : SpanSide::after);
        const auto q = track.localAt(v, v == box.secondUpper ? SpanSide::before : SpanSide::after);
        // C'(u) du - C'(v) dv = C(v) - C(u).
        const auto r = minus(q.point, p.point);
        const double det = cross(q.first, p.first);
        if (!(std::fabs(det) > 0.0) || !std::isfinite(det)) {
            break;
        }
        const double du = cross(q.first, r) / det;
        const double dv = cross(p.first, r) / det;
        const double nextU = std::clamp(u + du, box.firstLower, box.firstUpper);
        const double nextV = std::clamp(v + dv, box.secondLower, box.secondUpper);
        if (!std::isfinite(nextU) || !std::isfinite(nextV) || (nextU == u && nextV == v)) {
            break;
        }
        u = nextU;
        v = nextV;
        const double d = distance(track.at(u), track.at(v));
        if (d < best.distance) {
            best = {u, v, d};
        }
    }
    best.distance = std::min(best.distance, track.gap(best.u, best.v));
    return best;
}

// The Krawczyk step for F(u, v) = C(u) - C(v) around an approximate solution m,
// with Y the inverse (in doubles) of the Jacobian [C'(u), -C'(v)] there. On the
// box X of half-widths (r, s), with D a box that holds the derivatives of each
// branch on it, F(z) - F(m) = J (z - m) for a J whose columns are averages of
// derivatives, so with columns in D (also across a knot, where C is only
// Lipschitz). So z - Y F(z) lies in m - Y F(m) + (I - Y D)(X - m); when this is
// strictly inside X, z -> z - Y F(z) maps X into itself and has a fixed point,
// a zero of F (Y is regular, or I - Y D could not be that small). In the norm
// max(|u| / r, |v| / s) the rows of I - Y D sum to less than one, so the zero
// is the only one in X. Returns the image, which holds it.
std::optional<PathBox> certify(const Track& track, double u, double v) {
    const auto a = track.localAt(u, SpanSide::after).first;
    const auto b = track.localAt(v, SpanSide::after).first;
    const double det = cross(b, a);
    if (!(std::fabs(det) > 0.0) || !std::isfinite(1.0 / det)) {
        return std::nullopt;
    }
    // The inverse of [a.x -b.x; a.y -b.y], of determinant b x a.
    const auto y11 = exact::intervalOf(-b.y / det);
    const auto y12 = exact::intervalOf(b.x / det);
    const auto y21 = exact::intervalOf(-a.y / det);
    const auto y22 = exact::intervalOf(a.x / det);
    const auto p = track.intervalsAt(u);
    const auto q = track.intervalsAt(v);
    const auto fx = p.x - q.x;
    const auto fy = p.y - q.y;
    const double errorU = magnitudeAbove((y11 * fx) + (y12 * fy));
    const double errorV = magnitudeAbove((y21 * fx) + (y22 * fy));
    // Not smaller than a few steps of the parameters of the whole curve: a
    // solution at a parameter zero has an error of zero there.
    const double largest = std::max(std::fabs(track.lowest()), std::fabs(track.highest()));
    const double least = 4.0 * (above(largest) - largest);
    double r = std::max(2.0 * errorU, least);
    double s = std::max(2.0 * errorV, least);
    const auto one = exact::intervalOf(1.0);
    for (int step = 0; step < kCertifySteps; ++step) {
        const bool inside = track.closed() || (u - r >= track.lowest() && v + s <= track.highest());
        if (!inside || !(u + r < v - s) || !std::isfinite(r) || !std::isfinite(s)) {
            return std::nullopt;
        }
        const auto du = track.slopesOn(below(u - r), above(u + r));
        const auto dv = track.slopesOn(below(v - s), above(v + s));
        const double m11 = magnitudeAbove(one - ((y11 * du.x) + (y12 * du.y)));
        const double m12 = magnitudeAbove((y11 * dv.x) + (y12 * dv.y));
        const double m21 = magnitudeAbove((y21 * du.x) + (y22 * du.y));
        const double m22 = magnitudeAbove(one + ((y21 * dv.x) + (y22 * dv.y)));
        const double reachU = (errorU + (m11 * r) + (m12 * s)) * (1.0 + 0x1p-40);
        const double reachV = (errorV + (m21 * r) + (m22 * s)) * (1.0 + 0x1p-40);
        if (reachU < r && reachV < s) {
            return PathBox{below(u - reachU), above(u + reachU), below(v - reachV),
                           above(v + reachV)};
        }
        r *= 2.0;
        s *= 2.0;
    }
    return std::nullopt;
}

// --- The pairs, the clear crossings first --------------------------------------------

// A part of an arc: a hull of it (its control points), and a box that holds its
// first derivatives.
struct Part {
    double lo = 0.0;
    double hi = 0.0;
    std::vector<IntervalPoint> hull;
    std::vector<double> weights;
    // The largest error of a control point, and the largest relative error of
    // a weight.
    double error = 0.0;
    double weightError = 0.0;
    IntervalPoint slopes;
    // Bounds of the length of the first derivative.
    ParameterInterval speeds;
    double diagonal = 0.0;
    int depth = 0;
    // The index of its lower half, the upper one next to it; 0 when it is not
    // divided yet.
    std::size_t halves = 0;
};

struct Arc {
    SplineMeaning meaning;
    // The whole arc first.
    std::vector<Part> parts;
};

Interval between(double low, double high) {
    if (!std::isfinite(low) || !std::isfinite(high)) {
        return exact::unknownInterval();
    }
    const double centre = (0.5 * low) + (0.5 * high);
    return {centre, above(std::max(high - centre, centre - low))};
}

IntervalPoint hullOf(const IntervalPoint& a, const IntervalPoint& b) {
    return {intervalHull(a.x, b.x), intervalHull(a.y, b.y)};
}

// Bounds of the length of the vectors whose coordinates are two polynomials.
// Along the diagonal of the quadrant where a monotone arc runs it is at least
// their projection, and no box of the vectors is needed.
ParameterInterval lengthsOf(const BernsteinPolynomial& x, const BernsteinPolynomial& y) {
    const auto& xs = x.coefficients();
    const auto& ys = y.coefficients();
    double sumX = 0.0;
    double sumY = 0.0;
    for (std::size_t i = 0; i < xs.size(); ++i) {
        sumX += xs[i].centre;
        sumY += ys[i].centre;
    }
    double least = kInfinity;
    double most = 0.0;
    for (std::size_t i = 0; i < xs.size(); ++i) {
        const auto along = (sumX < 0.0 ? -xs[i] : xs[i]) + (sumY < 0.0 ? -ys[i] : ys[i]);
        least = std::min(least, lowerOf(along));
        most = std::max(most, norm(magnitudeAbove(xs[i]), magnitudeAbove(ys[i])));
    }
    // Less than 1 / sqrt(2), and room for the roundings.
    return {std::max(0.0, 0.7 * least), above(above(above(most)))};
}

Part partOf(const SplineMeaning& arc, double lo, double hi, int depth) {
    Part part;
    part.lo = lo;
    part.hi = hi;
    part.depth = depth;
    Box box;
    for (const auto& c : stretchCoefficients(arc, 0, lo, hi)) {
        const IntervalPoint p{exact::quotient(c.x, c.w), exact::quotient(c.y, c.w)};
        part.hull.push_back(p);
        part.weights.push_back(c.w.centre);
        part.error = std::max(part.error, norm(p.x.radius, p.y.radius));
        part.weightError = std::max(part.weightError, c.w.radius / lowerOf(c.w));
        box.include(Point2{p.x.centre, p.y.centre});
    }
    part.diagonal = box.diagonal();
    const auto slopes = slopesOf(arc, 0, lo, hi);
    const auto weights = between(slopes.weightBelow, slopes.weightAbove);
    const auto x = range(slopes.x);
    const auto y = range(slopes.y);
    part.slopes = {exact::quotient(between(x.lower, x.upper), weights * weights),
                   exact::quotient(between(y.lower, y.upper), weights * weights)};
    const auto lengths = lengthsOf(slopes.x, slopes.y);
    part.speeds = {lengths.lower / (slopes.weightAbove * slopes.weightAbove),
                   lengths.upper / (slopes.weightBelow * slopes.weightBelow)};
    return part;
}

Arc arcFrom(const Track& track, const MonotoneStretch& stretch) {
    Arc arc{arcOf(track, stretch), {}};
    arc.parts.push_back(partOf(arc.meaning, stretch.from, stretch.to, 0));
    return arc;
}

// The index of the lower half of a part, nothing when it does not divide.
std::optional<std::size_t> halvesOf(Arc& arc, std::size_t index, int maxDepth) {
    const double lo = arc.parts[index].lo;
    const double hi = arc.parts[index].hi;
    const int depth = arc.parts[index].depth;
    if (arc.parts[index].halves != 0) {
        return arc.parts[index].halves;
    }
    const double middle = middleOf(lo, hi);
    if (depth >= maxDepth || middle <= lo || hi <= middle) {
        return std::nullopt;
    }
    const auto first = arc.parts.size();
    arc.parts[index].halves = first;
    arc.parts.push_back(partOf(arc.meaning, lo, middle, depth + 1));
    arc.parts.push_back(partOf(arc.meaning, middle, hi, depth + 1));
    return first;
}

// The extent of a hull along an axis.
ParameterInterval extentAlong(const Part& part, Point2 axis) {
    ParameterInterval result{kInfinity, -kInfinity};
    for (const auto& p : part.hull) {
        const auto value = (exact::intervalOf(axis.x) * p.x) + (exact::intervalOf(axis.y) * p.y);
        result.lower = std::min(result.lower, lowerOf(value));
        result.upper = std::max(result.upper, upperOf(value));
    }
    return result;
}

// Whether the two hulls are farther than gap from each other along one of some
// axes: x, y and the normals of the two chords.
bool apart(const Part& a, const Part& b, double gap) {
    const auto normal = [](const Part& p) {
        const auto& from = p.hull.front();
        const auto& to = p.hull.back();
        return Point2{from.y.centre - to.y.centre, to.x.centre - from.x.centre};
    };
    const std::array axes{Point2{1.0, 0.0}, Point2{0.0, 1.0}, normal(a), normal(b)};
    return std::any_of(axes.begin(), axes.end(), [&](Point2 axis) {
        const auto p = extentAlong(a, axis);
        const auto q = extentAlong(b, axis);
        const double distance = std::max(q.lower - p.upper, p.lower - q.upper);
        return distance > gap * norm(axis.x, axis.y) * (1.0 + 0x1p-40);
    });
}

// Whether two branches with the derivatives in these boxes cross at a clear
// angle, so have at most one common point (see the top of this file).
bool crossOnce(const IntervalPoint& a, const IntervalPoint& b) {
    const auto product = (a.x * b.y) - (a.y * b.x);
    const double least = std::max(lowerOf(product), -upperOf(product));
    const auto longest = [](const IntervalPoint& d) {
        return norm(magnitudeAbove(d.x), magnitudeAbove(d.y));
    };
    return least > kClearSine * longest(a) * longest(b) && least > 0.0;
}

bool holds(double lower, double upper, double value) {
    return lower <= value && value <= upper;
}

struct Junction {
    double u = 0.0;
    double v = 0.0;
};

// The certified common points of two arcs that cross at clear angles (see the
// top of this file), or nothing when some part of the pair needs the search for
// near branches. The junctions are the points that consecutive arcs share.
std::optional<std::vector<PathBox>> clearCrossings(const Track& track, Arc& a, Arc& b, double delta,
                                                   const std::vector<Junction>& junctions) {
    struct Cell {
        std::size_t a;
        std::size_t b;
    };

    std::vector<PathBox> result;
    std::vector<Cell> cells{{0, 0}};
    for (int count = 0; !cells.empty(); ++count) {
        if (count == kMaxClearCells) {
            return std::nullopt;
        }
        const auto cell = cells.back();
        cells.pop_back();
        const auto& p = a.parts[cell.a];
        const auto& q = b.parts[cell.b];
        if (apart(p, q, kFarFraction * delta)) {
            continue;
        }
        if (crossOnce(p.slopes, q.slopes)) {
            const bool joins =
                std::any_of(junctions.begin(), junctions.end(), [&](const Junction& j) {
                    return holds(p.lo, p.hi, j.u) && holds(q.lo, q.hi, j.v);
                });
            if (joins) {
                continue;
            }
            const auto at = refined(track, {p.lo, p.hi, q.lo, q.hi}, middleOf(p.lo, p.hi),
                                    middleOf(q.lo, q.hi));
            if (at.distance <= delta) {
                const auto found = certify(track, at.u, at.v);
                if (!found || found->firstLower < a.meaning.first ||
                    found->firstUpper > a.meaning.last || found->secondLower < b.meaning.first ||
                    found->secondUpper > b.meaning.last) {
                    return std::nullopt;
                }
                const auto du = track.slopesOn(found->firstLower, found->firstUpper);
                const auto dv = track.slopesOn(found->secondLower, found->secondUpper);
                if (crossOnce(hullOf(p.slopes, du), hullOf(q.slopes, dv))) {
                    result.push_back(*found);
                    continue;
                }
            }
        }
        const bool first = p.diagonal >= q.diagonal;
        const auto half =
            first ? halvesOf(a, cell.a, kMaxPartDepth) : halvesOf(b, cell.b, kMaxPartDepth);
        if (!half) {
            return std::nullopt;
        }
        cells.push_back(first ? Cell{*half + 1, cell.b} : Cell{cell.a, *half + 1});
        cells.push_back(first ? Cell{*half, cell.b} : Cell{cell.a, *half});
    }
    return result;
}

// The parameter up to which a stretch stays about within r of one of its ends.
double tipOf(const Track& track, const SplineMeaning& arc, double end, double r) {
    const auto origin = track.at(end);
    double far = end == arc.last ? arc.first : arc.last;
    if (distance(track.at(far), origin) <= r) {
        return far;
    }
    double near = end;
    while (true) {
        const double middle = middleOf(near, far);
        if (middle == near || middle == far) {
            return near == end ? far : near;
        }
        (distance(track.at(middle), origin) <= r ? near : far) = middle;
    }
}

// The arc on [first, last] alone.
Arc cutTo(const SplineMeaning& arc, double first, double last) {
    Arc result{arc, {}};
    result.meaning.first = first;
    result.meaning.last = last;
    auto& span = result.meaning.spans.front();
    span.start = first;
    span.end = last;
    span.points = stretchCoefficients(result.meaning, 0, first, last);
    result.parts.push_back(partOf(result.meaning, first, last, 0));
    return result;
}

// The parts of an arc, each tiny, or run at about one speed and short enough
// for the roundings of its coefficients, once moved near the origin, to be a
// small fraction of delta (see the top): the halves that are, joined as long as
// they still are.
std::vector<Part> evenParts(Arc& arc, double delta) {
    const double magnitude = arc.meaning.magnitude;
    const auto isEven = [&](const Part& part) {
        return part.speeds.upper <= kEvenSpeeds * part.speeds.lower &&
               part.error * part.diagonal <= kLocalErrorFraction * delta * magnitude;
    };
    std::vector<Part> result;
    std::vector<std::size_t> pending{0};
    while (!pending.empty()) {
        const auto index = pending.back();
        pending.pop_back();
        const bool even = isEven(arc.parts[index]);
        if (!even && arc.parts[index].diagonal > kTinyFraction * delta) {
            if (const auto half = halvesOf(arc, index, kMaxEvenDepth)) {
                pending.push_back(*half + 1);
                pending.push_back(*half);
                continue;
            }
        }
        const auto& part = arc.parts[index];
        if (even && !result.empty()) {
            auto both = result.back();
            both.hi = part.hi;
            both.speeds = {std::min(both.speeds.lower, part.speeds.lower),
                           std::max(both.speeds.upper, part.speeds.upper)};
            both.error = std::max(both.error, part.error);
            both.diagonal += part.diagonal;
            if (isEven(both)) {
                result.back() = both;
                continue;
            }
        }
        result.push_back(part);
    }
    for (auto& part : result) {
        part = partOf(arc.meaning, part.lo, part.hi, 0);
    }
    return result;
}

// The parameters of the parts of a pair: from 2^start on, as wide as the length
// of the part over 2^unit, within a factor of two.
struct Grid {
    int unit = 0;
    int start = 0;
};

// The exponent of a power of two not less than the length of a part.
int lengthExponent(const Part& part) {
    int exponent = 0;
    static_cast<void>(std::frexp(part.speeds.upper * (part.hi - part.lo), &exponent));
    return exponent;
}

// The grid where a step of the parameter moves a point by kGridFraction * delta
// at most.
Grid gridOf(const Part& a, const Part& b, double delta) {
    Grid grid;
    grid.unit = std::max(lengthExponent(a), lengthExponent(b));
    int step = 0;
    static_cast<void>(std::frexp(kGridFraction * delta, &step));
    grid.start = std::clamp(step - 1 - grid.unit + 52, 1, kMaxGrid);
    return grid;
}

// A part as a spline of its own, moved by -origin and rounded, on the
// parameters [start, start + width].
struct LocalArc {
    SplineMeaning meaning;
    double start = 0.0;
    double width = 1.0;
    double lo = 0.0;
    double hi = 0.0;
    // Each point of the part is within this distance of the point of the
    // rounded arc at the same parameter.
    double error = 0.0;

    // The parameter of the curve.
    [[nodiscard]] double parameterAt(double t) const {
        const double part = (t - start) / width;
        if (part <= 0.0) {
            return lo;
        }
        return part >= 1.0 ? hi : std::clamp(lo + ((hi - lo) * part), lo, hi);
    }

    // The same, rounded outwards by a step: far from zero a zone may be as short as
    // that, and must still hold its common point.
    [[nodiscard]] double lowerAt(double t) const { return std::max(lo, below(parameterAt(t))); }

    [[nodiscard]] double upperAt(double t) const { return std::min(hi, above(parameterAt(t))); }
};

LocalArc localArc(const Arc& arc, const Part& part, Point2 origin, const Grid& grid) {
    LocalArc local;
    local.lo = part.lo;
    local.hi = part.hi;
    local.start = std::ldexp(1.0, grid.start);
    // At least some steps wide.
    local.width =
        std::ldexp(1.0, std::max(lengthExponent(part) - grid.unit, grid.start - 52 + kLeastSteps));
    const auto degree = part.hull.size() - 1;
    auto& meaning = local.meaning;
    meaning.spline.degree = arc.meaning.spline.degree;
    meaning.spline.knots.assign(degree + 1, local.start);
    meaning.spline.knots.insert(meaning.spline.knots.end(), degree + 1, local.start + local.width);
    double size = 0.0;
    for (const auto& p : part.hull) {
        const Point2 q{p.x.centre - origin.x, p.y.centre - origin.y};
        meaning.spline.controlPoints.push_back(q);
        size = std::max({size, std::fabs(q.x), std::fabs(q.y)});
    }
    // The subtractions above, and the weights (see the top).
    local.error = part.error + ((0x1p-51 + (4.0 * part.weightError)) * size);
    meaning.weights = part.weights;
    if (!arc.meaning.spline.weights.empty()) {
        meaning.spline.weights = part.weights;
    }
    describe(meaning, degree, local.start, local.start + local.width);
    return local;
}

// The near zones and the certified crossings of two parts.
void searchParts(const Track& track, const LocalArc& a, const LocalArc& b, double delta,
                 Search& search) {
    const double error = a.error + b.error;
    const double threshold = (kNearFraction * delta) + error;
    auto near = nearPairs(a.meaning, b.meaning, threshold, delta + (error / kFarFraction));
    const auto outcomes = near.used
                              ? std::move(near.outcomes)
                              : solvePaths(pathOf(a.meaning), pathOf(b.meaning), threshold, 0.0);
    const auto onCurve = [&](const PathBox& box) {
        return PathBox{a.lowerAt(box.firstLower), a.upperAt(box.firstUpper),
                       b.lowerAt(box.secondLower), b.upperAt(box.secondUpper)};
    };
    for (const auto& outcome : outcomes) {
        const auto box = onCurve(outcome.box);
        const double u = middleOf(box.firstLower, box.firstUpper);
        const double v = middleOf(box.secondLower, box.secondUpper);
        if (outcome.kind == PathOutcomeKind::crossing) {
            const auto at = refined(track, box, u, v);
            if (const auto certified = certify(track, at.u, at.v)) {
                search.crossings.push_back({*certified, delta});
            } else {
                search.zones.push_back({box, delta});
            }
        } else if (outcome.kind == PathOutcomeKind::unresolved) {
            const auto foot = track.nearest(track.at(u), box.secondLower, box.secondUpper);
            if (foot.distance <= threshold) {
                search.zones.push_back({box, delta});
            }
        } else if (outcome.zones.empty()) {
            search.zones.push_back({box, delta});
        } else {
            for (const auto& zone : outcome.zones) {
                search.zones.push_back({onCurve(zone), delta});
            }
        }
    }
}

// The parameters of a monotone part where it is in the box of half-width r
// around c, within r / 8 along each coordinate; lower > upper when there are
// none.
ParameterInterval insideBox(const Track& track, ParameterInterval part, Point2 c, double r) {
    for (const auto coordinate : {&Point2::x, &Point2::y}) {
        const double from = track.at(part.lower).*coordinate;
        const double to = track.at(part.upper).*coordinate;
        const double sense = from <= to ? 1.0 : -1.0;
        const double low = (sense * (c.*coordinate)) - r;
        const double high = (sense * (c.*coordinate)) + r;
        if (sense * to < low || sense * from > high) {
            return {part.upper, part.lower};
        }
        // How far a point is outside, before the box or beyond it; the bound
        // moves from `out`, outside, towards `in`.
        const auto bound = [&](double in, double out, const auto& outside) {
            while (outside(out) > 0.125 * r) {
                const double middle = middleOf(in, out);
                if (middle == in || middle == out) {
                    break;
                }
                (outside(middle) > 0.0 ? out : in) = middle;
            }
            return out;
        };
        const auto before = [&](double u) {
            return low - (sense * (track.at(u).*coordinate));
        };
        const auto beyond = [&](double u) {
            return (sense * (track.at(u).*coordinate)) - high;
        };
        const auto whole = part;
        part.lower = bound(whole.upper, whole.lower, before);
        part.upper = bound(whole.lower, whole.upper, beyond);
    }
    return part;
}

// The near zones of a short part and of another one (see the top).
void searchShort(const Track& track, const Part& brief, const Part& other, bool briefIsFirst,
                 double delta, std::vector<Zone>& zones) {
    const double step = kStepFraction * delta;
    const double r = step + (kFarFraction * delta);
    const auto start = track.at(brief.lo);
    const auto reach = insideBox(track, {other.lo, other.hi}, start, brief.diagonal + (2.0 * r));
    if (reach.lower > reach.upper) {
        return;
    }
    std::vector<ParameterInterval> pending{{brief.lo, brief.hi}};
    while (!pending.empty()) {
        const auto piece = pending.back();
        pending.pop_back();
        const double middle = middleOf(piece.lower, piece.upper);
        const auto centre = track.at(middle);
        // Monotone: in the box of its ends.
        const bool small = distance(track.at(piece.lower), track.at(piece.upper)) <= step;
        if (!small && piece.lower < middle && middle < piece.upper) {
            pending.push_back({middle, piece.upper});
            pending.push_back({piece.lower, middle});
            continue;
        }
        const auto near = insideBox(track, reach, centre, r);
        if (near.lower > near.upper) {
            continue;
        }
        const PathBox box = briefIsFirst
                                ? PathBox{piece.lower, piece.upper, near.lower, near.upper}
                                : PathBox{near.lower, near.upper, piece.lower, piece.upper};
        zones.push_back({box, delta});
    }
}

// The search for near branches, for two arcs without their tips at the
// junctions.
void searchPair(const Track& track, Arc& a, Arc& b, const std::vector<PathBox>& tips, double delta,
                Search& search) {
    Search found;
    const double tiny = kTinyFraction * delta;
    const auto partsB = evenParts(b, delta);
    for (const auto& p : evenParts(a, delta)) {
        const auto& middle = p.hull[p.hull.size() / 2];
        const Point2 origin{middle.x.centre, middle.y.centre};
        for (const auto& q : partsB) {
            if (apart(p, q, kFarFraction * delta)) {
                continue;
            }
            if (p.diagonal <= tiny && q.diagonal <= tiny) {
                found.zones.push_back({{p.lo, p.hi, q.lo, q.hi}, delta});
                continue;
            }
            if (std::min(p.diagonal, q.diagonal) <= kShortFactor * delta) {
                const bool firstShort = p.diagonal <= q.diagonal;
                searchShort(track, firstShort ? p : q, firstShort ? q : p, firstShort, delta,
                            found.zones);
                continue;
            }
            const auto grid = gridOf(p, q, delta);
            searchParts(track, localArc(a, p, origin, grid), localArc(b, q, origin, grid), delta,
                        found);
        }
    }
    search.crossings.insert(search.crossings.end(), found.crossings.begin(), found.crossings.end());
    for (const auto& group : groupsOf(track, found.zones, false)) {
        auto box = group.box;
        // A group that goes on into a tip reaches the junction.
        for (const auto& tip : tips) {
            if (touch(track, placed(track, box), placed(track, tip), delta)) {
                extend(box, tip);
            }
        }
        if (const auto piece = sharedPiece(track, box, delta)) {
            search.pieces.push_back(*piece);
            continue;
        }
        for (const auto& zone : group.zones) {
            search.zones.push_back({zone.box, delta});
        }
    }
}

// For two arcs with an end at one point, on its two sides along x or along y: the
// parts of both next to it, when they are within delta of it; beyond them the arcs
// have no common point (see the top). Nothing otherwise.
std::optional<PathBox> onTwoSides(const Track& track, const SplineMeaning& a, double endA,
                                  const SplineMeaning& b, double endB, double delta) {
    const auto p = track.at(endA);
    const double farA = endA == a.last ? a.first : a.last;
    const double farB = endB == b.last ? b.first : b.last;
    for (const auto coordinate : {&Point2::x, &Point2::y}) {
        const auto beyond = [&](double u) {
            return track.at(u).*coordinate - p.*coordinate;
        };
        const int side = directionOf(beyond(farA));
        if (side * directionOf(beyond(farB)) >= 0) {
            continue;
        }
        // The first parameter found where an arc is farther than that from p
        // along the coordinate.
        const auto leaving = [&](double near, double far, double sense) {
            const double most = kSideFraction * delta;
            if (!(sense * beyond(far) > most)) {
                return far;
            }
            double middle = middleOf(near, far);
            while (middle != near && middle != far) {
                (sense * beyond(middle) > most ? far : near) = middle;
                middle = middleOf(near, far);
            }
            return far;
        };
        const double u = leaving(endA, farA, side);
        const double v = leaving(endB, farB, -side);
        if (distance(track.at(u), p) <= delta && distance(track.at(v), p) <= delta) {
            return PathBox{std::min(u, endA), std::max(u, endA), std::min(v, endB),
                           std::max(v, endB)};
        }
    }
    return std::nullopt;
}

// The same for two whole arcs: where an end of one is an end of the other, the
// two tips are within the band of each other, and are taken as a near zone
// without a search (see the top).
void searchArcs(const Track& track, Arc& a, Arc& b, double delta, Search& search) {
    PathBox rest{a.meaning.first, a.meaning.last, b.meaning.first, b.meaning.last};
    std::vector<PathBox> tips;
    for (const double endA : {a.meaning.first, a.meaning.last}) {
        for (const double endB : {b.meaning.first, b.meaning.last}) {
            if (track.gap(endA, endB) > kSameEndFraction * delta) {
                continue;
            }
            if (const auto near = onTwoSides(track, a.meaning, endA, b.meaning, endB, delta)) {
                search.zones.push_back({*near, delta});
                return;
            }
            const double u = tipOf(track, a.meaning, endA, kTipFraction * delta);
            const double v = tipOf(track, b.meaning, endB, kTipFraction * delta);
            tips.push_back(
                {std::min(u, endA), std::max(u, endA), std::min(v, endB), std::max(v, endB)});
            search.zones.push_back({tips.back(), delta});
            (endA == a.meaning.last ? rest.firstUpper : rest.firstLower) = u;
            (endB == b.meaning.last ? rest.secondUpper : rest.secondLower) = v;
        }
    }
    if (tips.empty()) {
        searchPair(track, a, b, tips, delta, search);
    } else if (rest.firstLower < rest.firstUpper && rest.secondLower < rest.secondUpper) {
        auto cutA = cutTo(a.meaning, rest.firstLower, rest.firstUpper);
        auto cutB = cutTo(b.meaning, rest.secondLower, rest.secondUpper);
        searchPair(track, cutA, cutB, tips, delta, search);
    }
}

// The stretch that two arcs on one line share, longer than delta, or nothing
// when they are not on one line or share no such stretch (see the top).
std::optional<Piece> sharedOnLine(const Track& track, const Arc& a, const Arc& b, double delta) {
    const auto& whole = a.parts.front();
    const auto& other = b.parts.front();
    const auto& longer = whole.diagonal >= other.diagonal ? whole : other;
    const Point2 origin{longer.hull.front().x.centre, longer.hull.front().y.centre};
    const Point2 far{longer.hull.back().x.centre, longer.hull.back().y.centre};
    const auto chord = minus(far, origin);
    const double length = norm(chord.x, chord.y);
    if (!(length > delta)) {
        return std::nullopt;
    }
    const Point2 way{chord.x / length, chord.y / length};
    const auto onLine = [&](const Part& part) {
        return part.error <= kStraightErrorFraction * delta &&
               std::all_of(part.hull.begin(), part.hull.end(), [&](const IntervalPoint& p) {
                   const Point2 q{p.x.centre, p.y.centre};
                   return std::fabs(cross(way, minus(q, origin))) <= kStraightFraction * delta;
               });
    };
    if (!onLine(whole) || !onLine(other)) {
        return std::nullopt;
    }

    // An end of an arc: its parameter and its place along the line.
    struct End {
        double parameter;
        double place;
    };

    const auto endsOf = [&](const SplineMeaning& arc) {
        const auto endAt = [&](double u) {
            return End{u, dot(way, minus(track.at(u), origin))};
        };
        return std::pair{endAt(arc.first), endAt(arc.last)};
    };
    auto [lowA, highA] = endsOf(a.meaning);
    auto [lowB, highB] = endsOf(b.meaning);
    const bool backA = lowA.place > highA.place;
    const bool backB = lowB.place > highB.place;
    if (backA) {
        std::swap(lowA, highA);
    }
    if (backB) {
        std::swap(lowB, highB);
    }
    if (!(std::min(highA.place, highB.place) - std::max(lowA.place, lowB.place) > delta)) {
        return std::nullopt;
    }
    // The shared stretch ends where the first of the two arcs ends.
    const auto pairAt = [&](const End& endA, const End& endB, bool aEnds) {
        const double u =
            aEnds ? endA.parameter
                  : track.nearest(track.at(endB.parameter), a.meaning.first, a.meaning.last)
                        .parameter;
        const double v =
            aEnds
                ? track.nearest(track.at(endA.parameter), b.meaning.first, b.meaning.last).parameter
                : endB.parameter;
        return std::pair{track.snapped(u, delta), track.snapped(v, delta)};
    };
    auto from = pairAt(lowA, lowB, lowA.place >= lowB.place);
    auto to = pairAt(highA, highB, highA.place <= highB.place);
    if (backA) {
        std::swap(from, to);
    }
    const bool reversed = backA != backB;
    const bool ordered =
        from.first < to.first && (reversed ? to.second < from.second : from.second < to.second);
    if (!ordered) {
        return std::nullopt;
    }
    return Piece{from.first, to.first, from.second, to.second, delta};
}

// A part of an arc as a Bezier curve in doubles, with a parameter of its own from
// 0 to 1.
struct Bezier {
    struct Homogeneous {
        double x = 0.0;
        double y = 0.0;
        double w = 1.0;
    };

    std::vector<Homogeneous> points;
    // Its ends.
    Point2 from;
    Point2 to;

    // The point and the first derivative.
    [[nodiscard]] std::pair<Point2, Point2> at(double t) const {
        std::array<Homogeneous, static_cast<std::size_t>(kMaxSplineDegree) + 1> row;
        std::copy(points.begin(), points.end(), row.begin());
        const auto mean = [t](const Homogeneous& a, const Homogeneous& b) {
            return Homogeneous{((1.0 - t) * a.x) + (t * b.x), ((1.0 - t) * a.y) + (t * b.y),
                               ((1.0 - t) * a.w) + (t * b.w)};
        };
        const auto degree = points.size() - 1;
        for (std::size_t left = degree; left > 1; --left) {
            for (std::size_t i = 0; i < left; ++i) {
                row.at(i) = mean(row.at(i), row.at(i + 1));
            }
        }
        const auto& a = row[0];
        const auto& b = row[1];
        const auto c = mean(a, b);
        const double scale = static_cast<double>(degree) * (a.w / c.w) * (b.w / c.w);
        return {{c.x / c.w, c.y / c.w},
                {scale * ((b.x / b.w) - (a.x / a.w)), scale * ((b.y / b.w) - (a.y / a.w))}};
    }
};

// The largest weight of a part over the smallest one.
double unevennessOf(const Bezier& part) {
    double least = kInfinity;
    double most = 0.0;
    for (const auto& p : part.points) {
        least = std::min(least, p.w);
        most = std::max(most, p.w);
    }
    return most / least;
}

// Another parameter for the same part, with its two end weights about equal: the
// control point i takes the factor r^i (see the top). r has eight significant
// bits, so its powers up to 10 are rounded once at most.
void evenEnds(Bezier& part) {
    const auto degree = part.points.size() - 1;
    std::array<double, static_cast<std::size_t>(kMaxSplineDegree) + 1> powers{1.0};
    const auto lastOf = [&](double r) {
        powers[1] = r;
        for (std::size_t i = 2; i <= degree; ++i) {
            powers.at(i) = powers.at(i / 2) * powers.at(i - (i / 2));
        }
        return powers.at(degree);
    };
    const double ratio = part.points.front().w / part.points.back().w;
    // First the power of two below the root, then its next bits.
    double r = 1.0;
    while (lastOf(r) > ratio) {
        r *= 0.5;
    }
    while (lastOf(2.0 * r) <= ratio) {
        r *= 2.0;
    }
    double step = r;
    for (int bit = 0; bit < kEvenBits; ++bit) {
        step *= 0.5;
        if (lastOf(r + step) <= ratio) {
            r += step;
        }
    }
    (void)lastOf(r);
    for (std::size_t i = 1; i <= degree; ++i) {
        auto& p = part.points[i];
        p = {p.x * powers.at(i), p.y * powers.at(i), p.w * powers.at(i)};
    }
}

// An arc on [lo, hi] in parts, in order, the largest weight of each at most
// `ratio` times the smallest one.
std::vector<Bezier> evenBeziers(const SplineMeaning& arc, double lo, double hi, double ratio) {
    struct Task {
        double lo;
        double hi;
        int depth;
    };

    std::vector<Bezier> result;
    std::vector<Task> tasks{{lo, hi, 0}};
    while (!tasks.empty()) {
        const auto task = tasks.back();
        tasks.pop_back();
        Bezier part;
        for (const auto& c : stretchCoefficients(arc, 0, task.lo, task.hi)) {
            part.points.push_back({c.x.centre, c.y.centre, c.w.centre});
        }
        if (unevennessOf(part) > ratio) {
            evenEnds(part);
        }
        const double middle = middleOf(task.lo, task.hi);
        if (unevennessOf(part) > ratio && task.depth < kMaxCompareDepth && task.lo < middle &&
            middle < task.hi) {
            tasks.push_back({middle, task.hi, task.depth + 1});
            tasks.push_back({task.lo, middle, task.depth + 1});
            continue;
        }
        const auto& first = part.points.front();
        const auto& last = part.points.back();
        part.from = {first.x / first.w, first.y / first.w};
        part.to = {last.x / last.w, last.y / last.w};
        result.push_back(std::move(part));
    }
    return result;
}

// A point of an arc and its distance from the point it is compared with.
struct SamePlace {
    Point2 point;
    double distance = kInfinity;
};

// The point of a monotone arc at the same place as p, along the diagonal where the
// arc runs (see the top), within a fraction of `most`: the nearest one met while
// it is sought, which ends at once within `enough` of p.
SamePlace samePlace(const std::vector<Bezier>& arc, Point2 p, double most, double enough) {
    const auto chord = minus(arc.back().to, arc.front().from);
    const Point2 way{static_cast<double>(directionOf(chord.x)),
                     static_cast<double>(directionOf(chord.y))};
    const double place = dot(way, p);
    const auto& part =
        *std::partition_point(arc.begin(), std::prev(arc.end()),
                              [&](const Bezier& before) { return dot(way, before.to) < place; });
    const double start = dot(way, part.from);
    const double length = dot(way, part.to) - start;
    double lo = 0.0;
    double hi = 1.0;
    double t = length > 0.0 ? std::clamp((place - start) / length, lo, hi) : lo;
    SamePlace best;
    for (int step = 0; step < kPlaceSteps; ++step) {
        const auto [point, slope] = part.at(t);
        const auto e = minus(point, p);
        const double away = norm(e.x, e.y);
        const double beyond = dot(way, e);
        if (away < best.distance) {
            best = {point, away};
        }
        if (away <= enough || std::fabs(beyond) <= kPlaceFraction * most) {
            return best;
        }
        (beyond > 0.0 ? hi : lo) = t;
        double next = t - (beyond / dot(way, slope));
        // Not inside also when the slope is zero.
        const bool inside = lo < next && next < hi;
        if (!inside) {
            next = middleOf(lo, hi);
        }
        if (next == lo || next == hi) {
            // A step of the parameter moves the point by more than that: what
            // counts is the distance across the arc.
            const double speed = norm(slope.x, slope.y);
            if (speed > 0.0 && away <= most + (0x1p-50 * speed)) {
                best.distance = std::min(best.distance, std::fabs(cross(e, slope)) / speed);
            }
            return best;
        }
        t = next;
    }
    return best;
}

// The largest distance from another arc, on the parameters `range` of the curve, of
// the points of an arc that are compared with it (see the top), or a bound within
// `most` / 2 when it is less; infinity when it is more than `most`.
double farthestFrom(const Track& track, const std::vector<Bezier>& arc,
                    const std::vector<Bezier>& other, ParameterInterval range,
                    const std::vector<double>& places, double most) {
    double farthest = 0.0;
    for (const auto& part : arc) {
        for (const double t : places) {
            const auto p = part.at(t).first;
            double away = samePlace(other, p, most, 0.5 * most).distance;
            if (!(away <= most)) {
                away = track.nearest(p, range.lower, range.upper).distance;
            }
            if (!(away <= most)) {
                return kInfinity;
            }
            farthest = std::max(farthest, away);
        }
    }
    return farthest;
}

// The places cos(k pi / m) for k from 0 to m, brought to [0, 1], with m >= least a
// power of two: the middle first, then the quarters and so on (most arcs that
// part are seen at once), and the ends last.
std::vector<double> comparedPlaces(std::size_t least) {
    // The cosine of the first angle is that of a right angle halved as many
    // times as needed.
    std::size_t count = 2;
    double first = 0.0;
    while (count < least) {
        count *= 2;
        first = std::sqrt(0.5 * (1.0 + first));
    }
    std::vector<double> cosines{1.0, first};
    while (cosines.size() < count) {
        const auto last = cosines.size() - 1;
        cosines.push_back((2.0 * first * cosines[last]) - cosines[last - 1]);
    }
    std::vector<double> places;
    places.reserve(count + 1);
    for (std::size_t step = count / 2; step > 0; step /= 2) {
        for (std::size_t k = step; k < count; k += 2 * step) {
            places.push_back(0.5 * (1.0 - cosines[k]));
        }
    }
    places.push_back(0.0);
    places.push_back(1.0);
    return places;
}

// The only stretch, longer than delta, that two curved arcs may share: from an end
// of one of them that lies on the other to another such end (see the top).
std::optional<Piece> betweenEnds(const Track& track, const SplineMeaning& a, const SplineMeaning& b,
                                 double delta) {
    const double most = kSharedFraction * delta;
    std::vector<Junction> ends;
    for (const double u : {a.first, a.last}) {
        const auto foot = track.nearest(track.at(u), b.first, b.last);
        if (foot.distance <= most) {
            ends.push_back({u, foot.parameter});
        }
    }
    for (const double v : {b.first, b.last}) {
        const auto foot = track.nearest(track.at(v), a.first, a.last);
        if (foot.distance <= most) {
            ends.push_back({foot.parameter, v});
        }
    }
    if (ends.size() < 2) {
        return std::nullopt;
    }
    const auto [low, high] = std::minmax_element(
        ends.begin(), ends.end(), [](const Junction& p, const Junction& q) { return p.u < q.u; });
    const Piece piece{track.snapped(low->u, delta), track.snapped(high->u, delta),
                      track.snapped(low->v, delta), track.snapped(high->v, delta), delta};
    if (!(piece.a0 < piece.a1) || piece.b0 == piece.b1 ||
        !(distance(track.at(piece.a0), track.at(piece.a1)) > delta)) {
        return std::nullopt;
    }
    return piece;
}

// How far apart two arcs run along such a stretch, or infinity when they do not run
// together there.
double apartAlong(const Track& track, const SplineMeaning& a, const SplineMeaning& b,
                  const Piece& piece) {
    const double most = kSharedFraction * piece.delta;
    const auto degreeA = static_cast<std::size_t>(a.spline.degree);
    const auto degreeB = static_cast<std::size_t>(b.spline.degree);
    const auto evenFor = [](std::size_t degree) {
        return 1.0 + (2.0 / static_cast<double>(degree));
    };
    const auto partsA = evenBeziers(a, piece.a0, piece.a1, evenFor(degreeB));
    const auto partsB = evenBeziers(b, piece.lowB(), piece.highB(), evenFor(degreeA));
    const auto places = comparedPlaces(std::max(degreeA * degreeB, kLeastSharedSteps));
    const double one =
        farthestFrom(track, partsA, partsB, {piece.lowB(), piece.highB()}, places, most);
    if (!(one <= most)) {
        return one;
    }
    return std::max(one, farthestFrom(track, partsB, partsA, {piece.a0, piece.a1}, places, most));
}

// The stretches that pairs of arcs share, found by comparing their points: two arcs
// that both run along a third one need no comparison of their own (see the top).
class SharedArcs {
public:
    explicit SharedArcs(std::size_t arcs) : m_along(arcs) {}

    // The arcs i < j, by their places, run within `apart` of each other there.
    void add(std::size_t i, std::size_t j, const Piece& piece, double apart) {
        m_along[j].push_back({i, piece.lowB(), piece.highB(), apart});
    }

    // Whether both arcs run along a third one, somewhere.
    [[nodiscard]] bool related(std::size_t i, std::size_t j) const {
        return anyThird(i, j, [](const Along&, const Along&) { return true; });
    }

    // Whether two arcs run together there because both run along a third one.
    [[nodiscard]] bool hold(std::size_t i, std::size_t j, const Piece& piece) const {
        return anyThird(i, j, [&](const Along& one, const Along& two) {
            return one.lower <= piece.a0 && piece.a1 <= one.upper && two.lower <= piece.lowB() &&
                   piece.highB() <= two.upper &&
                   one.apart + two.apart <= kSharedFraction * piece.delta;
        });
    }

private:
    // A stretch of an arc along a third one that comes before it.
    struct Along {
        std::size_t third;
        double lower;
        double upper;
        double apart;
    };

    // Whether `test` holds for the stretches of the two arcs along some third one.
    template <typename Test>
    [[nodiscard]] bool anyThird(std::size_t i, std::size_t j, const Test& test) const {
        // Both lists are in order of the third arc.
        const auto& others = m_along[j];
        auto two = others.begin();
        return std::any_of(m_along[i].begin(), m_along[i].end(), [&](const Along& one) {
            while (two != others.end() && two->third < one.third) {
                ++two;
            }
            return two != others.end() && two->third == one.third && test(one, *two);
        });
    }

    std::vector<std::vector<Along>> m_along;
};

Search searchAll(const Track& track, const std::vector<MonotoneStretch>& stretches) {
    Search search;
    std::vector<std::size_t> moving;
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        if (!stretches[i].constant) {
            moving.push_back(i);
        }
    }
    std::vector<std::optional<Arc>> arcs(moving.size());
    SharedArcs shared(moving.size());
    const auto arcAt = [&](std::size_t k) -> Arc& {
        auto& arc = arcs[k];
        if (!arc) {
            arc = arcFrom(track, stretches[moving[k]]);
        }
        return *arc;
    };
    for (std::size_t i = 0; i < moving.size(); ++i) {
        const auto& a = stretches[moving[i]];
        for (std::size_t j = i + 1; j < moving.size(); ++j) {
            const auto& b = stretches[moving[j]];
            const double delta = bandOf(a, b, track.spline().magnitude);
            if (gapOf(a, b) > kFarFraction * delta) {
                continue;
            }
            const bool next = j == i + 1;
            const bool closing = track.closed() && i == 0 && j + 1 == moving.size();
            // Two stretches that make a whole closed spline meet at both ends.
            const bool whole = next && closing;
            if (!whole && (goesOn(stretches, moving, i, j) ||
                           (track.closed() && goesOn(stretches, moving, j, i)))) {
                continue;
            }
            std::vector<Junction> junctions;
            if (next) {
                junctions.push_back({a.to, b.from});
            }
            if (closing) {
                junctions.push_back({a.from, b.to});
            }
            auto& arcA = arcAt(i);
            auto& arcB = arcAt(j);
            if (const auto piece = sharedOnLine(track, arcA, arcB, delta)) {
                search.pieces.push_back(*piece);
                continue;
            }
            // Two arcs that both run along a third one, before any search.
            if (shared.related(i, j)) {
                const auto piece = betweenEnds(track, arcA.meaning, arcB.meaning, delta);
                if (piece && shared.hold(i, j, *piece)) {
                    search.pieces.push_back(*piece);
                    continue;
                }
            }
            if (const auto clear = clearCrossings(track, arcA, arcB, delta, junctions)) {
                for (const auto& box : *clear) {
                    search.crossings.push_back({box, delta});
                }
                continue;
            }
            if (const auto piece = betweenEnds(track, arcA.meaning, arcB.meaning, delta)) {
                const double apart = apartAlong(track, arcA.meaning, arcB.meaning, *piece);
                if (apart <= kSharedFraction * delta) {
                    search.pieces.push_back(*piece);
                    shared.add(i, j, *piece, apart);
                    continue;
                }
            }
            searchArcs(track, arcA, arcB, delta, search);
        }
    }
    return search;
}

// --- Meetings ----------------------------------------------------------------------

struct Found {
    SelfMeeting meeting;
    double delta = 0.0;
};

// The meeting with its branches in order, in the parameters of the curve.
Found foundAt(const Track& track, SelfMeetingKind kind, const PathBox& box, double u, double v,
              bool certified, double delta) {
    const double rounding = kRoundingFraction * delta;
    const auto place = [&](double w, double lower, double upper) {
        const double near = track.snapped(w, rounding);
        double at = track.wrapped(near);
        if (track.closed() && at == track.spline().last) {
            at = track.spline().first;
        }
        const double shift = std::fabs(at - near) > 0.5 * track.period() ? at - near : 0.0;
        return std::pair{at, ParameterInterval{lower + shift, upper + shift}};
    };
    auto first = place(u, box.firstLower, box.firstUpper);
    auto second = place(v, box.secondLower, box.secondUpper);
    if (second.first < first.first) {
        std::swap(first, second);
    }
    return {{kind, first.second, second.second, first.first, second.first, certified}, delta};
}

// A shared piece with the box of its ends. It is monotone, so it lies there but
// for the sags and what its ends were moved by, well below 2 delta.
struct PlacedPiece {
    Piece piece;
    Box box;
    // The passages at a0 and b0, and those at a1 and b1.
    std::array<std::pair<Passage, Passage>, 2> ends;
};

std::vector<PlacedPiece> placedPieces(const Track& track, const std::vector<Piece>& pieces) {
    std::vector<PlacedPiece> result;
    result.reserve(pieces.size());
    for (const auto& piece : pieces) {
        const std::pair start{track.passageAt(piece.a0), track.passageAt(piece.b0)};
        const std::pair end{track.passageAt(piece.a1), track.passageAt(piece.b1)};
        result.push_back({piece, boxOf(start.first.point, end.first.point), {start, end}});
    }
    return result;
}

// How far two points may be when they are the same within r along the curve, one
// of them known within 2 delta: what is farther is left out at once.
double reachOf(const Track& track, double r, double delta) {
    return r + (2.0 * delta) + (4.0 * track.largestStep());
}

// Whether the pair (u, v) lies on a shared piece within r (its ends included).
bool onPiece(const Track& track, const std::vector<PlacedPiece>& pieces, double u, double v,
             double r) {
    const auto on = [&](const PlacedPiece& placed, const Passage& a, const Passage& b) {
        for (const auto& [first, second] : placed.ends) {
            if (track.samePassage(a, first, r) && track.samePassage(b, second, r)) {
                return true;
            }
        }
        const auto& piece = placed.piece;
        if (!holds(piece.a0, piece.a1, a.parameter) ||
            !holds(piece.lowB(), piece.highB(), b.parameter)) {
            return false;
        }
        const auto foot = track.nearest(a.point, piece.lowB(), piece.highB());
        return track.samePassage(track.passageAt(foot.parameter), b, r);
    };
    const auto one = track.passageAt(u);
    const auto two = track.passageAt(v);
    const auto boxOne = boxOf(one.point, one.point);
    const auto boxTwo = boxOf(two.point, two.point);
    return std::any_of(pieces.begin(), pieces.end(), [&](const PlacedPiece& placed) {
        const double most = reachOf(track, r, placed.piece.delta);
        if (placed.box.fartherThan(most, boxOne) || placed.box.fartherThan(most, boxTwo)) {
            return false;
        }
        return on(placed, one, two) || (track.closed() && on(placed, two, one));
    });
}

// Whether a zone touches a shared piece: an end of the piece in the zone or
// next to it, or the middle of the zone on the piece.
bool zoneOnPiece(const Track& track, const std::vector<PlacedPiece>& pieces, const Placed& place,
                 double delta) {
    const auto& zone = place.box;
    const auto firstBox = boxOf(place.firstLow, place.firstHigh);
    const auto secondBox = boxOf(place.secondLow, place.secondHigh);
    const auto next = [&](const Passage& lower, const Passage& upper, const Passage& at) {
        return holds(lower.parameter, upper.parameter, at.parameter) ||
               track.samePassage(lower, at, delta) || track.samePassage(upper, at, delta);
    };
    const auto low = [&](double lower) {
        return track.passageAt(track.wrapped(lower));
    };
    const auto high = [&](const Passage& lower, double upper) {
        return track.passageAt(std::max(lower.parameter, track.wrapped(upper)));
    };
    const auto u0 = low(zone.firstLower);
    const auto u1 = high(u0, zone.firstUpper);
    const auto v0 = low(zone.secondLower);
    const auto v1 = high(v0, zone.secondUpper);
    for (const auto& placed : pieces) {
        const double most = reachOf(track, delta, std::max(delta, placed.piece.delta));
        if (placed.box.fartherThan(most, firstBox) || placed.box.fartherThan(most, secondBox)) {
            continue;
        }
        for (const auto& [a, b] : placed.ends) {
            if (next(u0, u1, a) && next(v0, v1, b)) {
                return true;
            }
            if (track.closed() && next(u0, u1, b) && next(v0, v1, a)) {
                return true;
            }
        }
    }
    return onPiece(track, pieces, middleOf(u0.parameter, u1.parameter),
                   middleOf(v0.parameter, v1.parameter), delta);
}

// Whether one branch of the group changes side of the other along it.
bool changesSide(const Track& track, const ZoneGroup& group) {
    const double noise = kRoundingFraction * group.delta;
    const auto& b = group.box;
    const auto change = [&](double a0, double a1, double b0, double b1) {
        return track.sideOf(track.at(a0), b0, b1, noise) *
               track.sideOf(track.at(a1), b0, b1, noise);
    };
    const int one = change(b.firstLower, b.firstUpper, b.secondLower, b.secondUpper);
    if (one != 0) {
        return one < 0;
    }
    return change(b.secondLower, b.secondUpper, b.firstLower, b.firstUpper) < 0;
}

// The closest pair of parameters of a group: an end of an open spline (or of
// its rays) on the other branch, then a knot or a division on it within the
// roundings, then the best of these and of the Newton steps from the zone
// whose middle points are nearest.
Pair closestOf(const Track& track, const ZoneGroup& group) {
    const auto& box = group.box;
    Pair best;
    Pair end;
    for (const bool onFirst : {true, false}) {
        const double a0 = onFirst ? box.firstLower : box.secondLower;
        const double a1 = onFirst ? box.firstUpper : box.secondUpper;
        const double b0 = onFirst ? box.secondLower : box.firstLower;
        const double b1 = onFirst ? box.secondUpper : box.firstUpper;
        for (const double a : track.dividedAtCuts(a0, a1)) {
            if (!track.isCut(a)) {
                continue;
            }
            const auto foot = track.nearest(track.at(a), b0, b1);
            const auto pair = onFirst ? Pair{a, foot.parameter, foot.distance}
                                      : Pair{foot.parameter, a, foot.distance};
            if (!track.closed() && (a == track.lowest() || a == track.highest()) &&
                pair.distance < end.distance) {
                end = pair;
            }
            if (pair.distance < best.distance) {
                best = pair;
            }
        }
    }
    if (end.distance <= kContactFraction * group.delta) {
        return end;
    }
    if (best.distance <= kRoundingFraction * group.delta) {
        return best;
    }
    Pair start;
    for (const auto& zone : group.zones) {
        const double u = middleOf(zone.box.firstLower, zone.box.firstUpper);
        const double v = middleOf(zone.box.secondLower, zone.box.secondUpper);
        const double d = distance(track.at(u), track.at(v));
        if (d < start.distance) {
            start = {u, v, d};
        }
    }
    const auto found = refined(track, box, start.u, start.v);
    return found.distance < best.distance ? found : best;
}

void meetingOfGroup(const Track& track, const std::vector<PlacedPiece>& pieces,
                    const ZoneGroup& group, std::vector<Found>& found) {
    const double delta = group.delta;
    for (const auto& zone : group.zones) {
        const auto& box = zone.box;
        const bool diagonal = box.secondLower <= box.firstUpper
                                  ? box.firstLower <= box.secondUpper
                                  : track.within(box.firstUpper, box.secondLower, delta);
        const double again = box.firstLower + track.period();
        const bool around = track.closed() && (again <= box.secondUpper ||
                                               track.within(box.secondUpper, again, delta));
        if (diagonal || around || zoneOnPiece(track, pieces, zone, delta)) {
            return;
        }
    }
    const auto closest = closestOf(track, group);
    const bool atEnd = !track.closed() &&
                       (closest.u == track.lowest() || closest.v == track.highest()) &&
                       closest.distance <= kContactFraction * delta;
    if (!atEnd && changesSide(track, group)) {
        const auto certified = certify(track, closest.u, closest.v);
        found.push_back(foundAt(track, SelfMeetingKind::crossing, certified.value_or(group.box),
                                closest.u, closest.v, certified.has_value(), delta));
        return;
    }
    if (closest.distance <= kContactFraction * delta) {
        found.push_back(foundAt(track, SelfMeetingKind::contact, group.box, closest.u, closest.v,
                                false, delta));
    }
}

std::vector<SelfMeeting> meetingsOf(const Track& track, const Search& search) {
    std::vector<Found> found;
    const auto pieces = placedPieces(track, search.pieces);
    for (const auto& crossing : search.crossings) {
        const auto& box = crossing.box;
        const auto at = refined(track, box, middleOf(box.firstLower, box.firstUpper),
                                middleOf(box.secondLower, box.secondUpper));
        // A smaller box around the same solution, when there is one.
        const auto small = certify(track, at.u, at.v);
        const bool within =
            small && box.firstLower <= small->firstLower && small->firstUpper <= box.firstUpper &&
            box.secondLower <= small->secondLower && small->secondUpper <= box.secondUpper;
        auto one = foundAt(track, SelfMeetingKind::crossing, within ? *small : box, at.u, at.v,
                           true, crossing.delta);
        const double r = kBreakFactor * crossing.delta;
        if (!onPiece(track, pieces, one.meeting.u, one.meeting.v, r)) {
            found.push_back(one);
        }
    }
    for (const auto& group : groupsOf(track, search.zones, track.closed())) {
        meetingOfGroup(track, pieces, group, found);
    }
    // The certified crossings first, then the others, then the contacts: each
    // is kept when none before it is the same meeting.
    const auto rank = [](const SelfMeeting& m) {
        if (m.kind == SelfMeetingKind::contact) {
            return 2;
        }
        return m.certified ? 0 : 1;
    };
    std::stable_sort(found.begin(), found.end(), [&rank](const Found& a, const Found& b) {
        return rank(a.meeting) < rank(b.meeting);
    });
    std::vector<SelfMeeting> result;
    // The point of each: the two passages of a meeting are within delta or so.
    std::vector<Point2> points;
    for (const auto& [meeting, delta] : found) {
        // A loop within the band.
        if (meeting.u == meeting.v || track.samePassage(meeting.u, meeting.v, delta)) {
            continue;
        }
        const double r = delta * (meeting.certified ? kBreakFactor : kSameMeetingFactor);
        const auto& m = meeting;
        const auto p = track.at(m.u);
        const double most = reachOf(track, r, delta);
        bool known = false;
        for (std::size_t i = 0; i < result.size() && !known; ++i) {
            const auto& o = result[i];
            known = distance(p, points[i]) <= most &&
                    ((track.samePassage(m.u, o.u, r) && track.samePassage(m.v, o.v, r)) ||
                     (track.closed() && track.samePassage(m.u, o.v, r) &&
                      track.samePassage(m.v, o.u, r)));
        }
        if (!known) {
            result.push_back(meeting);
            points.push_back(p);
        }
    }
    std::stable_sort(result.begin(), result.end(), [](const SelfMeeting& a, const SelfMeeting& b) {
        return a.u < b.u || (a.u == b.u && a.v < b.v);
    });
    return result;
}

// --- Repeated stretches --------------------------------------------------------------

// The pieces joined where one goes on from another on both branches.
std::vector<Piece> joined(const Track& track, std::vector<Piece> pieces) {
    std::stable_sort(pieces.begin(), pieces.end(),
                     [](const Piece& a, const Piece& b) { return a.a0 < b.a0; });
    std::vector<Piece> result;
    // The point where each of them ends.
    std::vector<Point2> ends;
    for (const auto& piece : pieces) {
        const double r = kJoinFactor * piece.delta;
        const double most = reachOf(track, r, piece.delta);
        const auto from = track.at(piece.a0);
        std::size_t before = 0;
        while (before < result.size()) {
            const auto& p = result[before];
            if (distance(ends[before], from) <= most && p.reversed() == piece.reversed() &&
                track.within(p.a1, piece.a0, r) && track.within(p.b1, piece.b0, r)) {
                break;
            }
            ++before;
        }
        if (before == result.size()) {
            result.push_back(piece);
            ends.push_back(track.at(piece.a1));
        } else {
            result[before].a1 = piece.a1;
            result[before].b1 = piece.b1;
            ends[before] = track.at(piece.a1);
        }
    }
    return result;
}

// The parameters on the other branch of the pieces that hold u on one of them.
std::vector<double> imagesOf(const Track& track, const std::vector<Piece>& pieces, double u) {
    std::vector<double> result;
    const auto p = track.at(u);
    for (const auto& piece : pieces) {
        if (piece.a0 <= u && u <= piece.a1) {
            result.push_back(track.nearest(p, piece.lowB(), piece.highB()).parameter);
        }
        if (piece.lowB() <= u && u <= piece.highB()) {
            result.push_back(track.nearest(p, piece.a0, piece.a1).parameter);
        }
    }
    return result;
}

// The parameters that divide the traversals (see the top of this file), in
// order.
std::vector<double> breaksOf(const Track& track, const std::vector<Piece>& pieces, double band) {
    // A break, and the end of a piece whose image it is.
    struct Break {
        double parameter;
        std::size_t root;
    };

    std::set<double> known;
    std::vector<Break> pending;
    // The stretches where the point of a root already has a passage.
    std::set<std::pair<std::size_t, std::size_t>> passed;
    // The known breaks nearest along the curve are the two next to it.
    const auto isKnown = [&](double u) {
        const auto next = known.lower_bound(u);
        return (next != known.end() && track.within(u, *next, kBreakFactor * band)) ||
               (next != known.begin() && track.within(*std::prev(next), u, kBreakFactor * band));
    };
    const auto add = [&](double u, std::size_t root) {
        if (!isKnown(u) && passed.insert({root, track.stretchAt(u)}).second) {
            known.insert(u);
            pending.push_back({u, root});
        }
    };
    std::size_t roots = 0;
    for (const auto& piece : joined(track, pieces)) {
        for (const double u : {piece.a0, piece.a1, piece.b0, piece.b1}) {
            add(u, roots);
            ++roots;
        }
    }
    // add() makes the list longer while it is read.
    std::size_t next = 0;
    while (next < pending.size()) {
        const auto from = pending[next];
        ++next;
        for (const double image : imagesOf(track, pieces, from.parameter)) {
            add(track.snapped(image, band), from.root);
        }
    }
    return {known.begin(), known.end()};
}

// Some parameters of the interval between two breaks, on every stretch of it,
// in case one falls between two pieces; at least one. Next to a break the image
// of a point may be in the interval beyond the one that corresponds: the points
// there are left out, or all but the farthest in an interval that has no others.
std::vector<double> samplesOf(const Track& track, double from, double to, double band) {
    const auto start = track.at(from);
    const auto end = track.at(to);
    std::vector<double> result;
    double farthest = middleOf(from, to);
    double most = 0.0;
    const auto bounds = track.dividedAtCuts(from, to);
    for (std::size_t i = 0; i + 1 < bounds.size(); ++i) {
        for (const double part : {0.375, 0.5, 0.6875}) {
            const double u = bounds[i] + ((bounds[i + 1] - bounds[i]) * part);
            const auto p = track.at(u);
            const double d = std::min(distance(p, start), distance(p, end));
            if (d > kJoinFactor * band) {
                result.push_back(u);
            } else if (d > most) {
                most = d;
                farthest = u;
            }
        }
    }
    if (result.empty()) {
        result.push_back(farthest);
    }
    return result;
}

// An interval between two consecutive breaks, by its index, and its sense.
struct Member {
    std::size_t interval = 0;
    bool reversed = false;
};

// The distances between the intervals that the pieces relate to each other.
class Spacing {
public:
    Spacing(const Track& track, const std::vector<MonotoneStretch>& stretches,
            const std::vector<double>& breaks, const std::vector<Member>& members, double band) {
        // Some points of the first interval, and the points of each interval
        // next to them.
        const double from = breaks[members.front().interval];
        const double to = breaks[members.front().interval + 1];
        const auto all = samplesOf(track, from, to, band);
        std::vector<Point2> samples;
        const auto step = (all.size() / kGroupSamples) + 1;
        for (std::size_t i = step / 2; i < all.size(); i += step) {
            samples.push_back(track.at(all[i]));
        }
        for (const auto& member : members) {
            m_feet.push_back(feetOf(track, stretches, breaks[member.interval],
                                    breaks[member.interval + 1], samples, band));
        }
    }

    // The distance between two of the intervals, by their places in the list.
    [[nodiscard]] double between(std::size_t i, std::size_t j) const {
        double most = 0.0;
        for (std::size_t k = 0; k < m_feet[i].size(); ++k) {
            most = std::max(most, Track::gap(m_feet[i][k], m_feet[j][k]));
        }
        return most;
    }

private:
    // The points of the curve on [from, to] at the same places as the samples, with
    // no rounding of their parameters (see the top). Only the ends of the interval
    // are rounded: what is there may be a step beyond.
    static std::vector<Track::Foot> feetOf(const Track& track,
                                           const std::vector<MonotoneStretch>& stretches,
                                           double from, double to,
                                           const std::vector<Point2>& samples, double band) {
        std::vector<std::vector<Bezier>> arcs;
        Point2 start;
        Point2 end;
        const auto bounds = track.dividedAtCuts(from, to);
        for (std::size_t i = 0; i + 1 < bounds.size(); ++i) {
            const auto next = std::upper_bound(
                stretches.begin(), stretches.end(), bounds[i],
                [](double u, const MonotoneStretch& stretch) { return u < stretch.from; });
            auto arc =
                evenBeziers(arcOf(track, *std::prev(next)), bounds[i], bounds[i + 1], kEvenWeights);
            start = i == 0 ? arc.front().from : start;
            end = arc.back().to;
            arcs.push_back(std::move(arc));
        }
        const auto isAt = [](Point2 p, Point2 q) {
            return p.x == q.x && p.y == q.y;
        };
        std::vector<Track::Foot> feet;
        for (const auto& p : samples) {
            SamePlace best;
            for (const auto& arc : arcs) {
                const auto here = samePlace(arc, p, kGroupFraction * band, 0.0);
                if (here.distance < best.distance) {
                    best = here;
                }
            }
            Track::Foot foot{best.point, {0.0, 0.0}};
            if (isAt(best.point, start)) {
                foot.step = track.stepAt(from);
            } else if (isAt(best.point, end)) {
                foot.step = track.stepAt(to);
            }
            feet.push_back(foot);
        }
        return feet;
    }

    std::vector<std::vector<Track::Foot>> m_feet;
};

// The intervals that the pieces relate to each other, in order, divided in
// groups whose members are all near each other (see the top).
std::vector<std::vector<Member>> nearGroups(const Track& track,
                                            const std::vector<MonotoneStretch>& stretches,
                                            const std::vector<double>& breaks,
                                            const std::vector<Member>& members, double band) {
    struct Link {
        double distance;
        std::size_t a;
        std::size_t b;
    };

    const Spacing spacing(track, stretches, breaks, members, band);
    const double most = kGroupFraction * band;
    std::vector<Link> links;
    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = i + 1; j < members.size(); ++j) {
            const double d = spacing.between(i, j);
            if (d <= most) {
                links.push_back({d, i, j});
            }
        }
    }
    if (links.size() == members.size() * (members.size() - 1) / 2) {
        return {members};
    }
    // The nearest first: the intervals that run one stretch exactly stay
    // together.
    std::stable_sort(links.begin(), links.end(),
                     [](const Link& a, const Link& b) { return a.distance < b.distance; });
    std::vector<std::vector<std::size_t>> groups;
    std::vector<std::size_t> groupOf;
    for (std::size_t i = 0; i < members.size(); ++i) {
        groups.push_back({i});
        groupOf.push_back(i);
    }
    const auto allNear = [&](const std::vector<std::size_t>& one,
                             const std::vector<std::size_t>& two) {
        return std::all_of(one.begin(), one.end(), [&](std::size_t i) {
            return std::all_of(two.begin(), two.end(),
                               [&](std::size_t j) { return spacing.between(i, j) <= most; });
        });
    };
    for (const auto& link : links) {
        const auto a = std::min(groupOf[link.a], groupOf[link.b]);
        const auto b = std::max(groupOf[link.a], groupOf[link.b]);
        if (a == b || !allNear(groups[a], groups[b])) {
            continue;
        }
        for (const auto j : groups[b]) {
            groupOf[j] = a;
            groups[a].push_back(j);
        }
        groups[b].clear();
    }
    std::vector<std::vector<Member>> result;
    for (auto& group : groups) {
        std::sort(group.begin(), group.end());
        std::vector<Member> chosen;
        chosen.reserve(group.size());
        for (const auto i : group) {
            chosen.push_back(members[i]);
        }
        if (!chosen.empty()) {
            result.push_back(std::move(chosen));
        }
    }
    return result;
}

std::vector<RepeatedStretch> repeatedOf(const Track& track,
                                        const std::vector<MonotoneStretch>& stretches,
                                        const std::vector<Piece>& pieces) {
    std::vector<RepeatedStretch> result;
    if (pieces.empty()) {
        return result;
    }
    double band = 0.0;
    for (const auto& piece : pieces) {
        band = std::max(band, piece.delta);
    }
    const auto breaks = breaksOf(track, pieces, band);
    if (breaks.size() < 2) {
        return result;
    }
    const std::size_t count = breaks.size() - 1;
    std::vector<std::vector<Member>> links(count);
    // The place of the interval that holds u, or `count` when none does.
    const auto intervalAt = [&](double u) {
        const auto next = std::upper_bound(breaks.begin(), breaks.end(), u);
        const auto place = static_cast<std::size_t>(next - breaks.begin());
        return place == 0 ? count : place - 1;
    };
    // The interval that holds the image of u on the parameters [lo, hi]: no search
    // is needed when it holds them all.
    const auto imageIn = [&](double u, double lo, double hi) {
        const auto place = intervalAt(lo);
        return place < count && hi <= breaks[place + 1]
                   ? place
                   : intervalAt(track.nearest(track.at(u), lo, hi).parameter);
    };
    for (std::size_t i = 0; i < count; ++i) {
        for (const double u : samplesOf(track, breaks[i], breaks[i + 1], band)) {
            const auto link = [&](std::size_t j, bool reversed) {
                if (j != i && j < count) {
                    links[i].push_back({j, reversed});
                    links[j].push_back({i, reversed});
                }
            };
            for (const auto& piece : pieces) {
                if (piece.a0 <= u && u <= piece.a1) {
                    link(imageIn(u, piece.lowB(), piece.highB()), piece.reversed());
                }
                if (piece.lowB() <= u && u <= piece.highB()) {
                    link(imageIn(u, piece.a0, piece.a1), piece.reversed());
                }
            }
        }
    }
    std::vector<bool> taken(count, false);
    for (std::size_t start = 0; start < count; ++start) {
        if (taken[start] || links[start].empty()) {
            continue;
        }
        taken[start] = true;
        std::vector<Member> members{{start, false}};
        for (std::size_t k = 0; k < members.size(); ++k) {
            const auto from = members[k];
            for (const auto& link : links[from.interval]) {
                if (!taken[link.interval]) {
                    taken[link.interval] = true;
                    members.push_back({link.interval, link.reversed != from.reversed});
                }
            }
        }
        std::sort(members.begin(), members.end(),
                  [](const Member& a, const Member& b) { return a.interval < b.interval; });
        for (const auto& group : nearGroups(track, stretches, breaks, members, band)) {
            if (group.size() < 2) {
                continue;
            }
            RepeatedStretch stretch;
            for (const auto& member : group) {
                stretch.traversals.push_back({breaks[member.interval], breaks[member.interval + 1],
                                              member.reversed != group.front().reversed});
            }
            result.push_back(std::move(stretch));
        }
    }
    // The groups of one start may begin after a later start.
    std::stable_sort(result.begin(), result.end(),
                     [](const RepeatedStretch& a, const RepeatedStretch& b) {
                         return a.traversals.front().from < b.traversals.front().from;
                     });
    return result;
}

#ifndef NDEBUG
bool validRays(const SplineMeaning& spline, const SelfRays& rays) {
    const bool start = !rays.start || (!spline.closed && *rays.start < spline.first &&
                                       !checkParameter(spline, *rays.start, 0));
    const bool end = !rays.end || (!spline.closed && *rays.end > spline.last &&
                                   !checkParameter(spline, *rays.end, 0));
    return start && end;
}
#endif

}  // namespace

std::vector<MonotoneStretch> monotoneStretches(const SplineMeaning& spline, const SelfRays& rays) {
    assert(validRays(spline, rays));
    return stretchesOf(Track(spline, rays), kRelativeSplineBand * spline.magnitude);
}

SplineSelf splineSelf(const SplineMeaning& spline, const SelfRays& rays) {
    assert(validRays(spline, rays));
    SplineSelf result;
    result.delta = kRelativeSplineBand * spline.magnitude;
    Track track(spline, rays);
    result.stretches = stretchesOf(track, result.delta);
    track.setCuts(result.stretches);
    const auto search = searchAll(track, result.stretches);
    result.meetings = meetingsOf(track, search);
    result.repeated = repeatedOf(track, result.stretches, search.pieces);
    return result;
}

}  // namespace solid_space::geom2d::detail

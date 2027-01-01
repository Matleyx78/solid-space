// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The rule of detectBoundary among curves of any kind (any_boundary_rule.hpp;
// stage 0.5, package PS8).
//
// Why the curves of curves.hpp keep their exact answers. applyRule() runs on
// them alone, and nothing it decides is decided again here: an ellipse or a
// spline may only take a freedom away (an end that lies on it is not free) or
// come first on an extension. The links of applyRule() are found again with the
// other ends, by the same exact comparison of doubles: a link needs a free end,
// and an end that is no longer free can only lose one.
//
// Why an extension is looked for in two steps. P counts only within epsilon of
// its end e, so where no curve passes near e there is nothing to do, whatever
// the curves farther along the extension: most ends stop at this test, already
// made in step 1 (compareWith()). Otherwise a curve met before P changes the
// answer even beyond its own epsilon, which may be much smaller than the one of
// P. On a straight extension such a curve is not farther than P, so the search
// goes as far as the widest window() of the curves near e (reachOf()), for all
// the curves alike; the epsilon of the first point found is read only then
// (settle()). On a circle or an ellipse it may be anywhere, since a flat ellipse,
// or a circle as small as epsilon, comes back near e from the other side: every
// curve near the carrier is read.
//
// The errors. A common point of intersectPair() is within delta of the exact
// one. The ray of a spline is taken as a Segment from its rounded end e, whose
// other end is rounded by at most 2^-53 of its own coordinates: a point of the
// ray moves by about 2^-53 of the coordinates of e and of its own, far below
// delta.
//
// The band of a ray. The window a ray is looked at in may be much larger than the
// curves near e, and intersectPair() reads delta from the two curves given to it.
// Against another spline the ray is therefore cut where it leaves the box of that
// spline (rayOf()): it does not meet it beyond, and delta is then the one of the
// two splines, whatever the window. Against the other curves a Segment is
// exact, and splineSelf() keeps the band of its own rays local.

#include "any_boundary_rule.hpp"

#include "any_pairs.hpp"
#include "curve_meaning.hpp"
#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "loop_sides.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/any_region.hpp"
#include "solid_space/geom2d/spline.hpp"
#include "solid_space/robust/point.hpp"
#include "spline_self.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <set>
#include <tuple>
#include <type_traits>
#include <utility>

namespace solid_space::geom2d::detail {
namespace {

// An end is on a curve when its computed distance is at most this fraction of
// delta (any_boundary_rule.hpp, "Exact and band").
constexpr double kContactFraction = 0.5;
// The windows that only skip what is too far are this many times as wide as
// they need, for the roundings of their bounds.
constexpr double kWindowFactor = 2.0;

Dyadic square(const Dyadic& value) {
    return value * value;
}

// True when two points of doubles are the same point (+0 and -0 are).
bool samePoints(Point2 a, Point2 b) {
    return a.x == b.x && a.y == b.y;
}

double reach(Point2 p) {
    return std::max(std::fabs(p.x), std::fabs(p.y));
}

// |(x, y)|, scaled so that no square overflows or underflows: a few units of
// 2^-53 relative.
double length(double x, double y) {
    const double large = std::max(std::fabs(x), std::fabs(y));
    if (!(large > 0.0)) {
        return 0.0;
    }
    const double ratio = std::min(std::fabs(x), std::fabs(y)) / large;
    return large * std::sqrt(1.0 + (ratio * ratio));
}

double distance(Point2 a, Point2 b) {
    return length(a.x - b.x, a.y - b.y);
}

// True when the exact distance between two points of doubles is at most eps.
bool within(Point2 a, Point2 b, double eps) {
    const Dyadic dx = Dyadic(a.x) - Dyadic(b.x);
    const Dyadic dy = Dyadic(a.y) - Dyadic(b.y);
    return compare(square(dx) + square(dy), square(Dyadic(eps))) != Sign::positive;
}

double bandOf(double magnitude) {
    return kRelativeSplineBand * magnitude;
}

Box grown(const Box& box, double by) {
    return Box{box.minX - by, box.minY - by, box.maxX + by, box.maxY + by};
}

Box boxAt(Point2 p) {
    return Box{p.x, p.y, p.x, p.y};
}

// The box of the whole carrying ellipse: its extent along x is
// sqrt(a.x^2 + b.x^2), with b = ratio (-a.y, a.x), along y likewise.
Box carrierBox(const Ellipse& ellipse) {
    const Point2 a = ellipse.majorAxis;
    const double x = length(a.x, ellipse.ratio * a.y);
    const double y = length(a.y, ellipse.ratio * a.x);
    return Box{ellipse.center.x - x, ellipse.center.y - y, ellipse.center.x + x,
               ellipse.center.y + y};
}

// True when every point of a box is within delta of a point of it (the largest
// distances along the two axes taken together: a little early, in the band).
bool isSmall(const Box& box, Point2 end, double magnitude) {
    const double dx = std::max(box.maxX - end.x, end.x - box.minX);
    const double dy = std::max(box.maxY - end.y, end.y - box.minY);
    return length(dx, dy) <= bandOf(std::max(magnitude, reach(end)));
}

std::optional<Curve> plainCurve(const AnyCurve& curve) {
    return std::visit(
        [](const auto& data) -> std::optional<Curve> {
            using T = std::decay_t<decltype(data)>;
            if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                return std::nullopt;
            } else {
                return data;
            }
        },
        curve);
}

// The point of the carrier of a curve of curves.hpp nearest to a point, exactly
// on the carrier (from the centre of a circle, the start).
ExactPoint onCarrierNear(const CurveMeaning& meaning, Point2 p) {
    if (const auto* line = std::get_if<LineMeaning>(&meaning.support)) {
        const ExactVector start = exactVector(line->start);
        const ExactVector end = exactVector(line->end);
        const ExactVector along{end.x - start.x, end.y - start.y};
        const Dyadic squared = square(along.x) + square(along.y);
        const Dyadic dot = (Dyadic(p.x) - start.x) * along.x + (Dyadic(p.y) - start.y) * along.y;
        ExactPoint foot;
        foot.rational = {start.x * squared + along.x * dot, start.y * squared + along.y * dot};
        foot.weight = squared;
        return foot;
    }
    const auto& arc = std::get<ArcMeaning>(meaning.support);
    const ExactVector direction{arc.circle.weight * Dyadic(p.x) - arc.circle.centerX,
                                arc.circle.weight * Dyadic(p.y) - arc.circle.centerY};
    const bool centre = direction.x.isZero() && direction.y.isZero();
    return pointInDirection(arc.circle, centre ? arc.startDirection : direction);
}

// The distance of a curve from a point, and its nearest point when that is an
// end of the curve.
struct Nearest {
    double distance = 0.0;
    std::optional<Point2> end;
};

Nearest nearestOn(const AnyRuleCurve& curve, Point2 p) {
    if (curve.plain) {
        // The foot is rounded correctly, so the distance is within a few units
        // of 2^-53 of the coordinates.
        const ExactPoint foot = onCarrierNear(curve.plain->meaning, p);
        if (curve.closed || takesPart(locate(curve.plain->meaning, foot), Extension::none)) {
            const Point2 rounded = nearestPoint(foot);
            const bool atEnd = !curve.closed &&
                               (samePoints(rounded, curve.start) || samePoints(rounded, curve.end));
            return {distance(rounded, p), atEnd ? std::optional(rounded) : std::nullopt};
        }
        const bool first = distance(curve.start, p) <= distance(curve.end, p);
        const Point2 end = first ? curve.start : curve.end;
        return {distance(end, p), end};
    }
    const auto read = [&](const auto& found, Location location) {
        const bool atEnd =
            !curve.closed && (location == Location::atStart || location == Location::atEnd);
        return Nearest{found.distance, atEnd ? std::optional(found.point) : std::nullopt};
    };
    if (const auto* ellipse = std::get_if<Ellipse>(&curve.curve)) {
        const auto found = nearest(*ellipse, p).value();
        return read(found, found.location);
    }
    const auto found = nearest(std::get<Spline>(curve.curve), p).value();
    return read(found, found.position.location);
}

// A point that an extension may reach.
struct Candidate {
    std::size_t curve = 0;
    /// Grows from the end outward: the distance along a ray, the turn on an
    /// ellipse. Not read on a curve of curves.hpp, which orders `exact`.
    double order = 0.0;
    Point2 point;
    AnyPosition position;
    /// On a curve of curves.hpp: the point exactly on its carrier.
    std::optional<ExactPoint> exact;
    /// The curve of the end and the one met are both of curves.hpp: an exact
    /// decision.
    bool decided = false;
};

// The points of an extension, and the curves met at the end itself (in the
// band: the end is on them).
struct Findings {
    std::vector<Candidate> beyond;
    std::vector<std::size_t> atEnd;
};

// The turn from the start of an elliptical arc to a point beyond its end, from
// the parameters: in [sweep, 2 pi], where a rounding next to either end of the
// extension may not leave it.
double turnBeyond(const Ellipse& ellipse, double parameter) {
    const double start = reducedParameter(ellipse.startParameter);
    double sweep = reducedParameter(ellipse.endParameter) - start;
    sweep += sweep > 0.0 ? 0.0 : kFullTurn;
    double turn = parameter - start;
    turn += turn < 0.0 ? kFullTurn : 0.0;
    if (turn >= sweep) {
        return turn;
    }
    return turn < 0.5 * sweep ? kFullTurn : sweep;
}

// The ray of the extension at an end of a spline, as far as it matters.
struct Ray {
    Segment segment;
    /// The parameter of the spline that a unit of length is worth, negative at
    /// the start.
    double pace = 0.0;
};

constexpr Box kDomain{-robust::kMaxCoordinate, -robust::kMaxCoordinate, robust::kMaxCoordinate,
                      robust::kMaxCoordinate};

// The ray up to `run`, or to where it leaves for good a box or the domain;
// nothing without room. No coordinate of its far end is beyond those of its
// start and of the box.
std::optional<Ray> rayOf(const SplineMeaning& spline, bool atStart, double run, const Box& box) {
    const SplineEnd& end = atStart ? spline.start : spline.end;
    const ExactVector& velocity = end.velocity.rational;
    // Scaled by the larger coordinate: a velocity may be beyond the range of
    // the doubles (two knots very near).
    const Dyadic x = velocity.x.abs();
    const Dyadic y = velocity.y.abs();
    const Dyadic& large = compare(x, y) == Sign::positive ? x : y;
    const double vx = quotientToDouble(velocity.x, large);
    const double vy = quotientToDouble(velocity.y, large);
    const double outward = (atStart ? -1.0 : 1.0) / length(vx, vy);
    const Point2 from = end.rounded;
    const auto cut = [&](double at, double along, double lowest, double highest) {
        if (along != 0.0) {
            const double room = along > 0.0 ? highest - at : at - lowest;
            run = std::min(run, std::max(room, 0.0) / std::fabs(along));
        }
    };
    for (const Box& limits : {box, kDomain}) {
        cut(from.x, vx * outward, limits.minX, limits.maxX);
        cut(from.y, vy * outward, limits.minY, limits.maxY);
    }
    const auto inside = [](double value) {
        return std::clamp(value, -robust::kMaxCoordinate, robust::kMaxCoordinate);
    };
    const Point2 to{inside(from.x + run * vx * outward), inside(from.y + run * vy * outward)};
    if (samePoints(from, to)) {
        return std::nullopt;
    }
    const exact::Interval speed = lengthOf(end.velocity);
    const bool known = exact::isKnown(speed) && speed.centre > 0.0;
    return Ray{{from, to}, known ? (atStart ? -1.0 : 1.0) / speed.centre : 0.0};
}

// The parameter of the far end of a ray, or the last double toward the end `u`
// of the spline whose point is within the domain: a ray cut at the border ends
// on it, and the roundings of its parameter, and of the end itself, may cross
// it. What is lost is below a few roundings of the coordinates. `u` when no
// double in between is within the domain.
double withinBorder(const SplineMeaning& spline, double u, double far) {
    if (!checkParameter(spline, far, 0)) {
        return far;
    }
    // Each step halves the doubt: these reach the doubles next to each other
    // wherever the border is not nearer to the end than a rounding.
    constexpr int kSteps = 64;
    double inside = u;
    double outside = far;
    for (int step = 0; step < kSteps; ++step) {
        const double middle = inside + (0.5 * (outside - inside));
        if (middle == inside || middle == outside) {
            break;
        }
        (checkParameter(spline, middle, 0) ? outside : inside) = middle;
    }
    return inside;
}

// Boxes that together contain a spline: on a monotone stretch the curve between
// two parameters is in the box of its points there, grown by the sag of
// spline_self.hpp (below delta). They are much tighter than the box of the
// whole curve, so most ends never reach nearest().
struct Trace {
    /// In order of the parameter, the same number for each monotone stretch.
    std::vector<Box> boxes;
    std::size_t parts = 1;
};

Trace traceOf(const SplineMeaning& spline) {
    constexpr std::size_t kMostParts = 4;
    constexpr std::size_t kBoxes = 64;
    const auto stretches = monotoneStretches(spline);
    const std::size_t parts = std::clamp(kBoxes / stretches.size(), std::size_t{1}, kMostParts);
    std::vector<Box> boxes;
    for (const MonotoneStretch& stretch : stretches) {
        Point2 from = roundedPointAt(spline, stretch.from);
        for (std::size_t i = 1; i <= parts; ++i) {
            const double share = static_cast<double>(i) / static_cast<double>(parts);
            const double u =
                i == parts ? stretch.to : stretch.from + (share * (stretch.to - stretch.from));
            const Point2 to = roundedPointAt(spline, u);
            boxes.push_back(grown(boxHull(boxAt(from), boxAt(to)), bandOf(spline.magnitude)));
            from = to;
        }
    }
    return {std::move(boxes), parts};
}

// True when a box is near a stretch of a spline other than the one at its start
// (or at its end), which does not come back to that end.
bool nearAnother(const Trace& trace, const Box& box, bool butFirst) {
    const std::span<const Box> boxes = trace.boxes;
    const std::size_t others = boxes.size() - trace.parts;
    return std::ranges::any_of(boxes.subspan(butFirst ? trace.parts : 0, others),
                               [&](const Box& other) { return overlaps(box, other); });
}

// A lower bound of the distance of a point from a whole ellipse, but for a few
// roundings of the coordinates: the affine map that takes the ellipse to the
// circle of its minor semi-axis lengthens nothing.
double apartFrom(const Ellipse& ellipse, Point2 p) {
    const double major = length(ellipse.majorAxis.x, ellipse.majorAxis.y);
    const double ux = ellipse.majorAxis.x / major;
    const double uy = ellipse.majorAxis.y / major;
    const double dx = p.x - ellipse.center.x;
    const double dy = p.y - ellipse.center.y;
    const double along = ellipse.ratio * ((dx * ux) + (dy * uy));
    return std::fabs(length(along, (dy * ux) - (dx * uy)) - (ellipse.ratio * major));
}

// Steps 1, 2 and 3, in order.
class RuleBuilder {
public:
    RuleBuilder(std::span<const AnyCurve> curves, const robust::TolerancePolicy& policy)
        : m_policy(policy) {
        m_rule.inputCount = curves.size();
        keepCurves(curves);
        for (const AnyRuleCurve& curve : m_rule.curves) {
            m_rule.largestMagnitude = std::max(m_rule.largestMagnitude, curve.magnitude);
        }
        findFreeEnds();
        addLinks();
        // Every end sees the curves of step 1, not what was moved before it.
        for (std::size_t end = 0; end < m_rule.freeEnd.size(); ++end) {
            if (m_rule.freeEnd[end] && !m_rule.linked[end]) {
                if (m_rule.curves[end / 2].spline) {
                    extendRay(end);
                } else {
                    extendCarrier(end);
                }
            }
        }
        finish();
    }

    [[nodiscard]] AnyBoundaryRule take() { return std::move(m_rule); }

private:
    void keepCurves(std::span<const AnyCurve> curves) {
        std::vector<Curve> plain;
        std::vector<std::size_t> inputs;
        for (std::size_t i = 0; i < curves.size(); ++i) {
            if (const auto curve = plainCurve(curves[i])) {
                plain.push_back(*curve);
                inputs.push_back(i);
            }
        }
        m_base = applyRule(plain, m_policy);
        for (SkippedInput skipped : m_base.skipped) {
            skipped.index = inputs[skipped.index];
            skipped.diagnosis.input = skipped.index + 1;
            m_rule.skipped.push_back(std::move(skipped));
        }
        std::size_t next = 0;
        for (std::size_t i = 0; i < curves.size(); ++i) {
            if (!plainCurve(curves[i])) {
                keepNew(curves[i], i);
            }
            for (; next < m_base.curves.size() && inputs[m_base.curves[next].input] == i; ++next) {
                RuleCurve given = m_base.curves[next];
                given.input = i;
                m_piece.push_back(next);
                m_rule.curves.push_back({i, toAnyCurve(given.meaning.curve), given, nullptr,
                                         given.magnitude, given.whole, given.start, given.end,
                                         given.box});
            }
        }
        std::stable_sort(
            m_rule.skipped.begin(), m_rule.skipped.end(),
            [](const SkippedInput& a, const SkippedInput& b) { return a.index < b.index; });
    }

    // An ellipse or a spline. The checks and the box are those of the same
    // curve as a side of a loop (loop_sides.hpp).
    void keepNew(const AnyCurve& curve, std::size_t input) {
        if (auto problem = checkAnyCurve(curve, input + 1)) {
            m_rule.skipped.push_back({input, std::move(*problem)});
            return;
        }
        CurveLoop alone;
        alone.pieces.push_back({curve, false});
        const auto checked = checkedLoopSides(alone, input + 1);
        if (!checked.hasValue()) {
            m_rule.skipped.push_back(
                {input,
                 Diagnosis{DiagnosisCode::outOfDomain, input + 1,
                           "a point of the carrying ellipse is beyond the coordinate domain"}});
            return;
        }
        const LoopSide& side = checked.value().sides.front();
        AnyRuleCurve kept;
        kept.input = input;
        kept.curve = curve;
        if (const auto* spline = std::get_if<std::shared_ptr<const SplineMeaning>>(&side.carrier)) {
            kept.spline = *spline;
            kept.start = (*spline)->start.rounded;
            kept.end = (*spline)->end.rounded;
        } else {
            const Endpoints ends = endpoints(std::get<Ellipse>(curve)).value();
            kept.start = ends.start;
            kept.end = ends.end;
        }
        kept.magnitude = anyMagnitude(curve);
        kept.box = side.box;
        kept.closed = side.whole || samePoints(kept.start, kept.end);
        if (kept.closed && !side.whole && isSmall(kept.box, kept.start, kept.magnitude)) {
            return;
        }
        m_piece.push_back(0);
        m_rule.curves.push_back(std::move(kept));
    }

    // delta for a judgement about two curves and a point.
    [[nodiscard]] double band(std::size_t k, std::size_t j, Point2 p) const {
        return bandOf(std::max({m_rule.curves[k].magnitude, m_rule.curves[j].magnitude, reach(p)}));
    }

    [[nodiscard]] double epsilon(std::size_t k, std::size_t j) const {
        return m_policy.epsilon(std::max(m_rule.curves[k].magnitude, m_rule.curves[j].magnitude));
    }

    // The two ends of the same curve are linked only when it is not straight.
    [[nodiscard]] bool isCurved(std::size_t k) const {
        const auto& plain = m_rule.curves[k].plain;
        return !plain || std::holds_alternative<ArcMeaning>(plain->meaning.support);
    }

    // The end is on the curve: in the band, so it is told to step 5.
    void touch(std::size_t end, std::size_t curve) { m_contacts.emplace(end, curve); }

    void settleOn(std::size_t end, std::size_t curve) {
        m_rule.freeEnd[end] = false;
        touch(end, curve);
    }

    // Beyond this distance from an end, a curve is not within the tolerance.
    [[nodiscard]] double window(std::size_t end, std::size_t j) const {
        return kWindowFactor * (epsilon(end / 2, j) + band(end / 2, j, m_rule.endPoint(end)));
    }

    // Whether the end is a common point with the curve j, one of the two curves
    // being an ellipse or a spline; if not, whether the curve passes near it.
    void compareWith(std::size_t end, std::size_t j) {
        const AnyRuleCurve& curve = m_rule.curves[j];
        const Point2 p = m_rule.endPoint(end);
        if (!overlaps(grown(curve.box, m_widest), boxAt(p))) {
            return;
        }
        // The common case of curves drawn end to end, where nearest() is slow.
        if (samePoints(p, curve.start) || samePoints(p, curve.end)) {
            settleOn(end, j);
            return;
        }
        const double most = window(end, j);
        const Box around = grown(boxAt(p), most);
        const auto* ellipse = std::get_if<Ellipse>(&curve.curve);
        if ((ellipse != nullptr && apartFrom(*ellipse, p) > most) ||
            (curve.spline && std::ranges::none_of(m_traces[j].boxes, [&](const Box& box) {
                 return overlaps(around, box);
             }))) {
            return;
        }
        const Nearest found = nearestOn(curve, p);
        if (found.distance <= kContactFraction * band(end / 2, j, p) &&
            (!found.end || samePoints(*found.end, p))) {
            settleOn(end, j);
        } else if (found.distance <= most) {
            m_near.emplace(end, j);
        }
    }

    void findFreeEnds() {
        const std::size_t count = m_rule.curves.size();
        m_rule.freeEnd.assign(2 * count, false);
        m_rule.linked.assign(2 * count, false);
        m_rule.moved.assign(2 * count, std::nullopt);
        m_traces.resize(count);
        m_widest = kWindowFactor *
                   (m_policy.epsilon(m_rule.largestMagnitude) + bandOf(m_rule.largestMagnitude));
        for (std::size_t j = 0; j < count; ++j) {
            if (m_rule.curves[j].isNew()) {
                m_new.push_back(j);
            }
            if (m_rule.curves[j].spline) {
                m_traces[j] = traceOf(*m_rule.curves[j].spline);
            }
        }
        for (std::size_t end = 0; end < 2 * count; ++end) {
            const std::size_t k = end / 2;
            const AnyRuleCurve& curve = m_rule.curves[k];
            if (curve.closed) {
                continue;
            }
            m_rule.freeEnd[end] = curve.isNew() || m_base.freeEnd[2 * m_piece[k] + end % 2];
            // Two curves of curves.hpp are already decided.
            const std::size_t others = curve.isNew() ? count : m_new.size();
            for (std::size_t i = 0; i < others; ++i) {
                const std::size_t j = curve.isNew() ? i : m_new[i];
                if (j != k) {
                    compareWith(end, j);
                }
            }
        }
        for (const std::size_t k : m_new) {
            if (m_rule.curves[k].spline && !m_rule.curves[k].closed) {
                findSelfContacts(k);
            }
        }
    }

    // The ends of an open spline that lie on another part of it. Its two ends,
    // when near each other, are distinct points: they are left to step 2.
    void findSelfContacts(std::size_t k) {
        const AnyRuleCurve& curve = m_rule.curves[k];
        const SplineMeaning& spline = *curve.spline;
        if (!nearAnother(m_traces[k], boxAt(curve.start), true) &&
            !nearAnother(m_traces[k], boxAt(curve.end), false)) {
            return;
        }
        const SplineSelf self = splineSelf(spline);
        for (const SelfMeeting& meeting : self.meetings) {
            const bool atStart = meeting.u <= spline.first;
            const bool atEnd = meeting.v >= spline.last;
            if (atStart != atEnd) {
                settleOn(2 * k + (atStart ? 0 : 1), k);
            }
        }
        for (const RepeatedStretch& stretch : self.repeated) {
            for (const Traversal& traversal : stretch.traversals) {
                if (traversal.from <= spline.first) {
                    settleOn(2 * k, k);
                }
                if (traversal.to >= spline.last) {
                    settleOn(2 * k + 1, k);
                }
            }
        }
    }

    // Step 2, as addLinks() of boundary.cpp.
    void addLinks() {
        std::vector<std::size_t> ends;
        for (std::size_t end = 0; end < m_rule.freeEnd.size(); ++end) {
            if (!m_rule.curves[end / 2].closed) {
                ends.push_back(end);
            }
        }
        const auto before = [&](std::size_t end, double x) {
            return m_rule.endPoint(end).x < x;
        };
        std::stable_sort(ends.begin(), ends.end(), [&](std::size_t a, std::size_t b) {
            return before(a, m_rule.endPoint(b).x);
        });
        std::set<std::pair<std::size_t, std::size_t>> pairs;
        for (const std::size_t e : ends) {
            if (!m_rule.freeEnd[e]) {
                continue;
            }
            const Point2 here = m_rule.endPoint(e);
            for (auto it = std::lower_bound(ends.begin(), ends.end(), here.x - m_widest, before);
                 it != ends.end() && m_rule.endPoint(*it).x <= here.x + m_widest; ++it) {
                const std::size_t f = *it;
                const Point2 there = m_rule.endPoint(f);
                const bool may =
                    std::fabs(there.y - here.y) <= m_widest && (f / 2 != e / 2 || isCurved(e / 2));
                if (may && !samePoints(here, there) && within(here, there, epsilon(e / 2, f / 2))) {
                    pairs.emplace(std::min(e, f), std::max(e, f));
                }
            }
        }
        for (const auto& [a, b] : pairs) {
            const AnyRuleCurve& first = m_rule.curves[a / 2];
            const AnyRuleCurve& second = m_rule.curves[b / 2];
            m_rule.links.push_back({a, b, m_rule.endPoint(a), m_rule.endPoint(b), first.input,
                                    second.input, std::max(first.magnitude, second.magnitude)});
            m_rule.linked[a] = true;
            m_rule.linked[b] = true;
        }
        // The curves are by input, so a < b gives the lower index first.
        std::stable_sort(
            m_rule.links.begin(), m_rule.links.end(), [](const RuleLink& a, const RuleLink& b) {
                return std::tie(a.lowCurve, a.highCurve) < std::tie(b.lowCurve, b.highCurve);
            });
    }

    // The curves that compareWith() found near an end, by index.
    [[nodiscard]] std::vector<std::size_t> curvesNear(std::size_t end) const {
        std::vector<std::size_t> curves;
        for (auto it = m_near.lower_bound({end, 0}); it != m_near.end() && it->first == end; ++it) {
            curves.push_back(it->second);
        }
        return curves;
    }

    // True when the curve j may pass within the tolerance of an end that is not
    // on it.
    [[nodiscard]] bool nearEnd(std::size_t end, std::size_t j) const {
        if (m_rule.curves[end / 2].isNew() || m_rule.curves[j].isNew()) {
            return m_near.contains({end, j});
        }
        const Box around = grown(boxAt(m_rule.endPoint(end)), window(end, j));
        return overlaps(around, m_rule.curves[j].box);
    }

    // How far from an end a straight extension is looked at: the widest window
    // of the curves near it. P, whose tolerance reaches the end, is not farther.
    [[nodiscard]] double reachOf(std::size_t end) const {
        double reach = 0.0;
        for (std::size_t j = 0; j < m_rule.curves.size(); ++j) {
            if (j != end / 2 && nearEnd(end, j)) {
                reach = std::max(reach, window(end, j));
            }
        }
        return reach;
    }

    // True when the curve j may pass within `reach` of an end that is not on
    // it, whatever its own tolerance. A curve that is not near the end is beyond
    // its own window.
    [[nodiscard]] bool withinReach(std::size_t end, std::size_t j, double reach) const {
        return nearEnd(end, j) ||
               (window(end, j) < reach &&
                overlaps(grown(boxAt(m_rule.endPoint(end)), reach), m_rule.curves[j].box));
    }

    // Step 3 on the carrier: a line, a circle or an ellipse.
    void extendCarrier(std::size_t end) {
        const std::size_t k = end / 2;
        const AnyRuleCurve& curve = m_rule.curves[k];
        const bool straight = !isCurved(k);
        std::optional<ExactPoint> byRule;
        if (curve.plain) {
            byRule = m_base.moved[2 * m_piece[k] + end % 2];
        }
        const Box carrier = curve.plain ? curve.box : carrierBox(std::get<Ellipse>(curve.curve));
        // Only a curve near the end can be P; where applyRule() found P, one
        // met before it can take its place.
        const bool nearNew = !curvesNear(end).empty();
        const double reach = straight && (nearNew || byRule) ? reachOf(end) : 0.0;
        const auto crosses = [&](std::size_t j) {
            return straight ? withinReach(end, j, reach)
                            : overlaps(grown(carrier, band(k, j, {})), m_rule.curves[j].box);
        };
        const bool matters = nearNew || (byRule && std::ranges::any_of(m_new, crosses));
        Findings found;
        for (std::size_t j = 0; j < m_rule.curves.size() && matters; ++j) {
            if (j != k && crosses(j)) {
                meetCarrier(end, j, found);
            }
        }
        settle(end, found, byRule);
    }

    // What the curve j gives on the extension: the isolated points and the ends
    // of the shared stretches, which are the first points of a stretch since
    // the end, still free, is not on it.
    void meetCarrier(std::size_t end, std::size_t j, Findings& found) const {
        const auto pair = intersectPair(m_rule.curves[end / 2].curve, Extension::extended,
                                        m_rule.curves[j].curve, Extension::none);
        assert(pair.hasValue() && "two curves of step 1");
        const PairIntersection& met = pair.value();
        for (std::size_t i = 0; i < met.intersections.points.size(); ++i) {
            const AnyIntersectionPoint& at = met.intersections.points[i];
            const auto* form = met.exact ? std::get_if<ExactPoint>(&met.exactPoints[i]) : nullptr;
            addOnCarrier(end, j, at.point, at.onFirst, form, found);
        }
        for (std::size_t i = 0; i < met.intersections.overlaps.size(); ++i) {
            const AnyOverlap& overlap = met.intersections.overlaps[i];
            const auto* forms = met.exact ? &met.exactOverlapEnds[i] : nullptr;
            addOnCarrier(end, j, overlap.from.point, overlap.from.onFirst,
                         forms == nullptr ? nullptr : forms->data(), found);
            addOnCarrier(end, j, overlap.to.point, overlap.to.onFirst,
                         forms == nullptr ? nullptr : &forms->back(), found);
        }
    }

    void addOnCarrier(std::size_t end, std::size_t j, Point2 point, const AnyPosition& position,
                      const ExactPoint* exact, Findings& found) const {
        const AnyRuleCurve& curve = m_rule.curves[end / 2];
        const bool atStart = end % 2 == 0;
        Candidate candidate{j, 0.0, point, position, std::nullopt, false};
        candidate.decided = !curve.isNew() && !m_rule.curves[j].isNew();
        if (!candidate.decided &&
            distance(point, m_rule.endPoint(end)) <= band(end / 2, j, point)) {
            found.atEnd.push_back(j);
            return;
        }
        Location location = position.location;
        if (curve.plain) {
            const CurveMeaning& meaning = curve.plain->meaning;
            const ExactPoint on = exact != nullptr ? *exact : onCarrierNear(meaning, point);
            location = locate(meaning, on);
            candidate.exact = on;
        } else {
            const double turn = turnBeyond(std::get<Ellipse>(curve.curve), position.parameter);
            candidate.order = atStart ? -turn : turn;
        }
        // The rest of a circle or of an ellipse is past its end, from whichever
        // end it is seen.
        const bool before = atStart && !isCurved(end / 2);
        if (location == (before ? Location::beforeStart : Location::afterEnd)) {
            found.beyond.push_back(std::move(candidate));
        }
    }

    // Step 3 on the ray of a spline.
    void extendRay(std::size_t end) {
        const std::size_t k = end / 2;
        const bool atStart = end % 2 == 0;
        const SplineMeaning& spline = *m_rule.curves[k].spline;
        // The spline itself may be met within its own tolerance.
        const double reach = std::max(kWindowFactor * epsilon(k, k), reachOf(end));
        const auto ray = rayOf(spline, atStart, reach, kDomain);
        if (!ray) {
            return;
        }
        const double u = atStart ? spline.first : spline.last;
        const auto parameterAt = [&](Point2 p) {
            return u + distance(ray->segment.start, p) * ray->pace;
        };
        Findings found;
        const auto add = [&](std::size_t j, Point2 p, double parameter) {
            const double run = distance(ray->segment.start, p);
            if (run <= band(k, j, p)) {
                found.atEnd.push_back(j);
                return;
            }
            const Location location = atStart ? Location::beforeStart : Location::afterEnd;
            found.beyond.push_back({j, run, p, {location, parameter}, std::nullopt, false});
        };
        for (std::size_t j = 0; j < m_rule.curves.size(); ++j) {
            if (j == k || !withinReach(end, j, reach)) {
                continue;
            }
            // Grown by delta, so that the cut is not an end near the other spline.
            const AnyRuleCurve& other = m_rule.curves[j];
            const auto part = other.spline ? rayOf(spline, atStart, reach,
                                                   grown(other.box, band(k, j, ray->segment.start)))
                                           : ray;
            if (!part) {
                continue;
            }
            const auto pair =
                intersectPair(part->segment, Extension::none, other.curve, Extension::none);
            assert(pair.hasValue() && "a ray within the domain and a curve of step 1");
            for (const AnyIntersectionPoint& at : pair.value().intersections.points) {
                add(j, at.point, parameterAt(at.point));
            }
            for (const AnyOverlap& overlap : pair.value().intersections.overlaps) {
                add(j, overlap.from.point, parameterAt(overlap.from.point));
                add(j, overlap.to.point, parameterAt(overlap.to.point));
            }
        }
        // The spline itself (spline_self.hpp, SelfRays), unless the doubles
        // cannot hold the parameters of the ray (#337).
        const double far = withinBorder(spline, u, parameterAt(ray->segment.end));
        const auto onRay = [&](double at) {
            return atStart ? at < u : at > u;
        };
        const Box box = boxHull(boxAt(ray->segment.start), boxAt(ray->segment.end));
        if (nearAnother(m_traces[k], box, atStart) && onRay(far)) {
            SelfRays rays;
            (atStart ? rays.start : rays.end) = far;
            const auto addAt = [&](double at) {
                if (onRay(at)) {
                    add(k, roundedPointAt(spline, at), at);
                }
            };
            const SplineSelf self = splineSelf(spline, rays);
            for (const SelfMeeting& meeting : self.meetings) {
                addAt(atStart ? meeting.u : meeting.v);
            }
            for (const RepeatedStretch& stretch : self.repeated) {
                for (const Traversal& traversal : stretch.traversals) {
                    addAt(traversal.from);
                    addAt(traversal.to);
                }
            }
        }
        settle(end, found, std::nullopt);
    }

    // True when a candidate comes before another from the end outward.
    [[nodiscard]] bool earlier(std::size_t end, const Candidate& a, const Candidate& b) const {
        const auto& plain = m_rule.curves[end / 2].plain;
        if (!plain || !a.exact || !b.exact) {
            return a.order < b.order;
        }
        const Sign order = compareAlong(plain->meaning, *a.exact, *b.exact);
        return order == (end % 2 == 0 ? Sign::positive : Sign::negative);
    }

    // Takes the first of the points found, P, if the tolerance reaches it.
    // `byRule` is the answer of applyRule() for an end of a curve of curves.hpp:
    // it stands where no ellipse and no spline is at P.
    void settle(std::size_t end, const Findings& found, const std::optional<ExactPoint>& byRule) {
        for (const std::size_t j : found.atEnd) {
            settleOn(end, j);
        }
        if (!found.atEnd.empty()) {
            return;
        }
        const std::size_t k = end / 2;
        const auto firstOf = [&](const auto& counts) {
            const Candidate* first = nullptr;
            for (const Candidate& candidate : found.beyond) {
                if (counts(candidate) && (first == nullptr || earlier(end, candidate, *first))) {
                    first = &candidate;
                }
            }
            return first;
        };
        auto& moved = m_rule.moved[end];
        const auto keepRule = [&] {
            const auto& plain = m_rule.curves[k].plain;
            if (byRule && plain) {
                const auto at = positionOn(plain->meaning, *byRule);
                moved = MovedEnd{nearestPoint(*byRule), {at.location, at.station}, byRule};
            }
        };
        const Candidate* p = firstOf([](const Candidate&) { return true; });
        if (p == nullptr) {
            keepRule();
            return;
        }
        const auto near = [&](const Candidate& candidate) {
            return distance(candidate.point, p->point) <=
                   std::max(band(k, p->curve, p->point), band(k, candidate.curve, p->point));
        };
        // Where curves of curves.hpp meet exactly within the band of P, their
        // point is the vertex: step 5 is exact among them.
        if (!p->decided) {
            const Candidate* decided =
                firstOf([&](const Candidate& c) { return c.decided && near(c); });
            p = decided != nullptr ? decided : p;
        }
        double magnitude = m_rule.curves[k].magnitude;
        std::vector<std::size_t> there;
        for (const Candidate& candidate : found.beyond) {
            // Two exact points are one only when they are the same point.
            const bool same = candidate.decided && p->decided && candidate.exact && p->exact &&
                              samePoint(*candidate.exact, *p->exact);
            if (candidate.decided ? same : near(candidate)) {
                magnitude = std::max(magnitude, m_rule.curves[candidate.curve].magnitude);
                if (!candidate.decided) {
                    there.push_back(candidate.curve);
                }
            }
        }
        // Without an ellipse or a spline at P the answer is the exact one, and
        // with one the tolerance of applyRule() can only grow.
        if (there.empty() || (p->decided && byRule)) {
            keepRule();
        } else if (within(m_rule.endPoint(end), p->point, m_policy.epsilon(magnitude))) {
            moved = MovedEnd{p->point, p->position, p->exact};
        }
        for (std::size_t i = 0; i < there.size() && moved; ++i) {
            touch(end, there[i]);
        }
    }

    void finish() {
        const auto touches = [&](std::size_t end) {
            const auto first = m_contacts.lower_bound({end, 0});
            return first != m_contacts.end() && first->first == end;
        };
        for (std::size_t k = 0; k < m_rule.curves.size(); ++k) {
            AnyRuleCurve& curve = m_rule.curves[k];
            auto& start = m_rule.moved[2 * k];
            auto& end = m_rule.moved[2 * k + 1];
            for (const std::size_t at : {2 * k, 2 * k + 1}) {
                const auto& moved = m_rule.moved[at];
                if (curve.spline && moved) {
                    m_rule.extensions.push_back(
                        {at, k, curve.input, m_rule.endPoint(at), moved->point});
                }
            }
            if (!curve.plain && !curve.spline && (start || end)) {
                curve.box = carrierBox(std::get<Ellipse>(curve.curve));
            }
            // The two ends may reach one point, in the band: the curve then
            // covers its whole carrier. An end decided exactly says where.
            if (!curve.spline && isCurved(k) && start && end &&
                distance(start->point, end->point) <= band(k, k, end->point)) {
                if (touches(2 * k + 1)) {
                    end = start;
                } else if (touches(2 * k)) {
                    start = end;
                }
            }
        }
        for (const auto& [end, curve] : m_contacts) {
            m_rule.contacts.push_back({end, curve});
        }
    }

    const robust::TolerancePolicy& m_policy;
    AnyBoundaryRule m_rule;
    // applyRule() of the curves of curves.hpp alone, and the index there of
    // each of them (not read for an ellipse or a spline).
    BoundaryRule m_base;
    std::vector<std::size_t> m_piece;
    // The ellipses and the splines, by index in the rule.
    std::vector<std::size_t> m_new;
    // The boxes of traceOf(), by index in the rule.
    std::vector<Trace> m_traces;
    // No window() is larger.
    double m_widest = 0.0;
    // Pairs (end, curve): the curves an end is on, and those that only pass near.
    std::set<std::pair<std::size_t, std::size_t>> m_contacts;
    std::set<std::pair<std::size_t, std::size_t>> m_near;
};

}  // namespace

AnyBoundaryRule applyAnyRule(std::span<const AnyCurve> curves,
                             const robust::TolerancePolicy& policy) {
    return RuleBuilder(curves, policy).take();
}

Ellipse extendedEllipse(const AnyBoundaryRule& rule, std::size_t k) {
    Ellipse ellipse = std::get<Ellipse>(rule.curves[k].curve);
    if (const auto& start = rule.moved[2 * k]) {
        ellipse.startParameter = start->position.parameter;
    }
    if (const auto& end = rule.moved[2 * k + 1]) {
        ellipse.endParameter = end->position.parameter;
    }
    return ellipse;
}

BoundaryRule plainPart(const AnyBoundaryRule& rule) {
    BoundaryRule part;
    for (std::size_t k = 0; k < rule.curves.size(); ++k) {
        if (const auto& plain = rule.curves[k].plain) {
            part.curves.push_back(*plain);
            for (const std::size_t end : {2 * k, 2 * k + 1}) {
                const auto& moved = rule.moved[end];
                part.freeEnd.push_back(rule.freeEnd[end]);
                part.linked.push_back(rule.linked[end]);
                part.moved.push_back(moved ? moved->exact : std::nullopt);
            }
        }
    }
    part.links = rule.links;
    part.largestMagnitude = rule.largestMagnitude;
    return part;
}

std::optional<std::size_t> nearestAnyCurve(const AnyBoundaryRule& rule, Point2 picked,
                                           const robust::TolerancePolicy& policy) {
    // An extension of a spline is a Segment between doubles, as a link is.
    BoundaryRule part = plainPart(rule);
    for (const RuleExtension& ray : rule.extensions) {
        part.links.push_back({ray.end, ray.end, ray.from, ray.to, ray.input, ray.input,
                              rule.curves[ray.curve].magnitude});
    }
    const auto curves = arrangementCurves(part, rule.inputCount);
    auto lowest = nearestCurve(part, curves, arrangementBoxes(part, curves), picked, policy);
    for (std::size_t k = 0; k < rule.curves.size(); ++k) {
        const AnyRuleCurve& curve = rule.curves[k];
        if (lowest && *lowest <= curve.input) {
            break;
        }
        const double epsilon = policy.epsilon(std::max(curve.magnitude, reach(picked)));
        if (!curve.isNew() || !overlaps(grown(curve.box, kWindowFactor * epsilon), boxAt(picked))) {
            continue;
        }
        const double apart = curve.spline
                                 ? nearest(std::get<Spline>(curve.curve), picked).value().distance
                                 : nearest(extendedEllipse(rule, k), picked).value().distance;
        if (apart <= epsilon) {
            lowest = curve.input;
        }
    }
    return lowest;
}

}  // namespace solid_space::geom2d::detail

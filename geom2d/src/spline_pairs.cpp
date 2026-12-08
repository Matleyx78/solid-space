// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The common points of a spline and another curve (stage 0.4, package PS8;
// ADR 0021, Decisione, points 4, 5, 7 and 9; any_curve.hpp, intersect(),
// "Band"). Internal: intersectWithSpline() of any_pairs.hpp.
//
// Notation. delta = kRelativeSplineBand * M, M the largest magnitude of the two
// inputs; the delta of the contract also takes the coordinates of the points,
// which only make it larger, so every argument below that holds with this
// delta holds with the delta of the contract. tau = delta / 4.
//
// A spline and a curve with an implicit equation (a line, a circle, an
// ellipse: every curve of curves.hpp, an ellipse, and a ray of another spline).
// The other curve is f(x, y) = 0, with
// - a line: f = a x + b y + c, the exact linear form of its carrier;
// - a circle with the support (cx, cy, w, R) of curve_meaning.hpp:
//   f = (w x - cx)^2 + (w y - cy)^2 - R;
// - an ellipse with its support (ellipse_meaning.hpp): with q = p - center,
//   alpha = q x minor and beta = major x q, f = alpha^2 + beta^2 - det^2.
// On a stretch of the spline (a knot span, or part of it; or a ray of its
// extension), with the homogeneous Bezier coefficients (X, Y, W) of
// spline_meaning.hpp, F = W^k f(X / W, Y / W) (k = 1 for a line, 2 otherwise)
// is a polynomial in the Bernstein basis, built with the operations of
// bernstein.hpp on the intervals of the coefficients: its family holds the
// exact polynomial. W is positive, so F has the sign of f at every point.
//
// The threshold of the groups. On a stretch, B is the box of its control
// points (which holds the stretch, the weights being positive) grown by tau,
// and g a lower bound of |grad f| on B, from interval arithmetic on B:
// |(a, b)| for a line, 2 w |w q - c| for a circle, 2 sqrt(alpha^2 |minor|^2 +
// beta^2 |major|^2) for an ellipse (grad alpha and grad beta are orthogonal,
// with lengths |minor| and |major|). If |f(q)| < g tau at a point q of the
// stretch, following the gradient from q changes f at a rate of at least g
// while it stays in B, so f vanishes within |f(q)| / g < tau of q: q is closer
// than tau to the carrier. The threshold given to roots() (bernstein.hpp) is
// Wmin^k g tau, slightly reduced (kSafety) for the roundings of g, with Wmin a
// lower bound of W on the stretch: every group of roots() lies within tau of
// the carrier. The radii of the coefficients grow with the magnitudes of the
// stretch, not of the near part: a stretch whose largest radius is not below
// a quarter of the threshold is divided first (its own coefficients are
// computed again by the blossom, so the radii shrink with it), down to
// kMaxDepth halvings; then roots() takes it as it is.
//
// The decisions. The outcomes of roots() on all the stretches, in the order
// of the parameter, are grouped into clusters: outcomes that touch, or whose
// gap has a sign of f that no evaluation decides. Between clusters f has a
// certain sign (roots() guarantees no root outside its outcomes). Every
// cluster lies within tau of the carrier, so within a near part of the
// contract. In each cluster:
// - every certified simple root is a crossing (P' does not vanish, so the
//   spline crosses the carrier transversally);
// - when the signs of f before and after the cluster differ and the number
//   of simple roots is even, one more crossing, found by bisection on the
//   certain signs of f: the number of roots in the cluster is odd;
// - with no simple root and no change of sign, one touching point at a corner
//   of the spline (spline_meaning.hpp, corners()) in the cluster whose exact
//   point lies exactly on the carrier (#343: the branches are then on the same
//   side, since the sign does not change).
// A near part of the contract with exactly one common point, a crossing,
// meets the clusters so: f changes sign once across it, so exactly one of its
// clusters has a change of sign (or a simple root), and none has a corner on
// the carrier; a corner where the curves touch gives no change of sign and is
// on the carrier. So the result is the exact one outside the band, and every
// listed point lies in a cluster, within tau of the carrier: in the band
// otherwise. The point on the other curve, and so whether it takes part (a
// segment, an arc), is its projection on the carrier; within delta / 2 of an
// end of the other curve the point is that end (kSnapFraction).
//
// Shared stretches. A span lies on the carrier exactly when f vanishes at
// k p + 1 distinct parameters of it (F is a polynomial of degree k p): this
// is decided exactly, with exactPointAt() and the exact signs of the carriers,
// on the spans whose coefficients of F all hold zero. A ray lies on a line
// exactly when its start and its velocity do (decided on the exact linear
// form). The stretch is cut where the spline passes an end of the other curve
// (the roots of a linear form, as above), and its parts on the other curve are
// the overlaps; the clusters that touch it belong to its near part and give no
// point. A stretch on a ray ends where its exact points leave the domain
// (any_curve.hpp, AnyOverlap): the first point with a coordinate of magnitude
// robust::kMaxCoordinate. When the spline is extended against a straight
// curve, its rays are decided exactly (below) and are not pieces of the path;
// an end of the other curve that a ray passes on the carrier still cuts the
// stretch, at the exact root of the linear form of the ray.
//
// The rays. With a straight other curve, a ray meets the line in the root of
// a linear function of the parameter, decided exactly from the exact end and
// velocity of the ray (SplineEnd); a point beyond the domain is counted in
// omittedBeyondDomain. With a circle or an ellipse, a ray is one more stretch
// of degree one, up to where it leaves the box of the carrier.
//
// Two splines. The spans of the two splines with the search of
// spline_pairs_near.hpp (PS18, ADR 0024): a quadtree on the pairs of spans
// that compares two nearly parallel pieces with the differences of their
// Bezier coefficients along a fitted change of parameter, so that a shared
// stretch or two splines that run near each other give near zones in a few
// cells, and that passes to the solver of two curves (curve_pair.hpp, through
// solvePaths(), with the threshold delta / 2) only the cells where the pieces
// are transversal or not decided. The solver alone divides a shared stretch,
// or two splines at a distance d, into a number of cells that grows as
// sqrt(N / max(d, delta)): its near test takes the chords of the pieces, with
// one zone only along straight pieces at constant speed. When no pair of
// pieces is aligned (no stretch where the splines run parallel), the search
// is not used and the solver takes the whole splines, as before PS18. A ray
// of either spline with the other spline as a spline with a line (above). The
// certified crossings are crossings. A group of near zones (a near part of the
// solver) whose interior points are all within delta / 8 of the other spline
// is a shared stretch; otherwise the side of the first spline with respect to
// the second at the two ends of the group decides the parity of the crossings
// in it, as the sign of f above; a corner of either spline within
// kTinyFraction * delta of the other is a touching point when the parity is
// even and there is no certified crossing. An end of an open spline whose
// point lies on the other gives a side of zero, so the parity decides nothing
// there (#486): in a group that gave no point, an end of either spline (with
// its parameter in the box of the group) within kTinyFraction * delta of the
// other spline is a common point, as with a segment (the decision of
// 2026-12-08, DECISIONI.md, "Due spline con un estremo in comune"): the pair
// of the two ends when both ends meet, otherwise the end and its nearest point
// on the other, at the first parameter of a closed spline when that point is
// its seam (one passage, #354). Its contact is touching when a one-sided
// tangent line of one spline there (at an end the direction of its ray, so
// also at a stationary end, #336) is one of the other, within the roundings,
// and crossing otherwise. Such a point is dropped when its parameters lie
// within those of a connected shared stretch (below): two splines in a row on
// one line, or a cusp whose rays lie on the same ray, have the stretch and no
// point at its end. The shared stretches of the spans
// and of the rays, each in the direction of the first spline and in its
// order, are merged where one goes on from the other (the start of the second
// within delta of the end of the first, and their parameters meeting within
// the roundings on both splines): with Extension::extended a connected shared
// stretch, on the curves and on the rays, is one AnyOverlap, whose ends on a
// ray are those of the stretch on the ray, at the limit of the domain, with
// the parameter of the end (the nearest double toward the junction whose
// point pointAt() takes, kDomainSteps at most). Two closed splines whose shared
// stretches cover both of them share the whole curve. The order is canonical
// (the data compared bit by bit): the solver runs on the same pair whatever
// the order of the arguments, and the result is swapped afterwards, so
// swapping the inputs gives the same bits (#342).
//
// Determinism: the operations of exact/interval.hpp and exact/dyadic.hpp, the
// four operations, std::sqrt, std::fabs and std::nextafter on doubles, and
// robust::atan2 for the parameter of the point of an ellipse (ADR 0021, point
// 9). The point of an ellipse nearest to a point is found by Newton steps on
// the direction of its unit circle, rotated by the step and normalized with a
// square root: no other trigonometry.

#include "any_pairs.hpp"
#include "bernstein.hpp"
#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "ellipse_meaning.hpp"
#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/any_curve.hpp"
#include "solid_space/robust/point.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"
#include "spline_pairs_near.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Dyadic;
using exact::Interval;
using robust::Sign;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// tau = kNearFraction * delta: the groups of roots() lie within tau of the
// carrier.
constexpr double kNearFraction = 0.25;
// A point within kSnapFraction * delta of an end of the other curve is that
// end.
constexpr double kSnapFraction = 0.5;
// The threshold of the solver of two curves, as a fraction of delta.
constexpr double kSolverFraction = 0.5;
// A group of near zones of two splines is a shared stretch when its interior
// points are within kStretchFraction * delta of the other spline.
constexpr double kStretchFraction = 0.125;
// A corner of a spline within kTinyFraction * delta of another spline lies on
// it, for the touching point of #343 between two splines.
constexpr double kTinyFraction = 0.0625;
// Room for the roundings of the lower bounds of the threshold (each a few
// operations on doubles, each within a relative 2^-53).
constexpr double kSafety = 1.0 - 0x1p-40;
// The halvings of a stretch before roots() takes it as it is.
constexpr int kMaxDepth = 48;
// Newton steps for the nearest point of an ellipse or of a spline.
constexpr int kNewtonSteps = 12;
// Interior samples of a group of near zones.
constexpr int kStretchSamples = 5;
// Samples of a stretch of the other spline when its nearest point is sought.
constexpr int kNearestSamples = 8;
// Bisection steps when a crossing is located within a cluster.
constexpr int kBisectionSteps = 200;
// Steps of one double toward the junction for a parameter at the limit of
// the domain, on a ray.
constexpr int kDomainSteps = 64;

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

// A lower bound of |x| for x in the interval.
double magnitudeBelow(const Interval& value) {
    const double low = lowerOf(value);
    const double high = upperOf(value);
    if (low <= 0.0 && high >= 0.0) {
        return 0.0;
    }
    return std::min(std::fabs(low), std::fabs(high));
}

Interval iv(const Dyadic& value) {
    return exact::intervalOf(value);
}

Interval iv(double value) {
    return exact::intervalOf(value);
}

// The interval [low, high], with outward rounding of its centre and radius.
Interval spanOf(double low, double high) {
    const double centre = (0.5 * low) + (0.5 * high);
    const double radius = above(std::max(high - centre, centre - low));
    return Interval{centre, radius};
}

std::optional<Sign> certain(const Interval& value) {
    return exact::certainSign(value);
}

double norm(double x, double y) {
    return std::sqrt((x * x) + (y * y));
}

// --- Boxes ------------------------------------------------------------------

struct Box {
    double minX = kInfinity;
    double maxX = -kInfinity;
    double minY = kInfinity;
    double maxY = -kInfinity;
};

void include(Box& box, const Interval& x, const Interval& y) {
    box.minX = std::min(box.minX, lowerOf(x));
    box.maxX = std::max(box.maxX, upperOf(x));
    box.minY = std::min(box.minY, lowerOf(y));
    box.maxY = std::max(box.maxY, upperOf(y));
}

Box grown(const Box& box, double by) {
    return Box{below(box.minX - by), above(box.maxX + by), below(box.minY - by),
               above(box.maxY + by)};
}

bool finite(const Box& box) {
    return std::isfinite(box.minX) && std::isfinite(box.maxX) && std::isfinite(box.minY) &&
           std::isfinite(box.maxY);
}

// --- The implicit equation of the other curve -------------------------------

enum class Shape : std::uint8_t {
    line,
    circle,
    ellipse,
};

// a X + b Y + c W, exact.
struct LinearForm {
    Dyadic a;
    Dyadic b;
    Dyadic c;
};

struct Implicit {
    Shape shape = Shape::line;
    LinearForm line;
    CircleSupport circle;
    EllipseSupport ellipse;
};

int degreeFactor(const Implicit& implicit) {
    return implicit.shape == Shape::line ? 1 : 2;
}

// The polynomial of a linear form on homogeneous Bernstein coefficients.
BernsteinPolynomial linearOn(const LinearForm& form, const BernsteinPolynomial& x,
                             const BernsteinPolynomial& y, const BernsteinPolynomial& w) {
    return (iv(form.a) * x) + (iv(form.b) * y) + (iv(form.c) * w);
}

BernsteinPolynomial implicitOn(const Implicit& implicit, const BernsteinPolynomial& x,
                               const BernsteinPolynomial& y, const BernsteinPolynomial& w) {
    switch (implicit.shape) {
        case Shape::line:
            return linearOn(implicit.line, x, y, w);
        case Shape::circle: {
            const auto& circle = implicit.circle;
            const auto weight = iv(circle.weight);
            const auto u = (weight * x) - (iv(circle.centerX) * w);
            const auto v = (weight * y) - (iv(circle.centerY) * w);
            return (u * u) + (v * v) - (iv(circle.radiusSquared) * (w * w));
        }
        case Shape::ellipse: {
            const auto& support = implicit.ellipse;
            const auto qx = x - (iv(support.center.x) * w);
            const auto qy = y - (iv(support.center.y) * w);
            const auto alpha = (iv(support.minor.y) * qx) - (iv(support.minor.x) * qy);
            const auto beta = (iv(support.major.x) * qy) - (iv(support.major.y) * qx);
            const auto det = iv(support.determinant);
            return (alpha * alpha) + (beta * beta) - ((det * det) * (w * w));
        }
    }
    return linearOn(implicit.line, x, y, w);
}

Interval linearAt(const LinearForm& form, const Interval& x, const Interval& y) {
    return (iv(form.a) * x) + (iv(form.b) * y) + iv(form.c);
}

// f at a point known within intervals.
Interval implicitAt(const Implicit& implicit, const Interval& x, const Interval& y) {
    switch (implicit.shape) {
        case Shape::line:
            return linearAt(implicit.line, x, y);
        case Shape::circle: {
            const auto& circle = implicit.circle;
            const auto weight = iv(circle.weight);
            const auto u = (weight * x) - iv(circle.centerX);
            const auto v = (weight * y) - iv(circle.centerY);
            return (u * u) + (v * v) - iv(circle.radiusSquared);
        }
        case Shape::ellipse: {
            const auto& support = implicit.ellipse;
            const auto qx = x - iv(support.center.x);
            const auto qy = y - iv(support.center.y);
            const auto alpha = (iv(support.minor.y) * qx) - (iv(support.minor.x) * qy);
            const auto beta = (iv(support.major.x) * qy) - (iv(support.major.y) * qx);
            const auto det = iv(support.determinant);
            return (alpha * alpha) + (beta * beta) - (det * det);
        }
    }
    return linearAt(implicit.line, x, y);
}

// A lower bound of |grad f| on the box (see the top of this file); zero when
// nothing better is known.
double gradientBelow(const Implicit& implicit, const Box& box) {
    if (!finite(box)) {
        return 0.0;
    }
    const auto x = spanOf(box.minX, box.maxX);
    const auto y = spanOf(box.minY, box.maxY);
    switch (implicit.shape) {
        case Shape::line: {
            const auto a = iv(implicit.line.a);
            const auto b = iv(implicit.line.b);
            return std::max(0.0, lowerOf(exact::squareRoot((a * a) + (b * b))));
        }
        case Shape::circle: {
            const auto& circle = implicit.circle;
            const auto weight = iv(circle.weight);
            const double u = magnitudeBelow((weight * x) - iv(circle.centerX));
            const double v = magnitudeBelow((weight * y) - iv(circle.centerY));
            return 2.0 * lowerOf(weight) * norm(u, v) * kSafety;
        }
        case Shape::ellipse: {
            const auto& support = implicit.ellipse;
            const auto qx = x - iv(support.center.x);
            const auto qy = y - iv(support.center.y);
            const double alpha =
                magnitudeBelow((iv(support.minor.y) * qx) - (iv(support.minor.x) * qy));
            const double beta =
                magnitudeBelow((iv(support.major.x) * qy) - (iv(support.major.y) * qx));
            const auto minorX = iv(support.minor.x);
            const auto minorY = iv(support.minor.y);
            const auto majorX = iv(support.major.x);
            const auto majorY = iv(support.major.y);
            const double minor2 = lowerOf((minorX * minorX) + (minorY * minorY));
            const double major2 = lowerOf((majorX * majorX) + (majorY * majorY));
            const double sum =
                (alpha * alpha * std::max(0.0, minor2)) + (beta * beta * std::max(0.0, major2));
            return 2.0 * std::sqrt(sum) * kSafety;
        }
    }
    return 0.0;
}

Sign linearSign(const LinearForm& form, const ExactPoint& point) {
    // Points without radical only (the points of a spline and of its rays).
    const auto value =
        (form.a * point.rational.x) + (form.b * point.rational.y) + (form.c * point.weight);
    return value.sign();
}

// The exact sign of f at a point without radical.
Sign implicitSign(const Implicit& implicit, const ExactPoint& point) {
    switch (implicit.shape) {
        case Shape::line:
            return linearSign(implicit.line, point);
        case Shape::circle:
            return circleSign(implicit.circle, point);
        case Shape::ellipse:
            return ellipseSign(implicit.ellipse, point);
    }
    return Sign::zero;
}

LinearForm lineThrough(Point2 start, Point2 end) {
    // (end - start) x (p - start) = dx (y - sy) - dy (x - sx).
    const Dyadic sx(start.x);
    const Dyadic sy(start.y);
    const auto dx = Dyadic(end.x) - sx;
    const auto dy = Dyadic(end.y) - sy;
    return LinearForm{-dy, dx, (dy * sx) - (dx * sy)};
}

// The line through an exact point without radical, along an exact vector
// without radical (read as point / weight).
LinearForm lineAlong(const ExactPoint& point, const ExactPoint& vector) {
    // With p = P / pw and v = V / vw, v x (x - p) times pw * vw > 0:
    // V.x (y pw - P.y) - V.y (x pw - P.x).
    const auto& p = point.rational;
    const auto& v = vector.rational;
    return LinearForm{-(v.y * point.weight), v.x * point.weight, (v.y * p.x) - (v.x * p.y)};
}

// --- The other curve ----------------------------------------------------------

enum class OtherKind : std::uint8_t {
    curve,
    ellipse,
    ray,
};

// The end of the extent of the other curve, as a linear form that vanishes on
// the line through it across the carrier, and one that is positive on the
// side of the end (a line through the centre, for a circle or an ellipse).
struct ExtentEnd {
    LinearForm cut;
    std::optional<LinearForm> side;
};

// A ray of a spline taken as the other curve.
struct OtherRay {
    ExactPoint start;
    ExactPoint velocity;
    Point2 startApprox;
    Point2 velocityApprox;
    double parameter = 0.0;
    bool atEnd = true;
};

struct OtherCurve {
    OtherKind kind = OtherKind::curve;
    Implicit implicit;
    const CurveMeaning* curve = nullptr;
    const EllipseMeaning* ellipse = nullptr;
    const Ellipse* ellipseData = nullptr;
    OtherRay ray;
    Extension extension = Extension::none;
    // True when the other curve, as taken, is its whole carrier, a closed
    // curve without ends (a Circle, an extended arc, a whole or extended
    // ellipse).
    bool wholeCarrier = false;
    // True for an infinite straight carrier (an extended straight curve, a ray).
    bool straight = false;
    bool infinite = false;
    std::vector<ExtentEnd> ends;
    // The box of the carrier (a circle or an ellipse).
    Box box;
    // The station of the end of a curve of curves.hpp.
    double endStation = 0.0;
};

// A spot of the other curve: whether a point near its carrier takes part, its
// position, and an exact key for the order along it.
struct OtherSpot {
    bool takesPart = false;
    AnyPosition position;
    // The projection on the carrier of a curve of curves.hpp.
    std::optional<ExactPoint> onCurve;
    // The direction on the unit circle of an ellipse.
    std::optional<ExactVector> onEllipse;
    // The distance along a ray.
    double alongRay = 0.0;
};

// --- Ellipses in doubles -------------------------------------------------------

// The minor axis of an ellipse, in doubles: the major axis turned
// counterclockwise and scaled by the ratio.
Point2 minorOf(const Ellipse& ellipse) {
    const auto& a = ellipse.majorAxis;
    return {-ellipse.ratio * a.y, ellipse.ratio * a.x};
}

// --- Positions on the other curve ---------------------------------------------

double distance(Point2 a, Point2 b) {
    return norm(a.x - b.x, a.y - b.y);
}

OtherSpot snapToEnd(const OtherCurve& other, bool atStart) {
    OtherSpot spot;
    spot.takesPart = true;
    if (other.kind == OtherKind::curve) {
        spot.position = atStart ? AnyPosition{Location::atStart, 0.0}
                                : AnyPosition{Location::atEnd, other.endStation};
        spot.onCurve = atStart ? startPoint(*other.curve) : endPoint(*other.curve);
    } else {
        const auto& arc = other.ellipse->unitArc;
        const auto& data = *other.ellipseData;
        spot.position =
            AnyPosition{atStart ? Location::atStart : Location::atEnd,
                        reducedParameter(atStart ? data.startParameter : data.endParameter)};
        spot.onEllipse = atStart ? arc.startDirection : arc.endDirection;
    }
    return spot;
}

Point2 roundedEnd(const OtherCurve& other, bool atStart) {
    if (other.kind == OtherKind::curve) {
        return nearestPoint(atStart ? startPoint(*other.curve) : endPoint(*other.curve));
    }
    const auto& arc = other.ellipse->unitArc;
    return nearestPoint(
        ellipsePoint(other.ellipse->support, atStart ? arc.startDirection : arc.endDirection));
}

// A point that does not take part, but lies within the snap of an end, is that
// end.
OtherSpot snapped(const OtherCurve& other, OtherSpot spot, Point2 p, double snap) {
    if (spot.takesPart) {
        return spot;
    }
    const auto start = roundedEnd(other, true);
    const auto end = roundedEnd(other, false);
    const double toStart = distance(p, start);
    const double toEnd = distance(p, end);
    if (toStart <= toEnd && toStart <= snap) {
        return snapToEnd(other, true);
    }
    if (toEnd <= snap) {
        return snapToEnd(other, false);
    }
    return spot;
}

OtherSpot spotOnCurve(const OtherCurve& other, Point2 p, double snap) {
    const auto& meaning = *other.curve;
    OtherSpot spot;
    ExactPoint projection;
    if (const auto* line = std::get_if<LineMeaning>(&meaning.support)) {
        // The foot of the perpendicular: start + ((p - start) . d) / |d|^2 d.
        const auto start = exactVector(line->start);
        const ExactVector d{Dyadic(line->end.x) - start.x, Dyadic(line->end.y) - start.y};
        const ExactVector q{Dyadic(p.x) - start.x, Dyadic(p.y) - start.y};
        const auto along = (q.x * d.x) + (q.y * d.y);
        const auto weight = (d.x * d.x) + (d.y * d.y);
        projection.rational =
            ExactVector{(start.x * weight) + (along * d.x), (start.y * weight) + (along * d.y)};
        projection.weight = weight;
    } else {
        const auto& circle = std::get<ArcMeaning>(meaning.support).circle;
        const ExactVector direction{(Dyadic(p.x) * circle.weight) - circle.centerX,
                                    (Dyadic(p.y) * circle.weight) - circle.centerY};
        if (direction.x.isZero() && direction.y.isZero()) {
            return spot;
        }
        projection = pointInDirection(circle, direction);
    }
    const auto position = positionOn(meaning, projection);
    spot.takesPart = takesPart(position.location, other.extension);
    spot.position = AnyPosition{position.location, position.station};
    spot.onCurve = std::move(projection);
    return snapped(other, std::move(spot), p, snap);
}

OtherSpot spotOnEllipse(const OtherCurve& other, Point2 p, double snap) {
    const auto foot = ellipseFootDirection(*other.ellipseData, p);
    const ExactVector direction{Dyadic(foot.x), Dyadic(foot.y)};
    OtherSpot spot;
    const auto location = locateDirection(other.ellipse->unitArc, direction);
    spot.takesPart = takesPart(location, other.extension);
    const auto& data = *other.ellipseData;
    double parameter = turnParameter(foot);
    if (location == Location::atStart) {
        parameter = reducedParameter(data.startParameter);
    } else if (location == Location::atEnd) {
        parameter = reducedParameter(data.endParameter);
    }
    spot.position = AnyPosition{location, parameter};
    spot.onEllipse = direction;
    return snapped(other, std::move(spot), p, snap);
}

OtherSpot spotOnRay(const OtherCurve& other, Point2 p) {
    const auto& ray = other.ray;
    const auto& v = ray.velocityApprox;
    const double t = (((p.x - ray.startApprox.x) * v.x) + ((p.y - ray.startApprox.y) * v.y)) /
                     ((v.x * v.x) + (v.y * v.y));
    OtherSpot spot;
    spot.takesPart = ray.atEnd ? t > 0.0 : t < 0.0;
    spot.position =
        AnyPosition{ray.atEnd ? Location::afterEnd : Location::beforeStart, ray.parameter + t};
    spot.alongRay = t;
    return spot;
}

OtherSpot spotOn(const OtherCurve& other, Point2 p, double snap) {
    switch (other.kind) {
        case OtherKind::curve:
            return spotOnCurve(other, p, snap);
        case OtherKind::ellipse:
            return spotOnEllipse(other, p, snap);
        case OtherKind::ray:
            return spotOnRay(other, p);
    }
    return {};
}

// The order of two spots along the other curve (its exact keys).
Sign compareSpots(const OtherCurve& other, const OtherSpot& a, const OtherSpot& b) {
    switch (other.kind) {
        case OtherKind::curve:
            if (!a.onCurve || !b.onCurve) {
                return Sign::zero;
            }
            return compareAlong(*other.curve, *a.onCurve, *b.onCurve);
        case OtherKind::ellipse:
            if (!a.onEllipse || !b.onEllipse) {
                return Sign::zero;
            }
            return compareAlongArc(other.ellipse->unitArc, *a.onEllipse, *b.onEllipse);
        case OtherKind::ray:
            // Along the parameter of the ray (u = parameter + t).
            if (a.alongRay < b.alongRay) {
                return Sign::negative;
            }
            return a.alongRay > b.alongRay ? Sign::positive : Sign::zero;
    }
    return Sign::zero;
}

// The direction of the other curve at a point near it, in doubles.
Point2 otherTangent(const OtherCurve& other, Point2 p) {
    switch (other.kind) {
        case OtherKind::curve: {
            const auto& meaning = *other.curve;
            if (const auto* line = std::get_if<LineMeaning>(&meaning.support)) {
                return {line->end.x - line->start.x, line->end.y - line->start.y};
            }
            const auto& arc = std::get<ArcMeaning>(meaning.support);
            const double w = arc.circle.weight.toDouble();
            const double rx = p.x - (arc.circle.centerX.toDouble() / w);
            const double ry = p.y - (arc.circle.centerY.toDouble() / w);
            return arc.turn == Turn::counterclockwise ? Point2{-ry, rx} : Point2{ry, -rx};
        }
        case OtherKind::ellipse: {
            const auto& major = other.ellipseData->majorAxis;
            const auto minor = minorOf(*other.ellipseData);
            const auto foot = ellipseFootDirection(*other.ellipseData, p);
            return {(-major.x * foot.y) + (minor.x * foot.x),
                    (-major.y * foot.y) + (minor.y * foot.x)};
        }
        case OtherKind::ray:
            return other.ray.velocityApprox;
    }
    return {};
}

// --- Building the other curve -------------------------------------------------

Box circleBox(const CircleSupport& circle) {
    const auto weight = iv(circle.weight);
    const auto radius = quotient(exact::squareRoot(iv(circle.radiusSquared)), weight);
    const auto x = quotient(iv(circle.centerX), weight);
    const auto y = quotient(iv(circle.centerY), weight);
    Box box;
    include(box, x, y);
    return grown(box, upperOf(radius));
}

Box ellipseBox(const Ellipse& ellipse) {
    const double reach = above(std::fabs(ellipse.majorAxis.x) + std::fabs(ellipse.majorAxis.y));
    const Box box{ellipse.center.x, ellipse.center.x, ellipse.center.y, ellipse.center.y};
    return grown(box, reach);
}

OtherCurve otherOfCurve(const CurveMeaning& meaning, Extension extension) {
    OtherCurve other;
    other.kind = OtherKind::curve;
    other.curve = &meaning;
    other.extension = extension;
    other.endStation = station(meaning, endPoint(meaning));
    if (const auto* line = std::get_if<LineMeaning>(&meaning.support)) {
        other.implicit.shape = Shape::line;
        other.implicit.line = lineThrough(line->start, line->end);
        other.straight = true;
        other.infinite = extension == Extension::extended;
        if (!other.infinite) {
            // d . (P - Q) for the two ends Q.
            const auto dx = Dyadic(line->end.x) - Dyadic(line->start.x);
            const auto dy = Dyadic(line->end.y) - Dyadic(line->start.y);
            for (const auto end : {line->start, line->end}) {
                other.ends.push_back(
                    ExtentEnd{LinearForm{dx, dy, -((dx * Dyadic(end.x)) + (dy * Dyadic(end.y)))},
                              std::nullopt});
            }
        }
        return other;
    }
    const auto& arc = std::get<ArcMeaning>(meaning.support);
    other.implicit.shape = Shape::circle;
    other.implicit.circle = arc.circle;
    other.box = circleBox(arc.circle);
    other.wholeCarrier = extension == Extension::extended || arc.span == ArcSpan::whole ||
                         arc.span == ArcSpan::circle;
    if (arc.span == ArcSpan::whole && extension == Extension::none) {
        // A whole-circle arc has one end, its start: a stretch through it is
        // cut there, so that its ends are atStart.
        other.wholeCarrier = false;
    }
    if (!other.wholeCarrier || arc.span == ArcSpan::whole) {
        const auto& circle = arc.circle;
        const auto add = [&other, &circle](const ExactVector& d) {
            // D x (w p - c) and D . (w p - c).
            other.ends.push_back(
                ExtentEnd{LinearForm{-d.y * circle.weight, d.x * circle.weight,
                                     (d.y * circle.centerX) - (d.x * circle.centerY)},
                          LinearForm{d.x * circle.weight, d.y * circle.weight,
                                     -((d.x * circle.centerX) + (d.y * circle.centerY))}});
        };
        add(arc.startDirection);
        if (arc.span == ArcSpan::partial) {
            add(arc.endDirection);
        }
    }
    return other;
}

OtherCurve otherOfEllipse(const EllipseMeaning& meaning, const Ellipse& data, Extension extension) {
    OtherCurve other;
    other.kind = OtherKind::ellipse;
    other.ellipse = &meaning;
    other.ellipseData = &data;
    other.extension = extension;
    other.implicit.shape = Shape::ellipse;
    other.implicit.ellipse = meaning.support;
    other.box = ellipseBox(data);
    const auto& arc = meaning.unitArc;
    other.wholeCarrier = extension == Extension::extended || arc.span != ArcSpan::partial;
    if (arc.span != ArcSpan::partial && extension == Extension::none) {
        other.wholeCarrier = false;
    }
    if (!other.wholeCarrier || arc.span != ArcSpan::partial) {
        const auto& s = meaning.support;
        // On the unit circle v ~ (alpha, beta): D x v = D.x beta - D.y alpha
        // and D . v = D.x alpha + D.y beta, with alpha = q x minor and
        // beta = major x q, q = p - center, linear in p.
        const auto add = [&other, &s](const ExactVector& d) {
            // alpha = minor.y x - minor.x y - (minor.y cx - minor.x cy)
            // beta = major.x y - major.y x - (major.x cy - major.y cx)
            const LinearForm alpha{s.minor.y, -s.minor.x,
                                   -((s.minor.y * s.center.x) - (s.minor.x * s.center.y))};
            const LinearForm beta{-s.major.y, s.major.x,
                                  -((s.major.x * s.center.y) - (s.major.y * s.center.x))};
            const auto combine = [&alpha, &beta](const Dyadic& p, const Dyadic& q) {
                return LinearForm{(p * alpha.a) + (q * beta.a), (p * alpha.b) + (q * beta.b),
                                  (p * alpha.c) + (q * beta.c)};
            };
            other.ends.push_back(ExtentEnd{combine(-d.y, d.x), combine(d.x, d.y)});
        };
        add(arc.startDirection);
        if (arc.span == ArcSpan::partial) {
            add(arc.endDirection);
        }
    }
    return other;
}

Point2 approxOf(const ExactPoint& point) {
    return {quotientToDouble(point.rational.x, point.weight),
            quotientToDouble(point.rational.y, point.weight)};
}

OtherCurve otherOfRay(const SplineEnd& end, bool atEnd) {
    OtherCurve other;
    other.kind = OtherKind::ray;
    other.ray = OtherRay{end.point,     end.velocity, approxOf(end.point), approxOf(end.velocity),
                         end.parameter, atEnd};
    other.implicit.shape = Shape::line;
    other.implicit.line = lineAlong(end.point, end.velocity);
    other.straight = true;
    other.infinite = true;
    // V . (P - E): zero at the start of the ray.
    const auto& v = end.velocity.rational;
    const auto& e = end.point;
    other.ends.push_back(ExtentEnd{
        LinearForm{v.x * e.weight, v.y * e.weight, -((v.x * e.rational.x) + (v.y * e.rational.y))},
        std::nullopt});
    return other;
}

// --- The spline as a path -----------------------------------------------------

enum class PieceKind : std::uint8_t {
    startRay,
    span,
    endRay,
};

struct Piece {
    PieceKind kind = PieceKind::span;
    std::size_t span = 0;
    double from = 0.0;
    double to = 0.0;
};

struct Path {
    const SplineMeaning* spline = nullptr;
    // Rays taken (an open spline, extended).
    bool extended = false;
    std::vector<Piece> pieces;
};

const SplineEnd& rayEnd(const SplineMeaning& spline, PieceKind kind) {
    return kind == PieceKind::startRay ? spline.start : spline.end;
}

// The exact point at u, on the curve or on a ray.
ExactPoint exactAt(const SplineMeaning& spline, double u) {
    return extendedPoint(spline, u);
}

// Intervals around the point at u, on the curve or on a ray.
std::pair<Interval, Interval> pointIntervals(const SplineMeaning& spline, double u) {
    if (u >= spline.first && u <= spline.last) {
        const auto values = derivativesAt(spline, u, 0, SpanSide::after);
        return {values.front().x, values.front().y};
    }
    const auto point = exactAt(spline, u);
    const auto weight = iv(point.weight);
    return {quotient(iv(point.rational.x), weight), quotient(iv(point.rational.y), weight)};
}

// The homogeneous Bezier coefficients of [lo, hi] within a piece.
std::vector<HomogeneousInterval> coefficientsOf(const SplineMeaning& spline, const Piece& piece,
                                                double lo, double hi) {
    if (piece.kind == PieceKind::span) {
        return stretchCoefficients(spline, piece.span, lo, hi);
    }
    std::vector<HomogeneousInterval> result;
    for (const double u : {lo, hi}) {
        const auto [x, y] = pointIntervals(spline, u);
        result.push_back(HomogeneousInterval{x, y, iv(1.0)});
    }
    return result;
}

// The ray of a piece, from the junction up to where it leaves the box
// (nothing when it never enters it).
std::optional<Piece> rayPiece(const SplineMeaning& spline, PieceKind kind, const Box& box) {
    const auto& end = rayEnd(spline, kind);
    const auto e = approxOf(end.point);
    const auto v = approxOf(end.velocity);
    // The ray at t >= 0 is e + t s v, with s = 1 at the end and -1 at the start
    // (the start ray runs backwards in the parameter, along -V).
    const double sense = kind == PieceKind::endRay ? 1.0 : -1.0;
    double reach = kInfinity;
    const std::array<std::array<double, 3>, 2> coordinates{
        {{e.x, sense * v.x, 0.0}, {e.y, sense * v.y, 1.0}}};
    for (const auto& [position, speed, axis] : coordinates) {
        const double low = axis == 0.0 ? box.minX : box.minY;
        const double high = axis == 0.0 ? box.maxX : box.maxY;
        if (speed == 0.0) {
            if (position < low || position > high) {
                return std::nullopt;
            }
            continue;
        }
        const double exit = ((speed > 0.0 ? high : low) - position) / speed;
        reach = std::min(reach, exit);
    }
    if (!(reach > 0.0) || !std::isfinite(reach)) {
        return std::nullopt;
    }
    // Some room for the roundings of the exit.
    reach = above(reach * (1.0 + 0x1p-20)) + 0x1p-1000;
    if (kind == PieceKind::endRay) {
        const double to = above(end.parameter + reach);
        if (!(to > end.parameter) || !std::isfinite(to)) {
            return std::nullopt;
        }
        return Piece{kind, 0, end.parameter, to};
    }
    const double from = below(end.parameter - reach);
    if (!(from < end.parameter) || !std::isfinite(from)) {
        return std::nullopt;
    }
    return Piece{kind, 0, from, end.parameter};
}

Path pathOf(const SplineMeaning& spline, Extension extension, const std::optional<Box>& rayBox) {
    Path path;
    path.spline = &spline;
    path.extended = extension == Extension::extended && !spline.closed;
    if (path.extended && rayBox) {
        if (auto piece = rayPiece(spline, PieceKind::startRay, *rayBox)) {
            path.pieces.push_back(*piece);
        }
    }
    for (std::size_t i = 0; i < spline.spans.size(); ++i) {
        path.pieces.push_back(
            Piece{PieceKind::span, i, spline.spans[i].start, spline.spans[i].end});
    }
    if (path.extended && rayBox) {
        if (auto piece = rayPiece(spline, PieceKind::endRay, *rayBox)) {
            path.pieces.push_back(*piece);
        }
    }
    return path;
}

AnyPosition splinePosition(const SplineMeaning& spline, double u) {
    if (u < spline.first) {
        return {Location::beforeStart, u};
    }
    if (u > spline.last) {
        return {Location::afterEnd, u};
    }
    if (u == spline.first) {
        return {Location::atStart, u};
    }
    if (u == spline.last) {
        return spline.closed ? AnyPosition{Location::atStart, spline.first}
                             : AnyPosition{Location::atEnd, u};
    }
    return {Location::inside, u};
}

// The rounded point at u, or nothing beyond the domain.
std::optional<Point2> pointOf(const SplineMeaning& spline, double u) {
    if (u >= spline.first && u <= spline.last) {
        return roundedPointAt(spline, u);
    }
    const auto point = exactAt(spline, u);
    if (beyondDomain(point)) {
        return std::nullopt;
    }
    return roundedPointAt(spline, u);
}

// --- Roots of f along the path -------------------------------------------------

enum class EventKind : std::uint8_t {
    simple,
    group,
    unresolved,
};

struct Event {
    EventKind kind = EventKind::group;
    double lower = 0.0;
    double upper = 0.0;
    std::optional<BernsteinPolynomial> polynomial;
    BernsteinRoot root;
};

struct Stretch {
    std::vector<HomogeneousInterval> coefficients;
    BernsteinPolynomial x;
    BernsteinPolynomial y;
    BernsteinPolynomial w;
};

Stretch stretchOf(const SplineMeaning& spline, const Piece& piece, double lo, double hi) {
    auto coefficients = coefficientsOf(spline, piece, lo, hi);
    std::vector<Interval> xs;
    std::vector<Interval> ys;
    std::vector<Interval> ws;
    for (const auto& c : coefficients) {
        xs.push_back(c.x);
        ys.push_back(c.y);
        ws.push_back(c.w);
    }
    return Stretch{std::move(coefficients), BernsteinPolynomial(lo, hi, std::move(xs)),
                   BernsteinPolynomial(lo, hi, std::move(ys)),
                   BernsteinPolynomial(lo, hi, std::move(ws))};
}

// The threshold of the groups of F on a stretch (see the top of this file).
double thresholdOf(const Implicit& implicit, const Stretch& stretch, double tau) {
    Box box;
    double weightBelow = kInfinity;
    for (const auto& c : stretch.coefficients) {
        weightBelow = std::min(weightBelow, lowerOf(c.w));
        include(box, quotient(c.x, c.w), quotient(c.y, c.w));
    }
    if (!(weightBelow > 0.0) || !finite(box)) {
        return 0.0;
    }
    const double gradient = gradientBelow(implicit, grown(box, tau));
    double scale = weightBelow;
    if (degreeFactor(implicit) == 2) {
        scale *= weightBelow;
    }
    const double threshold = scale * gradient * tau * kSafety;
    return std::isfinite(threshold) && threshold > 0.0 ? threshold : 0.0;
}

double largestRadius(const BernsteinPolynomial& p) {
    double largest = 0.0;
    for (const auto& c : p.coefficients()) {
        largest = std::max(largest, exact::isKnown(c) ? c.radius : kInfinity);
    }
    return largest;
}

bool splittable(double lo, double hi) {
    const double middle = lo + ((hi - lo) * 0.5);
    return middle > lo && middle < hi;
}

void appendOutcomes(const BernsteinPolynomial& f, double threshold, std::vector<Event>& events) {
    for (const auto& root : roots(f, threshold)) {
        Event event;
        event.lower = root.lower;
        event.upper = root.upper;
        event.root = root;
        switch (root.kind) {
            case BernsteinRootKind::simple:
                event.kind = EventKind::simple;
                event.polynomial = f;
                break;
            case BernsteinRootKind::group:
                event.kind = EventKind::group;
                break;
            case BernsteinRootKind::unresolved:
                event.kind = EventKind::unresolved;
                break;
        }
        events.push_back(std::move(event));
    }
}

// The roots of f along a piece, by stretches (see the top of this file).
void rootsOnPiece(const SplineMeaning& spline, const Implicit& implicit, const Piece& piece,
                  double tau, std::vector<Event>& events) {
    struct Task {
        double lo;
        double hi;
        int depth;
    };

    std::vector<Task> tasks{{piece.from, piece.to, 0}};
    while (!tasks.empty()) {
        const auto task = tasks.back();
        tasks.pop_back();
        const auto stretch = stretchOf(spline, piece, task.lo, task.hi);
        const auto f = implicitOn(implicit, stretch.x, stretch.y, stretch.w);
        const auto values = range(f);
        if (values.lower > 0.0 || values.upper < 0.0) {
            continue;
        }
        const double threshold = thresholdOf(implicit, stretch, tau);
        const bool deep = task.depth >= kMaxDepth || !splittable(task.lo, task.hi);
        if (!deep && (!f.isKnown() || !(4.0 * largestRadius(f) < threshold))) {
            const double middle = task.lo + ((task.hi - task.lo) * 0.5);
            tasks.push_back({middle, task.hi, task.depth + 1});
            tasks.push_back({task.lo, middle, task.depth + 1});
            continue;
        }
        appendOutcomes(f, threshold, events);
    }
}

// True when the span lies exactly on the carrier (see the top of this file).
bool spanOnCarrier(const SplineMeaning& spline, const Implicit& implicit, std::size_t span) {
    const auto& s = spline.spans[span];
    const Piece piece{PieceKind::span, span, s.start, s.end};
    const auto stretch = stretchOf(spline, piece, s.start, s.end);
    const auto f = implicitOn(implicit, stretch.x, stretch.y, stretch.w);
    for (const auto& c : f.coefficients()) {
        if (certain(c)) {
            return false;
        }
    }
    const auto count = static_cast<int>(f.degree()) + 1;
    double previous = -kInfinity;
    for (int i = 0; i < count; ++i) {
        double u = s.start + ((s.end - s.start) * (static_cast<double>(i) / (count - 1)));
        if (i == count - 1) {
            u = s.end;
        }
        if (!(u > previous)) {
            return false;
        }
        previous = u;
        if (implicitSign(implicit, exactPointAt(spline, u)) != Sign::zero) {
            return false;
        }
    }
    return true;
}

// --- A ray and a straight other curve, exactly --------------------------------

// The ray at t (t >= 0 at the end, t <= 0 at the start: u = parameter + t) is
// E + t V, with E = e / ew and V = v / vw. With the form a x + b y + c, its
// value times ew vw > 0 is K0 + t K1.
struct RayLine {
    Dyadic k0;
    Dyadic k1;
};

RayLine rayLine(const SplineEnd& end, const LinearForm& form) {
    const auto& e = end.point;
    const auto& v = end.velocity;
    const auto k0 =
        v.weight * ((form.a * e.rational.x) + (form.b * e.rational.y) + (form.c * e.weight));
    const auto k1 = e.weight * ((form.a * v.rational.x) + (form.b * v.rational.y));
    return RayLine{k0, k1};
}

// The sign of f on the ray just beyond the junction.
std::optional<Sign> signBeyond(const RayLine& line, bool atEnd) {
    if (!line.k0.isZero()) {
        return line.k0.sign();
    }
    if (line.k1.isZero()) {
        return std::nullopt;
    }
    const auto sign = line.k1.sign();
    if (atEnd) {
        return sign;
    }
    return sign == Sign::positive ? Sign::negative : Sign::positive;
}

// The exact point E + t V for t = num / den (den != 0), as an ExactPoint.
ExactPoint rayPointAt(const SplineEnd& end, const Dyadic& num, const Dyadic& den) {
    // (e / ew) + (num / den) (v / vw) = (e vw den + num v ew) / (ew vw den).
    const auto& e = end.point;
    const auto& v = end.velocity;
    auto weight = e.weight * v.weight * den;
    ExactVector rational{(e.rational.x * v.weight * den) + (num * v.rational.x * e.weight),
                         (e.rational.y * v.weight * den) + (num * v.rational.y * e.weight)};
    if (weight.sign() == Sign::negative) {
        weight = -weight;
        rational.x = -rational.x;
        rational.y = -rational.y;
    }
    ExactPoint point;
    point.rational = std::move(rational);
    point.weight = std::move(weight);
    return point;
}

// The parameter of the ray where its exact points first reach a coordinate of
// magnitude robust::kMaxCoordinate, and that point.
std::pair<double, ExactPoint> domainEndOfRay(const SplineEnd& end, bool atEnd) {
    const auto& e = end.point;
    const auto& v = end.velocity;
    const Dyadic limit(robust::kMaxCoordinate);
    // t = (s K ew - ex) vw / (vx ew) for the coordinate x, s the sign that the
    // ray moves to; the smallest |t| over the two coordinates.
    std::optional<std::pair<Dyadic, Dyadic>> best;
    const std::array<std::pair<const Dyadic*, const Dyadic*>, 2> coordinates{
        {{&e.rational.x, &v.rational.x}, {&e.rational.y, &v.rational.y}}};
    for (const auto& [position, speed] : coordinates) {
        if (speed->isZero()) {
            continue;
        }
        auto moving = speed->sign();
        if (!atEnd) {
            moving = moving == Sign::positive ? Sign::negative : Sign::positive;
        }
        const auto target = moving == Sign::positive ? limit : -limit;
        auto num = ((target * e.weight) - *position) * v.weight;
        auto den = *speed * e.weight;
        if (den.sign() == Sign::negative) {
            num = -num;
            den = -den;
        }
        if (!best || compare(num.abs() * best->second, best->first.abs() * den) == Sign::negative) {
            best = std::make_pair(std::move(num), std::move(den));
        }
    }
    if (!best) {
        // A ray has a nonzero velocity: not reached.
        return {end.parameter, end.point};
    }
    const auto& [num, den] = *best;
    const double t = quotientToDouble(num, den);
    return {end.parameter + t, rayPointAt(end, num, den)};
}

// --- Results in the order of the spline ------------------------------------------

struct FoundPoint {
    double u = 0.0;
    Point2 point;
    Contact contact = Contact::crossing;
    AnyPosition onSpline;
    OtherSpot onOther;
};

struct FoundEnd {
    double u = 0.0;
    Point2 point;
    AnyPosition onSpline;
    OtherSpot onOther;
};

struct FoundStretch {
    bool whole = false;
    FoundEnd from;
    FoundEnd to;
};

struct Found {
    std::vector<FoundPoint> points;
    std::vector<FoundStretch> stretches;
    std::size_t omitted = 0;
};

struct Context {
    const Path& path;
    const OtherCurve& other;
    double delta = 0.0;
    double tau = 0.0;
    double snap = 0.0;
};

void addPoint(const Context& ctx, double u, Contact contact, Found& found) {
    const auto& spline = *ctx.path.spline;
    const auto point = pointOf(spline, u);
    if (!point) {
        ++found.omitted;
        return;
    }
    auto spot = spotOn(ctx.other, *point, ctx.snap);
    if (!spot.takesPart) {
        return;
    }
    found.points.push_back(
        FoundPoint{u, *point, contact, splinePosition(spline, u), std::move(spot)});
}

FoundEnd endAt(const Context& ctx, double u, std::optional<Point2> exactPoint = std::nullopt) {
    const auto& spline = *ctx.path.spline;
    const auto point = exactPoint ? *exactPoint : roundedPointAt(spline, u);
    auto spot = spotOn(ctx.other, point, ctx.snap);
    if (!spot.takesPart && ctx.other.kind != OtherKind::ray) {
        // The end of a stretch on the carrier, cut where the spline passes an
        // end of the other curve, is that end within the roundings.
        const double toStart = distance(point, roundedEnd(ctx.other, true));
        const double toEnd = distance(point, roundedEnd(ctx.other, false));
        spot = snapToEnd(ctx.other, toStart <= toEnd);
    }
    spot.takesPart = true;
    return FoundEnd{u, point, splinePosition(spline, u), std::move(spot)};
}

// The sign of f at u, when the intervals decide it.
std::optional<Sign> signAtParameter(const Context& ctx, double u) {
    const auto [x, y] = pointIntervals(*ctx.path.spline, u);
    return certain(implicitAt(ctx.other.implicit, x, y));
}

// The sign of f in the open gap (a, b), which holds no root.
std::optional<Sign> signInGap(const Context& ctx, double a, double b) {
    constexpr int kLevels = 4;
    for (int level = 1; level <= kLevels; ++level) {
        const int parts = 1 << level;
        for (int i = 1; i < parts; i += 2) {
            const double u = a + ((b - a) * (static_cast<double>(i) / parts));
            if (u <= a || u >= b) {
                continue;
            }
            if (auto sign = signAtParameter(ctx, u)) {
                return sign;
            }
        }
    }
    return std::nullopt;
}

struct Cluster {
    std::vector<const Event*> events;
    double lower = 0.0;
    double upper = 0.0;
    std::optional<Sign> before;
    std::optional<Sign> after;
};

// A crossing within [lower, upper], between the signs before and after: the
// bisection on the certain signs of f.
double bisect(const Context& ctx, double lower, double upper, Sign before) {
    double lo = lower;
    double hi = upper;
    for (int step = 0; step < kBisectionSteps; ++step) {
        const double middle = lo + ((hi - lo) * 0.5);
        if (middle <= lo || middle >= hi) {
            break;
        }
        const auto sign = signAtParameter(ctx, middle);
        if (!sign) {
            return middle;
        }
        if (*sign == before) {
            lo = middle;
        } else {
            hi = middle;
        }
    }
    return lo + ((hi - lo) * 0.5);
}

double rootParameter(const Event& event) {
    if (!event.polynomial) {
        return event.lower + ((event.upper - event.lower) * 0.5);
    }
    const auto root = narrowed(*event.polynomial, event.root, 0.0);
    return root.lower + ((root.upper - root.lower) * 0.5);
}

// The exact sign of f at an end of the spline (its exact point).
Sign signAtEnd(const Context& ctx, bool atStart) {
    const auto& spline = *ctx.path.spline;
    return implicitSign(ctx.other.implicit, atStart ? spline.start.point : spline.end.point);
}

void pointsOfCluster(const Context& ctx, const Cluster& cluster,
                     const std::vector<SplineCorner>& corners, Found& found) {
    const auto& spline = *ctx.path.spline;
    std::size_t simple = 0;
    for (const auto* event : cluster.events) {
        if (event->kind == EventKind::simple) {
            ++simple;
            addPoint(ctx, rootParameter(*event), Contact::crossing, found);
        }
    }
    const bool changes = cluster.before && cluster.after && *cluster.before != Sign::zero &&
                         *cluster.after != Sign::zero && *cluster.before != *cluster.after;
    if (changes && simple % 2 == 0) {
        addPoint(ctx, bisect(ctx, cluster.lower, cluster.upper, *cluster.before), Contact::crossing,
                 found);
        return;
    }
    if (simple != 0 || changes) {
        return;
    }
    for (const auto& corner : corners) {
        if (corner.parameter < cluster.lower || corner.parameter > cluster.upper) {
            continue;
        }
        if (implicitSign(ctx.other.implicit, exactPoint(corner.point)) == Sign::zero) {
            addPoint(ctx, corner.parameter, Contact::touching, found);
            return;
        }
    }
    // An end of an open spline as given, exactly on the carrier.
    if (!ctx.path.extended && !spline.closed) {
        for (const bool atStart : {true, false}) {
            const double u = atStart ? spline.first : spline.last;
            if (u >= cluster.lower && u <= cluster.upper && signAtEnd(ctx, atStart) == Sign::zero) {
                addPoint(ctx, u, Contact::crossing, found);
                return;
            }
        }
    }
}

// The parameters where a stretch [a, b] on the carrier passes the line of an
// end of the extent (on its side).
void passesOf(const Context& ctx, const ExtentEnd& end, double a, double b,
              std::vector<double>& cuts) {
    const auto& spline = *ctx.path.spline;
    Implicit cut;
    cut.shape = Shape::line;
    cut.line = end.cut;
    for (const auto& piece : ctx.path.pieces) {
        const double lo = std::max(a, piece.from);
        const double hi = std::min(b, piece.to);
        if (!(lo < hi)) {
            continue;
        }
        std::vector<Event> events;
        rootsOnPiece(spline, cut, Piece{piece.kind, piece.span, lo, hi}, ctx.tau, events);
        for (const auto& event : events) {
            const double u = event.kind == EventKind::simple
                                 ? rootParameter(event)
                                 : event.lower + ((event.upper - event.lower) * 0.5);
            if (end.side) {
                const auto [x, y] = pointIntervals(spline, u);
                const auto side = certain(linearAt(*end.side, x, y));
                if (side && *side == Sign::negative) {
                    continue;
                }
            }
            cuts.push_back(u);
        }
    }
    // The rays of an extended spline that are not pieces of its path (a path
    // against a straight other curve, whose rays are decided exactly): where
    // the ray passes the line of the end, exactly.
    if (!ctx.path.extended) {
        return;
    }
    for (const bool atEnd : {false, true}) {
        const auto kind = atEnd ? PieceKind::endRay : PieceKind::startRay;
        if (std::any_of(ctx.path.pieces.begin(), ctx.path.pieces.end(),
                        [kind](const auto& piece) { return piece.kind == kind; })) {
            continue;
        }
        const double lo = atEnd ? std::max(a, spline.last) : a;
        const double hi = atEnd ? b : std::min(b, spline.first);
        if (!(lo < hi)) {
            continue;
        }
        const auto& ray = atEnd ? spline.end : spline.start;
        const auto line = rayLine(ray, end.cut);
        if (line.k1.isZero()) {
            continue;
        }
        auto num = -line.k0;
        auto den = line.k1;
        if (den.sign() == Sign::negative) {
            num = -num;
            den = -den;
        }
        const auto sign = num.sign();
        if (sign != (atEnd ? Sign::positive : Sign::negative)) {
            continue;
        }
        const double u = ray.parameter + quotientToDouble(num, den);
        if (u < lo || u > hi) {
            continue;
        }
        if (end.side) {
            const auto [x, y] = pointIntervals(spline, u);
            const auto side = certain(linearAt(*end.side, x, y));
            if (side && *side == Sign::negative) {
                continue;
            }
        }
        cuts.push_back(u);
    }
}

// The parts of a stretch [a, b] on the carrier that lie on the other curve.
void stretchesOn(const Context& ctx, double a, double b, std::optional<Point2> farEnd,
                 bool farAtEnd, Found& found) {
    const auto& spline = *ctx.path.spline;
    std::vector<double> cuts{a, b};
    for (const auto& end : ctx.other.ends) {
        passesOf(ctx, end, a, b, cuts);
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    std::optional<std::pair<double, double>> current;
    const auto flush = [&]() {
        if (!current) {
            return;
        }
        const auto [lo, hi] = *current;
        const auto pointAtLo = (farEnd && !farAtEnd && lo == a) ? farEnd : std::nullopt;
        const auto pointAtHi = (farEnd && farAtEnd && hi == b) ? farEnd : std::nullopt;
        found.stretches.push_back(
            FoundStretch{false, endAt(ctx, lo, pointAtLo), endAt(ctx, hi, pointAtHi)});
        current.reset();
    };
    for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
        const double lo = cuts[i];
        const double hi = cuts[i + 1];
        const double middle = lo + ((hi - lo) * 0.5);
        const auto point = pointOf(spline, middle);
        const bool keep = point && spotOn(ctx.other, *point, 0.0).takesPart;
        if (keep) {
            if (current) {
                current->second = hi;
            } else {
                current = std::make_pair(lo, hi);
            }
        } else {
            flush();
        }
    }
    flush();
}

// A stretch of a ray on a line, exactly, from the junction to the domain.
struct RayStretch {
    bool startRay = false;
    double far = 0.0;
    Point2 farPoint;
};

// The rays of an extended open spline against a straight other curve: the
// crossings (exact), and the rays that lie on the line.
void raysOnLine(const Context& ctx, std::vector<RayStretch>& onLine, std::optional<Sign>& before,
                std::optional<Sign>& after, Found& found) {
    const auto& spline = *ctx.path.spline;
    const auto& other = ctx.other;
    for (const bool atEnd : {false, true}) {
        const auto& end = atEnd ? spline.end : spline.start;
        const auto line = rayLine(end, other.implicit.line);
        (atEnd ? after : before) = signBeyond(line, atEnd);
        if (line.k1.isZero()) {
            if (line.k0.isZero()) {
                auto [far, point] = domainEndOfRay(end, atEnd);
                onLine.push_back(RayStretch{!atEnd, far, nearestPoint(point)});
            }
            continue;
        }
        // t = -K0 / K1, strictly beyond the junction.
        auto num = -line.k0;
        auto den = line.k1;
        if (den.sign() == Sign::negative) {
            num = -num;
            den = -den;
        }
        const auto sign = num.sign();
        if (sign == Sign::zero || (atEnd ? sign != Sign::positive : sign != Sign::negative)) {
            continue;
        }
        const auto point = rayPointAt(end, num, den);
        // Whether it lies on the other curve as taken, exactly.
        if (other.kind == OtherKind::curve && other.extension == Extension::none) {
            if (!takesPart(locate(*other.curve, point), Extension::none)) {
                continue;
            }
        }
        if (other.kind == OtherKind::ray) {
            const auto& r = other.ray;
            const auto& d = r.velocity.rational;
            // (P - E) . V, sign only: with P = p / pw, E = e / ew.
            const auto along =
                ((point.rational.x * r.start.weight) - (r.start.rational.x * point.weight)) * d.x +
                ((point.rational.y * r.start.weight) - (r.start.rational.y * point.weight)) * d.y;
            const auto s = along.sign();
            if (s == Sign::zero || (r.atEnd ? s != Sign::positive : s != Sign::negative)) {
                continue;
            }
        }
        if (beyondDomain(point)) {
            ++found.omitted;
            continue;
        }
        const double u = end.parameter + quotientToDouble(num, den);
        const auto rounded = nearestPoint(point);
        auto spot = spotOn(other, rounded, ctx.snap);
        if (other.kind == OtherKind::ray) {
            spot.takesPart = true;
        }
        if (!spot.takesPart) {
            continue;
        }
        auto position = splinePosition(spline, u);
        position.location = atEnd ? Location::afterEnd : Location::beforeStart;
        found.points.push_back(
            FoundPoint{u, rounded, Contact::crossing, position, std::move(spot)});
    }
}

// The spline (with the rays of the path) and an implicit other curve, in the
// order of the spline.
Found splineWithImplicit(const Context& ctx) {
    const auto& spline = *ctx.path.spline;
    const auto& other = ctx.other;
    Found found;
    const auto cornerList = corners(spline);

    // Pieces on the carrier, and the roots of f on the others.
    std::vector<Event> events;
    std::vector<std::pair<double, double>> carrier;
    const auto addCarrier = [&carrier](double a, double b) {
        if (!carrier.empty() && carrier.back().second == a) {
            carrier.back().second = b;
        } else {
            carrier.emplace_back(a, b);
        }
    };
    std::vector<RayStretch> raysOn;
    std::optional<Sign> beforeRay;
    std::optional<Sign> afterRay;
    const bool rayLines = ctx.path.extended && other.straight;
    if (rayLines) {
        raysOnLine(ctx, raysOn, beforeRay, afterRay, found);
    }
    for (const auto& r : raysOn) {
        if (r.startRay) {
            addCarrier(r.far, spline.first);
        }
    }
    for (const auto& piece : ctx.path.pieces) {
        if (piece.kind == PieceKind::span && spanOnCarrier(spline, other.implicit, piece.span)) {
            addCarrier(piece.from, piece.to);
            continue;
        }
        rootsOnPiece(spline, other.implicit, piece, ctx.tau, events);
    }
    for (const auto& r : raysOn) {
        if (!r.startRay) {
            addCarrier(spline.last, r.far);
        }
    }
    const auto onCarrier = [&carrier](double lo, double hi) {
        return std::any_of(carrier.begin(), carrier.end(),
                           [lo, hi](const auto& c) { return lo <= c.second && hi >= c.first; });
    };

    // The path bounds and the signs there.
    const double pathStart = ctx.path.pieces.empty() ? spline.first : ctx.path.pieces.front().from;
    const double pathEnd = ctx.path.pieces.empty() ? spline.last : ctx.path.pieces.back().to;
    std::optional<Sign> startSign;
    std::optional<Sign> endSign;
    if (rayLines) {
        startSign = beforeRay;
        endSign = afterRay;
    } else if (!ctx.path.extended && !spline.closed) {
        startSign = signAtEnd(ctx, true);
        endSign = signAtEnd(ctx, false);
    } else if (ctx.path.extended) {
        startSign = signAtParameter(ctx, pathStart);
        endSign = signAtParameter(ctx, pathEnd);
    }

    // Clusters.
    std::vector<Cluster> clusters;
    for (const auto& event : events) {
        if (!clusters.empty()) {
            auto& last = clusters.back();
            bool join = event.lower <= last.upper;
            std::optional<Sign> gap;
            if (!join) {
                gap = signInGap(ctx, last.upper, event.lower);
                join = !gap;
            }
            if (join) {
                last.events.push_back(&event);
                last.upper = std::max(last.upper, event.upper);
                continue;
            }
            last.after = gap;
            clusters.push_back(Cluster{{&event}, event.lower, event.upper, gap, std::nullopt});
            continue;
        }
        std::optional<Sign> before;
        if (event.lower > pathStart) {
            before = signInGap(ctx, pathStart, event.lower);
            if (!before) {
                before = startSign;
            }
        } else {
            before = startSign;
        }
        clusters.push_back(Cluster{{&event}, event.lower, event.upper, before, std::nullopt});
    }
    if (!clusters.empty()) {
        auto& last = clusters.back();
        if (last.upper < pathEnd) {
            last.after = signInGap(ctx, last.upper, pathEnd);
            if (!last.after) {
                last.after = endSign;
            }
        } else {
            last.after = endSign;
        }
    }
    // A closed spline: the clusters at the seam are one.
    if (spline.closed && clusters.size() >= 2 && clusters.front().lower <= spline.first &&
        clusters.back().upper >= spline.last) {
        auto& first = clusters.front();
        auto& last = clusters.back();
        first.before = last.before;
        first.events.insert(first.events.begin(), last.events.begin(), last.events.end());
        clusters.pop_back();
        // The seam point is in the cluster: the crossing is looked for on the
        // part after the seam.
    } else if (spline.closed && !clusters.empty()) {
        if (clusters.front().lower <= spline.first && !clusters.front().before) {
            clusters.front().before = signInGap(ctx, clusters.back().upper, spline.last);
        }
        if (clusters.back().upper >= spline.last && !clusters.back().after) {
            clusters.back().after = signInGap(ctx, spline.first, clusters.front().lower);
        }
    }
    for (const auto& cluster : clusters) {
        if (onCarrier(cluster.lower, cluster.upper)) {
            continue;
        }
        pointsOfCluster(ctx, cluster, cornerList, found);
    }

    // Shared stretches.
    if (!carrier.empty()) {
        const bool whole = spline.closed && other.wholeCarrier && carrier.size() == 1 &&
                           carrier.front().first <= spline.first &&
                           carrier.front().second >= spline.last;
        if (whole) {
            found.stretches.push_back(
                FoundStretch{true, endAt(ctx, spline.first), endAt(ctx, spline.first)});
        } else {
            for (const auto& [a, b] : carrier) {
                std::optional<Point2> far;
                bool farAtEnd = false;
                for (const auto& r : raysOn) {
                    if (r.startRay && a == r.far) {
                        far = r.farPoint;
                        farAtEnd = false;
                    }
                    if (!r.startRay && b == r.far) {
                        far = r.farPoint;
                        farAtEnd = true;
                    }
                }
                stretchesOn(ctx, a, b, far, farAtEnd, found);
            }
        }
    }
    std::stable_sort(found.points.begin(), found.points.end(),
                     [](const FoundPoint& p, const FoundPoint& q) { return p.u < q.u; });
    std::stable_sort(
        found.stretches.begin(), found.stretches.end(),
        [](const FoundStretch& p, const FoundStretch& q) { return p.from.u < q.from.u; });
    return found;
}

// --- Assembling the result -------------------------------------------------------

AnyIntersections splineFirst(const Found& found) {
    AnyIntersections result;
    result.omittedBeyondDomain = found.omitted;
    for (const auto& p : found.points) {
        result.points.push_back(
            AnyIntersectionPoint{p.point, p.contact, p.onSpline, p.onOther.position});
    }
    for (const auto& s : found.stretches) {
        result.overlaps.push_back(AnyOverlap{
            s.whole, AnyOverlapEnd{s.from.point, s.from.onSpline, s.from.onOther.position},
            AnyOverlapEnd{s.to.point, s.to.onSpline, s.to.onOther.position}});
    }
    return result;
}

// The same, with the other curve first: in the order along it.
AnyIntersections otherFirst(const Context& ctx, Found found) {
    const auto& other = ctx.other;
    const auto& spline = *ctx.path.spline;
    AnyIntersections result;
    result.omittedBeyondDomain = found.omitted;
    std::stable_sort(found.points.begin(), found.points.end(),
                     [&other](const FoundPoint& p, const FoundPoint& q) {
                         return compareSpots(other, p.onOther, q.onOther) == Sign::negative;
                     });
    for (const auto& p : found.points) {
        result.points.push_back(
            AnyIntersectionPoint{p.point, p.contact, p.onOther.position, p.onSpline});
    }
    for (auto& s : found.stretches) {
        if (s.whole) {
            // The start of the other curve, and where the spline passes it.
            const auto start = snapToEnd(other, true);
            const auto point = roundedEnd(other, true);
            double u = spline.first;
            if (other.ends.empty()) {
                // A whole carrier without ends: its start on the spline.
                std::vector<double> cuts;
                ExtentEnd end;
                if (other.kind == OtherKind::curve) {
                    const auto& arc = std::get<ArcMeaning>(other.curve->support);
                    const auto& circle = arc.circle;
                    const auto& d = arc.startDirection;
                    end = ExtentEnd{LinearForm{-d.y * circle.weight, d.x * circle.weight,
                                               (d.y * circle.centerX) - (d.x * circle.centerY)},
                                    LinearForm{d.x * circle.weight, d.y * circle.weight,
                                               -((d.x * circle.centerX) + (d.y * circle.centerY))}};
                } else {
                    auto copy = otherOfEllipse(*other.ellipse, *other.ellipseData, Extension::none);
                    if (!copy.ends.empty()) {
                        end = copy.ends.front();
                    }
                }
                passesOf(ctx, end, spline.first, spline.last, cuts);
                if (!cuts.empty()) {
                    u = *std::min_element(cuts.begin(), cuts.end());
                }
            }
            const auto onSpline = splinePosition(spline, u);
            result.overlaps.push_back(AnyOverlap{true,
                                                 AnyOverlapEnd{point, start.position, onSpline},
                                                 AnyOverlapEnd{point, start.position, onSpline}});
            continue;
        }
        // The direction of the other curve along the stretch.
        const double middle = s.from.u + ((s.to.u - s.from.u) * 0.5);
        bool reversed = false;
        if (const auto point = pointOf(spline, middle)) {
            const auto values = middle >= spline.first && middle <= spline.last
                                    ? derivativesAt(spline, middle, 1, SpanSide::after)
                                    : std::vector<IntervalPoint>{};
            Point2 tangent{approxOf(spline.end.velocity)};
            if (!values.empty()) {
                tangent = {values[1].x.centre, values[1].y.centre};
            } else if (middle < spline.first) {
                tangent = approxOf(spline.start.velocity);
            }
            const auto along = otherTangent(other, *point);
            reversed = ((tangent.x * along.x) + (tangent.y * along.y)) < 0.0;
        }
        if (reversed) {
            std::swap(s.from, s.to);
        }
    }
    std::vector<const FoundStretch*> order;
    for (const auto& s : found.stretches) {
        if (!s.whole) {
            order.push_back(&s);
        }
    }
    std::stable_sort(order.begin(), order.end(), [&other](const auto* p, const auto* q) {
        return compareSpots(other, p->from.onOther, q->from.onOther) == Sign::negative;
    });
    for (const auto* s : order) {
        result.overlaps.push_back(AnyOverlap{
            false, AnyOverlapEnd{s->from.point, s->from.onOther.position, s->from.onSpline},
            AnyOverlapEnd{s->to.point, s->to.onOther.position, s->to.onSpline}});
    }
    return result;
}

double bandOf(double magnitude) {
    return kRelativeSplineBand * magnitude;
}

// --- Two splines ---------------------------------------------------------------

// The point and the first two derivatives at u, in doubles (centres).
struct Local {
    Point2 point;
    Point2 first;
    Point2 second;
};

Local localAt(const SplineMeaning& spline, double u) {
    const double v = std::clamp(u, spline.first, spline.last);
    const auto values = derivativesAt(spline, v, 2, SpanSide::after);
    return Local{{values[0].x.centre, values[0].y.centre},
                 {values[1].x.centre, values[1].y.centre},
                 {values[2].x.centre, values[2].y.centre}};
}

struct Nearest {
    double parameter = 0.0;
    double distance = kInfinity;
    // The side of the point: the sign of the cross product of the tangent of
    // the spline and the vector to the point; zero when undecided.
    int side = 0;
};

// The point of a spline on [lo, hi] nearest to p: samples, then Newton steps.
Nearest nearestOn(const SplineMeaning& spline, Point2 p, double lo, double hi) {
    Nearest best;
    for (int i = 0; i <= kNearestSamples; ++i) {
        const double u = lo + ((hi - lo) * (static_cast<double>(i) / kNearestSamples));
        const auto local = localAt(spline, u);
        const double d = distance(local.point, p);
        if (d < best.distance) {
            best.distance = d;
            best.parameter = u;
        }
    }
    double u = best.parameter;
    for (int step = 0; step < kNewtonSteps; ++step) {
        const auto local = localAt(spline, u);
        const double ex = local.point.x - p.x;
        const double ey = local.point.y - p.y;
        const double g = (ex * local.first.x) + (ey * local.first.y);
        double slope = (local.first.x * local.first.x) + (local.first.y * local.first.y) +
                       (ex * local.second.x) + (ey * local.second.y);
        if (!(slope > 0.0)) {
            slope = (local.first.x * local.first.x) + (local.first.y * local.first.y);
        }
        if (!(slope > 0.0)) {
            break;
        }
        const double next = std::clamp(u - (g / slope), lo, hi);
        if (next == u) {
            break;
        }
        u = next;
    }
    const auto local = localAt(spline, u);
    const double d = distance(local.point, p);
    if (d <= best.distance) {
        best.distance = d;
        best.parameter = u;
    }
    const auto at = localAt(spline, best.parameter);
    const double cross = (at.first.x * (p.y - at.point.y)) - (at.first.y * (p.x - at.point.x));
    const double speed = norm(at.first.x, at.first.y);
    const double scale = std::max({std::fabs(p.x), std::fabs(p.y), spline.magnitude});
    if (speed > 0.0 && std::fabs(cross) / speed > 0x1p-48 * scale) {
        best.side = cross > 0.0 ? 1 : -1;
    }
    return best;
}

PathCurve pathCurveOf(const SplineMeaning& spline) {
    PathCurve curve;
    curve.start = spline.first;
    curve.end = spline.last;
    curve.lowerLimit = spline.first;
    curve.upperLimit = spline.last;
    for (std::size_t i = 1; i < spline.spans.size(); ++i) {
        curve.breaks.push_back(spline.spans[i].start);
    }
    const auto* s = &spline;
    curve.enclose = [s](double lo, double hi) {
        const auto e = envelope(*s, lo, hi);
        return PathEnclosure{e.point.x, e.point.y, e.derivative.x, e.derivative.y};
    };
    curve.evaluate = [s](double u) {
        const auto before = derivativesAt(*s, u, 1, SpanSide::before);
        const auto after = derivativesAt(*s, u, 1, SpanSide::after);
        return PathEnclosure{after[0].x, after[0].y, intervalHull(before[1].x, after[1].x),
                             intervalHull(before[1].y, after[1].y)};
    };
    return curve;
}

struct PairPoint {
    double u = 0.0;
    double v = 0.0;
    Point2 point;
    Contact contact = Contact::crossing;
    // A common point at an end of a spline (#486): dropped when it lies on a
    // shared stretch.
    bool atEnd = false;
};

struct PairStretch {
    double u0 = 0.0;
    double v0 = 0.0;
    double u1 = 0.0;
    double v1 = 0.0;
    // The points of the two ends (beyond the domain for an end on a ray,
    // any_curve.hpp, AnyOverlap).
    Point2 p0;
    Point2 p1;
};

struct Group {
    std::size_t number = 0;
    PathBox box{kInfinity, -kInfinity, kInfinity, -kInfinity};
    std::vector<PathBox> zones;
    std::vector<const PathOutcome*> crossings;
};

void extend(PathBox& box, const PathBox& other) {
    box.firstLower = std::min(box.firstLower, other.firstLower);
    box.firstUpper = std::max(box.firstUpper, other.firstUpper);
    box.secondLower = std::min(box.secondLower, other.secondLower);
    box.secondUpper = std::max(box.secondUpper, other.secondUpper);
}

bool touches(const PathBox& a, const PathBox& b) {
    return a.firstLower <= b.firstUpper && b.firstLower <= a.firstUpper &&
           a.secondLower <= b.secondUpper && b.secondLower <= a.secondUpper;
}

double middleOf(double lo, double hi) {
    return lo + ((hi - lo) * 0.5);
}

// A common point of two splines within a box of parameters: Newton steps on
// A(u) - B(v) = 0 from the middle of the box, kept within it; the parameters
// with the smallest distance of their points.
std::pair<double, double> refinedPair(const SplineMeaning& a, const SplineMeaning& b,
                                      const PathBox& box) {
    double u = middleOf(box.firstLower, box.firstUpper);
    double v = middleOf(box.secondLower, box.secondUpper);
    double bestU = u;
    double bestV = v;
    double best = distance(localAt(a, u).point, localAt(b, v).point);
    for (int step = 0; step < kNewtonSteps; ++step) {
        const auto p = localAt(a, u);
        const auto q = localAt(b, v);
        // [p' -q'] (du, dv) = q - p.
        const double rx = q.point.x - p.point.x;
        const double ry = q.point.y - p.point.y;
        const double det = (p.first.x * (-q.first.y)) - (p.first.y * (-q.first.x));
        if (!(std::fabs(det) > 0.0) || !std::isfinite(det)) {
            break;
        }
        const double du = ((rx * (-q.first.y)) - (ry * (-q.first.x))) / det;
        const double dv = ((p.first.x * ry) - (p.first.y * rx)) / det;
        const double nextU = std::clamp(u + du, box.firstLower, box.firstUpper);
        const double nextV = std::clamp(v + dv, box.secondLower, box.secondUpper);
        if (nextU == u && nextV == v) {
            break;
        }
        u = nextU;
        v = nextV;
        const double d = distance(localAt(a, u).point, localAt(b, v).point);
        if (d < best) {
            best = d;
            bestU = u;
            bestV = v;
        }
    }
    return {bestU, bestV};
}

// The one-sided tangents of a spline at u, nonzero (the derivatives in
// doubles): the direction of the ray at an end of an open spline (also at a
// stationary end, #336); at the seam of a closed spline, the direction in which
// it leaves its start and the one in which it arrives at its end; otherwise the
// derivatives of the spans on the two sides of u.
std::vector<Point2> tangentsAt(const SplineMeaning& spline, double u) {
    std::vector<Point2> result;
    const auto add = [&result](Point2 t) {
        if (t.x != 0.0 || t.y != 0.0) {
            result.push_back(t);
        }
    };
    const bool atStart = u <= spline.first;
    const bool atEnd = u >= spline.last;
    if (!spline.closed && (atStart || atEnd)) {
        add(approxOf(atStart ? spline.start.velocity : spline.end.velocity));
        return result;
    }
    const double before = spline.closed && atStart ? spline.last : u;
    const double after = spline.closed && atEnd ? spline.first : u;
    const auto left = derivativesAt(spline, before, 1, SpanSide::before);
    const auto right = derivativesAt(spline, after, 1, SpanSide::after);
    add(Point2{left[1].x.centre, left[1].y.centre});
    add(Point2{right[1].x.centre, right[1].y.centre});
    return result;
}

// The contact at a common point of two splines at an end of one of them, by the
// decision of 2026-12-08 (#486): touching when a one-sided tangent line of one
// is one of the other (within the roundings), crossing otherwise.
Contact endContact(const SplineMeaning& a, double u, const SplineMeaning& b, double v) {
    for (const auto& s : tangentsAt(a, u)) {
        for (const auto& t : tangentsAt(b, v)) {
            const double cross = (s.x * t.y) - (s.y * t.x);
            if (std::fabs(cross) <= 0x1p-30 * norm(s.x, s.y) * norm(t.x, t.y)) {
                return Contact::touching;
            }
        }
    }
    return Contact::crossing;
}

// The parameter of a point of a closed spline at its seam (within tiny of its
// start) is its first parameter: one passage (#354).
double atSeam(const SplineMeaning& spline, double u, double tiny) {
    if (spline.closed && distance(roundedPointAt(spline, u), spline.start.rounded) <= tiny) {
        return spline.first;
    }
    return u;
}

// A common point of two splines at an end of an open spline, in a group of
// near zones that gave no point (#486): the end, within tiny of the other
// spline, of a or of b whose parameter lies in the box of the group. An end
// on an end is the pair of the two ends. At such an end the side of the first
// spline is zero, so the parity of the group decides nothing.
std::optional<PairPoint> endOfGroup(const SplineMeaning& a, const SplineMeaning& b,
                                    const PathBox& box, double tiny) {
    const auto endsOf = [](const SplineMeaning& s, double lo, double hi) {
        std::vector<const SplineEnd*> ends;
        if (!s.closed) {
            for (const auto* end : {&s.start, &s.end}) {
                if (end->parameter >= lo && end->parameter <= hi) {
                    ends.push_back(end);
                }
            }
        }
        return ends;
    };
    const auto endsA = endsOf(a, box.firstLower, box.firstUpper);
    const auto endsB = endsOf(b, box.secondLower, box.secondUpper);
    for (const auto* ea : endsA) {
        for (const auto* eb : endsB) {
            if (distance(ea->rounded, eb->rounded) <= tiny) {
                return PairPoint{ea->parameter, eb->parameter, roundedPointAt(a, ea->parameter),
                                 endContact(a, ea->parameter, b, eb->parameter), true};
            }
        }
    }
    for (const auto* ea : endsA) {
        const auto near = nearestOn(b, ea->rounded, box.secondLower, box.secondUpper);
        if (near.distance <= tiny) {
            const double v = atSeam(b, near.parameter, tiny);
            return PairPoint{ea->parameter, v, roundedPointAt(a, ea->parameter),
                             endContact(a, ea->parameter, b, v), true};
        }
    }
    for (const auto* eb : endsB) {
        const auto near = nearestOn(a, eb->rounded, box.firstLower, box.firstUpper);
        if (near.distance <= tiny) {
            const double u = atSeam(a, near.parameter, tiny);
            return PairPoint{u, eb->parameter, roundedPointAt(a, u),
                             endContact(a, u, b, eb->parameter), true};
        }
    }
    return std::nullopt;
}

// The spans of two splines (see the top of this file).
void splineSpans(const SplineMeaning& a, const SplineMeaning& b, double delta,
                 std::vector<PairPoint>& points, std::vector<PairStretch>& stretches) {
    auto search = nearPairs(a, b, kSolverFraction * delta, delta);
    const auto outcomes =
        search.used ? std::move(search.outcomes)
                    : solvePaths(pathCurveOf(a), pathCurveOf(b), kSolverFraction * delta, 0.0);
    std::vector<Group> groups;
    std::vector<const PathOutcome*> lone;
    for (const auto& outcome : outcomes) {
        if (outcome.kind == PathOutcomeKind::nearZone ||
            outcome.kind == PathOutcomeKind::nearStretch) {
            const auto& zones =
                outcome.zones.empty() ? std::vector<PathBox>{outcome.box} : outcome.zones;
            // The zones of one group of the solver touch one another.
            Group* target = nullptr;
            for (auto& g : groups) {
                if (g.number == outcome.group) {
                    target = &g;
                }
            }
            if (target == nullptr) {
                groups.emplace_back();
                target = &groups.back();
                target->number = outcome.group;
            }
            for (const auto& z : zones) {
                target->zones.push_back(z);
                extend(target->box, z);
            }
        } else {
            lone.push_back(&outcome);
        }
    }
    const auto addPair = [&](double u, double v, Contact contact) {
        points.push_back(PairPoint{u, v, roundedPointAt(a, u), contact});
    };
    std::vector<const PathOutcome*> free;
    for (const auto* outcome : lone) {
        Group* target = nullptr;
        if (outcome->kind == PathOutcomeKind::crossing) {
            for (auto& g : groups) {
                if (touches(g.box, outcome->box)) {
                    target = &g;
                }
            }
        }
        if (target != nullptr) {
            target->crossings.push_back(outcome);
        } else {
            free.push_back(outcome);
        }
    }
    const double tiny = kTinyFraction * delta;
    for (const auto* outcome : free) {
        const auto [u, v] = refinedPair(a, b, outcome->box);
        if (outcome->kind == PathOutcomeKind::unresolved &&
            distance(roundedPointAt(a, u), roundedPointAt(b, v)) > kSolverFraction * delta) {
            continue;
        }
        addPair(u, v, Contact::crossing);
    }
    const auto cornersA = corners(a);
    const auto cornersB = corners(b);
    for (const auto& g : groups) {
        const auto& box = g.box;
        // A shared stretch: the interior points of the group on the other,
        // spread over more than delta.
        bool shared = true;
        double spread = 0.0;
        const auto origin = localAt(a, box.firstLower).point;
        for (int i = 1; i <= kStretchSamples + 1 && shared; ++i) {
            const double u = box.firstLower + ((box.firstUpper - box.firstLower) *
                                               (static_cast<double>(i) / (kStretchSamples + 1)));
            const auto point = localAt(a, u).point;
            spread = std::max(spread, distance(origin, point));
            if (i <= kStretchSamples) {
                const auto near = nearestOn(b, point, box.secondLower, box.secondUpper);
                shared = near.distance <= kStretchFraction * delta;
            }
        }
        if (shared && spread > delta) {
            const auto start =
                nearestOn(b, roundedPointAt(a, box.firstLower), box.secondLower, box.secondUpper);
            const auto end =
                nearestOn(b, roundedPointAt(a, box.firstUpper), box.secondLower, box.secondUpper);
            stretches.push_back(PairStretch{box.firstLower, start.parameter, box.firstUpper,
                                            end.parameter, roundedPointAt(a, box.firstLower),
                                            roundedPointAt(a, box.firstUpper)});
            continue;
        }
        for (const auto* crossing : g.crossings) {
            const auto [u, v] = refinedPair(a, b, crossing->box);
            addPair(u, v, Contact::crossing);
        }
        const auto sideStart =
            nearestOn(b, localAt(a, box.firstLower).point, box.secondLower, box.secondUpper);
        const auto sideEnd =
            nearestOn(b, localAt(a, box.firstUpper).point, box.secondLower, box.secondUpper);
        const bool odd = sideStart.side != 0 && sideEnd.side != 0 && sideStart.side != sideEnd.side;
        if (odd && g.crossings.size() % 2 == 0) {
            // The crossing at the zone of the group nearest to the other.
            PathBox bestZone = box;
            double bestDistance = kInfinity;
            for (const auto& z : g.zones) {
                const double u = middleOf(z.firstLower, z.firstUpper);
                const double v = middleOf(z.secondLower, z.secondUpper);
                const double d = distance(roundedPointAt(a, u), roundedPointAt(b, v));
                if (d < bestDistance) {
                    bestDistance = d;
                    bestZone = z;
                }
            }
            const auto [u, v] = refinedPair(a, b, bestZone);
            addPair(u, v, Contact::crossing);
            continue;
        }
        if (odd || !g.crossings.empty()) {
            continue;
        }
        bool touched = false;
        for (const auto& corner : cornersA) {
            if (touched || corner.parameter < box.firstLower || corner.parameter > box.firstUpper) {
                continue;
            }
            const auto near = nearestOn(b, corner.point, box.secondLower, box.secondUpper);
            if (near.distance <= tiny) {
                addPair(corner.parameter, near.parameter, Contact::touching);
                touched = true;
            }
        }
        for (const auto& corner : cornersB) {
            if (touched || corner.parameter < box.secondLower ||
                corner.parameter > box.secondUpper) {
                continue;
            }
            const auto near = nearestOn(a, corner.point, box.firstLower, box.firstUpper);
            if (near.distance <= tiny) {
                points.push_back(PairPoint{near.parameter, corner.parameter,
                                           roundedPointAt(a, near.parameter), Contact::touching});
                touched = true;
            }
        }
        if (!touched) {
            if (const auto end = endOfGroup(a, b, box, tiny)) {
                points.push_back(*end);
            }
        }
    }
}

// The canonical order of two splines with their extensions: the data compared
// bit by bit.
bool canonicalBefore(const Spline& a, Extension ea, const Spline& b, Extension eb) {
    const auto key = [](const Spline& s, Extension e) {
        std::vector<double> values{static_cast<double>(s.degree), static_cast<double>(e),
                                   static_cast<double>(s.knots.size()),
                                   static_cast<double>(s.controlPoints.size()),
                                   static_cast<double>(s.weights.size())};
        values.insert(values.end(), s.knots.begin(), s.knots.end());
        for (const auto& p : s.controlPoints) {
            values.push_back(p.x);
            values.push_back(p.y);
        }
        values.insert(values.end(), s.weights.begin(), s.weights.end());
        return values;
    };
    const auto ka = key(a, ea);
    const auto kb = key(b, eb);
    const auto bits = [](double value) {
        return std::bit_cast<std::uint64_t>(value);
    };
    for (std::size_t i = 0; i < std::min(ka.size(), kb.size()); ++i) {
        if (bits(ka[i]) != bits(kb[i])) {
            return bits(ka[i]) < bits(kb[i]);
        }
    }
    return ka.size() <= kb.size();
}

// A ray of one spline against the other spline (with its rays): in the order
// of the other spline, with the ray as the other curve.
Found rayAgainst(const SplineEnd& end, bool atEnd, const SplineMeaning& spline, Extension extension,
                 double delta) {
    const auto other = otherOfRay(end, atEnd);
    const auto path = pathOf(spline, extension, std::nullopt);
    const Context ctx{path, other, delta, kNearFraction * delta, kSnapFraction * delta};
    return splineWithImplicit(ctx);
}

// A parameter of a spline for an end of a shared stretch at the limit of the
// domain, on a ray: the parameter of the end, or the nearest doubles toward
// the junction while the exact point there is beyond the domain (the
// rounding of the parameter may cross the limit), so that pointAt() takes it.
double withinDomain(const SplineMeaning& spline, double u) {
    if (u >= spline.first && u <= spline.last) {
        return u;
    }
    const double toward = u < spline.first ? spline.first : spline.last;
    for (int step = 0; step < kDomainSteps && checkParameter(spline, u, 0); ++step) {
        u = std::nextafter(u, toward);
    }
    return u;
}

// The shared stretches, sorted by u0 (each with u0 <= u1), with the stretches
// that continue one another merged: a stretch of the curves and the stretches
// of the rays that go on from it are one connected shared stretch (any_curve.hpp,
// AnyOverlap). Two stretches continue one another when the start of the
// second is the end of the first, within delta, and their parameters meet,
// within the roundings, on both splines.
std::vector<PairStretch> connected(const SplineMeaning& a, const SplineMeaning& b, double delta,
                                   const std::vector<PairStretch>& stretches) {
    const double tolA = 0x1p-40 * ((a.last - a.first) + std::fabs(a.first) + std::fabs(a.last));
    const double tolB = 0x1p-40 * ((b.last - b.first) + std::fabs(b.first) + std::fabs(b.last));
    std::vector<PairStretch> result;
    for (const auto& s : stretches) {
        if (!result.empty()) {
            auto& last = result.back();
            const double lastLow = std::min(last.v0, last.v1);
            const double lastHigh = std::max(last.v0, last.v1);
            const double low = std::min(s.v0, s.v1);
            const double high = std::max(s.v0, s.v1);
            const bool meets = s.u0 <= last.u1 + tolA && low <= lastHigh + tolB &&
                               lastLow <= high + tolB && distance(last.p1, s.p0) <= delta;
            if (meets) {
                if (s.u1 > last.u1) {
                    last.u1 = s.u1;
                    last.v1 = s.v1;
                    last.p1 = s.p1;
                }
                continue;
            }
        }
        result.push_back(s);
    }
    return result;
}

struct TwoSplines {
    std::vector<PairPoint> points;
    std::vector<PairStretch> stretches;
    std::size_t omitted = 0;
};

AnyIntersections twoSplines(const SplineMeaning& a, Extension ea, const SplineMeaning& b,
                            Extension eb) {
    const double delta = bandOf(std::max(a.magnitude, b.magnitude));
    TwoSplines all;
    splineSpans(a, b, delta, all.points, all.stretches);
    const bool raysA = ea == Extension::extended && !a.closed;
    const bool raysB = eb == Extension::extended && !b.closed;
    // The rays of a against b with its rays, then the spans of a against the
    // rays of b.
    if (raysA) {
        for (const bool atEnd : {false, true}) {
            const auto found = rayAgainst(atEnd ? a.end : a.start, atEnd, b, eb, delta);
            all.omitted += found.omitted;
            for (const auto& p : found.points) {
                all.points.push_back(
                    PairPoint{p.onOther.position.parameter, p.u, p.point, p.contact});
            }
            for (const auto& s : found.stretches) {
                all.stretches.push_back(PairStretch{s.from.onOther.position.parameter, s.from.u,
                                                    s.to.onOther.position.parameter, s.to.u,
                                                    s.from.point, s.to.point});
            }
        }
    }
    if (raysB) {
        for (const bool atEnd : {false, true}) {
            const auto found =
                rayAgainst(atEnd ? b.end : b.start, atEnd, a, Extension::none, delta);
            all.omitted += found.omitted;
            for (const auto& p : found.points) {
                all.points.push_back(
                    PairPoint{p.u, p.onOther.position.parameter, p.point, p.contact});
            }
            for (const auto& s : found.stretches) {
                all.stretches.push_back(PairStretch{s.from.u, s.from.onOther.position.parameter,
                                                    s.to.u, s.to.onOther.position.parameter,
                                                    s.from.point, s.to.point});
            }
        }
    }
    // Points of different searches that are the same passage, at a junction
    // of a curve and its ray: one point.
    std::stable_sort(all.points.begin(), all.points.end(),
                     [](const PairPoint& p, const PairPoint& q) {
                         return p.u < q.u || (p.u == q.u && p.v < q.v);
                     });
    std::vector<PairPoint> points;
    for (const auto& p : all.points) {
        const bool same = std::any_of(points.begin(), points.end(), [&](const PairPoint& q) {
            return distance(p.point, q.point) <= 2.0 * delta &&
                   ((p.u - q.u) * (p.u - q.u)) + ((p.v - q.v) * (p.v - q.v)) <=
                       0x1p-60 * (1.0 + (p.u * p.u) + (p.v * p.v));
        });
        if (!same) {
            points.push_back(p);
        }
    }
    // Shared stretches, each in the direction of a.
    for (auto& s : all.stretches) {
        if (s.u0 > s.u1) {
            std::swap(s.u0, s.u1);
            std::swap(s.v0, s.v1);
            std::swap(s.p0, s.p1);
        }
    }
    std::stable_sort(all.stretches.begin(), all.stretches.end(),
                     [](const PairStretch& p, const PairStretch& q) { return p.u0 < q.u0; });
    all.stretches = connected(a, b, delta, all.stretches);
    // A common point at an end of a spline that lies on a shared stretch (its
    // end, or inside it) is not repeated in points (any_curve.hpp,
    // AnyOverlap): its parameters on both splines within those of the stretch,
    // up to the roundings.
    const double tolA = 0x1p-40 * ((a.last - a.first) + std::fabs(a.first) + std::fabs(a.last));
    const double tolB = 0x1p-40 * ((b.last - b.first) + std::fabs(b.first) + std::fabs(b.last));
    const auto onStretch = [&](const PairPoint& p) {
        return std::any_of(all.stretches.begin(), all.stretches.end(), [&](const PairStretch& s) {
            return p.u >= s.u0 - tolA && p.u <= s.u1 + tolA && p.v >= std::min(s.v0, s.v1) - tolB &&
                   p.v <= std::max(s.v0, s.v1) + tolB;
        });
    };
    std::erase_if(points, [&](const PairPoint& p) { return p.atEnd && onStretch(p); });
    AnyIntersections result;
    result.omittedBeyondDomain = all.omitted;
    for (const auto& p : points) {
        if (std::fabs(p.point.x) > robust::kMaxCoordinate ||
            std::fabs(p.point.y) > robust::kMaxCoordinate) {
            ++result.omittedBeyondDomain;
            continue;
        }
        result.points.push_back(AnyIntersectionPoint{p.point, p.contact, splinePosition(a, p.u),
                                                     splinePosition(b, p.v)});
    }
    // Two closed splines covered whole by the shared stretches share all.
    if (a.closed && b.closed && !all.stretches.empty()) {
        double covered = a.first;
        for (const auto& s : all.stretches) {
            if (s.u0 > covered + (0x1p-30 * (a.last - a.first))) {
                break;
            }
            covered = std::max(covered, s.u1);
        }
        if (covered >= a.last - (0x1p-30 * (a.last - a.first))) {
            const auto start = roundedPointAt(a, a.first);
            const auto onB = nearestOn(b, start, b.first, b.last);
            const AnyOverlapEnd end{start, splinePosition(a, a.first),
                                    splinePosition(b, onB.parameter)};
            result.overlaps.push_back(AnyOverlap{true, end, end});
            return result;
        }
    }
    for (const auto& s : all.stretches) {
        const auto endOf = [&](double u, double v, Point2 point) {
            return AnyOverlapEnd{point, splinePosition(a, withinDomain(a, u)),
                                 splinePosition(b, withinDomain(b, v))};
        };
        result.overlaps.push_back(
            AnyOverlap{false, endOf(s.u0, s.v0, s.p0), endOf(s.u1, s.v1, s.p1)});
    }
    return result;
}

AnyIntersections swapped(AnyIntersections result) {
    for (auto& p : result.points) {
        std::swap(p.onFirst, p.onSecond);
    }
    for (auto& o : result.overlaps) {
        std::swap(o.from.onFirst, o.from.onSecond);
        std::swap(o.to.onFirst, o.to.onSecond);
    }
    return result;
}

// Sorts a swapped result of two splines along the new first input.
void sortAlongFirst(AnyIntersections& result) {
    std::stable_sort(result.points.begin(), result.points.end(),
                     [](const AnyIntersectionPoint& p, const AnyIntersectionPoint& q) {
                         return p.onFirst.parameter < q.onFirst.parameter ||
                                (p.onFirst.parameter == q.onFirst.parameter &&
                                 p.onSecond.parameter < q.onSecond.parameter);
                     });
    for (auto& o : result.overlaps) {
        if (!o.whole && o.from.onFirst.parameter > o.to.onFirst.parameter) {
            std::swap(o.from, o.to);
        }
    }
    std::stable_sort(result.overlaps.begin(), result.overlaps.end(),
                     [](const AnyOverlap& p, const AnyOverlap& q) {
                         return p.from.onFirst.parameter < q.from.onFirst.parameter;
                     });
}

}  // namespace

AnyIntersections intersectWithSpline(const AnyCurve& first, Extension firstExtension,
                                     const AnyCurve& second, Extension secondExtension) {
    const auto* firstSpline = std::get_if<Spline>(&first);
    const auto* secondSpline = std::get_if<Spline>(&second);
    if (firstSpline != nullptr && secondSpline != nullptr) {
        const bool inOrder =
            canonicalBefore(*firstSpline, firstExtension, *secondSpline, secondExtension);
        const auto& p = inOrder ? *firstSpline : *secondSpline;
        const auto& q = inOrder ? *secondSpline : *firstSpline;
        const auto a = checkedSpline(p, 0);
        const auto b = checkedSpline(q, 1);
        auto result = twoSplines(a.value(), inOrder ? firstExtension : secondExtension, b.value(),
                                 inOrder ? secondExtension : firstExtension);
        if (inOrder) {
            return result;
        }
        result = swapped(std::move(result));
        // The whole overlap starts at the start of the new first input.
        for (auto& o : result.overlaps) {
            if (o.whole) {
                const auto start = roundedPointAt(b.value(), b.value().first);
                const auto onOther = nearestOn(a.value(), start, a.value().first, a.value().last);
                const AnyOverlapEnd end{start, splinePosition(b.value(), b.value().first),
                                        splinePosition(a.value(), onOther.parameter)};
                o.from = end;
                o.to = end;
            }
        }
        sortAlongFirst(result);
        return result;
    }
    const bool splineIsFirst = firstSpline != nullptr;
    const auto& splineData = splineIsFirst ? *firstSpline : std::get<Spline>(second);
    const auto& otherData = splineIsFirst ? second : first;
    const auto splineExtension = splineIsFirst ? firstExtension : secondExtension;
    const auto otherExtension = splineIsFirst ? secondExtension : firstExtension;
    const auto spline = checkedSpline(splineData, 0);
    const auto& meaning = spline.value();

    std::optional<CurveMeaning> curve;
    std::optional<EllipseMeaning> ellipse;
    OtherCurve other;
    double otherMagnitude = 0.0;
    if (const auto* e = std::get_if<Ellipse>(&otherData)) {
        ellipse = checkedEllipse(*e, 1).value();
        other = otherOfEllipse(*ellipse, *e, otherExtension);
        otherMagnitude = magnitude(*e).value();
    } else {
        const auto c = std::visit(
            [](const auto& value) -> Curve {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                    return Segment{};
                } else {
                    return value;
                }
            },
            otherData);
        curve = checkedMeaning(c, 1).value();
        other = otherOfCurve(*curve, otherExtension);
        otherMagnitude = curve->magnitude;
    }
    const double delta = bandOf(std::max(meaning.magnitude, otherMagnitude));
    std::optional<Box> rayBox;
    if (!other.straight) {
        rayBox = other.box;
    }
    const auto path = pathOf(meaning, splineExtension, rayBox);
    const Context ctx{path, other, delta, kNearFraction * delta, kSnapFraction * delta};
    auto found = splineWithImplicit(ctx);
    if (splineIsFirst) {
        return splineFirst(found);
    }
    return otherFirst(ctx, std::move(found));
}

}  // namespace solid_space::geom2d::detail

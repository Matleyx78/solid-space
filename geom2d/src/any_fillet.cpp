// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "bernstein.hpp"
#include "ellipse_meaning.hpp"
#include "exact/tower.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/any_tangency.hpp"
#include "solid_space/geom2d/side.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/trigonometry.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <numeric>
#include <optional>
#include <tuple>
#include <variant>

namespace solid_space::geom2d {
namespace {

bool ordinary(const AnyCurve& curve) {
    return curve.index() < 4;
}

Curve asCurve(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> Curve {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                return Segment{};  // Not reached: callers first test ordinary().
            } else {
                return value;
            }
        },
        curve);
}

AnyFillet widen(const Fillet& value) {
    AnyFillet result;
    result.outcome = value.outcome;
    result.center = value.center;
    result.radius = value.radius;
    result.onFirst = {value.onFirst.point,
                      {value.onFirst.position.location, value.onFirst.position.station}};
    result.onSecond = {value.onSecond.point,
                       {value.onSecond.position.location, value.onSecond.position.station}};
    result.keepFirst = value.keepFirst;
    result.keepSecond = value.keepSecond;
    result.semicircle = value.semicircle;
    result.arc = value.arc;
    result.bulge = value.bulge;
    return result;
}

double score(Point2 center, Point2 first, Point2 second) {
    const auto squared = [](Point2 a, Point2 b) {
        const double x = a.x - b.x;
        const double y = a.y - b.y;
        return x * x + y * y;
    };
    return squared(center, first) + squared(center, second);
}

struct Jet {
    Point2 point;
    Point2 tangent;
    AnyPosition position;
};

Point2 add(Point2 a, Point2 b) {
    return {a.x + b.x, a.y + b.y};
}

Point2 subtract(Point2 a, Point2 b) {
    return {a.x - b.x, a.y - b.y};
}

Point2 scale(Point2 a, double value) {
    return {a.x * value, a.y * value};
}

double dot(Point2 a, Point2 b) {
    return (a.x * b.x) + (a.y * b.y);
}

double cross(Point2 a, Point2 b) {
    return (a.x * b.y) - (a.y * b.x);
}

double length(Point2 a) {
    return robust::hypot(a.x, a.y);
}

// The two offset loci are searched by PS4 (solvePaths is its neutral bridge
// in PS8, needed because PS2 and PS4 name their interval points alike).
// Rational charts avoid trigonometric interval bounds. A circle quadrant is
// (1-t^2, 2t)/(1+t^2), 0 <= t <= 1; an ellipse is its affine image.
using detail::BernsteinPolynomial;
using exact::Interval;

Interval interval(double value) {
    return exact::intervalOf(value);
}

Interval enclosing(double lower, double upper) {
    const double middle = std::midpoint(lower, upper);
    return {middle, std::nextafter(std::max(middle - lower, upper - middle),
                                   std::numeric_limits<double>::infinity())};
}

Interval squared(Interval a) {
    const double lo = std::max(0.0, std::fabs(a.centre) - a.radius);
    const double hi = std::fabs(a.centre) + a.radius;
    return enclosing(std::nextafter(lo * lo, 0.0),
                     std::nextafter(hi * hi, std::numeric_limits<double>::infinity()));
}

Interval bound(const BernsteinPolynomial& p, double lo, double hi) {
    if (lo == hi) {
        return detail::valueAt(p, lo);
    }
    const auto range = detail::rangeOn(p, lo, hi);
    return enclosing(range.lower, range.upper);
}

struct OffsetEnclosure {
    detail::PathEnclosure path;
    Interval px;
    Interval py;
    Interval tx;
    Interval ty;
};

// The homogeneous numerator of C' has the same direction as C'. Removing
// known zeros at span ends keeps the unit normal evaluable at stationary
// ends. Dividing by t or 1-t uses the Bernstein identities i/n and (n-i)/n;
// those factors are positive inside the span and do not reverse the tangent.
BernsteinPolynomial removeEndZeros(BernsteinPolynomial p, int startOrder, int endOrder) {
    for (int count = 1; count < startOrder; ++count) {
        std::vector<Interval> coefficients;
        for (std::size_t i = 1; i <= p.degree(); ++i) {
            coefficients.push_back(exact::quotient(interval(static_cast<double>(p.degree())),
                                                   interval(static_cast<double>(i))) *
                                   p.coefficients()[i]);
        }
        p = BernsteinPolynomial(p.lower(), p.upper(), std::move(coefficients));
    }
    for (int count = 1; count < endOrder; ++count) {
        std::vector<Interval> coefficients;
        for (std::size_t i = 0; i < p.degree(); ++i) {
            coefficients.push_back(exact::quotient(interval(static_cast<double>(p.degree())),
                                                   interval(static_cast<double>(p.degree() - i))) *
                                   p.coefficients()[i]);
        }
        p = BernsteinPolynomial(p.lower(), p.upper(), std::move(coefficients));
    }
    return p;
}

// The same polynomial in the Bernstein basis of a wider interval [lower,
// upper] (ADR 0025, point 2 of PS19). Its coefficients are the blossom of
// the polynomial at lower and upper: de Casteljau's algorithm with the
// fractions of the two ends, outside [0, 1]. Interval arithmetic keeps each
// coefficient an enclosure of the exact one.
BernsteinPolynomial extended(const BernsteinPolynomial& p, double lower, double upper) {
    const Interval width = interval(p.upper()) - interval(p.lower());
    const Interval atLower = exact::quotient(interval(lower) - interval(p.lower()), width);
    const Interval atUpper = exact::quotient(interval(upper) - interval(p.lower()), width);
    const std::size_t n = p.degree();
    std::vector<Interval> coefficients;
    coefficients.reserve(n + 1);
    for (std::size_t j = 0; j <= n; ++j) {
        std::vector<Interval> work(p.coefficients().begin(), p.coefficients().end());
        for (std::size_t level = 1; level <= n; ++level) {
            const Interval s = level + j <= n ? atLower : atUpper;
            const Interval complement = interval(1.0) - s;
            for (std::size_t i = 0; i + level <= n; ++i) {
                work[i] = (complement * work[i]) + (s * work[i + 1]);
            }
        }
        coefficients.push_back(work[0]);
    }
    return {lower, upper, std::move(coefficients)};
}

// The polynomials of a piece of curve, as Piece keeps them.
struct PiecePolynomials {
    BernsteinPolynomial x;
    BernsteinPolynomial y;
    BernsteinPolynomial w;
    BernsteinPolynomial vx;
    BernsteinPolynomial vy;
    BernsteinPolynomial hx;
    BernsteinPolynomial hy;
    BernsteinPolynomial dhx;
    BernsteinPolynomial dhy;
};

// How far a piece of a spline or a quarter of an ellipse is evaluable
// beyond each end of its search domain, as a fraction of the domain (ADR
// 0025, "Controprova"). PS4 certifies a crossing at an end of a domain only
// with an isolation box that reaches beyond it (curve_pair.hpp, "The ends of
// the domains"); without it a centre at a knot, at an end of a spline or at
// a vertex of an ellipse divides its cells down to the doubles.
constexpr double kEvaluableBeyond = 1.0 / 64.0;

struct Piece {
    BernsteinPolynomial x;
    BernsteinPolynomial y;
    BernsteinPolynomial w;
    BernsteinPolynomial vx;
    BernsteinPolynomial vy;
    BernsteinPolynomial hx;
    BernsteinPolynomial hy;
    BernsteinPolynomial dhx;
    BernsteinPolynomial dhy;
    // Search limits: infinite only for lines, which are handled analytically
    // against lines and clipped to the other piece's box otherwise.
    double lower;
    double upper;
    bool linear = false;
    int orientation = 1;
    int normalMultiplier = 1;
    std::function<Jet(double, Point2, Point2)> locate;
    std::function<std::pair<detail::ExactPoint, detail::ExactVector>(double)> exactJet;
    // The same polynomials on [lower - kEvaluableBeyond (upper - lower),
    // upper + kEvaluableBeyond (upper - lower)], used only for intervals that
    // leave [lower, upper]: inside it every enclosure is computed as before,
    // bit for bit. hx and hy are widened after their known zeros at the ends
    // are removed, so beyond a stationary end they keep the direction of the
    // last tangent (see "Stationary ends").
    std::shared_ptr<const PiecePolynomials> wide;
    // The velocity vanishes at that end of the piece (a spline whose first
    // control points, or last, are the same point): see "Stationary ends".
    bool stationaryStart = false;
    bool stationaryEnd = false;

    Piece(BernsteinPolynomial px, BernsteinPolynomial py, BernsteinPolynomial weight,
          int startOrder = 1, int endOrder = 1)
        : x(std::move(px)),
          y(std::move(py)),
          w(std::move(weight)),
          vx((detail::derivative(x) * w) - (x * detail::derivative(w))),
          vy((detail::derivative(y) * w) - (y * detail::derivative(w))),
          hx(removeEndZeros(vx, startOrder, endOrder)),
          hy(removeEndZeros(vy, startOrder, endOrder)),
          dhx(detail::derivative(hx)),
          dhy(detail::derivative(hy)),
          lower(x.lower()),
          upper(x.upper()),
          stationaryStart(startOrder > 1),
          stationaryEnd(endOrder > 1) {
        const double reach = (upper - lower) * kEvaluableBeyond;
        const double from = lower - reach;
        const double to = upper + reach;
        wide = std::make_shared<const PiecePolynomials>(PiecePolynomials{
            extended(x, from, to), extended(y, from, to), extended(w, from, to),
            extended(vx, from, to), extended(vy, from, to), extended(hx, from, to),
            extended(hy, from, to), extended(dhx, from, to), extended(dhy, from, to)});
    }

    // Where the polynomials of the piece are valid: [lower, upper], or the
    // wider interval of wide.
    [[nodiscard]] double lowerLimit() const { return wide ? wide->x.lower() : lower; }

    [[nodiscard]] double upperLimit() const { return wide ? wide->x.upper() : upper; }

    [[nodiscard]] OffsetEnclosure enclose(double lo, double hi, int side, double radius) const {
        Interval bx;
        Interval by;
        Interval dx;
        Interval dy;
        Interval nx;
        Interval ny;
        Interval dnx;
        Interval dny;
        if (linear) {
            const Interval t = enclosing(lo, hi);
            dx = x.coefficients()[1] - x.coefficients()[0];
            dy = y.coefficients()[1] - y.coefficients()[0];
            bx = x.coefficients()[0] + (t * dx);
            by = y.coefficients()[0] + (t * dy);
            const Interval speed = exact::squareRoot(squared(dx) + squared(dy));
            nx = -exact::quotient(dy, speed);
            ny = exact::quotient(dx, speed);
        } else {
            const bool beyondDomain = wide && (lo < lower || hi > upper);
            const auto on = [&](BernsteinPolynomial PiecePolynomials::*member,
                                const BernsteinPolynomial& own) {
                return bound(beyondDomain ? (*wide).*member : own, lo, hi);
            };
            const Interval weight = on(&PiecePolynomials::w, w);
            bx = exact::quotient(on(&PiecePolynomials::x, x), weight);
            by = exact::quotient(on(&PiecePolynomials::y, y), weight);
            dx = exact::quotient(on(&PiecePolynomials::vx, vx), squared(weight));
            dy = exact::quotient(on(&PiecePolynomials::vy, vy), squared(weight));
            const Interval ax = on(&PiecePolynomials::hx, hx);
            const Interval ay = on(&PiecePolynomials::hy, hy);
            const Interval dax = on(&PiecePolynomials::dhx, dhx);
            const Interval day = on(&PiecePolynomials::dhy, dhy);
            const Interval speed = exact::squareRoot(squared(ax) + squared(ay));
            nx = -exact::quotient(ay, speed);
            ny = exact::quotient(ax, speed);
            const Interval along = exact::quotient((ax * dax) + (ay * day), squared(speed));
            dnx = -exact::quotient(day - (ay * along), speed);
            dny = exact::quotient(dax - (ax * along), speed);
        }
        const Interval distance =
            interval(static_cast<double>(side * orientation * normalMultiplier) * radius);
        return {{bx + (distance * nx), by + (distance * ny), dx + (distance * dnx),
                 dy + (distance * dny)},
                bx,
                by,
                interval(static_cast<double>(orientation)) * dx,
                interval(static_cast<double>(orientation)) * dy};
    }

    [[nodiscard]] Jet at(double u) const {
        const auto value = enclose(u, u, 1, 0.0);
        Point2 tangent{value.tx.centre, value.ty.centre};
        if (length(tangent) == 0.0) {
            tangent = {bound(hx, u, u).centre, bound(hy, u, u).centre};
        }
        return locate(u, {value.px.centre, value.py.centre}, tangent);
    }

    [[nodiscard]] double signedCurvature(double u) const {
        if (linear) {
            return 0.0;
        }
        const Point2 velocity{bound(hx, u, u).centre, bound(hy, u, u).centre};
        const Point2 acceleration{bound(dhx, u, u).centre, bound(dhy, u, u).centre};
        const double speed = length(velocity);
        const double weight = bound(w, u, u).centre;
        return static_cast<double>(orientation) * weight * weight * cross(velocity, acceleration) /
               (speed * speed * speed);
    }
};

BernsteinPolynomial polynomial(double from, double to, const std::vector<Interval>& values) {
    return {from, to, values};
}

Piece linePiece(detail::PointIntervals from, detail::PointIntervals velocity) {
    Piece piece(polynomial(0.0, 1.0, {from.x, from.x + velocity.x}),
                polynomial(0.0, 1.0, {from.y, from.y + velocity.y}),
                polynomial(0.0, 1.0, {interval(1.0)}));
    piece.linear = true;
    piece.wide = nullptr;  // A line is evaluable everywhere.
    return piece;
}

detail::PointIntervals intervalsOf(const detail::ExactPoint& point) {
    const auto denominator = exact::intervalOf(point.weight);
    // Endpoints and ray velocities of splines are rational (no radical).
    return {exact::quotient(exact::intervalOf(point.rational.x), denominator),
            exact::quotient(exact::intervalOf(point.rational.y), denominator)};
}

Location linearLocation(double u, double first, double last, bool closed) {
    if (u == first || (closed && u == last)) {
        return Location::atStart;
    }
    if (closed) {
        return Location::inside;
    }
    if (u < first) {
        return Location::beforeStart;
    }
    if (u == last) {
        return Location::atEnd;
    }
    return u > last ? Location::afterEnd : Location::inside;
}

Point2 chartDirection(double t, int quarter) {
    Point2 result{1.0 - (t * t), 2.0 * t};
    for (int i = 0; i < quarter; ++i) {
        result = {-result.y, result.x};
    }
    return result;
}

std::vector<Piece> piecesOf(const AnyCurve& curve, int requestedSide, double radius) {
    std::vector<Piece> result;
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        const auto prepared =
            std::make_shared<detail::SplineMeaning>(detail::checkedSpline(*spline, 0).value());
        const auto& meaning = *prepared;
        const auto locate = [first = meaning.first, last = meaning.last, closed = meaning.closed](
                                double u, Point2 point, Point2 tangent) {
            const auto location = linearLocation(u, first, last, closed);
            return Jet{point, tangent, {location, closed && u == last ? first : u}};
        };
        for (std::size_t i = 0; i < meaning.spans.size(); ++i) {
            const auto& span = meaning.spans[i];
            if (span.constant) {
                continue;
            }
            std::vector<Interval> x;
            std::vector<Interval> y;
            std::vector<Interval> w;
            for (const auto& coefficient : span.points) {
                x.push_back(coefficient.x);
                y.push_back(coefficient.y);
                w.push_back(coefficient.w);
            }
            const auto start = detail::firstDerivative(meaning, i, span.start);
            const auto end = detail::firstDerivative(meaning, i, span.end);
            Piece piece(polynomial(span.start, span.end, x), polynomial(span.start, span.end, y),
                        polynomial(span.start, span.end, w), start ? start->order : 1,
                        end ? end->order : 1);
            piece.locate = locate;
            piece.exactJet = [prepared, i](double u) {
                const auto point = detail::exactPointAt(*prepared, u);
                const auto derivative = detail::firstDerivative(*prepared, i, u);
                auto tangent = derivative->value.rational;
                if (u == prepared->spans[i].end && derivative->order % 2 == 0) {
                    tangent.x = -tangent.x;
                    tangent.y = -tangent.y;
                }
                return std::pair{point, tangent};
            };
            Piece opposite = piece;
            opposite.normalMultiplier = -1;
            result.push_back(std::move(opposite));
            result.push_back(std::move(piece));
        }
        if (!meaning.closed) {
            for (const bool atStart : {true, false}) {
                const auto& end = atStart ? meaning.start : meaning.end;
                Piece piece = linePiece(intervalsOf(end.point), intervalsOf(end.velocity));
                piece.lower = atStart ? -std::numeric_limits<double>::infinity() : 0.0;
                piece.upper = atStart ? 0.0 : std::numeric_limits<double>::infinity();
                piece.exactJet = [origin = end.point, velocity = end.velocity](double u) {
                    detail::ExactPoint point;
                    point.weight = origin.weight * velocity.weight;
                    point.rational = {origin.rational.x * velocity.weight +
                                          exact::Dyadic(u) * velocity.rational.x * origin.weight,
                                      origin.rational.y * velocity.weight +
                                          exact::Dyadic(u) * velocity.rational.y * origin.weight};
                    return std::pair{point, velocity.rational};
                };
                piece.locate = [locate, parameter = end.parameter](double u, Point2 point,
                                                                   Point2 tangent) {
                    return locate(parameter + u, point, tangent);
                };
                result.push_back(std::move(piece));
            }
        }
        return result;
    }
    std::optional<detail::CurveMeaning> ordinaryMeaning;
    std::optional<detail::EllipseMeaning> ellipseMeaning;
    if (ordinary(curve)) {
        ordinaryMeaning = detail::meaningOf(asCurve(curve));
        if (const auto* line = std::get_if<detail::LineMeaning>(&ordinaryMeaning->support)) {
            Piece piece = linePiece({interval(line->start.x), interval(line->start.y)},
                                    {interval(line->end.x) - interval(line->start.x),
                                     interval(line->end.y) - interval(line->start.y)});
            piece.lower = -std::numeric_limits<double>::infinity();
            piece.upper = std::numeric_limits<double>::infinity();
            piece.exactJet = [start = line->start, end = line->end](double u) {
                const detail::ExactVector direction{exact::Dyadic(end.x) - exact::Dyadic(start.x),
                                                    exact::Dyadic(end.y) - exact::Dyadic(start.y)};
                detail::ExactPoint point;
                point.rational = {exact::Dyadic(start.x) + exact::Dyadic(u) * direction.x,
                                  exact::Dyadic(start.y) + exact::Dyadic(u) * direction.y};
                return std::pair{point, direction};
            };
            piece.locate = [](double u, Point2 point, Point2 tangent) {
                return Jet{
                    point, tangent, {linearLocation(u, 0.0, 1.0, false), u * length(tangent)}};
            };
            result.push_back(std::move(piece));
            return result;
        }
    } else {
        ellipseMeaning = detail::checkedEllipse(std::get<Ellipse>(curve), 0).value();
    }
    Interval cx;
    Interval cy;
    Interval ax;
    Interval ay;
    Interval bx;
    Interval by;
    detail::ArcMeaning arc;
    int orientation = 1;
    if (ellipseMeaning) {
        const auto& support = ellipseMeaning->support;
        cx = exact::intervalOf(support.center.x);
        cy = exact::intervalOf(support.center.y);
        ax = exact::intervalOf(support.major.x);
        ay = exact::intervalOf(support.major.y);
        bx = exact::intervalOf(support.minor.x);
        by = exact::intervalOf(support.minor.y);
        arc = ellipseMeaning->unitArc;
    } else {
        arc = std::get<detail::ArcMeaning>(ordinaryMeaning->support);
        const auto& support = arc.circle;
        const Interval weight = exact::intervalOf(support.weight);
        cx = exact::quotient(exact::intervalOf(support.centerX), weight);
        cy = exact::quotient(exact::intervalOf(support.centerY), weight);
        ax = exact::quotient(exact::squareRoot(exact::intervalOf(support.radiusSquared)), weight);
        by = ax;
        orientation = arc.turn == detail::Turn::clockwise ? -1 : 1;
    }
    bool enclosingCircle = false;
    if (ordinaryMeaning || std::get<Ellipse>(curve).ratio == 1.0) {
        const exact::Dyadic r(radius);
        robust::Sign comparison = robust::Sign::zero;
        if (ordinaryMeaning) {
            const auto& support = arc.circle;
            comparison = ((r * r * support.weight * support.weight) - support.radiusSquared).sign();
        } else {
            const auto& major = ellipseMeaning->support.major;
            comparison = ((r * r) - (major.x * major.x) - (major.y * major.y)).sign();
        }
        const bool inward = requestedSide == orientation;
        if (inward && comparison != robust::Sign::negative) {
            // Radius R would coincide with the carrying circle; r > R
            // encloses it and is on the outside, as TangentCircle says.
            return result;
        }
        enclosingCircle = !inward && comparison == robust::Sign::positive;
    }
    for (int quarter = 0; quarter < 4; ++quarter) {
        const std::array<double, 3> w{1.0, 1.0, 2.0};
        std::array<Point2, 3> direction{Point2{1.0, 0.0}, Point2{1.0, 1.0}, Point2{0.0, 2.0}};
        for (auto& d : direction) {
            for (int i = 0; i < quarter; ++i) {
                d = {-d.y, d.x};
            }
        }
        std::vector<Interval> x;
        std::vector<Interval> y;
        std::vector<Interval> weights;
        for (std::size_t i = 0; i < w.size(); ++i) {
            x.push_back((cx * interval(w.at(i))) + (ax * interval(direction.at(i).x)) +
                        (bx * interval(direction.at(i).y)));
            y.push_back((cy * interval(w.at(i))) + (ay * interval(direction.at(i).x)) +
                        (by * interval(direction.at(i).y)));
            weights.push_back(interval(w.at(i)));
        }
        Piece piece(polynomial(0.0, 1.0, x), polynomial(0.0, 1.0, y),
                    polynomial(0.0, 1.0, weights));
        const auto exactChartDirection = [quarter](double u) {
            const exact::Dyadic t(u);
            detail::ExactVector chartVector{exact::Dyadic(1.0) - t * t, exact::Dyadic(2.0) * t};
            for (int i = 0; i < quarter; ++i) {
                chartVector = {-chartVector.y, chartVector.x};
            }
            return chartVector;
        };
        if (ellipseMeaning) {
            piece.exactJet = [support = ellipseMeaning->support, exactChartDirection](double u) {
                const auto chartVector = exactChartDirection(u);
                detail::ExactPoint point;
                const exact::Dyadic t(u);
                point.weight = exact::Dyadic(1.0) + t * t;
                point.rational = {
                    support.center.x * point.weight + support.major.x * chartVector.x +
                        support.minor.x * chartVector.y,
                    support.center.y * point.weight + support.major.y * chartVector.x +
                        support.minor.y * chartVector.y};
                const detail::ExactVector tangent{
                    -support.major.x * chartVector.y + support.minor.x * chartVector.x,
                    -support.major.y * chartVector.y + support.minor.y * chartVector.x};
                return std::pair{point, tangent};
            };
        } else {
            piece.exactJet = [support = arc.circle, exactChartDirection](double u) {
                const auto chartVector = exactChartDirection(u);
                const exact::Dyadic t(u);
                const auto denominator = exact::Dyadic(1.0) + t * t;
                detail::ExactPoint point;
                point.weight = support.weight * denominator;
                point.rational = {support.centerX * denominator, support.centerY * denominator};
                point.radical = chartVector;
                point.radicand = support.radiusSquared;
                return std::pair{point, detail::ExactVector{-chartVector.y, chartVector.x}};
            };
        }
        piece.orientation = orientation;
        piece.locate = [arc, quarter, ellipse = ellipseMeaning.has_value(), orientation,
                        radius = ax.centre](double u, Point2 point, Point2 tangent) {
            const Point2 directionAt = chartDirection(u, quarter);
            const auto exactDirection = detail::exactVector(directionAt);
            const Location location = detail::locateDirection(arc, exactDirection);
            double parameter = detail::turnParameter(directionAt);
            if (!ellipse) {
                const double start =
                    robust::atan2(arc.startDirection.y.toDouble(), arc.startDirection.x.toDouble());
                parameter = detail::reducedParameter(static_cast<double>(orientation) *
                                                     (parameter - start)) *
                            radius;
            }
            return Jet{point, tangent, {location, parameter}};
        };
        if (enclosingCircle) {
            Piece enclosing = piece;
            enclosing.normalMultiplier = -1;
            result.push_back(std::move(enclosing));
        } else if (ellipseMeaning && std::get<Ellipse>(curve).ratio != 1.0) {
            Piece opposite = piece;
            opposite.normalMultiplier = -1;
            result.push_back(std::move(opposite));
        }
        result.push_back(std::move(piece));
    }
    return result;
}

int signOf(double value) {
    if (value > 0.0) {
        return 1;
    }
    return value < 0.0 ? -1 : 0;
}

Point2 roundedVector(const detail::ExactPoint& vector) {
    return detail::nearestPoint(vector);
}

detail::ExactVector exactDifference(Point2 a, Point2 b) {
    const auto first = detail::exactVector(a);
    const auto second = detail::exactVector(b);
    return {first.x - second.x, first.y - second.y};
}

// A clamped nonrational spline with collinear, ordered control points has
// exactly the directed segment as its image (positive B-spline bases are
// variation diminishing). Its speed may vanish at an end. The local nearest
// point does not depend on that speed: use the same geometric curve with a
// regular parameter for PS7, and retain the original parameter for output.
std::optional<Segment> straightImage(const Spline& spline) {
    if (!spline.weights.empty()) {
        return std::nullopt;
    }
    const auto meaning = detail::checkedSpline(spline, 0).value();
    if (!meaning.clampedStart || !meaning.clampedEnd || meaning.closed) {
        return std::nullopt;
    }
    const Segment image{meaning.start.rounded, meaning.end.rounded};
    const auto direction = exactDifference(image.end, image.start);
    Point2 previous = image.start;
    for (std::size_t i = meaning.firstUsed; i <= meaning.lastUsed; ++i) {
        const Point2 point = spline.controlPoints[i];
        if (detail::crossSign(direction, exactDifference(point, image.start)) !=
                robust::Sign::zero ||
            detail::dotSign(direction, exactDifference(point, previous)) ==
                robust::Sign::negative) {
            return std::nullopt;
        }
        previous = point;
    }
    return image;
}

Spline regularLine(const Segment& line) {
    return Spline{1, {0.0, 0.0, 1.0, 1.0}, {line.start, line.end}, {}};
}

int shownSide(const AnyCurve& curve, Point2 pick, double delta) {
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        const auto meaning = detail::checkedEllipse(*ellipse, 0).value();
        const auto sign = detail::ellipseSign(meaning.support, detail::exactPoint(pick));
        if (sign == robust::Sign::negative) {
            return 1;
        }
        return sign == robust::Sign::positive ? -1 : 0;
    }
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        if (const auto line = straightImage(*spline)) {
            const auto foot = nearest(regularLine(*line), pick).value();
            if (foot.distance <= delta) {
                return 0;
            }
            const Point2 tangent = subtract(line->end, line->start);
            const double value = cross(tangent, subtract(pick, foot.point));
            return std::fabs(value) <= delta * length(tangent) ? 0 : signOf(value);
        }
        const auto foot = nearest(*spline, pick).value();
        if (foot.distance <= delta) {
            return 0;
        }
        const auto meaning = detail::checkedSpline(*spline, 0).value();
        const Point2 displacement = subtract(pick, foot.point);
        const auto sideAt = [&](Point2 tangent) {
            const double value = cross(tangent, displacement);
            return std::fabs(value) <= delta * length(tangent) ? 0 : signOf(value);
        };
        for (const auto& corner : detail::corners(meaning)) {
            if (length(subtract(foot.point, corner.point)) <= delta) {
                const int before = sideAt(roundedVector(corner.arriving));
                const int after = sideAt(roundedVector(corner.leaving));
                return before == after ? before : 0;
            }
        }
        if (foot.position.location == Location::atStart) {
            const int leaving = sideAt(roundedVector(meaning.start.velocity));
            if (meaning.closed) {
                const int arriving = sideAt(roundedVector(meaning.end.velocity));
                return arriving == leaving ? leaving : 0;
            }
            return leaving;
        }
        if (foot.position.location == Location::atEnd) {
            return sideAt(roundedVector(meaning.end.velocity));
        }
        const double u = foot.position.parameter;
        const auto tangent = detail::firstDerivative(
            meaning, detail::spanAt(meaning, u, detail::SpanSide::after), u);
        return tangent ? sideAt(roundedVector(tangent->value)) : 0;
    }
    const auto answer = side(asCurve(curve), pick).value();
    if (answer == Side::left) {
        return 1;
    }
    return answer == Side::right ? -1 : 0;
}

struct Candidate {
    Jet onFirst;
    Jet onSecond;
    Point2 center;
    double firstCurvature = 0.0;
    double secondCurvature = 0.0;
    double firstInternal = 0.0;
    double secondInternal = 0.0;
};

bool accepts(const Piece& piece, double u) {
    return u >= piece.lower && u <= piece.upper;
}

Point2 offsetAt(const Piece& piece, double u, int side, double radius) {
    const auto value = piece.enclose(u, u, side, radius).path;
    return {value.x.centre, value.y.centre};
}

Candidate candidateFromParameters(const Piece& first, const Piece& second, int firstSide,
                                  int secondSide, double radius, double u, double v) {
    return {
        first.at(u),
        second.at(v),
        scale(add(offsetAt(first, u, firstSide, radius), offsetAt(second, v, secondSide, radius)),
              0.5),
        first.signedCurvature(u),
        second.signedCurvature(v),
        u,
        v};
}

Candidate candidateAt(const Piece& first, const Piece& second, int firstSide, int secondSide,
                      double radius, double u, double v) {
    // Refine only inside a box returned by PS4; Newton never enumerates roots.
    for (int iteration = 0; iteration < 8; ++iteration) {
        const auto a = first.enclose(u, u, firstSide, radius).path;
        const auto b = second.enclose(v, v, secondSide, radius).path;
        const Point2 difference{a.x.centre - b.x.centre, a.y.centre - b.y.centre};
        const Point2 du{a.dx.centre, a.dy.centre};
        const Point2 dv{-b.dx.centre, -b.dy.centre};
        const double determinant = cross(du, dv);
        if (determinant == 0.0) {
            break;
        }
        const double nextU = u - (cross(difference, dv) / determinant);
        const double nextV = v - (cross(du, difference) / determinant);
        if (!accepts(first, nextU) || !accepts(second, nextV) || !std::isfinite(nextU) ||
            !std::isfinite(nextV) || (nextU == u && nextV == v)) {
            break;
        }
        u = nextU;
        v = nextV;
    }
    return candidateFromParameters(first, second, firstSide, secondSide, radius, u, v);
}

bool circleIsOnSide(const Jet& contact, Point2 center, double curvature, int requestedSide,
                    double radius, double delta) {
    const double radialCross = cross(contact.tangent, subtract(center, contact.point));
    const int centerSide = signOf(radialCross);
    if (centerSide == 0) {
        return false;
    }
    const double local = 1.0 - (static_cast<double>(centerSide) * curvature * radius);
    const double curvatureBand = delta / std::max(radius, 1.0);
    const int circleSide = local < -curvatureBand ? -centerSide : centerSide;
    return circleSide == requestedSide;
}

// The two offset normals describe circles on opposite local sides unless
// the curvature reverses which side of the contact the circle occupies.
// Exclude only a side that is wrong throughout the whole parameter interval.
bool offsetCanLieOnSide(const Piece& piece, int side, double radius, double lo, double hi,
                        double delta) {
    if (piece.linear) {
        return piece.normalMultiplier > 0;
    }
    const auto hx = bound(piece.hx, lo, hi);
    const auto hy = bound(piece.hy, lo, hi);
    const auto speedSquared = squared(hx) + squared(hy);
    const auto speed = exact::squareRoot(speedSquared);
    const auto curvature =
        interval(static_cast<double>(piece.orientation)) * squared(bound(piece.w, lo, hi)) *
        exact::quotient(hx * bound(piece.dhy, lo, hi) - hy * bound(piece.dhx, lo, hi),
                        speedSquared * speed);
    const auto distance = interval(static_cast<double>(side * piece.normalMultiplier) * radius);
    const auto local = interval(1.0) - distance * curvature;
    const auto sign = exact::certainSign(local + interval(delta / std::max(radius, 1.0)));
    return !sign || (*sign == robust::Sign::positive) == (piece.normalMultiplier > 0);
}

std::pair<double, double> clipped(const Piece& line, const Piece& other, double radius) {
    const auto base = line.at(0.0);
    const Interval x = bound(other.x, other.lower, other.upper);
    const Interval y = bound(other.y, other.lower, other.upper);
    const Interval w = bound(other.w, other.lower, other.upper);
    const Interval px = exact::quotient(x, w) - interval(base.point.x);
    const Interval py = exact::quotient(y, w) - interval(base.point.y);
    const Interval projection =
        exact::quotient((px * interval(base.tangent.x)) + (py * interval(base.tangent.y)),
                        interval(dot(base.tangent, base.tangent)));
    // A centre is radius from the other piece; projection onto the line
    // changes by at most radius/|direction|. The line's own normal is orthogonal.
    // That bound is reached: a straight piece perpendicular to the line puts
    // every centre exactly at an end of the tract, where PS4 cannot certify
    // it and divides its cells down to the doubles (ADR 0025, point 1). An
    // eighth of the radius more keeps every centre inside the tract. The
    // ends of a ray of a spline stay its true ends: there the tract is
    // evaluable beyond them instead (offsetPath).
    const double margin = (radius + (radius / 8.0)) / length(base.tangent);
    return {std::max(line.lower, projection.centre - projection.radius - margin),
            std::min(line.upper, projection.centre + projection.radius + margin)};
}

// A finite derivative envelope requires a nonzero hodograph. Divide a
// regular span until one component excludes zero, instead of passing an
// artificial infinite envelope to PS4. The boundaries remain search breaks.
void regularBreaks(const Piece& piece, double lo, double hi, std::vector<double>& breaks) {
    std::vector<std::pair<double, double>> pending{{lo, hi}};
    while (!pending.empty()) {
        const auto [lower, upper] = pending.back();
        pending.pop_back();
        const auto x = bound(piece.hx, lower, upper);
        const auto y = bound(piece.hy, lower, upper);
        if (std::fabs(x.centre) > x.radius || std::fabs(y.centre) > y.radius) {
            continue;
        }
        const double middle = std::midpoint(lower, upper);
        if (middle == lower || middle == upper) {
            continue;
        }
        breaks.push_back(middle);
        pending.emplace_back(middle, upper);
        pending.emplace_back(lower, middle);
    }
    std::ranges::sort(breaks);
}

// The locus of the centres on one side of a piece, searched on [lo, hi].
// Beyond it the locus stays evaluable (PairCurve::lowerLimit and
// upperLimit): a line everywhere, so a fraction of the tract on each side;
// a piece of a spline or a quarter of an ellipse on its wider polynomials.
detail::PathCurve offsetPath(const Piece& piece, double lo, double hi, int side, double radius) {
    detail::PathCurve path;
    path.start = lo;
    path.end = hi;
    if (piece.linear) {
        const double reach = (hi - lo) * kEvaluableBeyond;
        path.lowerLimit = lo - reach;
        path.upperLimit = hi + reach;
    } else {
        path.lowerLimit = std::min(lo, piece.lowerLimit());
        path.upperLimit = std::max(hi, piece.upperLimit());
    }
    if (!piece.linear) {
        regularBreaks(piece, lo, hi, path.breaks);
    }
    const auto evaluate = [&piece, side, radius](double u) {
        return piece.enclose(u, u, side, radius).path;
    };
    path.evaluate = evaluate;
    path.enclose = [&piece, side, radius, evaluate](double a, double b) {
        auto result = piece.enclose(a, b, side, radius).path;
        // x/w loses the correlation of numerator and weight after a large
        // translation. The mean-value enclosure retains it through C', and
        // prevents a small curve far from the origin from spanning the scene.
        const double middle = std::midpoint(a, b);
        const auto anchor = evaluate(middle);
        const auto distance = enclosing(a - middle, b - middle);
        const auto x = anchor.x + (distance * result.dx);
        const auto y = anchor.y + (distance * result.dy);
        if (x.radius < result.x.radius) {
            result.x = x;
        }
        if (y.radius < result.y.radius) {
            result.y = y;
        }
        return result;
    };
    return path;
}

struct Candidates {
    std::vector<Candidate> values;
    bool infinitelyMany = false;
};

double upperMagnitude(Interval value) {
    return std::fabs(value.centre) + value.radius;
}

using OffsetDifference = std::function<std::optional<detail::PointIntervals>(double, double)>;

// Subtract the exact offset anchors before rounding. Rounding each point
// first loses the small separation of almost parallel curves. Each offset
// uses at most two square roots, so the pair fits the existing exact tower.
std::optional<detail::PointIntervals> exactOffsetDifference(const Piece& first, const Piece& second,
                                                            int firstSide, int secondSide,
                                                            double radius, double u, double v) {
    if (!first.exactJet || !second.exactJet) {
        return std::nullopt;
    }

    struct ExactOffset {
        exact::TowerNumber x;
        exact::TowerNumber y;
        exact::Dyadic weight;
    };

    exact::Tower tower;
    const auto offset = [&tower, radius](const Piece& piece, double t,
                                         int side) -> std::optional<ExactOffset> {
        const auto [point, tangent] = piece.exactJet(t);
        const auto squaredSpeed = tangent.x * tangent.x + tangent.y * tangent.y;
        if (squaredSpeed.isZero()) {
            return std::nullopt;
        }
        const auto pointRoot = tower.squareRoot(exact::TowerNumber(point.radicand));
        const auto normalRoot = tower.squareRoot(exact::TowerNumber(squaredSpeed));
        if (!pointRoot || !normalRoot) {
            return std::nullopt;
        }
        const auto distance = exact::Dyadic(
            static_cast<double>(side * piece.orientation * piece.normalMultiplier) * radius);
        const auto common = distance * point.weight;
        return ExactOffset{
            (exact::TowerNumber(point.rational.x) + *pointRoot * point.radical.x) * squaredSpeed -
                *normalRoot * (common * tangent.y),
            (exact::TowerNumber(point.rational.y) + *pointRoot * point.radical.y) * squaredSpeed +
                *normalRoot * (common * tangent.x),
            point.weight * squaredSpeed};
    };
    const auto a = offset(first, u, firstSide);
    const auto b = offset(second, v, secondSide);
    if (!a || !b) {
        return std::nullopt;
    }
    const auto weight = a->weight * b->weight;
    const auto rounded = [&tower, &weight](const exact::TowerNumber& numerator) {
        const double value = tower.quotientToDouble(numerator, weight);
        // Tower rounding promises two ulp, including cancellation. The
        // radius covers those ulp and underflow, with outward rounding.
        return Interval{
            value, std::nextafter(8.0 * std::numeric_limits<double>::epsilon() * std::fabs(value) +
                                      8.0 * std::numeric_limits<double>::denorm_min(),
                                  std::numeric_limits<double>::infinity())};
    };
    return detail::PointIntervals{rounded(a->x * b->weight - b->x * a->weight),
                                  rounded(a->y * b->weight - b->y * a->weight)};
}

// Taylor coefficients are derivatives divided by factorials. Order eight is
// only an enclosure accelerator: an inconclusive test still subdivides or
// goes to PS4. It does not impose a depth limit or change delta.
constexpr std::size_t kGraphOrder = 8;
using Series = std::array<Interval, kGraphOrder + 1>;

bool zeroCoefficient(Interval value) {
    return value.centre == 0.0 && value.radius == 0.0;
}

Series seriesProduct(const Series& a, const Series& b, std::size_t order = kGraphOrder) {
    Series result{};
    std::size_t firstA = 0;
    std::size_t firstB = 0;
    while (firstA <= order && zeroCoefficient(a.at(firstA))) {
        ++firstA;
    }
    while (firstB <= order && zeroCoefficient(b.at(firstB))) {
        ++firstB;
    }
    if (firstA > order || firstB > order) {
        return result;
    }
    std::size_t lastA = order;
    std::size_t lastB = order;
    while (lastA > firstA && zeroCoefficient(a.at(lastA))) {
        --lastA;
    }
    while (lastB > firstB && zeroCoefficient(b.at(lastB))) {
        --lastB;
    }
    // Formal inverse powers have many exact leading zeros. Omitting those
    // products preserves the enclosure and avoids most of the series work.
    for (std::size_t i = firstA + firstB; i <= std::min(order, lastA + lastB); ++i) {
        const auto from = std::max(firstA, i > lastB ? i - lastB : 0);
        const auto to = std::min(lastA, i - firstB);
        for (std::size_t j = from; j <= to; ++j) {
            result.at(i) = result.at(i) + a.at(j) * b.at(i - j);
        }
    }
    return result;
}

Series seriesQuotient(const Series& a, const Series& b) {
    Series result{};
    for (std::size_t i = 0; i <= kGraphOrder; ++i) {
        auto value = a.at(i);
        for (std::size_t j = 1; j <= i; ++j) {
            if (!zeroCoefficient(b.at(j))) {
                value = value - b.at(j) * result.at(i - j);
            }
        }
        result.at(i) = exact::quotient(value, b.at(0));
    }
    return result;
}

std::vector<BernsteinPolynomial> polynomialDerivatives(BernsteinPolynomial p) {
    std::vector<BernsteinPolynomial> result;
    double factorial = 1.0;
    for (std::size_t i = 0; i <= kGraphOrder; ++i) {
        result.push_back(exact::quotient(interval(1.0), interval(factorial)) * p);
        if (p.degree() == 0) {
            break;
        }
        p = detail::derivative(p);
        factorial *= static_cast<double>(i + 1);
    }
    return result;
}

struct GraphPolynomials {
    std::vector<BernsteinPolynomial> x;
    std::vector<BernsteinPolynomial> y;
    std::vector<BernsteinPolynomial> w;
    std::vector<BernsteinPolynomial> hx;
    std::vector<BernsteinPolynomial> hy;

    explicit GraphPolynomials(const Piece& piece)
        : x(polynomialDerivatives(piece.x)),
          y(polynomialDerivatives(piece.y)),
          w(polynomialDerivatives(piece.w)),
          hx(polynomialDerivatives(piece.hx)),
          hy(polynomialDerivatives(piece.hy)) {}
};

Series polynomialSeries(const std::vector<BernsteinPolynomial>& derivatives, double lo, double hi) {
    Series result{};
    for (std::size_t i = 0; i < derivatives.size(); ++i) {
        result.at(i) = bound(derivatives.at(i), lo, hi);
    }
    return result;
}

// The formal inverse of x(t)-x(0), composed with y(t)-y(0), gives the
// derivatives of the graph y(x). Applying the same algebra to derivative
// enclosures gives bounds on those derivatives everywhere in the cell.
Series graphSeries(const Piece& piece, const GraphPolynomials& polynomials, double lo, double hi,
                   int side, double radius, Interval ex, Interval ey) {
    if (piece.linear) {
        // Rays may be evaluated outside the polynomial's [0,1] chart.
        // Their offsets have the same constant slope as the carrying line.
        const auto dx = piece.x.coefficients()[1] - piece.x.coefficients()[0];
        const auto dy = piece.y.coefficients()[1] - piece.y.coefficients()[0];
        Series result{};
        result[1] = exact::quotient(ex * dy - ey * dx, ex * dx + ey * dy);
        return result;
    }
    const auto weight = polynomialSeries(polynomials.w, lo, hi);
    auto x = seriesQuotient(polynomialSeries(polynomials.x, lo, hi), weight);
    auto y = seriesQuotient(polynomialSeries(polynomials.y, lo, hi), weight);
    const auto hx = polynomialSeries(polynomials.hx, lo, hi);
    const auto hy = polynomialSeries(polynomials.hy, lo, hi);
    auto speedSquared = seriesProduct(hx, hx);
    const auto yy = seriesProduct(hy, hy);
    for (std::size_t i = 0; i <= kGraphOrder; ++i) {
        speedSquared.at(i) = speedSquared.at(i) + yy.at(i);
    }
    speedSquared.at(0) = squared(hx.at(0)) + squared(hy.at(0));
    Series speed{};
    speed.at(0) = exact::squareRoot(speedSquared.at(0));
    for (std::size_t i = 1; i <= kGraphOrder; ++i) {
        auto value = speedSquared.at(i);
        for (std::size_t j = 1; j < i; ++j) {
            value = value - speed.at(j) * speed.at(i - j);
        }
        speed.at(i) = exact::quotient(value, interval(2.0) * speed.at(0));
    }
    const auto nx = seriesQuotient(hy, speed);
    const auto ny = seriesQuotient(hx, speed);
    const auto distance =
        interval(static_cast<double>(side * piece.orientation * piece.normalMultiplier) * radius);
    Series along{};
    Series across{};
    for (std::size_t i = 1; i <= kGraphOrder; ++i) {
        x.at(i) = x.at(i) - distance * nx.at(i);
        y.at(i) = y.at(i) + distance * ny.at(i);
        along.at(i) = ex * x.at(i) + ey * y.at(i);
        across.at(i) = ex * y.at(i) - ey * x.at(i);
    }
    Series inverse{};
    inverse.at(1) = exact::quotient(interval(1.0), along.at(1));
    for (std::size_t n = 2; n <= kGraphOrder; ++n) {
        auto power = inverse;
        Interval composed{};
        for (std::size_t i = 2; i <= n; ++i) {
            power = seriesProduct(power, inverse, n);
            composed = composed + along.at(i) * power.at(n);
        }
        inverse.at(n) = -exact::quotient(composed, along.at(1));
    }
    Series result{};
    auto power = inverse;
    for (std::size_t i = 1; i <= kGraphOrder; ++i) {
        for (std::size_t n = i; n <= kGraphOrder; ++n) {
            result.at(n) = result.at(n) + across.at(i) * power.at(n);
        }
        power = seriesProduct(power, inverse);
    }
    return result;
}

enum class GraphDecision : std::uint8_t { unknown, separated, transverse };

// Certify the gap on the ENTIRE common projection, rather than only testing
// whether a small neighborhood of an anchor fits inside the band. The
// constant term is subtracted exactly; subtracting the Taylor coefficients
// before evaluating retains the correlation of two almost identical graphs.
// Taylor's theorem bounds the order-eight remainder independently for each
// graph. A nonzero gap excludes every root in the cell. A nonzero derivative
// permits a bracketed search without looking for a near stretch.
GraphDecision offsetGraphDecision(const Piece& firstPiece, const Piece& secondPiece, int firstSide,
                                  int secondSide, double radius, const detail::PathCurve& first,
                                  const detail::PathCurve& second, const detail::PathBox& box,
                                  const OffsetDifference& refine,
                                  std::optional<GraphPolynomials>& firstSeries,
                                  std::optional<GraphPolynomials>& secondSeries) {
    const double u = std::midpoint(box.firstLower, box.firstUpper);
    const auto a = first.evaluate(u);
    const double component = std::max(std::fabs(a.dx.centre), std::fabs(a.dy.centre));
    if (!std::isfinite(component) || component == 0.0) {
        return GraphDecision::unknown;
    }
    const auto ex = interval(a.dx.centre / component);
    const auto ey = interval(a.dy.centre / component);
    const auto along = [ex, ey](const detail::PathEnclosure& p) {
        return ex * p.x + ey * p.y;
    };
    const auto velocity = [ex, ey](const detail::PathEnclosure& p) {
        return ex * p.dx + ey * p.dy;
    };
    const auto aa = first.enclose(box.firstLower, box.firstUpper);
    const auto bb = second.enclose(box.secondLower, box.secondUpper);
    if (!exact::certainSign(velocity(aa)) || !exact::certainSign(velocity(bb))) {
        return GraphDecision::unknown;
    }
    const auto extentA = along(aa);
    const auto extentB = along(bb);
    const double lower =
        std::nextafter(std::max(extentA.centre - extentA.radius, extentB.centre - extentB.radius),
                       -std::numeric_limits<double>::infinity());
    const double upper =
        std::nextafter(std::min(extentA.centre + extentA.radius, extentB.centre + extentB.radius),
                       std::numeric_limits<double>::infinity());
    if (lower > upper) {
        return GraphDecision::separated;
    }
    double v = std::midpoint(box.secondLower, box.secondUpper);
    for (int iteration = 0; iteration < 12; ++iteration) {
        const auto b = second.evaluate(v);
        const double next = std::clamp(v + (along(a).centre - along(b).centre) / velocity(b).centre,
                                       box.secondLower, box.secondUpper);
        if (!std::isfinite(next) || next == v) {
            break;
        }
        v = next;
    }
    const auto b = second.evaluate(v);
    const auto separation = detail::PointIntervals{a.x - b.x, a.y - b.y};
    const auto projectAlong = [ex, ey](const detail::PointIntervals& p) {
        return ex * p.x + ey * p.y;
    };
    const auto projectAcross = [ex, ey](const detail::PointIntervals& p) {
        return ex * p.y - ey * p.x;
    };
    const auto s = enclosing(lower, upper) - along(a);
    const auto slope = [ex, ey, &velocity](const detail::PathEnclosure& p) {
        return exact::quotient(ex * p.dy - ey * p.dx, velocity(p));
    };
    const auto quickGap = projectAcross(separation) - slope(bb) * projectAlong(separation) +
                          (slope(aa) - slope(bb)) * s;
    if (exact::certainSign(quickGap)) {
        return GraphDecision::separated;
    }
    if (exact::certainSign(slope(aa) - slope(bb))) {
        return GraphDecision::transverse;
    }
    if (!firstSeries) {
        firstSeries.emplace(firstPiece);
    }
    if (!secondSeries) {
        secondSeries.emplace(secondPiece);
    }
    const auto ac = graphSeries(firstPiece, *firstSeries, u, u, firstSide, radius, ex, ey);
    const auto bc = graphSeries(secondPiece, *secondSeries, v, v, secondSide, radius, ex, ey);
    const auto ar = graphSeries(firstPiece, *firstSeries, box.firstLower, box.firstUpper, firstSide,
                                radius, ex, ey);
    const auto br = graphSeries(secondPiece, *secondSeries, box.secondLower, box.secondUpper,
                                secondSide, radius, ex, ey);
    const auto classify = [&](const detail::PointIntervals& anchorSeparation) {
        const auto alongGap = projectAlong(anchorSeparation);
        const auto t = s + alongGap;
        Series powersS{};
        Series powersT{};
        Series differences{};
        powersS.at(0) = interval(1.0);
        powersT.at(0) = interval(1.0);
        for (std::size_t i = 1; i <= kGraphOrder; ++i) {
            powersS.at(i) = powersS.at(i - 1) * s;
            powersT.at(i) = powersT.at(i - 1) * t;
            // t^i-s^i without subtracting two nearly equal intervals.
            differences.at(i) = differences.at(i - 1) * t + powersS.at(i - 1) * alongGap;
        }
        auto gap = projectAcross(anchorSeparation);
        Interval derivative{};
        for (std::size_t i = 1; i < kGraphOrder; ++i) {
            gap = gap + (ac.at(i) - bc.at(i)) * powersS.at(i) - bc.at(i) * differences.at(i);
            const auto derivativeTerm =
                (ac.at(i) - bc.at(i)) * powersS.at(i - 1) - bc.at(i) * differences.at(i - 1);
            derivative = derivative + interval(static_cast<double>(i)) * derivativeTerm;
        }
        gap = gap + ar.at(kGraphOrder) * powersS.at(kGraphOrder) -
              br.at(kGraphOrder) * powersT.at(kGraphOrder);
        derivative = derivative + interval(static_cast<double>(kGraphOrder)) *
                                      (ar.at(kGraphOrder) * powersS.at(kGraphOrder - 1) -
                                       br.at(kGraphOrder) * powersT.at(kGraphOrder - 1));
        if (exact::certainSign(gap)) {
            return GraphDecision::separated;
        }
        return exact::certainSign(derivative) ? GraphDecision::transverse : GraphDecision::unknown;
    };
    const auto decision = classify(separation);
    if (decision != GraphDecision::unknown) {
        return decision;
    }
    // If even point anchors leave the Taylor remainder inconclusive, exact
    // subtraction is unlikely to help. This trial only chooses whether to
    // refine: its result is never used as a geometric certificate.
    if (classify({interval(separation.x.centre), interval(separation.y.centre)}) ==
        GraphDecision::unknown) {
        return GraphDecision::unknown;
    }
    // Exact anchor subtraction is needed only when independently rounded
    // anchors cannot decide the graph test. Reuse the derivative series.
    if (const auto exactSeparation = refine(u, v)) {
        return classify(*exactSeparation);
    }
    return GraphDecision::unknown;
}

// A transverse certificate makes both projections invertible and the gap
// strictly monotone. Solve that one-dimensional problem inside the cell;
// neither a failed Newton proposal nor an empty cell is work for PS4.
std::optional<std::pair<double, double>> transverseOffsetRoot(const detail::PathCurve& first,
                                                              const detail::PathCurve& second,
                                                              const detail::PathBox& box,
                                                              const OffsetDifference& refine) {
    const auto anchor = first.evaluate(std::midpoint(box.firstLower, box.firstUpper));
    const double component = std::max(std::fabs(anchor.dx.centre), std::fabs(anchor.dy.centre));
    const auto ex = interval(anchor.dx.centre / component);
    const auto ey = interval(anchor.dy.centre / component);
    const auto along = [ex, ey](const detail::PointIntervals& p) {
        return ex * p.x + ey * p.y;
    };
    const auto velocity = [ex, ey](const detail::PathEnclosure& p) {
        return ex * p.dx + ey * p.dy;
    };
    const auto difference = [&](double u, double v) {
        const auto a = first.evaluate(u);
        const auto b = second.evaluate(v);
        return detail::PointIntervals{a.x - b.x, a.y - b.y};
    };
    const auto preciseDifference = [&](double u, double v) {
        const auto exact = refine(u, v);
        return exact ? *exact : difference(u, v);
    };

    struct Projection {
        double parameter;
        double lower;
        double upper;
    };

    // residual is target minus projection. Interval Newton contracts a
    // bracket with the mean-value theorem; bisection guarantees progress.
    const auto invert = [&](const detail::PathCurve& path, double lo, double hi,
                            const auto& residual) {
        const auto speed = velocity(path.enclose(lo, hi));
        const bool increasing = speed.centre > 0.0;
        const auto before = [&](Interval gap) {
            return increasing ? gap.centre + gap.radius < 0.0 : gap.centre - gap.radius > 0.0;
        };
        if (before(residual(lo))) {
            return Projection{lo, lo, lo};
        }
        if (before(-residual(hi))) {
            return Projection{hi, hi, hi};
        }
        while (true) {
            const double mid = std::midpoint(lo, hi);
            if (mid == lo || mid == hi) {
                return Projection{mid, lo, hi};
            }
            const auto correction = exact::quotient(residual(mid), speed);
            const auto root = interval(mid) + correction;
            const double nextLo =
                std::max(lo, std::nextafter(root.centre - root.radius,
                                            -std::numeric_limits<double>::infinity()));
            const double nextHi = std::min(
                hi,
                std::nextafter(root.centre + root.radius, std::numeric_limits<double>::infinity()));
            if (nextLo <= nextHi && nextHi - nextLo < (hi - lo) * 0.5) {
                lo = nextLo;
                hi = nextHi;
            } else if (before(residual(mid))) {
                hi = mid;
            } else if (before(-residual(mid))) {
                lo = mid;
            } else {
                // The anchor enclosure limits further inversion. Keep its
                // parameter uncertainty for the corrected gap below.
                return Projection{mid, nextLo, nextHi};
            }
        }
    };
    const auto matchSecond = [&](double u) {
        return invert(second, box.secondLower, box.secondUpper,
                      [&](double v) { return along(difference(u, v)); });
    };
    const auto matchFirst = [&](double v) {
        return invert(first, box.firstLower, box.firstUpper,
                      [&](double u) { return -along(difference(u, v)); });
    };
    // Clamp each endpoint to the common projection, including opposite
    // traversal directions and cells whose projection intervals are disjoint.
    double lo = matchFirst(matchSecond(box.firstLower).parameter).parameter;
    double hi = matchFirst(matchSecond(box.firstUpper).parameter).parameter;
    const auto gapAt = [&](double u) {
        const auto v = matchSecond(u);
        const auto b = second.enclose(v.lower, v.upper);
        const auto slope = exact::quotient(ex * b.dy - ey * b.dx, velocity(b));
        // Correct the projection mismatch with an enclosed slope. Projection
        // inversion needs only ordinary enclosures: their uncertainty is
        // retained here. Subtract exact anchors only if the gap needs it.
        const auto correctedGap = [&](const detail::PointIntervals& d) {
            return ex * d.y - ey * d.x - slope * along(d);
        };
        auto gap = correctedGap(difference(u, v.parameter));
        if (!exact::certainSign(gap)) {
            gap = correctedGap(preciseDifference(u, v.parameter));
        }
        return std::pair{gap, v.parameter};
    };
    const auto [lowGap, lowV] = gapAt(lo);
    const auto [highGap, highV] = gapAt(hi);
    const auto lowSign = exact::certainSign(lowGap);
    const auto highSign = exact::certainSign(highGap);
    if (!lowSign) {
        return std::pair{lo, lowV};
    }
    if (!highSign) {
        return std::pair{hi, highV};
    }
    if (lowSign == highSign) {
        return std::nullopt;
    }
    while (true) {
        const double u = std::midpoint(lo, hi);
        const auto [gap, v] = gapAt(u);
        const auto sign = exact::certainSign(gap);
        if (!sign || u == lo || u == hi) {
            return std::pair{u, v};
        }
        if (sign == lowSign) {
            lo = u;
        } else {
            hi = u;
        }
    }
}

// Compare the loci as graphs along a common tangent direction, not at
// matching fractions of their parameters. Newton only proposes an anchor;
// the interval test below proves that a nonempty stretch stays within delta.
// In particular this works for partial overlaps and rational reparametrizations.
std::optional<std::pair<double, double>> nearbyOffsetGraphs(const detail::PathCurve& first,
                                                            const detail::PathCurve& second,
                                                            const detail::PathBox& box,
                                                            double delta,
                                                            const OffsetDifference& refine) {
    const double u = std::midpoint(box.firstLower, box.firstUpper);
    const auto a = first.evaluate(u);
    const double component = std::max(std::fabs(a.dx.centre), std::fabs(a.dy.centre));
    if (!std::isfinite(component) || component == 0.0) {
        return std::nullopt;
    }
    // A tangent frame measures the normal gap. A Cartesian graph would
    // magnify it by 1/cos(angle), missing genuinely band-close tilted curves.
    // Scaling the frame avoids overflow and needs no rounded unit vector.
    const auto ex = interval(a.dx.centre / component);
    const auto ey = interval(a.dy.centre / component);
    const auto frameLength = exact::squareRoot(squared(ex) + squared(ey));
    const auto projectedBand = interval(delta) * frameLength;
    const double band = projectedBand.centre - projectedBand.radius;
    const auto along = [ex, ey](const detail::PathEnclosure& p) {
        return (ex * p.x) + (ey * p.y);
    };
    const auto velocity = [ex, ey](const detail::PathEnclosure& p) {
        return (ex * p.dx) + (ey * p.dy);
    };
    const auto slope = [ex, ey](const detail::PathEnclosure& p) {
        return exact::quotient((ex * p.dy) - (ey * p.dx), (ex * p.dx) + (ey * p.dy));
    };
    double v = std::midpoint(box.secondLower, box.secondUpper);
    for (int iteration = 0; iteration < 12; ++iteration) {
        const auto b = second.evaluate(v);
        const double next = std::clamp(v + (along(a).centre - along(b).centre) / velocity(b).centre,
                                       box.secondLower, box.secondUpper);
        if (!std::isfinite(next) || next == v) {
            break;
        }
        v = next;
    }
    const auto b = second.evaluate(v);
    detail::PointIntervals separation{a.x - b.x, a.y - b.y};
    const auto projectedAlong = [&ex, &ey](const detail::PointIntervals& difference) {
        return ex * difference.x + ey * difference.y;
    };
    const auto projectedAcross = [&ex, &ey](const detail::PointIntervals& difference) {
        return ex * difference.y - ey * difference.x;
    };
    auto alongGap = projectedAlong(separation);
    auto acrossGap = projectedAcross(separation);
    if (std::fabs(acrossGap.centre) - acrossGap.radius > band ||
        std::fabs(alongGap.centre) - alongGap.radius > band) {
        return std::nullopt;
    }
    if (acrossGap.radius + alongGap.radius > (band - std::fabs(acrossGap.centre)) / 4.0) {
        if (const auto exactSeparation = refine(u, v)) {
            separation = *exactSeparation;
            alongGap = projectedAlong(separation);
            acrossGap = projectedAcross(separation);
        }
    }
    if (upperMagnitude(acrossGap) > band || upperMagnitude(alongGap) > band) {
        return std::nullopt;
    }
    // Stay inside both domains. The second graph has twice the projected
    // width so its endpoints can certify coverage of the first graph.
    const double initialReach =
        std::min({(u - box.firstLower) * std::fabs(velocity(a).centre),
                  (box.firstUpper - u) * std::fabs(velocity(a).centre),
                  (v - box.secondLower) * std::fabs(velocity(b).centre) / 2.0,
                  (box.secondUpper - v) * std::fabs(velocity(b).centre) / 2.0});
    for (int refinement = 0; refinement < std::numeric_limits<double>::digits; ++refinement) {
        const double reach = std::ldexp(initialReach, -refinement - 2);
        if (reach <= 0.0) {
            break;
        }
        const double du = reach / std::fabs(velocity(a).centre);
        const double dv = 2.0 * reach / std::fabs(velocity(b).centre);
        if (u - du == u || u + du == u || v - dv == v || v + dv == v) {
            break;
        }
        const auto aa = first.enclose(u - du, u + du);
        const auto bb = second.enclose(v - dv, v + dv);
        if (!exact::certainSign(velocity(aa)) || !exact::certainSign(velocity(bb))) {
            continue;
        }
        const auto start = along(second.evaluate(v - dv));
        const auto end = along(second.evaluate(v + dv));
        const auto lower = velocity(bb).centre > 0.0 ? start : end;
        const auto upper = velocity(bb).centre > 0.0 ? end : start;
        const auto extent = along(aa);
        if (extent.centre - extent.radius <= lower.centre + lower.radius ||
            extent.centre + extent.radius >= upper.centre - upper.radius) {
            continue;
        }
        // At equal projected coordinates, integrate the difference of the
        // slopes from the anchor. All arithmetic here encloses exact values:
        // neither the envelope errors nor the contract band are enlarged.
        const auto gap =
            acrossGap - (slope(bb) * alongGap) + ((slope(aa) - slope(bb)) * (extent - along(a)));
        if (upperMagnitude(gap) <= band) {
            return std::pair{u, v};
        }
    }
    return std::nullopt;
}

// Find a geometrically near stretch before enumerating isolated roots in PS4.
// Traverse only boxes with overlapping envelopes and almost parallel tangents;
// ordinary transverse intersections are left to PS4. Subdivision discovers
// overlaps anywhere in the domains, including a short part of either curve.
struct OffsetSearch {
    std::optional<std::pair<double, double>> near;
    std::vector<std::pair<double, double>> direct;
    std::vector<detail::PathBox> isolated;
};

OffsetSearch offsetPathsShareBand(const Piece& firstPiece, const Piece& secondPiece, int firstSide,
                                  int secondSide, double radius, const detail::PathCurve& first,
                                  const detail::PathCurve& second, double delta, double magnitude,
                                  const OffsetDifference& refine) {
    OffsetSearch result;
    std::optional<GraphPolynomials> firstSeries;
    std::optional<GraphPolynomials> secondSeries;
    std::vector<double> firstCuts{first.start};
    firstCuts.insert(firstCuts.end(), first.breaks.begin(), first.breaks.end());
    firstCuts.push_back(first.end);
    std::vector<double> secondCuts{second.start};
    secondCuts.insert(secondCuts.end(), second.breaks.begin(), second.breaks.end());
    secondCuts.push_back(second.end);
    std::deque<detail::PathBox> pending;
    for (std::size_t i = firstCuts.size() - 1; i > 0; --i) {
        for (std::size_t j = secondCuts.size() - 1; j > 0; --j) {
            pending.push_back({firstCuts[i - 1], firstCuts[i], secondCuts[j - 1], secondCuts[j]});
        }
    }
    while (!pending.empty()) {
        const auto box = pending.front();
        pending.pop_front();
        if (!offsetCanLieOnSide(firstPiece, firstSide, radius, box.firstLower, box.firstUpper,
                                delta) ||
            !offsetCanLieOnSide(secondPiece, secondSide, radius, box.secondLower, box.secondUpper,
                                delta)) {
            continue;
        }
        const auto a = first.enclose(box.firstLower, box.firstUpper);
        const auto b = second.enclose(box.secondLower, box.secondUpper);
        if (!exact::isKnown(a.x) || !exact::isKnown(a.y) || !exact::isKnown(a.dx) ||
            !exact::isKnown(a.dy) || !exact::isKnown(b.x) || !exact::isKnown(b.y) ||
            !exact::isKnown(b.dx) || !exact::isKnown(b.dy)) {
            // PS4 reports infinite envelopes as unresolved; they are not a band.
            result.isolated.push_back(box);
            continue;
        }
        const auto x = a.x - b.x;
        const auto y = a.y - b.y;
        if (std::fabs(x.centre) - x.radius > delta || std::fabs(y.centre) - y.radius > delta) {
            continue;
        }
        const auto determinant = (a.dx * b.dy) - (a.dy * b.dx);
        const double speed = std::sqrt(upperMagnitude(a.dx) * upperMagnitude(a.dx) +
                                       upperMagnitude(a.dy) * upperMagnitude(a.dy)) *
                             std::sqrt(upperMagnitude(b.dx) * upperMagnitude(b.dx) +
                                       upperMagnitude(b.dy) * upperMagnitude(b.dy));
        if (std::fabs(determinant.centre) - determinant.radius >
            std::sqrt(delta / magnitude) * speed) {
            result.isolated.push_back(box);
            continue;
        }
        // A grazing contact at the ends has no common projection interval.
        // If the whole cell fits in delta it is already a certified near
        // zone; its existence decision is free, just as a PS4 near zone.
        if (upperMagnitude(x) * upperMagnitude(x) + upperMagnitude(y) * upperMagnitude(y) <=
            delta * delta) {
            result.near = std::pair{std::midpoint(box.firstLower, box.firstUpper),
                                    std::midpoint(box.secondLower, box.secondUpper)};
            return result;
        }
        if (const auto near = nearbyOffsetGraphs(first, second, box, delta, refine)) {
            result.near = near;
            return result;
        }
        const auto decision =
            offsetGraphDecision(firstPiece, secondPiece, firstSide, secondSide, radius, first,
                                second, box, refine, firstSeries, secondSeries);
        if (decision == GraphDecision::separated) {
            continue;
        }
        if (decision == GraphDecision::transverse) {
            if (const auto root = transverseOffsetRoot(first, second, box, refine)) {
                result.direct.push_back(*root);
            }
            // Other cells can contain a closer candidate or a continuum.
            continue;
        }

        const double u = std::midpoint(box.firstLower, box.firstUpper);
        const double v = std::midpoint(box.secondLower, box.secondUpper);
        const bool splitFirst = u != box.firstLower && u != box.firstUpper;
        const bool splitSecond = v != box.secondLower && v != box.secondUpper;
        if (splitFirst && (!splitSecond || a.x.radius + a.y.radius > b.x.radius + b.y.radius)) {
            pending.push_front({u, box.firstUpper, box.secondLower, box.secondUpper});
            pending.push_front({box.firstLower, u, box.secondLower, box.secondUpper});
        } else if (splitSecond) {
            pending.push_front({box.firstLower, box.firstUpper, v, box.secondUpper});
            pending.push_front({box.firstLower, box.firstUpper, box.secondLower, v});
        } else {
            result.isolated.push_back(box);
        }
    }
    return result;
}

// Stationary ends (ADR 0025, point 3 of PS19). Where the velocity of a
// spline vanishes at an end of a piece, its locus of centres L may be
// stationary there too: when the first two nonzero derivatives of the spline
// are parallel there (a straight spline, for one), the normal does not turn
// and L moves away from its end point E as a power of the parameter. Beyond
// the end the polynomial turns back, so L folds onto itself at E. No
// isolation box certifies a centre at the fold, the graph tests of
// offsetPathsShareBand cannot tell the sign of the velocity near it, and the
// envelopes of the locus near E are wider than delta, so they divide the
// cells next to the end down to the subnormal doubles. (Where L has a
// certain velocity at E, the curvature of the spline turns the normal, the
// locus is regular there and the ordinary search certifies its centres as
// at any other end.)
//
// The search therefore cuts off, at such an end, the stretch along which L
// stays within reach = kStationaryReach delta of E, by the mean value
// theorem (its length times a bound of the velocity of L there), halving
// from the middle of the piece: a few tens of steps. On the rest of the
// piece L has a certain velocity, and at the cut it is already several
// delta away from E (at least reach / 4 for a fold of order 2), so the
// ordinary search can tell the cells near the cut apart from a locus that
// passes through E. The cut stretch is decided apart (stationaryCandidates).
constexpr double kStationaryReach = 64.0;

double stationaryCut(const detail::PathCurve& path, double end, double other, double reach) {
    const auto at = path.evaluate(end);
    if (exact::certainSign(at.dx) || exact::certainSign(at.dy)) {
        return end;  // A regular locus: nothing to cut.
    }
    double cut = std::midpoint(end, other);
    while (cut != end) {
        const auto box = end < cut ? path.enclose(end, cut) : path.enclose(cut, end);
        const double speed = std::max(upperMagnitude(box.dx), upperMagnitude(box.dy));
        // 2 > sqrt(2) covers both coordinates and the rounding of the product.
        if (2.0 * std::fabs(cut - end) * speed <= reach) {
            return cut;
        }
        cut = std::midpoint(end, cut);
    }
    return end;
}

// The domains searched for one pair of pieces: [u0, u1] x [v0, v1] whole
// (a line clipped to the other piece), and the part [mainU0, mainU1] x
// [mainV0, mainV1] left to the ordinary search after the stationary ends
// are cut off.
struct SearchRanges {
    double u0 = 0.0;
    double u1 = 0.0;
    double v0 = 0.0;
    double v1 = 0.0;
    double mainU0 = 0.0;
    double mainU1 = 0.0;
    double mainV0 = 0.0;
    double mainV1 = 0.0;
};

SearchRanges searchRanges(const Piece& first, const Piece& second, int firstSide, int secondSide,
                          double radius, double delta) {
    SearchRanges ranges;
    std::tie(ranges.u0, ranges.u1) =
        first.linear ? clipped(first, second, radius) : std::pair{first.lower, first.upper};
    std::tie(ranges.v0, ranges.v1) =
        second.linear ? clipped(second, first, radius) : std::pair{second.lower, second.upper};
    ranges.mainU0 = ranges.u0;
    ranges.mainU1 = ranges.u1;
    ranges.mainV0 = ranges.v0;
    ranges.mainV1 = ranges.v1;
    if (ranges.u0 >= ranges.u1 || ranges.v0 >= ranges.v1) {
        return ranges;
    }
    const double reach = delta * kStationaryReach;
    const auto cut = [reach, radius](const Piece& piece, int side, double lo, double hi,
                                     double& mainLo, double& mainHi) {
        if (piece.linear || (!piece.stationaryStart && !piece.stationaryEnd)) {
            return;
        }
        const auto path = offsetPath(piece, lo, hi, side, radius);
        if (piece.stationaryStart) {
            mainLo = stationaryCut(path, lo, hi, reach);
        }
        if (piece.stationaryEnd) {
            mainHi = stationaryCut(path, hi, lo, reach);
        }
    };
    cut(first, firstSide, ranges.u0, ranges.u1, ranges.mainU0, ranges.mainU1);
    cut(second, secondSide, ranges.v0, ranges.v1, ranges.mainV0, ranges.mainV1);
    return ranges;
}

// The cells cut off at the stationary ends: each cut stretch of one piece
// against the whole domain of the other, and the rest of the first piece
// against each cut stretch of the second, so that with the main part they
// cover [u0, u1] x [v0, v1]. Each cell says which of its two sides is a cut
// stretch, and the parameter of its stationary end.
struct StationaryCell {
    detail::PathBox box;
    bool onFirst = true;
    double end = 0.0;
};

std::vector<StationaryCell> stationaryCells(const SearchRanges& ranges) {
    std::vector<StationaryCell> cells;
    if (ranges.u0 < ranges.mainU0) {
        cells.push_back({{ranges.u0, ranges.mainU0, ranges.v0, ranges.v1}, true, ranges.u0});
    }
    if (ranges.mainU1 < ranges.u1) {
        cells.push_back({{ranges.mainU1, ranges.u1, ranges.v0, ranges.v1}, true, ranges.u1});
    }
    if (ranges.mainU0 < ranges.mainU1) {
        if (ranges.v0 < ranges.mainV0) {
            cells.push_back(
                {{ranges.mainU0, ranges.mainU1, ranges.v0, ranges.mainV0}, false, ranges.v0});
        }
        if (ranges.mainV1 < ranges.v1) {
            cells.push_back(
                {{ranges.mainU0, ranges.mainU1, ranges.mainV1, ranges.v1}, false, ranges.v1});
        }
    }
    return cells;
}

// A cell cut off at a stationary end (see "Stationary ends"). The cut
// stretch of the still locus L lies within reach of its end E, so it meets
// the other, moving, locus M only where M passes within reach of E.
//
// The passages. M is divided, depth first, lower half first: a part whose
// box is certainly farther than reach + delta from E is discarded; a part
// along which M moves less than reach is a leaf. Touching leaves make one
// passage of M near E, seen at its middle.
//
// The crossing in a passage. Along the cut stretch L moves away from E in
// one direction (the fold), shorter than reach, so the side of M on which
// L(u) lies changes once where L crosses M; a second change would need M to
// turn back within reach of E, with a radius of curvature of the order of
// reach, where the two loci stay within the band of each other. The side is
// the sign of the cross product of the tangent of M with the difference of
// the two offsets at u and at the foot of L(u) on M (a few Newton steps),
// computed on the intervals and, when they cannot tell it, on the exact
// difference (exactOffsetDifference), so it is right whenever the two loci
// are farther apart than a few units in the last place of their difference.
// Equal sides at the two ends of the stretch: no crossing there (the loci
// may still come within delta of each other at an end, where the contract
// leaves the candidate free). Otherwise bisection on u, down to the doubles
// or to a difference within delta / 16, gives the crossing: the candidate at
// u and at the foot, with the midpoint of the two offsets as its centre. A
// difference within delta / 4 already at the stationary end is the candidate
// there. The same centre found by the neighbouring piece, ray or passage is
// one candidate (uniqueCandidates).
void stationaryCandidates(const Piece& first, const Piece& second, int firstSide, int secondSide,
                          double radius, double delta, const StationaryCell& cell,
                          std::vector<Candidate>& values) {
    const bool atFirst = cell.onFirst;
    const Piece& still = atFirst ? first : second;
    const Piece& moving = atFirst ? second : first;
    const int stillSide = atFirst ? firstSide : secondSide;
    const int movingSide = atFirst ? secondSide : firstSide;
    const double end = cell.end;
    const double stillLo = atFirst ? cell.box.firstLower : cell.box.secondLower;
    const double stillHi = atFirst ? cell.box.firstUpper : cell.box.secondUpper;
    const double cut = end == stillLo ? stillHi : stillLo;
    const double lo = atFirst ? cell.box.secondLower : cell.box.firstLower;
    const double hi = atFirst ? cell.box.secondUpper : cell.box.firstUpper;
    const auto anchor = still.enclose(end, end, stillSide, radius).path;
    const auto path = offsetPath(moving, lo, hi, movingSide, radius);
    const double reach = delta * kStationaryReach;

    // The passages of M near E, as intervals of its parameter.
    std::vector<std::pair<double, double>> passages;
    std::vector<std::pair<double, double>> pending{{lo, hi}};
    while (!pending.empty()) {
        const auto [lower, upper] = pending.back();
        pending.pop_back();
        const auto box = path.enclose(lower, upper);
        const auto x = box.x - anchor.x;
        const auto y = box.y - anchor.y;
        if (std::fabs(x.centre) - x.radius > reach + delta ||
            std::fabs(y.centre) - y.radius > reach + delta) {
            continue;
        }
        const double middle = std::midpoint(lower, upper);
        const double speed = std::max(upperMagnitude(box.dx), upperMagnitude(box.dy));
        if (2.0 * (upper - lower) * speed > reach && middle != lower && middle != upper) {
            pending.emplace_back(middle, upper);
            pending.emplace_back(lower, middle);
            continue;
        }
        if (!passages.empty() && passages.back().second == lower) {
            passages.back().second = upper;
        } else {
            passages.emplace_back(lower, upper);
        }
    }

    const auto stillAt = [&](double t) {
        return still.enclose(t, t, stillSide, radius).path;
    };
    const auto movingAt = [&](double t) {
        return moving.enclose(t, t, movingSide, radius).path;
    };
    for (const auto& passage : passages) {
        const double lower = passage.first;
        const double upper = passage.second;
        // The foot on M of the point of L at t, and the signed side of it.
        const auto foot = [&](double t) {
            const auto p = stillAt(t);
            double s = std::midpoint(lower, upper);
            for (int iteration = 0; iteration < 8; ++iteration) {
                const auto q = movingAt(s);
                const Point2 tangent{q.dx.centre, q.dy.centre};
                const double squaredSpeed = dot(tangent, tangent);
                if (!(squaredSpeed > 0.0)) {
                    break;
                }
                const double next = std::clamp(
                    s + (dot(subtract({p.x.centre, p.y.centre}, {q.x.centre, q.y.centre}),
                             tangent) /
                         squaredSpeed),
                    lo, hi);
                if (!std::isfinite(next) || next == s) {
                    break;
                }
                s = next;
            }
            return s;
        };

        struct Side {
            double other = 0.0;
            int sign = 0;
            double gap = 0.0;
        };

        const auto sideAt = [&](double t) {
            const double s = foot(t);
            const auto q = movingAt(s);
            const auto ex = interval(q.dx.centre);
            const auto ey = interval(q.dy.centre);
            const auto p = stillAt(t);
            const auto across = (ex * (p.y - q.y)) - (ey * (p.x - q.x));
            Side side{s, 0, length({p.x.centre - q.x.centre, p.y.centre - q.y.centre})};
            if (const auto sign = exact::certainSign(across)) {
                side.sign = *sign == robust::Sign::positive ? 1 : -1;
                return side;
            }
            const double u = atFirst ? t : s;
            const double v = atFirst ? s : t;
            if (const auto gap =
                    exactOffsetDifference(first, second, firstSide, secondSide, radius, u, v)) {
                // The exact difference is first minus second; turn it into
                // still minus moving.
                const Point2 d = atFirst ? Point2{gap->x.centre, gap->y.centre}
                                         : Point2{-gap->x.centre, -gap->y.centre};
                side.gap = length(d);
                side.sign = signOf(cross({q.dx.centre, q.dy.centre}, d));
            }
            return side;
        };
        const auto accept = [&](double t, double s) {
            const double u = atFirst ? t : s;
            const double v = atFirst ? s : t;
            const auto candidate =
                candidateFromParameters(first, second, firstSide, secondSide, radius, u, v);
            if (circleIsOnSide(candidate.onFirst, candidate.center, candidate.firstCurvature,
                               firstSide, radius, delta) &&
                circleIsOnSide(candidate.onSecond, candidate.center, candidate.secondCurvature,
                               secondSide, radius, delta)) {
                values.push_back(candidate);
            }
        };
        const auto atEnd = sideAt(end);
        if (atEnd.gap <= delta / 4.0 || atEnd.sign == 0) {
            accept(end, atEnd.other);
            continue;
        }
        const auto atCut = sideAt(cut);
        if (atCut.sign == atEnd.sign) {
            continue;
        }
        double near = end;
        double far = cut;
        Side found = atCut;
        double at = cut;
        while (true) {
            const double middle = std::midpoint(near, far);
            if (middle == near || middle == far) {
                break;
            }
            const auto side = sideAt(middle);
            at = middle;
            found = side;
            if (side.sign == 0 || side.gap <= delta / 16.0) {
                break;
            }
            if (side.sign == atEnd.sign) {
                near = middle;
            } else {
                far = middle;
            }
        }
        accept(at, found.other);
    }
}

// The same crossing of the loci found twice: at a knot by the two pieces
// that meet there, at the end of a spline by its last piece and its ray, at
// a vertex of an ellipse by its two quarters (their loci are evaluable
// across the shared end, offsetPath), or at a stationary end by two
// passages. It is one candidate (PS19): the first in the order of the
// candidates, among those whose centre and points of tangency all lie
// within delta of its own. Two distinct exact candidates that close have
// scores within the band of tangentCircleNear(), where the choice is free.
void uniqueCandidates(std::vector<Candidate>& values, double delta) {
    std::vector<Candidate> kept;
    kept.reserve(values.size());
    for (const auto& candidate : values) {
        const bool seen = std::ranges::any_of(kept, [&](const Candidate& other) {
            return length(subtract(candidate.center, other.center)) <= delta &&
                   length(subtract(candidate.onFirst.point, other.onFirst.point)) <= delta &&
                   length(subtract(candidate.onSecond.point, other.onSecond.point)) <= delta;
        });
        if (!seen) {
            kept.push_back(candidate);
        }
    }
    values = std::move(kept);
}

Candidates findCandidates(const AnyCurve& firstCurve, const AnyCurve& secondCurve, int firstSide,
                          int secondSide, double radius, double delta) {
    const auto firstPieces = piecesOf(firstCurve, firstSide, radius);
    const auto secondPieces = piecesOf(secondCurve, secondSide, radius);
    Candidates result;
    std::vector<OffsetSearch> searches;
    // Search all branches for a valid continuum before enumerating roots.
    // The opposite normal of a spline may describe the same geometric locus
    // but place its tangent circle on the wrong local side.
    for (const auto& first : firstPieces) {
        for (const auto& second : secondPieces) {
            if (first.linear && second.linear) {
                continue;
            }
            const auto ranges = searchRanges(first, second, firstSide, secondSide, radius, delta);
            const double u0 = ranges.mainU0;
            const double u1 = ranges.mainU1;
            const double v0 = ranges.mainV0;
            const double v1 = ranges.mainV1;
            if (u0 >= u1 || v0 >= v1) {
                continue;
            }
            const auto a = offsetPath(first, u0, u1, firstSide, radius);
            const auto b = offsetPath(second, v0, v1, secondSide, radius);
            searches.push_back(offsetPathsShareBand(
                first, second, firstSide, secondSide, radius, a, b, delta,
                std::max(detail::anyMagnitude(firstCurve), detail::anyMagnitude(secondCurve)),
                [&first, &second, firstSide, secondSide, radius](double u, double v) {
                    return exactOffsetDifference(first, second, firstSide, secondSide, radius, u,
                                                 v);
                }));
            const auto near = searches.back().near;
            if (!near) {
                continue;
            }
            const auto [u, v] = *near;
            if (circleIsOnSide(first.at(u), offsetAt(first, u, firstSide, radius),
                               first.signedCurvature(u), firstSide, radius, delta) &&
                circleIsOnSide(second.at(v), offsetAt(second, v, secondSide, radius),
                               second.signedCurvature(v), secondSide, radius, delta)) {
                result.infinitelyMany = true;
                return result;
            }
            // A band on the opposite normal is not a valid continuum.
            // Retain the complete pair for the isolated-root search.
            searches.back().isolated = {{u0, u1, v0, v1}};
        }
    }
    std::size_t searchIndex = 0;
    for (const auto& first : firstPieces) {
        for (const auto& second : secondPieces) {
            if (first.linear && second.linear) {
                const Point2 a = offsetAt(first, 0.0, firstSide, radius);
                const Point2 b = offsetAt(second, 0.0, secondSide, radius);
                const Point2 da = first.at(0.0).tangent;
                const Point2 db = second.at(0.0).tangent;
                const double determinant = cross(da, db);
                if (determinant == 0.0) {
                    if (std::fabs(cross(subtract(b, a), da)) <= delta * length(da)) {
                        const double ratio = dot(db, da) / dot(da, da);
                        const double shift = dot(subtract(b, a), da) / dot(da, da);
                        const double lower =
                            shift + (ratio * (ratio > 0.0 ? second.lower : second.upper));
                        const double upper =
                            shift + (ratio * (ratio > 0.0 ? second.upper : second.lower));
                        if (std::max(first.lower, lower) < std::min(first.upper, upper)) {
                            result.infinitelyMany = true;
                        }
                    }
                    continue;
                }
                const double u = cross(subtract(b, a), db) / determinant;
                const double v = cross(subtract(b, a), da) / determinant;
                if (accepts(first, u) && accepts(second, v)) {
                    auto candidate =
                        candidateAt(first, second, firstSide, secondSide, radius, u, v);
                    if (circleIsOnSide(candidate.onFirst, candidate.center,
                                       candidate.firstCurvature, firstSide, radius, delta) &&
                        circleIsOnSide(candidate.onSecond, candidate.center,
                                       candidate.secondCurvature, secondSide, radius, delta)) {
                        result.values.push_back(candidate);
                    }
                }
                continue;
            }
            const auto ranges = searchRanges(first, second, firstSide, secondSide, radius, delta);
            if (ranges.u0 >= ranges.u1 || ranges.v0 >= ranges.v1) {
                continue;
            }
            for (const auto& cell : stationaryCells(ranges)) {
                stationaryCandidates(first, second, firstSide, secondSide, radius, delta, cell,
                                     result.values);
            }
            const double u0 = ranges.mainU0;
            const double u1 = ranges.mainU1;
            const double v0 = ranges.mainV0;
            const double v1 = ranges.mainV1;
            if (u0 >= u1 || v0 >= v1) {
                continue;
            }
            const auto a = offsetPath(first, u0, u1, firstSide, radius);
            const auto b = offsetPath(second, v0, v1, secondSide, radius);
            const auto& search = searches[searchIndex++];
            for (const auto& [u, v] : search.direct) {
                auto candidate =
                    candidateFromParameters(first, second, firstSide, secondSide, radius, u, v);
                const Point2 ca = offsetAt(first, candidate.firstInternal, firstSide, radius);
                const Point2 cb = offsetAt(second, candidate.secondInternal, secondSide, radius);
                if (length(subtract(ca, cb)) <= delta &&
                    circleIsOnSide(candidate.onFirst, candidate.center, candidate.firstCurvature,
                                   firstSide, radius, delta) &&
                    circleIsOnSide(candidate.onSecond, candidate.center, candidate.secondCurvature,
                                   secondSide, radius, delta)) {
                    result.values.push_back(candidate);
                }
            }
            std::vector<detail::PathOutcome> outcomes;
            for (const auto& cell : search.isolated) {
                auto localA = a;
                auto localB = b;
                localA.start = cell.firstLower;
                localA.end = cell.firstUpper;
                localB.start = cell.secondLower;
                localB.end = cell.secondUpper;
                std::erase_if(localA.breaks,
                              [&localA](double t) { return t <= localA.start || t >= localA.end; });
                std::erase_if(localB.breaks,
                              [&localB](double t) { return t <= localB.start || t >= localB.end; });
                auto local = detail::solvePaths(
                    localA, localB, delta,
                    std::sqrt(delta * std::max(detail::anyMagnitude(firstCurve),
                                               detail::anyMagnitude(secondCurve))));
                outcomes.insert(outcomes.end(), local.begin(), local.end());
            }
            for (const auto& outcome : outcomes) {
                const auto& box = outcome.box;
                if (outcome.kind == detail::PathOutcomeKind::nearStretch) {
                    const double u = std::midpoint(box.firstLower, box.firstUpper);
                    const double v = std::midpoint(box.secondLower, box.secondUpper);
                    const auto candidate =
                        candidateAt(first, second, firstSide, secondSide, radius, u, v);
                    if (circleIsOnSide(candidate.onFirst, candidate.center,
                                       candidate.firstCurvature, firstSide, radius, delta) &&
                        circleIsOnSide(candidate.onSecond, candidate.center,
                                       candidate.secondCurvature, secondSide, radius, delta)) {
                        result.infinitelyMany = true;
                    }
                    continue;
                }
                if (outcome.kind == detail::PathOutcomeKind::nearZone) {
                    const auto firstBox = a.enclose(box.firstLower, box.firstUpper);
                    const auto secondBox = b.enclose(box.secondLower, box.secondUpper);
                    const Interval determinant =
                        (firstBox.dx * secondBox.dy) - (firstBox.dy * secondBox.dx);
                    if (!exact::certainSign(determinant)) {
                        // At a contact the band permits no candidate. Do not
                        // turn a near cell into an inaccurately located root.
                        continue;
                    }
                }
                const double u = std::clamp(std::midpoint(box.firstLower, box.firstUpper), u0, u1);
                const double v =
                    std::clamp(std::midpoint(box.secondLower, box.secondUpper), v0, v1);
                // An indivisible parameter is read at that double (#337).
                // Unresolved cells are never reclassified as near stretches.
                auto candidate = candidateAt(first, second, firstSide, secondSide, radius, u, v);
                const Point2 ca = offsetAt(first, u, firstSide, radius);
                const Point2 cb = offsetAt(second, v, secondSide, radius);
                if (outcome.kind == detail::PathOutcomeKind::unresolved &&
                    length(subtract(ca, cb)) > delta) {
                    continue;
                }
                // A box that reaches beyond the domain searched (its loci are
                // evaluable there, offsetPath) may hold a crossing just
                // beyond the end of the piece: there the next piece, the ray
                // or the next quarter holds it. It is a candidate of this
                // piece only when the two loci meet within delta at the end
                // (curve_pair.hpp, "The ends of the domains").
                if ((box.firstLower < u0 || box.firstUpper > u1 || box.secondLower < v0 ||
                     box.secondUpper > v1) &&
                    length(subtract(
                        offsetAt(first, candidate.firstInternal, firstSide, radius),
                        offsetAt(second, candidate.secondInternal, secondSide, radius))) > delta) {
                    continue;
                }
                if (circleIsOnSide(candidate.onFirst, candidate.center, candidate.firstCurvature,
                                   firstSide, radius, delta) &&
                    circleIsOnSide(candidate.onSecond, candidate.center, candidate.secondCurvature,
                                   secondSide, radius, delta)) {
                    result.values.push_back(candidate);
                }
            }
        }
    }
    std::ranges::sort(result.values, [](const Candidate& a, const Candidate& b) {
        return std::tuple{a.onFirst.position.parameter, a.onSecond.position.parameter, a.center.x,
                          a.center.y} < std::tuple{b.onFirst.position.parameter,
                                                   b.onSecond.position.parameter, b.center.x,
                                                   b.center.y};
    });
    uniqueCandidates(result.values, delta);
    return result;
}

bool beyond(Point2 point) {
    return !std::isfinite(point.x) || !std::isfinite(point.y) ||
           std::fabs(point.x) > robust::kMaxCoordinate ||
           std::fabs(point.y) > robust::kMaxCoordinate;
}

Diagnosis constructionDiagnosis() {
    return {DiagnosisCode::outOfDomain, 2, "the fillet construction is beyond the data domain"};
}

bool turnsBack(const AnyCurve& curve, const AnyTangencyPoint& point, KeptPart kept) {
    const bool straight = std::holds_alternative<Segment>(curve) ||
                          (std::holds_alternative<PolylineSegment>(curve) &&
                           std::get<PolylineSegment>(curve).bulge == 0.0) ||
                          std::holds_alternative<Spline>(curve);
    return straight &&
           ((point.position.location == Location::beforeStart && kept == KeptPart::fromStart) ||
            (point.position.location == Location::afterEnd && kept == KeptPart::toEnd));
}

bool samePoint(Point2 a, Point2 b) {
    return a.x == b.x && a.y == b.y;
}

std::optional<int> sameSplineImage(const Spline& first, const Spline& second) {
    if (first.degree != second.degree || first.knots.size() != second.knots.size() ||
        first.controlPoints.size() != second.controlPoints.size() ||
        first.weights.size() != second.weights.size()) {
        return std::nullopt;
    }
    const auto knotsMatch = [&](bool reversed) {
        const double a0 = first.knots.front();
        const double da = first.knots.back() - a0;
        const double b0 = reversed ? second.knots.back() : second.knots.front();
        const double db = (reversed ? second.knots.front() : second.knots.back()) - b0;
        for (std::size_t i = 0; i < first.knots.size(); ++i) {
            const std::size_t j = reversed ? first.knots.size() - 1 - i : i;
            if ((first.knots[i] - a0) * db != (second.knots[j] - b0) * da) {
                return false;
            }
        }
        return true;
    };
    const auto dataMatch = [&](bool reversed) {
        for (std::size_t i = 0; i < first.controlPoints.size(); ++i) {
            const std::size_t j = reversed ? first.controlPoints.size() - 1 - i : i;
            if (!samePoint(first.controlPoints[i], second.controlPoints[j]) ||
                (!first.weights.empty() && first.weights[i] != second.weights[j])) {
                return false;
            }
        }
        return knotsMatch(reversed);
    };
    if (dataMatch(false)) {
        return 1;
    }
    if (dataMatch(true)) {
        return -1;
    }
    return std::nullopt;
}

struct CircularCarrier {
    Point2 center;
    double radius;
};

std::optional<CircularCarrier> circularCarrier(const AnyCurve& curve) {
    if (const auto* circle = std::get_if<Circle>(&curve)) {
        return CircularCarrier{circle->center, circle->radius};
    }
    if (const auto* ellipse = std::get_if<Ellipse>(&curve);
        ellipse != nullptr && ellipse->ratio == 1.0) {
        return CircularCarrier{ellipse->center, length(ellipse->majorAxis)};
    }
    return std::nullopt;
}

bool sharedOffsetLocus(const AnyCurve& first, const AnyCurve& second, int firstSide, int secondSide,
                       double radius, double delta) {
    const auto firstCircle = circularCarrier(first);
    const auto secondCircle = circularCarrier(second);
    if (firstCircle && secondCircle) {
        return length(subtract(firstCircle->center, secondCircle->center)) <= delta &&
               std::fabs(std::fabs(firstCircle->radius - firstSide * radius) -
                         std::fabs(secondCircle->radius - secondSide * radius)) <= delta;
    }
    if (const auto* a = std::get_if<Ellipse>(&first)) {
        const auto* b = std::get_if<Ellipse>(&second);
        if (b == nullptr || firstSide != secondSide) {
            return false;
        }
        const auto closeVector = [delta](Point2 x, Point2 y) {
            return length(subtract(x, y)) <= delta;
        };
        const Point2 aMinor{-a->majorAxis.y * a->ratio, a->majorAxis.x * a->ratio};
        const Point2 bMinor{-b->majorAxis.y * b->ratio, b->majorAxis.x * b->ratio};
        const bool sameDirection =
            closeVector(a->majorAxis, b->majorAxis) && closeVector(aMinor, bMinor);
        const bool oppositeDirection = closeVector(a->majorAxis, scale(b->majorAxis, -1.0)) &&
                                       closeVector(aMinor, scale(bMinor, -1.0));
        return closeVector(a->center, b->center) && (sameDirection || oppositeDirection);
    }
    if (const auto* a = std::get_if<Spline>(&first)) {
        const auto* b = std::get_if<Spline>(&second);
        if (b != nullptr) {
            const auto orientation = sameSplineImage(*a, *b);
            return orientation && firstSide == secondSide * *orientation;
        }
    }
    return false;
}

// A degree-one spline and a circular ordinary curve are the same problem
// as the classical fillet, including enclosing circles and exact contacts.
// This also retains its exact choices for the ordinary curve. Rule 1 cannot
// apply here: the other curve is circular, never a parallel straight line.
std::optional<Result<AnyFillet>> linearSplineFillet(const AnyCurve& first, Point2 pickFirst,
                                                    const AnyCurve& second, Point2 pickSecond,
                                                    double radius) {
    const bool splineFirst = std::holds_alternative<Spline>(first);
    const AnyCurve& splineCurve = splineFirst ? first : second;
    const AnyCurve& other = splineFirst ? second : first;
    const auto* spline = std::get_if<Spline>(&splineCurve);
    if (spline == nullptr || spline->degree != 1 || spline->controlPoints.size() != 2 ||
        !spline->weights.empty() || !ordinary(other)) {
        return std::nullopt;
    }
    const auto image = straightImage(*spline);
    if (!image ||
        !std::holds_alternative<detail::ArcMeaning>(detail::meaningOf(asCurve(other)).support)) {
        return std::nullopt;
    }
    const Curve a = splineFirst ? Curve{*image} : asCurve(other);
    const Curve b = splineFirst ? asCurve(other) : Curve{*image};
    const auto value = geom2d::fillet(a, pickFirst, b, pickSecond, radius);
    if (!value.hasValue()) {
        return Result<AnyFillet>{value.diagnosis()};
    }
    AnyFillet result = widen(value.value());
    if (result.outcome == TangencyOutcome::found) {
        auto& position = splineFirst ? result.onFirst.position : result.onSecond.position;
        const double fraction = position.parameter / length(subtract(image->end, image->start));
        position.parameter = spline->knots[1] + fraction * (spline->knots[2] - spline->knots[1]);
    }
    return Result<AnyFillet>{result};
}

std::optional<KeptPart> cornerPart(const AnyCurve& curve, Point2 pick,
                                   const AnyTangencyPoint& corner, double delta);

// Inside the band, the end wins (ADR 0025, point 3). A point of tangency
// within delta of an end of an open spline is read at that end, atStart or
// atEnd with the parameter of the end, whether the search found it on the
// ray, on the last piece, or exactly there: the contract leaves the
// location free within delta of an end (AnyPosition), and the fillet that
// consumes exactly the whole spline is then found instead of radiusTooLarge
// (rule 5 turns back only beforeStart or afterEnd). Only a point found
// near that end in the parameter, on its ray or on the first (last) piece,
// moves: a spline that passes again near its own end elsewhere keeps its
// parameter there. The point itself is not moved.
//
// The same free choice for the other curve where rule 5 can turn back, a
// segment or a straight piece of polyline (turnsBack): its location is free
// within delta of an end too, and a fillet that consumes it exactly, as two
// segments do with tangency.hpp, is found. Without it the end of the
// segment of #482, moved far from the origin, falls a few units in the last
// place beyond the end and the fillet that consumes the spline turns into
// radiusTooLarge (PS19, "Test richiesti"). Arcs and ellipses never turn
// back: their locations stay as found.
void endWins(const AnyCurve& curve, AnyTangencyPoint& tangency, double delta) {
    Point2 start;
    Point2 end;
    double first = 0.0;
    double last = 0.0;
    auto& position = tangency.position;
    bool nearStart =
        position.location == Location::beforeStart || position.location == Location::atStart;
    bool nearEnd = position.location == Location::afterEnd || position.location == Location::atEnd;
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        const auto meaning = detail::checkedSpline(*spline, 0).value();
        if (meaning.closed) {
            return;
        }
        start = meaning.start.rounded;
        end = meaning.end.rounded;
        first = meaning.first;
        last = meaning.last;
        nearStart = nearStart || (position.location == Location::inside &&
                                  position.parameter <= meaning.spans.front().end);
        nearEnd = nearEnd || (position.location == Location::inside &&
                              position.parameter >= meaning.spans.back().start);
    } else if (std::holds_alternative<Segment>(curve) ||
               (std::holds_alternative<PolylineSegment>(curve) &&
                std::get<PolylineSegment>(curve).bulge == 0.0)) {
        // Stations from 0 at the start, as CurvePosition.
        const auto meaning = detail::meaningOf(asCurve(curve));
        const auto& line = std::get<detail::LineMeaning>(meaning.support);
        start = line.start;
        end = line.end;
        last = length(subtract(end, start));
        nearStart = nearStart || position.location == Location::inside;
        nearEnd = nearEnd || position.location == Location::inside;
    } else {
        return;
    }
    const double toStart = length(subtract(tangency.point, start));
    const double toEnd = length(subtract(tangency.point, end));
    if (nearStart && toStart <= delta && (!nearEnd || toEnd >= toStart)) {
        position = {Location::atStart, first};
    } else if (nearEnd && toEnd <= delta) {
        position = {Location::atEnd, last};
    }
}

Result<AnyFillet> positiveFillet(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                                 Point2 pickSecond, double radius, double delta) {
    const int firstSide = shownSide(first, pickSecond, delta);
    const int secondSide = shownSide(second, pickFirst, delta);
    if (firstSide == 0 || secondSide == 0) {
        AnyFillet result;
        result.outcome = TangencyOutcome::ambiguousPick;
        return result;
    }
    if (const auto classical = linearSplineFillet(first, pickFirst, second, pickSecond, radius)) {
        return *classical;
    }
    if (sharedOffsetLocus(first, second, firstSide, secondSide, radius, delta)) {
        AnyFillet result;
        result.outcome = TangencyOutcome::infinitelyMany;
        return result;
    }
    auto candidates = findCandidates(first, second, firstSide, secondSide, radius, delta);
    if (candidates.infinitelyMany) {
        AnyFillet result;
        result.outcome = TangencyOutcome::infinitelyMany;
        return result;
    }
    for (const auto& candidate : candidates.values) {
        if (beyond(candidate.center) || beyond(candidate.onFirst.point) ||
            beyond(candidate.onSecond.point)) {
            return constructionDiagnosis();
        }
    }
    if (candidates.values.empty()) {
        return AnyFillet{};
    }
    const auto candidateScore = [&](const Candidate& candidate) {
        const Point2 a = subtract(candidate.onFirst.point, pickFirst);
        const Point2 b = subtract(candidate.onSecond.point, pickSecond);
        return dot(a, a) + dot(b, b);
    };
    const auto chosen =
        std::ranges::min_element(candidates.values, [&](const Candidate& a, const Candidate& b) {
            return candidateScore(a) < candidateScore(b);
        });
    const Point2 r1 = subtract(chosen->onFirst.point, chosen->center);
    const Point2 r2 = subtract(chosen->onSecond.point, chosen->center);
    const double direction = cross(r1, r2) >= 0.0 ? 1.0 : -1.0;
    const double angle = robust::atan2(std::fabs(cross(r1, r2)), dot(r1, r2));
    AnyFillet result;
    result.outcome = TangencyOutcome::found;
    result.center = chosen->center;
    result.radius = radius;
    result.onFirst = {chosen->onFirst.point, chosen->onFirst.position};
    result.onSecond = {chosen->onSecond.point, chosen->onSecond.position};
    endWins(first, result.onFirst, delta);
    endWins(second, result.onSecond, delta);
    result.arc = {chosen->center, radius, robust::atan2(r1.y, r1.x), direction * angle};
    const auto quarter = robust::sinCos(result.arc.sweep * 0.25);
    result.bulge = quarter.sine / quarter.cosine;
    if (result.onFirst.point.x == result.onSecond.point.x &&
        result.onFirst.point.y == result.onSecond.point.y) {
        result.bulge = 0.0;
    }
    if (result.bulge != 0.0) {
        const auto middle = detail::arcMidpoint(
            PolylineSegment{result.onFirst.point, result.onSecond.point, result.bulge});
        const exact::Dyadic limit(robust::kMaxCoordinate);
        if ((middle.x - limit).sign() == robust::Sign::positive ||
            (middle.x + limit).sign() == robust::Sign::negative ||
            (middle.y - limit).sign() == robust::Sign::positive ||
            (middle.y + limit).sign() == robust::Sign::negative) {
            return constructionDiagnosis();
        }
    }
    if (angle == 0.0) {
        // A single tangency has no arc to continue: rule 5 uses the picks,
        // just as at a zero-radius corner.
        const auto firstPart = cornerPart(first, pickFirst, result.onFirst, delta);
        const auto secondPart = cornerPart(second, pickSecond, result.onSecond, delta);
        if (!firstPart || !secondPart) {
            result.outcome = TangencyOutcome::ambiguousPick;
        } else {
            result.keepFirst = *firstPart;
            result.keepSecond = *secondPart;
        }
        return result;
    }
    const Point2 leaveFirst = direction > 0.0 ? Point2{-r1.y, r1.x} : Point2{r1.y, -r1.x};
    const Point2 leaveSecond = direction > 0.0 ? Point2{r2.y, -r2.x} : Point2{-r2.y, r2.x};
    result.keepFirst =
        dot(chosen->onFirst.tangent, leaveFirst) < 0.0 ? KeptPart::toEnd : KeptPart::fromStart;
    result.keepSecond =
        dot(chosen->onSecond.tangent, leaveSecond) < 0.0 ? KeptPart::toEnd : KeptPart::fromStart;
    if (turnsBack(first, result.onFirst, result.keepFirst) ||
        turnsBack(second, result.onSecond, result.keepSecond)) {
        result.outcome = TangencyOutcome::radiusTooLarge;
    }
    return result;
}

Point2 tangentAt(const AnyCurve& curve, const AnyTangencyPoint& point) {
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        const auto meaning = detail::checkedSpline(*spline, 0).value();
        const double u = point.position.parameter;
        if (u <= meaning.first) {
            return roundedVector(meaning.start.velocity);
        }
        if (u >= meaning.last) {
            return roundedVector(meaning.end.velocity);
        }
        const auto derivative = detail::firstDerivative(
            meaning, detail::spanAt(meaning, u, detail::SpanSide::after), u);
        return derivative ? roundedVector(derivative->value) : Point2{};
    }
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        const auto d = robust::sinCos(point.position.parameter);
        return {
            (-ellipse->majorAxis.x * d.sine) - (ellipse->majorAxis.y * ellipse->ratio * d.cosine),
            (-ellipse->majorAxis.y * d.sine) + (ellipse->majorAxis.x * ellipse->ratio * d.cosine)};
    }
    const auto meaning = detail::meaningOf(asCurve(curve));
    if (const auto* line = std::get_if<detail::LineMeaning>(&meaning.support)) {
        return subtract(line->end, line->start);
    }
    const auto& arc = std::get<detail::ArcMeaning>(meaning.support);
    const double cx =
        exact::quotient(exact::intervalOf(arc.circle.centerX), exact::intervalOf(arc.circle.weight))
            .centre;
    const double cy =
        exact::quotient(exact::intervalOf(arc.circle.centerY), exact::intervalOf(arc.circle.weight))
            .centre;
    const Point2 radial = subtract(point.point, {cx, cy});
    return arc.turn == detail::Turn::counterclockwise ? Point2{-radial.y, radial.x}
                                                      : Point2{radial.y, -radial.x};
}

std::optional<KeptPart> keptBySign(double value) {
    if (value == 0.0) {
        return std::nullopt;
    }
    return value > 0.0 ? KeptPart::toEnd : KeptPart::fromStart;
}

std::optional<KeptPart> keptOnArc(const detail::ArcMeaning& arc, Point2 atCorner, Point2 atPick) {
    if (atPick.x == 0.0 && atPick.y == 0.0) {
        return std::nullopt;
    }
    const auto cornerDirection = detail::exactVector(atCorner);
    const auto pickDirection = detail::exactVector(atPick);
    const auto compare = [&](const detail::ExactVector& a, const detail::ExactVector& b) {
        return detail::compareAlongArc(arc, a, b);
    };
    const auto pickFromCorner = compare(pickDirection, cornerDirection);
    const bool fromStart = pickFromCorner != robust::Sign::positive;
    const bool beyondEnd = arc.span == detail::ArcSpan::partial &&
                           compare(cornerDirection, arc.endDirection) == robust::Sign::positive;
    bool toEnd = false;
    if (arc.span == detail::ArcSpan::whole) {
        toEnd = pickFromCorner != robust::Sign::negative ||
                detail::sectorFromStart(arc, pickDirection) == detail::TurnSector::zero;
    } else {
        const bool onArc = compare(pickDirection, arc.endDirection) != robust::Sign::positive;
        toEnd = beyondEnd ? (pickFromCorner != robust::Sign::negative || onArc)
                          : (pickFromCorner != robust::Sign::negative && onArc);
    }
    if (fromStart && toEnd) {
        if (!beyondEnd) {
            return std::nullopt;
        }
        // Both candidate extensions are below a turn. Compare their angles
        // by their exact direction sectors and cross products.
        const auto rotate = [&](const detail::ExactVector& a, const detail::ExactVector& b) {
            const auto x = (a.x * b.x) + (a.y * b.y);
            auto y = (a.x * b.y) - (a.y * b.x);
            if (arc.turn == detail::Turn::clockwise) {
                y = -y;
            }
            return detail::ExactVector{x, y};
        };
        const auto forward = rotate(arc.endDirection, cornerDirection);
        const auto backward = rotate(cornerDirection, arc.startDirection);
        const auto sector = [](const detail::ExactVector& direction) {
            return detail::sectorOf(direction.y.sign(), direction.x.sign());
        };
        const auto comparison = detail::compareTurns(sector(forward), sector(backward),
                                                     detail::crossSign(forward, backward));
        if (comparison == robust::Sign::zero) {
            return std::nullopt;
        }
        return comparison == robust::Sign::negative ? KeptPart::fromStart : KeptPart::toEnd;
    }
    if (fromStart == toEnd) {
        return std::nullopt;
    }
    return fromStart ? KeptPart::fromStart : KeptPart::toEnd;
}

std::optional<KeptPart> cornerPart(const AnyCurve& curve, Point2 pick,
                                   const AnyTangencyPoint& corner, double delta) {
    if (const auto* spline = std::get_if<Spline>(&curve)) {
        const auto meaning = detail::checkedSpline(*spline, 0).value();
        if (!meaning.closed) {
            if (const auto line = straightImage(*spline)) {
                const auto foot = nearest(regularLine(*line), pick).value();
                const Point2 displacement = subtract(foot.point, corner.point);
                if (length(displacement) <= delta) {
                    return std::nullopt;
                }
                return keptBySign(dot(displacement, subtract(line->end, line->start)));
            }
            const auto foot = nearest(*spline, pick).value();
            if (length(subtract(foot.point, corner.point)) <= delta) {
                return std::nullopt;
            }
            return foot.position.parameter < corner.position.parameter ? KeptPart::fromStart
                                                                       : KeptPart::toEnd;
        }
        const Point2 displacement = subtract(pick, corner.point);
        for (const auto& kink : detail::corners(meaning)) {
            if (length(subtract(kink.point, corner.point)) <= delta) {
                const auto before = keptBySign(dot(displacement, roundedVector(kink.arriving)));
                const auto after = keptBySign(dot(displacement, roundedVector(kink.leaving)));
                return before == after ? before : std::nullopt;
            }
        }
        if (corner.position.location == Location::atStart) {
            const auto before = keptBySign(dot(displacement, roundedVector(meaning.end.velocity)));
            const auto after = keptBySign(dot(displacement, roundedVector(meaning.start.velocity)));
            return before == after ? before : std::nullopt;
        }
        return keptBySign(dot(displacement, tangentAt(curve, corner)));
    }
    if (const auto* ellipse = std::get_if<Ellipse>(&curve)) {
        const auto meaning = detail::checkedEllipse(*ellipse, 0).value();
        if (meaning.unitArc.span == detail::ArcSpan::whole) {
            return keptBySign(dot(subtract(pick, corner.point), tangentAt(curve, corner)));
        }
        const auto direction = [&](Point2 p) {
            const Point2 relative = subtract(p, ellipse->center);
            return Point2{dot(relative, ellipse->majorAxis) * ellipse->ratio,
                          cross(ellipse->majorAxis, relative)};
        };
        return keptOnArc(meaning.unitArc, direction(corner.point), direction(pick));
    }
    const auto meaning = detail::meaningOf(asCurve(curve));
    if (const auto* arc = std::get_if<detail::ArcMeaning>(&meaning.support);
        arc != nullptr && arc->span != detail::ArcSpan::circle) {
        const Point2 center{exact::quotient(exact::intervalOf(arc->circle.centerX),
                                            exact::intervalOf(arc->circle.weight))
                                .centre,
                            exact::quotient(exact::intervalOf(arc->circle.centerY),
                                            exact::intervalOf(arc->circle.weight))
                                .centre};
        return keptOnArc(*arc, subtract(corner.point, center), subtract(pick, center));
    }
    return keptBySign(dot(subtract(pick, corner.point), tangentAt(curve, corner)));
}

Result<AnyFillet> corner(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                         Point2 pickSecond) {
    auto common = detail::intersectPair(first, Extension::extended, second, Extension::extended);
    if (!common.hasValue()) {
        return common.diagnosis();
    }
    if (common.value().intersections.omittedBeyondDomain != 0) {
        return constructionDiagnosis();
    }
    if (!common.value().intersections.overlaps.empty()) {
        AnyFillet result;
        result.outcome = TangencyOutcome::infinitelyMany;
        return result;
    }
    const auto& points = common.value().intersections.points;
    if (points.empty()) {
        return AnyFillet{};
    }
    const auto chosen =
        std::min_element(points.begin(), points.end(), [&](const auto& a, const auto& b) {
            return score(a.point, pickFirst, pickSecond) < score(b.point, pickFirst, pickSecond);
        });
    AnyFillet result;
    result.outcome = TangencyOutcome::found;
    result.center = chosen->point;
    result.onFirst = {chosen->point, chosen->onFirst};
    result.onSecond = {chosen->point, chosen->onSecond};
    const double delta =
        kRelativeSplineBand *
        std::max({detail::anyMagnitude(first), detail::anyMagnitude(second), std::fabs(pickFirst.x),
                  std::fabs(pickFirst.y), std::fabs(pickSecond.x), std::fabs(pickSecond.y)});
    const auto keepFirst = cornerPart(first, pickFirst, result.onFirst, delta);
    const auto keepSecond = cornerPart(second, pickSecond, result.onSecond, delta);
    if (!keepFirst || !keepSecond) {
        result.outcome = TangencyOutcome::ambiguousPick;
        return result;
    }
    result.keepFirst = *keepFirst;
    result.keepSecond = *keepSecond;
    result.arc = {chosen->point, 0.0, 0.0, 0.0};
    return result;
}

}  // namespace

Result<AnyFillet> fillet(const AnyCurve& first, Point2 pickFirst, const AnyCurve& second,
                         Point2 pickSecond, double radius) {
    if (const auto diagnosis = detail::checkAnyCurve(first, 0)) {
        return *diagnosis;
    }
    if (const auto diagnosis = detail::checkAnyCurve(second, 1)) {
        return *diagnosis;
    }
    if (!std::isfinite(radius) || radius < 0.0) {
        return Diagnosis{DiagnosisCode::invalidValue, 2,
                         "the fillet radius is not finite and non-negative"};
    }
    if (radius > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 2, "the fillet radius is beyond the domain"};
    }
    if (!std::isfinite(pickFirst.x) || !std::isfinite(pickFirst.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, 3, "the first pick is not finite"};
    }
    if (std::fabs(pickFirst.x) > robust::kMaxCoordinate ||
        std::fabs(pickFirst.y) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 3, "the first pick is beyond the domain"};
    }
    if (!std::isfinite(pickSecond.x) || !std::isfinite(pickSecond.y)) {
        return Diagnosis{DiagnosisCode::invalidValue, 4, "the second pick is not finite"};
    }
    if (std::fabs(pickSecond.x) > robust::kMaxCoordinate ||
        std::fabs(pickSecond.y) > robust::kMaxCoordinate) {
        return Diagnosis{DiagnosisCode::outOfDomain, 4, "the second pick is beyond the domain"};
    }
    if (ordinary(first) && ordinary(second)) {
        auto result =
            geom2d::fillet(asCurve(first), pickFirst, asCurve(second), pickSecond, radius);
        return result.hasValue() ? Result<AnyFillet>(widen(result.value()))
                                 : Result<AnyFillet>(result.diagnosis());
    }
    if (radius == 0.0) {
        return corner(first, pickFirst, second, pickSecond);
    }

    const double magnitude = std::max({detail::anyMagnitude(first), detail::anyMagnitude(second),
                                       std::fabs(pickFirst.x), std::fabs(pickFirst.y),
                                       std::fabs(pickSecond.x), std::fabs(pickSecond.y), radius});
    return positiveFillet(first, pickFirst, second, pickSecond, radius,
                          kRelativeSplineBand * magnitude);
}

}  // namespace solid_space::geom2d

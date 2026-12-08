// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "curve_meaning.hpp"
#include "ellipse_meaning.hpp"
#include "solid_space/geom2d/spline_fit.hpp"
#include "solid_space/robust/elementary.hpp"
#include "solid_space/robust/trigonometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>

namespace solid_space::geom2d {
namespace {

Diagnosis at(Diagnosis value, std::size_t input) {
    value.input = input;
    return value;
}

Spline lineSpline(Point2 start, Point2 end, int degree) {
    Spline result;
    result.degree = degree;
    result.knots.insert(result.knots.end(), static_cast<std::size_t>(degree) + 1, 0.0);
    result.knots.insert(result.knots.end(), static_cast<std::size_t>(degree) + 1, 1.0);
    for (int i = 0; i <= degree; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(degree);
        result.controlPoints.push_back(
            {start.x + t * (end.x - start.x), start.y + t * (end.y - start.y)});
    }
    result.weights.assign(result.controlPoints.size(), 1.0);
    return result;
}

// The helpers below report a failure as std::optional<Diagnosis> and write
// the spline to an out parameter: a Result built in this file and copied
// from in the same function trips clang-analyzer, which does not model the
// union inside std::variant (core.uninitialized.Assign, a false positive).
std::optional<Diagnosis> arcSpline(Point2 center, Point2 major, Point2 minor, double start,
                                   double sweep, int degree, Spline& out) {
    const int spans = std::max(1, static_cast<int>(std::ceil(std::fabs(sweep) / kQuarterTurn)));
    const double step = sweep / static_cast<double>(spans);
    Spline result;
    result.degree = 2;
    for (int span = 0; span < spans; ++span) {
        const double a = start + static_cast<double>(span) * step;
        const double b = a + step;
        const double middle = a + 0.5 * step;
        const auto da = robust::sinCos(a);
        const auto dm = robust::sinCos(middle);
        const auto db = robust::sinCos(b);
        const double weight = robust::sinCos(0.5 * step).cosine;
        const auto map = [&](double cosine, double sine) {
            return Point2{center.x + cosine * major.x + sine * minor.x,
                          center.y + cosine * major.y + sine * minor.y};
        };
        const Point2 p0 = map(da.cosine, da.sine);
        const Point2 pm = map(dm.cosine / weight, dm.sine / weight);
        const Point2 p2 = map(db.cosine, db.sine);
        if (span == 0) {
            result.controlPoints.push_back(p0);
            result.weights.push_back(1.0);
        }
        result.controlPoints.push_back(pm);
        result.controlPoints.push_back(p2);
        result.weights.push_back(weight);
        result.weights.push_back(1.0);
    }
    for (int i = 0; i <= spans; ++i) {
        const int copies = (i == 0 || i == spans) ? 3 : 2;
        result.knots.insert(result.knots.end(), static_cast<std::size_t>(copies),
                            static_cast<double>(i) * std::fabs(step));
    }
    if (degree > 2) {
        const auto elevated = elevateDegree(result, degree);
        if (!elevated.hasValue()) {
            return elevated.diagnosis();
        }
        out = elevated.value();
        return std::nullopt;
    }
    out = std::move(result);
    return std::nullopt;
}

void reverseSpline(Spline& spline) {
    const auto p = static_cast<std::size_t>(spline.degree);
    const double first = spline.knots[p];
    const double last = spline.knots[spline.controlPoints.size()];
    std::ranges::reverse(spline.controlPoints);
    std::ranges::reverse(spline.weights);
    std::ranges::reverse(spline.knots);
    for (double& knot : spline.knots) {
        knot = first + last - knot;
    }
}

std::optional<Diagnosis> prepared(const ChainPiece& piece, int degree, std::size_t input,
                                  Spline& out) {
    return std::visit(
        [&](const auto& curve) -> std::optional<Diagnosis> {
            using T = std::decay_t<decltype(curve)>;
            if constexpr (std::is_same_v<T, Spline>) {
                const auto closed = isClosed(curve);
                if (!closed.hasValue()) {
                    return at(closed.diagnosis(), input);
                }
                if (closed.value()) {
                    return Diagnosis{DiagnosisCode::invalidValue, input, "the piece is closed"};
                }
                const auto p = static_cast<std::size_t>(curve.degree);
                const double first = curve.knots[p];
                const double last = curve.knots[curve.controlPoints.size()];
                auto clamped = part(curve, {Location::atStart, first}, {Location::atEnd, last});
                if (!clamped.hasValue()) {
                    return at(clamped.diagnosis(), input);
                }
                out = clamped.value();
                if (out.degree < degree) {
                    const auto elevated = elevateDegree(out, degree);
                    if (!elevated.hasValue()) {
                        return at(elevated.diagnosis(), input);
                    }
                    out = elevated.value();
                }
                if (piece.reversed) {
                    reverseSpline(out);
                }
                return std::nullopt;
            } else if constexpr (std::is_same_v<T, Ellipse>) {
                const auto meaning = detail::checkedEllipse(curve, input);
                if (!meaning.hasValue()) {
                    return meaning.diagnosis();
                }
                const auto ends = endpoints(curve);
                double sweep = std::fmod(curve.endParameter, kFullTurn) -
                               std::fmod(curve.startParameter, kFullTurn);
                while (sweep <= 0.0) {
                    sweep += kFullTurn;
                }
                if (sweep > kFullTurn) {
                    sweep -= kFullTurn;
                }
                if (meaning.value().unitArc.span == detail::ArcSpan::whole) {
                    return Diagnosis{DiagnosisCode::invalidValue, input, "the piece is closed"};
                }
                const Point2 minor{-curve.ratio * curve.majorAxis.y,
                                   curve.ratio * curve.majorAxis.x};
                if (piece.reversed) {
                    sweep = -sweep;
                }
                if (const auto failure =
                        arcSpline(curve.center, curve.majorAxis, minor,
                                  piece.reversed ? curve.endParameter : curve.startParameter, sweep,
                                  degree, out)) {
                    return at(*failure, input);
                }
                out.controlPoints.front() = piece.reversed ? ends.value().end : ends.value().start;
                out.controlPoints.back() = piece.reversed ? ends.value().start : ends.value().end;
                return std::nullopt;
            } else {
                const Curve plain = curve;
                const auto meaning = detail::checkedMeaning(plain, input);
                if (!meaning.hasValue()) {
                    return meaning.diagnosis();
                }
                const auto ends = endpoints(plain);
                const Point2 start = piece.reversed ? ends.value().end : ends.value().start;
                const Point2 end = piece.reversed ? ends.value().start : ends.value().end;
                if constexpr (std::is_same_v<T, Segment>) {
                    out = lineSpline(start, end, degree);
                    return std::nullopt;
                } else if constexpr (std::is_same_v<T, PolylineSegment>) {
                    if (curve.bulge == 0.0) {
                        out = lineSpline(start, end, degree);
                        return std::nullopt;
                    }
                    const double bulge = piece.reversed ? -curve.bulge : curve.bulge;
                    const double dx = end.x - start.x;
                    const double dy = end.y - start.y;
                    const double sweep = 4.0 * robust::atan2(bulge, 1.0);
                    const double chord = robust::hypot(dx, dy);
                    const double radius = chord * (1.0 + bulge * bulge) / (4.0 * std::fabs(bulge));
                    const double factor = (1.0 - bulge * bulge) / (4.0 * bulge);
                    const Point2 center{0.5 * (start.x + end.x) - factor * dy,
                                        0.5 * (start.y + end.y) + factor * dx};
                    const double angle = robust::atan2(start.y - center.y, start.x - center.x);
                    if (const auto failure = arcSpline(center, {radius, 0.0}, {0.0, radius}, angle,
                                                       sweep, degree, out)) {
                        return at(*failure, input);
                    }
                    out.controlPoints.front() = start;
                    out.controlPoints.back() = end;
                    return std::nullopt;
                } else {
                    const auto& arc = std::get<detail::ArcMeaning>(meaning.value().support);
                    if (arc.span == detail::ArcSpan::whole) {
                        return Diagnosis{DiagnosisCode::invalidValue, input, "the piece is closed"};
                    }
                    const double sweep = piece.reversed ? -curve.sweep : curve.sweep;
                    const double startAngle =
                        piece.reversed ? curve.startAngle + curve.sweep : curve.startAngle;
                    if (const auto failure =
                            arcSpline(curve.center, {curve.radius, 0.0}, {0.0, curve.radius},
                                      startAngle, sweep, degree, out)) {
                        return at(*failure, input);
                    }
                    out.controlPoints.front() = start;
                    out.controlPoints.back() = end;
                    return std::nullopt;
                }
            }
        },
        piece.curve);
}

}  // namespace

Result<Spline> joinToSpline(std::span<const ChainPiece> pieces) {
    if (pieces.empty()) {
        return Diagnosis{DiagnosisCode::invalidValue, 0, "the chain is empty"};
    }
    // Validate in input order before one piece can affect the preparation of
    // an earlier one (in particular through an invalid spline degree).
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        Spline unused;
        if (const auto failure = prepared(pieces[i], 3, i, unused)) {
            return *failure;
        }
    }
    int degree = 3;
    for (const auto& piece : pieces) {
        if (const auto* spline = std::get_if<Spline>(&piece.curve)) {
            degree = std::max(degree, spline->degree);
        }
    }
    bool rational = false;
    for (const auto& piece : pieces) {
        const auto* spline = std::get_if<Spline>(&piece.curve);
        rational = rational || spline == nullptr || !spline->weights.empty();
    }
    std::vector<Spline> parts(pieces.size());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (const auto failure = prepared(pieces[i], degree, i, parts[i])) {
            return *failure;
        }
    }
    Spline result = std::move(parts.front());
    if (result.weights.empty()) {
        result.weights.assign(result.controlPoints.size(), 1.0);
    }
    double offset = result.knots[result.controlPoints.size()];
    for (std::size_t n = 1; n < parts.size(); ++n) {
        auto& next = parts[n];
        if (next.weights.empty()) {
            next.weights.assign(next.controlPoints.size(), 1.0);
        }
        const double factor = result.weights.back() / next.weights.front();
        for (double& weight : next.weights) {
            weight *= factor;
        }
        if (std::holds_alternative<Segment>(pieces[n].curve)) {
            next = lineSpline(result.controlPoints.back(), next.controlPoints.back(), degree);
            for (double& weight : next.weights) {
                weight *= factor;
            }
        } else {
            next.controlPoints.front() = result.controlPoints.back();
        }
        const double first = next.knots[static_cast<std::size_t>(degree)];
        const double shift = offset - first;
        const double nextLast = next.knots[next.controlPoints.size()] + shift;
        if (std::fabs(nextLast) > robust::kMaxCoordinate) {
            return Diagnosis{DiagnosisCode::outOfDomain, n,
                             "a knot is beyond robust::kMaxCoordinate"};
        }
        result.knots.resize(result.knots.size() - 1);
        result.knots.insert(result.knots.end(), next.knots.begin() + degree + 1, next.knots.end());
        for (auto it =
                 result.knots.end() - static_cast<std::ptrdiff_t>(
                                          next.knots.size() - static_cast<std::size_t>(degree) - 1);
             it != result.knots.end(); ++it) {
            *it += shift;
        }
        result.controlPoints.insert(result.controlPoints.end(), next.controlPoints.begin() + 1,
                                    next.controlPoints.end());
        result.weights.insert(result.weights.end(), next.weights.begin() + 1, next.weights.end());
        offset = result.knots[result.controlPoints.size()];
    }
    if (!rational) {
        result.weights.clear();
    } else {
        const auto [minimum, maximum] = std::ranges::minmax_element(result.weights);
        if (!std::isfinite(*maximum) ||
            (*maximum > kMaxSplineWeightRatio * *minimum &&
             *maximum - kMaxSplineWeightRatio * *minimum > kRelativeSplineBand * *maximum)) {
            return Diagnosis{DiagnosisCode::invalidValue, 0,
                             "the largest weight is more than kMaxSplineWeightRatio times the "
                             "smallest"};
        }
    }
    return result;
}

}  // namespace solid_space::geom2d

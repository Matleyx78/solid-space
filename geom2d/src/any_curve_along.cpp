// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

#include "any_pairs.hpp"
#include "carriers.hpp"
#include "curve_meaning.hpp"
#include "ellipse_conic.hpp"
#include "ellipse_meaning.hpp"
#include "exact/quadratic.hpp"
#include "positions.hpp"
#include "solid_space/geom2d/any_curve.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace solid_space::geom2d {
namespace {

struct PendingCut {
    AnyCut cut;
    detail::ExactCommonPoint exact;
    double band = 0.0;
    double order = 0.0;
    const AnyCurve* cutter = nullptr;
    std::size_t cutterIndex = 0;
    // For an EllipseRoot on a circular host: its parameter on the host's
    // rational form, or infinity (the one point that form misses).
    std::optional<exact::RealRoot> onCircle;
};

bool isPlainCurve(const AnyCurve& curve) {
    return !std::holds_alternative<Ellipse>(curve) && !std::holds_alternative<Spline>(curve);
}

Curve asCurve(const AnyCurve& curve) {
    return std::visit(
        [](const auto& value) -> Curve {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Ellipse> || std::is_same_v<T, Spline>) {
                return Segment{};
            } else {
                return value;
            }
        },
        curve);
}

AnyPosition asAnyPosition(const CurvePosition& position) {
    return {position.location, position.station};
}

AnyHostIntersections asAnyResult(const HostIntersections& plain) {
    AnyHostIntersections result;
    result.omittedBeyondDomain = plain.omittedBeyondDomain;
    result.skipped = plain.skipped;
    for (const auto& cut : plain.cuts) {
        AnyCut converted{cut.point, asAnyPosition(cut.onHost), {}};
        for (const auto& contact : cut.cutters) {
            converted.cutters.push_back(
                {contact.cutter, contact.contact, asAnyPosition(contact.onCutter)});
        }
        result.cuts.push_back(std::move(converted));
    }
    for (const auto& item : plain.overlaps) {
        const auto convertEnd = [](const OverlapEnd& end) {
            return AnyOverlapEnd{end.point, asAnyPosition(end.onFirst),
                                 asAnyPosition(end.onSecond)};
        };
        result.overlaps.push_back(
            {item.cutter,
             {item.overlap.whole, convertEnd(item.overlap.from), convertEnd(item.overlap.to)}});
    }
    return result;
}

double orderOnHost(const AnyCurve& host, const AnyPosition& position) {
    if (const auto* ellipse = std::get_if<Ellipse>(&host)) {
        double value = position.parameter - detail::reducedParameter(ellipse->startParameter);
        if (value < 0.0) {
            value += kFullTurn;
        }
        return value;
    }
    return position.parameter;
}

bool sameDouble(double first, double second) {
    return std::bit_cast<std::uint64_t>(first) == std::bit_cast<std::uint64_t>(second);
}

robust::Sign negate(robust::Sign sign) {
    return static_cast<robust::Sign>(-static_cast<int>(sign));
}

struct CircularHost {
    detail::CircleSupport support;
    detail::ExactVector axis;
    detail::RationalEllipse form;
};

std::optional<CircularHost> circularHost(const AnyCurve& host) {
    if (!isPlainCurve(host)) {
        return std::nullopt;
    }
    const auto meaning = detail::checkedMeaning(asCurve(host), 0).value();
    const auto* arc = std::get_if<detail::ArcMeaning>(&meaning.support);
    if (arc == nullptr) {
        return std::nullopt;
    }
    const auto& circle = arc->circle;
    // Circle and Arc have a dyadic radius. A curved piece instead has a
    // rational centre and a known dyadic point: its start supplies an axis
    // of exactly the right length, without constructing a rounded radius.
    const auto axis = std::visit(
        [&](const auto& value) -> detail::ExactVector {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Circle> || std::is_same_v<T, Arc>) {
                return {exact::Dyadic(value.radius), exact::Dyadic{}};
            } else if constexpr (std::is_same_v<T, PolylineSegment>) {
                return {exact::Dyadic(value.start.x) * circle.weight - circle.centerX,
                        exact::Dyadic(value.start.y) * circle.weight - circle.centerY};
            } else {
                return {};
            }
        },
        host);
    // Numerators describe the circle scaled by its homogeneous weight.
    // Dividing the rational form by that weight recovers the exact host.
    auto form = detail::rationalForm(
        {{circle.centerX, circle.centerY}, axis, {-axis.y, axis.x}, circle.radiusSquared});
    form.weight = form.weight * circle.weight;
    return CircularHost{circle, axis, std::move(form)};
}

std::optional<exact::RealRoot> parameterOnCircle(const detail::EllipseRoot& point,
                                                 const detail::RationalEllipse& source,
                                                 const CircularHost& host,
                                                 const std::vector<exact::RealRoot>& roots) {
    const auto qx = source.x * host.support.weight - source.weight * host.support.centerX;
    const auto qy = source.y * host.support.weight - source.weight * host.support.centerY;
    const auto numerator = qy * host.axis.x - qx * host.axis.y;
    const auto denominator =
        source.weight * host.support.radiusSquared + qx * host.axis.x + qy * host.axis.y;
    // The inverse of the host's rational form is cross(axis, q) /
    // (radiusSquared * source.weight + dot(axis, q)). Its denominator is
    // positive except at the missing point, where it is exactly zero.
    if (exact::signAt(denominator, point.parameter) == robust::Sign::zero) {
        return std::nullopt;
    }
    const auto found = std::ranges::find_if(roots, [&](const auto& root) {
        const auto lower = exact::signAt(numerator - denominator * root.lower(), point.parameter);
        if (root.isExact()) {
            return lower == robust::Sign::zero;
        }
        const auto upper = exact::signAt(numerator - denominator * root.upper(), point.parameter);
        return lower == robust::Sign::positive && upper == robust::Sign::negative;
    });
    // The source point is on both carriers, so its inverse belongs to one
    // and only one of the trace's disjoint isolating intervals. Selecting
    // that interval uses only degree-two signs, never rounded coordinates.
    assert(found != roots.end());
    return *found;
}

struct RootDirection {
    exact::Polynomial x;
    exact::Polynomial y;
    exact::RealRoot parameter;
};

RootDirection rootDirection(const PendingCut& cut, const detail::EllipseRoot& root,
                            const Ellipse& host) {
    const AnyCurve& source = root.input == 0 ? AnyCurve{host} : *cut.cutter;
    const auto sourceMeaning = detail::checkedEllipse(std::get<Ellipse>(source), 0).value();
    const auto hostMeaning = detail::checkedEllipse(host, 0).value();
    const auto form = detail::rationalForm(sourceMeaning.support);
    const auto fromCenterX = form.x - (form.weight * hostMeaning.support.center.x);
    const auto fromCenterY = form.y - (form.weight * hostMeaning.support.center.y);
    return {
        (fromCenterX * hostMeaning.support.minor.y) - (fromCenterY * hostMeaning.support.minor.x),
        (fromCenterY * hostMeaning.support.major.x) - (fromCenterX * hostMeaning.support.major.y),
        root.parameter};
}

detail::ExactPoint pointDirection(const detail::ExactPoint& point, const Ellipse& host) {
    const auto meaning = detail::checkedEllipse(host, 0).value();
    const auto transform = [&meaning](const detail::ExactVector& vector) {
        return detail::ExactVector{
            (vector.x * meaning.support.minor.y) - (vector.y * meaning.support.minor.x),
            (meaning.support.major.x * vector.y) - (meaning.support.major.y * vector.x)};
    };
    detail::ExactPoint result;
    const detail::ExactVector fromCenter{
        point.rational.x - meaning.support.center.x * point.weight,
        point.rational.y - meaning.support.center.y * point.weight};
    result.rational = transform(fromCenter);
    result.radical = transform(point.radical);
    result.radicand = point.radicand;
    result.weight = point.weight;
    return result;
}

robust::Sign signAtQuadratic(const exact::Polynomial& rational, const exact::Polynomial& radical,
                             const exact::Dyadic& radicand, const exact::RealRoot& root) {
    const auto a = exact::signAt(rational, root);
    const auto b = exact::signAt(radical, root);
    if (b == robust::Sign::zero || radicand.isZero()) {
        return a;
    }
    if (a == robust::Sign::zero || a == b) {
        return b;
    }
    const auto squared = (rational * rational) - (radical * radical * radicand);
    const auto magnitude = exact::signAt(squared, root);
    return a == robust::Sign::positive ? magnitude : negate(magnitude);
}

robust::Sign compareMixedOnEllipse(const RootDirection& root, const detail::ExactPoint& point,
                                   const Ellipse& host, bool rootFirst) {
    const auto direction = pointDirection(point, host);
    const auto crossRational = (root.x * direction.rational.y) - (root.y * direction.rational.x);
    const auto crossRadical = (root.x * direction.radical.y) - (root.y * direction.radical.x);
    auto cross = signAtQuadratic(crossRational, crossRadical, direction.radicand, root.parameter);
    if (!rootFirst) {
        cross = negate(cross);
    }
    const auto meaning = detail::checkedEllipse(host, 0).value();
    const auto sectorOfRoot = [&] {
        const auto& start = meaning.unitArc.startDirection;
        return detail::sectorOf(
            exact::signAt((root.y * start.x) - (root.x * start.y), root.parameter),
            exact::signAt((root.x * start.x) + (root.y * start.y), root.parameter));
    };
    const auto sectorOfPoint = [&] {
        const auto& start = meaning.unitArc.startDirection;
        return detail::sectorOf(
            exact::signOf((direction.rational.y * start.x) - (direction.rational.x * start.y),
                          (direction.radical.y * start.x) - (direction.radical.x * start.y),
                          direction.radicand),
            exact::signOf((direction.rational.x * start.x) + (direction.rational.y * start.y),
                          (direction.radical.x * start.x) + (direction.radical.y * start.y),
                          direction.radicand));
    };
    const auto firstSector = rootFirst ? sectorOfRoot() : sectorOfPoint();
    const auto secondSector = rootFirst ? sectorOfPoint() : sectorOfRoot();
    return detail::compareTurns(firstSector, secondSector, cross);
}

bool sameExact(const PendingCut& first, const PendingCut& second, const AnyCurve& host) {
    // One cutter keeps every one of its intersections with the host, even
    // when two of them also lie on the same carrier.
    if (first.cutterIndex == second.cutterIndex) {
        return false;
    }
    const auto* a = std::get_if<detail::ExactPoint>(&first.exact);
    const auto* b = std::get_if<detail::ExactPoint>(&second.exact);
    if (a != nullptr && b != nullptr) {
        return detail::samePoint(*a, *b);
    }
    const auto* rootA = std::get_if<detail::EllipseRoot>(&first.exact);
    const auto* rootB = std::get_if<detail::EllipseRoot>(&second.exact);
    if (std::holds_alternative<Ellipse>(host) && rootA != nullptr && rootB != nullptr &&
        rootA->input == 0 && rootB->input == 0) {
        return exact::compare(rootA->parameter, rootB->parameter) == robust::Sign::zero;
    }
    const auto pointEqualsRoot = [](const detail::ExactPoint& point,
                                    const detail::EllipseRoot& root, const AnyCurve& rootCutter) {
        const auto* ellipse = std::get_if<Ellipse>(&rootCutter);
        if (ellipse == nullptr || root.input != 1) {
            return false;
        }
        const auto meaning = detail::checkedEllipse(*ellipse, 0).value();
        const auto form = detail::rationalForm(meaning.support);
        const auto equalCoordinate = [&](const exact::Polynomial& coordinate,
                                         const exact::Dyadic& rational,
                                         const exact::Dyadic& radical) {
            const auto rationalPart = (coordinate * point.weight) - (form.weight * rational);
            const auto radicalPart = form.weight * -radical;
            return signAtQuadratic(rationalPart, radicalPart, point.radicand, root.parameter) ==
                   robust::Sign::zero;
        };
        return equalCoordinate(form.x, point.rational.x, point.radical.x) &&
               equalCoordinate(form.y, point.rational.y, point.radical.y);
    };
    if (a != nullptr && rootB != nullptr && first.cutter != nullptr && second.cutter != nullptr) {
        return pointEqualsRoot(*a, *rootB, *second.cutter);
    }
    if (b != nullptr && rootA != nullptr && first.cutter != nullptr && second.cutter != nullptr) {
        return pointEqualsRoot(*b, *rootA, *first.cutter);
    }
    if (rootA != nullptr && rootB != nullptr && first.cutter != nullptr &&
        second.cutter != nullptr) {
        // Both roots now use the same host variable. Infinity denotes a
        // single exact point too; no rounded bit decides either outcome.
        if (!first.onCircle || !second.onCircle) {
            return !first.onCircle && !second.onCircle;
        }
        return exact::compare(*first.onCircle, *second.onCircle) == robust::Sign::zero;
    }
    if (a != nullptr || b != nullptr || rootA != nullptr || rootB != nullptr) {
        return false;
    }
    return sameDouble(first.cut.point.x, second.cut.point.x) &&
           sameDouble(first.cut.point.y, second.cut.point.y);
}

std::optional<robust::Sign> compareExactlyOnEllipse(const PendingCut& first,
                                                    const PendingCut& second,
                                                    const Ellipse& ellipse) {
    const auto* rootA = std::get_if<detail::EllipseRoot>(&first.exact);
    const auto* rootB = std::get_if<detail::EllipseRoot>(&second.exact);
    const auto* pointA = std::get_if<detail::ExactPoint>(&first.exact);
    const auto* pointB = std::get_if<detail::ExactPoint>(&second.exact);
    if (pointA != nullptr && pointB != nullptr) {
        const auto meaning = detail::checkedEllipse(ellipse, 0).value();
        auto unitMeaning = detail::checkedMeaning(Circle{{0.0, 0.0}, 1.0}, 0).value();
        std::get<detail::ArcMeaning>(unitMeaning.support) = meaning.unitArc;
        return detail::compareAlong(unitMeaning, pointDirection(*pointA, ellipse),
                                    pointDirection(*pointB, ellipse));
    }
    if (rootA != nullptr && pointB != nullptr) {
        return compareMixedOnEllipse(rootDirection(first, *rootA, ellipse), *pointB, ellipse, true);
    }
    if (pointA != nullptr && rootB != nullptr) {
        return compareMixedOnEllipse(rootDirection(second, *rootB, ellipse), *pointA, ellipse,
                                     false);
    }
    if (rootA == nullptr || rootB == nullptr || rootA->input != 0 || rootB->input != 0) {
        return std::nullopt;
    }
    const auto meaning = detail::checkedEllipse(ellipse, 0).value();
    const auto form = detail::rationalForm(meaning.support);
    const auto dx = form.x - (form.weight * meaning.support.center.x);
    const auto dy = form.y - (form.weight * meaning.support.center.y);
    const auto& start = meaning.unitArc.startDirection;
    const auto cross = (dy * start.x) - (dx * start.y);
    const auto dot = (dx * start.x) + (dy * start.y);
    const auto sector = [&](const detail::EllipseRoot& root) {
        return detail::sectorOf(exact::signAt(cross, root.parameter),
                                exact::signAt(dot, root.parameter));
    };
    const auto sectorA = sector(*rootA);
    const auto sectorB = sector(*rootB);
    if (sectorA != sectorB) {
        return detail::compareTurns(sectorA, sectorB, robust::Sign::zero);
    }
    return exact::compare(rootA->parameter, rootB->parameter);
}

bool sameSplinePassage(const PendingCut& first, const PendingCut& second) {
    const double coordinate =
        std::max({std::fabs(first.cut.point.x), std::fabs(first.cut.point.y),
                  std::fabs(second.cut.point.x), std::fabs(second.cut.point.y)});
    const double band = 2.0 * std::max({first.band, second.band, kRelativeSplineBand * coordinate});
    const double dx = first.cut.point.x - second.cut.point.x;
    const double dy = first.cut.point.y - second.cut.point.y;
    if (std::hypot(dx, dy) > band) {
        return false;
    }
    const double parameterScale = std::max(
        {1.0, std::fabs(first.cut.onHost.parameter), std::fabs(second.cut.onHost.parameter)});
    return std::fabs(first.cut.onHost.parameter - second.cut.onHost.parameter) <=
           2.0 * kRelativeNearestError * parameterScale;
}

bool before(const PendingCut& first, const PendingCut& second, const AnyCurve& host) {
    if (first.cut.onHost.location != second.cut.onHost.location) {
        return first.cut.onHost.location < second.cut.onHost.location;
    }
    const auto* ellipse = std::get_if<Ellipse>(&host);
    if (ellipse != nullptr) {
        if (const auto comparison = compareExactlyOnEllipse(first, second, *ellipse)) {
            return *comparison == robust::Sign::negative;
        }
    }
    return first.order < second.order;
}

bool before(const AnyCutterOverlap& first, const AnyCutterOverlap& second, const AnyCurve& host) {
    const auto& a = first.overlap.from.onFirst;
    const auto& b = second.overlap.from.onFirst;
    if (a.location != b.location) {
        return a.location < b.location;
    }
    const double ao = orderOnHost(host, a);
    const double bo = orderOnHost(host, b);
    return ao < bo || (ao == bo && first.cutter < second.cutter);
}

}  // namespace

AnyCurve toAnyCurve(const Curve& curve) {
    return std::visit([](const auto& value) -> AnyCurve { return value; }, curve);
}

Result<AnyHostIntersections> intersectAlong(const AnyCurve& host, Extension hostExtension,
                                            std::span<const AnyCurve> cutters,
                                            Extension cutterExtension) {
    if (isPlainCurve(host) && std::all_of(cutters.begin(), cutters.end(), isPlainCurve)) {
        std::vector<Curve> plainCutters;
        plainCutters.reserve(cutters.size());
        for (const auto& cutter : cutters) {
            plainCutters.push_back(asCurve(cutter));
        }
        const auto plain =
            intersectAlong(asCurve(host), hostExtension, plainCutters, cutterExtension);
        if (!plain.hasValue()) {
            return plain.diagnosis();
        }
        return asAnyResult(plain.value());
    }
    if (const auto diagnosis = detail::checkAnyCurve(host, 0)) {
        return *diagnosis;
    }

    AnyHostIntersections result;
    std::vector<PendingCut> pending;
    const bool splineHost = std::holds_alternative<Spline>(host);
    const auto circle = circularHost(host);
    for (std::size_t cutter = 0; cutter < cutters.size(); ++cutter) {
        auto pair = detail::intersectPair(host, hostExtension, cutters[cutter], cutterExtension);
        if (!pair.hasValue()) {
            auto diagnosis = pair.diagnosis();
            diagnosis.input = cutter + 1;
            result.skipped.push_back({cutter, std::move(diagnosis)});
            continue;
        }
        const auto& value = pair.value();
        result.omittedBeyondDomain += value.intersections.omittedBeyondDomain;
        std::optional<detail::RationalEllipse> source;
        std::vector<exact::RealRoot> circleRoots;
        if (circle && std::ranges::any_of(value.exactPoints, [](const auto& point) {
                return std::holds_alternative<detail::EllipseRoot>(point);
            })) {
            const auto meaning =
                detail::checkedEllipse(std::get<Ellipse>(cutters[cutter]), 0).value();
            source = detail::rationalForm(meaning.support);
            circleRoots =
                exact::realRoots(detail::traceOfEllipse(circle->form, meaning.support).equation);
        }
        for (std::size_t point = 0; point < value.intersections.points.size(); ++point) {
            const auto& found = value.intersections.points[point];
            PendingCut item;
            item.cut.point = found.point;
            item.cut.onHost = found.onFirst;
            item.cut.cutters.push_back({cutter, found.contact, found.onSecond});
            if (value.exact) {
                item.exact = value.exactPoints[point];
            }
            if (source) {
                if (const auto* root = std::get_if<detail::EllipseRoot>(&item.exact)) {
                    item.onCircle = parameterOnCircle(*root, *source, *circle, circleRoots);
                }
            }
            item.band = value.band;
            item.order = orderOnHost(host, found.onFirst);
            item.cutter = &cutters[cutter];
            item.cutterIndex = cutter;
            pending.push_back(std::move(item));
        }
        for (const auto& overlap : value.intersections.overlaps) {
            result.overlaps.push_back({cutter, overlap});
        }
    }

    std::stable_sort(
        pending.begin(), pending.end(),
        [&host](const PendingCut& a, const PendingCut& b) { return before(a, b, host); });
    std::vector<PendingCut> representatives;
    std::vector<std::vector<PendingCut>> mergedPoints;
    for (auto& item : pending) {
        std::size_t match = representatives.size();
        for (std::size_t i = 0; i < representatives.size(); ++i) {
            if (representatives[i].cut.onHost.location != item.cut.onHost.location) {
                continue;
            }
            const bool banded = splineHost || representatives[i].band != 0.0 || item.band != 0.0;
            const auto* ellipse = std::get_if<Ellipse>(&host);
            const bool sameOnEllipse = ellipse != nullptr && !banded &&
                                       std::ranges::any_of(mergedPoints[i], [&](const auto& point) {
                                           const auto comparison =
                                               compareExactlyOnEllipse(point, item, *ellipse);
                                           return comparison && *comparison == robust::Sign::zero;
                                       });
            const bool sameOffEllipse =
                ellipse == nullptr && !banded &&
                std::ranges::any_of(mergedPoints[i], [&](const auto& point) {
                    return sameExact(point, item, host);
                });
            if (sameOnEllipse || sameOffEllipse ||
                (banded && sameSplinePassage(representatives[i], item))) {
                match = i;
                break;
            }
        }
        if (match == representatives.size()) {
            representatives.push_back(item);
            mergedPoints.push_back({item});
            result.cuts.push_back(std::move(item.cut));
        } else {
            mergedPoints[match].push_back(item);
            result.cuts[match].cutters.push_back(item.cut.cutters.front());
        }
    }
    for (auto& cut : result.cuts) {
        std::stable_sort(cut.cutters.begin(), cut.cutters.end(),
                         [](const auto& a, const auto& b) { return a.cutter < b.cutter; });
    }
    std::stable_sort(result.overlaps.begin(), result.overlaps.end(),
                     [&host](const auto& a, const auto& b) { return before(a, b, host); });
    return result;
}

}  // namespace solid_space::geom2d

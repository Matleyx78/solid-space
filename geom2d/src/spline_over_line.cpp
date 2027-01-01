// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The stretches of a spline over a line (spline_over_line.hpp).
//
// The zeros of the height. On an arc h W is a polynomial with exact Bernstein
// coefficients. In the open interval they have as many zeros as the changes of
// sign among the coefficients (the zero ones left out), or an even number less:
// Descartes' rule. So with no change there is none, with one change exactly one,
// where the height changes sign, and an end is a zero only if its coefficient is.
// A piece with more changes is halved. The changes of the two halves are not
// more than those of the whole, so few pieces at a time are left: only those
// about zeros that are close together, or about a multiple one.
//
// The end of the division. A piece whose points lie within kLocated M of each
// other is not halved: with opposite signs at its ends any point of it is a
// crossing within the error below, otherwise the zeros in it are an even number
// of crossings at one place, and change nothing. So the depth is at most
// log2(speed / (kLocated M)), about 70 with the weights as far apart as they may
// be, whatever the knots and however close to the line the spline runs.
//
// The rounding of a crossing (LineCrossing::error). The exact point is C(s*),
// with |s - s*| at most kLocated M over the speed of the arc, so within 2^-49 M
// of C(s). In doubles s moves by at most 2^-54, and C(s) by 2^-51 M on an arc
// that is not faster than kSlow M; the point is evaluated within kEvaluated M, or
// exactly and then rounded. In all kCrossingError M = 1.25 * 2^-48 M, with M the
// magnitude of the spline. The foot on the line is exact, and no farther from the
// crossing, which lies on the line.

#include "spline_over_line.hpp"

#include "exact/interval.hpp"
#include "positions.hpp"
#include "side_region.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Interval;

// The parts of kCrossingError: where a crossing is located on the spline, and
// where the point is evaluated.
constexpr double kLocated = 0x1p-49;
constexpr double kEvaluated = 0x1.4p-49;
// The largest speed of an arc, in parts of M, for a parameter to be rounded.
constexpr double kSlow = 8.0;
// The steps to guess a crossing in doubles before its signs are checked.
constexpr int kGuessSteps = 24;
// The most halvings to locate it: far beyond what the weights of a spline ask.
constexpr int kMaxHalvings = 200;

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

Point2 centreOf(const Box& box) {
    return {(0.5 * box.minX) + (0.5 * box.maxX), (0.5 * box.minY) + (0.5 * box.maxY)};
}

// a (1 - s) + b s, for the kinds of coefficients below.
double blend(double a, double b, double s) {
    return ((1.0 - s) * a) + (s * b);
}

Interval blend(const Interval& a, const Interval& b, const Interval& s) {
    return ((exact::intervalOf(1.0) - s) * a) + (s * b);
}

Dyadic blend(const Dyadic& a, const Dyadic& b, const Dyadic& s) {
    return a + ((b - a) * s);
}

ExactControl blend(const ExactControl& a, const ExactControl& b, const Dyadic& s) {
    return {blend(a.x, b.x, s), blend(a.y, b.y, s), blend(a.w, b.w, s)};
}

Dyadic middleOf(const Dyadic& a, const Dyadic& b) {
    return (a + b).timesPowerOfTwo(-1);
}

ExactControl middleOf(const ExactControl& a, const ExactControl& b) {
    return {middleOf(a.x, b.x), middleOf(a.y, b.y), middleOf(a.w, b.w)};
}

// De Casteljau's algorithm: the value at s of the polynomial with these
// Bernstein coefficients on [0, 1].
template <typename Value, typename Parameter>
Value valueAt(std::vector<Value> values, const Parameter& s) {
    for (std::size_t count = values.size() - 1; count > 0; --count) {
        for (std::size_t k = 0; k < count; ++k) {
            values[k] = blend(values[k], values[k + 1], s);
        }
    }
    return values.front();
}

// The same polynomial on the two halves of [0, 1]: exact, with sums and shifts.
template <typename Value>
std::array<std::vector<Value>, 2> halved(std::vector<Value> values) {
    std::vector<Value> lower;
    lower.reserve(values.size());
    lower.push_back(values.front());
    for (std::size_t count = values.size() - 1; count > 0; --count) {
        for (std::size_t k = 0; k < count; ++k) {
            values[k] = middleOf(values[k], values[k + 1]);
        }
        lower.push_back(values.front());
    }
    return {std::move(lower), std::move(values)};
}

ExactPoint pointAt(const SplineArc& arc, const Dyadic& s) {
    if (s.isZero()) {
        return pointOf(arc.controls.front());
    }
    if (compare(s, kOne) == Sign::zero) {
        return pointOf(arc.controls.back());
    }
    return pointOf(valueAt(arc.controls, s));
}

// The sign of the coefficients of a polynomial next to the two ends of [0, 1],
// and how many times it changes in between. Zeros are left out: with no other
// coefficient all is zero.
struct Variations {
    Sign first = Sign::zero;
    Sign last = Sign::zero;
    int changes = 0;

    void add(Sign sign) {
        if (sign == Sign::zero) {
            return;
        }
        if (first == Sign::zero) {
            first = sign;
        } else if (sign != last) {
            ++changes;
        }
        last = sign;
    }
};

// The height over a line along the arcs of one spline. On an arc h W is the
// polynomial with the Bernstein coefficients U x (A - S W), for its homogeneous
// control points (A, W), with U the exact vector of the line; h is |U| times the
// distance.
class SplineHeight {
public:
    SplineHeight(const LineMeaning& line, double magnitude)
        : m_start(exactVector(line.start)),
          m_along(minus(exactVector(line.end), m_start)),
          m_length(dot(m_along, m_along)),
          m_x(exact::intervalOf(m_along.x)),
          m_y(exact::intervalOf(m_along.y)),
          m_magnitude(magnitude) {}

    // The stretches of an arc, in the order of its own parameter.
    [[nodiscard]] std::vector<HeightStretch> stretchesOf(const SplineArc& arc) const {
        const auto quick = intervalsOf(arc);
        if (const auto signs = certainVariations(quick); signs && signs->changes <= 1) {
            if (signs->changes == 0) {
                return {};
            }
            return {crossed(*signs, crossingAt(arc, zeroOf(arc, quick, signs->first)))};
        }
        auto heights = heightsOf(arc);
        if (variationsOf(heights).first == Sign::zero) {
            // Along the line: a leg between two nodes of height zero.
            return {{{Sign::zero, pointAt(arc, {})}, {Sign::zero, pointAt(arc, kOne)}, {}}};
        }
        return divided(arc, std::move(heights));
    }

private:
    // The stretch [start, start + 2^-depth] of an arc, with the coefficients of
    // h W on it.
    struct Piece {
        Dyadic start;
        std::int64_t depth = 0;
        std::vector<Dyadic> heights;

        [[nodiscard]] Dyadic end() const { return start + kOne.timesPowerOfTwo(-depth); }
    };

    // The division of the arcs that the intervals do not settle (see the top of
    // this file). An end of height zero is a node, in both pieces that meet
    // there.
    [[nodiscard]] std::vector<HeightStretch> divided(const SplineArc& arc,
                                                     std::vector<Dyadic> whole) const {
        const double reach = reachOn(arc);
        std::vector<HeightStretch> found;
        std::vector<Piece> pending;
        pending.push_back({Dyadic(), 0, std::move(whole)});
        while (!pending.empty()) {
            const Piece piece = std::move(pending.back());
            pending.pop_back();
            const auto signs = variationsOf(piece.heights);
            const double local = std::ldexp(reach, static_cast<int>(piece.depth));
            if (signs.changes > 1 && local < 1.0) {
                auto halves = halved(piece.heights);
                const auto depth = piece.depth + 1;
                pending.push_back(
                    {piece.start + kOne.timesPowerOfTwo(-depth), depth, std::move(halves[1])});
                pending.push_back({piece.start, depth, std::move(halves[0])});
                continue;
            }
            if (piece.heights.front().isZero()) {
                found.push_back({{Sign::zero, pointAt(arc, piece.start)}, {signs.first, {}}, {}});
            }
            if (signs.first != signs.last) {
                const auto s = zeroIn(piece.heights, signs.first, local);
                found.push_back(
                    crossed(signs, crossingAt(arc, piece.start + s.timesPowerOfTwo(-piece.depth))));
            }
            if (piece.heights.back().isZero()) {
                found.push_back({{signs.last, {}}, {Sign::zero, pointAt(arc, piece.end())}, {}});
            }
        }
        return found;
    }

    [[nodiscard]] static HeightStretch crossed(const Variations& signs, LineCrossing crossing) {
        return {{signs.first, {}}, {signs.last, {}}, std::move(crossing)};
    }

    [[nodiscard]] static Variations variationsOf(const std::vector<Dyadic>& heights) {
        Variations signs;
        for (const auto& c : heights) {
            signs.add(c.sign());
        }
        return signs;
    }

    // Nothing when the sign of a coefficient is not certain.
    [[nodiscard]] static std::optional<Variations> certainVariations(
        const std::vector<Interval>& heights) {
        Variations signs;
        for (const auto& c : heights) {
            const auto sign = exact::certainSign(c);
            if (!sign) {
                return std::nullopt;
            }
            signs.add(*sign);
        }
        return signs;
    }

    // The coefficients of h W, for weights of at most one. With q the centre of
    // the box of the arc,
    //     h W = U.x (Y - q.y W) - U.y (X - q.x W) + h(q) W,
    // where the subtractions keep the errors to the size of the arc and h(q) is
    // exact but for one rounding.
    [[nodiscard]] std::vector<Interval> intervalsOf(const SplineArc& arc) const {
        const Point2 centre = centreOf(arc.box);
        const auto base = exact::intervalOf(cross(m_along, minus(exactVector(centre), m_start)));
        const auto centreX = exact::intervalOf(centre.x);
        const auto centreY = exact::intervalOf(centre.y);
        std::vector<Interval> heights;
        heights.reserve(arc.coefficients.size());
        for (const auto& c : arc.coefficients) {
            const auto x = c.x - (centreX * c.w);
            const auto y = c.y - (centreY * c.w);
            heights.push_back(((m_x * y) - (m_y * x)) + (base * c.w));
        }
        return heights;
    }

    // The same, exact and for the weights of the control points.
    [[nodiscard]] std::vector<Dyadic> heightsOf(const SplineArc& arc) const {
        std::vector<Dyadic> heights;
        heights.reserve(arc.controls.size());
        for (const auto& control : arc.controls) {
            heights.push_back(cross(m_along, {control.x - (m_start.x * control.w),
                                              control.y - (m_start.y * control.w)}));
        }
        return heights;
    }

    // Two parameters of the arc at most this far apart give two points at most
    // kLocated * M apart. The quotient comes first, so the step is never zero and
    // the division ends: kLocated * M may be zero for a subnormal M, while
    // M / speed is a ratio that the weights keep far from the least double. Where
    // that product is a normal number the order changes no bit, since kLocated is
    // a power of two.
    [[nodiscard]] double reachOn(const SplineArc& arc) const {
        return kLocated * (m_magnitude / arc.speed);
    }

    // A parameter within reachOn() of a zero of the height inside an arc whose
    // coefficients change sign once; `before` is the first sign.
    [[nodiscard]] Dyadic zeroOf(const SplineArc& arc, const std::vector<Interval>& quick,
                                Sign before) const {
        const double reach = reachOn(arc);
        std::vector<double> centres(quick.size());
        std::ranges::transform(quick, centres.begin(), [](const Interval& c) { return c.centre; });
        std::vector<Dyadic> heights;
        const auto signAt = [&](double s) {
            if (const auto sign = exact::certainSign(valueAt(quick, exact::intervalOf(s)))) {
                return *sign;
            }
            if (heights.empty()) {
                heights = heightsOf(arc);
            }
            return valueAt(heights, Dyadic(s)).sign();
        };
        if (const auto guess = checkedGuess(centres, before, reach, signAt)) {
            return Dyadic(*guess);
        }
        return bisected(heightsOf(arc), before, reach);
    }

    // The same on [0, 1], from exact coefficients; they may be zero at the ends,
    // where `before` is the sign next to the first one.
    [[nodiscard]] static Dyadic zeroIn(const std::vector<Dyadic>& heights, Sign before,
                                       double reach) {
        Dyadic largest;
        for (const auto& c : heights) {
            const auto size = c.abs();
            if (compare(size, largest) == Sign::positive) {
                largest = size;
            }
        }
        std::vector<double> centres(heights.size());
        std::ranges::transform(heights, centres.begin(), [&largest](const Dyadic& c) {
            return quotientToDouble(c, largest);
        });
        const auto signAt = [&heights](double s) {
            return valueAt(heights, Dyadic(s)).sign();
        };
        if (const auto guess = checkedGuess(centres, before, reach, signAt)) {
            return Dyadic(*guess);
        }
        return bisected(heights, before, reach);
    }

    // A guess, when a zero lies within reach of it: the signs on its two sides
    // are opposite. Beyond an end of [0, 1] it is the one next to that end.
    template <typename SignAt>
    [[nodiscard]] static std::optional<double> checkedGuess(const std::vector<double>& centres,
                                                            Sign before, double reach,
                                                            SignAt signAt) {
        const double guess = guessOf(centres, before == Sign::positive, reach);
        const double below = guess - reach;
        const double above = guess + reach;
        if ((below <= 0.0 || signAt(below) == before) &&
            (above >= 1.0 || signAt(above) != before)) {
            return guess;
        }
        return std::nullopt;
    }

    // An approximate zero in [0, 1] between opposite signs: Newton steps kept
    // within a bracket, and replaced by its middle where they leave it. Not
    // certified.
    [[nodiscard]] static double guessOf(const std::vector<double>& centres, bool positive,
                                        double reach) {
        const auto degree = static_cast<double>(centres.size() - 1);
        double lower = 0.0;
        double upper = 1.0;
        double guess = 0.5;
        std::vector<double> values(centres.size());
        for (int i = 0; i < kGuessSteps && upper - lower > reach; ++i) {
            values = centres;
            double slope = 0.0;
            for (std::size_t count = values.size() - 1; count > 0; --count) {
                slope = degree * (values[1] - values[0]);
                for (std::size_t k = 0; k < count; ++k) {
                    values[k] = blend(values[k], values[k + 1], guess);
                }
            }
            const double value = values[0];
            ((value > 0.0) == positive ? lower : upper) = guess;
            const double next = guess - (value / slope);
            const double last = guess;
            guess = lower < next && next < upper ? next : lower + (0.5 * (upper - lower));
            if (std::fabs(guess - last) <= 0.125 * reach) {
                break;
            }
        }
        return guess;
    }

    // Halvings of the exact coefficients, which keep opposite signs next to the
    // ends: no double limits how close two parameters may be.
    [[nodiscard]] static Dyadic bisected(std::vector<Dyadic> heights, Sign before, double reach) {
        Dyadic lower;
        double width = 0.5;
        for (std::int64_t depth = 1;; ++depth) {
            auto halves = halved(std::move(heights));
            const auto middle = lower + kOne.timesPowerOfTwo(-depth);
            const Sign sign = halves[0].back().sign();
            if (sign == Sign::zero || width <= reach || depth >= kMaxHalvings) {
                return middle;
            }
            if (sign == before) {
                lower = middle;
            }
            heights = std::move(halves.at(sign == before ? 1 : 0));
            width *= 0.5;
        }
    }

    // The foot on the line of C(s), rounded (see the top of this file).
    [[nodiscard]] LineCrossing crossingAt(const SplineArc& arc, const Dyadic& s) const {
        const auto offset = minus(exactVector(roundedAt(arc, s)), m_start);
        LineCrossing crossing;
        crossing.point.rational =
            plus(scaled(m_start, m_length), scaled(m_along, dot(offset, m_along)));
        crossing.point.weight = m_length;
        crossing.error = kCrossingError * m_magnitude;
        return crossing;
    }

    [[nodiscard]] Point2 roundedAt(const SplineArc& arc, const Dyadic& s) const {
        if (arc.speed <= kSlow * m_magnitude) {
            const auto at = exact::intervalOf(s.toDouble());
            const auto coordinate = [&](Interval HomogeneousInterval::*member) {
                std::vector<Interval> values(arc.coefficients.size());
                std::ranges::transform(arc.coefficients, values.begin(), member);
                return valueAt(std::move(values), at);
            };
            auto x = coordinate(&HomogeneousInterval::x);
            auto y = coordinate(&HomogeneousInterval::y);
            if (arc.rational) {
                const auto weight = coordinate(&HomogeneousInterval::w);
                x = exact::quotient(x, weight);
                y = exact::quotient(y, weight);
            }
            if (x.radius + y.radius <= kEvaluated * m_magnitude) {
                return {x.centre, y.centre};
            }
        }
        return nearestPoint(pointAt(arc, s));
    }

    ExactVector m_start;
    ExactVector m_along;
    Dyadic m_length;
    Interval m_x;
    Interval m_y;
    double m_magnitude;
};

}  // namespace

std::vector<HeightStretch> stretchesOverLine(const LineMeaning& line,
                                             std::span<const SplineArc> arcs, double magnitude) {
    const SplineHeight height(line, magnitude);
    std::vector<HeightStretch> stretches;
    for (const auto& arc : arcs) {
        if (isApart(line, arc.box)) {
            continue;
        }
        auto found = height.stretchesOf(arc);
        if (arc.backward) {
            std::ranges::reverse(found);
            for (auto& stretch : found) {
                std::swap(stretch.from, stretch.to);
            }
        }
        std::ranges::move(found, std::back_inserter(stretches));
    }
    return stretches;
}

ExactPoint pointOf(const ExactControl& control) {
    ExactPoint point;
    point.rational = {control.x, control.y};
    point.weight = control.w;
    return point;
}

std::array<std::vector<ExactControl>, 2> halvesOf(std::vector<ExactControl> controls) {
    return halved(std::move(controls));
}

}  // namespace solid_space::geom2d::detail

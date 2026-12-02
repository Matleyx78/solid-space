// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Polynomials in the Bernstein basis and their certified roots (bernstein.hpp;
// stage 0.4, package PS3).
//
// Inclusion. Every operation of exact/interval.hpp gives an interval of the
// exact result of the same operation for any exact operands within the
// intervals of its operands (the proofs are in interval.cpp). So a formula
// written with those operations, whose operands are intervals of exact
// numbers, gives an interval of the exact value of the same formula: by
// induction on its operations. This is the only argument the proofs below need
// for the computed intervals; the rest is the algebra of the Bernstein basis,
// written next to each function, and the outward bounds below.
//
// Outward bounds. For a correctly rounded operation in round to nearest with
// exact result z and result f = fl(z):
//     std::nextafter(f, -infinity) <= z <= std::nextafter(f, +infinity).
// Proof for the lower bound (the upper one is symmetric). Let g be
// nextafter(f, -infinity), the largest double below f (-infinity when f is the
// most negative double or -infinity). If z < g, then g is a double strictly
// closer to z than f (g lies between z and f), and round to nearest would not
// have chosen f. When z overflows upwards, f = +infinity and g is the largest
// double, below z. So z >= g. std::nextafter itself is exact (IEEE 754
// nextDown and nextUp): it rounds nothing, and its result is the same on every
// system.

#include "bernstein.hpp"

#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "solid_space/robust/predicates.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace solid_space::geom2d::detail {
namespace {

using exact::Dyadic;
using exact::Interval;
using robust::Sign;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// The points where roots() tries to divide a piece, as fractions of its width,
// in this order: the midpoint first, then points closer and closer to the ends
// (see split()). All are exact doubles.
constexpr std::array<double, 9> kSplitFractions{0.5,    0.4375, 0.5625, 0.375, 0.625,
                                                0.3125, 0.6875, 0.25,   0.75};

double roundedDown(double value) noexcept {
    return std::nextafter(value, -kInfinity);
}

double roundedUp(double value) noexcept {
    return std::nextafter(value, kInfinity);
}

// A double at most the lowest number of the interval: centre - radius is one
// rounded difference, so by "Outward bounds" the double below it is at most
// the exact centre - radius, the lowest exact number the interval allows.
double lowerBound(const Interval& value) noexcept {
    return roundedDown(value.centre - value.radius);
}

// A double at least the highest number of the interval (as lowerBound).
double upperBound(const Interval& value) noexcept {
    return roundedUp(value.centre + value.radius);
}

// The exact binomial coefficients C(n, 0) ... C(n, n), from Pascal's rule
// C(k, i) = C(k - 1, i - 1) + C(k - 1, i), in exact dyadic integers.
std::vector<Dyadic> binomialRow(std::size_t n) {
    std::vector<Dyadic> row;
    row.reserve(n + 1);
    row.emplace_back(1.0);
    for (std::size_t k = 1; k <= n; ++k) {
        row.emplace_back(1.0);
        for (std::size_t i = k - 1; i > 0; --i) {
            row[i] += row[i - 1];
        }
    }
    return row;
}

// The interval of C(m, i) C(n, j) / C(m + n, i + j), a number in (0, 1]: the
// numerator and the denominator are exact integers, rounded by intervalOf(),
// and their quotient is an interval quotient. Binomials beyond the doubles
// give an interval of nothing.
Interval binomialWeight(const Dyadic& left, const Dyadic& right, const Dyadic& total) {
    return exact::quotient(exact::intervalOf(left * right), exact::intervalOf(total));
}

// The coefficients of the product of two polynomials in the Bernstein bases
// of degrees m and n on the same interval. Since
//     B(i, m)(s) B(j, n)(s) = C(m, i) C(n, j) s^(i + j) (1 - s)^(m + n - i - j)
//                          = C(m, i) C(n, j) / C(m + n, i + j) B(i + j, m + n)(s),
// the product is sum over k of r_k B(k, m + n), with
//     r_k = sum over i + j = k of C(m, i) C(n, j) / C(m + n, k) p_i q_j,
// computed with the interval operations, i increasing (inclusion).
std::vector<Interval> productCoefficients(std::span<const Interval> p,
                                          std::span<const Interval> q) {
    const std::size_t m = p.size() - 1;
    const std::size_t n = q.size() - 1;
    const std::vector<Dyadic> rowM = binomialRow(m);
    const std::vector<Dyadic> rowN = binomialRow(n);
    const std::vector<Dyadic> rowTotal = binomialRow(m + n);
    std::vector<Interval> result(m + n + 1);
    std::vector<bool> started(m + n + 1, false);
    for (std::size_t i = 0; i <= m; ++i) {
        for (std::size_t j = 0; j <= n; ++j) {
            const std::size_t k = i + j;
            const Interval term = binomialWeight(rowM[i], rowN[j], rowTotal[k]) * (p[i] * q[j]);
            result[k] = started[k] ? result[k] + term : term;
            started[k] = true;
        }
    }
    return result;
}

// The coefficients of the same polynomial in the basis of degree n + raise:
// the product with the constant one written in the basis of degree raise,
// whose coefficients are all exactly one (the B(j, raise) add up to one).
// With q_j = 1 the formula of productCoefficients() becomes
//     r_k = sum over i of C(n, i) C(raise, k - i) / C(n + raise, k) p_i,
// for max(0, k - raise) <= i <= min(n, k).
std::vector<Interval> elevatedCoefficients(std::span<const Interval> p, std::size_t raise) {
    const std::size_t n = p.size() - 1;
    if (raise == 0) {
        return {p.begin(), p.end()};
    }
    const std::vector<Dyadic> rowN = binomialRow(n);
    const std::vector<Dyadic> rowRaise = binomialRow(raise);
    const std::vector<Dyadic> rowTotal = binomialRow(n + raise);
    std::vector<Interval> result(n + raise + 1);
    for (std::size_t k = 0; k <= n + raise; ++k) {
        const std::size_t first = k > raise ? k - raise : 0;
        const std::size_t last = std::min(n, k);
        for (std::size_t i = first; i <= last; ++i) {
            const Interval term = binomialWeight(rowN[i], rowRaise[k - i], rowTotal[k]) * p[i];
            result[k] = i == first ? term : result[k] + term;
        }
    }
    return result;
}

// The binary exponent e of b - a, within one: 2^e <= fl(b - a) < 2^(e + 1).
// When b - a overflows, fl(b / 2 - a / 2) is finite and has exponent e - 1.
// std::ilogb is exact.
std::int64_t widthExponent(double a, double b) noexcept {
    const double width = b - a;
    if (std::isfinite(width)) {
        return std::ilogb(width);
    }
    return static_cast<std::int64_t>(std::ilogb((0.5 * b) - (0.5 * a))) + 1;
}

// The interval of s = (t - a) / (b - a), for a < t <= b. Both differences are
// exact dyadic numbers; multiplying both by 2^-e (exact) does not change the
// quotient and brings the denominator near one, so the roundings of
// intervalOf() are relative ones and the quotient is defined however small
// b - a is (intervalOf() adds an absolute slack near 2^-1020 to every radius,
// which would otherwise swamp a difference of that size). The quotient is of
// nothing only when s is below 2^-1022 (exact::quotient refuses a quotient
// that may be subnormal).
Interval parameterFraction(double a, double b, double t) {
    const std::int64_t exponent = widthExponent(a, b);
    const Dyadic numerator = (Dyadic(t) - Dyadic(a)).timesPowerOfTwo(-exponent);
    const Dyadic denominator = (Dyadic(b) - Dyadic(a)).timesPowerOfTwo(-exponent);
    return exact::quotient(exact::intervalOf(numerator), exact::intervalOf(denominator));
}

// A double strictly between lower and upper near lower + fraction (upper -
// lower), or nothing when the computed point is not strictly inside. When the
// width overflows, the convex combination is computed instead.
std::optional<double> pointInside(double lower, double upper, double fraction) noexcept {
    const double width = upper - lower;
    const double point = std::isfinite(width) ? lower + (width * fraction)
                                              : (lower * (1.0 - fraction)) + (upper * fraction);
    if (lower < point && point < upper) {
        return point;
    }
    return std::nullopt;
}

// A double strictly between lower and upper, near the midpoint; nothing when
// they are consecutive doubles (the parameters do not divide any more).
std::optional<double> middleOf(double lower, double upper) noexcept {
    if (const auto middle = pointInside(lower, upper, 0.5)) {
        return middle;
    }
    const double next = std::nextafter(lower, upper);
    if (next < upper) {
        return next;
    }
    return std::nullopt;
}

// The sign of an end value: certain, exactly zero (radius zero and centre
// zero: |X - 0| <= 0), or unknown.
enum class EndSign : std::uint8_t { negative, positive, zero, unknown };

EndSign endSign(const Interval& value) noexcept {
    if (value.radius == 0.0 && value.centre == 0.0) {
        return EndSign::zero;
    }
    const auto sign = exact::certainSign(value);
    if (!sign) {
        return EndSign::unknown;
    }
    return *sign == Sign::positive ? EndSign::positive : EndSign::negative;
}

bool isCertain(EndSign sign) noexcept {
    return sign == EndSign::negative || sign == EndSign::positive;
}

// The common certain sign of every interval, or nothing.
std::optional<Sign> commonSign(std::span<const Interval> values) noexcept {
    std::optional<Sign> common;
    for (const Interval& value : values) {
        const auto sign = exact::certainSign(value);
        if (!sign || (common && *common != *sign)) {
            return std::nullopt;
        }
        common = sign;
    }
    return common;
}

// The common certain sign of the differences c_(i+1) - c_i, or nothing (also
// for degree zero). When there is one, the derivative of every member of the
// family has that sign on the whole closed interval (bernstein.hpp, "the
// derivative": a positive factor times a convex combination of the exact
// differences), so every member is strictly monotonic there.
std::optional<Sign> slopeSign(std::span<const Interval> coefficients) noexcept {
    if (coefficients.size() < 2) {
        return std::nullopt;
    }
    std::optional<Sign> common;
    for (std::size_t i = 0; i + 1 < coefficients.size(); ++i) {
        const auto sign = exact::certainSign(coefficients[i + 1] - coefficients[i]);
        if (!sign || (common && *common != *sign)) {
            return std::nullopt;
        }
        common = sign;
    }
    return common;
}

// True when every exact coefficient C satisfies -threshold < C < threshold:
// C <= upperBound < threshold and C >= lowerBound > -threshold (outward
// bounds). Then |P(t)| < threshold on the whole piece (convex hull).
bool belowThreshold(std::span<const Interval> coefficients, double threshold) noexcept {
    return std::ranges::all_of(coefficients, [threshold](const Interval& value) {
        return upperBound(value) < threshold && lowerBound(value) > -threshold;
    });
}

// True when no coefficient has a certain sign: every interval may hold zero.
bool mayAllBeZero(std::span<const Interval> coefficients) noexcept {
    return std::ranges::none_of(
        coefficients, [](const Interval& value) { return exact::certainSign(value).has_value(); });
}

// The least radius that exact/interval.hpp computes: finished() returns
// fl(fl(raw + kSlack) * kInflate) with raw >= 0, kSlack = 2^-1020 and
// kInflate > 1, and rounding is monotonic, so the result is at least 2^-1020
// (exact/interval.cpp). Only intervalOf(double) and the negation give smaller
// radii, and subdivided() computes every coefficient but the two it copies
// with sums.
constexpr double kLeastComputedRadius = 0x1p-1020;

// The largest bound |centre| + radius for which no coefficient of a sub-piece
// can overflow (the argument is in "A piece that only reaches the bottom",
// before examine()).
constexpr double kTameBound = 0x1p960;

// The largest degree for which the same argument holds.
constexpr std::size_t kTameDegree = std::size_t{1} << 20U;

bool isTame(std::span<const Interval> coefficients) noexcept {
    return coefficients.size() <= kTameDegree + 1 &&
           std::ranges::all_of(coefficients, [](const Interval& value) {
               return std::fabs(value.centre) + value.radius <= kTameBound;
           });
}

// A piece that only reaches the bottom. Suppose the zero polynomial is in the
// family of a known piece that is neither discarded, nor a simple root, nor a
// group (every coefficient may be zero: mayAllBeZero()), and either
// - its degree is zero, or
// - the threshold is at most kLeastComputedRadius and its coefficients are
//   tame (isTame(): degree at most 2^20, every |centre| + radius at most
//   2^960).
// Then dividing it down to the bottom makes only unresolved leaves with the
// reason parameterLimit, so settling it at once with that reason gives the
// same outcomes, without the pieces (as many as its width in ulps) the
// division would cost. Proof, for every sub-piece the division would make:
// - the zero polynomial is in its family (subdivision of zeros gives zeros,
//   and inclusion), so no coefficient and no difference of two coefficients
//   has a certain sign: it is never discarded (examine(), step 2) and never a
//   simple root (step 3, which needs a certain slope);
// - it is never a group (step 4). At degree zero, subdivided() copies the
//   only coefficient, which is not below the threshold. Otherwise it has a
//   coefficient computed by subdivided(), of radius r >= kLeastComputedRadius
//   >= threshold that holds zero: |centre| <= r, so centre + r >= r or
//   centre - r <= -r, and the outward bound on that side is not below the
//   threshold in absolute value;
// - it is never of nothing (step 1). At degree zero the coefficient is
//   copied. Otherwise each coefficient is a chain of de Casteljau steps
//   (1 - s) x + s y, and each step multiplies the largest bound
//   |centre| + radius of its operands by at most 1 + 2^-44 and adds at most
//   2^-1017 (|1 - s| and |s| add up to at most 1 + 2^-50 with their radii; the
//   roundings of exact/interval.cpp are relative ones, u and kInflate = 1 +
//   2^-48, plus kSlack). A chain has at most n <= 2^20 steps per level, and
//   fewer than 2^13 levels: each division at a point of kSplitFractions
//   leaves each half at most about three quarters of the width (the rounding
//   of the point matters only for widths of a few ulps, a few more levels at
//   the end, as middleOf()), and the width lies between 2^-1074 and 2^1025.
//   So a chain has fewer than 2^33 steps, the factor (1 + 2^-44)^(2^33) is
//   below 1 + 2^-10 and the added terms below 2^-980: bounds of at most
//   2^960 stay below 2^961. No overflow, no radius of nothing.
// So every leaf has no double strictly inside and is unresolved with
// parameterLimit, and append() merges them, in order, into the piece.
// Anything else that cannot be told goes down to the bottom too, at that cost:
// it only happens when the threshold is not above twice the radii, an input
// outside real use (bernstein.hpp, "The end").
bool onlyReachesTheBottom(const BernsteinPolynomial& piece, double threshold) noexcept {
    const std::span<const Interval> coefficients = piece.coefficients();
    if (!mayAllBeZero(coefficients)) {
        return false;
    }
    return piece.degree() == 0 || (threshold <= kLeastComputedRadius && isTame(coefficients));
}

// What roots() does with a piece.
enum class Verdict : std::uint8_t { discard, settle, divide };

struct Examination {
    Verdict verdict = Verdict::divide;
    BernsteinRoot outcome;
};

Examination settledAs(BernsteinRootKind kind, double lower, double upper, Sign slope,
                      BernsteinUnresolved reason) noexcept {
    return Examination{Verdict::settle, BernsteinRoot{kind, lower, upper, slope, reason}};
}

// The tests of a piece [l, r], in this order:
// 1. a coefficient of nothing: unresolved (coefficientLimit);
// 2. every coefficient certainly of one sign: no root on [l, r] (convex
//    hull); discard;
// 3. strictly monotonic (slopeSign()): at most one root on [l, r], for every
//    member. With certain signs at both ends, P(l) = c_0 and P(r) = c_n: the
//    same sign, no root (discard); opposite signs, exactly one root, in the
//    open (l, r), by the intermediate value theorem (a simple root). When one
//    end value is exactly zero and the other is certain, the root is that end
//    and there is no other on [l, r]: a simple root with lower == upper. An
//    end value is exactly zero only when it is an input coefficient copied
//    unchanged: every computed interval has a positive radius
//    (interval.cpp, finished()), so this happens only at a and b;
// 4. |P| < threshold certified (belowThreshold()): a group;
// 5. a piece that only reaches the bottom (onlyReachesTheBottom()):
//    unresolved (parameterLimit), the outcome its division would give;
// 6. otherwise divide it.
Examination examine(const BernsteinPolynomial& piece, double threshold) {
    const std::span<const Interval> coefficients = piece.coefficients();
    const double lower = piece.lower();
    const double upper = piece.upper();
    if (!piece.isKnown()) {
        return settledAs(BernsteinRootKind::unresolved, lower, upper, Sign::zero,
                         BernsteinUnresolved::coefficientLimit);
    }
    if (commonSign(coefficients)) {
        return Examination{Verdict::discard, {}};
    }
    if (const auto slope = slopeSign(coefficients)) {
        const EndSign first = endSign(coefficients.front());
        const EndSign last = endSign(coefficients.back());
        if (isCertain(first) && isCertain(last)) {
            if (first == last) {
                return Examination{Verdict::discard, {}};
            }
            // A certain truth: an increasing polynomial goes from negative to
            // positive.
            assert((first == EndSign::negative) == (*slope == Sign::positive));
            return settledAs(BernsteinRootKind::simple, lower, upper, *slope,
                             BernsteinUnresolved::none);
        }
        if (first == EndSign::zero && isCertain(last)) {
            return settledAs(BernsteinRootKind::simple, lower, lower, *slope,
                             BernsteinUnresolved::none);
        }
        if (last == EndSign::zero && isCertain(first)) {
            return settledAs(BernsteinRootKind::simple, upper, upper, *slope,
                             BernsteinUnresolved::none);
        }
    }
    if (belowThreshold(coefficients, threshold)) {
        return settledAs(BernsteinRootKind::group, lower, upper, Sign::zero,
                         BernsteinUnresolved::none);
    }
    if (onlyReachesTheBottom(piece, threshold)) {
        return settledAs(BernsteinRootKind::unresolved, lower, upper, Sign::zero,
                         BernsteinUnresolved::parameterLimit);
    }
    return Examination{Verdict::divide, {}};
}

// The two halves of a piece, or nothing when no double lies strictly inside.
// The split point is the first of kSplitFractions whose value P(t) has a
// certain sign, so that no root lies on it and the ends of the halves can be
// certain (step 3 of examine()); when none has, the first point strictly
// inside. A root on a split point would leave both halves with an uncertain
// end, and could never be certified; moving the point a sixteenth of the
// width at a time avoids it unless P is indistinguishable from zero over half
// the piece. Any choice is correct: only the time and the kind of the
// outcomes depend on it, never their truth.
std::optional<BernsteinSplit> split(const BernsteinPolynomial& piece) {
    const double lower = piece.lower();
    const double upper = piece.upper();
    std::optional<BernsteinSplit> fallback;
    for (const double fraction : kSplitFractions) {
        const auto point = pointInside(lower, upper, fraction);
        if (!point) {
            continue;
        }
        BernsteinSplit halves = subdivided(piece, *point);
        if (exact::certainSign(halves.before.coefficients().back())) {
            return halves;
        }
        if (!fallback) {
            fallback.emplace(std::move(halves));
        }
    }
    if (fallback) {
        return fallback;
    }
    if (const auto middle = middleOf(lower, upper)) {
        return subdivided(piece, *middle);
    }
    return std::nullopt;
}

// Appends an outcome, merging it with the previous one when both are groups,
// or both unresolved with the same reason, and they touch: |P| < threshold on
// both pieces is |P| < threshold on their union.
void append(std::vector<BernsteinRoot>& outcomes, const BernsteinRoot& next) {
    if (!outcomes.empty()) {
        BernsteinRoot& previous = outcomes.back();
        if (next.kind != BernsteinRootKind::simple && previous.kind == next.kind &&
            previous.reason == next.reason && previous.upper == next.lower) {
            previous.upper = next.upper;
            return;
        }
    }
    outcomes.push_back(next);
}

// The bounds of q = -f / d for f in [fLower, fUpper] and d in [dLower,
// dUpper], an interval that does not contain zero: q is monotonic in f and in
// d separately, so its extremes are at the four corners. Each corner is one
// rounded quotient (the negation is exact), moved outwards (Outward bounds).
// Nothing when a corner is not a number.
std::optional<BernsteinRange> newtonCorrection(const BernsteinRange& value,
                                               const BernsteinRange& slope) noexcept {
    const std::array<double, 4> corners{-(value.lower / slope.lower), -(value.lower / slope.upper),
                                        -(value.upper / slope.lower), -(value.upper / slope.upper)};
    BernsteinRange bounds{kInfinity, -kInfinity};
    for (const double corner : corners) {
        if (std::isnan(corner)) {
            return std::nullopt;
        }
        bounds.lower = std::min(bounds.lower, roundedDown(corner));
        bounds.upper = std::max(bounds.upper, roundedUp(corner));
    }
    return bounds;
}

// True when upper - lower > width, exactly.
bool widerThan(double lower, double upper, double width) {
    return exact::compare(Dyadic(upper) - Dyadic(lower), Dyadic(width)) == Sign::positive;
}

}  // namespace

BernsteinPolynomial::BernsteinPolynomial(double lower, double upper,
                                         std::vector<Interval> coefficients)
    : m_lower(lower), m_upper(upper), m_coefficients(std::move(coefficients)) {
    assert(std::isfinite(lower) && std::isfinite(upper) && lower < upper);
    assert(!m_coefficients.empty());
}

bool BernsteinPolynomial::isKnown() const noexcept {
    return std::ranges::all_of(m_coefficients,
                               [](const Interval& value) { return exact::isKnown(value); });
}

// Both operands in the basis of the larger degree (elevated(): the same
// polynomials), then coefficient by coefficient: sum c_i B + sum d_i B =
// sum (c_i + d_i) B.
BernsteinPolynomial operator+(const BernsteinPolynomial& p, const BernsteinPolynomial& q) {
    assert(p.lower() == q.lower() && p.upper() == q.upper());
    const std::size_t degree = std::max(p.degree(), q.degree());
    const std::vector<Interval> left = elevatedCoefficients(p.coefficients(), degree - p.degree());
    const std::vector<Interval> right = elevatedCoefficients(q.coefficients(), degree - q.degree());
    std::vector<Interval> sum(degree + 1);
    for (std::size_t i = 0; i <= degree; ++i) {
        sum[i] = left[i] + right[i];
    }
    return {p.lower(), p.upper(), std::move(sum)};
}

BernsteinPolynomial operator-(const BernsteinPolynomial& p, const BernsteinPolynomial& q) {
    return p + (-q);
}

BernsteinPolynomial operator-(const BernsteinPolynomial& p) {
    std::vector<Interval> opposite;
    opposite.reserve(p.coefficients().size());
    for (const Interval& value : p.coefficients()) {
        opposite.push_back(-value);
    }
    return {p.lower(), p.upper(), std::move(opposite)};
}

BernsteinPolynomial operator*(const BernsteinPolynomial& p, const BernsteinPolynomial& q) {
    assert(p.lower() == q.lower() && p.upper() == q.upper());
    return {p.lower(), p.upper(), productCoefficients(p.coefficients(), q.coefficients())};
}

// factor * sum c_i B = sum (factor c_i) B.
BernsteinPolynomial operator*(const Interval& factor, const BernsteinPolynomial& p) {
    std::vector<Interval> scaled;
    scaled.reserve(p.coefficients().size());
    for (const Interval& value : p.coefficients()) {
        scaled.push_back(factor * value);
    }
    return {p.lower(), p.upper(), std::move(scaled)};
}

// dP/dt = n / (b - a) sum over i < n of (c_(i+1) - c_i) B(i, n - 1)(s)
// (bernstein.hpp, "the derivative"). The factor is the interval quotient of
// the exact integer n by the exact dyadic b - a; each coefficient is one
// interval difference and one interval product (inclusion).
BernsteinPolynomial derivative(const BernsteinPolynomial& p) {
    const std::span<const Interval> coefficients = p.coefficients();
    const std::size_t n = p.degree();
    if (n == 0) {
        return {p.lower(), p.upper(), {exact::intervalOf(0.0)}};
    }
    const Interval factor =
        exact::quotient(exact::intervalOf(Dyadic::fromInteger(static_cast<std::int64_t>(n))),
                        exact::intervalOf(Dyadic(p.upper()) - Dyadic(p.lower())));
    std::vector<Interval> result(n);
    for (std::size_t i = 0; i < n; ++i) {
        result[i] = factor * (coefficients[i + 1] - coefficients[i]);
    }
    return {p.lower(), p.upper(), std::move(result)};
}

BernsteinPolynomial elevated(const BernsteinPolynomial& p, std::size_t degree) {
    assert(degree >= p.degree());
    return {p.lower(), p.upper(), elevatedCoefficients(p.coefficients(), degree - p.degree())};
}

// De Casteljau's algorithm: with b(0, i) = c_i and
//     b(k, i) = (1 - s) b(k - 1, i) + s b(k - 1, i + 1),
// the polynomial is sum b(k, 0) B(k, n) on [a, t] and sum b(n - k, k) B(k, n)
// on [t, b], with s = (t - a) / (b - a) (Piegl and Tiller, chapter 1; it is
// the blossom of P evaluated at a and t, resp. t and b). The intervals s and
// 1 - s contain the exact s and 1 - s, and each step is two interval products
// and an interval sum, so each computed b(k, i) contains the exact one of
// every member (inclusion, by induction on k). b(0, 0) and b(0, n) are copied
// unchanged.
BernsteinSplit subdivided(const BernsteinPolynomial& p, double parameter) {
    assert(p.lower() < parameter && parameter < p.upper());
    const Interval s = parameterFraction(p.lower(), p.upper(), parameter);
    const Interval complement = exact::intervalOf(1.0) - s;
    const std::size_t n = p.degree();
    std::vector<Interval> work(p.coefficients().begin(), p.coefficients().end());
    std::vector<Interval> before(n + 1);
    std::vector<Interval> after(n + 1);
    before[0] = work[0];
    after[n] = work[n];
    for (std::size_t level = 1; level <= n; ++level) {
        for (std::size_t i = 0; i + level <= n; ++i) {
            work[i] = (complement * work[i]) + (s * work[i + 1]);
        }
        before[level] = work[0];
        after[n - level] = work[n - level];
    }
    return {BernsteinPolynomial(p.lower(), parameter, std::move(before)),
            BernsteinPolynomial(parameter, p.upper(), std::move(after))};
}

BernsteinPolynomial restricted(const BernsteinPolynomial& p, double lower, double upper) {
    assert(p.lower() <= lower && lower < upper && upper <= p.upper());
    BernsteinPolynomial piece = p;
    if (p.lower() < lower) {
        piece = subdivided(piece, lower).after;
    }
    if (upper < piece.upper()) {
        piece = subdivided(piece, upper).before;
    }
    return piece;
}

// P(a) = c_0 and P(b) = c_n (bernstein.hpp, "the convex hull"); in between,
// the last coefficient of the piece before the parameter, b(n, 0) of
// subdivided(), is P(t) (the blossom at t, ..., t).
Interval valueAt(const BernsteinPolynomial& p, double parameter) {
    assert(p.lower() <= parameter && parameter <= p.upper());
    if (parameter <= p.lower()) {
        return p.coefficients().front();
    }
    if (parameter >= p.upper()) {
        return p.coefficients().back();
    }
    const Interval s = parameterFraction(p.lower(), p.upper(), parameter);
    const Interval complement = exact::intervalOf(1.0) - s;
    std::vector<Interval> work(p.coefficients().begin(), p.coefficients().end());
    for (std::size_t level = work.size() - 1; level > 0; --level) {
        for (std::size_t i = 0; i < level; ++i) {
            work[i] = (complement * work[i]) + (s * work[i + 1]);
        }
    }
    return work.front();
}

// min C_i <= P(t) <= max C_i (convex hull), and each exact C_i lies between
// the outward bounds of its interval.
BernsteinRange range(const BernsteinPolynomial& p) {
    if (!p.isKnown()) {
        return {-kInfinity, kInfinity};
    }
    BernsteinRange bounds{kInfinity, -kInfinity};
    for (const Interval& value : p.coefficients()) {
        bounds.lower = std::min(bounds.lower, lowerBound(value));
        bounds.upper = std::max(bounds.upper, upperBound(value));
    }
    return bounds;
}

BernsteinRange rangeOn(const BernsteinPolynomial& p, double lower, double upper) {
    return range(restricted(p, lower, upper));
}

// Depth first, the lower half first, so the outcomes come in increasing order.
// Every root of every member in [a, b] lies in some leaf piece (the pieces
// cover [a, b], closed), and a discarded leaf is certified to hold none
// (examine(), steps 2 and 3), so every root lies in an outcome. The loop ends:
// each division makes two pieces with fewer doubles strictly inside, and a
// piece with none is settled (split() gives nothing).
std::vector<BernsteinRoot> roots(const BernsteinPolynomial& p, double threshold) {
    assert(threshold >= 0.0);
    std::vector<BernsteinRoot> outcomes;
    std::vector<BernsteinPolynomial> pending{p};
    while (!pending.empty()) {
        const BernsteinPolynomial piece = std::move(pending.back());
        pending.pop_back();
        const Examination examination = examine(piece, threshold);
        switch (examination.verdict) {
            case Verdict::discard:
                break;
            case Verdict::settle:
                append(outcomes, examination.outcome);
                break;
            case Verdict::divide:
                if (auto halves = split(piece)) {
                    pending.push_back(std::move(halves->after));
                    pending.push_back(std::move(halves->before));
                } else {
                    append(outcomes, BernsteinRoot{BernsteinRootKind::unresolved, piece.lower(),
                                                   piece.upper(), Sign::zero,
                                                   BernsteinUnresolved::parameterLimit});
                }
                break;
        }
    }
    return outcomes;
}

// The interval [l, u] holds exactly one root x of every member, and the
// derivative has the sign root.slope on it. Each step, with m strictly inside
// and F = valueAt(p, m):
// - bisection: when F has a certain sign, P(m) is not zero and the root lies
//   on the side where P has the other sign: below m when sign(F) is the slope
//   (P increasing and positive at m, or decreasing and negative), above
//   otherwise;
// - interval Newton step: by the mean value theorem, 0 = P(x) = P(m) +
//   P'(xi) (x - m) for some xi between m and x, so in [l, u]; P'(xi) lies in
//   D = rangeOn(derivative(p), l, u), and when D does not contain zero,
//   x = m - P(m) / P'(xi) lies in m + newtonCorrection(F, D), whose sum with m
//   is rounded outwards once more.
// Both keep x, so their intersection does. The loop ends: each step makes the
// interval strictly smaller, as a set of doubles, or stops.
BernsteinRoot narrowed(const BernsteinPolynomial& p, const BernsteinRoot& root, double width) {
    assert(width >= 0.0);
    if (root.kind != BernsteinRootKind::simple || !(root.lower < root.upper) ||
        !std::isfinite(width)) {
        return root;
    }
    const BernsteinPolynomial slopes = derivative(p);
    BernsteinRoot result = root;
    while (widerThan(result.lower, result.upper, width)) {
        const auto middle = middleOf(result.lower, result.upper);
        if (!middle) {
            break;
        }
        double lower = result.lower;
        double upper = result.upper;
        const Interval value = valueAt(p, *middle);
        if (const auto sign = exact::certainSign(value)) {
            if (*sign == root.slope) {
                upper = *middle;
            } else {
                lower = *middle;
            }
        }
        const BernsteinRange slope = rangeOn(slopes, result.lower, result.upper);
        if (exact::isKnown(value) && (slope.lower > 0.0 || slope.upper < 0.0)) {
            const BernsteinRange values{lowerBound(value), upperBound(value)};
            if (const auto correction = newtonCorrection(values, slope)) {
                lower = std::max(lower, roundedDown(*middle + correction->lower));
                upper = std::min(upper, roundedUp(*middle + correction->upper));
            }
        }
        assert(lower <= upper);
        if (lower == result.lower && upper == result.upper) {
            break;
        }
        result.lower = lower;
        result.upper = upper;
    }
    return result;
}

}  // namespace solid_space::geom2d::detail

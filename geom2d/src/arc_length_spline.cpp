// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// length(), pointAtDistance() and area() of a spline (arc_length.hpp; ADR
// 0020, points 2, 4-7). Stage 0.4, package PS9.
//
// The integrals. The curve is cut into stretches [a, b] of its knot spans of
// positive length, so the corners, which only lie at knots (corners() in
// spline_meaning.hpp), are always at the ends of a stretch. On a stretch the
// local parameter is s = (u - a) / (b - a) in [0, 1], and the homogeneous
// curve A = (X, Y, W) is a polynomial in s whose Taylor coefficients at s = 0,
// (b - a)^k A^(k)(a) / k!, come from blossom() with k derivative arguments
// as intervals around the exact ones. The integrand is the speed
// g(s) = |dC/ds| = |X' W - X W', Y' W - Y W'| / W^2 for a length and
// h(s) = (X Y' - Y X') / W^2, twice the signed area swept about an origin,
// for an area. Both integrals are taken in s, so they do not depend on how
// large the knots are.
//
// The guaranteed error. On a stretch the integral is enclosed in an interval
// around the exact value:
// - Gauss-Legendre with n = 8 nodes on [0, 1]: the integral of f is
//       sum_i w_i f(s_i) + K f^(2n)(xi) / (2n)!,
//       K = (n!)^4 / ((2n + 1) ((2n)!)^2),
//   for some xi in [0, 1]. The values f(s_i) are intervals; the Taylor
//   coefficient f^(2n)(xi) / (2n)! is enclosed for every xi in [0, 1] at once
//   by the arithmetic of truncated Taylor series with interval coefficients:
//   the numerator and the denominator of f are polynomials (products taken
//   at s = 0, where they are exact but for the rounding), the Taylor
//   coefficient k of a polynomial at xi is sum_(j >= k) binomial(j, k) f_j
//   xi^(j - k), evaluated on the interval xi = [0, 1], and quotients and
//   square roots of series keep enclosing the exact coefficients. The nodes
//   and weights are doubles written below (ADR 0020, point 6): each is the
//   double nearest to the exact value, and the error of a node (at most
//   2^-54) is covered by |f'| <= the Taylor coefficient 1, the error of a
//   weight (at most 2^-53 of it) by widening the weight;
// - where the series do not enclose (a speed that may vanish on the stretch,
//   whose square root has no series there), the integral lies between the
//   smallest and the largest value of f on the stretch. The narrower of the
//   two enclosures is kept.
// The stretch with the widest enclosure is cut in two at its middle until
// the sum of the radii is within half the declared error. Every sum, product
// and quotient is an operation of exact/interval.hpp, so the radius covers
// every rounding; the returned value is the centre of the sum of the
// enclosures, which is the same double on every system (ADR 0008, point 5).
//
// The area of a span with equal weights (a polynomial arc) uses the closed
// formula on its Bezier coefficients: the integral of x y' - y x' over [0, 1]
// is sum_(i < j) (x_i y_j - x_j y_i) N_ij, with N_ij = M_ij - M_ji and
// M_ij = integral of B_(i,p) B_(j,p)', a ratio of binomial coefficients.
// The chord from the end back to the start closes the loop.
//
// The point at a distance. The stretches are refined until their radii sum
// to a quarter of the error allowed for the distance; the walk from the
// chosen end finds the stretch that holds it, and protected Newton finds the
// local parameter there, with the integrals of the same rule on a part of the
// stretch, whose remainder is at most that of the whole stretch.

#include "exact/interval.hpp"
#include "solid_space/geom2d/arc_length.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace solid_space::geom2d {
namespace {

using detail::HomogeneousInterval;
using detail::SplineMeaning;
using exact::Interval;
using exact::intervalOf;

// Gauss-Legendre with eight nodes on [0, 1]: the nodes (1 + x_i) / 2 and the
// weights w_i / 2 of the rule on [-1, 1], each the double nearest to the
// exact value (computed with 80 decimal digits; they sum to 1).
struct Node {
    double abscissa;
    double weight;
};

constexpr std::size_t kNodeCount = 8;
constexpr std::array<Node, kNodeCount> kRule = {{
    {0x1.454e34f533998p-6, 0x1.9ea1d04ca0374p-5},
    {0x1.a06d536d82f88p-4, 0x1.c76fb531d2b96p-4},
    {0x1.e5dad4f9af698p-3, 0x1.413c50a255615p-3},
    {0x1.a214dac30e32fp-2, 0x1.736360b199343p-3},
    {0x1.2ef5929e78e69p-1, 0x1.736360b199343p-3},
    {0x1.86894ac19425ap-1, 0x1.413c50a255615p-3},
    {0x1.cbf255924fa0fp-1, 0x1.c76fb531d2b96p-4},
    {0x1.f5d58e5856633p-1, 0x1.9ea1d04ca0374p-5},
}};
// K = (8!)^4 / (17 (16!)^2), the factor of the remainder of the rule on
// [0, 1] in terms of the Taylor coefficient of order 16; the nearest double.
constexpr double kRemainderFactor = 0x1.8679bba548169p-32;
// The order of the Taylor coefficient in the remainder.
constexpr std::size_t kSeriesOrder = 2 * kNodeCount;
// A bound of the error of a node, |s_i - exact node| <= 2^-54 (a double in
// (0, 1) is within half an ulp, at most 2^-54, of the exact value).
constexpr double kNodeError = 0x1p-54;
// A bound of the relative error of a weight or of kRemainderFactor (half an
// ulp is 2^-53 of the value at most; twice that for margin).
constexpr double kConstantError = 0x1p-52;

// The part of the declared error that the enclosures may take: half of it,
// the other half covers the rounding of the returned double and, for
// pointAtDistance(), the search of the parameter.
constexpr double kLengthBudget = 0x1p-41;
constexpr double kAreaBudget = 0x1p-41;
// The enclosures for pointAtDistance(): a quarter of the error, relative to
// max(M, distance) instead of max(M, L).
constexpr double kStationBudget = 0x1p-42;
// The most stretches an integration cuts the curve into. Every input of the
// domain needs far fewer (a few per span, some tens more next to a point of
// zero speed or a weight ratio of 2^20); the limit only ends the loop for
// data below the magnitude 2^-50 of curves.hpp, where no bound is declared.
constexpr std::size_t kMaxStretches = 4096;
// The iterations of the search of the parameter in a stretch: Newton
// converges in a few, bisection halves the bracket 60 times at most.
constexpr int kMaxSearchSteps = 100;

Diagnosis diagnosis(DiagnosisCode code, std::size_t input, const char* message) {
    return Diagnosis{code, input, std::string(message)};
}

Interval zeroInterval() noexcept {
    return intervalOf(0.0);
}

bool known(const Interval& value) noexcept {
    return exact::isKnown(value);
}

// The largest absolute value of the exact numbers in the interval, rounded
// up; +infinity when the interval says nothing.
double upperBound(const Interval& value) noexcept {
    if (!known(value)) {
        return std::numeric_limits<double>::infinity();
    }
    // The sum rounded to nearest is within half an ulp of the exact one: the
    // next double above it is not below the exact sum.
    return std::nextafter(std::fabs(value.centre) + value.radius,
                          std::numeric_limits<double>::infinity());
}

// Whether x lies strictly between low and high (false for a NaN).
bool strictlyBetween(double low, double x, double high) noexcept {
    return low < x && x < high;
}

double binomial(std::size_t n, std::size_t k) noexcept {
    // At most binomial(38, 19), about 3.5e10, for the degrees of a spline: every
    // partial result is an integer below 2^53, so each step is exact.
    double result = 1.0;
    for (std::size_t i = 1; i <= k; ++i) {
        result = result * static_cast<double>(n - k + i) / static_cast<double>(i);
    }
    return result;
}

// ---------------------------------------------------------------------------
// Truncated Taylor series with interval coefficients, up to kSeriesOrder

using Series = std::vector<Interval>;

Series zeroSeries() {
    Series result(kSeriesOrder + 1, zeroInterval());
    return result;
}

// The series of a / b: r_k = (a_k - sum_(j >= 1) b_j r_(k - j)) / b_0.
Series quotient(const Series& a, const Series& b) {
    Series result = zeroSeries();
    for (std::size_t k = 0; k <= kSeriesOrder; ++k) {
        Interval top = a[k];
        for (std::size_t j = 1; j <= k; ++j) {
            top = top - (b[j] * result[k - j]);
        }
        result[k] = exact::quotient(top, b[0]);
    }
    return result;
}

// The series of a / c, with c a number (the series of a constant).
Series scaled(const Series& a, const Interval& divisor) {
    Series result = zeroSeries();
    for (std::size_t k = 0; k <= kSeriesOrder; ++k) {
        result[k] = exact::quotient(a[k], divisor);
    }
    return result;
}

// The series of the square root of q, which is positive on the stretch:
// g_0 = sqrt(q_0), g_k = (q_k - sum_(0 < j < k) g_j g_(k - j)) / (2 g_0).
// The coefficients say nothing when q_0 may vanish (the quotient by g_0).
Series squareRoot(const Series& q) {
    Series result = zeroSeries();
    result[0] = exact::squareRoot(q[0]);
    const Interval twice = intervalOf(2.0) * result[0];
    for (std::size_t k = 1; k <= kSeriesOrder; ++k) {
        Interval top = q[k];
        for (std::size_t j = 1; j < k; ++j) {
            top = top - (result[j] * result[k - j]);
        }
        result[k] = exact::quotient(top, twice);
    }
    return result;
}

// ---------------------------------------------------------------------------
// Polynomials in s, by their Taylor coefficients at s = 0, the start of a
// stretch: f(s) = sum_j f_j s^j. Taken from the derivatives at the start
// (blossom() with derivative arguments), each coefficient is an interval
// narrow with respect to its own size, also the tiny ones of high order of a
// short stretch; products are then convolutions at a point, exact but for
// the rounding, and only the passage to an interval of s widens.

using Polynomial = std::vector<Interval>;

Polynomial product(const Polynomial& f, const Polynomial& g) {
    Polynomial result(f.size() + g.size() - 1, zeroInterval());
    for (std::size_t i = 0; i < f.size(); ++i) {
        for (std::size_t j = 0; j < g.size(); ++j) {
            result[i + j] = result[i + j] + (f[i] * g[j]);
        }
    }
    return result;
}

Polynomial combined(const Polynomial& f, const Polynomial& g, bool subtract) {
    Polynomial result(std::max(f.size(), g.size()), zeroInterval());
    for (std::size_t i = 0; i < result.size(); ++i) {
        const Interval a = i < f.size() ? f[i] : zeroInterval();
        const Interval b = i < g.size() ? g[i] : zeroInterval();
        result[i] = subtract ? a - b : a + b;
    }
    return result;
}

Polynomial sum(const Polynomial& f, const Polynomial& g) {
    return combined(f, g, false);
}

Polynomial difference(const Polynomial& f, const Polynomial& g) {
    return combined(f, g, true);
}

Polynomial derivative(const Polynomial& f) {
    if (f.size() == 1) {
        return {zeroInterval()};
    }
    Polynomial result(f.size() - 1);
    for (std::size_t j = 0; j + 1 < f.size(); ++j) {
        result[j] = intervalOf(static_cast<double>(j + 1)) * f[j + 1];
    }
    return result;
}

// The value at s (Horner).
Interval valueAt(const Polynomial& f, const Interval& s) {
    Interval result = f.back();
    for (std::size_t j = f.size() - 1; j > 0; --j) {
        result = (result * s) + f[j - 1];
    }
    return result;
}

// The Taylor series at any xi in [0, 1]: coefficient k is
// sum_(j >= k) binomial(j, k) f_j xi^(j - k), by Horner on the interval
// xi = [0, 1].
Series seriesOf(const Polynomial& f) {
    Series result = zeroSeries();
    const Interval unit{0.5, 0.5};
    const std::size_t degree = f.size() - 1;
    for (std::size_t k = 0; k <= std::min(degree, kSeriesOrder); ++k) {
        Interval value = zeroInterval();
        for (std::size_t j = degree + 1; j > k; --j) {
            value = (value * unit) + (intervalOf(binomial(j - 1, k)) * f[j - 1]);
        }
        result[k] = value;
    }
    return result;
}

// ---------------------------------------------------------------------------
// The integrands on a stretch

enum class Integrand : std::uint8_t {
    /// The speed |dC/ds|: the length.
    length,
    /// (X Y' - Y X') / W^2 about the origin: twice the signed area swept.
    area,
};

// Whether the weights of the control points of a span are all the same: then
// the arc is a polynomial one, C = (X / w, Y / w) with w constant.
bool polynomialSpan(const SplineMeaning& meaning, std::size_t span) {
    const auto p = static_cast<std::size_t>(meaning.spline.degree);
    const auto knot = meaning.spans[span].knot;
    for (std::size_t i = knot - p + 1; i <= knot; ++i) {
        if (meaning.weights[i] != meaning.weights[knot - p]) {
            return false;
        }
    }
    return true;
}

// A stretch in s, about a point of the stretch: the homogeneous polynomials
// of the translated curve, X - o_x W and Y - o_y W, W, and their
// derivatives. Translating keeps the terms of the size of the stretch, so
// that the cancellation in D W - X D_w costs little. The speed does not
// change; the integrand of the area does, by a term that `shift` puts back.
struct StretchForm {
    bool polynomial = true;
    /// The constant weight of a polynomial arc.
    Interval weight;
    Polynomial x;
    Polynomial y;
    Polynomial w;
    Polynomial dx;
    Polynomial dy;
    Polynomial dw;
    /// The integral of x y' - y x' about the origin of the area minus the
    /// same about the point of the stretch: (o - g) x (C(to) - C(from)).
    Interval shift;
};

StretchForm stretchForm(const SplineMeaning& meaning, std::size_t span, double from, double to,
                        Point2 areaOrigin) {
    const auto p = static_cast<std::size_t>(meaning.spline.degree);
    StretchForm form;
    form.polynomial = polynomialSpan(meaning, span);
    form.weight = intervalOf(meaning.weights[meaning.spans[span].knot]);
    // Coefficient k is (to - from)^k A^(k)(from) / k!; blossom() with k
    // derivative arguments gives A^(k)(from), the factor p! / (p - k)!
    // included.
    const Interval width = intervalOf(to) - intervalOf(from);
    Interval scale = intervalOf(1.0);
    Polynomial x(p + 1);
    Polynomial y(p + 1);
    for (std::size_t k = 0; k <= p; ++k) {
        const std::vector<double> arguments(p - k, from);
        const HomogeneousInterval value =
            detail::blossom(meaning, span, arguments, static_cast<int>(k));
        x[k] = value.x * scale;
        y[k] = value.y * scale;
        form.w.push_back(value.w * scale);
        scale = exact::quotient(scale * width, intervalOf(static_cast<double>(k + 1)));
    }
    // The point of the stretch: its rounded start (any double point would
    // do; the farther, the wider the intervals).
    const Interval startX = exact::quotient(x.front(), form.w.front());
    const Interval startY = exact::quotient(y.front(), form.w.front());
    const Point2 origin =
        known(startX) && known(startY) ? Point2{startX.centre, startY.centre} : areaOrigin;
    const Interval ox = intervalOf(origin.x);
    const Interval oy = intervalOf(origin.y);
    for (std::size_t k = 0; k <= p; ++k) {
        form.x.push_back(x[k] - (ox * form.w[k]));
        form.y.push_back(y[k] - (oy * form.w[k]));
    }
    form.dx = derivative(form.x);
    form.dy = derivative(form.y);
    form.dw = derivative(form.w);
    const Interval one = intervalOf(1.0);
    const Interval endW = valueAt(form.w, one);
    const Interval chordX = exact::quotient(valueAt(form.x, one), endW) -
                            exact::quotient(form.x.front(), form.w.front());
    const Interval chordY = exact::quotient(valueAt(form.y, one), endW) -
                            exact::quotient(form.y.front(), form.w.front());
    const Interval gapX = ox - intervalOf(areaOrigin.x);
    const Interval gapY = oy - intervalOf(areaOrigin.y);
    form.shift = (gapX * chordY) - (gapY * chordX);
    return form;
}

// The integrand of a stretch as a quotient of two polynomials: the speed
// sqrt(top) / bottom, or the area integrand top / bottom. Multiplying the
// polynomials before taking their ranges keeps the ranges of factors that
// vary together (X and W, say) from widening each other.
struct IntegrandForm {
    Polynomial top;
    Polynomial bottom;
};

IntegrandForm integrandForm(const StretchForm& form, Integrand integrand) {
    if (integrand == Integrand::area) {
        // (X Y' - Y X') / W^2: the terms in W' cancel.
        return IntegrandForm{difference(product(form.x, form.dy), product(form.y, form.dx)),
                             product(form.w, form.w)};
    }
    if (form.polynomial) {
        // |D| / w.
        return IntegrandForm{sum(product(form.dx, form.dx), product(form.dy, form.dy)),
                             {form.weight}};
    }
    // |D W - A D_w| / W^2.
    const auto numeratorX = difference(product(form.dx, form.w), product(form.x, form.dw));
    const auto numeratorY = difference(product(form.dy, form.w), product(form.y, form.dw));
    return IntegrandForm{sum(product(numeratorX, numeratorX), product(numeratorY, numeratorY)),
                         product(form.w, form.w)};
}

// The integrand at s, from the polynomials of the stretch.
Interval integrandAt(const StretchForm& form, Integrand integrand, double s) {
    const Interval at = intervalOf(s);
    const Interval dx = valueAt(form.dx, at);
    const Interval dy = valueAt(form.dy, at);
    if (integrand == Integrand::length && form.polynomial) {
        return exact::quotient(exact::squareRoot((dx * dx) + (dy * dy)), form.weight);
    }
    const Interval x = valueAt(form.x, at);
    const Interval y = valueAt(form.y, at);
    const Interval w = valueAt(form.w, at);
    const Interval square = w * w;
    if (integrand == Integrand::area) {
        return exact::quotient((x * dy) - (y * dx), square);
    }
    const Interval dw = valueAt(form.dw, at);
    const Interval cx = (dx * w) - (x * dw);
    const Interval cy = (dy * w) - (y * dw);
    return exact::quotient(exact::squareRoot((cx * cx) + (cy * cy)), square);
}

// An enclosure of the integral over a stretch.
struct Enclosure {
    Interval integral;
    /// True when the remainder of the rule is far below the radius, which
    /// is then the rounding of the coefficients: cutting the stretch would
    /// not narrow the sum, since each half keeps its share of the rounding.
    bool settled = false;
};

// The ratio of the radius to the remainder above which a stretch is settled.
constexpr double kSettledRatio = 8.0;

// The enclosure of the speed from its range alone: the integral over [0, 1]
// lies in [0, sqrt(max top) / min bottom], which holds also where the speed
// may vanish and its series say nothing.
Interval speedRange(const Interval& top, const Interval& bottom) {
    const double highest = upperBound(top);
    if (!std::isfinite(highest)) {
        return exact::unknownInterval();
    }
    if (highest == 0.0) {
        return zeroInterval();
    }
    const Interval root{upperBound(exact::squareRoot(Interval{highest, 0.0})), 0.0};
    const double bound = upperBound(exact::quotient(root, bottom));
    if (!std::isfinite(bound)) {
        return exact::unknownInterval();
    }
    return Interval{0.5 * bound, 0.5 * bound};
}

// An interval around the exact integral of the integrand over the stretch,
// about the point of the stretch for an area.
Enclosure localIntegral(const StretchForm& form, Integrand integrand) {
    const IntegrandForm quotientForm = integrandForm(form, integrand);
    const Series top = seriesOf(quotientForm.top);
    const Series bottom = seriesOf(quotientForm.bottom);
    const auto divide = [&quotientForm, &bottom](const Series& numerator) {
        return quotientForm.bottom.size() == 1 ? scaled(numerator, bottom[0])
                                               : quotient(numerator, bottom);
    };
    Series series;
    Interval range;
    if (integrand == Integrand::area) {
        series = divide(top);
        range = series[0];
    } else {
        series = divide(squareRoot(top));
        range = speedRange(top[0], bottom[0]);
        if (!known(range) || (known(series[0]) && series[0].radius < range.radius)) {
            range = series[0];
        }
    }
    const double slope = upperBound(series[1]);
    if (!known(series[kSeriesOrder]) || !std::isfinite(slope)) {
        return Enclosure{range, false};
    }
    const Interval nodeShift{0.0, slope * kNodeError};
    const Interval remainder =
        Interval{kRemainderFactor, kRemainderFactor * kConstantError} * series[kSeriesOrder];
    Interval sum = remainder;
    for (const Node& node : kRule) {
        const Interval value = integrandAt(form, integrand, node.abscissa) + nodeShift;
        sum = sum + (Interval{node.weight, node.weight * kConstantError} * value);
    }
    if (!known(sum) || (known(range) && range.radius < sum.radius)) {
        return Enclosure{range, false};
    }
    return Enclosure{sum, kSettledRatio * upperBound(remainder) <= sum.radius};
}

// An interval around the exact integral of the integrand over the stretch,
// about the origin of the area for an area.
Enclosure stretchIntegral(const StretchForm& form, Integrand integrand) {
    Enclosure local = localIntegral(form, integrand);
    if (integrand == Integrand::area) {
        local.integral = local.integral + form.shift;
    }
    return local;
}

// The integral of the integrand over [from, to] within [0, 1], by the same
// rule, rounded: its error is at most that of the whole stretch (the Taylor
// coefficients over the stretch hold over any part of it, multiplied by
// powers of to - from <= 1).
double partialIntegral(const StretchForm& form, Integrand integrand, double from, double to) {
    const double width = to - from;
    double sum = 0.0;
    for (const Node& node : kRule) {
        sum += node.weight * integrandAt(form, integrand, from + (width * node.abscissa)).centre;
    }
    return width * sum;
}

// ---------------------------------------------------------------------------
// The adaptive integration over the curve

struct Stretch {
    std::size_t span = 0;
    double from = 0.0;
    double to = 0.0;
    Interval integral;
    bool settled = false;
};

class Integration {
public:
    Integration(const SplineMeaning& meaning, Integrand integrand, Point2 origin)
        : m_meaning(meaning), m_integrand(integrand), m_origin(origin), m_fixed(zeroInterval()) {
        for (std::size_t span = 0; span < meaning.spans.size(); ++span) {
            const auto& bezier = meaning.spans[span];
            if (bezier.constant) {
                continue;  // The curve stays at a point: nothing to integrate.
            }
            if (integrand == Integrand::area && polynomialSpan(meaning, span)) {
                m_fixed = m_fixed + polynomialArea(span);
                continue;
            }
            m_stretches.push_back(evaluate(span, bezier.start, bezier.end));
        }
    }

    // The sum of the enclosures, in the order of the curve.
    [[nodiscard]] Interval total() const {
        Interval sum = m_fixed;
        for (const auto& stretch : m_stretches) {
            sum = sum + stretch.integral;
        }
        return sum;
    }

    // Cuts the widest stretches until the radius of total() is at most
    // budget(total()).
    template <class Budget>
    void refine(Budget budget) {
        while (m_stretches.size() < kMaxStretches) {
            const Interval sum = total();
            if (known(sum) && sum.radius <= budget(sum)) {
                return;
            }
            std::optional<std::size_t> widest;
            for (std::size_t i = 0; i < m_stretches.size(); ++i) {
                const auto& stretch = m_stretches[i];
                const double middle = stretch.from + (0.5 * (stretch.to - stretch.from));
                if (stretch.settled || !strictlyBetween(stretch.from, middle, stretch.to)) {
                    continue;  // Settled, or no double between its ends.
                }
                if (!widest || !(stretch.integral.radius <= m_stretches[*widest].integral.radius)) {
                    widest = i;
                }
            }
            if (!widest) {
                return;
            }
            const Stretch stretch = m_stretches[*widest];
            const double middle = stretch.from + (0.5 * (stretch.to - stretch.from));
            m_stretches[*widest] = evaluate(stretch.span, stretch.from, middle);
            m_stretches.insert(m_stretches.begin() + static_cast<std::ptrdiff_t>(*widest) + 1,
                               evaluate(stretch.span, middle, stretch.to));
        }
    }

    [[nodiscard]] const std::vector<Stretch>& stretches() const noexcept { return m_stretches; }

    [[nodiscard]] StretchForm form(const Stretch& stretch) const {
        return stretchForm(m_meaning, stretch.span, stretch.from, stretch.to, m_origin);
    }

private:
    [[nodiscard]] Stretch evaluate(std::size_t span, double from, double to) const {
        const Enclosure enclosure =
            stretchIntegral(stretchForm(m_meaning, span, from, to, m_origin), m_integrand);
        return Stretch{span, from, to, enclosure.integral, enclosure.settled};
    }

    // The integral of x y' - y x' over a polynomial span, about the origin,
    // by the closed formula on its Bezier coefficients.
    [[nodiscard]] Interval polynomialArea(std::size_t span) const {
        const auto p = static_cast<std::size_t>(m_meaning.spline.degree);
        const auto& points = m_meaning.spans[span].points;
        std::vector<Interval> x;
        std::vector<Interval> y;
        for (const auto& point : points) {
            x.push_back(exact::quotient(point.x, point.w) - intervalOf(m_origin.x));
            y.push_back(exact::quotient(point.y, point.w) - intervalOf(m_origin.y));
        }
        // M_ij = p (I(i, j - 1) - I(i, j)), with I(i, k) the integral of
        // B_(i,p) B_(k,p-1) = binomial(p, i) binomial(p - 1, k) /
        // (2p binomial(2p - 1, i + k)), zero for k outside 0 ... p - 1.
        const auto product = [p](std::size_t i, std::size_t k) {
            if (k >= p) {
                return zeroInterval();
            }
            return exact::quotient(
                intervalOf(binomial(p, i) * binomial(p - 1, k)),
                intervalOf(2.0 * static_cast<double>(p) * binomial((2 * p) - 1, i + k)));
        };
        const auto moment = [p, &product](std::size_t i, std::size_t j) {
            const Interval before = j == 0 ? zeroInterval() : product(i, j - 1);
            return intervalOf(static_cast<double>(p)) * (before - product(i, j));
        };
        Interval sum = zeroInterval();
        for (std::size_t i = 0; i <= p; ++i) {
            for (std::size_t j = i + 1; j <= p; ++j) {
                const Interval cross = (x[i] * y[j]) - (x[j] * y[i]);
                sum = sum + (cross * (moment(i, j) - moment(j, i)));
            }
        }
        return sum;
    }

    const SplineMeaning& m_meaning;
    Integrand m_integrand;
    Point2 m_origin;
    Interval m_fixed;
    std::vector<Stretch> m_stretches;
};

Interval lengthOf(Integration& integration, double magnitude) {
    integration.refine([magnitude](const Interval& sum) {
        return kLengthBudget * std::max(magnitude, sum.centre - sum.radius);
    });
    return integration.total();
}

std::optional<Diagnosis> checkDistance(double distance) {
    if (!std::isfinite(distance)) {
        return diagnosis(DiagnosisCode::invalidValue, 1, "the distance is NaN or infinite");
    }
    if (distance < 0.0) {
        return diagnosis(DiagnosisCode::outOfDomain, 1, "the distance is below zero");
    }
    return std::nullopt;
}

// The station at an end: the point of endpoints(), bit for bit; on a closed
// spline the end is the start, atStart with u_p.
SplineStation endStation(const SplineMeaning& meaning, bool atStart) {
    if (atStart || meaning.closed) {
        return SplineStation{meaning.start.rounded,
                             SplinePosition{Location::atStart, meaning.first}};
    }
    return SplineStation{meaning.end.rounded, SplinePosition{Location::atEnd, meaning.last}};
}

// The local parameter theta in [0, 1] of the stretch where the integral from
// its start (fromStart) or to its end (otherwise) equals target: protected
// Newton, the bracket halved when a step leaves it.
double searchStretch(const StretchForm& form, bool fromStart, double target, double tolerance) {
    double low = 0.0;
    double high = 1.0;
    const double whole = partialIntegral(form, Integrand::length, 0.0, 1.0);
    double theta = whole > 0.0 ? std::clamp(target / whole, 0.0, 1.0) : 0.5;
    if (!fromStart) {
        theta = 1.0 - theta;
    }
    for (int step = 0; step < kMaxSearchSteps; ++step) {
        // The excess of the distance reached at theta: increasing in theta.
        const double excess = fromStart
                                  ? partialIntegral(form, Integrand::length, 0.0, theta) - target
                                  : target - partialIntegral(form, Integrand::length, theta, 1.0);
        if (std::fabs(excess) <= tolerance) {
            return theta;
        }
        if (excess > 0.0) {
            high = theta;
        } else {
            low = theta;
        }
        const double speed = integrandAt(form, Integrand::length, theta).centre;
        double next = speed > 0.0 ? theta - (excess / speed) : low;
        if (!strictlyBetween(low, next, high)) {
            next = low + (0.5 * (high - low));
        }
        if (!strictlyBetween(low, next, high)) {
            return theta;  // The bracket holds no other double.
        }
        theta = next;
    }
    return theta;
}

}  // namespace

Result<double> length(const Spline& spline) {
    const auto meaning = detail::checkedSpline(spline, 0);
    if (!meaning.hasValue()) {
        return meaning.diagnosis();
    }
    Integration integration(meaning.value(), Integrand::length, Point2{0.0, 0.0});
    return lengthOf(integration, meaning.value().magnitude).centre;
}

Result<SplineStation> pointAtDistance(const Spline& spline, MeasuredFrom from, double distance) {
    const auto checked = detail::checkedSpline(spline, 0);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    if (const auto found = checkDistance(distance)) {
        return *found;
    }
    const SplineMeaning& meaning = checked.value();
    const bool fromStart = from == MeasuredFrom::start;
    Integration integration(meaning, Integrand::length, Point2{0.0, 0.0});
    // The same steps as length(), so the same double.
    const double total = lengthOf(integration, meaning.magnitude).centre;
    if (distance > total) {
        return diagnosis(DiagnosisCode::outOfDomain, 1,
                         "the distance is above the length of the spline");
    }
    if (distance == 0.0) {
        return endStation(meaning, fromStart);
    }
    if (distance == total) {
        return endStation(meaning, !fromStart);
    }

    const double scale = std::max(meaning.magnitude, distance);
    integration.refine([scale](const Interval&) { return kStationBudget * scale; });
    const auto& stretches = integration.stretches();
    // The stretch where the distance is reached, walking from the chosen end,
    // and what is left of the distance there.
    std::size_t found = fromStart ? stretches.size() - 1 : 0;
    double left = 0.0;
    bool reached = false;
    Interval walked = zeroInterval();
    for (std::size_t k = 0; k < stretches.size(); ++k) {
        const std::size_t index = fromStart ? k : stretches.size() - 1 - k;
        const Interval next = walked + stretches[index].integral;
        if (next.centre >= distance) {
            found = index;
            left = distance - walked.centre;
            reached = true;
            break;
        }
        walked = next;
    }
    const Stretch& stretch = stretches[found];
    double theta = fromStart ? 1.0 : 0.0;
    if (reached) {
        theta = searchStretch(integration.form(stretch), fromStart, left,
                              kStationBudget * 0x1p-4 * scale);
    }
    double parameter = stretch.from + (theta * (stretch.to - stretch.from));
    parameter = std::clamp(parameter, stretch.from, stretch.to);
    // Only the exact ends are atStart and atEnd (arc_length.hpp): a distance
    // strictly between them stays strictly inside the useful interval.
    if (parameter <= meaning.first) {
        parameter = std::nextafter(meaning.first, meaning.last);
    }
    if (parameter >= meaning.last) {
        parameter = std::nextafter(meaning.last, meaning.first);
    }
    return SplineStation{detail::roundedPointAt(meaning, parameter),
                         SplinePosition{Location::inside, parameter}};
}

Result<double> area(const Spline& spline) {
    const auto checked = detail::checkedSpline(spline, 0);
    if (!checked.hasValue()) {
        return checked.diagnosis();
    }
    const SplineMeaning& meaning = checked.value();
    // About the start, so that the terms stay of the size of the curve.
    const Point2 origin = meaning.start.rounded;
    Integration integration(meaning, Integrand::area, origin);
    const double budget = 2.0 * kAreaBudget * meaning.magnitude * meaning.magnitude;
    integration.refine([budget](const Interval&) { return budget; });
    // The chord from the end back to the start: the cross product of the two
    // ends about the origin.
    const auto start = meaning.spans.front().points.front();
    const auto end = meaning.spans.back().points.back();
    const Interval sx = exact::quotient(start.x, start.w) - intervalOf(origin.x);
    const Interval sy = exact::quotient(start.y, start.w) - intervalOf(origin.y);
    const Interval ex = exact::quotient(end.x, end.w) - intervalOf(origin.x);
    const Interval ey = exact::quotient(end.y, end.w) - intervalOf(origin.y);
    const Interval twice = integration.total() + ((ex * sy) - (ey * sx));
    return 0.5 * std::fabs(twice.centre);
}

}  // namespace solid_space::geom2d

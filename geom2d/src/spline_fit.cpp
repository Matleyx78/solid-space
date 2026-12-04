// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// The spline through fit points and Kink (spline_fit.hpp; ADR 0023, points 2-5
// and 8; stage 0.4, package PS5).
//
// The construction. Let Q_0 ... Q_m be the fit points (for a closed spline
// Q_m = Q_0), d_k = |Q_(k+1) - Q_k| and h_k = d_k (chord), sqrt(d_k)
// (squareRoot) or 1 (uniform), so that the parameters are t_0 = 0 and
// t_(k+1) = t_k + h_k. Everything below is stated about the exact numbers
// computed from the doubles of the input: the exact parameters, not their
// rounded values. The knots and the control points of the result are both
// rounded outputs of that exact construction, within the errors that
// spline_fit.hpp declares (kRelativeFitError).
//
// The cubic C^2 spline with simple knots t_1 ... t_(m-1) and the clamped ends
// t_0 and t_m is written with its derivatives s_k = C'(t_k) at the knots,
// unknown, as Hermite data: on [t_k, t_(k+1)] the curve is the cubic with
// C(t_k) = Q_k, C(t_(k+1)) = Q_(k+1), C'(t_k) = s_k, C'(t_(k+1)) = s_(k+1).
// The continuity of C'' at an inner knot t_k gives the classic row (C. de
// Boor, A Practical Guide to Splines, chapter 4), divided here by
// h_(k-1) + h_k:
//     a_k s_(k-1) + 2 s_k + b_k s_(k+1) = 3 (a_k g_(k-1) + b_k g_k),
//     a_k = h_k / (h_(k-1) + h_k),  b_k = h_(k-1) / (h_(k-1) + h_k),
// with g_k = (Q_(k+1) - Q_k) / h_k the slope of the chord. At an open end
// without a tangent C'' = 0 gives 2 s_0 + s_1 = 3 g_0 and
// s_(m-1) + 2 s_m = 3 g_(m-1); with a tangent s_0 (or s_m) is the unit vector
// of the tangent times S / t_m, S the sum of the distances (spline_fit.hpp).
// A closed spline without a tangent has the inner row also at t_0 = t_m, with
// the indices taken around the loop (s_m = s_0): a cyclic system. A closed
// spline with a tangent is the open system with the tangent at both ends.
//
// Every row is strictly diagonally dominant: 2 against a_k + b_k = 1, or 2
// against 1 at a natural end, or 1 against 0 for a given tangent. So the
// matrix A has ||A^-1|| <= 1 in the infinity norm (Varah), |s_k| <= 3 max|g|
// componentwise (plus |S / t_m| for a given tangent, which is at most max|g|),
// and Gaussian elimination without pivoting, in the fixed order of the rows,
// keeps every Schur complement diagonally dominant: the pivots stay at least
// 1, every multiplier is at most 1 and the growth factor at most 2 (Wilkinson).
// The cyclic system is eliminated the same way, with the column and the row
// of the last unknown carried along (the bordered form); the same argument
// holds for it, since its Schur complements are diagonally dominant as well.
//
// The control points of the clamped spline, m + 3 of them, are then the
// Bezier points next to the ends and the blossoms at the inner knots:
//     P_0 = Q_0, P_1 = Q_0 + h_0 s_0 / 3,
//     P_(k+1) = B(t_(k-1), t_k, t_(k+1)) for 1 <= k <= m - 1,
//     P_(m+1) = Q_m - h_(m-1) s_m / 3, P_(m+2) = Q_m,
// where B is the blossom of either cubic next to t_k (they agree when an
// argument is t_k, since the spline is C^2 there). It is computed from the
// longer of the two spans, so that its extrapolation factor is at most 1: with
// h_(k-1) <= h_k, from the span on the right,
//     c_1 = Q_k + h_k s_k / 3, c_2 = Q_(k+1) - h_k s_(k+1) / 3,
//     P_(k+1) = c_1 - (h_(k-1) / h_k) (c_2 - c_1),
// and symmetrically from the span on the left otherwise.
//
// Why double-double. The exact control points can be very sensitive to the
// parameters: next to a span much shorter than its neighbour (1e-3 against
// 1e5) a control point moves by thousands of times the error of a knot. So
// the knots rounded to double cannot be the input of the system, and every
// quantity above is computed in double-double arithmetic ("wide" numbers,
// about 106 bits), from the exact differences of the input coordinates. The
// operations are those of J.-M. Muller, M. Joldes and V. Popescu, "Tight and
// rigorous error bounds for basic building blocks of double-word
// arithmetic" (ACM TOMS 44, 2017), whose relative errors are at most 3u^2
// (sum), 5u^2 (product), 10u^2 (quotient), with u = 2^-53; the square root
// takes one Newton step from std::sqrt and is within 4u^2. Below, eps = 2^-100
// bounds each of them with room to spare. Only sums, products, quotients,
// std::sqrt and std::fma are used, all correctly rounded (ADR 0008, point 5).
//
// The error, for data of magnitude M >= 2^-50 (curves.hpp). Every d_k is at
// most 2 sqrt(2) M and has a relative error of at most 3 eps; every h_k at
// most 4 eps; every t_k, a sum of positive terms, at most (m + 4) eps, which
// is below 2^-60 for any number of points that fits in memory. A knot is t_k
// rounded to the nearest double: within 2^-53 t_k + 2^-60 t_k of the exact
// one, inside kRelativeFitError times the largest knot. In the system, the
// coefficients a_k, b_k and the right-hand sides carry relative errors of a
// few eps; with the growth factor 2 and ||A^-1|| <= 1, the computed slopes are
// within 100 eps max|g| of the exact ones (componentwise; the backward error
// of the elimination of a tridiagonal, or bordered tridiagonal, matrix does
// not grow with its size). The magnitudes that build a control point are
// bounded by the data: h_k |s_j| <= 3 h_k max|g| <= 3 max d <= 9 M for chord
// (|g| = 1), uniform (h = 1, |g| = d) and squareRoot (h_k |g_j| = sqrt(d_k
// d_j)), and |Q_(k+1) - Q_k| <= 3 M. So every control point is within 20 M of
// a fit point, its wide value within 2^-90 M of the exact one, and the final
// rounding to a double adds at most 2^-53 * 21 M < 2^-48 M. The total is below
// 2^-47 M, inside kRelativeFitError * M = 2^-44 M. The first and last control
// points are Q_0 and Q_m themselves, bit for bit.
//
// Constructions outside the domain (#356, #357). The exact parameters are
// known within a relative 2^-60, far inside the declared error: a step h_k
// below 2^-45 t_m gives outOfDomain (input 0), so two parameters within
// kRelativeFitError t_m of each other give outOfDomain or, between 2^-45 and
// 2^-44 t_m, a spline (the band), and farther apart always a spline whose
// rounded knots increase strictly (their gap is then above 2^7 ulp). A knot or
// a control point rounded to a double beyond robust::kMaxCoordinate gives
// outOfDomain (input 0): its error is far below the declared one, so this is
// the band of spline_fit.hpp. Last, the result is checked with the data checks
// of spline.hpp (checkSpline() of PS2): only data far below the domain, where
// no error bound holds (curves.hpp), could fail them, and they give
// outOfDomain (input 0) too, never a spline that spline.hpp refuses.
//
// The tolerance (D3 of Tecnigrafo; ADR 0023, point 4). With a tolerance above
// 0 the knots, the number of control points and the end conditions stay those
// of tolerance 0, and the curve is the interpolation above of other targets
// Q'_k instead of Q_k: Q'_0 = Q_0 and Q'_m = Q_m, and every inner Q'_k within
// the tolerance of Q_k. So the exact curve passes through Q'_k at t_k, and Q_k
// lies within the tolerance of it; the returned control points are within
// the error above of the exact ones (with Q' in place of Q). The targets are
// chosen by a fixed number of smoothing steps (kSmoothingSteps) of Jacobi
// type: at each step every inner target moves to the point at t_k of the
// chord between its two neighbouring targets (the discrete curve with no
// bend there), and is then pulled back onto the disc of radius
// (1 - 2^-40) * tolerance around Q_k if it left it. The steps damp the second
// differences of the targets, so the curve bends less wherever the tolerance
// lets it; the slightly smaller disc keeps the rounding of the step inside the
// tolerance. The order of the operations is fixed and nothing depends on the
// system, so the result is deterministic (ADR 0008, point 5). If the targets
// give a spline that spline.hpp refuses (a degenerate curve when every target
// collapses onto the same point, or a control point beyond the domain), the
// result is the interpolation with tolerance 0, which satisfies the contract
// as well.
//
// Kink. The parts are the clamped interpolations of Q_0 ... Q_i and
// Q_i ... Q_m with the derivatives s_0, s_i and s_i, s_m of the fit with
// tolerance 0 at their ends (spline_fit.hpp). A complete cubic interpolation
// is unique, so each part is the fit itself on its interval: its control
// points are those above, computed from the same slopes, with the Bezier
// points Q_i - h_(i-1) s_i / 3 and Q_i + h_i s_i / 3 next to the corner, and
// the knot t_i repeated four times between two copies of Q_i.

#include "solid_space/geom2d/spline_fit.hpp"

#include "solid_space/robust/point.hpp"
#include "spline_meaning.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace solid_space::geom2d {
namespace {

// ---------------------------------------------------------------------------
// Double-double arithmetic

/// hi + lo, with |lo| at most half an ulp of hi: about 106 bits.
struct Wide {
    double hi = 0.0;
    double lo = 0.0;
};

/// a + b exactly (Knuth), with no condition on a and b.
Wide twoSum(double a, double b) noexcept {
    const double sum = a + b;
    const double bVirtual = sum - a;
    const double aVirtual = sum - bVirtual;
    return {sum, (a - aVirtual) + (b - bVirtual)};
}

/// a + b exactly when a = 0 or |a| >= |b| (Dekker).
Wide fastTwoSum(double a, double b) noexcept {
    const double sum = a + b;
    return {sum, b - (sum - a)};
}

/// a * b exactly, when the product and its residual do not underflow; the
/// fused multiply-add is correctly rounded by IEEE 754.
Wide twoProduct(double a, double b) noexcept {
    const double product = a * b;
    return {product, std::fma(a, b, -product)};
}

Wide wide(double value) noexcept {
    return {value, 0.0};
}

/// The exact difference of two doubles.
Wide difference(double a, double b) noexcept {
    return twoSum(a, -b);
}

/// AccurateDWPlusDW of Joldes, Muller and Popescu: relative error <= 3u^2.
Wide operator+(const Wide& a, const Wide& b) noexcept {
    const Wide high = twoSum(a.hi, b.hi);
    const Wide low = twoSum(a.lo, b.lo);
    const Wide first = fastTwoSum(high.hi, high.lo + low.hi);
    return fastTwoSum(first.hi, first.lo + low.lo);
}

Wide operator-(const Wide& a) noexcept {
    return {-a.hi, -a.lo};
}

Wide operator-(const Wide& a, const Wide& b) noexcept {
    return a + (-b);
}

/// DWTimesDW (with fused multiply-add) of Joldes, Muller and Popescu:
/// relative error <= 5u^2.
Wide operator*(const Wide& a, const Wide& b) noexcept {
    const Wide product = twoProduct(a.hi, b.hi);
    const double cross = std::fma(a.lo, b.hi, a.hi * b.lo);
    return fastTwoSum(product.hi, product.lo + cross);
}

/// DWDivDW of Joldes, Muller and Popescu: relative error <= 10u^2.
/// Precondition: b is not zero.
Wide operator/(const Wide& a, const Wide& b) noexcept {
    const double first = a.hi / b.hi;
    const Wide remainder = a - b * wide(first);
    const double second = remainder.hi / b.hi;
    return fastTwoSum(first, second);
}

/// The square root of a positive wide number: one Newton step from the
/// correctly rounded std::sqrt of hi, which squares its relative error u.
Wide squareRoot(const Wide& a) noexcept {
    const double root = std::sqrt(a.hi);
    const Wide residual = a - twoProduct(root, root);
    return fastTwoSum(root, residual.hi / (2.0 * root));
}

/// A point or a vector of wide numbers.
struct Wide2 {
    Wide x;
    Wide y;
};

Wide2 operator+(const Wide2& a, const Wide2& b) noexcept {
    return {a.x + b.x, a.y + b.y};
}

Wide2 operator-(const Wide2& a, const Wide2& b) noexcept {
    return {a.x - b.x, a.y - b.y};
}

Wide2 operator*(const Wide& factor, const Wide2& v) noexcept {
    return {factor * v.x, factor * v.y};
}

Wide2 wide(Point2 point) noexcept {
    return {wide(point.x), wide(point.y)};
}

/// The exact vector from a to b.
Wide2 difference(Point2 b, Point2 a) noexcept {
    return {difference(b.x, a.x), difference(b.y, a.y)};
}

/// The double nearest to the wide value (hi is fl(hi + lo)).
Point2 rounded(const Wide2& v) noexcept {
    return {v.x.hi, v.y.hi};
}

/// The power of two 2^e nearest below max(|x|, |y|), as the exponent e, to
/// scale a nonzero vector near 1 exactly before squaring it (no overflow or
/// underflow of the squares). Precondition: x or y is a finite nonzero value.
int scaleExponent(double x, double y) noexcept {
    return std::ilogb(std::max(std::fabs(x), std::fabs(y)));
}

/// |v| for a nonzero vector of wide numbers, through an exact scaling by a
/// power of two.
Wide length(const Wide2& v) noexcept {
    const int exponent = scaleExponent(v.x.hi, v.y.hi);
    const Wide2 scaled{{std::ldexp(v.x.hi, -exponent), std::ldexp(v.x.lo, -exponent)},
                       {std::ldexp(v.y.hi, -exponent), std::ldexp(v.y.lo, -exponent)}};
    const Wide root = squareRoot(scaled.x * scaled.x + scaled.y * scaled.y);
    return {std::ldexp(root.hi, exponent), std::ldexp(root.lo, exponent)};
}

// ---------------------------------------------------------------------------
// The fit data

/// The smallest step h_k, relative to t_m, that the construction accepts
/// (#357): 2^-45, half of kRelativeFitError, so that two exact parameters
/// within kRelativeFitError t_m of each other fall in the band and farther
/// apart always give a spline.
constexpr double kSmallestStep = 0x1p-45;

/// The share of the tolerance that a target may move (1 - 2^-40), so that the
/// rounding of a smoothing step stays inside the tolerance.
constexpr double kToleranceShare = 1.0 - 0x1p-40;

/// The number of smoothing steps of the targets with a tolerance: enough to
/// damp the bends between neighbouring points, fixed so that the result does
/// not depend on a stopping test.
constexpr int kSmoothingSteps = 64;

Diagnosis fitDiagnosis(DiagnosisCode code, std::size_t input, const char* message) {
    return Diagnosis{code, input, std::string(message)};
}

bool isFinite(Point2 point) noexcept {
    return std::isfinite(point.x) && std::isfinite(point.y);
}

bool beyondDomain(double value) noexcept {
    return std::fabs(value) > robust::kMaxCoordinate;
}

bool samePoint(Point2 a, Point2 b) noexcept {
    return a.x == b.x && a.y == b.y;
}

/// The fit points without the closing point of a closed spline (FitData).
std::size_t distinctPointCount(const FitData& fit) noexcept {
    const auto& points = fit.points;
    if (fit.closed && points.size() >= 2 && samePoint(points.front(), points.back())) {
        return points.size() - 1;
    }
    return points.size();
}

/// The checks of the fit data, in the order of spline_fit.hpp.
std::optional<Diagnosis> checkFitData(const FitData& fit) {
    for (const auto point : fit.points) {
        if (!isFinite(point)) {
            return fitDiagnosis(DiagnosisCode::invalidValue, 0,
                                "a fit point has a NaN or infinite coordinate");
        }
    }
    for (const auto& tangent : {fit.startTangent, fit.endTangent}) {
        if (tangent && !isFinite(*tangent)) {
            return fitDiagnosis(DiagnosisCode::invalidValue, 0,
                                "a tangent has a NaN or infinite component");
        }
    }
    if (!std::isfinite(fit.tolerance)) {
        return fitDiagnosis(DiagnosisCode::invalidValue, 0, "the tolerance is NaN or infinite");
    }
    if (fit.tolerance < 0.0) {
        return fitDiagnosis(DiagnosisCode::invalidValue, 0, "the tolerance is negative");
    }
    const std::size_t count = distinctPointCount(fit);
    if (count < (fit.closed ? 3U : 2U)) {
        return fitDiagnosis(DiagnosisCode::invalidValue, 0,
                            fit.closed ? "a closed spline needs at least three fit points"
                                       : "a spline needs at least two fit points");
    }
    for (std::size_t k = 0; k + 1 < count; ++k) {
        if (samePoint(fit.points[k], fit.points[k + 1])) {
            return fitDiagnosis(DiagnosisCode::invalidValue, 0,
                                "two consecutive fit points are the same point");
        }
    }
    if (fit.closed && samePoint(fit.points[count - 1], fit.points[0])) {
        return fitDiagnosis(DiagnosisCode::invalidValue, 0,
                            "two consecutive fit points are the same point");
    }
    for (const auto& tangent : {fit.startTangent, fit.endTangent}) {
        if (tangent && tangent->x == 0.0 && tangent->y == 0.0) {
            return fitDiagnosis(DiagnosisCode::invalidValue, 0, "a tangent is the zero vector");
        }
    }
    for (const auto point : fit.points) {
        if (beyondDomain(point.x) || beyondDomain(point.y)) {
            return fitDiagnosis(DiagnosisCode::outOfDomain, 0,
                                "a fit point has a coordinate beyond the domain");
        }
    }
    if (beyondDomain(fit.tolerance)) {
        return fitDiagnosis(DiagnosisCode::outOfDomain, 0, "the tolerance is beyond the domain");
    }
    return std::nullopt;
}

/// The fit points Q_0 ... Q_m, the closing point Q_m = Q_0 of a closed spline
/// included, and the derivatives prescribed at the ends.
struct Construction {
    std::vector<Point2> points;
    bool closed = false;
    /// h_0 ... h_(m-1).
    std::vector<Wide> steps;
    /// t_0 ... t_m.
    std::vector<Wide> parameters;
    /// s_0 and s_m when given (a closed spline with a tangent has both).
    std::optional<Wide2> startDerivative;
    std::optional<Wide2> endDerivative;
};

/// The derivative of a given tangent: its unit vector times S / t_m.
Wide2 tangentDerivative(Point2 tangent, const Wide& scale) noexcept {
    const Wide2 vector = wide(tangent);
    const Wide norm = length(vector);
    return {(vector.x / norm) * scale, (vector.y / norm) * scale};
}

/// The parameters and the end conditions, or outOfDomain for a construction
/// beyond the domain (#356, #357). Precondition: checkFitData() gives nothing.
Result<Construction> prepare(const FitData& fit) {
    Construction result;
    result.closed = fit.closed;
    const std::size_t count = distinctPointCount(fit);
    result.points.assign(fit.points.begin(),
                         fit.points.begin() + static_cast<std::ptrdiff_t>(count));
    if (fit.closed) {
        result.points.push_back(fit.points.front());
    }
    const std::size_t m = result.points.size() - 1;
    result.steps.reserve(m);
    result.parameters.reserve(m + 1);
    result.parameters.push_back(wide(0.0));
    Wide sum = wide(0.0);
    for (std::size_t k = 0; k < m; ++k) {
        const Wide distance = length(difference(result.points[k + 1], result.points[k]));
        sum = sum + distance;
        Wide step = distance;
        if (fit.knots == KnotParameterization::squareRoot) {
            step = squareRoot(distance);
        } else if (fit.knots == KnotParameterization::uniform) {
            step = wide(1.0);
        }
        result.steps.push_back(step);
        result.parameters.push_back(result.parameters.back() + step);
    }
    const Wide last = result.parameters.back();
    if (beyondDomain(last.hi)) {
        return fitDiagnosis(DiagnosisCode::outOfDomain, 0, "a knot would be beyond the domain");
    }
    for (const auto& step : result.steps) {
        if (!(step.hi >= kSmallestStep * last.hi)) {
            return fitDiagnosis(DiagnosisCode::outOfDomain, 0,
                                "two parameters are too close to be told apart");
        }
    }
    for (std::size_t k = 0; k < m; ++k) {
        if (!(result.parameters[k + 1].hi > result.parameters[k].hi)) {
            return fitDiagnosis(DiagnosisCode::outOfDomain, 0,
                                "two parameters are too close to be told apart");
        }
    }
    // S / t_m: 1 for chord, where S and t_m are the same sum.
    const Wide scale = fit.knots == KnotParameterization::chord ? wide(1.0) : sum / last;
    if (fit.startTangent) {
        result.startDerivative = tangentDerivative(*fit.startTangent, scale);
    }
    if (fit.closed) {
        result.endDerivative = result.startDerivative;
    } else if (fit.endTangent) {
        result.endDerivative = tangentDerivative(*fit.endTangent, scale);
    }
    return result;
}

// ---------------------------------------------------------------------------
// The system of the slopes

/// A row of the system: lower * s_(k-1) + 2 * s_k + upper * s_(k+1) = right,
/// or s_k = right when fixed (a given tangent). For a cyclic system the
/// indices are taken around the loop.
struct Row {
    Wide lower;
    Wide diagonal;
    Wide upper;
    Wide2 right;
};

/// The rows of the slopes for the targets (the fit points, or the moved
/// targets of a tolerance), as described at the top.
std::vector<Row> slopeRows(const Construction& construction, const std::vector<Point2>& targets,
                           bool cyclic) {
    const std::size_t m = construction.steps.size();
    const auto& h = construction.steps;
    std::vector<Wide2> chords;
    chords.reserve(m);
    for (std::size_t k = 0; k < m; ++k) {
        const Wide2 delta = difference(targets[k + 1], targets[k]);
        chords.push_back({delta.x / h[k], delta.y / h[k]});
    }
    const Wide three = wide(3.0);
    const auto inner = [&](std::size_t before, std::size_t after) {
        const Wide total = h[before] + h[after];
        const Wide lower = h[after] / total;
        const Wide upper = h[before] / total;
        return Row{lower,
                   wide(2.0),
                   upper,
                   {three * (lower * chords[before].x + upper * chords[after].x),
                    three * (lower * chords[before].y + upper * chords[after].y)}};
    };
    std::vector<Row> rows;
    if (cyclic) {
        rows.reserve(m);
        rows.push_back(inner(m - 1, 0));
        for (std::size_t k = 1; k < m; ++k) {
            rows.push_back(inner(k - 1, k));
        }
        return rows;
    }
    rows.reserve(m + 1);
    if (construction.startDerivative) {
        rows.push_back(Row{wide(0.0), wide(1.0), wide(0.0), *construction.startDerivative});
    } else {
        rows.push_back(Row{wide(0.0), wide(2.0), wide(1.0), three * chords[0]});
    }
    for (std::size_t k = 1; k < m; ++k) {
        rows.push_back(inner(k - 1, k));
    }
    if (construction.endDerivative) {
        rows.push_back(Row{wide(0.0), wide(1.0), wide(0.0), *construction.endDerivative});
    } else {
        rows.push_back(Row{wide(1.0), wide(2.0), wide(0.0), three * chords[m - 1]});
    }
    return rows;
}

/// The tridiagonal system, eliminated in the order of the rows (Thomas).
std::vector<Wide2> solveTridiagonal(std::vector<Row> rows) {
    const std::size_t n = rows.size();
    for (std::size_t k = 1; k < n; ++k) {
        const Wide factor = rows[k].lower / rows[k - 1].diagonal;
        rows[k].diagonal = rows[k].diagonal - factor * rows[k - 1].upper;
        rows[k].right = rows[k].right - factor * rows[k - 1].right;
    }
    std::vector<Wide2> solution(n);
    solution[n - 1] = {rows[n - 1].right.x / rows[n - 1].diagonal,
                       rows[n - 1].right.y / rows[n - 1].diagonal};
    for (std::size_t k = n - 1; k-- > 0;) {
        const Wide2 rest = rows[k].right - rows[k].upper * solution[k + 1];
        solution[k] = {rest.x / rows[k].diagonal, rest.y / rows[k].diagonal};
    }
    return solution;
}

/// The cyclic tridiagonal system (n >= 3), eliminated in the order of the rows
/// with the column and the row of the last unknown carried along.
std::vector<Wide2> solveCyclic(const std::vector<Row>& rows) {
    const std::size_t n = rows.size();
    const std::size_t last = n - 1;
    // Rows 0 ... n - 2: diagonal, upper (column k + 1) and side (column n - 1).
    std::vector<Wide> diagonal(n);
    std::vector<Wide> upper(n);
    std::vector<Wide> side(n);
    std::vector<Wide2> right(n);
    for (std::size_t k = 0; k < last; ++k) {
        diagonal[k] = rows[k].diagonal;
        upper[k] = rows[k].upper;
        right[k] = rows[k].right;
    }
    side[0] = rows[0].lower;
    side[last - 1] = side[last - 1] + upper[last - 1];
    upper[last - 1] = wide(0.0);
    // The last row, in full.
    std::vector<Wide> bottom(n);
    bottom[0] = rows[last].upper;
    bottom[last - 1] = bottom[last - 1] + rows[last].lower;
    bottom[last] = rows[last].diagonal;
    Wide2 bottomRight = rows[last].right;
    for (std::size_t k = 0; k < last; ++k) {
        if (k + 1 < last) {
            const Wide factor = rows[k + 1].lower / diagonal[k];
            diagonal[k + 1] = diagonal[k + 1] - factor * upper[k];
            side[k + 1] = side[k + 1] - factor * side[k];
            right[k + 1] = right[k + 1] - factor * right[k];
        }
        const Wide factor = bottom[k] / diagonal[k];
        if (k + 1 < last) {
            bottom[k + 1] = bottom[k + 1] - factor * upper[k];
        }
        bottom[last] = bottom[last] - factor * side[k];
        bottomRight = bottomRight - factor * right[k];
    }
    std::vector<Wide2> solution(n);
    solution[last] = {bottomRight.x / bottom[last], bottomRight.y / bottom[last]};
    for (std::size_t k = last; k-- > 0;) {
        Wide2 rest = right[k] - side[k] * solution[last];
        if (k + 1 < last) {
            rest = rest - upper[k] * solution[k + 1];
        }
        solution[k] = {rest.x / diagonal[k], rest.y / diagonal[k]};
    }
    return solution;
}

/// The slopes s_0 ... s_m of the interpolation of the targets at the knots.
std::vector<Wide2> slopes(const Construction& construction, const std::vector<Point2>& targets) {
    const bool cyclic = construction.closed && !construction.startDerivative;
    auto rows = slopeRows(construction, targets, cyclic);
    if (!cyclic) {
        return solveTridiagonal(std::move(rows));
    }
    auto solution = solveCyclic(rows);
    solution.push_back(solution.front());
    return solution;
}

// ---------------------------------------------------------------------------
// The spline

/// The control points of the part from Q_first to Q_last of the interpolation,
/// as at the top: first + ... + last + 3 of them, appended to points.
void appendControlPoints(const Construction& construction, const std::vector<Point2>& targets,
                         const std::vector<Wide2>& s, std::size_t first, std::size_t last,
                         std::vector<Wide2>& points) {
    const auto& h = construction.steps;
    const auto oneThird = [](const Wide& step) {
        return step / wide(3.0);
    };
    points.push_back(wide(targets[first]));
    points.push_back(wide(targets[first]) + oneThird(h[first]) * s[first]);
    for (std::size_t k = first + 1; k < last; ++k) {
        if (!(h[k].hi < h[k - 1].hi)) {
            // From the span on the right: the factor h_(k-1) / h_k is at most 1.
            const Wide2 c1 = wide(targets[k]) + oneThird(h[k]) * s[k];
            const Wide2 c2 = wide(targets[k + 1]) - oneThird(h[k]) * s[k + 1];
            points.push_back(c1 - (h[k - 1] / h[k]) * (c2 - c1));
        } else {
            // From the span on the left: the factor h_k / h_(k-1) is below 1.
            const Wide2 b1 = wide(targets[k - 1]) + oneThird(h[k - 1]) * s[k - 1];
            const Wide2 b2 = wide(targets[k]) - oneThird(h[k - 1]) * s[k];
            points.push_back(b2 + (h[k] / h[k - 1]) * (b2 - b1));
        }
    }
    points.push_back(wide(targets[last]) - oneThird(h[last - 1]) * s[last]);
    points.push_back(wide(targets[last]));
}

/// The spline of the targets, clamped, with the knot of each corner (Kink)
/// repeated four times: rounded, then checked against the domain and against
/// the data checks of spline.hpp.
Result<Spline> roundedSpline(const Construction& construction, const std::vector<Point2>& targets,
                             const std::vector<Wide2>& s, std::optional<std::size_t> corner) {
    const std::size_t m = construction.steps.size();
    const auto& t = construction.parameters;
    std::vector<Wide2> points;
    points.reserve(m + 6);
    Spline spline;
    spline.degree = 3;
    spline.knots.reserve(m + 10);
    const auto clamp = [&](double knot) {
        spline.knots.insert(spline.knots.end(), 4, knot);
    };
    if (corner) {
        appendControlPoints(construction, targets, s, 0, *corner, points);
        appendControlPoints(construction, targets, s, *corner, m, points);
        clamp(t[0].hi);
        for (std::size_t k = 1; k < *corner; ++k) {
            spline.knots.push_back(t[k].hi);
        }
        clamp(t[*corner].hi);
        for (std::size_t k = *corner + 1; k < m; ++k) {
            spline.knots.push_back(t[k].hi);
        }
        clamp(t[m].hi);
    } else {
        appendControlPoints(construction, targets, s, 0, m, points);
        clamp(t[0].hi);
        for (std::size_t k = 1; k < m; ++k) {
            spline.knots.push_back(t[k].hi);
        }
        clamp(t[m].hi);
    }
    spline.controlPoints.reserve(points.size());
    for (const auto& point : points) {
        const Point2 value = rounded(point);
        if (!isFinite(value) || beyondDomain(value.x) || beyondDomain(value.y)) {
            return fitDiagnosis(DiagnosisCode::outOfDomain, 0,
                                "a control point would be beyond the domain");
        }
        spline.controlPoints.push_back(value);
    }
    if (detail::checkSpline(spline, 0)) {
        return fitDiagnosis(DiagnosisCode::outOfDomain, 0,
                            "the fit points are too small for a spline");
    }
    return spline;
}

/// |v| in double, through an exact scaling by a power of two.
double lengthOf(Point2 v) noexcept {
    if (v.x == 0.0 && v.y == 0.0) {
        return 0.0;
    }
    const int exponent = scaleExponent(v.x, v.y);
    const double x = std::ldexp(v.x, -exponent);
    const double y = std::ldexp(v.y, -exponent);
    return std::ldexp(std::sqrt(x * x + y * y), exponent);
}

/// The targets of a tolerance (see the top): the inner fit points smoothed by
/// kSmoothingSteps steps, each kept within the tolerance of its fit point.
std::vector<Point2> smoothedTargets(const Construction& construction, double tolerance) {
    const auto& points = construction.points;
    const std::size_t m = points.size() - 1;
    std::vector<double> steps;
    steps.reserve(m);
    for (const auto& step : construction.steps) {
        steps.push_back(step.hi);
    }
    const double radius = tolerance * kToleranceShare;
    std::vector<Point2> current = points;
    std::vector<Point2> next = points;
    for (int step = 0; step < kSmoothingSteps; ++step) {
        for (std::size_t k = 1; k < m; ++k) {
            const double total = steps[k - 1] + steps[k];
            const double before = steps[k] / total;
            const double after = steps[k - 1] / total;
            const Point2 chord{before * current[k - 1].x + after * current[k + 1].x,
                               before * current[k - 1].y + after * current[k + 1].y};
            const Point2 move{chord.x - points[k].x, chord.y - points[k].y};
            const double distance = lengthOf(move);
            if (distance <= radius) {
                next[k] = chord;
            } else {
                const double share = radius / distance;
                next[k] = {points[k].x + share * move.x, points[k].y + share * move.y};
            }
        }
        std::swap(current, next);
    }
    return current;
}

/// The fit of fitSpline(): the interpolation, and with a tolerance the
/// interpolation of the smoothed targets when it is a valid spline.
Result<Spline> fitConstruction(const FitData& data, const Construction& construction) {
    const auto& points = construction.points;
    const auto exact =
        roundedSpline(construction, points, slopes(construction, points), std::nullopt);
    if (!exact.hasValue() || data.tolerance == 0.0) {
        return exact;
    }
    const auto targets = smoothedTargets(construction, data.tolerance);
    auto smoothed =
        roundedSpline(construction, targets, slopes(construction, targets), std::nullopt);
    if (!smoothed.hasValue()) {
        return exact;
    }
    return smoothed;
}

}  // namespace

Result<Spline> fitSpline(const FitData& fit) {
    if (auto diagnosis = checkFitData(fit)) {
        return *diagnosis;
    }
    const auto construction = prepare(fit);
    if (!construction.hasValue()) {
        return construction.diagnosis();
    }
    return fitConstruction(fit, construction.value());
}

Result<Spline> kinkSpline(const FitData& fit, std::size_t index) {
    if (auto diagnosis = checkFitData(fit)) {
        return *diagnosis;
    }
    const auto prepared = prepare(fit);
    if (!prepared.hasValue()) {
        return prepared.diagnosis();
    }
    const auto& construction = prepared.value();
    const auto& points = construction.points;
    const std::size_t m = points.size() - 1;
    const auto s = slopes(construction, points);
    const auto whole = roundedSpline(construction, points, s, std::nullopt);
    if (!whole.hasValue()) {
        return whole;
    }
    const std::size_t given = fit.points.size();
    const bool valid = fit.closed ? index < given : index >= 1 && index + 1 < given;
    if (!valid) {
        return fitDiagnosis(
            DiagnosisCode::invalidValue, 1,
            fit.closed ? "the index is not a fit point" : "the index is not an inner fit point");
    }
    // The seam of a closed fit (#358): index 0 or the closing point.
    if (index == 0 || index == m) {
        return whole;
    }
    return roundedSpline(construction, points, s, index);
}

}  // namespace solid_space::geom2d

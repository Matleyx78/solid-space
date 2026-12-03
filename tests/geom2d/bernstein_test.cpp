// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The solid-space authors

// Unit tests of the polynomials in the Bernstein basis and their certified
// roots (stage 0.4, package PS3). Every expected value comes from an exact
// model written here with the dyadic numbers of exact/dyadic.hpp: a
// polynomial on [a, b] is kept as its scaled coefficients d_i = C(n, i) c_i,
// so that
//     P(t) (b - a)^n = sum d_i (t - a)^i (b - t)^(n - i),
// which is exact dyadic arithmetic for every double t. Polynomials are built
// as products of factors with known roots, so the roots are known exactly;
// never from running the code under test.

#include "bernstein.hpp"

#include "exact/dyadic.hpp"
#include "exact/interval.hpp"
#include "solid_space/robust/predicates.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using solid_space::geom2d::detail::BernsteinPolynomial;
using solid_space::geom2d::detail::BernsteinRange;
using solid_space::geom2d::detail::BernsteinRoot;
using solid_space::geom2d::detail::BernsteinRootKind;
using solid_space::geom2d::detail::BernsteinUnresolved;
using solid_space::geom2d::exact::certainSign;
using solid_space::geom2d::exact::Dyadic;
using solid_space::geom2d::exact::Interval;
using solid_space::robust::Sign;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// ---------------------------------------------------------------------------
// The exact model

Dyadic d(double value) {
    return Dyadic(value);
}

Dyadic power(const Dyadic& base, std::size_t exponent) {
    Dyadic result(1.0);
    for (std::size_t i = 0; i < exponent; ++i) {
        result *= base;
    }
    return result;
}

std::vector<Dyadic> binomials(std::size_t n) {
    std::vector<Dyadic> row{d(1.0)};
    for (std::size_t k = 1; k <= n; ++k) {
        row.push_back(d(1.0));
        for (std::size_t i = k - 1; i > 0; --i) {
            row[i] += row[i - 1];
        }
    }
    return row;
}

// A root p / q with q > 0.
struct Root {
    Dyadic p;
    Dyadic q;
};

// A polynomial on [a, b] with its scaled coefficients and its real roots
// (repeated by multiplicity; all of them, on the whole line).
struct Model {
    double a = 0.0;
    double b = 1.0;
    std::vector<Dyadic> scaled;
    std::vector<Root> roots;

    [[nodiscard]] std::size_t degree() const { return scaled.size() - 1; }
};

// q t - p: its value at a and at b are its Bernstein coefficients.
Model factor(double a, double b, double p, double q) {
    return Model{a, b, {(d(q) * d(a)) - d(p), (d(q) * d(b)) - d(p)}, {Root{d(p), d(q)}}};
}

// t - root.
Model linear(double a, double b, double root) {
    return factor(a, b, root, 1.0);
}

// (t - u)^2 + v, v > 0: no real root. Its coefficients are P(a),
// P(a) + (b - a) P'(a) / 2 and P(b); scaled: P(a), 2 P(a) + (b - a) P'(a), P(b).
Model positiveQuadratic(double a, double b, double u, double v) {
    const Dyadic atA = power(d(a) - d(u), 2) + d(v);
    const Dyadic atB = power(d(b) - d(u), 2) + d(v);
    const Dyadic slopeA = d(2.0) * (d(a) - d(u));
    return Model{a, b, {atA, (d(2.0) * atA) + ((d(b) - d(a)) * slopeA), atB}, {}};
}

Model constant(double a, double b, double value) {
    return Model{a, b, {d(value)}, {}};
}

// The scaled bases multiply directly: s^i (1 - s)^(m - i) s^j (1 - s)^(n - j).
Model times(const Model& x, const Model& y) {
    Model product{x.a, x.b, std::vector<Dyadic>(x.degree() + y.degree() + 1), x.roots};
    for (std::size_t i = 0; i <= x.degree(); ++i) {
        for (std::size_t j = 0; j <= y.degree(); ++j) {
            product.scaled[i + j] += x.scaled[i] * y.scaled[j];
        }
    }
    product.roots.insert(product.roots.end(), y.roots.begin(), y.roots.end());
    return product;
}

// The same polynomial in the scaled basis of degree n + raise: times
// (s + (1 - s))^raise.
Model raised(const Model& x, std::size_t raise) {
    const std::vector<Dyadic> row = binomials(raise);
    Model result{x.a, x.b, std::vector<Dyadic>(x.degree() + raise + 1), x.roots};
    for (std::size_t i = 0; i <= x.degree(); ++i) {
        for (std::size_t j = 0; j <= raise; ++j) {
            result.scaled[i + j] += x.scaled[i] * row[j];
        }
    }
    return result;
}

Model plus(const Model& x, const Model& y) {
    const std::size_t degree = std::max(x.degree(), y.degree());
    Model left = raised(x, degree - x.degree());
    const Model right = raised(y, degree - y.degree());
    for (std::size_t i = 0; i <= degree; ++i) {
        left.scaled[i] += right.scaled[i];
    }
    left.roots.clear();
    return left;
}

Model scaledBy(const Model& x, double factorValue) {
    Model result = x;
    for (Dyadic& value : result.scaled) {
        value *= d(factorValue);
    }
    return result;
}

// P(t) (b - a)^n.
Dyadic scaledValue(const Model& model, double t) {
    const std::size_t n = model.degree();
    std::vector<Dyadic> fromA{d(1.0)};
    std::vector<Dyadic> toB{d(1.0)};
    for (std::size_t i = 0; i < n; ++i) {
        fromA.push_back(fromA.back() * (d(t) - d(model.a)));
        toB.push_back(toB.back() * (d(model.b) - d(t)));
    }
    Dyadic sum;
    for (std::size_t i = 0; i <= n; ++i) {
        sum += model.scaled[i] * fromA[i] * toB[n - i];
    }
    return sum;
}

Sign exactSign(const Model& model, double t) {
    return scaledValue(model, t).sign();
}

// |P(t)| < threshold, exactly.
bool exactlyBelow(const Model& model, double t, double threshold) {
    const Dyadic bound = d(threshold) * power(d(model.b) - d(model.a), model.degree());
    return compare(scaledValue(model, t).abs(), bound) == Sign::negative;
}

// The interval of numerator / denominator (denominator > 0): exact when it is
// a double, the rounding of the numerator when the denominator is one, an
// interval quotient otherwise.
Interval intervalOfQuotient(const Dyadic& numerator, const Dyadic& denominator) {
    if (compare(denominator, d(1.0)) == Sign::zero) {
        const double rounded = numerator.toDouble();
        if (std::isfinite(rounded) && compare(d(rounded), numerator) == Sign::zero) {
            return solid_space::geom2d::exact::intervalOf(rounded);
        }
        // No quotient: exact::quotient refuses a subnormal result.
        return solid_space::geom2d::exact::intervalOf(numerator);
    }
    return solid_space::geom2d::exact::quotient(
        solid_space::geom2d::exact::intervalOf(numerator),
        solid_space::geom2d::exact::intervalOf(denominator));
}

// The polynomial under test: c_i = d_i / C(n, i), each in an interval.
BernsteinPolynomial toBernstein(const Model& model) {
    const std::vector<Dyadic> row = binomials(model.degree());
    std::vector<Interval> coefficients;
    for (std::size_t i = 0; i <= model.degree(); ++i) {
        coefficients.push_back(intervalOfQuotient(model.scaled[i], row[i]));
    }
    return {model.a, model.b, std::move(coefficients)};
}

// True when |numerator / denominator - centre| <= radius (denominator > 0).
bool holds(const Interval& value, const Dyadic& numerator, const Dyadic& denominator) {
    if (!std::isfinite(value.radius)) {
        return false;
    }
    const Dyadic error = (numerator - (d(value.centre) * denominator)).abs();
    return compare(error, d(value.radius) * denominator) != Sign::positive;
}

// The exact scaled coefficients h_k of the model on [l, r], with
//     e_k = h_k / (C(n, k) (b - a)^n)
// its exact Bernstein coefficients there. With u = t - l and v = r - t,
// (t - a) (r - l) = (r - a) u + (l - a) v and (b - t)(r - l) = (b - r) u +
// (b - l) v, so P(t) (b - a)^n (r - l)^n = sum h_k u^k v^(n - k).
std::vector<Dyadic> scaledOn(const Model& model, double l, double r) {
    const std::size_t n = model.degree();
    if (l == model.a && r == model.b) {
        // The same interval: h_k = d_k (b - a)^n.
        const Dyadic scale = power(d(r) - d(l), n);
        std::vector<Dyadic> result = model.scaled;
        for (Dyadic& value : result) {
            value *= scale;
        }
        return result;
    }
    // Homogeneous polynomials in (u, v): coefficient k of u^k v^(degree - k).
    const auto multiply = [](const std::vector<Dyadic>& x, const std::vector<Dyadic>& y) {
        std::vector<Dyadic> result(x.size() + y.size() - 1);
        for (std::size_t i = 0; i < x.size(); ++i) {
            for (std::size_t j = 0; j < y.size(); ++j) {
                result[i + j] += x[i] * y[j];
            }
        }
        return result;
    };
    const std::vector<Dyadic> first{d(l) - d(model.a), d(r) - d(model.a)};
    const std::vector<Dyadic> second{d(model.b) - d(l), d(model.b) - d(r)};
    std::vector<Dyadic> result(n + 1);
    for (std::size_t i = 0; i <= n; ++i) {
        std::vector<Dyadic> term{model.scaled[i]};
        for (std::size_t k = 0; k < i; ++k) {
            term = multiply(term, first);
        }
        for (std::size_t k = i; k < n; ++k) {
            term = multiply(term, second);
        }
        for (std::size_t k = 0; k <= n; ++k) {
            result[k] += term[k];
        }
    }
    return result;
}

// Every exact coefficient of the model on the polynomial's interval lies in
// the polynomial's interval coefficient.
void expectContains(const BernsteinPolynomial& computed, const Model& model,
                    const std::string& what) {
    ASSERT_EQ(computed.degree(), model.degree()) << what;
    const std::size_t n = model.degree();
    const std::vector<Dyadic> row = binomials(n);
    const std::vector<Dyadic> h = scaledOn(model, computed.lower(), computed.upper());
    const Dyadic scale = power(d(model.b) - d(model.a), n);
    for (std::size_t k = 0; k <= n; ++k) {
        EXPECT_TRUE(holds(computed.coefficients()[k], h[k], row[k] * scale))
            << what << ": coefficient " << k << " of " << n;
    }
}

void expectValue(const Interval& value, const Model& model, double t, const std::string& what) {
    EXPECT_TRUE(holds(value, scaledValue(model, t), power(d(model.b) - d(model.a), model.degree())))
        << what << " at " << t;
}

bool rootIn(const Root& root, double lower, double upper) {
    return compare(d(lower) * root.q, root.p) != Sign::positive &&
           compare(root.p, d(upper) * root.q) != Sign::positive;
}

std::size_t rootsIn(const Model& model, double lower, double upper) {
    std::size_t count = 0;
    for (const Root& root : model.roots) {
        count += rootIn(root, lower, upper) ? 1U : 0U;
    }
    return count;
}

// The guarantees of roots(), checked on the exact model:
// - the outcomes are ordered, inside [a, b], lower <= upper;
// - every real root in [a, b] lies in an outcome;
// - a simple root holds exactly one root (counted with multiplicity), and the
//   exact signs at its ends are opposite (or the end is the root);
// - on a group the exact |P| stays below the threshold (at the ends and at
//   evenly spaced points);
// - between the outcomes the exact sign is never zero (at the midpoints of
//   the gaps and at evenly spaced points outside the outcomes).
void expectCertified(const Model& model, const std::vector<BernsteinRoot>& outcomes,
                     double threshold, const std::string& what) {
    constexpr int kSamples = 32;
    double previous = model.a;
    for (const BernsteinRoot& outcome : outcomes) {
        EXPECT_LE(previous, outcome.lower) << what;
        EXPECT_LE(outcome.lower, outcome.upper) << what;
        EXPECT_LE(outcome.upper, model.b) << what;
        if (previous < outcome.lower) {
            const double gap = previous + ((outcome.lower - previous) / 2.0);
            if (previous < gap && gap < outcome.lower) {
                EXPECT_NE(exactSign(model, gap), Sign::zero) << what << ": gap at " << gap;
            }
        }
        previous = outcome.upper;
        switch (outcome.kind) {
            case BernsteinRootKind::simple:
                EXPECT_EQ(rootsIn(model, outcome.lower, outcome.upper), 1U)
                    << what << ": simple root in [" << outcome.lower << ", " << outcome.upper
                    << "]";
                EXPECT_NE(outcome.slope, Sign::zero) << what;
                if (outcome.lower < outcome.upper) {
                    EXPECT_NE(exactSign(model, outcome.lower), Sign::zero) << what;
                    EXPECT_NE(exactSign(model, outcome.lower), exactSign(model, outcome.upper))
                        << what;
                    EXPECT_EQ(exactSign(model, outcome.upper), outcome.slope) << what;
                } else {
                    EXPECT_EQ(exactSign(model, outcome.lower), Sign::zero) << what;
                }
                EXPECT_EQ(outcome.reason, BernsteinUnresolved::none) << what;
                break;
            case BernsteinRootKind::group:
                EXPECT_EQ(outcome.reason, BernsteinUnresolved::none) << what;
                for (int i = 0; i <= kSamples; ++i) {
                    const double t =
                        i == kSamples
                            ? outcome.upper
                            : outcome.lower + ((outcome.upper - outcome.lower) * i / kSamples);
                    EXPECT_TRUE(exactlyBelow(model, t, threshold))
                        << what << ": group [" << outcome.lower << ", " << outcome.upper << "] at "
                        << t;
                }
                break;
            case BernsteinRootKind::unresolved:
                EXPECT_NE(outcome.reason, BernsteinUnresolved::none) << what;
                break;
        }
    }
    for (const Root& root : model.roots) {
        if (!rootIn(root, model.a, model.b)) {
            continue;
        }
        bool found = false;
        for (const BernsteinRoot& outcome : outcomes) {
            found = found || rootIn(root, outcome.lower, outcome.upper);
        }
        EXPECT_TRUE(found) << what << ": root " << root.p.toDouble() / root.q.toDouble()
                           << " in no outcome";
    }
    for (int i = 0; i <= kSamples; ++i) {
        const double t = model.a + ((model.b - model.a) * i / kSamples);
        if (t > model.b) {
            continue;
        }
        bool inside = false;
        for (const BernsteinRoot& outcome : outcomes) {
            inside = inside || (outcome.lower <= t && t <= outcome.upper);
        }
        if (!inside) {
            EXPECT_NE(exactSign(model, t), Sign::zero) << what << ": zero outside at " << t;
        }
    }
}

std::size_t countKind(const std::vector<BernsteinRoot>& outcomes, BernsteinRootKind kind) {
    std::size_t count = 0;
    for (const BernsteinRoot& outcome : outcomes) {
        count += outcome.kind == kind ? 1U : 0U;
    }
    return count;
}

// A deterministic generator (a 64-bit linear congruential generator).
class Generator {
public:
    explicit Generator(std::uint64_t seed) : m_state(seed) {}

    // An integer in [0, 2^bits).
    std::uint64_t bits(int count) {
        m_state = (m_state * 6364136223846793005ULL) + 1442695040888963407ULL;
        return m_state >> (64 - count);
    }

    // A double lower + (upper - lower) k / 2^20.
    double between(double lower, double upper) {
        constexpr int kBits = 20;
        const auto k = static_cast<double>(bits(kBits));
        return lower + ((upper - lower) * (k / 0x1p20));
    }

private:
    std::uint64_t m_state;
};

// ---------------------------------------------------------------------------
// Subdivision, value, range

struct Domain {
    double a;
    double b;
};

const std::vector<Domain>& domains() {
    static const std::vector<Domain> kDomains{
        {0.0, 1.0}, {-3.0, 5.0}, {1000.0, 1000.5}, {0x1p-30, 3 * 0x1p-30}, {-0x1p40, 0x1p41}};
    return kDomains;
}

// A polynomial of degree 7 on the domain with roots inside and outside.
Model sample(const Domain& domain) {
    const double w = domain.b - domain.a;
    Model model = linear(domain.a, domain.b, domain.a + (w * 0.3));
    model = times(model, factor(domain.a, domain.b, (3 * domain.a) + w, 3.0));  // a + w / 3
    model = times(model, linear(domain.a, domain.b, domain.b + w));
    model = times(model, positiveQuadratic(domain.a, domain.b, domain.a + (w * 0.6), w * w / 64));
    model = times(model, linear(domain.a, domain.b, domain.a + (w * 0.75)));
    return times(model, constant(domain.a, domain.b, 0.75));
}

TEST(BernsteinTest, SubdivisionKeepsTheExactCoefficients) {
    for (const Domain& domain : domains()) {
        const Model model = sample(domain);
        const BernsteinPolynomial p = toBernstein(model);
        expectContains(p, model, "input");
        const double w = domain.b - domain.a;
        for (const double fraction : {0.5, 0.1, 1.0 / 3.0, 0.999, 0x1p-20}) {
            const double t = domain.a + (w * fraction);
            const auto halves = subdivided(p, t);
            EXPECT_EQ(halves.before.lower(), domain.a);
            EXPECT_EQ(halves.before.upper(), t);
            EXPECT_EQ(halves.after.lower(), t);
            EXPECT_EQ(halves.after.upper(), domain.b);
            expectContains(halves.before, model, "before " + std::to_string(fraction));
            expectContains(halves.after, model, "after " + std::to_string(fraction));
            // The ends are copied unchanged, the shared value is one interval.
            EXPECT_EQ(halves.before.coefficients().front().centre, p.coefficients().front().centre);
            EXPECT_EQ(halves.before.coefficients().front().radius, p.coefficients().front().radius);
            EXPECT_EQ(halves.after.coefficients().back().radius, p.coefficients().back().radius);
            EXPECT_EQ(halves.before.coefficients().back().centre,
                      halves.after.coefficients().front().centre);
            expectValue(valueAt(p, t), model, t, "value");
            // Repeated subdivision stays exact.
            const auto quarter = subdivided(halves.after, t + ((domain.b - t) / 2));
            expectContains(quarter.before, model, "twice");
        }
        expectValue(valueAt(p, domain.a), model, domain.a, "value at a");
        expectValue(valueAt(p, domain.b), model, domain.b, "value at b");
        const double l = domain.a + (w * 0.2);
        const double r = domain.a + (w * 0.7);
        expectContains(restricted(p, l, r), model, "restricted");
        expectContains(restricted(p, domain.a, r), model, "restricted at a");
        expectContains(restricted(p, l, domain.b), model, "restricted at b");
        expectContains(restricted(p, domain.a, domain.b), model, "restricted to all");
    }
}

TEST(BernsteinTest, RangeContainsTheValues) {
    for (const Domain& domain : domains()) {
        const Model model = sample(domain);
        const BernsteinPolynomial p = toBernstein(model);
        const double w = domain.b - domain.a;
        const double l = domain.a + (w * 0.25);
        const double r = domain.a + (w * 0.5);
        const BernsteinRange whole = range(p);
        const BernsteinRange part = rangeOn(p, l, r);
        const Dyadic scale = power(d(domain.b) - d(domain.a), model.degree());
        constexpr int kSamples = 64;
        for (int i = 0; i <= kSamples; ++i) {
            const double t = domain.a + (w * i / kSamples);
            if (t > domain.b) {
                continue;
            }
            const Dyadic value = scaledValue(model, t);
            EXPECT_NE(compare(value, d(whole.lower) * scale), Sign::negative) << t;
            EXPECT_NE(compare(value, d(whole.upper) * scale), Sign::positive) << t;
            if (l <= t && t <= r) {
                EXPECT_NE(compare(value, d(part.lower) * scale), Sign::negative) << t;
                EXPECT_NE(compare(value, d(part.upper) * scale), Sign::positive) << t;
            }
        }
        // The envelope on a part is tighter than the hull of the whole.
        EXPECT_LE(whole.lower, part.lower);
        EXPECT_GE(whole.upper, part.upper);
    }
    // A coefficient of nothing gives the whole line.
    const BernsteinPolynomial unknown(0.0, 1.0, {Interval{1.0, 0.0}, Interval{0.0, kInfinity}});
    const BernsteinRange all = range(unknown);
    EXPECT_EQ(all.lower, -kInfinity);
    EXPECT_EQ(all.upper, kInfinity);
    EXPECT_FALSE(unknown.isKnown());
}

// ---------------------------------------------------------------------------
// Arithmetic

TEST(BernsteinTest, ArithmeticKeepsTheExactCoefficients) {
    for (const Domain& domain : domains()) {
        const double w = domain.b - domain.a;
        const Model x = times(linear(domain.a, domain.b, domain.a + (w * 0.25)),
                              factor(domain.a, domain.b, (3 * domain.a) + (2 * w), 3.0));
        const Model y = times(times(linear(domain.a, domain.b, domain.a - w),
                                    linear(domain.a, domain.b, domain.a + (w * 0.5))),
                              positiveQuadratic(domain.a, domain.b, domain.a, w * w));
        const BernsteinPolynomial px = toBernstein(x);
        const BernsteinPolynomial py = toBernstein(y);
        expectContains(px + py, plus(x, y), "sum");
        expectContains(py + px, plus(x, y), "sum, other order");
        expectContains(px - py, plus(x, scaledBy(y, -1.0)), "difference");
        expectContains(-px, scaledBy(x, -1.0), "opposite");
        expectContains(px * py, times(x, y), "product");
        expectContains(py * py, times(y, y), "square");
        expectContains(Interval{0.375, 0.0} * py, scaledBy(y, 0.375), "scaled");
        expectContains(elevated(px, 2), x, "same degree");
        expectContains(elevated(px, 9), raised(x, 7), "elevated");
        expectContains(elevated(py, 4), y, "elevated to itself");

        // The derivative: e_i = n (d_(i+1) C(n, i) - d_i C(n, i + 1)) /
        // (C(n, i) C(n, i + 1) (b - a)).
        const BernsteinPolynomial slope = derivative(py);
        const std::size_t n = y.degree();
        const std::vector<Dyadic> row = binomials(n);
        ASSERT_EQ(slope.degree(), n - 1);
        EXPECT_EQ(slope.lower(), domain.a);
        EXPECT_EQ(slope.upper(), domain.b);
        for (std::size_t i = 0; i < n; ++i) {
            const Dyadic numerator = Dyadic::fromInteger(static_cast<std::int64_t>(n)) *
                                     ((y.scaled[i + 1] * row[i]) - (y.scaled[i] * row[i + 1]));
            const Dyadic denominator = row[i] * row[i + 1] * (d(domain.b) - d(domain.a));
            EXPECT_TRUE(holds(slope.coefficients()[i], numerator, denominator))
                << "derivative coefficient " << i;
        }
    }
    // The derivative of a constant is exactly zero.
    const BernsteinPolynomial flat = derivative(toBernstein(constant(0.0, 1.0, 5.0)));
    ASSERT_EQ(flat.degree(), 0U);
    EXPECT_EQ(flat.coefficients()[0].centre, 0.0);
    EXPECT_EQ(flat.coefficients()[0].radius, 0.0);
}

// ---------------------------------------------------------------------------
// Simple roots

// Degree n with roots (2 k + 1) / (2 n + 2), k = 0 .. n - 1, as factors
// (2 n + 2) t - (2 k + 1): dyadic when n + 1 is a power of two.
Model spreadRoots(std::size_t n) {
    const auto q = static_cast<double>((2 * n) + 2);
    Model model = constant(0.0, 1.0, 1.0);
    for (std::size_t k = 0; k < n; ++k) {
        model = times(model, factor(0.0, 1.0, static_cast<double>((2 * k) + 1), q));
    }
    return model;
}

TEST(BernsteinTest, SimpleRootsOfDegreeOneToTwenty) {
    for (std::size_t n = 1; n <= 20; ++n) {
        const Model model = spreadRoots(n);
        const BernsteinPolynomial p = toBernstein(model);
        for (const double threshold : {0.0, 0x1p-60}) {
            const std::vector<BernsteinRoot> outcomes = roots(p, threshold);
            const std::string what = "degree " + std::to_string(n);
            expectCertified(model, outcomes, threshold, what);
            EXPECT_EQ(outcomes.size(), n) << what;
            EXPECT_EQ(countKind(outcomes, BernsteinRootKind::simple), n) << what;
            // Narrowed as far as possible: still certified, and it stops only
            // where the coefficients cannot tell the sign at the midpoint (the
            // condition of the polynomial: about 1e-7 for the middle roots of
            // degree 20), or at consecutive doubles.
            for (const BernsteinRoot& outcome : outcomes) {
                const BernsteinRoot narrow = narrowed(p, outcome, 0.0);
                EXPECT_EQ(narrow.kind, BernsteinRootKind::simple);
                EXPECT_EQ(narrow.slope, outcome.slope);
                EXPECT_LE(outcome.lower, narrow.lower);
                EXPECT_LE(narrow.upper, outcome.upper);
                EXPECT_EQ(rootsIn(model, narrow.lower, narrow.upper), 1U) << what;
                const double middle = narrow.lower + ((narrow.upper - narrow.lower) / 2.0);
                if (narrow.lower < middle && middle < narrow.upper) {
                    EXPECT_FALSE(certainSign(valueAt(p, middle)).has_value()) << what;
                }
                if (n <= 6) {
                    EXPECT_LE(narrow.upper - narrow.lower, 0x1p-40) << what;
                }
                const BernsteinRoot coarse = narrowed(p, outcome, 0x1p-10);
                EXPECT_LE(coarse.upper - coarse.lower, 0x1p-10) << what;
                EXPECT_EQ(rootsIn(model, coarse.lower, coarse.upper), 1U) << what;
            }
        }
    }
}

TEST(BernsteinTest, SimpleRootsAtTheEndsAndOneUlpFromThem) {
    for (const Domain& domain : {Domain{0.5, 2.0}, Domain{-2.0, 3.0}, Domain{1024.0, 1025.0}}) {
        const double w = domain.b - domain.a;
        const Model inner = times(linear(domain.a, domain.b, domain.a + (w * 0.375)),
                                  factor(domain.a, domain.b, (3 * domain.a) + (2 * w), 3.0));
        // Exactly at the ends: the end coefficients are exactly zero.
        const Model atEnds = times(times(linear(domain.a, domain.b, domain.a), inner),
                                   linear(domain.a, domain.b, domain.b));
        const std::vector<BernsteinRoot> exact = roots(toBernstein(atEnds), 0.0);
        expectCertified(atEnds, exact, 0.0, "at the ends");
        ASSERT_EQ(exact.size(), 4U);
        EXPECT_EQ(exact.front().kind, BernsteinRootKind::simple);
        EXPECT_EQ(exact.front().lower, domain.a);
        EXPECT_EQ(exact.front().upper, domain.a);
        EXPECT_EQ(exact.back().kind, BernsteinRootKind::simple);
        EXPECT_EQ(exact.back().lower, domain.b);
        EXPECT_EQ(exact.back().upper, domain.b);

        // One ulp inside: simple roots, certified.
        const double afterA = std::nextafter(domain.a, domain.b);
        const double beforeB = std::nextafter(domain.b, domain.a);
        const Model inside = times(times(linear(domain.a, domain.b, afterA), inner),
                                   linear(domain.a, domain.b, beforeB));
        const std::vector<BernsteinRoot> near = roots(toBernstein(inside), 0.0);
        expectCertified(inside, near, 0.0, "one ulp inside");
        EXPECT_EQ(countKind(near, BernsteinRootKind::simple), 4U);

        // One ulp outside: those roots are not in [a, b].
        const double beforeA = std::nextafter(domain.a, -kInfinity);
        const double afterB = std::nextafter(domain.b, kInfinity);
        const Model outside = times(times(linear(domain.a, domain.b, beforeA), inner),
                                    linear(domain.a, domain.b, afterB));
        const std::vector<BernsteinRoot> far = roots(toBernstein(outside), 0.0);
        expectCertified(outside, far, 0.0, "one ulp outside");
        EXPECT_EQ(countKind(far, BernsteinRootKind::simple), 2U);
        EXPECT_EQ(countKind(far, BernsteinRootKind::group), 0U);
    }

    // On [0, 1] one ulp from 0 is 2^-1074: P(0) is a subnormal number, below
    // the absolute slack of every computed radius (about 2^-1020,
    // exact/interval.cpp), so the root next to 0 cannot be certified; it lies
    // in an unresolved interval next to 0. The exact roots at 0 and 1 and the
    // root one ulp from 1 are simple.
    const Model inner = times(linear(0.0, 1.0, 0.375), factor(0.0, 1.0, 2.0, 3.0));
    const Model atEnds = times(times(linear(0.0, 1.0, 0.0), inner), linear(0.0, 1.0, 1.0));
    const std::vector<BernsteinRoot> exact = roots(toBernstein(atEnds), 0.0);
    expectCertified(atEnds, exact, 0.0, "at the ends of [0, 1]");
    EXPECT_EQ(countKind(exact, BernsteinRootKind::simple), 4U);
    const Model inside = times(times(linear(0.0, 1.0, 0x1p-1074), inner),
                               linear(0.0, 1.0, std::nextafter(1.0, 0.0)));
    const std::vector<BernsteinRoot> near = roots(toBernstein(inside), 0.0);
    expectCertified(inside, near, 0.0, "one ulp inside [0, 1]");
    EXPECT_EQ(countKind(near, BernsteinRootKind::simple), 3U);
    ASSERT_FALSE(near.empty());
    EXPECT_EQ(near.front().kind, BernsteinRootKind::unresolved);
    EXPECT_EQ(near.front().lower, 0.0);
}

// ---------------------------------------------------------------------------
// Multiple and close roots

TEST(BernsteinTest, MultipleRootsAreGroups) {
    constexpr double kThreshold = 0x1p-30;
    // (3 t - 1)^2 (t - 3/4): a double root at 1/3 and a simple one.
    const Model twice = times(times(factor(0.0, 1.0, 1.0, 3.0), factor(0.0, 1.0, 1.0, 3.0)),
                              linear(0.0, 1.0, 0.75));
    const std::vector<BernsteinRoot> doubleRoot = roots(toBernstein(twice), kThreshold);
    expectCertified(twice, doubleRoot, kThreshold, "double");
    ASSERT_EQ(doubleRoot.size(), 2U);
    EXPECT_EQ(doubleRoot[0].kind, BernsteinRootKind::group);
    EXPECT_EQ(doubleRoot[1].kind, BernsteinRootKind::simple);

    // (t - 1/4)^3 (5 t - 4): a triple root and a simple one.
    const Model cube =
        times(times(times(linear(0.0, 1.0, 0.25), linear(0.0, 1.0, 0.25)), linear(0.0, 1.0, 0.25)),
              factor(0.0, 1.0, 4.0, 5.0));
    const std::vector<BernsteinRoot> tripleRoot = roots(toBernstein(cube), kThreshold);
    expectCertified(cube, tripleRoot, kThreshold, "triple");
    ASSERT_EQ(tripleRoot.size(), 2U);
    EXPECT_EQ(tripleRoot[0].kind, BernsteinRootKind::group);
    EXPECT_EQ(tripleRoot[1].kind, BernsteinRootKind::simple);

    // Two roots 2^-40 apart, closer than the threshold allows to tell: a
    // group with both.
    const Model close =
        times(times(factor(0.0, 1.0, 1.0, 3.0), factor(0.0, 1.0, 1.0 + (3 * 0x1p-40), 3.0)),
              linear(0.0, 1.0, 0.875));
    const std::vector<BernsteinRoot> together = roots(toBernstein(close), kThreshold);
    expectCertified(close, together, kThreshold, "close");
    ASSERT_EQ(together.size(), 2U);
    EXPECT_EQ(together[0].kind, BernsteinRootKind::group);
    EXPECT_EQ(rootsIn(close, together[0].lower, together[0].upper), 2U);

    // Two roots 2^-8 apart: two simple roots.
    const Model apart =
        times(times(factor(0.0, 1.0, 1.0, 3.0), factor(0.0, 1.0, 1.0 + (3 * 0x1p-8), 3.0)),
              linear(0.0, 1.0, 0.875));
    const std::vector<BernsteinRoot> separate = roots(toBernstein(apart), kThreshold);
    expectCertified(apart, separate, kThreshold, "apart");
    ASSERT_EQ(separate.size(), 3U);
    EXPECT_EQ(countKind(separate, BernsteinRootKind::simple), 3U);
}

TEST(BernsteinTest, PolynomialsBelowTheThresholdAreOneGroup) {
    constexpr double kThreshold = 0x1p-40;
    // Identically zero, exactly.
    const BernsteinPolynomial zero(-1.0, 2.0, std::vector<Interval>(4, Interval{0.0, 0.0}));
    const std::vector<BernsteinRoot> all = roots(zero, kThreshold);
    ASSERT_EQ(all.size(), 1U);
    EXPECT_EQ(all[0].kind, BernsteinRootKind::group);
    EXPECT_EQ(all[0].lower, -1.0);
    EXPECT_EQ(all[0].upper, 2.0);
    // The exact zeros are below any threshold above the least subnormal.
    const std::vector<BernsteinRoot> tiny = roots(zero, 0x1p-1073);
    ASSERT_EQ(tiny.size(), 1U);
    EXPECT_EQ(tiny[0].kind, BernsteinRootKind::group);
    // With a threshold that the exact zeros do not pass, and at most 2^-1020,
    // no sub-piece can be a group (each has a computed coefficient, of radius
    // at least 2^-1020) and none can be discarded: the division would end at
    // the bottom everywhere, so the interval is unresolved by the limit of
    // the parameters, at once.
    for (const double threshold : {0.0, 0x1p-1074}) {
        const std::vector<BernsteinRoot> none = roots(zero, threshold);
        ASSERT_EQ(none.size(), 1U);
        EXPECT_EQ(none[0].kind, BernsteinRootKind::unresolved);
        EXPECT_EQ(none[0].reason, BernsteinUnresolved::parameterLimit);
        EXPECT_EQ(none[0].lower, -1.0);
        EXPECT_EQ(none[0].upper, 2.0);
    }

    // 2^-50 (t - 0.3)(t - 0.6) (t + 1): smaller than the threshold everywhere.
    const Model small = scaledBy(
        times(times(linear(-1.0, 2.0, 0.3), linear(-1.0, 2.0, 0.6)), linear(-1.0, 2.0, -1.0)),
        0x1p-50);
    const std::vector<BernsteinRoot> group = roots(toBernstein(small), kThreshold);
    expectCertified(small, group, kThreshold, "small");
    ASSERT_EQ(group.size(), 1U);
    EXPECT_EQ(group[0].kind, BernsteinRootKind::group);
    EXPECT_EQ(group[0].lower, -1.0);
    EXPECT_EQ(group[0].upper, 2.0);
}

// ---------------------------------------------------------------------------
// No roots

TEST(BernsteinTest, NoRootsGiveNoOutcome) {
    // (t - 1/2)^2 + 2^-20: the hull of the coefficients on [0, 1] reaches
    // below zero (the middle coefficient is about -1/4) and only subdivision
    // lifts it.
    const Model lifted = positiveQuadratic(0.0, 1.0, 0.5, 0x1p-20);
    const BernsteinPolynomial p = toBernstein(lifted);
    EXPECT_LT(p.coefficients()[1].centre, 0.0);
    EXPECT_TRUE(roots(p, 0x1p-30).empty());
    EXPECT_TRUE(roots(p, 0.0).empty());

    // A product of such factors, of degree 8, and a polynomial with all its
    // roots outside [a, b].
    Model many = constant(-1.0, 1.0, 1.0);
    for (const double centre : {-0.75, -0.25, 0.25, 0.75}) {
        many = times(many, positiveQuadratic(-1.0, 1.0, centre, 0x1p-16));
    }
    EXPECT_TRUE(roots(toBernstein(many), 0x1p-40).empty());
    const Model outside =
        times(times(linear(-1.0, 1.0, -1.5), linear(-1.0, 1.0, 1.25)), linear(-1.0, 1.0, 7.0));
    EXPECT_TRUE(roots(toBernstein(outside), 0x1p-40).empty());
    // A constant away from zero.
    EXPECT_TRUE(roots(toBernstein(constant(0.0, 1.0, -3.0)), 1.0).empty());
}

// ---------------------------------------------------------------------------
// The end

TEST(BernsteinTest, InfiniteRadiusIsUnresolved) {
    const BernsteinPolynomial p(
        0.0, 1.0, {Interval{-1.0, 0.0}, Interval{0.5, kInfinity}, Interval{1.0, 0.0}});
    for (const double threshold : {0.0, 1.0, kInfinity}) {
        const std::vector<BernsteinRoot> outcomes = roots(p, threshold);
        ASSERT_EQ(outcomes.size(), 1U);
        EXPECT_EQ(outcomes[0].kind, BernsteinRootKind::unresolved);
        EXPECT_EQ(outcomes[0].reason, BernsteinUnresolved::coefficientLimit);
        EXPECT_EQ(outcomes[0].lower, 0.0);
        EXPECT_EQ(outcomes[0].upper, 1.0);
    }
    // A NaN radius says nothing either.
    const BernsteinPolynomial nan(
        0.0, 1.0, {Interval{-1.0, std::numeric_limits<double>::quiet_NaN()}, Interval{1.0, 0.0}});
    const std::vector<BernsteinRoot> outcomes = roots(nan, 0.0);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].reason, BernsteinUnresolved::coefficientLimit);
}

TEST(BernsteinTest, OneUlpIntervalsAreUnresolved) {
    const double next = std::nextafter(1.0, 2.0);
    // Not monotonic, not below the threshold, not all possibly zero, and no
    // double to divide it at.
    const BernsteinPolynomial p(1.0, next,
                                {Interval{1.0, 0.0}, Interval{-1.0, 0.0}, Interval{1.0, 0.0}});
    const std::vector<BernsteinRoot> outcomes = roots(p, 0.5);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, BernsteinRootKind::unresolved);
    EXPECT_EQ(outcomes[0].reason, BernsteinUnresolved::parameterLimit);
    EXPECT_EQ(outcomes[0].lower, 1.0);
    EXPECT_EQ(outcomes[0].upper, next);
    // A monotonic one with a sign change is still a simple root.
    const BernsteinPolynomial line(1.0, next, {Interval{-1.0, 0.0}, Interval{1.0, 0.0}});
    const std::vector<BernsteinRoot> simple = roots(line, 0.0);
    ASSERT_EQ(simple.size(), 1U);
    EXPECT_EQ(simple[0].kind, BernsteinRootKind::simple);
    EXPECT_EQ(narrowed(line, simple[0], 0.0).upper, next);
}

TEST(BernsteinTest, FiniteCoefficientsAreNeverACoefficientLimit) {
    // Every coefficient may be zero and the threshold is not above the radii:
    // the division goes down to the bottom, and the leaves are unresolved by
    // the limit of the parameters, merged into one interval.
    const double lower = 1.0;
    const double upper = std::nextafter(std::nextafter(std::nextafter(lower, 2.0), 2.0), 2.0);
    const BernsteinPolynomial p(lower, upper, {Interval{0.5, 1.0}, Interval{-0.5, 1.0}});
    const std::vector<BernsteinRoot> outcomes = roots(p, 0.75);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].kind, BernsteinRootKind::unresolved);
    EXPECT_EQ(outcomes[0].reason, BernsteinUnresolved::parameterLimit);
    EXPECT_EQ(outcomes[0].lower, lower);
    EXPECT_EQ(outcomes[0].upper, upper);

    // A constant that may be zero and is not below the threshold: every
    // sub-piece is the same constant, so the whole interval ends at the
    // bottom, at once, even on [0, 1].
    const BernsteinPolynomial constantPiece(0.0, 1.0, {Interval{1.0, 1.0}});
    for (const double threshold : {0.0, 1.0, 1.5}) {
        const std::vector<BernsteinRoot> constant = roots(constantPiece, threshold);
        ASSERT_EQ(constant.size(), 1U);
        EXPECT_EQ(constant[0].kind, BernsteinRootKind::unresolved);
        EXPECT_EQ(constant[0].reason, BernsteinUnresolved::parameterLimit);
        EXPECT_EQ(constant[0].lower, 0.0);
        EXPECT_EQ(constant[0].upper, 1.0);
    }
    // Above twice the radius it is a group.
    const std::vector<BernsteinRoot> group = roots(constantPiece, 2.5);
    ASSERT_EQ(group.size(), 1U);
    EXPECT_EQ(group[0].kind, BernsteinRootKind::group);
}

TEST(BernsteinTest, ThresholdZeroOnADoubleRootEnds) {
    // A double root that no double holds: the coefficients cannot tell the
    // polynomial from zero near it. The tool ends quickly, with no group, and
    // the root lies in an outcome.
    const Model twice = times(times(factor(0.0, 1.0, 1.0, 3.0), factor(0.0, 1.0, 1.0, 3.0)),
                              linear(0.0, 1.0, 0.75));
    const std::vector<BernsteinRoot> outcomes = roots(toBernstein(twice), 0.0);
    expectCertified(twice, outcomes, 0.0, "threshold zero");
    EXPECT_EQ(countKind(outcomes, BernsteinRootKind::group), 0U);
    EXPECT_EQ(countKind(outcomes, BernsteinRootKind::simple), 1U);
    EXPECT_GE(countKind(outcomes, BernsteinRootKind::unresolved), 1U);
    for (const BernsteinRoot& outcome : outcomes) {
        if (outcome.kind == BernsteinRootKind::unresolved) {
            EXPECT_EQ(outcome.reason, BernsteinUnresolved::parameterLimit);
        }
    }
}

TEST(BernsteinTest, DegreeOneHundredEnds) {
    // The product of two polynomials of degree 50, each with 25 roots in
    // [0, 1] and 25 outside: degree 100 with 50 simple roots.
    Generator generator(100);
    Model first = constant(0.0, 1.0, 1.0);
    Model second = constant(0.0, 1.0, 1.0);
    for (int k = 0; k < 25; ++k) {
        first = times(first, linear(0.0, 1.0, (k + 0.25) / 25.0));
        first = times(first, linear(0.0, 1.0, generator.between(1.5, 3.0)));
        second = times(second, linear(0.0, 1.0, (k + 0.75) / 25.0));
        second = times(second, linear(0.0, 1.0, generator.between(-2.0, -0.5)));
    }
    const BernsteinPolynomial product = toBernstein(first) * toBernstein(second);
    ASSERT_EQ(product.degree(), 100U);
    const Model model = times(first, second);
    expectContains(product, model, "product of degree 100");
    for (const double threshold : {0.0, 0x1p-200}) {
        const auto start = std::chrono::steady_clock::now();
        const std::vector<BernsteinRoot> outcomes = roots(product, threshold);
        const auto elapsed = std::chrono::steady_clock::now() - start;
        expectCertified(model, outcomes, threshold, "degree 100");
        EXPECT_FALSE(outcomes.empty());
        // Far below any time limit of the tests, even with the sanitizers.
        EXPECT_LT(std::chrono::duration_cast<std::chrono::seconds>(elapsed).count(), 60);
    }
    // A degree-100 polynomial with a cluster of roots and a threshold zero.
    Model cluster = constant(0.0, 1.0, 1.0);
    for (int k = 0; k < 100; ++k) {
        cluster = times(cluster, linear(0.0, 1.0, 0.5 + (k * 0x1p-30)));
    }
    const std::vector<BernsteinRoot> clustered = roots(toBernstein(cluster), 0.0);
    expectCertified(cluster, clustered, 0.0, "cluster of degree 100");
    EXPECT_FALSE(clustered.empty());
}

// ---------------------------------------------------------------------------
// Properties on generated data

TEST(BernsteinTest, PropertiesOnGeneratedPolynomials) {
    Generator generator(20261202);
    for (int round = 0; round < 120; ++round) {
        const Domain domain = domains()[static_cast<std::size_t>(round) % domains().size()];
        const double w = domain.b - domain.a;
        const int degree = 1 + static_cast<int>(generator.bits(4) % 10);
        Model model = constant(domain.a, domain.b, generator.between(0.5, 2.0));
        int built = 0;
        while (built < degree) {
            const std::uint64_t choice = generator.bits(3);
            if (choice == 0 && built + 2 <= degree) {
                model = times(model, positiveQuadratic(domain.a, domain.b,
                                                       domain.a + (w * generator.between(0.0, 1.0)),
                                                       w * w * generator.between(0x1p-30, 0x1p-4)));
                built += 2;
            } else if (choice == 1 && built > 0) {
                // A repeated root.
                const Root last =
                    model.roots.empty() ? Root{d(domain.a), d(1.0)} : model.roots.back();
                model = times(
                    model, Model{domain.a,
                                 domain.b,
                                 {(last.q * d(domain.a)) - last.p, (last.q * d(domain.b)) - last.p},
                                 {last}});
                ++built;
            } else if (choice == 2) {
                // A root at an end or one ulp from it.
                const double end = generator.bits(1) == 0 ? domain.a : domain.b;
                const double root =
                    generator.bits(1) == 0 ? end : std::nextafter(end, 0.5 * (domain.a + domain.b));
                model = times(model, linear(domain.a, domain.b, root));
                ++built;
            } else {
                model = times(model, linear(domain.a, domain.b,
                                            domain.a + (w * generator.between(-0.25, 1.25))));
                ++built;
            }
        }
        const BernsteinPolynomial p = toBernstein(model);
        double magnitude = 0.0;
        for (const Interval& value : p.coefficients()) {
            magnitude = std::max(magnitude, std::fabs(value.centre));
        }
        for (const double relative : {0.0, 0x1p-44, 0x1p-20}) {
            const double threshold = relative * magnitude;
            const std::vector<BernsteinRoot> outcomes = roots(p, threshold);
            const std::string what =
                "round " + std::to_string(round) + " threshold " + std::to_string(relative);
            expectCertified(model, outcomes, threshold, what);
            for (const BernsteinRoot& outcome : outcomes) {
                // The coefficients are known: never their limit.
                EXPECT_NE(outcome.reason, BernsteinUnresolved::coefficientLimit) << what;
                if (outcome.kind == BernsteinRootKind::simple) {
                    const BernsteinRoot narrow = narrowed(p, outcome, 0.0);
                    EXPECT_EQ(rootsIn(model, narrow.lower, narrow.upper), 1U) << what;
                    EXPECT_LE(outcome.lower, narrow.lower) << what;
                    EXPECT_LE(narrow.upper, outcome.upper) << what;
                }
            }
        }
    }
}

TEST(BernsteinTest, NarrowedLeavesOtherOutcomesAlone) {
    const BernsteinPolynomial p(0.0, 1.0, {Interval{1.0, 0.0}, Interval{-1.0, 0.0}});
    const BernsteinRoot group{BernsteinRootKind::group, 0.25, 0.5, Sign::zero,
                              BernsteinUnresolved::none};
    const BernsteinRoot result = narrowed(p, group, 0.0);
    EXPECT_EQ(result.kind, BernsteinRootKind::group);
    EXPECT_EQ(result.lower, 0.25);
    EXPECT_EQ(result.upper, 0.5);
    const BernsteinRoot exactRoot{BernsteinRootKind::simple, 0.0, 0.0, Sign::positive,
                                  BernsteinUnresolved::none};
    EXPECT_EQ(narrowed(p, exactRoot, 0.0).upper, 0.0);
    // A width that is already met changes nothing.
    const std::vector<BernsteinRoot> outcomes = roots(p, 0.0);
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes[0].slope, Sign::negative);
    const BernsteinRoot wide = narrowed(p, outcomes[0], 1.0);
    EXPECT_EQ(wide.lower, 0.0);
    EXPECT_EQ(wide.upper, 1.0);
    const BernsteinRoot tight = narrowed(p, outcomes[0], 0.0);
    EXPECT_LE(tight.lower, 0.5);
    EXPECT_GE(tight.upper, 0.5);
    EXPECT_LE(tight.upper - tight.lower, 0x1p-50);
}

}  // namespace

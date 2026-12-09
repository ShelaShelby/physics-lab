// Curve fitting (0.51): see fit.h.
#include "analysis/fit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <numeric>

namespace analysis {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
// 0.99.5: sigma_y given for some rows only (or one <= 0): the fit falls back to unweighted, and says so
const char* const kPowerNeedsPositive = "A power law needs every x > 0, unless its power n is held at a whole number 0, 1, 2 ...";
const char* const kPartialSigmaNote = "Some rows have no y uncertainty (or one that is not > 0): the fit is unweighted, every row counts the same.";

// Least squares min |A x - b| by Householder QR. A: m rows of n (row by row). The columns are scaled to unit length first (the answer does not change; the
// rank test and the triangular solve are then about the shape of the problem, not its units). cov (optional): (A^T A)^-1. False: the columns are (nearly) dependent.
bool qrSolve(std::vector<double> A, std::vector<double> b, int m, int n, std::vector<double>& x, std::vector<double>* cov) {
    if (m < n || n < 1) return false;
    std::vector<double> cs(static_cast<std::size_t>(n), 0.0);
    for (int j = 0; j < n; j++) {
        double s = 0;
        for (int i = 0; i < m; i++) s += A[std::size_t(i) * n + j] * A[std::size_t(i) * n + j];
        s = std::sqrt(s);
        if (!(s > 0) || !std::isfinite(s)) return false;     // a column of zeros: that parameter does nothing
        cs[std::size_t(j)] = s;
        for (int i = 0; i < m; i++) A[std::size_t(i) * n + j] /= s;
    }
    std::vector<double> diag(static_cast<std::size_t>(n));
    for (int k = 0; k < n; k++) {
        double norm = 0;
        for (int i = k; i < m; i++) norm += A[std::size_t(i) * n + k] * A[std::size_t(i) * n + k];
        norm = std::sqrt(norm);
        if (norm == 0) return false;
        const double akk = A[std::size_t(k) * n + k];
        const double alpha = akk > 0 ? -norm : norm;          // the sign that avoids cancellation
        // v = a_k - alpha e_k, stored in place of column k (rows k..m-1)
        A[std::size_t(k) * n + k] = akk - alpha;
        double vv = 0;
        for (int i = k; i < m; i++) vv += A[std::size_t(i) * n + k] * A[std::size_t(i) * n + k];
        if (vv > 0) {
            for (int j = k + 1; j < n; j++) {
                double d = 0;
                for (int i = k; i < m; i++) d += A[std::size_t(i) * n + k] * A[std::size_t(i) * n + j];
                const double f = 2 * d / vv;
                for (int i = k; i < m; i++) A[std::size_t(i) * n + j] -= f * A[std::size_t(i) * n + k];
            }
            double d = 0;
            for (int i = k; i < m; i++) d += A[std::size_t(i) * n + k] * b[std::size_t(i)];
            const double f = 2 * d / vv;
            for (int i = k; i < m; i++) b[std::size_t(i)] -= f * A[std::size_t(i) * n + k];
        }
        diag[std::size_t(k)] = alpha;
    }
    double big = 0;
    for (double d : diag) big = std::max(big, std::fabs(d));
    for (double d : diag) if (!(std::fabs(d) > 1e-13 * big)) return false;   // rank deficient: the data cannot tell these parameters apart
    // R: diag on the diagonal, A above it
    const auto R = [&](int i, int j) { return i == j ? diag[std::size_t(i)] : A[std::size_t(i) * n + j]; };
    x.assign(std::size_t(n), 0.0);
    for (int i = n - 1; i >= 0; i--) {
        double s = b[std::size_t(i)];
        for (int j = i + 1; j < n; j++) s -= R(i, j) * x[std::size_t(j)];
        x[std::size_t(i)] = s / R(i, i);
    }
    if (cov) {
        // R^-1 (upper triangular), then (A^T A)^-1 = R^-1 R^-T, then undo the column scaling
        std::vector<double> Ri(std::size_t(n) * n, 0.0);
        for (int j = 0; j < n; j++) {
            Ri[std::size_t(j) * n + j] = 1 / R(j, j);
            for (int i = j - 1; i >= 0; i--) {
                double s = 0;
                for (int k = i + 1; k <= j; k++) s += R(i, k) * Ri[std::size_t(k) * n + j];
                Ri[std::size_t(i) * n + j] = -s / R(i, i);
            }
        }
        cov->assign(std::size_t(n) * n, 0.0);
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                double s = 0;
                for (int k = std::max(i, j); k < n; k++) s += Ri[std::size_t(i) * n + k] * Ri[std::size_t(j) * n + k];
                (*cov)[std::size_t(i) * n + j] = s / (cs[std::size_t(i)] * cs[std::size_t(j)]);
            }
    }
    for (int j = 0; j < n; j++) x[std::size_t(j)] /= cs[std::size_t(j)];
    return true;
}

bool allPositive(const std::vector<double>& s, std::size_t n) {
    if (s.size() != n) return false;
    for (double v : s) if (!(v > 0) || !std::isfinite(v)) return false;
    return true;
}
bool anyPositive(const std::vector<double>& s, std::size_t n) {
    if (s.size() != n) return false;
    for (double v : s) if (v > 0 && std::isfinite(v)) return true;
    return false;
}

// The statistics every fit ends with. ssr: the (weighted) sum of squares at the answer; cov0: (J^T W J)^-1.
void finish(FitResult& r, double ssr, const std::vector<double>& cov0, int np) {
    r.ssr = ssr;
    r.dof = r.n - np;
    r.cov = cov0;
    r.err.assign(std::size_t(np), kNaN);
    if (r.dof > 0) {
        r.s = std::sqrt(ssr / r.dof);
        r.redChi2 = ssr / r.dof;
    } else {
        r.s = kNaN;
        r.redChi2 = kNaN;
    }
    r.chi2 = ssr;
    if (!r.weighted) {
        if (r.dof > 0) for (double& c : r.cov) c *= ssr / r.dof;
        else { for (double& c : r.cov) c = kNaN; r.notes.push_back("As many rows as parameters: the curve goes through every point and the data say nothing about the errors."); }
    } else {
        r.q = r.dof > 0 ? chi2Tail(ssr, r.dof) : -1;
    }
    for (int i = 0; i < np; i++) r.err[std::size_t(i)] = std::sqrt(std::max(0.0, r.cov[std::size_t(i) * np + i]));
    if (!r.weighted && r.dof <= 0) for (double& e : r.err) e = kNaN;
    r.ok = true;
}

}  // namespace

// ---- the chi^2 tail: the regularised upper incomplete gamma function, by its series (x < a + 1) or its continued fraction (Lentz) ----
double gammaQ(double a, double x) {
    if (!(a > 0) || !(x >= 0)) return kNaN;
    if (x == 0) return 1;
    const double lg = std::lgamma(a);
    if (x < a + 1) {
        double ap = a, sum = 1 / a, del = sum;
        for (int n = 0; n < 1000; n++) {
            ap += 1;
            del *= x / ap;
            sum += del;
            if (std::fabs(del) < std::fabs(sum) * 1e-16) break;
        }
        return std::max(0.0, 1 - sum * std::exp(-x + a * std::log(x) - lg));
    }
    const double tiny = 1e-300;
    double b = x + 1 - a, c = 1 / tiny, d = 1 / b, h = d;
    for (int i = 1; i < 1000; i++) {
        const double an = -i * (i - a);
        b += 2;
        d = an * d + b;
        if (std::fabs(d) < tiny) d = tiny;
        c = b + an / c;
        if (std::fabs(c) < tiny) c = tiny;
        d = 1 / d;
        const double del = d * c;
        h *= del;
        if (std::fabs(del - 1) < 1e-16) break;
    }
    return std::exp(-x + a * std::log(x) - lg) * h;
}
double chi2Tail(double chi2, int dof) { return dof > 0 ? gammaQ(0.5 * dof, 0.5 * chi2) : kNaN; }

// ---- the general engine ----
FitResult fitCurve(const CurveFn& f, std::vector<double> p, const std::vector<double>& x, const std::vector<double>& y, const std::vector<double>& sigmaY,
                   const std::vector<double>& sigmaX, int maxIter) {
    return fitCurve(f, GradFn(), std::move(p), x, y, sigmaY, sigmaX, maxIter);
}
FitResult fitCurve(const CurveFn& f, const GradFn& grad, std::vector<double> p, const std::vector<double>& x, const std::vector<double>& y,
                   const std::vector<double>& sigmaY, const std::vector<double>& sigmaX, int maxIter) {
    FitResult r;
    const std::size_t m = x.size();
    const int np = static_cast<int>(p.size());
    r.n = static_cast<int>(m);
    if (y.size() != m) { r.error = "x and y have different numbers of rows."; return r; }
    if (static_cast<int>(m) < np) { r.error = "Too few rows: this model has " + std::to_string(np) + " parameters and needs at least as many points."; return r; }
    const bool wy = allPositive(sigmaY, m), wx = anyPositive(sigmaX, m);
    r.weighted = wy || wx;
    r.xErrors = wx;
    // 0.106.2: a negative x uncertainty is refused whether or not y has uncertainties (until 0.106.1 it was silently skipped when y had them)
    for (double v : sigmaX) if (v < 0) { r.error = "An x uncertainty is negative: an uncertainty is a size, 0 or more."; return r; }
    if (wx && !wy && !sigmaY.empty()) { r.error = "Some rows have no y uncertainty while x has one: give every row a y uncertainty, or none."; return r; }
    if (wx && !wy && !allPositive(sigmaX, m)) { r.error = "Some rows have no x or y uncertainty: give every row an x uncertainty, or give y uncertainties too."; return r; }
    if (!wy && !wx && !sigmaY.empty()) r.notes.push_back(kPartialSigmaNote);   // 0.99.5: said, not silent
    double xlo = 1e300, xhi = -1e300, yscale = 0;
    for (double v : x) { xlo = std::min(xlo, v); xhi = std::max(xhi, v); }
    for (double v : y) yscale = std::max(yscale, std::fabs(v));
    if (yscale == 0) yscale = 1.0;
    const double xspan = std::max(xhi - xlo, 1e-300);
    // each row's (effective) sigma at the parameters q
    bool zeroSlope = false;
    const auto weights = [&](const std::vector<double>& q, std::vector<double>& w) {
        w.assign(m, 1.0);
        zeroSlope = false;
        if (!r.weighted) return true;
        for (std::size_t i = 0; i < m; i++) {
            double v = wy ? sigmaY[i] * sigmaY[i] : 0;
            if (wx && sigmaX[i] > 0) {
                double h = 1e-6 * (std::fabs(x[i]) + 1e-3 * xspan);
                if (x[i] > 0 && x[i] - h <= 0) h = 1e-4 * x[i];   // 0.98.1: a small positive x is not stepped to x <= 0 (a power law is not defined there)
                const double d = (f(q.data(), x[i] + h) - f(q.data(), x[i] - h)) / (2 * h);
                if (wx && !wy && !(std::fabs(d) * sigmaX[i] > 1e-12 * yscale)) { zeroSlope = true; return false; }
                v += d * d * sigmaX[i] * sigmaX[i];
            }
            if (!(v > 0) || !std::isfinite(v)) {
                if (wx && !wy && v == 0) zeroSlope = true;
                return false;
            }
            w[i] = std::sqrt(v);
        }
        return true;
    };
    // the residuals, divided by the (effective) sigma at q
    std::vector<double> w;
    const auto resid = [&](const std::vector<double>& q, std::vector<double>& out) {
        out.resize(m);
        if (!weights(q, w)) return false;
        for (std::size_t i = 0; i < m; i++) {
            out[i] = (y[i] - f(q.data(), x[i])) / w[i];
            if (!std::isfinite(out[i])) return false;
        }
        return true;
    };
    const auto sumSq = [](const std::vector<double>& v) { double s = 0; for (double e : v) s += e * e; return s; };
    std::vector<double> typ(static_cast<std::size_t>(np));
    for (int j = 0; j < np; j++) typ[std::size_t(j)] = p[std::size_t(j)] != 0 ? std::fabs(p[std::size_t(j)]) : 1.0;
    // J = d f/d p (weighted), m x np: minus the derivative of the residual.
    // 0.99.5: with an exact gradient and no x errors (the weights then do not depend on p), J_ij = g_j(x_i) / sigma_i. Otherwise central differences.
    // The step starts at 6e-6 |q_j| (at least 6e-12 of the start's size). Until 0.99.4 it stayed there: for a parameter near 0 on data of size 1e6
    // (an offset C) f(q + h) - f(q - h) was under the rounding of f and came out wrong or exactly 0, a false "the data do not fix every parameter".
    // Now the step grows 10 times at a time (at most 8 times) while the largest change in f is under kResolve x the rounding of the largest |f|,
    // so the difference keeps at least 6 good digits. A step that makes the model fail keeps the last good one.
    const bool exactJ = static_cast<bool>(grad) && !wx;
    constexpr double kEps = std::numeric_limits<double>::epsilon(), kResolve = 1e6;
    std::vector<double> gbuf(static_cast<std::size_t>(np));
    const auto jacobian = [&](const std::vector<double>& q, std::vector<double>& J) {
        J.assign(m * std::size_t(np), 0.0);
        if (exactJ) {
            for (std::size_t i = 0; i < m; i++) {
                if (!grad(q.data(), x[i], gbuf.data())) return false;
                const double wi = wy ? sigmaY[i] : 1.0;
                for (int j = 0; j < np; j++) {
                    J[i * np + j] = gbuf[std::size_t(j)] / wi;
                    if (!std::isfinite(J[i * np + j])) return false;
                }
            }
            return true;
        }
        std::vector<double> qp = q, wq;
        double fScale = 0;                                       // the largest |f / w| at q: the size whose rounding a difference must clear
        if (weights(q, wq)) for (std::size_t i = 0; i < m; i++) fScale = std::max(fScale, std::fabs(f(q.data(), x[i]) / wq[i]));
        for (int j = 0; j < np; j++) {
            double h = 6e-6 * std::max(std::fabs(q[std::size_t(j)]), 1e-6 * typ[std::size_t(j)]);
            bool have = false;
            for (int grow = 0; grow <= 8; grow++) {
                std::vector<double> tp, tm;
                qp[std::size_t(j)] = q[std::size_t(j)] + h;
                const bool a = resid(qp, tp);
                qp[std::size_t(j)] = q[std::size_t(j)] - h;
                const bool b = resid(qp, tm);
                qp[std::size_t(j)] = q[std::size_t(j)];
                if (!a || !b) break;
                for (std::size_t i = 0; i < m; i++) J[i * np + j] = -(tp[i] - tm[i]) / (2 * h);
                have = true;
                double dmax = 0;
                for (std::size_t i = 0; i < m; i++) dmax = std::max(dmax, std::fabs(tp[i] - tm[i]));
                if (!(dmax < kResolve * kEps * fScale)) break;
                h *= 10;
            }
            if (!have) return false;
        }
        return true;
    };

    std::vector<double> res;
    if (!resid(p, res)) {
        r.error = zeroSlope ? "Effective uncertainty is zero where the curve has zero slope and no y uncertainty is given: provide y uncertainties."
                            : "The model cannot be worked out at the starting values (a division by zero or an overflow).";
        return r;
    }
    double S = sumSq(res);
    // 0.98.1: More's (1978) test of the answer: the largest cosine between the residual vector and a column of J is at most kGtol (the gradient of chi^2,
    // scaled, is zero there), or the residuals are at the rounding of the model's values (an exact fit). Before 0.98.1 a fit was reported done whenever no
    // step lowered the sum, even where the slope of chi^2 was not zero (a parameter run into a place where the model cannot be worked out).
    constexpr double kGtol = 1e-6;
    const auto atMinimum = [&](const std::vector<double>& Jq, const std::vector<double>& rq, double Sq, const std::vector<double>& q) {
        if (Sq == 0) return true;
        std::vector<double> wm;
        // an exact fit: the residuals at most 1e-10 of the model's values (rms). Below that the central-difference Jacobian (its own error about h^2,
        // 4e-11 relative) cannot find a better step, and its gradient is no longer a test (the comets' periods, made by Kepler's law, end here).
        double ff = 0;
        if (weights(q, wm)) for (std::size_t i = 0; i < m; i++) { const double v = f(q.data(), x[i]) / wm[i]; ff += v * v; }
        if (Sq <= 1e-20 * ff) return true;
        const double rn2 = std::sqrt(Sq);
        double worst = 0;
        for (int j = 0; j < np; j++) {
            double g = 0, c = 0;
            for (std::size_t i = 0; i < m; i++) { g += Jq[i * np + j] * rq[i]; c += Jq[i * np + j] * Jq[i * np + j]; }
            if (c > 0) worst = std::max(worst, std::fabs(g) / (std::sqrt(c) * rn2));
        }
        return worst <= kGtol;
    };
    std::vector<double> D(std::size_t(np), 0.0), J, A, b, delta, pn, rn;
    double lambda = 1e-3;
    bool converged = false, smallStep = false;
    int it = 0;
    for (; it < maxIter && !converged; it++) {
        if (S == 0) { converged = true; break; }
        if (!jacobian(p, J)) { r.error = "The model cannot be worked out near these parameters (a division by zero or an overflow)."; return r; }
        if (smallStep && atMinimum(J, res, S, p)) { converged = true; break; }   // the last step changed almost nothing, and the slope is zero here
        smallStep = false;
        for (int j = 0; j < np; j++) {
            double s = 0;
            for (std::size_t i = 0; i < m; i++) s += J[i * np + j] * J[i * np + j];
            D[std::size_t(j)] = std::max(D[std::size_t(j)], std::sqrt(s));
            if (D[std::size_t(j)] == 0) D[std::size_t(j)] = 1;
        }
        for (;;) {
            const std::size_t rows = m + std::size_t(np);
            A.assign(rows * np, 0.0);
            b.assign(rows, 0.0);
            for (std::size_t i = 0; i < m; i++) { for (int j = 0; j < np; j++) A[i * np + j] = J[i * np + j]; b[i] = res[i]; }
            const double sl = std::sqrt(lambda);
            for (int j = 0; j < np; j++) A[(m + std::size_t(j)) * np + j] = sl * D[std::size_t(j)];
            bool stepOk = qrSolve(A, b, static_cast<int>(rows), np, delta, nullptr);
            double Sn = 0;
            if (stepOk) {
                pn = p;
                for (int j = 0; j < np; j++) pn[std::size_t(j)] += delta[std::size_t(j)];
                stepOk = resid(pn, rn);
                if (stepOk) Sn = sumSq(rn);
            }
            if (stepOk && Sn < S) {                                    // 0.98.1: strict progress (a step that leaves the sum as it is is not taken)
                double rel = 0;
                for (int j = 0; j < np; j++) rel = std::max(rel, std::fabs(delta[std::size_t(j)]) / (std::fabs(pn[std::size_t(j)]) + 1e-300));
                const double drop = S > 0 ? (S - Sn) / S : 0;
                p = pn; res = rn; S = Sn;
                lambda = std::max(lambda * 0.2, 1e-30);
                if (drop < 1e-15 || rel < 1e-13) smallStep = true;     // done if the gradient test passes at the new point (next turn, with its Jacobian)
                break;
            }
            lambda *= 8;
            if (lambda > 1e25) {                                       // no step lowers the sum: the minimum to the computer's precision, if the slope is zero here
                if (atMinimum(J, res, S, p)) { converged = true; break; }
                r.iterations = it + 1;
                r.error = "The fit is stuck: no step lowers χ², but its slope is not zero there (a parameter is pushed against a value where the model cannot be worked out, or the model is not smooth there). "
                          "Try another model, hold a parameter, or check the data.";
                r.p = p;
                return r;
            }
        }
    }
    // 0.106.2: a step on the last turn (maxIter - 1) that changed almost nothing was never tested for the minimum (the loop ended first): tested here
    if (!converged && smallStep && jacobian(p, J) && atMinimum(J, res, S, p)) converged = true;
    r.iterations = it;
    if (!converged) { r.error = "The fit did not settle in " + std::to_string(maxIter) + " steps: try another model, or fewer parameters."; r.p = p; return r; }
    // the covariance from the Jacobian at the answer: of the residuals (y - f)/w(p), the effective sigma's change with p included. 0.98.1: kept so, not
    // the Fisher information with the weights held fixed. For a straight line this is what York et al., Am. J. Phys. 72, 367 (2004) give for the errors
    // (tests/test_analysis.cpp: Pearson's data, and a line with residuals of several sigma); the weights held fixed differ from York's (0.5 % and 1.3 % on those two lines).
    if (!jacobian(p, J)) { r.error = "The model cannot be worked out at the answer."; return r; }
    std::vector<double> dummy, cov0;
    if (!qrSolve(J, res, static_cast<int>(m), np, dummy, &cov0)) {
        r.error = "The data do not fix every parameter (two of them can trade off against each other exactly): use a model with fewer parameters, or more points.";
        r.p = p;
        return r;
    }
    r.p = p;
    r.resid.resize(m);
    for (std::size_t i = 0; i < m; i++) r.resid[i] = y[i] - f(p.data(), x[i]);
    if (r.weighted) { std::vector<double> we; if (weights(p, we)) r.sigmaEff = we; }   // 0.107.2: the sigmas chi^2 used (the residual plot divides by them)
    finish(r, S, cov0, np);
    if (wx) r.notes.push_back("x uncertainties are carried by the effective variance σ² = σy² + (f′(x) σx)² (Orear 1982): exact for a straight line, a first-order approximation for a curve.");
    return r;
}

FitResult fitLinear(const BasisFn& basis, int np, const std::vector<double>& x, const std::vector<double>& y, const std::vector<double>& sigmaY, const std::vector<double>& sigmaX) {
    const std::size_t m = x.size();
    FitResult r;
    r.n = static_cast<int>(m);
    if (y.size() != m) { r.error = "x and y have different numbers of rows."; return r; }
    if (static_cast<int>(m) < np) { r.error = "Too few rows: this model has " + std::to_string(np) + " parameters and needs at least as many points."; return r; }
    const bool wy = allPositive(sigmaY, m);
    for (double v : sigmaX) if (v < 0) { r.error = "An x uncertainty is negative: an uncertainty is a size, 0 or more."; return r; }   // (0.106.2: as fitCurve)
    std::vector<double> A(m * std::size_t(np)), b(m), row(static_cast<std::size_t>(np)), p, cov0;
    for (std::size_t i = 0; i < m; i++) {
        basis(x[i], row.data());
        const double w = wy ? sigmaY[i] : 1;
        for (int j = 0; j < np; j++) A[i * np + j] = row[std::size_t(j)] / w;
        b[i] = y[i] / w;
    }
    if (!qrSolve(A, b, static_cast<int>(m), np, p, &cov0)) { r.error = "The data do not fix every parameter (the x values are too few or all the same)."; return r; }
    if (anyPositive(sigmaX, m)) {   // the weights then depend on the slope: the general engine, from this answer
        const CurveFn f = [basis, np](const double* q, double xx) {
            std::vector<double> rowv(static_cast<std::size_t>(np));   // 0.98.1: sized by np (was a fixed 8)
            basis(xx, rowv.data());
            double s = 0;
            for (int j = 0; j < np; j++) s += q[j] * rowv[j];
            return s;
        };
        return fitCurve(f, p, x, y, sigmaY, sigmaX);
    }
    r.weighted = wy;
    if (!wy && !sigmaY.empty()) r.notes.push_back(kPartialSigmaNote);   // 0.99.5
    r.p = p;
    r.resid.resize(m);
    double S = 0;
    for (std::size_t i = 0; i < m; i++) {
        basis(x[i], row.data());
        double fi = 0;
        for (int j = 0; j < np; j++) fi += p[std::size_t(j)] * row[std::size_t(j)];
        r.resid[i] = y[i] - fi;
        const double w = wy ? sigmaY[i] : 1;
        S += (r.resid[i] / w) * (r.resid[i] / w);
    }
    if (wy) r.sigmaEff.assign(sigmaY.begin(), sigmaY.begin() + static_cast<std::ptrdiff_t>(m));   // 0.107.2
    r.iterations = 1;
    finish(r, S, cov0, np);
    return r;
}

// ---- the ready-made models ----
const ModelInfo& modelInfo(Model m) {
    static const std::vector<ModelInfo> all = {
        {Model::Line, "line", "Straight line", "y = a + b·x", {{"a", "a", 1, 0, "y where x = 0"}, {"b", "b", 1, -1, "slope"}}, true, ""},
        {Model::Proportional, "prop", "Through the origin", "y = b·x", {{"b", "b", 1, -1, "slope"}}, true, ""},
        {Model::Quadratic, "quad", "Quadratic", "y = a + b·x + c·x²", {{"a", "a", 1, 0, ""}, {"b", "b", 1, -1, ""}, {"c", "c", 1, -2, ""}}, true, ""},
        {Model::Cubic, "cubic", "Cubic", "y = a + b·x + c·x² + d·x³", {{"a", "a", 1, 0, ""}, {"b", "b", 1, -1, ""}, {"c", "c", 1, -2, ""}, {"d", "d", 1, -3, ""}}, true, ""},
        {Model::Power, "power", "Power law", "y = A·xⁿ", {{"A", "Apow", 1, 0, "y at x = 1"}, {"n", "n", 0, 0, "the power"}}, false,
         "x is taken in its column's unit (x / 1 unit), so A has y's unit: A is y where x = 1 of that unit."},
        {Model::ExpDecay, "exp", "Exponential", "y = A·e^(−x/τ)", {{"A", "Aexp", 1, 0, "y at x = 0"}, {"τ", "tau", 0, 1, "e-folding length (negative: growth)"}}, false, ""},
        {Model::ExpDecayOffset, "expc", "Exponential + constant", "y = A·e^(−x/τ) + C", {{"A", "Aexp", 1, 0, ""}, {"τ", "tau", 0, 1, ""}, {"C", "C0", 1, 0, "the level it goes to"}}, false, ""},
        {Model::Rise, "rise", "Rise to a limit", "y = A·(1 − e^(−x/τ))", {{"A", "Alim", 1, 0, "the limit"}, {"τ", "tau", 0, 1, ""}}, false, ""},
        {Model::Gaussian, "gauss", "Gaussian peak", "y = A·e^(−(x−μ)²/2σ²)", {{"A", "Apk", 1, 0, "height"}, {"μ", "mu", 0, 1, "centre"}, {"σ", "sig", 0, 1, "width (FWHM = 2.3548 σ)"}}, false, ""},
        {Model::GaussianOffset, "gaussc", "Gaussian peak + constant", "y = A·e^(−(x−μ)²/2σ²) + C", {{"A", "Apk", 1, 0, "height"}, {"μ", "mu", 0, 1, "centre"}, {"σ", "sig", 0, 1, "width (FWHM = 2.3548 σ)"}, {"C", "C0", 1, 0, "background"}}, false, ""},
        {Model::Lorentzian, "lorentz", "Lorentzian peak + constant", "y = A·(Γ/2)² / ((x−x₀)² + (Γ/2)²) + C", {{"A", "Apk", 1, 0, "height"}, {"x₀", "x0", 0, 1, "centre"}, {"Γ", "Gam", 0, 1, "full width at half maximum"}, {"C", "C0", 1, 0, "background"}}, false, ""},
    };
    return all[static_cast<std::size_t>(m)];
}
Model modelById(const std::string& id, Model dflt) {
    for (int i = 0; i < static_cast<int>(Model::Count); i++) if (id == modelInfo(static_cast<Model>(i)).id) return static_cast<Model>(i);
    return dflt;
}

double modelValue(Model m, const double* p, double x) {
    switch (m) {
    case Model::Line: return p[0] + p[1] * x;
    case Model::Proportional: return p[0] * x;
    case Model::Quadratic: return p[0] + x * (p[1] + x * p[2]);
    case Model::Cubic: return p[0] + x * (p[1] + x * (p[2] + x * p[3]));
    case Model::Power: return p[0] * std::pow(x, p[1]);
    case Model::ExpDecay: return p[0] * std::exp(-x / p[1]);
    case Model::ExpDecayOffset: return p[0] * std::exp(-x / p[1]) + p[2];
    case Model::Rise: return p[0] * -std::expm1(-x / p[1]);
    case Model::Gaussian: { const double u = (x - p[1]) / p[2]; return p[0] * std::exp(-0.5 * u * u); }
    case Model::GaussianOffset: { const double u = (x - p[1]) / p[2]; return p[0] * std::exp(-0.5 * u * u) + p[3]; }
    case Model::Lorentzian: { const double g = 0.5 * p[2], d = x - p[1]; return p[0] * g * g / (d * d + g * g) + p[3]; }
    case Model::Count: break;
    }
    return kNaN;
}

namespace {

// a plain straight-line fit (no weights), for start values: y = a + b x
bool line2(const std::vector<double>& x, const std::vector<double>& y, double& a, double& b) {
    const std::size_t n = x.size();
    if (n < 2) return false;
    double mx = 0, my = 0;
    for (std::size_t i = 0; i < n; i++) { mx += x[i]; my += y[i]; }
    mx /= n; my /= n;
    double sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < n; i++) { sxx += (x[i] - mx) * (x[i] - mx); sxy += (x[i] - mx) * (y[i] - my); }
    if (!(sxx > 0)) return false;
    b = sxy / sxx;
    a = my - b * mx;
    return std::isfinite(a) && std::isfinite(b);
}
std::vector<std::size_t> byX(const std::vector<double>& x) {
    std::vector<std::size_t> o(x.size());
    std::iota(o.begin(), o.end(), 0);
    std::stable_sort(o.begin(), o.end(), [&](std::size_t a, std::size_t b) { return x[a] < x[b]; });
    return o;
}
// The integral method for y = C + B e^(-x/tau) (J. Jacquelin, "Régressions et équations intégrales" (2009)): dy/dx = -(y - C)/tau, so y = const + (C/tau) x - (1/tau) S(x),
// S the running integral of y; one linear fit of y on (1, x, S) gives tau, then one on (1, e^(-x/tau)) gives C and B. No guess needed.
bool expIntegral(const std::vector<double>& x, const std::vector<double>& y, double& tau, double& C, double& B) {
    const std::vector<std::size_t> o = byX(x);
    const std::size_t n = o.size();
    if (n < 3) return false;
    std::vector<double> S(n, 0.0);
    for (std::size_t k = 1; k < n; k++) S[k] = S[k - 1] + 0.5 * (y[o[k]] + y[o[k - 1]]) * (x[o[k]] - x[o[k - 1]]);
    std::vector<double> A(n * 3), b(n), q;
    for (std::size_t k = 0; k < n; k++) { A[k * 3] = 1; A[k * 3 + 1] = x[o[k]] - x[o[0]]; A[k * 3 + 2] = S[k]; b[k] = y[o[k]]; }
    if (!qrSolve(A, b, static_cast<int>(n), 3, q, nullptr) || q[2] == 0) return false;
    tau = -1 / q[2];
    if (!std::isfinite(tau)) return false;
    std::vector<double> A2(n * 2), q2;
    for (std::size_t k = 0; k < n; k++) { A2[k * 2] = 1; A2[k * 2 + 1] = std::exp(-(x[o[k]] - x[o[0]]) / tau); b[k] = y[o[k]]; if (!std::isfinite(A2[k * 2 + 1])) return false; }
    if (!qrSolve(A2, b, static_cast<int>(n), 2, q2, nullptr)) return false;
    C = q2[0];
    B = q2[1] * std::exp(x[o[0]] / tau);      // back to e^(-x/tau) from e^(-(x - x0)/tau)
    return std::isfinite(C) && std::isfinite(B);
}
// a peak's place, height and full width at half its height (above `base`)
void peakGuess(const std::vector<double>& x, const std::vector<double>& y, double base, double& height, double& centre, double& fwhm) {
    const std::vector<std::size_t> o = byX(x);
    std::size_t k = 0;
    for (std::size_t i = 1; i < o.size(); i++) if (std::fabs(y[o[i]] - base) > std::fabs(y[o[k]] - base)) k = i;
    height = y[o[k]] - base;
    centre = x[o[k]];
    const double half = std::fabs(height) / 2;
    double left = kNaN, right = kNaN;
    for (std::size_t i = k; i-- > 0;) if (std::fabs(y[o[i]] - base) < half) { const double a = std::fabs(y[o[i]] - base), b = std::fabs(y[o[i + 1]] - base); left = x[o[i]] + (half - a) / (b - a) * (x[o[i + 1]] - x[o[i]]); break; }
    for (std::size_t i = k + 1; i < o.size(); i++) if (std::fabs(y[o[i]] - base) < half) { const double a = std::fabs(y[o[i - 1]] - base), b = std::fabs(y[o[i]] - base); right = x[o[i - 1]] + (a - half) / (a - b) * (x[o[i]] - x[o[i - 1]]); break; }
    const double span = x[o.back()] - x[o.front()];
    if (std::isfinite(left) && std::isfinite(right)) fwhm = right - left;
    else if (std::isfinite(left)) fwhm = 2 * (centre - left);
    else if (std::isfinite(right)) fwhm = 2 * (right - centre);
    else fwhm = span / 4;
    if (!(fwhm > 0)) fwhm = span > 0 ? span / 4 : 1;
}

}  // namespace

bool startValues(Model m, const std::vector<double>& x, const std::vector<double>& y, std::vector<double>& p, std::string& why) {
    const std::size_t n = x.size();
    p.assign(modelInfo(m).params.size(), 0.0);
    switch (m) {
    case Model::Line: case Model::Proportional: case Model::Quadratic: case Model::Cubic: return true;   // linear: no start needed
    case Model::Power: {
        int pos = 0, neg = 0;
        for (std::size_t i = 0; i < n; i++) { if (y[i] > 0) pos++; else if (y[i] < 0) neg++; }
        const double sg = pos >= neg ? 1 : -1;
        std::vector<double> lx, ly;
        for (std::size_t i = 0; i < n; i++) if (x[i] > 0 && y[i] * sg > 0) { lx.push_back(std::log(x[i])); ly.push_back(std::log(y[i] * sg)); }
        double a, b;
        if (lx.size() < 2 || !line2(lx, ly, a, b)) { why = "A power law needs at least two points with x > 0 and y of one sign."; return false; }
        p = {sg * std::exp(a), b};
        return true;
    }
    case Model::ExpDecay: {
        int pos = 0, neg = 0;
        for (std::size_t i = 0; i < n; i++) { if (y[i] > 0) pos++; else if (y[i] < 0) neg++; }
        const double sg = pos >= neg ? 1 : -1;
        std::vector<double> lx, ly;
        for (std::size_t i = 0; i < n; i++) if (y[i] * sg > 0) { lx.push_back(x[i]); ly.push_back(std::log(y[i] * sg)); }
        double a, b;
        if (lx.size() < 2 || !line2(lx, ly, a, b)) { why = "An exponential needs at least two points with y of one sign."; return false; }
        if (b == 0) { why = "y does not change with x: there is no exponential to fit."; return false; }
        p = {sg * std::exp(a), -1 / b};
        return true;
    }
    case Model::ExpDecayOffset: case Model::Rise: {
        double tau = 0, C = 0, B = 0;
        if (!expIntegral(x, y, tau, C, B)) { why = "These points do not look like an exponential (the integral method found no time constant)."; return false; }
        if (m == Model::Rise) p = {C, tau};
        else p = {B, tau, C};
        return true;
    }
    case Model::Gaussian: case Model::GaussianOffset: case Model::Lorentzian: {
        if (n < 3) { why = "A peak needs at least three points."; return false; }
        double base = 0;
        if (m != Model::Gaussian) {                       // the background: the mean of the outer tenth on each side
            const std::vector<std::size_t> o = byX(x);
            const std::size_t k = std::max<std::size_t>(1, n / 10);
            double s = 0;
            for (std::size_t i = 0; i < k; i++) s += y[o[i]] + y[o[n - 1 - i]];
            base = s / (2.0 * k);
        }
        double h, c, w;
        peakGuess(x, y, base, h, c, w);
        if (m == Model::Lorentzian) p = {h, c, w, base};
        else if (m == Model::Gaussian) p = {h, c, w / 2.3548200450309493};
        else p = {h, c, w / 2.3548200450309493, base};
        return true;
    }
    case Model::Count: break;
    }
    why = "Unknown model.";
    return false;
}

FitResult fitModel(Model m, const std::vector<double>& x, const std::vector<double>& y, const std::vector<double>& sigmaY, const std::vector<double>& sigmaX,
                   const std::vector<double>& heldIn) {
    const ModelInfo& mi = modelInfo(m);
    // 0.99.5: a peak's width held below 0 is held at |width| (the model is even in it). Before, positiveWidth flipped the answer while the note kept the minus.
    std::vector<double> held = heldIn;
    std::string widthNote;
    if ((m == Model::Gaussian || m == Model::GaussianOffset || m == Model::Lorentzian) && held.size() == mi.params.size() && held[2] < 0) {
        char b[200];
        std::snprintf(b, sizeof b, "%s given as %.10g: a peak's width enters only as its square or its size, so it is held at %.10g (the same curve).",
                      mi.params[2].name, held[2], -held[2]);
        widthNote = b;
        held[2] = -held[2];
    }
    const int np = static_cast<int>(mi.params.size());
    if (y.size() != x.size()) { FitResult e; e.n = static_cast<int>(x.size()); e.error = "x and y have different numbers of rows."; return e; }
    std::vector<int> freeIdx;
    for (int j = 0; j < np; j++) if (!(held.size() == std::size_t(np) && std::isfinite(held[std::size_t(j)]))) freeIdx.push_back(j);
    if (freeIdx.empty()) { FitResult e; e.n = static_cast<int>(x.size()); e.error = "Every parameter is held: there is nothing to fit."; return e; }
    if (static_cast<int>(freeIdx.size()) < np) {
        // some parameters held: the free ones by Levenberg-Marquardt, from the all-free answer (or the start values) with the held ones put in
        // 0.99.5: with n held at a whole number >= 0, x^n is defined for every x, so x <= 0 is allowed; A starts at the linear answer sum y x^n / sum x^2n
        const bool wholePower = m == Model::Power && std::isfinite(held[1]) && held[1] >= 0 && held[1] == std::floor(held[1]);
        if (m == Model::Power && !wholePower) for (double v : x) if (!(v > 0)) { FitResult e; e.n = static_cast<int>(x.size()); e.error = kPowerNeedsPositive; return e; }
        std::vector<double> full;
        if (wholePower) {
            double sxy = 0, sxx = 0;
            for (std::size_t i = 0; i < x.size(); i++) { const double v = std::pow(x[i], held[1]); sxy += y[i] * v; sxx += v * v; }
            full = {sxx > 0 ? sxy / sxx : 1.0, held[1]};
        } else if (mi.linear) {
            const FitResult free = fitModel(m, x, y, sigmaY, {});
            full = free.ok ? free.p : std::vector<double>(std::size_t(np), 0.0);
        } else {
            std::string why;
            if (!startValues(m, x, y, full, why)) {
                if (x.size() < freeIdx.size()) { FitResult e; e.n = static_cast<int>(x.size()); e.error = why; return e; }
                // 0.102.1: enough points for the free parameters; build fallback starting values for the free slots (held slots are overwritten below).
                full.assign(std::size_t(np), 1.0);
                double xlo = x[0], xhi = x[0], ylo = y[0], yhi = y[0], xsum = 0, ysum = 0;
                for (std::size_t i = 0; i < x.size(); i++) {
                    xlo = std::min(xlo, x[i]); xhi = std::max(xhi, x[i]);
                    ylo = std::min(ylo, y[i]); yhi = std::max(yhi, y[i]);
                    xsum += x[i]; ysum += y[i];
                }
                const double xm = xsum / double(x.size()), ym = ysum / double(x.size());
                const double xspan = std::max(xhi - xlo, std::max(std::fabs(xm), 1.0));
                switch (m) {
                case Model::Power: full = {ym != 0 ? ym : 1.0, 1.0}; break;
                case Model::ExpDecay: full = {ym != 0 ? ym : 1.0, xspan}; break;
                case Model::ExpDecayOffset: full = {yhi - ylo != 0 ? yhi - ylo : (ym != 0 ? ym : 1.0), xspan, ylo}; break;
                case Model::Rise: full = {yhi != 0 ? yhi : 1.0, xspan}; break;
                case Model::Gaussian: full = {yhi != 0 ? yhi : 1.0, xm, 0.25 * xspan}; break;
                case Model::GaussianOffset: case Model::Lorentzian: full = {yhi - ylo != 0 ? yhi - ylo : 1.0, xm, 0.25 * xspan, ylo}; break;
                default: break;
                }
            }
        }
        for (int j = 0; j < np; j++) if (std::find(freeIdx.begin(), freeIdx.end(), j) == freeIdx.end()) full[std::size_t(j)] = held[std::size_t(j)];
        std::vector<double> q;
        for (int j : freeIdx) q.push_back(full[std::size_t(j)]);
        const std::vector<double> base = full;
        const CurveFn f = [m, base, freeIdx](const double* qq, double xx) {
            std::vector<double> pp = base;                              // 0.98.1: sized by the model (was a fixed 8)
            for (std::size_t k = 0; k < freeIdx.size(); k++) pp[std::size_t(freeIdx[k])] = qq[k];
            return modelValue(m, pp.data(), xx);
        };
        const GradFn g = [m, base, freeIdx](const double* qq, double xx, double* out) {   // 0.99.5: the exact gradient of the free parameters
            std::vector<double> pp = base, gg(base.size());
            for (std::size_t k = 0; k < freeIdx.size(); k++) pp[std::size_t(freeIdx[k])] = qq[k];
            if (!modelGradient(m, pp.data(), xx, gg.data())) return false;
            for (std::size_t k = 0; k < freeIdx.size(); k++) out[k] = gg[std::size_t(freeIdx[k])];
            return true;
        };
        FitResult r = fitCurve(f, g, q, x, y, sigmaY, sigmaX);
        if (!r.ok) return r;
        const std::size_t nf = freeIdx.size();
        std::vector<double> p = base, err(std::size_t(np), 0.0), cov(std::size_t(np) * np, 0.0);
        for (std::size_t a = 0; a < nf; a++) {
            p[std::size_t(freeIdx[a])] = r.p[a];
            err[std::size_t(freeIdx[a])] = r.err[a];
            for (std::size_t b = 0; b < nf; b++) cov[std::size_t(freeIdx[a]) * np + std::size_t(freeIdx[b])] = r.cov[a * nf + b];
        }
        r.p = p; r.err = err; r.cov = cov;
        for (int j = 0; j < np; j++)
            if (std::find(freeIdx.begin(), freeIdx.end(), j) == freeIdx.end()) {
                char b[160];
                std::snprintf(b, sizeof b, "%s is held at %.10g (not fitted): its error is 0 and the degrees of freedom count only the free parameters.", mi.params[std::size_t(j)].name, held[std::size_t(j)]);
                r.notes.push_back(b);
            }
        if (!widthNote.empty()) r.notes.push_back(widthNote);
        positiveWidth(m, r);
        return r;
    }
    if (mi.linear) {
        BasisFn basis;
        if (m == Model::Proportional) basis = [](double xx, double* o) { o[0] = xx; };
        else basis = [np](double xx, double* o) { double v = 1; for (int j = 0; j < np; j++) { o[j] = v; v *= xx; } };
        return fitLinear(basis, np, x, y, sigmaY, sigmaX);
    }
    std::vector<double> p;
    std::string why;
    FitResult r;
    if (!startValues(m, x, y, p, why)) { r.error = why; return r; }
    if (m == Model::Power) for (double v : x) if (!(v > 0)) { r.error = kPowerNeedsPositive; return r; }
    const CurveFn f = [m](const double* q, double xx) { return modelValue(m, q, xx); };
    const GradFn g = [m](const double* q, double xx, double* out) { return modelGradient(m, q, xx, out); };   // 0.99.5: exact (was central differences)
    r = fitCurve(f, g, p, x, y, sigmaY, sigmaX);
    positiveWidth(m, r);
    return r;
}

void positiveWidth(Model m, FitResult& r) {
    if (!r.ok || !(m == Model::Gaussian || m == Model::GaussianOffset || m == Model::Lorentzian) || r.p.size() < 3 || !(r.p[2] < 0)) return;
    const std::size_t np = r.p.size(), w = 2;
    r.p[w] = -r.p[w];                          // the model is even in the width: the same curve, and d f/d width changes sign, so its covariances with the others do too
    if (r.cov.size() == np * np)
        for (std::size_t j = 0; j < np; j++) if (j != w) { r.cov[w * np + j] = -r.cov[w * np + j]; r.cov[j * np + w] = -r.cov[j * np + w]; }
}

std::vector<double> correlation(const FitResult& r) {
    const std::size_t np = r.p.size();
    std::vector<double> c(np * np, kNaN);
    if (r.cov.size() != np * np || r.err.size() != np) return c;
    for (std::size_t i = 0; i < np; i++)
        for (std::size_t j = 0; j < np; j++)
            if (r.err[i] > 0 && r.err[j] > 0 && std::isfinite(r.err[i]) && std::isfinite(r.err[j])) c[i * np + j] = i == j ? 1.0 : r.cov[i * np + j] / (r.err[i] * r.err[j]);
    return c;
}

FitResult scaledErrors(const FitResult& r) {
    FitResult s = r;
    if (!r.ok || !r.weighted || r.dof <= 0 || !std::isfinite(r.redChi2)) return s;
    const double k = r.redChi2;
    for (double& c : s.cov) c *= k;
    for (double& e : s.err) e *= std::sqrt(k);
    char kb[32];
    std::snprintf(kb, sizeof kb, "%.4g", std::sqrt(k));                 // 0.98.1: 4 figures at any size (was the first 6 characters of std::to_string)
    s.notes.push_back(std::string("Errors scaled by √(χ²/dof) = ") + kb + ": the uncertainties are taken as right only relative to each other (the fit itself is the same).");
    return s;
}

bool modelGradient(Model m, const double* p, double x, double* g) {
    switch (m) {
    case Model::Line: g[0] = 1; g[1] = x; return true;
    case Model::Proportional: g[0] = x; return true;
    case Model::Quadratic: g[0] = 1; g[1] = x; g[2] = x * x; return true;
    case Model::Cubic: g[0] = 1; g[1] = x; g[2] = x * x; g[3] = x * x * x; return true;
    case Model::Power: { const double v = std::pow(x, p[1]); g[0] = v; g[1] = p[0] * v * std::log(x); return true; }
    case Model::ExpDecay: case Model::ExpDecayOffset: {
        const double e = std::exp(-x / p[1]);
        g[0] = e; g[1] = p[0] * e * x / (p[1] * p[1]);
        if (m == Model::ExpDecayOffset) g[2] = 1;
        return true;
    }
    case Model::Rise: { const double e = std::exp(-x / p[1]); g[0] = -std::expm1(-x / p[1]); g[1] = -p[0] * e * x / (p[1] * p[1]); return true; }
    case Model::Gaussian: case Model::GaussianOffset: {
        const double u = (x - p[1]) / p[2], e = std::exp(-0.5 * u * u);
        g[0] = e; g[1] = p[0] * e * u / p[2]; g[2] = p[0] * e * u * u / p[2];
        if (m == Model::GaussianOffset) g[3] = 1;
        return true;
    }
    case Model::Lorentzian: {
        const double hw = 0.5 * p[2], d = x - p[1], den = d * d + hw * hw;
        g[0] = hw * hw / den; g[1] = p[0] * hw * hw * 2 * d / (den * den); g[2] = p[0] * hw * d * d / (den * den); g[3] = 1;
        return true;
    }
    case Model::Count: break;
    }
    return false;
}

double modelBand(Model m, const std::vector<double>& p, const std::vector<double>& cov, double x) {
    const std::size_t np = p.size();
    if (cov.size() != np * np || np != modelInfo(m).params.size()) return kNaN;
    // 0.98.1: the exact partial derivatives (modelGradient). Before, a central difference with h = 1e-6 (|p_j| + 1e-12) lost a parameter that is 0: its
    // step of 1e-18 vanished against the model's value, so that parameter's variance dropped out of the band.
    std::vector<double> g(np);
    if (!modelGradient(m, p.data(), x, g.data())) return kNaN;
    // 0.101.3: a parameter held fixed has a zero covariance row and column. Its derivative can be NaN or infinite where the model is not differentiable in it (a power
    // law's log(x) at x <= 0) and NaN * 0 would poison the whole sum, so such a term is left out: the band is the free parameters' exact propagated uncertainty.
    for (std::size_t i = 0; i < np; i++) {
        bool held = true;
        for (std::size_t j = 0; j < np && held; j++) held = cov[i * np + j] == 0 && cov[j * np + i] == 0;
        if (held) g[i] = 0;
    }
    double v = 0;
    for (std::size_t i = 0; i < np; i++) for (std::size_t j = 0; j < np; j++) v += g[i] * cov[i * np + j] * g[j];
    if (std::isnan(v)) return kNaN;   // 0.101.3: an undefined derivative of a FREE parameter (log of x <= 0) is not a zero band: std::max(0.0, NaN) used to give 0
    return std::sqrt(std::max(0.0, v));
}

}  // namespace analysis

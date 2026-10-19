// 临时探针（build/ 为 gitignore 的草稿区）：测量 2n 阶矩误差与噪声底，
// 以及三角形单纯形规则的矩，用于给断言挑有实测裕度的判据。
#include "XF/Math/Quadrature.h"

#include <cmath>
#include <cstdio>
#include <vector>

static double exactInt(int32_t k)
{
    return ((k % 2) != 0) ? 0.0 : 2.0 / static_cast<double>(k + 1);
}

static long double theoryE(int32_t n)
{
    long double f = 1.0L;
    long double g = 1.0L;
    for (int32_t i = 2; i <= n; ++i) { f *= i; }
    for (int32_t i = 2; i <= 2 * n; ++i) { g *= i; }
    return std::ldexpl(1.0L, 2 * n + 1) * f * f * f * f
           / (static_cast<long double>(2 * n + 1) * g * g);
}

int main()
{
    std::printf("=== 1D Gauss: 2n 阶矩误差 vs 噪声底 ===\n");
    for (int32_t n = 1; n <= 20; ++n) {
        std::vector<double> nodes(static_cast<size_t>(n));
        std::vector<double> wts(static_cast<size_t>(n));
        XfQuad_Gauss(n, nodes.data(), wts.data());
        double maxErr = 0.0;
        int32_t maxK = -1;
        for (int32_t k = 0; k <= 2 * n - 1; ++k) {
            double acc = 0.0;
            for (int32_t i = 0; i < n; ++i) {
                acc += wts[i] * std::pow(nodes[i], static_cast<double>(k));
            }
            const double e = std::fabs(acc - exactInt(k));
            if (e > maxErr) { maxErr = e; maxK = k; }
        }
        const int32_t k2 = 2 * n;
        double acc = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            acc += wts[i] * std::pow(nodes[i], static_cast<double>(k2));
        }
        const double err = std::fabs(acc - exactInt(k2));
        std::printf("n=%2d err2n=%.6e maxErr(0..2n-1)=%.6e(k=%2d) E_n=%.6e"
                    " err/noise=%.4e rel=%.4e\n",
                    n, err, maxErr, maxK, static_cast<double>(theoryE(n)),
                    err / (maxErr > 0.0 ? maxErr : 1.0),
                    err / exactInt(k2));
    }

    std::printf("\n=== 三角形规则矩（现状）===\n");
    for (int32_t n = 1; n <= 6; ++n) {
        if (n == 5) { continue; }
        std::vector<double> nodes(static_cast<size_t>(2 * n));
        std::vector<double> wts(static_cast<size_t>(n));
        if (XfQuad_GaussTriangle(n, nodes.data(), wts.data()) != XF_OK) {
            std::printf("n=%d BAD_PARAM\n", n);
            continue;
        }
        double e1 = 0.0;
        double e2 = 0.0;
        double e3 = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            const double la = nodes[2 * i];
            const double lb = nodes[2 * i + 1];
            e1 += wts[i] * la;
            e2 += wts[i] * la * la;
            e3 += wts[i] * la * lb;
        }
        std::printf("n=%d e1=%.17g (e1-1/3=%.3e) e2=%.17g (e2-1/6=%.3e)"
                    " e3=%.17g (e3-1/12=%.3e)\n",
                    n, e1, e1 - 1.0 / 3.0, e2, e2 - 1.0 / 6.0, e3, e3 - 1.0 / 12.0);
    }

    std::printf("\n=== 候选 n=2 规则（换位对称 λ2<->λ3，权重 1/2）===\n");
    {
        const double p1 = 1.0 / 3.0;
        const double p2 = 1.0 / 2.0;
        const double p3 = 1.0 / 6.0;
        const double nd[4] = {p1, p2, p1, p3};   // (λ1, λ2)
        const double wt[2] = {0.5, 0.5};
        double e1 = 0.0;
        double e2 = 0.0;
        double e3 = 0.0;
        for (int32_t i = 0; i < 2; ++i) {
            const double la = nd[2 * i];
            const double lb = nd[2 * i + 1];
            e1 += wt[i] * la;
            e2 += wt[i] * la * la;
            e3 += wt[i] * la * lb;
        }
        std::printf("e1=%.17g (e1-1/3=%.3e) e2=%.17g (e2-1/6=%.3e)"
                    " e3=%.17g (e3-1/12=%.3e)\n",
                    e1, e1 - 1.0 / 3.0, e2, e2 - 1.0 / 6.0, e3, e3 - 1.0 / 12.0);
    }
    return 0;
}

// 临时探针 2（build/ 为 gitignore 草稿区）：
//  1) 双精度理论截断误差 E_n 与实现实测 2n 阶矩误差的相对偏差（断言裕度）
//  2) 三角形 6 点规则的实际代数精度阶（测试只核到二阶）
#include "XF/Math/Quadrature.h"

#include <cmath>
#include <cstdio>
#include <vector>

static double exactInt(int32_t k)
{
    return ((k % 2) != 0) ? 0.0 : 2.0 / static_cast<double>(k + 1);
}

/// 双精度求 n 点 Gauss 规则对 x^{2n} 的理论截断误差
static double theoryE(int32_t n)
{
    double fn = 1.0;
    double f2n = 1.0;
    for (int32_t i = 2; i <= n; ++i) { fn *= static_cast<double>(i); }
    for (int32_t i = 2; i <= 2 * n; ++i) { f2n *= static_cast<double>(i); }
    const double p2 = fn * fn;
    const double q2 = f2n * f2n;
    return std::ldexp(1.0, 2 * n + 1) * p2 * p2
           / (static_cast<double>(2 * n + 1) * q2);
}

int main()
{
    std::printf("=== 双精度 E_n 与实测 2n 阶误差的相对偏差 ===\n");
    for (int32_t n = 1; n <= 20; ++n) {
        std::vector<double> nodes(static_cast<size_t>(n));
        std::vector<double> wts(static_cast<size_t>(n));
        XfQuad_Gauss(n, nodes.data(), wts.data());
        const int32_t k2 = 2 * n;
        double acc = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            acc += wts[i] * std::pow(nodes[i], static_cast<double>(k2));
        }
        const double err = std::fabs(acc - exactInt(k2));
        const double et = theoryE(n);
        std::printf("n=%2d err=%.6e E_n=%.6e reldiff=%.3e  (5%%容差裕度=%.1fx)\n",
                    n, err, et, (err - et) / et, 0.05 / std::fabs((err - et) / et));
    }

    std::printf("\n=== 三角形 6 点规则的更高阶矩（理论值：E[l1^3]=1/10,"
                " E[l1*l2*l3]=1/20, E[l1^4]=1/15, E[l1^2*l2^2]=1/90）===\n");
    for (int32_t n = 1; n <= 6; ++n) {
        if (n == 5) { continue; }
        std::vector<double> nodes(static_cast<size_t>(2 * n));
        std::vector<double> wts(static_cast<size_t>(n));
        if (XfQuad_GaussTriangle(n, nodes.data(), wts.data()) != XF_OK) { continue; }
        double m3 = 0.0;
        double m111 = 0.0;
        double m4 = 0.0;
        double m22 = 0.0;
        for (int32_t i = 0; i < n; ++i) {
            const double la = nodes[2 * i];
            const double lb = nodes[2 * i + 1];
            const double lc = 1.0 - la - lb;
            m3 += wts[i] * la * la * la;
            m111 += wts[i] * la * lb * lc;
            m4 += wts[i] * la * la * la * la;
            m22 += wts[i] * la * la * lb * lb;
        }
        std::printf("n=%d E[l1^3]=%.10f E[l1l2l3]=%.10f E[l1^4]=%.10f E[l1^2l2^2]=%.10f\n",
                    n, m3, m111, m4, m22);
    }
    return 0;
}

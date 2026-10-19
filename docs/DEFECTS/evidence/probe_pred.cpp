// 临时探针：定位 SelfTest 的 7 处不匹配
#include "XF/Math/Predicate.h"
#include <cstdio>

using I128 = __int128;

static int ExactSign(int64_t r0x, int64_t r0y, int64_t r0z,
                     int64_t r1x, int64_t r1y, int64_t r1z,
                     int64_t r2x, int64_t r2y, int64_t r2z)
{
    const I128 m1 = static_cast<I128>(r0x) * (static_cast<I128>(r1y) * r2z - static_cast<I128>(r1z) * r2y);
    const I128 m2 = static_cast<I128>(r0y) * (static_cast<I128>(r1x) * r2z - static_cast<I128>(r1z) * r2x);
    const I128 m3 = static_cast<I128>(r0z) * (static_cast<I128>(r1x) * r2y - static_cast<I128>(r1y) * r2x);
    const I128 d = m1 - m2 + m3;
    return (d > 0) ? 1 : ((d < 0) ? -1 : 0);
}

int main()
{
    // 复制 SelfTest 的 RNG
    uint64_t s = static_cast<uint64_t>(20261012) * 6364136223846793005ULL + 1ULL;
    auto Next = [&s]() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ULL; };
    auto Range = [&](int64_t lo, int64_t hi) {
        return lo + static_cast<int64_t>((Next() >> 11) % static_cast<uint64_t>(hi - lo + 1));
    };

    // 用例 1（与实现同序，消耗相同 RNG 流）
    int bad1 = 0;
    for (int k = 0; k < 200; ++k) {
        const int64_t ax = Range(-1000, 1000), ay = Range(-1000, 1000);
        const int64_t bx = Range(-1000, 1000), by = Range(-1000, 1000);
        const double a[2] = {(double)ax, (double)ay};
        const double b[2] = {(double)bx, (double)by};
        const double c[2] = {2.0*(double)bx - (double)ax, 2.0*(double)by - (double)ay};
        int got = 1;
        XfPred_Orient2D(a, b, c, &got);
        if (got != 0) {
            if (bad1 < 5) std::printf("COLLINEAR MISMATCH k=%d a=(%ld,%ld) b=(%ld,%ld) got=%d\n",
                k, (long)ax,(long)ay,(long)bx,(long)by, got);
            ++bad1;
        }
    }
    std::printf("bad1(collinear)=%d\n", bad1);

    int bad2d = 0, bad3d = 0;
    for (int k = 0; k < 4000; ++k) {
        const int64_t ax = Range(-100, 100), ay = Range(-100, 100);
        const int64_t bx = Range(-100, 100), by = Range(-100, 100);
        const int64_t cx = Range(-100, 100), cy = Range(-100, 100);
        const int64_t dx = Range(-100, 100), dy = Range(-100, 100), dz = Range(-100, 100);

        const int64_t det2 = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        const int want2 = (det2 > 0) ? 1 : ((det2 < 0) ? -1 : 0);
        const double a2[2] = {(double)ax, (double)ay};
        const double b2[2] = {(double)bx, (double)by};
        const double c2[2] = {(double)cx, (double)cy};
        int got2 = 0;
        XfPred_Orient2D(a2, b2, c2, &got2);
        if (got2 != want2) {
            if (bad2d < 3) std::printf("2D MISMATCH k=%d a=(%ld,%ld) b=(%ld,%ld) c=(%ld,%ld) want=%d got=%d\n",
                k, (long)ax,(long)ay,(long)bx,(long)by,(long)cx,(long)cy, want2, got2);
            ++bad2d;
        }

        const int64_t bax = bx-ax, bay = by-ay, cax = cx-ax, cay = cy-ay, dax = dx-ax, day = dy-ay;
        const int want3 = ExactSign(bax, bay, 0, cax, cay, 0, dax, day, dz);
        const double a3[3] = {(double)ax, (double)ay, 0.0};
        const double b3[3] = {(double)bx, (double)by, 0.0};
        const double c3[3] = {(double)cx, (double)cy, 0.0};
        const double d3[3] = {(double)dx, (double)dy, (double)dz};
        int got3 = 0;
        XfPred_Orient3D(a3, b3, c3, d3, &got3);
        if (got3 != want3) {
            if (bad3d < 5) std::printf("3D MISMATCH k=%d a=(%ld,%ld,0) b=(%ld,%ld,0) c=(%ld,%ld,0) d=(%ld,%ld,%ld) want=%d got=%d\n",
                k, (long)ax,(long)ay,(long)bx,(long)by,(long)cx,(long)cy,(long)dx,(long)dy,(long)dz, want3, got3);
            ++bad3d;
        }
    }
    std::printf("bad2d=%d bad3d=%d\n", bad2d, bad3d);
    return 0;
}

// 取 XfPred_SelfTest 的真实 bad 数与 maxElen（诊断用，不入库）
#include "XF/Math/Predicate.h"
#include <cstdio>

int main()
{
    int32_t bad = -1;
    int32_t elen = -1;
    const XfStatus st = XfPred_SelfTest(20261012, &bad, &elen);
    std::printf("SelfTest(20261012) = %d, bad = %d, maxElen = %d\n",
                static_cast<int>(st), bad, elen);
    int32_t bad2 = -1;
    int32_t elen2 = -1;
    const XfStatus st2 = XfPred_SelfTest(777, &bad2, &elen2);
    std::printf("SelfTest(777)      = %d, bad = %d, maxElen = %d\n",
                static_cast<int>(st2), bad2, elen2);
    return 0;
}

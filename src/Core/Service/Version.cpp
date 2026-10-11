/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Version.cpp
 *  模块:   core（L0 底座） / version（版本与构建标识）
 *  职责:   版本三元组、ABI 版本与构建信息的唯一出口
 *          （`txt/XF/00_总纲与架构设计.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **版本宏以公共头为唯一事实源，构建信息以 CMake 注入为准，二者对账由
 *      测试强制**：`tests/Unit/TestCore.cpp` 的 `CaseVersionMatchesHeader`
 *      断言 `XF_VERSION_*` 宏 == 运行时查询值 == CMakeLists 的 `XF_VERSION_*`。
 *      头与实现各写一份版本号是经典漂移源（改了头忘了改实现，插件按错版本
 *      加载而不报错），而**编译期宏与运行期值对不上时无法自愈**，只能靠断言。
 *
 *      **构建信息里的时间戳可复现性开关**：默认**关闭**。把 `__DATE__`
 *      编进库会让同一份源码产生不同二进制，破坏"构建可复现"（`01 篇 §10`
 *      的供应链纪律）。需要时可开 `XF_BUILD_TIMESTAMP`。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h
 *  导出:   XfVersion_Ask、XfBuild_Ask、XfAbi_Version
 *  不变量: 运行时版本值恒等于 XF_VERSION_* 宏
 *  线程:   immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *============================================================================*/
#include "XF/XF.h"

#include <stdio.h>

#ifndef XF_BUILD_TYPE
#define XF_BUILD_TYPE "unknown"
#endif
#ifndef XF_BUILD_COMPILER
#define XF_BUILD_COMPILER "unknown"
#endif
#ifndef XF_BUILD_TIMESTAMP
#define XF_BUILD_TIMESTAMP ""   // 空串即"不嵌入时间戳"（可复现构建的默认）
#endif

extern "C" {

void XfVersion_Ask(int* major, int* minor, int* patch)
{
    if (major != nullptr) { *major = XF_VERSION_MAJOR; }
    if (minor != nullptr) { *minor = XF_VERSION_MINOR; }
    if (patch != nullptr) { *patch = XF_VERSION_PATCH; }
}

int32_t XfAbi_Version(void)
{
    return XF_ABI_VERSION;
}

/**
 * @brief 取构建标识文本（构型/编译器/时间戳）。[STABLE]
 * @return 静态字符串，恒非 NULL；XF_BUILD_TIMESTAMP 为空时省略时间戳字段。
 * @note 插件与归档在加载时用它与自身记录对账，版本错配时立即拒绝而非带病运行。
 */
const char* XfBuild_Ask(void)
{
    static char buf[160];
    if (XF_BUILD_TIMESTAMP[0] != '\0') {
        (void)snprintf(buf, sizeof(buf), "XF %d.%d.%d [%s %s %s]",
                       XF_VERSION_MAJOR, XF_VERSION_MINOR, XF_VERSION_PATCH,
                       XF_BUILD_TYPE, XF_BUILD_COMPILER, XF_BUILD_TIMESTAMP);
    } else {
        (void)snprintf(buf, sizeof(buf), "XF %d.%d.%d [%s %s]",
                       XF_VERSION_MAJOR, XF_VERSION_MINOR, XF_VERSION_PATCH,
                       XF_BUILD_TYPE, XF_BUILD_COMPILER);
    }
    return buf;
}

}  // extern "C"

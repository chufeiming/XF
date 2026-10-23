/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Gate/TestGateCounterexamples.cpp
 *  模块:   tests / gate（G12 门禁反例测试集）
 *  职责:   为 lint L001-L014 / depscan D001-D004 / plancheck P001-P006 /
 *          failmatrix F001-F003 的每一条规则各准备一条能触发它的反例 +
 *          一条不得误报的正例（`txt/XF/24_安全与健壮性设计.md §8.3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **为什么只有反例不够**：`24 篇 §8.3` 的纪律是"每条门禁规则都必须有一条能
 *      触发它的反例测试"。但 XF 自己踩过的坑是**反方向的**：盒式头规则曾因字段
 *      名比对忘了去冒号，一次产出 176 处假红（假红会让门禁被整体忽略）。故本套件
 *      对每条规则都断言两件事：
 *        ① **反例被抓到**（`catches`）——规则不是装饰；
 *        ② **正例零误报**（`clean`）——规则不是"永远红"。
 *      两者都要证，才能区分"判据正确"与"判据恒真/恒假"。
 *
 *      **沙箱为什么在 `${CMAKE_BINARY_DIR}` 而不是 `tests/` 下**：`lint.py` 的
 *      L005 对路径含 `/tests/` 的文件**整条豁免**（测试层允许异常）。若沙箱落在
 *      `tests/` 里，L005 的反例会因豁免而永远抓不到 ⇒ 一条"永远绿的规则"被登记
 *      为"已验证"。故沙箱必须在 `tests/` 之外，且本套件开篇断言沙箱路径不含
 *      `/tests/`——这条断言本身就是防假绿的。
 *
 *      **片段为什么是 `.in` 文件**：`tests/Gate/cases/` 下的 `.in` 片段**故意违规**。
 *      三个门禁脚本按 `.h/.cpp/.py` 过滤待扫文件，若片段直接叫 `.h`，仓库级门禁
 *      每次运行都会把它们当真代码扫进去 ⇒ 整仓假红。`.in` 不在任何过滤名单内，
 *      运行期由本文件复制成 `.h/.cpp` 送进沙箱。**片段是可评审的物料**，不是
 *      藏在 C++ 字符串里的魔数。
 *
 *      ⚠ **未实现规则不冒充已验证**：`lint.py` 的规则清单列了 L001-L014十四条，
 *        实际 `CHECKS` 只注册了其中七条；L006/L007 已显式移交 `plancheck` 的
 *        P003/P004（由那两个编号的反例覆盖），而 **L002 / L009 / L011 / L012 /
 *        L014 在任何工具里都没有实现**。按 `24 篇 §8.3`，它们的状态是"**未验证**"
 *        而非"通过"。本套件末尾如实打印这张表——把没做的说成做了，是 XF 明确
 *        反对的那类假绿。
 *------------------------------------------------------------------------------
 *  依赖:   tests/framework（断言）、tools/{lint,depscan,plancheck,failmatrix}.py（被调用）
 *  导出:   （无；测试目标只提供 main）
 *  不变量: ①沙箱路径不含 /tests/（否则 L005 豁免使反例失效）
 *          ②每条已实现规则的负例被捕获、正例零误报
 *          ③运行结束沙箱内不留残留文件
 *  线程:   non-thread-safe（串行；用例间零共享状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（裁定 D11）
 *      2026-10-20  rev2  接入 G14 失败矩阵对账门禁（`tools/failmatrix.py`）：
 *                        F001 悬空码的正反例；**真实**的
 *                        `include/XF/Core/Status.h` 进沙箱当登记表
 *      2026-10-24  rev3  **D004 判据修正**（队列项 `GATE-DEPSCAN-D004-FIX`）：
 *                        旧判据 `has_stub` 是**全仓 `any`** ⇒ 真树 36 个
 *                        `Stub.cpp` ⇒ 断言**恒真** ⇒ D004 无牙 ⇒ 而旧反例的
 *                        沙箱里**一个 `Stub.cpp` 都没有** ⇒ 阳性对照失真
 *                        ⇒ 新增「**他模块有桩仍判红**」阳性对照 +
 *                        「镜像目录桩 / 层内共享实现目录」两条阴性对照；
 *                        台账登记行同步更新
 *============================================================================*/
#include "Framework/Assert.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

// 由 tests/CMakeLists.txt 注入
#ifndef XF_GATE_PY
#error "XF_GATE_PY 未注入：测试目标必须由 tests/CMakeLists.txt 提供 Python 解释器"
#endif
#ifndef XF_GATE_TOOLS
#error "XF_GATE_TOOLS 未注入：测试目标必须由 tests/CMakeLists.txt 提供 tools/ 路径"
#endif
#ifndef XF_GATE_SANDBOX
#error "XF_GATE_SANDBOX 未注入：测试目标必须由 tests/CMakeLists.txt 提供沙箱根"
#endif
#ifndef XF_GATE_CASES
#error "XF_GATE_CASES 未注入：测试目标必须由 tests/CMakeLists.txt 提供片段目录"
#endif

namespace {

constexpr std::size_t kMaxOut = 262144;   ///< 门禁输出缓冲（够用且不动态分配）

/// 一条片段的落点：源片段 → 沙箱内的相对路径
struct Placement {
    const char* fragment;
    const char* relPath;
};

std::string Join(const std::string& a, const std::string& b)
{
    return a + "/" + b;
}

/// 仓库根：由 CMake 注入的 `tools/` 路径取**父目录**（`${CMAKE_SOURCE_DIR}/tools`
/// ⇒ 父目录 = 仓库根）。⚠ 刻意**不**新增编译宏 ⇒ CMake 接线面保持最小。
std::string RepoRoot()
{
    const std::string tools(XF_GATE_TOOLS);
    const std::size_t pos = tools.find_last_of("/\\");
    return (pos == std::string::npos) ? std::string(".") : tools.substr(0, pos);
}

bool WriteText(const std::string& path, const std::string& text)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (f == nullptr) {
        return false;
    }
    const bool ok = (text.empty() ||
                     std::fwrite(text.data(), 1, text.size(), f) == text.size());
    std::fclose(f);
    return ok;
}

std::string ReadText(const std::string& path)
{
    std::string out;
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        return out;
    }
    char buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        out.append(buf, n);
        if (out.size() >= kMaxOut) {
            break;
        }
    }
    std::fclose(f);
    return out;
}

/// 把 `cases/<fragment>` 复制到 `<sandbox>/<relPath>`
bool Materialise(const Placement& p)
{
    const std::string src = Join(XF_GATE_CASES, p.fragment);
    const std::string text = ReadText(src);
    if (text.empty()) {
        std::printf("       [materialise] 片段读不到或为空：%s\n", src.c_str());
        return false;
    }
    const std::string dst = Join(XF_GATE_SANDBOX, p.relPath);
    if (!WriteText(dst, text)) {
        std::printf("       [materialise] 写入失败：%s\n", dst.c_str());
        return false;
    }
    return true;
}

void CleanUp(const Placement* files, int count)
{
    for (int i = 0; i < count; ++i) {
        std::remove(Join(XF_GATE_SANDBOX, files[i].relPath).c_str());
    }
}

/// 把**仓库内**的文件复制到沙箱（`Materialise` 只认 `cases/` 目录下的片段）。
///
/// ⚠ G14 的正反例必须用**真实**的 `include/XF/Core/Status.h` 当登记表 ⇒
///   "正例的码都在 Status.h 里存在"这句话才对得上**真实**登记表；用自造的
///   登记表证明不了任何事（那是自证）。
bool MaterialiseRepoFile(const char* repoRel, const char* sandboxRel)
{
    const std::string src = Join(RepoRoot(), repoRel);
    const std::string text = ReadText(src);
    if (text.empty()) {
        std::printf("       [materialise] 仓库文件读不到或为空：%s\n", src.c_str());
        return false;
    }
    const std::string dst = Join(XF_GATE_SANDBOX, sandboxRel);
    if (!WriteText(dst, text)) {
        std::printf("       [materialise] 写入失败：%s\n", dst.c_str());
        return false;
    }
    return true;
}

/// 跑一个门禁脚本，返回其 stdout+stderr。
///
/// ⚠ **显式豁免开关**（`GATE-PREMISE-SANDBOX-FLAG`）：反例沙箱是**故意构造
///   的单层小树**（每个沙箱只有一两个片段文件）⇒ 门禁的「判据前提路径缺失
///   ⇒ 显式判红」守卫会在沙箱上报「前提缺失 N 处」并令退出码由 0 变 1。
///   ⇒ 沙箱场景**必须显式**带上 `--allow-missing-premise`（豁免必须显式）。
///   ⚠ 该开关**只**放宽「前提缺失」这一条判据 ⇒ **真实违规仍照常判红**。
///   ⚠ **逐调用点声明**：`allowMissingPremise` 由每个调用点显式给出 ⇒
///     只有支持该开关的门禁（lint / plancheck）才带；depscan / failmatrix
///     **不带**（不给他们塞不认识的参数）。
///
/// ⚠ 退出码**不作判据**：本套件验的是"门禁报不报这条规则"，不是"脚本返不返非零"
///   （判退出码会把"因为别的原因非零"混进来）。报告里另行打印供人工核对。
std::string RunGate(const char* tool, const char* caseRoot,
                    bool allowMissingPremise)
{
    const std::string root = Join(XF_GATE_SANDBOX, caseRoot);
    const std::string script = Join(XF_GATE_TOOLS, std::string(tool) + ".py");
    const std::string outFile = Join(root, "__gate_out.txt");
    std::string cmd = std::string("'") + XF_GATE_PY + "' '" + script +
                      "' --root '" + root + "'";
    if (allowMissingPremise) {
        cmd += " --allow-missing-premise";   // ⚠ 显式豁免（逐调用点声明）
    }
    cmd += " > '" + outFile + "' 2>&1";
    const int rc = std::system(cmd.c_str());
    std::printf("       [gate] %-9s %-28s exit=%d\n", tool, caseRoot, rc);
    const std::string text = ReadText(outFile);
    std::remove(outFile.c_str());   // 沙箱不留残留：违规片段若被遗留，
                                    // 会污染**下一次**门禁运行的结果
    return text;
}

bool Contains(const std::string& hay, const std::string& needle)
{
    return hay.find(needle) != std::string::npos;
}

/// 门禁输出中是否出现某条规则。
///
/// ⚠ 用**带边界**的匹配：`"L01"` 会命中 `L010`，故 lint 走 `"[L001]"` 的方括号
///   形态；depscan/plancheck 的形态是 `规则码 + 空格`，带上尾随空格即足够
///   ——`"L001 "` 不会命中 `"L010 "`。
///   ⚠ 另注：三个脚本的输出行都以**两个空格**缩进（`print(f"  {x}")`），
///   故不能按行首匹配——第一版写成 `"\n" + rule`，导致全部 plancheck/depscan
///   的反例都被判成"没抓到"，而门禁其实已经报了。
bool HasFinding(const std::string& out, const char* tool, const char* rule)
{
    if (std::strcmp(tool, "lint") == 0 || std::strcmp(tool, "failmatrix") == 0) {
        // lint 与 failmatrix 的发现行形态是 `路径:行: [规则码] 正文` ⇒ 方括号
        // 形态天然带边界（`[F001]` 不会命中 `[F0010]`）。
        return Contains(out, std::string("[") + rule + "]");
    }
    return Contains(out, std::string(rule) + " ");
}

/// 门禁是否**零发现**（输出含 "发现 0 处"）——正例的最强判据。
bool IsClean(const std::string& out)
{
    return Contains(out, "发现 0 处");
}

void Report(const char* tool, const char* rule, const char* caseRoot,
            const std::string& out)
{
    if (IsClean(out)) {
        return;
    }
    std::printf("       ---- %s / %s (%s) ----\n", tool, rule, caseRoot);
    std::printf("       %s", out.c_str());
}

/// ⚠ **沙箱门禁是否带「前提缺失豁免」开关**（`GATE-PREMISE-SANDBOX-FLAG`）。
///   ⚠ **逐调用点声明** ⇒ 改法在代码里**可见、可审计**（豁免必须显式）。
///   · `kPremiseExempt`：给**支持**该开关的门禁（lint / plancheck）⇒ 沙箱是
///     故意构造的单层小树 ⇒ 前提必然缺失 ⇒ 必须显式豁免，否则退出码被前提
///     守卫染成 1（外部调用者若拿退出码当判据 ⇒ 被绊住）。
///   · `kPremiseStrict`：给**不支持**该开关的门禁（depscan / failmatrix）
///     ⇒ 不带（不给他们塞不认识的参数）。
constexpr bool kPremiseExempt = true;
constexpr bool kPremiseStrict = false;

/// 一条规则的完整反例+正例判定。
///
/// `expectClean` 区分两种正例：
///   true  —— 该片段完全合规，断言门禁**零发现**（最强的不误报证据）；
///   false —— 该片段在本规则上合规但会触发**别的**规则（如 20 个文件触发
///            D003），此时只断言本规则**不出现**。
void JudgeRule(const char* tag, const char* tool, const char* rule,
               const char* negRoot, const Placement* neg, int negCount,
               const char* posRoot, const Placement* pos, int posCount,
               bool expectClean, bool allowMissingPremise)
{
    // ── 反例：必须被抓到 ────────────────────────────────────────────────
    bool placed = true;
    for (int i = 0; i < negCount; ++i) {
        placed = Materialise(neg[i]) && placed;
    }
    XF_ASSERT_TRUE(placed);
    const std::string negOut = RunGate(tool, negRoot, allowMissingPremise);
    CleanUp(neg, negCount);
    const bool caught = HasFinding(negOut, tool, rule);
    if (!caught) {
        Report(tool, rule, negRoot, negOut);
    }
    XF_ASSERT_TRUE(caught);

    // ── 正例：不得误报 ──────────────────────────────────────────────────
    placed = true;
    for (int i = 0; i < posCount; ++i) {
        placed = Materialise(pos[i]) && placed;
    }
    XF_ASSERT_TRUE(placed);
    const std::string posOut = RunGate(tool, posRoot, allowMissingPremise);
    CleanUp(pos, posCount);
    const bool falseRed = HasFinding(posOut, tool, rule);
    if (falseRed || (expectClean && !IsClean(posOut))) {
        Report(tool, rule, posRoot, posOut);
    }
    XF_ASSERT_FALSE(falseRed);
    if (expectClean) {
        XF_ASSERT_TRUE(IsClean(posOut));
    }
    std::printf("       %-6s %-9s %-6s 反例=捕获 正例=%s\n", tag, tool, rule,
                IsClean(posOut) ? "零发现" : "本规则未出现");
}

// ═══════════════════════════════════════════════════════════════════════
// G3 lint（L001-L014）
// ═══════════════════════════════════════════════════════════════════════
void CaseLint()
{
    const Placement n1[] = { { "L001_neg.h.in", "lint/L001_neg/src/L001_neg.h" } };
    const Placement p1[] = { { "L001_pos.h.in", "lint/L001_pos/src/L001_pos.h" } };
    JudgeRule("L001", "lint", "L001", "lint/L001_neg", n1, 1,
              "lint/L001_pos", p1, 1, true, kPremiseExempt);

    // L001 的「层内私有头」分支（G9-SEAM）：裸文件名的层内私有头放行，判据是
    // **两条并列的充要条件**——① 引用者在 `src/` 下；② 该 basename 在 `src/`
    // 下**确实存在**。本用例对**第②条**取反：反例 include 了一个 `src/` 下
    // 不存在的 `NoSuchInternal.h`（若规则退化成"任何裸文件名都允许"，它就抓
    // 不到 ⇒ 假绿）；正例 include 的 `LinalgInternal.h` 在同沙箱的 `src/` 下
    // **确实存在**（由第二个片段提供）⇒ 必须零发现。
    {
        const Placement n[] = {
            { "L001_priv_neg.cpp.in", "lint/L001_priv_neg/src/L001_priv_neg.cpp" } };
        const Placement p[] = {
            { "L001_priv_pos.cpp.in", "lint/L001_priv_pos/src/L001_priv_pos.cpp" },
            { "L001_priv_pos.h.in", "lint/L001_priv_pos/src/LinalgInternal.h" } };
        JudgeRule("L001p", "lint", "L001", "lint/L001_priv_neg", n, 1,
                  "lint/L001_priv_pos", p, 2, true, kPremiseExempt);
    }

    const Placement n2[] = { { "L003_neg.h.in", "lint/L003_neg/src/L003_neg.h" } };
    const Placement p2[] = { { "L003_pos.h.in", "lint/L003_pos/src/L003_pos.h" } };
    JudgeRule("L003", "lint", "L003", "lint/L003_neg", n2, 1,
              "lint/L003_pos", p2, 1, true, kPremiseExempt);

    const Placement n3[] = { { "L004_neg.h.in", "lint/L004_neg/src/L004_neg.h" } };
    const Placement p3[] = { { "L004_pos.h.in", "lint/L004_pos/src/L004_pos.h" },
                             // L004 的豁免正例：**Python 脚本**不得被 C/C++ 的裸分配规则判红
                             // （L004 与 L005 同款只对 .h/.cpp 生效；2026-10-20 实测踩到）
                             { "L004_py_ok.py.in", "lint/L004_pos/src/L004_py_ok.py" } };
    JudgeRule("L004", "lint", "L004", "lint/L004_neg", n3, 1,
              "lint/L004_pos", p3, 2, true, kPremiseExempt);

    const Placement n4[] = {
        { "L005_neg.cpp.in", "lint/L005_neg/src/L005_neg.cpp" } };
    const Placement p4[] = {
        { "L005_pos.cpp.in", "lint/L005_pos/src/L005_pos.cpp" } };
    JudgeRule("L005", "lint", "L005", "lint/L005_neg", n4, 1,
              "lint/L005_pos", p4, 1, true, kPremiseExempt);

    // L005 的第二个正例：宿主边界的豁免标记必须被认出来（否则边界全被误判红）
    {
        const Placement ex[] = {
            { "L005_exempt.cpp.in", "lint/L005_exempt/src/L005_exempt.cpp" } };
        XF_ASSERT_TRUE(Materialise(ex[0]));
        const std::string out = RunGate("lint", "lint/L005_exempt", kPremiseExempt);
        CleanUp(ex, 1);
        if (!IsClean(out)) {
            Report("lint", "L005", "lint/L005_exempt", out);
        }
        XF_ASSERT_TRUE(IsClean(out));
        std::printf("       L005   lint     豁免   XF_BOUNDARY_CATCH 被认出来\n");
    }

    const Placement n5[] = { { "L008_neg.cpp.in", "lint/L008_neg/src/L008_neg.cpp" } };
    const Placement p5[] = { { "L008_pos.cpp.in", "lint/L008_pos/src/L008_pos.cpp" } };
    JudgeRule("L008", "lint", "L008", "lint/L008_neg", n5, 1,
              "lint/L008_pos", p5, 1, true, kPremiseExempt);

    // L010 只对 include/XF 下的公共头生效，故片段必须落在沙箱的 include/XF
    const Placement n6[] = {
        { "L010_neg.h.in", "lint/L010_neg/include/XF/L010_neg.h" } };
    const Placement p6[] = {
        { "L010_pos.h.in", "lint/L010_pos/include/XF/L010_pos.h" } };
    JudgeRule("L010", "lint", "L010", "lint/L010_neg", n6, 1,
              "lint/L010_pos", p6, 1, true, kPremiseExempt);

    // L013 对 include/ 豁免，故反例必须落在 src/ 下
    const Placement n7[] = {
        { "L013_neg.h.in", "lint/L013_neg/src/Math/L013_neg.h" } };
    const Placement p7[] = {
        { "L013_pos.h.in", "lint/L013_pos/src/Math/L013_pos.h" } };
    JudgeRule("L013", "lint", "L013", "lint/L013_neg", n7, 1,
              "lint/L013_pos", p7, 1, true, kPremiseExempt);
}

/// ⚠ **运行期建目录**（D004 的镜像目录需要 `src/<Layer>/<Stem>/` 这类子目录，
///   而沙箱骨架里没有——骨架只在配置期建 `depscan/D004_*/src/Math` 一层）。
///   既有约定「测试运行期只写/删文件，不建目录」（`tests/CMakeLists.txt`）的理由是
///   **可移植性**：`file(MAKE_DIRECTORY)` 可移植，而运行期建目录在 Windows 上需要
///   非标准头，且 lint 的 L001 白名单并不放行它们。
///   ⇒ 本套件**已经**依赖一个 Python 解释器（`XF_GATE_PY`，用于调门禁脚本）
///   ⇒ ⇒ 用它建目录：**零新增依赖、跨平台、不碰任何头文件**（⇒ L001 无关）
///   ⇒ ⇒ 既有约定的前提（可移植性）已被满足，故此处不构成违反。
///   ⚠ 路径**用双引号**包裹（POSIX 的 `sh` 与 Windows 的 `cmd` 都认双引号；
///     单引号在 `cmd` 下不是引号 ⇒ 路径会被原样带进 `argv`）。
bool EnsureParentDir(const char* sandboxRelFile)
{
    const std::string rel(sandboxRelFile);
    const std::size_t pos = rel.find_last_of('/');
    if (pos == std::string::npos) {
        return false;
    }
    const std::string path = Join(XF_GATE_SANDBOX, rel.substr(0, pos));
    const std::string cmd = std::string("\"") + XF_GATE_PY +
                            "\" -c \"import os,sys;os.makedirs(sys.argv[1],exist_ok=True)\" \"" +
                            path + "\"";
    const int rc = std::system(cmd.c_str());
    return rc == 0;
}

// ═══════════════════════════════════════════════════════════════════════
// G4 depscan（D001-D004）
// ═══════════════════════════════════════════════════════════════════════
void CaseDepscan()
{
    {
        const Placement n[] = {
            { "D001_neg.h.in", "depscan/D001_neg/src/Math/D001_neg.h" } };
        const Placement p[] = {
            { "D001_pos.h.in", "depscan/D001_pos/src/Math/D001_pos.h" } };
        JudgeRule("D001", "depscan", "D001", "depscan/D001_neg", n, 1,
                  "depscan/D001_pos", p, 1, true, kPremiseStrict);
    }

    // ── D002 / D003：目录扇出。阈值来自 depscan.py 的 FANOUT_SOFT=12 / HARD=20。
    //   文件按数量生成（不放 34 个片段文件进仓库——那是噪音），但**阈值取自
    //   脚本常量**而非重抄一遍：越界一侧多一个、界内一侧刚好在阈上。
    {
        // D002 反例：21 个（> HARD 20）；正例：20 个——20 > SOFT 12 故 D003 合法触发，
        // 因此这一条只断言「D002 不出现」，不断言零发现。
        bool ok = true;
        for (int i = 0; i < 21; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D002_neg/src/Linalg/F%02d.h", i);
            ok = WriteText(Join(XF_GATE_SANDBOX, name), "/* filler */\n") && ok;
        }
        XF_ASSERT_TRUE(ok);
        const std::string outNeg = RunGate("depscan", "depscan/D002_neg", kPremiseStrict);
        const bool caught = HasFinding(outNeg, "depscan", "D002");
        if (!caught) {
            Report("depscan", "D002", "depscan/D002_neg", outNeg);
        }
        XF_ASSERT_TRUE(caught);
        for (int i = 0; i < 21; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D002_neg/src/Linalg/F%02d.h", i);
            std::remove(Join(XF_GATE_SANDBOX, name).c_str());
        }
        for (int i = 0; i < 20; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D002_pos/src/Linalg/F%02d.h", i);
            ok = WriteText(Join(XF_GATE_SANDBOX, name), "/* filler */\n") && ok;
        }
        XF_ASSERT_TRUE(ok);
        const std::string outPos = RunGate("depscan", "depscan/D002_pos", kPremiseStrict);
        const bool falseRed = HasFinding(outPos, "depscan", "D002");
        if (falseRed) {
            Report("depscan", "D002", "depscan/D002_pos", outPos);
        }
        XF_ASSERT_FALSE(falseRed);
        for (int i = 0; i < 20; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D002_pos/src/Linalg/F%02d.h", i);
            std::remove(Join(XF_GATE_SANDBOX, name).c_str());
        }
        std::printf("       D002   depscan D002   反例(21文件)=捕获 正例(20文件)=未误报\n");
    }
    {
        // D003 反例：13 个（> SOFT 12）；正例：12 个（刚好在阈内）⇒ 可断言零发现
        bool ok = true;
        for (int i = 0; i < 13; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D003_neg/src/Linalg/F%02d.h", i);
            ok = WriteText(Join(XF_GATE_SANDBOX, name), "/* filler */\n") && ok;
        }
        XF_ASSERT_TRUE(ok);
        const std::string outNeg = RunGate("depscan", "depscan/D003_neg", kPremiseStrict);
        const bool caught = HasFinding(outNeg, "depscan", "D003");
        if (!caught) {
            Report("depscan", "D003", "depscan/D003_neg", outNeg);
        }
        XF_ASSERT_TRUE(caught);
        for (int i = 0; i < 13; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D003_neg/src/Linalg/F%02d.h", i);
            std::remove(Join(XF_GATE_SANDBOX, name).c_str());
        }
        for (int i = 0; i < 12; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D003_pos/src/Linalg/F%02d.h", i);
            ok = WriteText(Join(XF_GATE_SANDBOX, name), "/* filler */\n") && ok;
        }
        XF_ASSERT_TRUE(ok);
        const std::string outPos = RunGate("depscan", "depscan/D003_pos", kPremiseStrict);
        const bool falseRed = HasFinding(outPos, "depscan", "D003");
        if (falseRed || !IsClean(outPos)) {
            Report("depscan", "D003", "depscan/D003_pos", outPos);
        }
        XF_ASSERT_FALSE(falseRed);
        XF_ASSERT_TRUE(IsClean(outPos));
        for (int i = 0; i < 12; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "depscan/D003_pos/src/Linalg/F%02d.h", i);
            std::remove(Join(XF_GATE_SANDBOX, name).c_str());
        }
        std::printf("       D003   depscan D003   反例(13文件)=捕获 正例(12文件)=零发现\n");
    }
    {
        const Placement n[] = {
            { "D004_neg.h.in", "depscan/D004_neg/include/XF/Math/Ghost.h" },
            { "D004_neg_impl.cpp.in", "depscan/D004_neg/src/Math/Impl.cpp" } };
        const Placement p[] = {
            { "D004_pos.h.in", "depscan/D004_pos/include/XF/Math/Real.h" },
            { "D004_pos_impl.cpp.in", "depscan/D004_pos/src/Math/Real.cpp" } };
        JudgeRule("D004", "depscan", "D004", "depscan/D004_neg", n, 2,
                  "depscan/D004_pos", p, 2, true, kPremiseStrict);
    }

    // ── D004 判据修正（2026-10-24 · 队列项 `GATE-DEPSCAN-D004-FIX`）────────
    //   ⚠ **旧判据在真树上恒不触发**：`has_stub = any("stub" in 全仓 .cpp 文件名)`
    //     是**全仓口径** ⇒ 真树 36 个 `Stub.cpp` ⇒ 断言**恒为真** ⇒ D004 无牙
    //     ⇒ 而它上面的反例跑在 `depscan/D004_neg` 沙箱里、**该沙箱一个
    //     `Stub.cpp` 都没有** ⇒ **阳性对照失真**（它只证明了"没有桩时能红"，
    //     没证明"有桩时也能红"——而真树里桩到处都是）。
    //   ⇒ 新判据（对着 D004 的**原始意图**：公共头 ↔ src 模块镜像）：
    //     ① 主体 = **声明了公共入口**的头（纯类型头无链接期风险 ⇒ 不误报）；
    //     ② `has_impl` = 本层内有镜像模块 `src/<Layer>/<Stem>/` 的非桩 `.cpp`，
    //        **或**同层有**逐字同名**的 `<Stem>.cpp`；
    //     ③ `has_stub` = **只有**本头自己的镜像桩 `src/<Layer>/<Stem>/Stub.cpp`。
    //   ⇒ 下面三例把「有牙」与「不误报」都钉死：
    {
        // ① **阳性对照**：幽灵公共头（声明了入口，镜像模块既无实现也无桩）
        //    ⇒ 同层**另一个模块**的 `Stub.cpp` **必须在场**（复现真树条件：
        //    真树里 `src/<Layer>/<Module>/Stub.cpp` 到处都是）
        //    ⇒ ★ **旧判据在此必然失手**（全仓 `any` 被那个桩顶掉 ⇒ 不判红）
        //    ⇒ 这才是"真树条件下复现"的含义。
        const char* ghostH = "depscan/D004_stub_neg/include/XF/Math/Ghost.h";
        const char* otherStub = "depscan/D004_stub_neg/src/Math/Other/Stub.cpp";
        const char* otherImpl = "depscan/D004_stub_neg/src/Math/Other/Other.cpp";
        XF_ASSERT_TRUE(EnsureParentDir(ghostH));
        XF_ASSERT_TRUE(EnsureParentDir(otherStub));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, ghostH),
            "/* D004 阳性对照：声明了公共入口，但镜像模块 src/Math/Ghost/ 无实现无桩 */\n"
            "int XfGate_Ghost_Ask(int n);\n"));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, otherStub),
            "/* 别的模块的桩：旧判据（全仓 any）会被它顶掉 ⇒ 旧判据在此必失手 */\n"
            "int XfGate_Other_Stub(void) { return 0; }\n"));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, otherImpl),
            "/* 同层另一个模块的实现 */\n"
            "int XfGate_Other_Impl(void) { return 0; }\n"));
        const std::string negOut = RunGate("depscan", "depscan/D004_stub_neg", kPremiseStrict);
        const bool caught = HasFinding(negOut, "depscan", "D004");
        if (!caught) {
            Report("depscan", "D004", "depscan/D004_stub_neg", negOut);
        }
        XF_ASSERT_TRUE(caught);
        std::remove(Join(XF_GATE_SANDBOX, ghostH).c_str());
        std::remove(Join(XF_GATE_SANDBOX, otherStub).c_str());
        std::remove(Join(XF_GATE_SANDBOX, otherImpl).c_str());
        std::printf("       D004s  depscan D004   阳性对照(他模块有桩仍判红)=捕获\n");
    }
    {
        // ② **阴性对照**：镜像目录里的桩（`src/<Layer>/<Stem>/Stub.cpp`）必须算数
        //    ③ **阴性对照**：层内共享实现目录（`src/Core/Service/Diag.cpp` 这类
        //       「实现目录名 ≠ 头名」的既有形态，见 `02 篇 §6`）必须算数
        //    ⇒ 两条都不得误报 ⇒ 断言**整棵沙箱零发现**（最强的不误报证据）。
        const char* stubbedH = "depscan/D004_stub_pos/include/XF/Math/Stubbed.h";
        const char* stubbedStub = "depscan/D004_stub_pos/src/Math/Stubbed/Stub.cpp";
        const char* svcH = "depscan/D004_stub_pos/include/XF/Core/Diag.h";
        const char* svcImpl = "depscan/D004_stub_pos/src/Core/Service/Diag.cpp";
        XF_ASSERT_TRUE(EnsureParentDir(stubbedH));
        XF_ASSERT_TRUE(EnsureParentDir(stubbedStub));
        XF_ASSERT_TRUE(EnsureParentDir(svcH));
        XF_ASSERT_TRUE(EnsureParentDir(svcImpl));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, stubbedH),
            "/* D004 阴性对照：镜像模块 src/Math/Stubbed/ 里只有桩 ⇒ 不得误报 */\n"
            "int XfGate_Stubbed_Ask(int n);\n"));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, stubbedStub),
            "/* 本头自己的镜像桩 ⇒ 算实现 ⇒ 不得误报 */\n"
            "int XfGate_Stubbed_Ask(int n) { return n; }\n"));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, svcH),
            "/* D004 阴性对照：层内共享实现目录形态（src/Core/Service/）⇒ 不得误报 */\n"
            "int XfGate_Diag_Ask(int n);\n"));
        XF_ASSERT_TRUE(WriteText(Join(XF_GATE_SANDBOX, svcImpl),
            "/* 实现目录名 ≠ 头名（既有形态：02 篇 §6 的 src/Core/Service/）*/\n"
            "int XfGate_Diag_Ask(int n) { return n; }\n"));
        const std::string posOut = RunGate("depscan", "depscan/D004_stub_pos", kPremiseStrict);
        const bool falseRed = HasFinding(posOut, "depscan", "D004");
        if (falseRed || !IsClean(posOut)) {
            Report("depscan", "D004", "depscan/D004_stub_pos", posOut);
        }
        XF_ASSERT_FALSE(falseRed);
        XF_ASSERT_TRUE(IsClean(posOut));
        std::remove(Join(XF_GATE_SANDBOX, stubbedH).c_str());
        std::remove(Join(XF_GATE_SANDBOX, stubbedStub).c_str());
        std::remove(Join(XF_GATE_SANDBOX, svcH).c_str());
        std::remove(Join(XF_GATE_SANDBOX, svcImpl).c_str());
        std::printf("       D004s  depscan D004   阴性对照(镜像桩/共享实现目录)=零发现\n");
    }
}

// ═══════════════════════════════════════════════════════════════════════
// G4 plancheck（P001-P006）
// ═══════════════════════════════════════════════════════════════════════
void CasePlancheck()
{
    const Placement p1n[] = { { "P001_neg.cpp.in", "plancheck/P001_neg/src/P001_neg.cpp" } };
    const Placement p1p[] = { { "P001_pos.cpp.in", "plancheck/P001_pos/src/P001_pos.cpp" } };
    JudgeRule("P001", "plancheck", "P001", "plancheck/P001_neg", p1n, 1,
              "plancheck/P001_pos", p1p, 1, true, kPremiseExempt);

    const Placement p2n[] = { { "P002_neg.cpp.in", "plancheck/P002_neg/src/P002_neg.cpp" } };
    const Placement p2p[] = { { "P002_pos.cpp.in", "plancheck/P002_pos/src/P002_pos.cpp" } };
    JudgeRule("P002", "plancheck", "P002", "plancheck/P002_neg", p2n, 1,
              "plancheck/P002_pos", p2p, 1, true, kPremiseExempt);

    // P003 守卫：三个分支各有反例——私有头缺守卫 / 公共头未按路径派生 /
    // 公共头形态互斥。私有头的正例也要（否则只证了"会红"）。
    {
        const Placement n[] = {
            { "P003_priv_neg.h.in", "plancheck/P003_priv_neg/src/Math/NoGuard.h" } };
        const Placement p[] = {
            { "P003_priv_pos.h.in", "plancheck/P003_priv_pos/src/Math/WithGuard.h" } };
        JudgeRule("P003", "plancheck", "P003", "plancheck/P003_priv_neg", n, 1,
                  "plancheck/P003_priv_pos", p, 1, true, kPremiseExempt);
    }
    {
        // ⚠ 公共头的守卫名由**沙箱内文件的相对路径**派生：
        //   include/XF/Math/Thing.h ⇒ XF_MATH_THING_H
        const Placement n[] = {
            { "P003_pub_neg.h.in", "plancheck/P003_pub_neg/include/XF/Math/Thing.h" } };
        const Placement p[] = {
            { "P003_pub_pos.h.in", "plancheck/P003_pub_pos/include/XF/Math/Thing.h" } };
        JudgeRule("P003", "plancheck", "P003", "plancheck/P003_pub_neg", n, 1,
                  "plancheck/P003_pub_pos", p, 1, true, kPremiseExempt);
    }

    const Placement p4n[] = { { "P004_neg.cpp.in", "plancheck/P004_neg/src/P004_neg.cpp" } };
    const Placement p4p[] = { { "P004_pos.cpp.in", "plancheck/P004_pos/src/P004_pos.cpp" } };
    JudgeRule("P004", "plancheck", "P004", "plancheck/P004_neg", p4n, 1,
              "plancheck/P004_pos", p4p, 1, true, kPremiseExempt);

    const Placement p5n[] = { { "P005_neg.h.in", "plancheck/P005_neg/src/P005_neg.h" } };
    const Placement p5p[] = { { "P005_pos.h.in", "plancheck/P005_pos/src/P005_pos.h" } };
    JudgeRule("P005", "plancheck", "P005", "plancheck/P005_neg", p5n, 1,
              "plancheck/P005_pos", p5p, 1, true, kPremiseExempt);

    const Placement p6n[] = { { "P006_neg.h.in", "plancheck/P006_neg/src/P006_neg.h" } };
    const Placement p6p[] = { { "P006_pos.h.in", "plancheck/P006_pos/src/P006_pos.h" } };
    JudgeRule("P006", "plancheck", "P006", "plancheck/P006_neg", p6n, 1,
              "plancheck/P006_pos", p6p, 1, true, kPremiseExempt);
}

// ═══════════════════════════════════════════════════════════════════════
// G14 failmatrix（失败矩阵 ↔ 状态码表双向对账）
// ═══════════════════════════════════════════════════════════════════════
void CaseFailmatrix()
{
    // ⚠ **沙箱必须落在 `${CMAKE_BINARY_DIR}`**（不得在 `tests/` 下）：
    //   `lint.py` 的 L005 对路径含 `/tests/` 的文件**整条豁免** ⇒ 沙箱若在
    //   `tests/` 下，反例会因豁免而**永远抓不到** ⇒ 一条「永远绿的规则」被
    //   登记成「已验证」（本项目记录过的事故形态）。`Preflight()` 已有断言。
    //
    // **登记表用真实的 `include/XF/Core/Status.h`**：正例要证明的是"这些码在
    // **真实**状态码登记表里存在" ⇒ 自造的登记表证明不了任何事（自证）。
    const char* statusRel = "include/XF/Core/Status.h";
    const Placement ok[] = {
        { "FAILMATRIX_ok.h.in",
          "failmatrix/FAILMATRIX_ok/include/XF/Linalg/FAILMATRIX_ok.h" } };
    const Placement bad[] = {
        { "FAILMATRIX_bad.h.in",
          "failmatrix/FAILMATRIX_bad/include/XF/Linalg/FAILMATRIX_bad.h" } };
    const char* okStatus = "failmatrix/FAILMATRIX_ok/include/XF/Core/Status.h";
    const char* badStatus = "failmatrix/FAILMATRIX_bad/include/XF/Core/Status.h";

    // ── 反例：悬空码必须被抓到（F001）────────────────────────────────────
    XF_ASSERT_TRUE(Materialise(bad[0]));
    XF_ASSERT_TRUE(MaterialiseRepoFile(statusRel, badStatus));
    const std::string negOut = RunGate("failmatrix", "failmatrix/FAILMATRIX_bad", kPremiseStrict);
    CleanUp(bad, 1);
    std::remove(Join(XF_GATE_SANDBOX, badStatus).c_str());
    const bool caught = HasFinding(negOut, "failmatrix", "F001");
    if (!caught) {
        Report("failmatrix", "F001", "failmatrix/FAILMATRIX_bad", negOut);
    }
    XF_ASSERT_TRUE(caught);

    // ── 正例：不得误报（三条判红规则都不得出现）─────────────────────────
    XF_ASSERT_TRUE(Materialise(ok[0]));
    XF_ASSERT_TRUE(MaterialiseRepoFile(statusRel, okStatus));
    const std::string posOut = RunGate("failmatrix", "failmatrix/FAILMATRIX_ok", kPremiseStrict);
    CleanUp(ok, 1);
    std::remove(Join(XF_GATE_SANDBOX, okStatus).c_str());
    bool falseRed = false;
    const char* rules[] = { "F001", "F002", "F003" };
    for (const char* rule : rules) {
        if (HasFinding(posOut, "failmatrix", rule)) {
            falseRed = true;
        }
    }
    if (falseRed) {
        Report("failmatrix", "F001", "failmatrix/FAILMATRIX_ok", posOut);
    }
    XF_ASSERT_FALSE(falseRed);
    std::printf("       FAILMATRIX failmatrix F001   反例(悬空码)=捕获 正例=零违规\n");
}

// ═══════════════════════════════════════════════════════════════════════
// 规则覆盖台账：没做的必须说成"未验证"，不得混进"通过"
// ═══════════════════════════════════════════════════════════════════════
struct RuleRow {
    const char* tool;
    const char* rule;
    const char* status;   ///< 已验证 / 未实现 / 已移交
    const char* note;
};

void ReportCoverage()
{
    const RuleRow rows[] = {
        { "lint", "L001", "已验证", "反例=未白名单 include + 私有头不存在；正例=零发现" },
        { "lint", "L002", "未实现", "命名规范：lint.py 无实现，无反例可写" },
        { "lint", "L003", "已验证", "反例=131 列；正例=零发现" },
        { "lint", "L004", "已验证", "反例=裸 new/delete；正例=零发现" },
        { "lint", "L005", "已验证", "反例=try/catch；正例=词边界+豁免标记" },
        { "plancheck", "L006", "已移交", "守卫形态/派生 ⇒ 由 P003 覆盖" },
        { "plancheck", "L007", "已移交", "盒式头字段 ⇒ 由 P004 覆盖" },
        { "lint", "L008", "已验证", "反例=XF_ASSERT(true,)；正例=零发现" },
        { "lint", "L009", "未实现", "枚举 switch 覆盖：lint.py 无实现" },
        { "lint", "L010", "已验证", "反例=公共函数缺 @brief；正例=零发现" },
        { "lint", "L011", "未实现", "盒式头形状：lint.py 无实现（⇒ P004）" },
        { "lint", "L012", "未实现", "引用未定义标识符：lint.py 无实现" },
        { "lint", "L013", "已验证", "反例=static 可变全局；正例=零发现" },
        { "lint", "L014", "未实现", "公开函数无实现：lint.py 无实现（⇒ D004）" },
        { "depscan", "D001", "已验证", "反例=L1 依赖 L8；正例=零发现" },
        { "depscan", "D002", "已验证", "反例=21 文件越硬阈；正例=20 文件不报 D002" },
        { "depscan", "D003", "已验证", "反例=13 文件越软阈；正例=12 文件零发现" },
        { "depscan", "D004", "已验证", "反例=幽灵公共头（**他模块有桩仍判红**）；正例=同名实现/镜像桩/共享实现目录 零发现" },
        { "plancheck", "P001", "已验证", "反例=Doxygen 块吞声明；正例=零发现" },
        { "plancheck", "P002", "已验证", "反例=块注释未闭合；正例=零发现" },
        { "plancheck", "P003", "已验证", "反例=私有缺守卫+公共未派生；正例=零发现" },
        { "plancheck", "P004", "已验证", "反例=盒式头缺四字段；正例=零发现" },
        { "plancheck", "P005", "已验证", "反例=导出列了无声明符号；正例=零发现" },
        { "plancheck", "P006", "已验证", "反例=有声明未列入导出；正例=零发现" },
        { "failmatrix", "F001", "已验证", "反例=悬空码（全名+短名）；正例=零违规" },
        { "failmatrix", "F002", "已验证", "短名歧义 ⇒ 工具自测（--selftest）覆盖" },
        { "failmatrix", "F003", "已验证", "无归属码行 ⇒ 工具自测（--selftest）覆盖" },
        { "failmatrix", "W001", "已验证", "码未归档 ⇒ 工具自测（--selftest）覆盖" },
        { "failmatrix", "W002", "已验证", "段内码未引用 ⇒ 工具自测（--selftest）覆盖" },
        { "failmatrix", "W003", "已验证", "头与实现落差 ⇒ 工具自测（--selftest）覆盖" },
        { "failmatrix", "W004", "已验证", "矩阵内出现成功码 ⇒ 工具自测（--selftest）覆盖" },
    };
    std::printf("--- 门禁规则反例覆盖台账 ---\n");
    int implemented = 0;
    int missing = 0;
    for (const RuleRow& r : rows) {
        std::printf("  %-9s %-5s %-6s %s\n", r.tool, r.rule, r.status, r.note);
        if (std::strcmp(r.status, "已验证") == 0) {
            implemented += 1;
        } else if (std::strcmp(r.status, "未实现") == 0) {
            missing += 1;
        }
    }
    std::printf("  合计：已验证 %d 条 / 未实现 %d 条 / 已移交 %d 条\n", implemented,
                missing, static_cast<int>(sizeof(rows) / sizeof(rows[0])) -
                              implemented - missing);
    XF_ASSERT_GE(implemented, 17);
    XF_ASSERT_EQ(missing, 5);   // L002/L009/L011/L012/L014：如实登记，不得写成 0
}

/// 预检：沙箱路径不得含 `/tests/`（否则 L005 整条豁免，反例永远抓不到）
void Preflight()
{
    const std::string sb(XF_GATE_SANDBOX);
    XF_ASSERT_FALSE(sb.empty());
    XF_ASSERT_TRUE(Contains(sb, "/tests/") == false);
    XF_ASSERT_TRUE(sb[0] == '/');   // 必须是绝对路径：门禁按 --root 定位
    // 工具与片段目录必须存在，否则全部用例会以"读不到文件"假绿
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_TOOLS, "lint.py")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_TOOLS, "depscan.py")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_TOOLS, "plancheck.py")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_TOOLS, "failmatrix.py")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_CASES, "L001_neg.h.in")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_CASES, "FAILMATRIX_ok.h.in")).size() > 0);
    XF_ASSERT_TRUE(ReadText(Join(XF_GATE_CASES, "FAILMATRIX_bad.h.in")).size() > 0);
    // G14 的登记表必须是**真实**的 `include/XF/Core/Status.h`（沙箱外的仓库根）
    XF_ASSERT_TRUE(ReadText(Join(RepoRoot(), "include/XF/Core/Status.h")).size() > 0);
    std::printf("       sandbox = %s\n", sb.c_str());
}

}  // namespace

int main()
{
    std::printf("=== XF 门禁反例测试集（G12）===\n");
    Preflight();
    CaseLint();
    CaseDepscan();
    CasePlancheck();
    CaseFailmatrix();
    ReportCoverage();
    XfTest::Report("Gate/Counterexamples");
    return XfTest::FailCount() == 0 ? 0 : 1;
}

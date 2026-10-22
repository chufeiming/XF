/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   MeshIO.h
 *  模块:   io（L12） / meshio（网格读写：XCM 二进制 + VTK）
 *  职责:   网格写出与读入（自有 XCM 二进制、VTK 导入导出）、限额参数
 *          （`txt/XF/24_安全与健壮性设计.md §3`、`txt/XF/05_网格与离散化设计.md §10`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **自有格式 XCM 是工作格式，VTK 是交换格式，双轨不互替**：VTK 读进来
 *      的模型**丢掉了**单元族语义、编号规则、模型单位与容差；把这些信息
 *      靠约定重建会产生"看起来对但族变了"的模型（壳读成膜，位移阶变线性）。
 *
 *      **单位必须随网格走**：网格文件里的坐标是 mm 还是 m 若无记录，读进来
 *      就是 1000 倍的错误，且不报任何错。故 XCM 头里单位是**必填**字段。
 *
 *      **限额参数对所有格式统一生效**：VTK 文本文件尤其容易被恶意构造
 *      （声称百万单元实则十亿坐标），限额在**分配之前**判定，而不是先读进来
 *      再检查。
 *
 *      **读入的网格一律视为"外部数据"**：退化单元、重合节点、非流形边都在
 *      `XfMesh_Create` 入口被拒，不允许"先读进来再说"——XF 的网格模型是
 *      严格不变量驱动的，没有"暂时不合法"的中间态。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data,
 *          io/stream
 *  导出:   XfMeshFormat、XfMeshUnitTag、XfMeshIoLimits、XfMeshIoStat、
 *          XfMeshIO_Defaults、XfMeshIO_Write、XfMeshIO_Read、
 *          XfMeshIO_AskStat
 *  不变量: XCM 头含魔数与版本与单位；读入网格的退化/非流形一律被拒；
 *          限额在分配前判定
 *  线程:   写：ctx-confined；读：新建网格独占
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B11：数据交换契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `158–166`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_IO_MESHIO_H
#define XF_IO_MESHIO_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/IO/Stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 网格文件格式
typedef enum XfMeshFormat : int {
    XF_MESHIO_XCM     = 0,  ///< XF 自有二进制（**工作格式**：无损、可并行写）
    XF_MESHIO_VTK_LEGACY = 1,///< VTK legacy（.vtk）
    XF_MESHIO_VTU     = 2,  ///< VTK XML 非结构化（.vtu）
    XF_MESHIO_XT      = 3   ///< XF 文本（调试与交换用；**不保精度**）
} XfMeshFormat;

/// 网格坐标单位标记（**必填**：缺单位就是 1000 倍错误）
typedef enum XfMeshUnitTag : int {
    XF_MESHUNIT_M      = 0,  ///< 米（SI）
    XF_MESHUNIT_MM     = 1,  ///< 毫米（机械 CAE 事实标准）
    XF_MESHUNIT_CM     = 2,  ///< 厘米
    XF_MESHUNIT_IN     = 3   ///< 英寸
} XfMeshUnitTag;

/// 网格 IO 限额
typedef struct XfMeshIoLimits {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfMeshIoLimits)**
    int64_t  maxNodes;     ///< 最大节点数
    int64_t  maxElems;     ///< 最大单元数
    int64_t  maxElemNode;  ///< 单单元最大节点数（超过 24 返回 `XF_BAD_PARAM`）
    int64_t  maxFaces;     ///< 最大内部面数
    int64_t  maxBytes;     ///< 单文件最大字节数
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfMeshIoLimits;

/// 网格 IO 统计（**写出的元数据**）
typedef struct XfMeshIoStat {
    int64_t  nodes;        ///< 写出的节点数
    int64_t  elems;        ///< 写出的单元数
    int64_t  faces;        ///< 缝合得到的内部面数
    int64_t  bytes;        ///< 实际字节数
    int32_t  format;       ///< XfMeshFormat 取值
    int32_t  unitTag;      ///< 坐标单位标记
    int32_t  domains;      ///< 写出时的域数（并行分段数）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfMeshIoStat;

/**
 * @brief 填充网格 IO 限额默认值。[STABLE]
 * @param[out] limits 出参限额。
 * @return XF_OK；limits 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认值按"工业级最大模型的 4 倍"设定，既不误伤真实大模型，
 *       也能挡住明显的构造炸弹。
 * @see XfMeshIO_Read()
 */
XfStatus XfMeshIO_Defaults(XfMeshIoLimits* limits);

/**
 * @brief 写出网格。**[INTERNAL]**
 * @param[in]  stream 流句柄（由 `XfStream_Open` 打开）。
 * @param[in]  mesh   网格句柄。
 * @param[in]  format 文件格式。
 * @param[in]  unitTag 坐标单位标记（**写出时必填**，不填即 XF_BAD_PARAM）。
 * @param[out] stat   出参统计（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；短写返回 `XF_IO_WRITE_FAILED`；
 *         超出限额返回 `XF_IO_BOMB`。
 * @note **VTK 写出必须携带单位与坐标系**：VTK 规范不强制，而下游按毫米解释
 *       米的结果这类事故在工业中真实发生过。
 * @warning XCM 的并行写出要求段大小与顺序固定，否则同一分析产出的文件
 *          **不是逐字节相同**，破坏确定性门禁的延伸断言。
 * @see XfMeshIoStat
 */
XfStatus XfMeshIO_Write(XfStreamHandle stream, XfMesh mesh,
                        XfMeshFormat format, XfMeshUnitTag unitTag,
                        XfMeshIoStat* stat);

/**
 * @brief 读入网格。**[INTERNAL]**
 * @param[in]  arena 作用域（网格在其上分配）。
 * @param[in]  stream 流句柄。
 * @param[in]  format 文件格式（`XF_MESHIO_XCM` 时按魔数自动识别）。
 * @param[in]  limits 限额（可空 ⇒ 用默认值）。
 * @param[out] mesh   出参网格句柄。
 * @return XF_OK；未注册流回调返回 `XF_IO_NO_STREAM`；魔数/版本不符返回
 *         `XF_IO_MALFORMED`；超限返回 `XF_IO_BOMB`；退化/非流形返回
 *         `XF_MESH_DEGENERATE`/`XF_MESH_NON_MANIFOLD`；格式未支持返回
 *         `XF_IO_UNSUPPORTED`（MILD）。
 * @note **限额在分配之前判定**：先按文件声明的规模分配再检查，等于没检查。
 * @note VTK 读入时单元族按**几何退化判定**给出（TET/HEX/WEDGE 等），
 *       并在结果元数据里标记"族为推断值"。
 * @warning 失败时**不产生半个网格**：拒绝就是拒绝，不留待修复的中间态。
 * @see XfMeshIO_Defaults()
 */
XfStatus XfMeshIO_Read(XfArena* arena, XfStreamHandle stream,
                       XfMeshFormat format, const XfMeshIoLimits* limits,
                       XfMesh* mesh);

/**
 * @brief 取最近一次 IO 统计。**[INTERNAL]**
 * @param[out] stat 出参统计（值拷贝）。
 * @return XF_OK；尚未发生 IO 返回 XF_NOT_IMPLEMENTED（MILD）且不写 stat。
 * @see XfMeshIO_Write()
 */
XfStatus XfMeshIO_AskStat(XfMeshIoStat* stat);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                             出参
 *   ------------------ --------------------------------------------------------------------------------- --------------
   XfMeshIO_Defaults    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
   XfMeshIO_Write       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED 保持原值
   XfMeshIO_Read        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
                        XF_IO_BOMB / XF_IO_MALFORMED
                        XF_IO_NO_STREAM / XF_IO_UNSUPPORTED
                        XF_MESH_DEGENERATE / XF_MESH_NON_MANIFOLD
   XfMeshIO_AskStat     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
 *   ------------------ --------------------------------------------------------------------------------- --------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_IO_MESHIO_H */
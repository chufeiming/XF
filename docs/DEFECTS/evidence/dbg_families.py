#!/usr/bin/env python3
"""给 Predicate.cpp 的**副本**加分族计数，定位真实自检里仍在失败的族。

只写 build/_dbg_pred.cpp（scratch），不动真源。
"""
import pathlib
import re

SRC = pathlib.Path("/mnt/e/MiniMax/XF/src/Math/Predicate/Predicate.cpp")
DST = pathlib.Path("/mnt/e/MiniMax/XF/build/_dbg_pred.cpp")

text = SRC.read_text(encoding="utf-8")
lines = text.split("\n")
out = []
prev = 0
for ln in lines:
    m = re.search(r"族 (\d+)：", ln)
    if m and out:
        fam = int(m.group(1))
        out.append(f'    std::fprintf(stderr, "FAM{fam} bad=%d\\n", nbad - prev);')
        out.append("    prev = nbad;")
    out.append(ln)

body = "\n".join(out)
# 声明 prev 与 cstdio
body = body.replace(
    "extern \"C\" {",
    "extern \"C\" {",
    1,
)
idx = body.find("int32_t nbad = 0;")
if idx < 0:
    idx = body.find("nbad")
body = body[:idx] + "int32_t prev = 0;\n    " + body[idx:]
body = body.replace('#include "XF/Math/Predicate.h"',
                    '#include <cstdio>\n#include "XF/Math/Predicate.h"', 1)
DST.write_text(body, encoding="utf-8")
print("已生成", DST)

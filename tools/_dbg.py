import re

path = "include/XF/Core/Diag.h"
lines = open(path, encoding="utf-8").read().splitlines()
print("first line repr:", repr(lines[0][:14]))
print("startswith /*==== :", lines[0].startswith("/*===="))
for i, l in enumerate(lines[:12], 1):
    m = re.match(r"^\s*\*\s{2}([^:：*]+)[:：]\s", l)
    print(i, "MATCH" if m else "----", repr(l[:22]), m.group(1) if m else "")

print("\n--- 导出块提取 ---")
text = "\n".join(lines)
m = re.search(r"\*\s{2}导出:\s*(.*?)\n\s*\*", text, re.S)
print("导出块命中:", bool(m))
if m:
    print(repr(m.group(1)[:120]))

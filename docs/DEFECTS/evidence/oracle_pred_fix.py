#!/usr/bin/env python3
# 负责人独立 oracle #2：
#   A) 判定 TestMath.cpp:294 的**期望**（球心在球内 ⇒ 应为 POS）
#   B) 判定 TestMath.cpp:333/336 的**数据**（a,b,c 共线 ⇒ 退化）与修复后符号
# 全部用 Fractions 精确有理数，不依赖任何 C++ 实现，不使用 float。
from fractions import Fraction as F
import itertools

def detn(rows):
    """n×n 精确行列式（置换求和，无分支）"""
    a = [[F(x) for x in r] for r in rows]
    n = len(a)
    det = F(0)
    for perm in itertools.permutations(range(n)):
        inv = sum(1 for i in range(n) for j in range(i + 1, n) if perm[i] > perm[j])
        term = F(1)
        for i in range(n):
            term *= a[i][perm[i]]
        det += (F(1) if inv % 2 == 0 else F(-1)) * term
    return det

def sgn(x):
    return "POS(+1)" if x > 0 else ("NEG(-1)" if x < 0 else "ZERO(0)")

def insphere_shewchuk(a, b, c, d, e):
    """Shewchuk 4×4 insphere 行列式（4 列：xyz 差 + 平方距离）
    符号约定：a,b,c,d 逆时针时，e 在球内 ⇒ 正。"""
    def row(p):
        v = [F(p[i]) - F(e[i]) for i in range(3)]
        return v + [sum(x * x for x in v)]
    return detn([row(a), row(b), row(c), row(d)])

print("=" * 74)
print("A) TestMath.cpp:294 —— insphere 球心 e=(0.5,0.5,0.5)，测试期望 ZERO")
print("=" * 74)
a3 = (0, 0, 0); b3 = (1, 0, 0); c3 = (0, 1, 0); t3 = (0, 0, 1)
ctr = (F(1, 2), F(1, 2), F(1, 2)); r2 = F(3, 4)          # 外接球：心 (0.5)^3, r^2=0.75
for name, e in (("inside  (0.25,0.25,0.25)", (F(1, 4), F(1, 4), F(1, 4))),
                ("center  (0.5,0.5,0.5)", (F(1, 2), F(1, 2), F(1, 2))),
                ("outside (5,5,5)", (F(5), F(5), F(5)))):
    d2 = sum((e[i] - ctr[i]) ** 2 for i in range(3))
    geo = "球内" if d2 < r2 else ("球上" if d2 == r2 else "球外")
    D = insphere_shewchuk(a3, b3, c3, t3, e)
    print(f"  {name:<24} |e-心|^2={d2!s:>5} vs r^2=0.75 ⇒ {geo:<3} | "
          f"Shewchuk 4x4 det={D!s:>6} ⇒ {sgn(D)}")
print("  ⇒ 球心的 |e-心|^2 = 0 ≠ 3/4 ⇒ **严格在球内**，符号必须与 inside 点相同（POS）")
print("  ⇒ 断言 294 的前提「球心 ⇒ 精确在球上」与球心定义互斥 ⇒ **期望错**")

print()
print("=" * 74)
print("B) TestMath.cpp:333/336 —— 大坐标四面体：a,b,c 是否退化？")
print("=" * 74)
A = (1048576, 2097152, 3145728)
def build(cx_off):
    B = (1048576 + 4194304, 2097152 + 4194305, 3145728 + 1)
    C = (1048576 + 2 * 4194304 + cx_off, 2097152 + 2 * 4194305, 3145728 + 2)
    D = tuple(A[i] + 3 * (B[i] - A[i]) + 5 * (C[i] - A[i]) for i in range(3))
    return B, C, D

for cx_off, tag in ((0, "【现数据】c3.x 无 +1"), (1, "【修复数据】c3.x +1")):
    B, C, D = build(cx_off)
    Ba = tuple(B[i] - A[i] for i in range(3))
    Ca = tuple(C[i] - A[i] for i in range(3))
    n = (Ba[1] * Ca[2] - Ba[2] * Ca[1], Ba[2] * Ca[0] - Ba[0] * Ca[2],
         Ba[0] * Ca[1] - Ba[1] * Ca[0])
    E = (D[0], D[1], D[2] + 1); F3 = (D[0], D[1], D[2] - 1)
    print(f"  {tag}")
    print(f"    b-a={Ba}  c-a={Ca}")
    print(f"    法向 (b-a)x(c-a) = {n}  ⇒ "
          + ("**全零：a,b,c 共线，退化**" if all(v == 0 for v in n)
             else f"非零，n_z = {n[2]}（n_z≠0 ⇒ z 方向确为离面方向）"))
    for nm, p in (("d", D), ("e=d+(0,0,1)", E), ("f=d-(0,0,1)", F3)):
        Da = tuple(p[i] - A[i] for i in range(3))
        det = detn([Ba, Ca, Da])
        print(f"    orient3d(a,b,c,{nm:<12}) 精确 det = {det!s:>14}  ⇒ {sgn(det)}")
    # 全部中间量是否 double 精确（< 2^53）
    mx = max(abs(v) for v in list(B) + list(C) + list(D) + list(E) + list(F3))
    print(f"    最大坐标绝对值 = {mx}  （2^53 = 9007199254740992）⇒ double 精确: "
          + ("是" if mx < 2**53 else "否"))
    print()

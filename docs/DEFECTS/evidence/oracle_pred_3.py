#!/usr/bin/env python3
# 负责人独立 oracle：用 Fractions 精确判定 TestMath.cpp 294/333/336 三处
# 的**期望**对错（不依赖任何 C++ 实现，也不用 float）。
from fractions import Fraction as F

def det4(rows):
    """4x4 精确行列式（Fraction）——**置换求和**（Leibniz），24 项全展开。

    ⚠ 不用高斯消元：消元版在首列主元为 0 时要换行，而 insphere 的首行是
      (0,0,0,1)（主元恒 0）⇒ 换行路径极易写错；置换求和**无分支**、
      天然精确，是当 oracle 的正确形态。"""
    import itertools
    a = [[F(x) for x in r] for r in rows]
    n = 4
    det = F(0)
    for perm in itertools.permutations(range(n)):
        sign = 1
        # 置换的符号 = 逆序数奇偶
        inv = sum(1 for i in range(n) for j in range(i + 1, n)
                  if perm[i] > perm[j])
        if inv % 2:
            sign = -1
        term = F(1)
        for i in range(n):
            term *= a[i][perm[i]]
        det += sign * term
    return det

def det3(rows):
    a = [[F(x) for x in r] for r in rows]
    det = F(0)
    for i in range(3):
        p = next((r for r in range(i, 3) if a[r][i] != 0), None)
        if p is None:
            return F(0)
        if p != i:
            a[i], a[p] = a[p], a[i]
            det = -det
        det *= a[i][i]
        inv = a[i][i]
        for r in range(i + 1, 3):
            f = a[r][i] / inv
            for c in range(i, 3):
                a[r][c] -= f * a[i][c]
    return det

def sgn(x):
    if x > 0: return "POS(+1)"
    if x < 0: return "NEG(-1)"
    return "ZERO(0)"

print("=" * 72)
print("A) TestMath.cpp:294  insphere(a3,b3,c3,t3, e=(0.5,0.5,0.5)) 期望 ZERO")
print("=" * 72)
# 单位正交四面体：a=(0,0,0) b=(1,0,0) c=(0,1,0) t=(0,0,1)
a3 = (0, 0, 0); b3 = (1, 0, 0); c3 = (0, 1, 0); t3 = (0, 0, 1)
for name, e in (("inside (0.25,0.25,0.25)", (0.25, 0.25, 0.25)),
                ("onSphere (0.5,0.5,0.5)", (0.5, 0.5, 0.5)),
                ("outside (5,5,5)", (5, 5, 5))):
    D = det4([a3 + (1,), b3 + (1,), c3 + (1,), t3 + (1,), e + (1,)])
    print(f"  {name:<28} 精确 4x4 det = {D!s:>8}  ⇒ {sgn(D)}")
# 外接球几何：球心 (0.5,0.5,0.5)，半径^2 = 0.75
ctr = (F(1, 2), F(1, 2), F(1, 2))
for name, e in (("inside (0.25,0.25,0.25)", (F(1, 4), F(1, 4), F(1, 4))),
                ("onSphere (0.5,0.5,0.5)", (F(1, 2), F(1, 2), F(1, 2)))):
    d2 = sum((F(e[i]) - ctr[i]) ** 2 for i in range(3))
    print(f"  {name:<28} |e-球心|^2 = {d2!s:>6}  vs r^2 = 0.75 ⇒ "
          + ("球内" if d2 < F(3, 4) else ("球上" if d2 == F(3, 4) else "球外")))

print()
print("=" * 72)
print("B) TestMath.cpp:333/336  orient3d 大坐标四面体：期望 NEG / POS")
print("=" * 72)
A = (1048576, 2097152, 3145728)
B = (1048576 + 4194304, 2097152 + 4194305, 3145728 + 1)
C = (1048576 + 2 * 4194304, 2097152 + 2 * 4194305, 3145728 + 2)
D = tuple(A[i] + 3 * (B[i] - A[i]) + 5 * (C[i] - A[i]) for i in range(3))
E = (D[0], D[1], D[2] + 1)
F3 = (D[0], D[1], D[2] - 1)
print(f"  a={A}\n  b={B}\n  c={C}\n  d={D}\n  e={E}\n  f={F3}")
Ba = tuple(B[i] - A[i] for i in range(3))
Ca = tuple(C[i] - A[i] for i in range(3))
print(f"  b-a = {Ba}\n  c-a = {Ca}")
print(f"  c-a == 2*(b-a) ? {Ca == tuple(2 * v for v in Ba)}"
      f"   ⇒ a,b,c " + ("**共线**（退化：不存在唯一平面）" if Ca == tuple(2 * v for v in Ba) else "不共线"))
nrm = (Ba[1] * Ca[2] - Ba[2] * Ca[1], Ba[2] * Ca[0] - Ba[0] * Ca[2],
       Ba[0] * Ca[1] - Ba[1] * Ca[0])
print(f"  (b-a) x (c-a) = {nrm}   ⇒ 法向 " +
      ("**全零**" if all(v == 0 for v in nrm) else "非零"))
for name, p in (("d", D), ("e", E), ("f", F3)):
    Da = tuple(p[i] - A[i] for i in range(3))
    det = det3([Ba, Ca, Da])
    print(f"  orient3d(a,b,c,{name}) 精确 det = {det!s:>12}  ⇒ {sgn(det)}")

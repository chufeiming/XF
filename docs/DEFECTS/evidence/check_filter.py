#!/usr/bin/env python3
"""检验假设：族 5 失败样本是**静态滤波放行了垃圾 double 结果**（而非自适应核算错）。

对 FAM5#16 复算：u,v,w（double）、det、sabs、mm³、bound，并比较 |det| 与 bound。
若 |det| > bound ⇒ 滤波**信任**了 double 结果 ⇒ 真因在误差界，不在自适应核。
"""
import math

a = (27934064640, -106770202624, -854065152)
b = (15602810880, 8321499136, 212336640)
c = (-9781116928, 335544320, -120586240)
d = (-29964107776, -4697620480, -677380096)

u = [a[i] - d[i] for i in range(3)]
v = [b[i] - d[i] for i in range(3)]
w = [c[i] - d[i] for i in range(3)]

det = (u[0] * (v[1] * w[2] - v[2] * w[1])
       - u[1] * (v[0] * w[2] - v[2] * w[0])
       + u[2] * (v[0] * w[1] - v[1] * w[0]))
sabs = (abs(u[0]) * (abs(v[1] * w[2]) + abs(v[2] * w[1]))
        + abs(u[1]) * (abs(v[0] * w[2]) + abs(v[2] * w[0]))
        + abs(u[2]) * (abs(v[0] * w[1]) + abs(v[1] * w[0])))
mm = max(abs(x) for x in u + v + w)
cube = mm ** 3
scale = max(sabs, cube)
kU = 2.0 ** -53
bound = 2048.0 * kU * scale

print("u =", u)
print("v =", v)
print("w =", w)
print(f"det(double)   = {det:.6e}   符号 = {1 if det > 0 else -1}")
print(f"sabs          = {sabs:.6e}")
print(f"mm^3          = {cube:.6e}")
print(f"bound(现有)   = {bound:.6e}")
print(f"|det| > bound ? {abs(det) > bound}   ⇒ 滤波"
      f"{'信任了 double 结果（真因在误差界）' if abs(det) > bound else '不放行 ⇒ 走了自适应核'}")

# 差分本身的舍入误差上界：ε·max(|a_i|,|d_i|)
err_diff = 0.0
for i in range(3):
    err_diff = max(err_diff, abs(a[i]), abs(d[i]))
err_diff *= kU
print(f"差分舍入误差上界 ε·max|a,d| = {err_diff:.6e}")
print(f"该项是否被现界覆盖? {'是' if bound > err_diff else '否 —— 现界低估'}")

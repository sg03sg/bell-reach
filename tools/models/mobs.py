#
# 몹 — 짐승 일곱 종.
#
# build_models.py가 불러 쓴다. 짐승마다 뼈대와, 뼈마다 붙는 메시 토막을 만든다.
# 토막은 모두 바인드 공간(짐승 하나의 공간)에 놓여 있어서 그대로 겹쳐 그리면 짐승 하나가 된다.
#
#   위험한 짐승   Wolf 늑대 · Bear 곰 · Boar 멧돼지 · Rat 역병 쥐
#   초식 · 가축   Deer 사슴 · Sheep 양 · Hen 닭(두 발)
#
# 이 섬의 짐승도 어둠에 오래 있으면 물든다. 그런 짐승은 따로 빚지 않고 Fur / FurSub 재질을
# [palette.fur]의 Shade 빛깔로 갈아 끼운다(사람이 삼켜진 자가 되는 것과 같은 방식).
#
# 좌표: Z 위, 머리는 -Y, 1 = 타일 한 칸. 왼쪽 = +X. 관절은 왼쪽(+X)만 적고 오른쪽은 거울.
#

import math

from mathutils import Vector

# 짐승을 고르는 순서 = parts.txt [mob]의 인덱스. 뒤에 덧붙일 것.
MOB_ORDER = ["Wolf", "Bear", "Boar", "Rat", "Deer", "Sheep", "Hen"]


def mx(p, sx):
	return (p[0] * sx, p[1], p[2])


def quad_bones(c):
	bones = [("Root", None, (0.0, 0.0, 0.0)),
	         ("Hips", "Root", c["hips"]),
	         ("Chest", "Hips", c["chest"]),
	         ("Neck", "Chest", c["neck"]),
	         ("Head", "Neck", c["head"])]
	for i, p in enumerate(c["tail"]):
		bones.append(("Tail%d" % (i + 1), "Hips" if i == 0 else "Tail%d" % i, p))
	for side, sx in (("L", 1.0), ("R", -1.0)):
		f, h = c["front"], c["hind"]
		bones += [("FrontUpper." + side, "Chest", mx(f[0], sx)),
		          ("FrontLower." + side, "FrontUpper." + side, mx(f[1], sx)),
		          ("FrontFoot." + side, "FrontLower." + side, mx(f[2], sx)),
		          ("HindUpper." + side, "Hips", mx(h[0], sx)),
		          ("HindLower." + side, "HindUpper." + side, mx(h[1], sx)),
		          ("HindFoot." + side, "HindLower." + side, mx(h[2], sx))]
	# 발을 굴릴 받침점(닿는 점 기준 Y) — 뒤꿈치를 들 땐 발끝을, 발끝을 들 땐 뒤꿈치를 축으로 돈다.
	# 발 모양에서 잰다(foot_shape와 같은 치수).
	w, l, h = c["foot_size"]
	c["toe"], c["heel"] = {
		"paw": (-0.01 - l / 2, -0.01 + l / 2),
		"bearpaw": (-0.02 - l / 2 - 0.05, -0.02 + l / 2),   # 발톱 끝까지
		"hoof": (-0.006 - w * 1.25, w),
		"ratpaw": (-0.012 - l / 2, -0.012 + l / 2),
	}[c["foot"]]
	c["contact"] = {}
	for side, sx in (("L", 1.0), ("R", -1.0)):
		c["contact"]["front." + side] = mx(c["front"][3], sx)
		c["contact"]["hind." + side] = mx(c["hind"][3], sx)
	return bones


def foot_shape(m, E, style, size, mat):
	x, y = E[0], E[1]
	if style == "paw":
		m.box((x, y - 0.01, size[2] / 2), (size[0], size[1], size[2]), mat, taper=(0.85, 0.75))
	elif style == "bearpaw":
		m.box((x, y - 0.02, size[2] / 2), (size[0], size[1], size[2]), mat, taper=(0.9, 0.8))
		for k in (-1, 0, 1):
			px = x + k * size[0] * 0.3
			m.rod((px, y - size[1] * 0.45, 0.025), (px, y - size[1] * 0.45 - 0.05, 0.005), 0.018, 0.0, "Claw", 4)
	elif style == "hoof":
		r = size[0]
		m.tube([(0.0, r * 1.1, r * 1.25, x, y - 0.006), (size[2], r * 0.9, r * 0.95, x, y)], "Hoof", 6)
	elif style == "ratpaw":
		m.box((x, y - 0.012, 0.01), (size[0], size[1], 0.02), "Flesh", taper=(0.8, 0.7))


def quad_legs(part, c):
	for kind, nm in (("front", "Front"), ("hind", "Hind")):
		J = c[kind]
		r = c[kind + "_r"]
		top = c[kind + "_top"]
		mat = c.get("leg_mat", "Fur")
		low_mat = c.get("low_mat", mat)
		for side, sx in (("L", 1.0), ("R", -1.0)):
			J0, J1, J2, E = [Vector(mx(p, sx)) for p in J]
			up = part(nm + "Upper." + side)
			lo = part(nm + "Lower." + side)
			ft = part(nm + "Foot." + side)
			up.sphere(J0, top, mat, 7, 4)
			up.rod(J0, J1, r[0], r[1], mat, 6)
			lo.sphere(J1, (r[1] * 0.95,) * 3, mat, 6, 3)
			lo.rod(J1, J2, r[2], r[3], low_mat, 6)
			ft.sphere(J2, (r[3] * 0.95,) * 3, low_mat, 6, 3)
			Et = E + Vector((0.0, 0.0, c["foot_size"][2] * 0.8))
			ft.rod(J2, Et, r[3], r[4], low_mat, 6)
			foot_shape(ft, E, c["foot"], c["foot_size"], c.get("foot_mat", low_mat))


# ── 늑대 ──

def wolf_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.rod((0, 0.47, 0.63), (0, 0.0, 0.61), 0, 0, "Fur", 8, spec=[(0, 0.06, 0.06), (0.2, 0.13, 0.14), (0.6, 0.15, 0.16), (1, 0.15, 0.17)])
	C.rod((0, 0.06, 0.61), (0, -0.36, 0.64), 0, 0, "Fur", 8,
	      spec=[(0, 0.15, 0.17), (0.45, 0.165, 0.20, 0, -0.02), (0.85, 0.14, 0.18), (1, 0.09, 0.11)])
	C.sphere((0, -0.30, 0.56), (0.10, 0.10, 0.12), "FurSub", 7, 4, jit=0.12)
	N.rod((0, -0.26, 0.66), (0, -0.44, 0.84), 0.11, 0.085, "Fur", 7)
	N.sphere((0, -0.33, 0.70), (0.13, 0.11, 0.12), "Fur", 7, 4, jit=0.15)
	Hd.rod((0, -0.36, 0.88), (0, -0.53, 0.86), 0, 0, "Fur", 7, spec=[(0, 0.07, 0.07), (0.35, 0.115, 0.11), (1, 0.09, 0.09)])
	Hd.rod((0, -0.50, 0.845), (0, -0.69, 0.805), 0, 0, "Fur", 6, spec=[(0, 0.075, 0.065), (1, 0.038, 0.035)])
	Hd.rod((0, -0.50, 0.80), (0, -0.665, 0.775), 0.05, 0.025, "FurSub", 5)
	Hd.box((0, -0.69, 0.81), (0.045, 0.03, 0.03), "Nose")
	for sx in (-1, 1):
		Hd.rod((sx * 0.065, -0.42, 0.94), (sx * 0.085, -0.40, 1.07), 0.048, 0.0, "Fur", 4)
		Hd.box((sx * 0.066, -0.525, 0.895), (0.03, 0.02, 0.02), "Eye")
		Hd.rod((sx * 0.024, -0.655, 0.792), (sx * 0.024, -0.655, 0.762), 0.009, 0.0, "Horn", 4)
	part("Tail1").rod((0, 0.44, 0.64), (0, 0.60, 0.54), 0.045, 0.06, "Fur", 6)
	T2 = part("Tail2")
	T2.rod((0, 0.60, 0.54), (0, 0.76, 0.43), 0.06, 0.05, "Fur", 6)
	T2.rod((0, 0.76, 0.43), (0, 0.84, 0.37), 0.05, 0.0, "FurSub", 6)


WOLF = dict(
	key="Wolf", title="늑대", kind="predator", fur=(0, 1),
	hips=(0, 0.24, 0.60), chest=(0, -0.02, 0.60), neck=(0, -0.30, 0.70), head=(0, -0.42, 0.84),
	tail=[(0, 0.44, 0.64), (0, 0.60, 0.54)],
	front=((0.11, -0.26, 0.56), (0.11, -0.17, 0.36), (0.11, -0.23, 0.13), (0.11, -0.27, 0.0)),
	hind=((0.11, 0.30, 0.55), (0.11, 0.21, 0.36), (0.11, 0.33, 0.15), (0.11, 0.30, 0.0)),
	front_r=(0.065, 0.05, 0.045, 0.035, 0.032), front_top=(0.07, 0.10, 0.11),
	hind_r=(0.075, 0.055, 0.045, 0.03, 0.03), hind_top=(0.08, 0.12, 0.12),
	foot="paw", foot_size=(0.07, 0.09, 0.045), body=wolf_body,
	walk=dict(frames=32, stride=0.24), tail_sway=12.0, tail_rest=-10.0,
	# 늑대 · 사슴의 질주 — 도는 순서(rotary gallop): 왼뒤 → 오른뒤 → 오른앞 → 왼앞
	run=dict(frames=12, duty=0.30, stride=0.30, contacts={"HL": 0.0, "HR": 0.08, "FR": 0.42, "FL": 0.52}),
	flex=11.0, bob_run=0.07, tail_run=10.0,
	jump=dict(frames=32, H=0.55, style="leap"), turn=(30, 54), idle="look",
)


# ── 곰 ──

def bear_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.rod((0, 0.74, 0.88), (0, 0.0, 0.88), 0, 0, "Fur", 9, spec=[(0, 0.10, 0.10), (0.2, 0.24, 0.25), (0.6, 0.28, 0.30), (1, 0.28, 0.31)], )
	C.rod((0, 0.08, 0.88), (0, -0.52, 0.92), 0, 0, "Fur", 9,
	      spec=[(0, 0.29, 0.31), (0.35, 0.31, 0.35, 0, 0.03), (0.8, 0.25, 0.28), (1, 0.15, 0.16)])
	N.rod((0, -0.40, 0.95), (0, -0.63, 1.00), 0.17, 0.15, "Fur", 8)
	Hd.rod((0, -0.54, 1.05), (0, -0.78, 1.02), 0, 0, "Fur", 8, spec=[(0, 0.12, 0.12), (0.4, 0.17, 0.15), (1, 0.13, 0.12)])
	Hd.rod((0, -0.74, 0.985), (0, -0.93, 0.955), 0, 0, "FurSub", 7, spec=[(0, 0.095, 0.085), (1, 0.06, 0.05)])
	Hd.box((0, -0.93, 0.97), (0.065, 0.04, 0.04), "Nose")
	for sx in (-1, 1):
		Hd.sphere((sx * 0.12, -0.58, 1.16), (0.05, 0.03, 0.05), "Fur", 6, 3)
		Hd.box((sx * 0.08, -0.755, 1.07), (0.03, 0.02, 0.022), "Eye")
	part("Tail1").sphere((0, 0.74, 0.88), (0.05, 0.05, 0.05), "Fur", 6, 3)


BEAR = dict(
	key="Bear", title="곰", kind="predator", fur=(2, 3),
	hips=(0, 0.36, 0.86), chest=(0, -0.04, 0.90), neck=(0, -0.44, 0.98), head=(0, -0.60, 1.02),
	tail=[(0, 0.70, 0.88)],
	front=((0.19, -0.36, 0.80), (0.19, -0.28, 0.46), (0.19, -0.34, 0.12), (0.19, -0.42, 0.0)),
	hind=((0.18, 0.44, 0.80), (0.18, 0.34, 0.48), (0.18, 0.48, 0.14), (0.18, 0.42, 0.0)),
	front_r=(0.12, 0.095, 0.09, 0.08, 0.075), front_top=(0.13, 0.17, 0.18),
	hind_r=(0.14, 0.10, 0.09, 0.075, 0.075), hind_top=(0.15, 0.19, 0.20),
	foot="bearpaw", foot_size=(0.15, 0.20, 0.07), body=bear_body,
	walk=dict(frames=40, duty=0.72, stride=0.30), tail_sway=4.0, nod=5.0, bob_walk=0.016,
	run=dict(frames=20, duty=0.38, stride=0.36, contacts={"HL": 0.0, "HR": 0.10, "FL": 0.45, "FR": 0.55}),
	flex=8.0, bob_run=0.05, tail_run=0.0, run_neck=4.0,
	jump=dict(frames=36, H=0.22, style="leap"), turn=(40, 72), turn_step=24.0, idle="sniff",
)


# ── 멧돼지 ──

def boar_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.rod((0, 0.45, 0.50), (0, 0.0, 0.50), 0, 0, "Fur", 8, spec=[(0, 0.07, 0.08), (0.3, 0.15, 0.16), (1, 0.17, 0.19)])
	C.rod((0, 0.06, 0.50), (0, -0.32, 0.52), 0, 0, "Fur", 8, spec=[(0, 0.18, 0.20), (0.5, 0.20, 0.23, 0, 0.02), (1, 0.15, 0.18)])
	for y in (-0.24, -0.17, -0.10, -0.03):
		C.rod((0, y, 0.72), (0, y + 0.05, 0.80), 0.035, 0.0, "FurSub", 4)
	for y in (0.04, 0.12, 0.20, 0.28):
		H.rod((0, y, 0.68 - (y - 0.04) * 0.2), (0, y + 0.05, 0.74 - (y - 0.04) * 0.2), 0.03, 0.0, "FurSub", 4)
	N.rod((0, -0.24, 0.52), (0, -0.36, 0.53), 0.15, 0.13, "Fur", 8)
	Hd.rod((0, -0.30, 0.56), (0, -0.64, 0.42), 0, 0, "Fur", 8, spec=[(0, 0.13, 0.14), (0.5, 0.10, 0.10), (1, 0.06, 0.055)])
	Hd.rod((0, -0.635, 0.425), (0, -0.665, 0.415), 0.066, 0.066, "Nose", 8)
	for sx in (-1, 1):
		Hd.rod((sx * 0.055, -0.58, 0.41), (sx * 0.09, -0.61, 0.51), 0.02, 0.0, "Horn", 4)
		Hd.rod((sx * 0.08, -0.34, 0.64), (sx * 0.12, -0.30, 0.73), 0.048, 0.0, "Fur", 4, flat=0.45)
		Hd.box((sx * 0.077, -0.48, 0.55), (0.025, 0.02, 0.018), "Eye")
	T = part("Tail1")
	T.rod((0, 0.43, 0.54), (0, 0.52, 0.45), 0.016, 0.012, "Fur", 4)
	T.sphere((0, 0.525, 0.44), (0.025, 0.025, 0.03), "FurSub", 5, 3)


BOAR = dict(
	key="Boar", title="멧돼지", kind="predator", fur=(4, 5),
	hips=(0, 0.22, 0.48), chest=(0, -0.02, 0.50), neck=(0, -0.26, 0.52), head=(0, -0.34, 0.53),
	tail=[(0, 0.43, 0.54)],
	front=((0.12, -0.24, 0.42), (0.12, -0.17, 0.26), (0.12, -0.21, 0.09), (0.12, -0.235, 0.0)),
	hind=((0.12, 0.28, 0.42), (0.12, 0.21, 0.28), (0.12, 0.30, 0.10), (0.12, 0.28, 0.0)),
	front_r=(0.07, 0.05, 0.04, 0.035, 0.032), front_top=(0.08, 0.11, 0.12),
	hind_r=(0.08, 0.05, 0.04, 0.032, 0.032), hind_top=(0.09, 0.12, 0.13),
	foot="hoof", foot_size=(0.036, 0.0, 0.05), foot_mat="Hoof", body=boar_body,
	walk=dict(frames=28, stride=0.17), tail_sway=20.0, tail_rest=-30.0, nod=3.0,
	run=dict(frames=12, duty=0.34, stride=0.22, contacts={"HL": 0.0, "HR": 0.10, "FL": 0.50, "FR": 0.60}),
	flex=7.0, bob_run=0.06, tail_run=-10.0, run_neck=2.0,
	jump=dict(frames=28, H=0.30, style="leap"), turn=(28, 50), idle="sniff",
)


# ── 역병 쥐 ──

def rat_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.rod((0, 0.27, 0.19), (0, 0.0, 0.20), 0, 0, "Fur", 7, spec=[(0, 0.04, 0.04), (0.35, 0.10, 0.10), (1, 0.10, 0.11)])
	C.rod((0, 0.04, 0.20), (0, -0.18, 0.19), 0, 0, "Fur", 7, spec=[(0, 0.10, 0.11), (0.6, 0.085, 0.09), (1, 0.06, 0.065)])
	N.rod((0, -0.14, 0.20), (0, -0.23, 0.21), 0.065, 0.06, "Fur", 6)
	Hd.rod((0, -0.17, 0.23), (0, -0.36, 0.17), 0, 0, "Fur", 7, spec=[(0, 0.06, 0.06), (0.5, 0.05, 0.045), (1, 0.012, 0.012)])
	Hd.sphere((0, -0.36, 0.17), (0.015, 0.015, 0.015), "Flesh", 5, 3)
	Hd.box((0, -0.345, 0.153), (0.016, 0.008, 0.016), "Horn")
	for sx in (-1, 1):
		Hd.rod((sx * 0.045, -0.20, 0.255), (sx * 0.062, -0.19, 0.31), 0.042, 0.036, "Flesh", 6, flat=0.25)
		Hd.box((sx * 0.036, -0.27, 0.226), (0.014, 0.014, 0.014), "Eye")
		for k in (-1, 1):
			Hd.rod((sx * 0.015, -0.345, 0.175), (sx * 0.09, -0.33, 0.175 + k * 0.012), 0.002, 0.001, "FurSub", 3)
	part("Tail1").rod((0, 0.25, 0.18), (0, 0.42, 0.12), 0.022, 0.016, "Flesh", 5)
	part("Tail2").rod((0, 0.42, 0.12), (0, 0.58, 0.07), 0.016, 0.01, "Flesh", 5)
	part("Tail3").rod((0, 0.58, 0.07), (0, 0.72, 0.05), 0.01, 0.002, "Flesh", 4)


RAT = dict(
	key="Rat", title="역병 쥐", kind="predator", fur=(6, 7),
	hips=(0, 0.12, 0.20), chest=(0, -0.04, 0.19), neck=(0, -0.16, 0.20), head=(0, -0.22, 0.21),
	tail=[(0, 0.25, 0.18), (0, 0.42, 0.12), (0, 0.58, 0.07)],
	front=((0.06, -0.12, 0.15), (0.06, -0.085, 0.09), (0.06, -0.115, 0.035), (0.06, -0.135, 0.0)),
	hind=((0.07, 0.14, 0.15), (0.07, 0.08, 0.09), (0.07, 0.16, 0.04), (0.07, 0.13, 0.0)),
	front_r=(0.032, 0.022, 0.018, 0.014, 0.013), front_top=(0.04, 0.05, 0.05),
	hind_r=(0.04, 0.025, 0.02, 0.014, 0.013), hind_top=(0.05, 0.06, 0.06),
	foot="ratpaw", foot_size=(0.03, 0.04, 0.02), body=rat_body,
	walk=dict(frames=18, duty=0.65, stride=0.08), tail_sway=14.0, tail_rest=-4.0, nod=3.0,
	# 쥐는 깡충 뛴다(bound) — 뒷발 둘이 거의 함께, 앞발 둘이 거의 함께
	run=dict(frames=10, duty=0.34, stride=0.11, contacts={"HL": 0.0, "HR": 0.04, "FL": 0.50, "FR": 0.54}),
	flex=18.0, bob_run=0.10, tail_run=6.0, run_neck=4.0,
	jump=dict(frames=22, H=0.28, style="leap", pitch=0.5), turn=(20, 36), idle="sniff", idle_frames=90,
)


# ── 사슴 ──

def deer_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.rod((0, 0.47, 0.84), (0, 0.0, 0.82), 0, 0, "Fur", 8, spec=[(0, 0.06, 0.07), (0.3, 0.13, 0.15), (1, 0.14, 0.16)])
	H.sphere((0, 0.43, 0.82), (0.08, 0.04, 0.09), "FurSub", 6, 3)
	C.rod((0, 0.06, 0.82), (0, -0.34, 0.86), 0, 0, "Fur", 8, spec=[(0, 0.14, 0.16), (0.5, 0.15, 0.19, 0, -0.01), (1, 0.10, 0.13)])
	N.rod((0, -0.26, 0.87), (0, -0.41, 1.16), 0.085, 0.06, "Fur", 7)
	N.rod((0, -0.29, 0.84), (0, -0.44, 1.10), 0.05, 0.035, "FurSub", 5)
	Hd.rod((0, -0.36, 1.22), (0, -0.61, 1.11), 0, 0, "Fur", 7, spec=[(0, 0.07, 0.075), (0.35, 0.08, 0.08), (1, 0.035, 0.035)])
	Hd.box((0, -0.612, 1.118), (0.036, 0.025, 0.026), "Nose")
	for sx in (-1, 1):
		Hd.rod((sx * 0.07, -0.40, 1.27), (sx * 0.17, -0.38, 1.31), 0.04, 0.012, "Fur", 5, flat=0.45)
		Hd.box((sx * 0.062, -0.47, 1.205), (0.022, 0.02, 0.02), "Eye")
		beam = [(sx * 0.04, -0.40, 1.29), (sx * 0.11, -0.37, 1.43), (sx * 0.16, -0.31, 1.55), (sx * 0.14, -0.25, 1.66)]
		for a, b in zip(beam, beam[1:]):
			Hd.rod(a, b, 0.022, 0.017, "Antler", 5)
		for a, b in [((sx * 0.105, -0.375, 1.42), (sx * 0.09, -0.48, 1.50)), ((sx * 0.155, -0.32, 1.53), (sx * 0.15, -0.42, 1.63)),
		             ((sx * 0.15, -0.28, 1.61), (sx * 0.22, -0.27, 1.71))]:
			Hd.rod(a, b, 0.016, 0.004, "Antler", 4)
	part("Tail1").rod((0, 0.46, 0.86), (0, 0.52, 0.79), 0.042, 0.03, "FurSub", 5, flat=0.5)


DEER = dict(
	key="Deer", title="사슴", kind="herbivore", fur=(8, 9),
	hips=(0, 0.26, 0.80), chest=(0, -0.04, 0.82), neck=(0, -0.28, 0.90), head=(0, -0.40, 1.18),
	tail=[(0, 0.46, 0.86)],
	front=((0.10, -0.26, 0.76), (0.10, -0.16, 0.50), (0.10, -0.24, 0.18), (0.10, -0.26, 0.0)),
	hind=((0.10, 0.30, 0.76), (0.10, 0.20, 0.52), (0.10, 0.36, 0.22), (0.10, 0.32, 0.0)),
	front_r=(0.06, 0.04, 0.033, 0.026, 0.024), front_top=(0.075, 0.11, 0.13),
	hind_r=(0.075, 0.045, 0.033, 0.024, 0.024), hind_top=(0.085, 0.13, 0.14),
	foot="hoof", foot_size=(0.028, 0.0, 0.045), foot_mat="Hoof", body=deer_body,
	walk=dict(frames=34, stride=0.25), tail_sway=8.0, tail_rest=10.0, nod=5.0,
	run=dict(frames=14, duty=0.30, stride=0.27, contacts={"HL": 0.0, "HR": 0.08, "FR": 0.42, "FL": 0.52}),
	flex=10.0, bob_run=0.07, tail_run=25.0, run_neck=6.0, look=25.0,
	jump=dict(frames=34, H=0.70, style="leap", pitch=0.8), turn=(30, 54), idle="look",
)


# ── 양 ──

def sheep_body(part):
	H, C, N, Hd = part("Hips"), part("Chest"), part("Neck"), part("Head")
	H.sphere((0, 0.18, 0.56), (0.24, 0.25, 0.21), "Wool", 8, 5, jit=0.10)
	for p, r in [((0.14, 0.26, 0.62), 0.10), ((-0.14, 0.26, 0.62), 0.10), ((0, 0.34, 0.60), 0.11), ((0, 0.16, 0.74), 0.11)]:
		H.sphere(p, (r, r, r * 0.9), "Wool", 6, 3, jit=0.15)
	C.sphere((0, -0.08, 0.58), (0.25, 0.24, 0.23), "Wool", 8, 5, jit=0.10)
	for p, r in [((0, -0.16, 0.74), 0.10), ((0.15, -0.04, 0.68), 0.10), ((-0.15, -0.04, 0.68), 0.10), ((0, -0.24, 0.62), 0.11)]:
		C.sphere(p, (r, r, r * 0.9), "Wool", 6, 3, jit=0.15)
	N.rod((0, -0.22, 0.62), (0, -0.33, 0.71), 0.085, 0.075, "FurSub", 6)
	Hd.rod((0, -0.28, 0.76), (0, -0.49, 0.65), 0, 0, "FurSub", 7, spec=[(0, 0.075, 0.08), (0.5, 0.07, 0.07), (1, 0.045, 0.048)])
	Hd.sphere((0, -0.31, 0.80), (0.085, 0.075, 0.055), "Wool", 6, 3, jit=0.15)
	Hd.box((0, -0.49, 0.66), (0.03, 0.02, 0.02), "Nose")
	for sx in (-1, 1):
		Hd.rod((sx * 0.07, -0.32, 0.76), (sx * 0.15, -0.31, 0.72), 0.036, 0.014, "FurSub", 5, flat=0.4)
		Hd.box((sx * 0.056, -0.385, 0.75), (0.022, 0.02, 0.02), "Eye")
	part("Tail1").sphere((0, 0.44, 0.56), (0.05, 0.05, 0.06), "Wool", 6, 3, jit=0.12)


SHEEP = dict(
	key="Sheep", title="양", kind="herbivore", fur=(9, 10),
	hips=(0, 0.20, 0.52), chest=(0, -0.04, 0.54), neck=(0, -0.24, 0.60), head=(0, -0.32, 0.68),
	tail=[(0, 0.42, 0.58)],
	front=((0.11, -0.22, 0.40), (0.11, -0.165, 0.27), (0.11, -0.20, 0.10), (0.11, -0.22, 0.0)),
	hind=((0.11, 0.24, 0.40), (0.11, 0.18, 0.28), (0.11, 0.27, 0.11), (0.11, 0.25, 0.0)),
	front_r=(0.045, 0.035, 0.03, 0.025, 0.025), front_top=(0.05, 0.06, 0.06),
	hind_r=(0.05, 0.035, 0.03, 0.025, 0.025), hind_top=(0.055, 0.065, 0.065),
	foot="hoof", foot_size=(0.03, 0.0, 0.045), foot_mat="Hoof", leg_mat="FurSub", body=sheep_body,
	walk=dict(frames=30, stride=0.17), tail_sway=10.0, nod=4.0,
	# 양의 구보(canter) — 세 박자: 왼뒤, (오른뒤 + 왼앞), 오른앞
	run=dict(frames=14, duty=0.38, stride=0.19, contacts={"HL": 0.0, "HR": 0.30, "FL": 0.30, "FR": 0.60}),
	flex=6.0, bob_run=0.06, tail_run=10.0, run_neck=0.0, graze=55.0,
	jump=dict(frames=26, H=0.32, style="pronk"), turn=(30, 54), idle="graze",
)


# ── 닭 (두 발) ──

HEN = dict(key="Hen", title="닭", kind="herbivore", fur=(12, 13))


def hen_bones():
	bones = [("Root", None, (0, 0, 0)),
	         ("Body", "Root", (0, 0.02, 0.24)),
	         ("Neck", "Body", (0, -0.08, 0.30)),
	         ("Head", "Neck", (0, -0.10, 0.40))]
	HEN["contact"] = {}
	for side, sx in (("R", -1.0), ("L", 1.0)):
		bones += [("Wing." + side, "Body", (sx * 0.085, -0.03, 0.29)),
		          ("LegUpper." + side, "Body", (sx * 0.05, 0.03, 0.20)),
		          ("LegLower." + side, "LegUpper." + side, (sx * 0.05, -0.02, 0.15)),
		          ("Foot." + side, "LegLower." + side, (sx * 0.05, 0.02, 0.07))]
		HEN["contact"][side] = (sx * 0.05, 0.01, 0.0)
	return bones


def hen_parts(part):
	B, N, Hd = part("Body"), part("Neck"), part("Head")
	B.rod((0, 0.17, 0.31), (0, -0.11, 0.26), 0, 0, "Fur", 8,
	      spec=[(0, 0.035, 0.035), (0.3, 0.10, 0.10, 0, 0.01), (0.7, 0.11, 0.11, 0, 0.01), (1, 0.07, 0.07)])
	B.rod((0, 0.13, 0.31), (0, 0.20, 0.44), 0.05, 0.02, "Fur", 5, flat=0.3)
	B.rod((0, 0.14, 0.30), (0, 0.23, 0.39), 0.045, 0.015, "FurSub", 5, flat=0.3)
	N.rod((0, -0.07, 0.28), (0, -0.10, 0.41), 0.05, 0.042, "Fur", 6)
	Hd.sphere((0, -0.11, 0.435), (0.042, 0.045, 0.045), "Fur", 7, 4)
	Hd.rod((0, -0.145, 0.43), (0, -0.19, 0.42), 0.018, 0.0, "BeakYellow", 4)
	for p, r in [((0, -0.125, 0.485), 0.018), ((0, -0.105, 0.492), 0.02), ((0, -0.085, 0.482), 0.016)]:
		Hd.sphere(p, (0.008, r, r), "Comb", 5, 3)
	Hd.sphere((0, -0.145, 0.40), (0.008, 0.012, 0.016), "Comb", 5, 3)
	for sx in (-1, 1):
		Hd.box((sx * 0.036, -0.13, 0.445), (0.012, 0.012, 0.012), "Eye")
	for side, sx in (("R", -1.0), ("L", 1.0)):
		part("Wing." + side).rod((sx * 0.09, -0.05, 0.29), (sx * 0.10, 0.12, 0.27), 0, 0, "FurSub", 5,
		                          spec=[(0, 0.012, 0.04), (0.4, 0.015, 0.07), (1, 0.008, 0.02)])
		hip, knee, ankle = (sx * 0.05, 0.03, 0.20), (sx * 0.05, -0.02, 0.15), (sx * 0.05, 0.02, 0.07)
		up = part("LegUpper." + side)
		up.sphere(hip, (0.045, 0.05, 0.05), "Fur", 6, 3)
		up.rod(hip, knee, 0.03, 0.026, "Fur", 5)
		lo = part("LegLower." + side)
		mid = (sx * 0.05, 0.0, 0.11)
		lo.rod(knee, mid, 0.026, 0.018, "Fur", 5)
		lo.rod(mid, ankle, 0.013, 0.011, "BeakYellow", 5)
		ft = part("Foot." + side)
		ft.rod(ankle, (sx * 0.05, 0.005, 0.012), 0.011, 0.01, "BeakYellow", 5)
		base = (sx * 0.05, 0.005, 0.008)
		for dx, dy in ((-0.025, -0.055), (0.0, -0.068), (0.025, -0.055), (0.0, 0.035)):
			ft.rod(base, (sx * 0.05 + dx, 0.005 + dy, 0.004), 0.008, 0.005, "BeakYellow", 4)


# ═══ 조립 ═══════════════════════════════════════════════════════════════

QUADS = {"Wolf": WOLF, "Bear": BEAR, "Boar": BOAR, "Rat": RAT, "Deer": DEER, "Sheep": SHEEP}


def build(Mesh):
	"""짐승마다 (설정, 뼈 목록, {뼈: 메시}) — 메시 이름은 Mob_<짐승>_<뼈>(점은 _로)."""
	out = []
	for key in MOB_ORDER:
		parts = {}

		def part(bone, key=key, parts=parts):
			if bone not in parts:
				parts[bone] = Mesh("Mob_%s_%s" % (key, bone.replace(".", "_")))
			return parts[bone]
		if key == "Hen":
			c = HEN
			bones = hen_bones()
			hen_parts(part)
		else:
			c = QUADS[key]
			bones = quad_bones(c)
			c["body"](part)
			quad_legs(part, c)
		out.append((c, bones, parts))
	return out

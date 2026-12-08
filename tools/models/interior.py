#
# 집 안 — 가구와, 속이 빈 집 조각.
#
# build_models.py가 불러 쓴다. 명세는 SimpleGame/Models/Interior/README.md.
#
#   가구  Int_*  (Interior/)   바닥 크기 · 높이는 명세의 표를 넘지 않는다(check_furniture가 잰다)
#   집    Bld_House_<WxD>_Shell / _Front_L·C·R / _Roof  (+ _Ruined_…)  (Building/)
#         세 조각을 겹치면 지금의 Bld_House_<WxD>와 바깥 모양이 같다. 안은 비어 있고 나무 마루가 깔렸다
#
# 좌표(Blender 안): Z 위, 앞 -Y = 방 안쪽(명세의 +Z), 뒤 +Y = 벽 쪽(명세의 −Z). 원점 = 바닥 면 가운데.
#

import math
import random
import zlib

from mathutils import Matrix

TAU = math.tau

# 벽 안쪽 면 — 게임의 충돌 벽(World::kHouseWallPixels = 6px)과 같은 자리. 발자국 가장자리에서 0.1875 안쪽
WALL_IN = 6.0 / 32.0
# 문 자리 폭 — World::kHouseDoorPixels = 26px
DOOR_HALF = 26.0 / 32.0 / 2.0
DOOR_TOP = 1.12          # 문 구멍의 윗변(Bld_House_Door의 문틀 위 들보 밑)
FLOOR_TOP = 0.16         # 방바닥 — Interior::kFloorHeight
RUIN_LOW = 1.15          # 폐가의 무너진 쪽 벽 높이(지금 폐가와 같다)


def rot(axis, deg):
	return Matrix.Rotation(math.radians(deg), 4, axis)


def at(x, y, z):
	return Matrix.Translation((x, y, z))


# ═══ 가구 ════════════════════════════════════════════════════════════════

def int_bed(m):
	# 머리맡이 −X. 머리판은 높고 발판은 낮다. 넓은 이불은 Cloth_Main(그 집 사람의 빛깔)
	for x in (-0.52, 0.52):
		for y in (-0.27, 0.27):
			h = 0.50 if x < 0 else 0.30
			m.box((x, y, h / 2), (0.06, 0.06, h), "WoodDark")
	m.box((-0.52, 0.0, 0.33), (0.04, 0.50, 0.30), "WoodDark")
	m.box((-0.52, 0.0, 0.51), (0.06, 0.60, 0.04), "WoodDark")
	m.box((0.52, 0.0, 0.20), (0.04, 0.50, 0.16), "WoodDark")
	for y in (-0.27, 0.27):
		m.box((0.0, y, 0.16), (1.0, 0.04, 0.10), "Wood")
	m.box((0.02, 0.0, 0.245), (0.98, 0.52, 0.09), "Paper", taper=(0.98, 0.97))
	m.sphere((-0.38, 0.0, 0.31), (0.09, 0.19, 0.045), "Paper", 6, 3)
	m.box((0.15, 0.0, 0.31), (0.74, 0.56, 0.06), "Cloth_Main", taper=(0.99, 0.97))
	m.box((-0.21, 0.0, 0.345), (0.07, 0.56, 0.035), "Cloth_Main")


def int_table(m):
	m.box((0.0, 0.0, 0.43), (0.62, 0.46, 0.06), "Wood", taper=(0.97, 0.96))
	for x in (-0.26, 0.26):
		for y in (-0.18, 0.18):
			m.rod((x, y, 0.0), (x * 0.98, y * 0.98, 0.40), 0.03, 0.024, "WoodDark", 4)
	for y in (-0.18, 0.18):
		m.box((0.0, y, 0.12), (0.50, 0.025, 0.03), "WoodDark")
	# 그릇(앞쪽) · 초(뒤쪽) — 2D 임시 상자와 같은 자리
	m.tube([(0.46, 0.04, 0.04, -0.12, -0.06), (0.47, 0.06, 0.06, -0.12, -0.06), (0.50, 0.075, 0.075, -0.12, -0.06)], "Bronze", 8)
	m.tube([(0.46, 0.045, 0.045, 0.12, 0.06), (0.475, 0.04, 0.04, 0.12, 0.06)], "Bronze", 6)
	m.tube([(0.475, 0.022, 0.022, 0.12, 0.06), (0.56, 0.02, 0.02, 0.12, 0.06)], "Paper", 6)
	# 촛불 — 손가락만 하게
	m.tube([(0.56, 0.012, 0.012, 0.12, 0.06), (0.575, 0.016, 0.016, 0.12, 0.06), (0.61, 0.0, 0.0, 0.12, 0.06)], "Flame", 5)


def int_chair(m):
	# 등받이가 뒤(+Y = 명세의 −Z), 앞의 식탁을 본다
	# 뒷다리가 그대로 솟아 등받이 기둥이 된다(삼각형 80개 안)
	m.box((0.0, 0.0, 0.24), (0.26, 0.26, 0.04), "Wood")
	for x in (-0.1, 0.1):
		m.rod((x, -0.1, 0.0), (x, -0.1, 0.22), 0.02, 0.018, "WoodDark", 4)
		m.rod((x, 0.105, 0.0), (x, 0.11, 0.58), 0.02, 0.018, "WoodDark", 4)
	m.box((0.0, 0.11, 0.48), (0.22, 0.025, 0.14), "Wood")


def int_shelf(m):
	# 등이 벽(+Y), 열린 쪽이 방(-Y)
	m.box((0.0, 0.12, 0.475), (0.84, 0.04, 0.95), "WoodDark")
	for sx in (-1, 1):
		m.box((sx * 0.40, 0.0, 0.475), (0.04, 0.28, 0.95), "Wood")
	for z in (0.02, 0.32, 0.62, 0.91):
		m.box((0.0, 0.0, z), (0.76, 0.27, 0.04), "Wood")
	m.box((0.0, 0.0, 0.97), (0.84, 0.28, 0.04), "WoodDark")
	# 아랫칸 — 자루와 작은 상자
	m.sphere((0.2, 0.0, 0.12), (0.11, 0.08, 0.08), "Supply", 6, 3, jit=0.12)
	m.box((-0.2, 0.0, 0.11), (0.14, 0.14, 0.14), "Wood")
	# 둘째 칸 — 약병 · 유리병
	m.tube([(0.34, 0.045, 0.045, -0.25, 0.0), (0.40, 0.05, 0.05, -0.25, 0.0), (0.43, 0.02, 0.02, -0.25, 0.0),
	        (0.47, 0.02, 0.02, -0.25, 0.0)], "Potion", 6)
	m.tube([(0.47, 0.018, 0.018, -0.25, 0.0), (0.49, 0.018, 0.018, -0.25, 0.0)], "Wood", 5)
	m.tube([(0.34, 0.04, 0.04, -0.08, 0.0), (0.44, 0.045, 0.045, -0.08, 0.0)], "Glass", 6)
	m.tube([(0.44, 0.048, 0.048, -0.08, 0.0), (0.455, 0.048, 0.048, -0.08, 0.0)], "Wood", 6)
	# 셋째 칸 — 책 셋과 두루마리
	for x, h in ((0.12, 0.18), (0.18, 0.16), (0.24, 0.20)):
		m.box((x, 0.0, 0.64 + h / 2), (0.05, 0.16, h), "Leather")
	m.rod((-0.30, 0.0, 0.67), (-0.12, 0.0, 0.67), 0.028, 0.028, "Paper", 6)


def hearth(m, lit):
	# 화덕 — 불이 타든 식든 돌의 모양은 같다. 아궁이가 방(-Y), 등이 벽(+Y)
	m.box((0.0, 0.0, 0.06), (0.64, 0.40, 0.12), "StoneDark", taper=(0.98, 0.97))
	for sx in (-1, 1):
		m.box((sx * 0.25, 0.0, 0.345), (0.14, 0.36, 0.45), "Stone", taper=(0.96, 0.96))
	m.box((0.0, 0.15, 0.345), (0.36, 0.10, 0.45), "StoneDark")
	m.box((0.0, 0.0, 0.635), (0.64, 0.40, 0.13), "Stone")
	m.box((0.0, 0.05, 0.97), (0.40, 0.26, 0.55), "Stone", taper=(0.85, 0.9))
	m.box((0.0, 0.05, 1.265), (0.36, 0.25, 0.04), "StoneDark")
	for (x, z, s) in ((-0.25, 0.30, 0.05), (0.25, 0.46, 0.045), (0.1, 0.66, 0.05), (-0.16, 0.62, 0.04)):
		m.box((x, -0.188, z), (s * 1.6, 0.02, s), "StoneDark")      # 앞면에 도드라진 돌 — 깊이 0.40 안에
	m.rod((-0.10, -0.02, 0.15), (0.10, 0.04, 0.15), 0.025, 0.025, "WoodDark", 5)
	m.rod((-0.09, 0.05, 0.16), (0.11, -0.02, 0.17), 0.022, 0.022, "WoodDark", 5)
	if lit:
		m.tube([(0.16, 0.07, 0.04, 0.0, 0.0), (0.22, 0.06, 0.035, 0.0, 0.0), (0.32, 0.0, 0.0, 0.01, 0.0)], "Flame", 5, jit=0.15)
		m.tube([(0.16, 0.035, 0.02, 0.0, -0.01), (0.27, 0.0, 0.0, 0.0, -0.01)], "FlameCore", 4)
	else:
		m.tube([(0.12, 0.14, 0.08), (0.145, 0.10, 0.06)], "Dust", 7, jit=0.1)


def int_rug(m):
	m.box((0.0, 0.0, 0.006), (1.20, 0.66, 0.012), "Cloth_Sub")
	m.box((0.0, 0.0, 0.016), (1.08, 0.54, 0.008), "Cloth_Main")
	m.tube([(0.020, 0.30, 0.16), (0.024, 0.28, 0.14)], "Cloth_Sub", 4, phase=0.0)


# ── 다음 단계 가구(배치 코드는 아직 없다) ──

def int_counter(m):
	m.box((0.0, 0.0, 0.21), (0.96, 0.36, 0.42), "Wood")
	m.box((0.0, 0.0, 0.44), (1.0, 0.40, 0.04), "WoodDark")
	for x in (-0.24, 0.24):
		m.box((x, -0.185, 0.21), (0.03, 0.01, 0.38), "WoodDark")
	m.box((0.0, -0.185, 0.06), (0.92, 0.01, 0.04), "WoodDark")
	m.box((-0.32, 0.03, 0.51), (0.16, 0.14, 0.10), "Wood")
	m.box((-0.32, 0.03, 0.555), (0.17, 0.15, 0.012), "WoodDark")
	for x, mat in ((-0.06, "Potion"), (0.04, "Oil"), (0.13, "Glass")):
		m.tube([(0.46, 0.035, 0.035, x, 0.0), (0.53, 0.04, 0.04, x, 0.0), (0.56, 0.015, 0.015, x, 0.0), (0.59, 0.015, 0.015, x, 0.0)], mat, 6)
	for k in range(3):
		m.tube([(0.46 + k * 0.012, 0.035, 0.035, 0.32, -0.04), (0.47 + k * 0.012, 0.035, 0.035, 0.32, -0.04)], "Gold", 8)


def int_anvil(m):
	m.tube([(0.0, 0.13, 0.12), (0.25, 0.11, 0.10)], "Bark", 7, jit=0.06)
	m.tube([(0.25, 0.10, 0.09), (0.26, 0.09, 0.08)], "Wood", 7)
	m.box((0.0, 0.0, 0.29), (0.14, 0.12, 0.08), "Metal", taper=(0.8, 0.8))
	m.box((0.0, 0.0, 0.345), (0.10, 0.09, 0.03), "Metal")
	m.box((0.02, 0.0, 0.40), (0.30, 0.13, 0.08), "Metal", taper=(1.0, 0.95))
	m.rod((-0.13, 0.0, 0.405), (-0.222, 0.0, 0.415), 0.04, 0.0, "Metal", 5)


def int_weapon_rack(m):
	for sx in (-1, 1):
		m.box((sx * 0.32, 0.07, 0.48), (0.05, 0.05, 0.96), "WoodDark")
	for z in (0.25, 0.75):
		m.box((0.0, 0.07, z), (0.70, 0.04, 0.05), "Wood")
	# 창
	m.rod((-0.2, 0.0, 0.02), (-0.2, 0.0, 0.90), 0.015, 0.013, "Wood", 5)
	m.tube([(0.90, 0.03, 0.01, -0.2, 0.0), (0.93, 0.032, 0.01, -0.2, 0.0), (0.99, 0.0, 0.0, -0.2, 0.0)], "Steel", 4, phase=0.0)
	# 칼(칼끝이 아래)
	m.tube([(0.30, 0.0, 0.0, -0.02, 0.0), (0.36, 0.03, 0.008, -0.02, 0.0), (0.76, 0.026, 0.007, -0.02, 0.0)], "Steel", 4, phase=0.0)
	m.box((-0.02, 0.0, 0.775), (0.13, 0.03, 0.03), "Metal")
	m.rod((-0.02, 0.0, 0.79), (-0.02, 0.0, 0.88), 0.016, 0.016, "Leather", 5)
	m.sphere((-0.02, 0.0, 0.895), (0.022, 0.022, 0.022), "Metal", 5, 3)
	# 둥근 방패
	m.rod((0.18, 0.03, 0.55), (0.18, -0.05, 0.55), 0.14, 0.14, "Wood", 10)
	m.rod((0.18, -0.05, 0.55), (0.18, -0.07, 0.55), 0.045, 0.045, "Metal", 8)
	m.rod((0.18, 0.04, 0.55), (0.18, 0.025, 0.55), 0.15, 0.15, "Metal", 10)


def int_herb_rack(m):
	for sx in (-1, 1):
		m.box((sx * 0.32, 0.0, 0.475), (0.05, 0.05, 0.95), "WoodDark")
		m.box((sx * 0.32, 0.0, 0.02), (0.06, 0.22, 0.04), "WoodDark")
	for z in (0.90, 0.56):
		m.rod((-0.33, 0.0, z), (0.33, 0.0, z), 0.02, 0.02, "Wood", 5)
	k = 0
	for z, xs in ((0.90, (-0.22, -0.08, 0.06, 0.2)), (0.56, (-0.18, -0.02, 0.15))):
		for x in xs:
			mat = ("Leaf", "LeafDry", "Flower", "LeafDry")[k % 4]
			m.rod((x, 0.0, z - 0.01), (x, 0.0, z - 0.07), 0.006, 0.006, "Rope", 3)
			m.tube([(z - 0.24, 0.0, 0.0, x, 0.0), (z - 0.12, 0.045, 0.04, x, 0.0), (z - 0.07, 0.025, 0.025, x, 0.0)], mat, 5, jit=0.15)
			k += 1
	m.tube([(0.04, 0.08, 0.07, 0.12, -0.02), (0.18, 0.10, 0.09, 0.12, -0.02)], "Wood", 8)
	m.sphere((0.12, -0.02, 0.19), (0.07, 0.06, 0.04), "Leaf", 5, 3, jit=0.2)


def int_desk(m):
	m.box((0.0, 0.0, 0.44), (0.70, 0.40, 0.04), "Wood")
	for x in (-0.31, 0.31):
		for y in (-0.16, 0.16):
			m.box((x, y, 0.21), (0.04, 0.04, 0.42), "WoodDark")
	m.box((-0.18, 0.0, 0.37), (0.28, 0.34, 0.10), "WoodDark")
	m.sphere((-0.18, -0.175, 0.37), (0.015, 0.012, 0.015), "Metal", 5, 3)
	# 펼친 책
	m.box((0.08, -0.03, 0.465), (0.30, 0.20, 0.01), "Leather")
	for sx in (-1, 1):
		p = (0.08 + sx * 0.072, -0.03, 0.478)
		m.box(p, (0.14, 0.18, 0.012), "Paper", M=at(*p) @ rot("Y", -sx * 6) @ at(-p[0], -p[1], -p[2]))
	m.rod((-0.28, 0.10, 0.48), (-0.10, 0.10, 0.48), 0.02, 0.02, "Paper", 6)
	# 잉크병과 깃펜
	m.tube([(0.46, 0.028, 0.028, 0.26, 0.1), (0.50, 0.03, 0.03, 0.26, 0.1), (0.52, 0.015, 0.015, 0.26, 0.1)], "Eye", 6)
	m.slab([(0.262, 0.1, 0.51), (0.27, 0.1, 0.51), (0.30, 0.12, 0.60), (0.285, 0.12, 0.60)], (0.0, 0.004, 0.0), "Paper")


def int_cauldron(m):
	for k in range(3):
		a = TAU * k / 3 + 0.5
		x, y = math.cos(a) * 0.12, math.sin(a) * 0.12
		m.rod((x * 1.2, y * 1.2, 0.005), (x, y, 0.10), 0.018, 0.02, "BombIron", 4)
	m.tube([(0.06, 0.0, 0.0), (0.08, 0.12, 0.12), (0.18, 0.18, 0.18), (0.29, 0.16, 0.16), (0.33, 0.17, 0.17)], "BombIron", 10)
	m.tube([(0.30, 0.15, 0.15), (0.335, 0.15, 0.15)], "Oil", 10)
	for sx in (-1, 1):
		m.rod((sx * 0.155, 0.0, 0.30), (sx * 0.185, 0.0, 0.34), 0.012, 0.012, "BombIron", 4)
	m.rod((0.05, 0.0, 0.32), (0.12, 0.06, 0.48), 0.012, 0.012, "Wood", 4)


def int_cradle(m):
	for y in (-0.13, 0.13):
		pts = [(x, y, 0.0128 + 0.06 * (x / 0.24) ** 2) for x in (-0.24, -0.12, 0.0, 0.12, 0.24)]   # 흔들 다리의 바닥이 0
		for a, b in zip(pts, pts[1:]):
			m.rod(a, b, 0.018, 0.018, "WoodDark", 4)
		for x in (-0.14, 0.14):
			m.box((x, y, 0.10), (0.03, 0.03, 0.12), "WoodDark")
	m.box((0.0, 0.0, 0.22), (0.44, 0.30, 0.16), "Wood", taper=(1.04, 1.04))
	m.box((0.02, 0.0, 0.305), (0.36, 0.25, 0.025), "Cloth_Main")
	m.sphere((-0.15, 0.0, 0.31), (0.05, 0.09, 0.025), "Paper", 5, 3)
	m.box((-0.225, 0.0, 0.33), (0.03, 0.30, 0.10), "WoodDark")


def int_wardrobe(m):
	for x in (-0.25, 0.25):
		for y in (-0.11, 0.11):
			m.box((x, y, 0.035), (0.05, 0.05, 0.07), "WoodDark")
	m.box((0.0, 0.0, 0.60), (0.58, 0.26, 1.06), "Wood")
	m.box((0.0, 0.0, 1.155), (0.60, 0.30, 0.05), "WoodDark")
	for sx in (-1, 1):
		m.box((sx * 0.135, -0.135, 0.60), (0.25, 0.012, 0.92), "WoodDark")
		m.box((sx * 0.135, -0.142, 0.60), (0.19, 0.006, 0.80), "Wood")
		m.sphere((sx * 0.03, -0.140, 0.62), (0.015, 0.008, 0.015), "Metal", 5, 3)


# 명세의 표 — (메시, 빚기, 가로 x, 깊이 z, 최대 높이). check_furniture가 이 값으로 잰다
FURNITURE = [
	("Int_Bed",         int_bed,                     1.10, 0.60, 0.55),
	("Int_Table",       int_table,                   0.62, 0.46, 1.30),
	("Int_Chair",       int_chair,                   0.26, 0.26, 0.60),
	("Int_Shelf",       int_shelf,                   0.84, 0.28, 1.00),
	("Int_Hearth",      lambda m: hearth(m, True),   0.64, 0.40, 1.30),
	("Int_HearthCold",  lambda m: hearth(m, False),  0.64, 0.40, 1.30),
	("Int_Rug",         int_rug,                     1.20, 0.66, 0.03),
	("Int_Counter",     int_counter,                 1.00, 0.40, 0.60),
	("Int_Anvil",       int_anvil,                   0.45, 0.30, 0.45),
	("Int_WeaponRack",  int_weapon_rack,             0.70, 0.20, 1.00),
	("Int_HerbRack",    int_herb_rack,               0.70, 0.25, 1.00),
	("Int_Desk",        int_desk,                    0.70, 0.40, 0.60),
	("Int_Cauldron",    int_cauldron,                0.40, 0.40, 0.50),
	("Int_Cradle",      int_cradle,                  0.50, 0.35, 0.40),
	("Int_Wardrobe",    int_wardrobe,                0.60, 0.30, 1.20),
]

# 명세 §2의 삼각형 예산(필수 가구만)
TRI_BUDGET = {"Int_Bed": 250, "Int_Table": 200, "Int_Chair": 80, "Int_Shelf": 300, "Int_Hearth": 250,
              "Int_HearthCold": 250, "Int_Rug": 40}

# 게임의 Furniture → 메시 (Interior.h 순서)
FURNITURE_KINDS = [
	("Bed", "Int_Bed"), ("Table", "Int_Table"), ("Chair", "Int_Chair"), ("Shelf", "Int_Shelf"),
	("Hearth", "Int_Hearth"), ("HearthCold", "Int_HearthCold"), ("Rug", "Int_Rug"),
	("Barrel", "Prp_Barrel"), ("Crate", "Prp_Crate"), ("Crates", "Prp_Crates"), ("Bench", "Prp_Bench"),
	("Supply", "Prp_Supply"), ("Rubble", "Prp_Rubble"),
]
FURNITURE_NEXT = ["Int_Counter", "Int_Anvil", "Int_WeaponRack", "Int_HerbRack", "Int_Desk", "Int_Cauldron",
                  "Int_Cradle", "Int_Wardrobe"]


# ═══ 속이 빈 집 ═════════════════════════════════════════════════════════
#
# 바깥 모양은 Bld_House_<WxD>(build_models.build_house)와 같다. 바깥 벽 면은 그대로 발자국에서 0.1 안쪽,
# 안쪽 면은 게임의 충돌 벽과 같은 0.1875 안쪽 — 그래서 눈에 보이는 벽 두께는 0.09다. 바깥 모양을 바꾸지 않으면서
# 가구 배치(Interior::Layout)가 벽 안쪽 면에 딱 붙도록 한 값이다.

def wall_profile(ruined, wx):
	"""벽 윗변 높이를 X 구간으로. 폐가는 오른쪽 위가 내려앉았다(지금 폐가와 같은 모양)."""
	if not ruined:
		return [(-wx, wx, 1.7)]
	return [(-wx, -0.1, 1.7), (-0.1, -0.05, RUIN_LOW), (-0.05, 0.15, RUIN_LOW + 0.28), (0.15, 0.35, RUIN_LOW + 0.16),
	        (0.35, 0.52, RUIN_LOW + 0.09), (0.52, wx, RUIN_LOW)]


def wall_runs(m, profile, x0, x1, y0, y1, z0, mat="Plaster"):
	"""X 구간 [x0, x1]의 벽을 높이 표대로 세운다. 두께는 Y 구간 [y0, y1]."""
	for (a, b, top) in profile:
		lo, hi = max(a, x0), min(b, x1)
		if hi - lo > 1e-4 and top - z0 > 1e-4:
			m.box(((lo + hi) / 2, (y0 + y1) / 2, (z0 + top) / 2), (hi - lo, y1 - y0, top - z0), mat)


def floor_and_trim(m, H, W, D, ruined):
	wx, wy = W / 2 - 0.1, D / 2 - 0.1
	ix, iy = W / 2 - WALL_IN, D / 2 - WALL_IN
	fx, fy = wx + 0.06, wy + 0.06
	# 받침 — 윗면 0.13까지는 통째로, 그 위 0.03은 벽 밑 둘레만 돌이고 안쪽은 나무 마루
	m.box((0.0, 0.0, 0.065), (2 * fx, 2 * fy, 0.13), "StoneDark")
	z = (0.13 + FLOOR_TOP) / 2
	h = FLOOR_TOP - 0.13
	m.box((0.0, (iy + fy) / 2, z), (2 * fx, fy - iy, h), "StoneDark")
	m.box((0.0, -(iy + fy) / 2, z), (2 * fx, fy - iy, h), "StoneDark")
	for sx in (-1, 1):
		m.box((sx * (ix + fx) / 2, 0.0, z), (fx - ix, 2 * iy, h), "StoneDark")
	n = max(2, int(round(2 * iy / 0.2)))
	depth = 2 * iy / n
	for k in range(n):
		y = -iy + depth * (k + 0.5)
		length = 2 * ix
		x = 0.0
		if ruined and k % 3 == 1:
			length *= 0.62      # 무너진 쪽 마루가 몇 장 빠졌다
			x = -ix + length / 2
		m.box((x, y, z), (length, depth - 0.012, h), "Wood")
	# 안쪽 벽의 걸레받이와 허리띠(잘린 벽 높이 0.62 아래에 보인다)
	for zc, th in ((FLOOR_TOP + 0.04, 0.08), (0.52, 0.04)):
		m.box((0.0, iy - 0.01, zc), (2 * ix, 0.02, th), "Timber")
		for sx in (-1, 1):
			m.box((sx * (ix - 0.01), 0.0, zc), (0.02, 2 * iy, th), "Timber")


def house_shell(H, W, D, ruined):
	"""뒷벽 · 옆벽 · 받침 · 마루 · 뼈대(앞벽 빼고). 지붕은 없다."""
	def build(m):
		wx, wy = W / 2 - 0.1, D / 2 - 0.1
		ix, iy = W / 2 - WALL_IN, D / 2 - WALL_IN
		t = 0.09
		floor_and_trim(m, H, W, D, ruined)
		prof = wall_profile(ruined, wx)
		wall_runs(m, prof, -wx, wx, iy, wy, FLOOR_TOP)                       # 뒷벽
		for sx in (-1, 1):                                                   # 옆벽
			top = 1.7 if (not ruined or sx < 0) else RUIN_LOW
			m.box((sx * (ix + wx) / 2, 0.0, (FLOOR_TOP + top) / 2), (wx - ix, 2 * wy, top - FLOOR_TOP), "Plaster")
		posts = [-wx + k * (2 * wx / W) for k in range(W + 1)]
		bays = [(a + b) / 2 for a, b in zip(posts, posts[1:])]
		if not ruined:
			h = 1.7
			for x in posts:                                                  # 뒷벽 기둥 · 네 모서리 기둥
				m.box((x, wy, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
			for x in (-wx, wx):
				m.box((x, -wy, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
				m.box((x, 0.0, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
			for z in (1.22, h - 0.05):
				m.box((0.0, wy, z), (2 * wx + t, t, 0.07), "Timber")
				for x in (-wx, wx):
					m.box((x, 0.0, z), (t, 2 * wy + t, 0.07), "Timber")
			for x in bays[::2]:
				m.box((x, wy + 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
			for x in (-wx, wx):
				sx = 1 if x > 0 else -1
				m.box((x + sx * 0.01, 0.0, 0.70), (0.05, 0.30, 0.28), "Window")
				m.box((x + sx * 0.03, 0.0, 0.545), (0.08, 0.36, 0.04), "Timber")
			return
		for x in posts:
			h = 1.7 if x < 0 else RUIN_LOW + 0.1
			m.box((x, wy, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
		m.box((-wx, -wy, (0.16 + 1.7) / 2), (t, t, 1.7 - 0.16), "Timber")
		m.box((wx, -wy, (0.16 + RUIN_LOW + 0.1) / 2), (t, t, RUIN_LOW + 0.1 - 0.16), "Timber")
		m.box((0.0, wy, 1.1), (2 * wx + t, t, 0.07), "Timber")
		m.box((-wx - 0.01, 0.0, 0.70), (0.05, 0.30, 0.28), "Window")
		# 무너진 지붕이 떨어진 잔해 — 지금 폐가와 같은 씨앗으로 같은 자리에
		m.rnd = random.Random(zlib.crc32(("Bld_House_%dx%d_Ruined" % (W, D)).encode()))
		for k in range(7):
			x = m.rnd.uniform(0.1, wx + 0.3)
			y = m.rnd.uniform(-wy - 0.25, -wy + 0.1)
			s = m.rnd.uniform(0.12, 0.22)
			m.sphere((x, y, s * 0.4), (s, s * 0.8, s * 0.6), m.rnd.choice(["StoneDark", "Rubble", "Plaster"]), 5, 3, jit=0.2)
		for k in range(4):
			x = m.rnd.uniform(0.3, wx + 0.2)
			m.slab([(x, -wy - 0.35, 0.03), (x + 0.32, -wy - 0.30, 0.03), (x + 0.30, -wy - 0.05, 0.10), (x - 0.02, -wy - 0.1, 0.10)],
			       (0, 0, 0.04), "Roof")
	return build


def house_front(H, W, D, door, ruined):
	"""앞벽 — 문 자리(폭 26px = 0.8125)가 뚫려 있다. door는 −1 · 0 · 1(문이 왼쪽 · 가운데 · 오른쪽)."""
	def build(m):
		wx, wy = W / 2 - 0.1, D / 2 - 0.1
		ix, iy = W / 2 - WALL_IN, D / 2 - WALL_IN
		t = 0.09
		dx = door * (W / 2 - 0.55)
		a, b = dx - DOOR_HALF, dx + DOOR_HALF
		prof = wall_profile(ruined, wx)
		wall_runs(m, prof, -wx, a, -wy, -iy, FLOOR_TOP)
		wall_runs(m, prof, b, wx, -wy, -iy, FLOOR_TOP)
		wall_runs(m, prof, a, b, -wy, -iy, DOOR_TOP)
		# 안쪽 걸레받이 · 허리띠 — 문 자리는 비운다
		for zc, th in ((FLOOR_TOP + 0.04, 0.08), (0.52, 0.04)):
			for lo, hi in ((-ix, a), (b, ix)):
				if hi - lo > 0.01:
					m.box(((lo + hi) / 2, -iy + 0.01, zc), (hi - lo, 0.02, th), "Timber")
		posts = [-wx + k * (2 * wx / W) for k in range(W + 1)]
		bays = [(x0 + x1) / 2 for x0, x1 in zip(posts, posts[1:])]
		for x in posts[1:-1]:                                                # 가운데 기둥 — 문 자리에서는 들보 위만
			h = 1.7 if (not ruined or x < 0) else RUIN_LOW + 0.1
			z0 = DOOR_TOP if (a - t / 2 < x < b + t / 2) else 0.16
			if h - z0 > 0.02:
				m.box((x, -wy, (z0 + h) / 2), (t, t, h - z0), "Timber")
		if not ruined:
			for z in (1.22, 1.65):
				m.box((0.0, -wy, z), (2 * wx + t, t, 0.07), "Timber")
			for x in bays:
				m.box((x, -wy - 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
				m.box((x, -wy - 0.03, 1.285), (0.36, 0.08, 0.04), "Timber")
		else:
			m.box((0.0, -wy, 1.1), (2 * wx + t, t, 0.07), "Timber")
			m.box((bays[0], -wy - 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
	return build


def house_roof(H, W, D, ruined):
	"""지붕 — 박공 · 지붕면 · 용마루 · 굴뚝. 들어가면 통째로 감춘다."""
	def build(m):
		wx, wy, X, Ye, Ez, Rz = H.house_dims(W, D)
		if not ruined:
			zs = Ez + (Rz - Ez) * (0.24 / Ye)
			gable = [(-wy, H.WALL_H - 0.01), (wy, H.WALL_H - 0.01), (wy, zs), (0.0, Rz - 0.02), (-wy, zs)]
			m.prism_x(gable, -wx, wx, "Plaster")
			H.roof_slab(m, -X, X, Ye, Ez, Rz, -1)
			H.roof_slab(m, -X, X, Ye, Ez, Rz, 1)
			H.roof_courses(m, X, Ye, Ez, Rz)
			m.box((0.0, 0.0, Rz + 0.08), (2 * X + 0.04, 0.12, 0.08), "Timber")
			cx = wx - 0.55
			m.box((cx, 0.25, (Rz + 0.3 + H.WALL_H) / 2), (0.32, 0.32, Rz + 0.3 - H.WALL_H), "StoneDark")
			m.box((cx, 0.25, Rz + 0.33), (0.38, 0.38, 0.06), "Stone")
			return
		tilt = at(-X, 0.0, Ez) @ rot("Y", -6) @ at(X, 0.0, -Ez)
		H.roof_slab(m, -X, -0.25, Ye, Ez, Rz - 0.25, -1, M=tilt)
		H.roof_slab(m, -X, -0.55, Ye, Ez, Rz - 0.25, 1, M=tilt)
		m.box((-X / 2 - 0.1, 0.0, Rz - 0.18), (X - 0.1, 0.12, 0.08), "Timber", M=tilt)
		m.box((0.45, -0.1, 0.95), (1.5, 0.11, 0.11), "Timber", M=at(0.45, -0.1, 0.95) @ rot("Y", 28) @ rot("Z", 18) @ at(-0.45, 0.1, -0.95))
		m.box((0.7, 0.2, 0.75), (1.2, 0.1, 0.1), "Timber", M=at(0.7, 0.2, 0.75) @ rot("Y", -35) @ rot("Z", -25) @ at(-0.7, -0.2, -0.75))
	return build


DOOR_SUFFIX = {-1: "L", 0: "C", 1: "R"}


def house_piece_names(W, D, ruined):
	base = "Bld_House_%dx%d%s" % (W, D, "_Ruined" if ruined else "")
	return {"shell": base + "_Shell", "roof": base + "_Roof",
	        "front": {d: "%s_Front_%s" % (base, s) for d, s in DOOR_SUFFIX.items()}}


def builders(H):
	"""(메시 이름, 분류 폴더, 빚는 함수). H = build_models 모듈(집의 치수 · 지붕 도구를 함께 쓴다)."""
	out = [(name, "Interior", fn) for name, fn, _, _, _ in FURNITURE]
	for (W, D) in H.HOUSE_SIZES:
		for ruined in (False, True):
			names = house_piece_names(W, D, ruined)
			out.append((names["shell"], "Building", house_shell(H, W, D, ruined)))
			for door, name in names["front"].items():
				out.append((name, "Building", house_front(H, W, D, door, ruined)))
			out.append((names["roof"], "Building", house_roof(H, W, D, ruined)))
	return out


def check_furniture(meshes):
	"""명세의 바닥 크기 · 높이를 넘는지, 원점이 바닥 면 가운데인지 잰다. meshes = {이름: Blender 메시}."""
	bad = []
	for name, _, sx, sz, hmax in FURNITURE:
		vs = [v.co for v in meshes[name].vertices]
		x0, x1 = min(v.x for v in vs), max(v.x for v in vs)
		y0, y1 = min(v.y for v in vs), max(v.y for v in vs)
		z0, z1 = min(v.z for v in vs), max(v.z for v in vs)
		eps = 0.003
		if x1 - x0 > sx + eps or max(abs(x0), abs(x1)) > sx / 2 + eps:
			bad.append("%s 가로 %.3f > %.2f" % (name, max(x1 - x0, 2 * max(abs(x0), abs(x1))), sx))
		if y1 - y0 > sz + eps or max(abs(y0), abs(y1)) > sz / 2 + eps:
			bad.append("%s 깊이 %.3f > %.2f" % (name, max(y1 - y0, 2 * max(abs(y0), abs(y1))), sz))
		if z1 > hmax + eps:
			bad.append("%s 높이 %.3f > %.2f" % (name, z1, hmax))
		if abs(z0) > eps:
			bad.append("%s 바닥이 0이 아니다(%.3f)" % (name, z0))
		tris = sum(len(p.vertices) - 2 for p in meshes[name].polygons)
		if name in TRI_BUDGET and tris > TRI_BUDGET[name]:
			bad.append("%s 삼각형 %d > %d" % (name, tris, TRI_BUDGET[name]))
	return bad


# ═══ 미리보기용 — 게임의 Interior::Layout을 그대로 옮긴 배치 ═════════════

def layout(W, D, door, side, hash_bits=0):
	"""(종류 키, x, z(명세 좌표 = 앞이 +), yaw(라디안)) 목록. 무너지지 않은 집."""
	halfW = W * 0.5 - WALL_IN
	back = -D * 0.5 + WALL_IN
	front = D * 0.5 - WALL_IN
	doorX = door * (W * 0.5 - 0.55)
	away = -door if door != 0 else -side
	out = []
	bedX = side * (halfW - 0.55)
	out.append(("Int_Bed", bedX, back + 0.3, math.pi if side > 0 else 0.0))
	hearthX = -side * (halfW - 0.32)
	out.append(("Int_Hearth", hearthX, back + 0.2, 0.0))
	gl = min(bedX, hearthX) + (0.55 if bedX < hearthX else 0.32)
	gr = max(bedX, hearthX) - (0.55 if bedX > hearthX else 0.32)
	if gr - gl >= 0.95:
		out.append(("Int_Shelf", (gl + gr) / 2, back + 0.14, 0.0))
	elif gr - gl >= 0.6:
		out.append(("Prp_Barrel", (gl + gr) / 2, back + 0.25, 0.0))
	out.append(("Int_Rug", 0.0, (back + 0.65 + front) / 2, 0.0))
	tx, tz = away * (halfW - 0.33), front - 0.3
	out.append(("Int_Table", tx, tz, 0.0))
	out.append(("Int_Chair", tx, tz - 0.38, 0.0))
	cx = -away * (halfW - 0.28)
	if abs(cx - doorX) > 26 * 0.5 / 32 + 0.4:
		out.append(("Prp_Barrel" if hash_bits & 4 else "Prp_Crates", cx, front - 0.28, 0.0))
	if D >= 3:
		out.append(("Prp_Bench", side * (halfW - 0.16), 0.05, side * math.pi * 0.5))
		if W >= 4:
			out.append(("Prp_Supply", -side * (halfW - 0.27), 0.0, 0.0))
	return out

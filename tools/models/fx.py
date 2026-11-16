#
# 발사체 · 효과 · 줍는 것 · 머리 위 표식 · 깊은 숲의 수관.
#
# build_models.py가 불러 쓴다. 지금 2D로 그리는 것(ActorsAllies.cpp · Art.cpp)을 그대로 옮겼다 —
# 크기는 2D의 픽셀을 32로 나눈 타일, 색은 같은 상수다.
#
# 3D 패스는 불투명하다(ModelRenderer에 알파가 없다). 그래서 2D에서 흐려지며 사라지던 효과는
# 작아지거나 땅으로 가라앉으며 사라지도록 모양을 잡았다. 색이 그때그때 바뀌는 효과(EffectActor의 tint)는
# Cloth_Main 재질로 빚었다 — ColorChoice.clothMainOverride로 아무 색이나 칠하고 ModelParams.glow로 빛낸다.
#
# 좌표(Blender 안): Z 위, 앞 -Y. 내보내면 Y 위, 앞 +Z.
#

import math

from mathutils import Matrix

TAU = math.tau


def rot(axis, deg):
	return Matrix.Rotation(math.radians(deg), 4, axis)


def at(x, y, z):
	return Matrix.Translation((x, y, z))


def octa(m, c, r, h, mat, M=None):
	"""마름모(팔면체). r = 가로 반지름, h = 위아래 반 높이."""
	x, y, z = c
	m.tube([(z - h, 0.0, 0.0, x, y), (z, r, r, x, y), (z + h, 0.0, 0.0, x, y)], mat, 4, M=M, phase=0.0)


# ═══ 발사체 — 원점 = 무게 중심, 앞(-Y) = 날아가는 쪽 ═══════════════════

def fx_ember(m):
	# 등불의 불씨 — 앞이 둥글고 뒤로 꼬리가 빠지는 불꽃, 앞머리에 흰 심지, 뒤로 튀는 불티 둘
	m.rod((0, -0.12, 0), (0, 0.34, 0), 0, 0, "Flame", 6,
	      spec=[(0.0, 0.0, 0.0), (0.15, 0.10, 0.10), (0.35, 0.11, 0.11), (1.0, 0.0, 0.0)])
	m.sphere((0, -0.10, 0), (0.065, 0.065, 0.065), "FlameCore", 6, 3)
	m.sphere((0, 0.42, 0.0), (0.035, 0.035, 0.035), "Flame", 5, 3)
	m.sphere((0, 0.52, 0.012), (0.025, 0.025, 0.025), "Flame", 4, 3)


def fx_stone(mat):
	def build(m):
		m.sphere((0, 0, 0), (0.11, 0.10, 0.09), mat, 6, 3, jit=0.18)
		m.sphere((-0.03, -0.04, 0.05), (0.04, 0.035, 0.03), mat, 5, 3, jit=0.2)
	return build


def fx_arrow(m):
	m.rod((0, 0.22, 0), (0, -0.20, 0), 0.012, 0.012, "Wood", 4)
	m.rod((0, -0.195, 0), (0, -0.28, 0), 0, 0, "Steel", 4, spec=[(0.0, 0.032, 0.012), (1.0, 0.0, 0.0)])
	for deg in (0.0, 90.0):
		m.slab([(0, 0.13, 0.0), (0, 0.22, 0.0), (0, 0.23, 0.05), (0, 0.17, 0.045)], (0.004, 0, 0), "Paper", M=rot("Y", deg))


def fx_bomb(m):
	m.sphere((0, 0, 0), (0.16, 0.16, 0.16), "BombIron", 8, 5)
	m.tube([(0.14, 0.05, 0.05), (0.18, 0.045, 0.045)], "Metal", 6)
	m.rod((0, 0, 0.17), (0.03, 0.02, 0.24), 0.012, 0.01, "Rope", 4)
	octa(m, (0.034, 0.022, 0.255), 0.035, 0.035, "FlameCore")


def fx_light(m):
	# 힐러의 빛 조각 — 금빛 낱알과 짧은 꼬리
	m.rod((0, -0.10, 0), (0, 0.36, 0), 0, 0, "Holy", 6,
	      spec=[(0.0, 0.0, 0.0), (0.2, 0.085, 0.085), (0.4, 0.07, 0.07), (1.0, 0.0, 0.0)])


def fx_fireball(m):
	# 마법사의 불덩이 — 보랏빛 겉불, 앞에 비치는 노란 속불, 뒤로 끌리는 불티
	m.sphere((0, 0, 0), (0.22, 0.22, 0.20), "Arcane", 7, 4, jit=0.18)
	m.sphere((0, -0.13, 0.0), (0.12, 0.12, 0.12), "ArcaneCore", 6, 3)
	m.sphere((0, 0.30, 0.0), (0.12, 0.12, 0.11), "Arcane", 6, 3, jit=0.2)
	m.sphere((0, 0.43, 0.02), (0.07, 0.07, 0.07), "Arcane", 5, 3, jit=0.2)


def fx_orb(m):
	# 종탑지기의 어둠 구슬 — 검보라 알맹이, 둘레를 도는 보랏빛 조각 여덟
	m.sphere((0, 0, 0), (0.15, 0.15, 0.15), "OrbCore", 8, 5)
	for k in range(8):
		a = TAU * k / 8
		octa(m, (math.cos(a) * 0.22, math.sin(a) * 0.22, 0.0), 0.035, 0.05, "OrbRim")


# ═══ 효과 — 원점 = 땅의 가운데. 반지름 1로 빚었으니 게임이 반지름(타일)만큼 늘린다 ═══

def fx_ring(m):
	# 땅에 퍼지는 고리 — 서른두 토막. 충격파 · 종소리 · 폭발 · 봉인이 함께 쓴다(Cloth_Main = 그때의 빛깔)
	n = 32
	seg = TAU / n * 1.02
	for k in range(n):
		a = TAU * k / n
		x, y = math.cos(a), math.sin(a)
		m.box((x, y, 0.02), (0.10, seg, 0.04), "Cloth_Main", M=at(x, y, 0.02) @ rot("Z", math.degrees(a)) @ at(-x, -y, -0.02))


def fx_slash(m):
	# 베는 궤적 — 2D처럼 화면에 서 있는 초승달. 카메라 쪽(-Y)을 보고 서 있고, 반지름 1,
	# 오른쪽(+X)을 가운데로 위아래 115도 펼쳤다. 2D의 m_Angle(오른쪽 0, 반시계 +)을 그대로
	# 카메라 축으로 돌려 쓰면 된다. 가운데가 두껍고 끝이 가늘다
	span = math.radians(115.0)
	n = 14
	pts = []
	for i in range(n + 1):
		u = i / n
		a = -span / 2 + span * u
		w = 0.02 + 0.14 * math.sin(math.pi * u)
		pts.append(((math.cos(a) * (1 - w / 2), math.sin(a) * (1 - w / 2)), (math.cos(a) * (1 + w / 2), math.sin(a) * (1 + w / 2))))
	for (i0, o0), (i1, o1) in zip(pts, pts[1:]):
		m.slab([(i0[0], 0.015, i0[1]), (o0[0], 0.015, o0[1]), (o1[0], 0.015, o1[1]), (i1[0], 0.015, i1[1])],
		       (0, -0.03, 0), "Cloth_Main")


def fx_burst(m):
	# 번쩍임 — 가시 돋친 별. 폭발과 종소리의 첫 순간(키웠다가 줄여 없앤다)
	m.sphere((0, 0, 0), (0.45, 0.45, 0.45), "Cloth_Main", 6, 3)
	for k in range(10):
		yaw = TAU * k / 5 + (0.4 if k >= 5 else 0.0)
		el = math.radians(25.0 if k < 5 else -20.0)
		d = (math.cos(el) * math.cos(yaw), math.cos(el) * math.sin(yaw), math.sin(el))
		m.rod((d[0] * 0.3, d[1] * 0.3, d[2] * 0.3), (d[0], d[1], d[2]), 0.12, 0.0, "Cloth_Main", 4)
	m.rod((0, 0, 0.3), (0, 0, 1.0), 0.12, 0.0, "Cloth_Main", 4)


def fx_blessing(m):
	# 기도의 빛 — 발밑의 금빛 고리와 위로 솟는 가는 빛줄기 여섯. 기둥을 통째로 세우면 불투명해서
	# 그 안의 사람이 가려지므로 줄기만 세운다
	for k in range(6):
		a = TAU * k / 6 + 0.3
		h = 1.6 + 0.8 * ((k * 7) % 5) / 4.0
		x, y = math.cos(a) * 0.35, math.sin(a) * 0.35
		m.rod((x, y, 0.0), (x, y, h), 0.028, 0.0, "Cloth_Main", 4)
	n = 16
	for k in range(n):
		a = TAU * k / n
		x, y = math.cos(a) * 0.45, math.sin(a) * 0.45
		m.box((x, y, 0.015), (0.06, 0.19, 0.03), "Cloth_Main", M=at(x, y, 0.015) @ rot("Z", math.degrees(a)) @ at(-x, -y, -0.015))


def fx_mote(m):
	# 떠오르는 빛 낱알 · 불티 하나
	octa(m, (0, 0, 0), 0.05, 0.06, "Cloth_Main")


def fx_puff(mat):
	def build(m):
		# 먼지 · 연기 · 독 안개 한 뭉치. 지름 1, 납작하다 — 게임이 늘리고 올리며 줄인다
		m.sphere((0, 0, 0.0), (0.5, 0.45, 0.32), mat, 7, 4, jit=0.16)
		m.sphere((0.2, 0.1, 0.12), (0.26, 0.24, 0.2), mat, 6, 3, jit=0.2)
		m.sphere((-0.22, -0.05, 0.08), (0.24, 0.22, 0.18), mat, 6, 3, jit=0.2)
	return build


def fx_rune(m):
	# 봉인의 글자 하나 — 선 글자. 고리를 따라 돈다(접선 방향으로 세운다)
	m.box((0, 0, 0.12), (0.025, 0.02, 0.24), "SealInk")
	m.box((0.035, 0, 0.18), (0.075, 0.02, 0.02), "SealInk", M=at(0.035, 0, 0.18) @ rot("Y", 35) @ at(-0.035, 0, -0.18))
	m.box((0.035, 0, 0.10), (0.075, 0.02, 0.02), "SealInk", M=at(0.035, 0, 0.10) @ rot("Y", 35) @ at(-0.035, 0, -0.10))
	m.box((-0.03, 0, 0.04), (0.06, 0.02, 0.02), "SealInk", M=at(-0.03, 0, 0.04) @ rot("Y", -40) @ at(0.03, 0, -0.04))


# ═══ 줍는 것 — 원점 = 물건의 가운데. 게임이 땅에서 0.22만큼 띄우고 오르내리며 돌린다 ═══

def pku_soul(m):
	octa(m, (0, 0, 0), 0.11, 0.14, "Soul")


def pku_heal(m):
	m.tube([(-0.12, 0.0, 0.0), (-0.11, 0.07, 0.07), (-0.04, 0.11, 0.11), (0.04, 0.10, 0.10), (0.08, 0.045, 0.045),
	        (0.13, 0.04, 0.04)], "Potion", 8)
	m.tube([(0.12, 0.034, 0.034), (0.17, 0.032, 0.032)], "Wood", 6)
	for y in (-0.112, 0.112):
		m.box((0, y, -0.02), (0.10, 0.012, 0.032), "Bandage")
		m.box((0, y, -0.02), (0.032, 0.012, 0.10), "Bandage")


def pku_weapon(m):
	# 짧은 칼이 비스듬히 서 있고, 둘레에 금빛 고리
	S = rot("Y", 40) @ at(0, 0, -0.08)
	m.tube([(0.03, 0.03, 0.008), (0.24, 0.026, 0.007), (0.30, 0.0, 0.0)], "Steel", 4, phase=0.0, M=S)
	m.box((0, 0, 0.02), (0.11, 0.03, 0.025), "Gold", M=S)
	m.rod((0, 0, 0.01), (0, 0, -0.07), 0.016, 0.016, "Wood", 5, M=S)
	m.sphere((0, 0, -0.08), (0.022, 0.022, 0.022), "Gold", 5, 3, M=S)
	n = 16
	for k in range(n):
		a = TAU * k / n
		x, z = math.cos(a) * 0.26, math.sin(a) * 0.26
		m.box((x, 0.0, z), (0.02, 0.012, 0.11), "Gold", M=at(x, 0, z) @ rot("Y", -math.degrees(a)) @ at(-x, 0, -z))


def pku_magnet(m):
	# 말굽 자석 — 아래가 둥글고 위로 벌어진다, 끝은 쇠
	for x in (-0.08, 0.08):
		m.rod((x, 0, -0.04), (x, 0, 0.10), 0.03, 0.03, "Magnet", 6)
		m.rod((x, 0, 0.10), (x, 0, 0.145), 0.031, 0.031, "Steel", 6)
	arc = [(-0.08 * math.cos(t), 0.0, -0.04 - 0.08 * math.sin(t)) for t in [math.radians(a) for a in (0, 45, 90, 135, 180)]]
	for a, b in zip(arc, arc[1:]):
		m.rod(a, b, 0.03, 0.03, "Magnet", 6)


def pku_gold(m):
	# 금화 한 닢 — 세로로 서서 돈다
	m.rod((0, 0.012, 0), (0, -0.012, 0), 0.11, 0.11, "Gold", 10)
	m.rod((0, -0.012, 0), (0, -0.018, 0), 0.06, 0.06, "GoldDark", 8)
	m.rod((0, 0.012, 0), (0, 0.018, 0), 0.06, 0.06, "GoldDark", 8)


# ═══ 머리 위 표식 — 원점 = 표식의 가운데, 앞(-Y)이 카메라를 본다 ═══

def ui_health_back(m):
	m.box((0, 0, 0), (0.82, 0.04, 0.15), "UiBack")


def ui_health_fill(m):
	# 원점이 왼쪽 끝 — 게임이 X로 (남은 체력 / 최대)만큼 늘이면 오른쪽에서 줄어든다
	m.box((0.375, -0.03, 0), (0.75, 0.03, 0.085), "Cloth_Main")


def ui_exclaim(m):
	m.rod((0, 0.03, 0), (0, 0.01, 0), 0.27, 0.27, "UiBack", 12)
	m.tube([(-0.06, 0.028, 0.02, 0.0, -0.02), (0.17, 0.05, 0.03, 0.0, -0.02)], "Cloth_Main", 6)
	m.sphere((0, -0.02, -0.15), (0.05, 0.03, 0.05), "Cloth_Main", 6, 3)


def ui_purse(m):
	# 훔친 돈주머니 — 누가 훔쳤는지 플레이어는 안다
	m.sphere((0, 0, -0.02), (0.20, 0.15, 0.19), "Wood", 7, 4, jit=0.08)
	m.tube([(0.14, 0.07, 0.06), (0.19, 0.06, 0.05)], "WoodDark", 6)
	m.tube([(0.19, 0.08, 0.07), (0.25, 0.0, 0.0)], "Wood", 6, jit=0.15)
	m.rod((0.05, -0.15, -0.03), (0.05, -0.17, -0.03), 0.07, 0.07, "Gold", 8)


def ui_talk_spark(m):
	# 말을 걸 수 있게 된 사람 머리 위의 불씨
	octa(m, (0, 0, 0), 0.07, 0.09, "Flame")
	octa(m, (0, -0.05, 0), 0.03, 0.04, "FlameCore")


# ═══ 깊은 숲의 수관 — 숲 칸 하나에 침엽수 하나(2D DrawCanopy와 같은 두 겹) ═══

def nat_canopy(variant):
	def build(m):
		lean = [(0.0, 0.0), (0.03, -0.02), (-0.02, 0.03)][variant]
		phase = [0.0, 0.45, 0.9][variant]
		tall = [1.0, 1.08, 0.94][variant]
		m.tube([(0.0, 0.47, 0.45), (0.18, 0.43, 0.41), (0.85 * tall, 0.0, 0.0, lean[0], lean[1])], "Canopy", 7,
		       jit=0.08, phase=phase)
		m.tube([(0.50 * tall, 0.34, 0.32, lean[0] * 0.6, lean[1] * 0.6), (0.62 * tall, 0.31, 0.30, lean[0] * 0.7, lean[1] * 0.7),
		        (1.22 * tall, 0.0, 0.0, lean[0] * 1.4, lean[1] * 1.4)], "CanopyLight", 7, jit=0.08, phase=phase + 0.3)
		if variant == 2:
			m.tube([(0.95, 0.20, 0.19, lean[0], lean[1]), (1.45, 0.0, 0.0, lean[0] * 1.6, lean[1] * 1.6)], "Canopy", 6, jit=0.1)
	return build


# ═══ 목록 ═══════════════════════════════════════════════════════════════

def builders():
	"""(메시 이름, 분류 폴더, 빚는 함수)"""
	out = [
		("Fx_Ember", "Effect", fx_ember),
		("Fx_Stone", "Effect", fx_stone("Stone")),
		("Fx_Stone_Angry", "Effect", fx_stone("StoneAngry")),
		("Fx_Arrow", "Effect", fx_arrow),
		("Fx_Bomb", "Effect", fx_bomb),
		("Fx_Light", "Effect", fx_light),
		("Fx_Fireball", "Effect", fx_fireball),
		("Fx_Orb", "Effect", fx_orb),
		("Fx_Ring", "Effect", fx_ring),
		("Fx_Slash", "Effect", fx_slash),
		("Fx_Burst", "Effect", fx_burst),
		("Fx_Blessing", "Effect", fx_blessing),
		("Fx_Mote", "Effect", fx_mote),
		("Fx_Puff_Dust", "Effect", fx_puff("Dust")),
		("Fx_Puff_Smoke", "Effect", fx_puff("Smoke")),
		("Fx_Puff_Poison", "Effect", fx_puff("Poison")),
		("Fx_Rune", "Effect", fx_rune),
		("Pku_Soul", "Pickup", pku_soul),
		("Pku_Heal", "Pickup", pku_heal),
		("Pku_Weapon", "Pickup", pku_weapon),
		("Pku_Magnet", "Pickup", pku_magnet),
		("Pku_Gold", "Pickup", pku_gold),
		("Ui_HealthBar_Back", "Marker", ui_health_back),
		("Ui_HealthBar_Fill", "Marker", ui_health_fill),
		("Ui_Exclaim", "Marker", ui_exclaim),
		("Ui_Purse", "Marker", ui_purse),
		("Ui_TalkSpark", "Marker", ui_talk_spark),
		("Nat_Canopy_A", "Nature", nat_canopy(0)),
		("Nat_Canopy_B", "Nature", nat_canopy(1)),
		("Nat_Canopy_C", "Nature", nat_canopy(2)),
	]
	return out


# parts.txt에 쓰는 표 — 게임의 종류 → 메시
PROJECTILES = [
	# 키        게임 쪽                         메시들
	("Ember",    "ProjectileActor",              ["Fx_Ember"]),
	("Orb",      "OrbActor",                     ["Fx_Orb"]),
	("Stone",    "ThrownActor::Kind::Stone",     ["Fx_Stone", "Fx_Stone_Angry"]),
	("Arrow",    "ThrownActor::Kind::Arrow",     ["Fx_Arrow"]),
	("Bomb",     "ThrownActor::Kind::Bomb",      ["Fx_Bomb"]),
	("Light",    "ThrownActor::Kind::Light",     ["Fx_Light"]),
	("Fireball", "ThrownActor::Kind::Fireball",  ["Fx_Fireball"]),
]
EFFECTS = [
	("Shockwave", "EffectActor::Kind::Shockwave", ["Fx_Ring", "Fx_Puff_Dust"]),
	("BellRing",  "EffectActor::Kind::BellRing",  ["Fx_Ring", "Fx_Burst"]),
	("Slash",     "EffectActor::Kind::Slash",     ["Fx_Slash"]),
	("Blast",     "EffectActor::Kind::Blast",     ["Fx_Burst", "Fx_Ring", "Fx_Puff_Smoke"]),
	("Blessing",  "EffectActor::Kind::Blessing",  ["Fx_Blessing", "Fx_Mote"]),
	("Poison",    "ZoneActor::Kind::Poison",      ["Fx_Puff_Poison"]),
	("Seal",      "ZoneActor::Kind::Seal",        ["Fx_Ring", "Fx_Rune"]),
]
PICKUPS = [
	# PickupKind 순서
	("Soul", "Pku_Soul"), ("Heal", "Pku_Heal"), ("Weapon", "Pku_Weapon"), ("Magnet", "Pku_Magnet"), ("Gold", "Pku_Gold"),
]
MARKERS = [
	("HealthBack", "Ui_HealthBar_Back"),
	("HealthFill", "Ui_HealthBar_Fill"),
	("Exclaim",    "Ui_Exclaim"),
	("Purse",      "Ui_Purse"),
	("TalkSpark",  "Ui_TalkSpark"),
]
CANOPY = ["Nat_Canopy_A", "Nat_Canopy_B", "Nat_Canopy_C"]

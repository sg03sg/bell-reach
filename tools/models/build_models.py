#
# 종소리가 닿는 곳까지 — 로우폴리 모델 생성기
#
# Blender 안에서 돈다. 메시를 손으로 빚지 않고 이 파일의 숫자로 만든다.
# 파트를 고치거나 늘리려면 여기를 고치고 다시 돌리면 된다.
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P tools/models/build_models.py
#   (미리보기 그림을 건너뛰려면 맨 뒤에  -- --no-render)
#
# 만드는 것
#   SimpleGame/Models/<분류>/<메시 이름>.obj   메시 하나에 파일 하나
#   SimpleGame/Models/materials.mtl            모든 OBJ가 함께 쓰는 재질
#   SimpleGame/Models/parts.txt                파트 목록 · 인덱스 · 팔레트 (이 스크립트가 쓴다)
#   SimpleGame/Models/Mob/<짐승>.obj            몹 하나에 파일 하나, 뼈마다 o 하나
#   SimpleGame/Models/Anim/<뼈대>.anim          뼈대 · 파트가 붙는 뼈 · 키프레임 클립 (rig.py)
#   art/models.blend                           Blender에서 열어 볼 원본 (아마추어 · 액션 포함)
#   SimpleGame/Models/GLB/<뼈대>.glb            리그 · 붙은 파트 · 클립 일곱 개를 담은 glTF (사람은 파트 전부)
#   SimpleGame/Models/GLB/Env_<분류>.glb        리그 없는 메시들 — 분류마다 하나, 메시마다 노드 하나
#   art/previews/*.jpg                         미리보기
#
# 읽는 것
#   SimpleGame/Models/npc_looks.txt            NPC마다 파트 인덱스 (손으로 고치는 데이터)
#
# 좌표 (Blender 안): Z 위, 캐릭터는 -Y를 본다, 1 = 타일 한 칸(32px), 원점 = 발밑 가운데.
# OBJ로 내보낼 때는 OpenGL 쪽에 맞춰 Y 위로 바꾼다 — (x, y, z) → (x, z, -y).
# 그러면 캐릭터는 +Z(카메라 쪽)를 보고, 캐릭터의 오른손은 -X에 있다.
#

import math
import os
import random
import sys
import zlib

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fx      # noqa: E402
import interior  # noqa: E402
import mobs    # noqa: E402
import rig     # noqa: E402
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT_MODELS = os.path.join(ROOT, "SimpleGame", "Models")
OUT_ART = os.path.join(ROOT, "art")
LOOKS_PATH = os.path.join(OUT_MODELS, "npc_looks.txt")
NO_RENDER = "--no-render" in sys.argv

TAU = math.tau


# ═══ 재질 ═══════════════════════════════════════════════════════════════
#
# 색은 Art.cpp의 팔레트에서 그대로 가져왔다. 게임은 이 색에 빛의 밝기를 곱해 그리므로
# 그 자체로는 어둡다. tint가 있는 재질은 NPC마다 팔레트 인덱스로 색을 갈아 끼운다.
# emit은 발광 세기(Art.cpp의 kGlow…). Window는 되찾은 마을에서만 켠다.
#
MATERIALS = {
	#  이름           색                      발광   갈아 끼우는 팔레트
	"Skin":        ((0.92, 0.74, 0.58), 0.0, "skin"),
	"Hair":        ((0.19, 0.14, 0.10), 0.0, "hair"),
	"Cloth_Main":  ((0.38, 0.31, 0.24), 0.0, "cloth"),
	"Cloth_Sub":   ((0.24, 0.21, 0.18), 0.0, "cloth"),
	"Eye":         ((0.05, 0.04, 0.04), 0.0, None),
	"Leather":     ((0.30, 0.20, 0.12), 0.0, None),
	"Metal":       ((0.40, 0.40, 0.42), 0.0, None),
	"Steel":       ((0.82, 0.84, 0.90), 0.0, None),
	"Wood":        ((0.34, 0.23, 0.14), 0.0, None),
	"WoodDark":    ((0.20, 0.14, 0.09), 0.0, None),
	"Rope":        ((0.45, 0.38, 0.26), 0.0, None),
	"Paper":       ((0.78, 0.72, 0.58), 0.0, None),
	"Glass":       ((0.55, 0.62, 0.66), 0.0, None),
	"Glow":        ((1.00, 0.82, 0.50), 8.0, None),
	"Flame":       ((1.00, 0.42, 0.14), 5.0, None),
	"FlameCore":   ((1.00, 0.92, 0.70), 9.0, None),
	"Bronze":      ((0.58, 0.44, 0.22), 0.0, None),
	"Gold":        ((0.95, 0.72, 0.28), 0.0, None),
	"Plaster":     ((0.47, 0.41, 0.33), 0.0, None),
	"Timber":      ((0.22, 0.15, 0.10), 0.0, None),
	"Roof":        ((0.36, 0.20, 0.15), 0.0, "roof"),
	"Thatch":      ((0.42, 0.34, 0.20), 0.0, None),
	"Stone":       ((0.34, 0.36, 0.40), 0.0, None),
	"StoneDark":   ((0.21, 0.22, 0.25), 0.0, None),
	"Rubble":      ((0.42, 0.38, 0.31), 0.0, None),
	"Window":      ((0.05, 0.05, 0.07), 2.5, None),
	"Leaf":        ((0.17, 0.25, 0.15), 0.0, None),
	"LeafLight":   ((0.25, 0.34, 0.20), 0.0, None),
	"LeafDry":     ((0.33, 0.27, 0.16), 0.0, None),
	"Pine":        ((0.12, 0.21, 0.16), 0.0, None),
	"Bark":        ((0.24, 0.17, 0.11), 0.0, None),
	"DeadWood":    ((0.30, 0.27, 0.24), 0.0, None),
	"Grass":       ((0.20, 0.27, 0.17), 0.0, None),
	"GrassDry":    ((0.33, 0.30, 0.18), 0.0, None),
	"Moss":        ((0.16, 0.22, 0.13), 0.0, None),
	"Dirt":        ((0.36, 0.29, 0.20), 0.0, None),
	"Plaza":       ((0.40, 0.40, 0.42), 0.0, None),
	"Water":       ((0.10, 0.14, 0.18), 0.0, None),
	"Flower":      ((0.70, 0.66, 0.46), 0.0, None),
	"FlowerDusk":  ((0.50, 0.42, 0.58), 0.0, None),
	"Mushroom":    ((0.72, 0.66, 0.56), 0.0, None),
	"Supply":      ((0.45, 0.62, 0.52), 0.0, None),
	"Potion":      ((0.74, 0.14, 0.14), 0.0, None),
	"Oil":         ((0.62, 0.44, 0.16), 0.0, None),
	"Crystal":     ((0.50, 0.58, 0.72), 0.0, None),
	"Soul":        ((0.55, 0.78, 1.00), 3.5, None),
	"Magnet":      ((0.80, 0.16, 0.16), 0.0, None),
	"Rust":        ((0.36, 0.20, 0.12), 0.0, None),
	"Crow":        ((0.02, 0.02, 0.03), 0.0, None),
	"Beak":        ((0.12, 0.11, 0.11), 0.0, None),
	# 짐승
	"Fur":         ((0.30, 0.30, 0.32), 0.0, "fur"),
	"FurSub":      ((0.55, 0.53, 0.50), 0.0, "fur"),
	"Wool":        ((0.80, 0.77, 0.70), 0.0, None),
	"Hoof":        ((0.12, 0.10, 0.09), 0.0, None),
	"Horn":        ((0.78, 0.72, 0.60), 0.0, None),
	"Antler":      ((0.52, 0.42, 0.30), 0.0, None),
	"Nose":        ((0.10, 0.08, 0.08), 0.0, None),
	"Flesh":       ((0.72, 0.52, 0.50), 0.0, None),
	"Claw":        ((0.18, 0.16, 0.14), 0.0, None),
	"Comb":        ((0.72, 0.14, 0.12), 0.0, None),
	"BeakYellow":  ((0.86, 0.64, 0.24), 0.0, None),
	# 발사체 · 효과 · 줍는 것 · 표식 · 수관 (fx.py) — 2D에서 쓰던 색 그대로
	"Canopy":      ((0.07, 0.12, 0.08), 0.0, None),   # Art::kCanopy
	"CanopyLight": ((0.11, 0.18, 0.11), 0.0, None),   # Art::kCanopyLight
	"StoneAngry":  ((0.62, 0.38, 0.34), 0.0, None),   # 원한을 품고 던진 돌
	"BombIron":    ((0.16, 0.13, 0.12), 0.0, None),
	"Holy":        ((1.00, 0.92, 0.62), 2.2, None),   # 힐러의 빛 조각
	"Arcane":      ((0.62, 0.36, 1.00), 1.8, None),   # 마법사 불덩이의 겉불
	"ArcaneCore":  ((1.00, 0.78, 0.52), 2.6, None),   # 그 속불
	"OrbCore":     ((0.08, 0.03, 0.12), 0.0, None),   # Art::kOrbCore
	"OrbRim":      ((0.62, 0.30, 0.90), 2.5, None),   # Art::kOrbRim
	"Bandage":     ((0.95, 0.93, 0.90), 0.0, None),   # 회복약의 흰 십자
	"GoldDark":    ((0.665, 0.504, 0.196), 0.0, None),  # kGold x 0.7 — 금화 가운데
	"UiBack":      ((0.03, 0.03, 0.05), 0.0, None),   # 체력 막대 · 느낌표의 검은 바탕
	"Dust":        ((0.42, 0.36, 0.30), 0.0, None),   # 충격파의 흙먼지
	"Smoke":       ((0.18, 0.16, 0.15), 0.0, None),   # 폭발의 연기
	"Poison":      ((0.56, 0.76, 0.26), 0.0, None),   # 독 연기
	"SealInk":     ((0.62, 0.56, 1.00), 1.1, None),   # 봉인의 글
}


# ═══ 팔레트 — NPC가 고르는 색 ═══════════════════════════════════════════
#
# npc_looks.txt의 skin / hairColor / clothMain / clothSub 칸이 여기의 인덱스다.
# 순서를 바꾸지 말고 뒤에 덧붙일 것 — 인덱스가 데이터에 박혀 있다.
#
PALETTES = {
	"skin": [
		("Fair",       (0.92, 0.74, 0.58)),   # Art::kLiving — 깨어난 사람의 살색
		("Light",      (0.96, 0.82, 0.70)),
		("Tan",        (0.78, 0.58, 0.42)),
		("Brown",      (0.56, 0.38, 0.26)),
		("Shade",      (0.075, 0.075, 0.095)),  # Art::kShadeSkin — 삼켜진 자
	],
	"hair": [
		("DarkBrown",  (0.19, 0.14, 0.10)),   # Art::kHair
		("Black",      (0.08, 0.07, 0.07)),
		("Chestnut",   (0.36, 0.20, 0.10)),
		("AshBlonde",  (0.62, 0.50, 0.30)),
		("Copper",     (0.50, 0.22, 0.12)),
		("Grey",       (0.52, 0.52, 0.52)),
		("White",      (0.80, 0.78, 0.74)),
		("Shade",      (0.045, 0.045, 0.060)),
	],
	"cloth": [
		("Commoner",   (0.62, 0.52, 0.40)),   # 0  Professions.cpp 직업 빛깔
		("Merchant",   (0.86, 0.62, 0.24)),   # 1
		("Hunter",     (0.44, 0.58, 0.32)),   # 2
		("Doctor",     (0.80, 0.82, 0.86)),   # 3
		("Informant",  (0.52, 0.42, 0.74)),   # 4
		("Guard",      (0.56, 0.60, 0.68)),   # 5
		("Knight",     (0.74, 0.78, 0.88)),   # 6
		("Adventurer", (0.62, 0.40, 0.30)),   # 7
		("Courier",    (0.30, 0.52, 0.62)),   # 8
		("Warrior",    (0.72, 0.30, 0.24)),   # 9  모험가 갈래 빛깔
		("Archer",     (0.40, 0.56, 0.30)),   # 10
		("Healer",     (0.86, 0.84, 0.70)),   # 11
		("Mage",       (0.44, 0.36, 0.78)),   # 12
		("Guardian",   (0.50, 0.56, 0.66)),   # 13
		("Cloak",      (0.24, 0.21, 0.18)),   # 14 Art::kCloak — 플레이어 망토
		("Hood",       (0.15, 0.14, 0.13)),   # 15 Art::kHood
		("Tunic",      (0.38, 0.31, 0.24)),   # 16 Art::kTunic
		("Rust",       (0.36, 0.20, 0.12)),   # 17 Art::kRust
		("Linen",      (0.70, 0.64, 0.52)),   # 18 물들이지 않은 삼베
		("MonkBrown",  (0.30, 0.22, 0.15)),   # 19
		("Plague",     (0.10, 0.09, 0.09)),   # 20 역병 의사의 검은 옷
		("ShadeBody",  (0.045, 0.045, 0.060)),  # 21 Art::kShadeBody
		("WardenRobe", (0.040, 0.035, 0.052)),  # 22 Art::kWardenRobe
		("LeatherBrown", (0.30, 0.20, 0.12)), # 23
		("Moss",       (0.26, 0.30, 0.20)),   # 24
		("Wine",       (0.40, 0.14, 0.16)),   # 25
		("SlateBlue",  (0.24, 0.28, 0.36)),   # 26
	],
	# 짐승 털. 몹마다 Fur / FurSub 두 칸을 고른다([mob]의 기본값). 어둠에 물든 짐승은 14 / 15
	"fur": [
		("WolfGrey",   (0.30, 0.30, 0.32)),   # 0
		("WolfPale",   (0.55, 0.53, 0.50)),   # 1
		("BearBrown",  (0.30, 0.20, 0.12)),   # 2
		("BearMuzzle", (0.48, 0.36, 0.24)),   # 3
		("BoarBrown",  (0.24, 0.17, 0.12)),   # 4
		("BoarBristle", (0.12, 0.09, 0.07)),  # 5
		("RatGrey",    (0.32, 0.29, 0.26)),   # 6
		("RatBelly",   (0.50, 0.46, 0.40)),   # 7
		("DeerTan",    (0.52, 0.36, 0.22)),   # 8
		("DeerWhite",  (0.82, 0.78, 0.70)),   # 9
		("SheepFace",  (0.12, 0.11, 0.10)),   # 10
		("HenWhite",   (0.86, 0.84, 0.78)),   # 11
		("HenBrown",   (0.52, 0.30, 0.16)),   # 12
		("HenWing",    (0.36, 0.20, 0.10)),   # 13
		("Shade",      (0.045, 0.045, 0.060)),  # 14 어둠에 물든 털
		("ShadeSub",   (0.075, 0.075, 0.095)),  # 15
	],
	# 집 지붕. 인덱스가 곧 World::House::style 이다 (Art.cpp DrawHouse와 같은 순서)
	"roof": [
		("Tile",       (0.36, 0.20, 0.15)),   # 0 Art::kRoofTile
		("Slate",      (0.24, 0.25, 0.29)),   # 1 Art::kRoofSlate
		("Thatch",     (0.42, 0.34, 0.20)),   # 2 Art::kThatch
	],
}


# ═══ 메시 짓기 도구 ═════════════════════════════════════════════════════

def ring(n, rx, ry, z, cx=0.0, cy=0.0, phase=None, jit=0.0, rnd=None):
	"""수평 고리. 위에서 보아 반시계 방향."""
	if phase is None:
		phase = math.pi / n
	out = []
	for i in range(n):
		a = phase + TAU * i / n
		k = 1.0 + (rnd.uniform(-jit, jit) if jit else 0.0)
		out.append((cx + math.cos(a) * rx * k, cy + math.sin(a) * ry * k, z))
	return out


def rad_at(spec, z):
	"""몸통 단면표(spec)에서 높이 z의 반지름."""
	if z <= spec[0][0]:
		return spec[0][1], spec[0][2]
	for a, b in zip(spec, spec[1:]):
		if a[0] <= z <= b[0]:
			t = (z - a[0]) / (b[0] - a[0])
			return a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
	return spec[-1][1], spec[-1][2]


def rot(axis, deg):
	return Matrix.Rotation(math.radians(deg), 4, axis)


def at(x, y, z):
	return Matrix.Translation((x, y, z))


MIRROR_X = Matrix.Scale(-1.0, 4, (1.0, 0.0, 0.0))


class Mesh:
	def __init__(self, name):
		self.name = name
		self.verts = []
		self.faces = []
		self.mats = []
		self.xf = Matrix.Identity(4)   # 이 메시에 더하는 모든 도형에 먼저 걸리는 변환
		self.rnd = random.Random(zlib.crc32(name.encode()))

	def _add(self, pts, faces, mat, M=None):
		assert mat in MATERIALS, mat
		T = self.xf @ M if M is not None else self.xf
		base = len(self.verts)
		self.verts.extend(T @ Vector(p) for p in pts)
		for f in faces:
			self.faces.append([base + i for i in f])
			self.mats.append(mat)

	def loft(self, rings, mat, M=None, cap0=True, cap1=True):
		"""고리들을 차례로 잇는다. 점 하나짜리 고리는 꼭짓점이 된다."""
		pts, idx = [], []
		for r in rings:
			idx.append(list(range(len(pts), len(pts) + len(r))))
			pts.extend(r)
		faces = []
		for a, b in zip(idx, idx[1:]):
			n = max(len(a), len(b))
			if n == 1:
				continue
			for i in range(n):
				j = (i + 1) % n
				if len(a) == 1:
					faces.append([a[0], b[j], b[i]])
				elif len(b) == 1:
					faces.append([a[i], a[j], b[0]])
				else:
					faces.append([a[i], a[j], b[j], b[i]])
		if cap0 and len(idx[0]) > 2:
			faces.append(list(reversed(idx[0])))
		if cap1 and len(idx[-1]) > 2:
			faces.append(idx[-1])
		self._add(pts, faces, mat, M)

	def tube(self, spec, mat, n=8, M=None, phase=None, jit=0.0):
		"""세로로 쌓은 단면. spec = [(z, rx, ry[, cx, cy]), …] 아래에서 위로. 반지름 0은 뾰족한 끝."""
		rings = []
		for s in spec:
			z, rx, ry = s[0], s[1], s[2]
			cx = s[3] if len(s) > 3 else 0.0
			cy = s[4] if len(s) > 4 else 0.0
			if rx == 0 and ry == 0:
				rings.append([(cx, cy, z)])
			else:
				rings.append(ring(n, rx, ry, z, cx, cy, phase, jit, self.rnd))
		self.loft(rings, mat, M)

	def box(self, c, s, mat, M=None, taper=(1.0, 1.0)):
		x, y, z = c
		hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
		tx, ty = taper
		lo = [(x - hx, y - hy, z - hz), (x + hx, y - hy, z - hz), (x + hx, y + hy, z - hz), (x - hx, y + hy, z - hz)]
		hi = [(x - hx * tx, y - hy * ty, z + hz), (x + hx * tx, y - hy * ty, z + hz),
		      (x + hx * tx, y + hy * ty, z + hz), (x - hx * tx, y + hy * ty, z + hz)]
		self.loft([lo, hi], mat, M)

	def sphere(self, c, r, mat, n=8, rings=4, M=None, jit=0.0):
		spec = []
		for k in range(rings + 1):
			lat = -math.pi / 2 + math.pi * k / rings
			cl = 0.0 if k in (0, rings) else math.cos(lat)
			spec.append((c[2] + r[2] * math.sin(lat), r[0] * cl, r[1] * cl, c[0], c[1]))
		self.tube(spec, mat, n, M, jit=jit)

	def rod(self, p0, p1, r0, r1, mat, n=6, M=None, spec=None, flat=1.0):
		"""p0에서 p1로 가는 막대. spec = [(t, rx, ry), …]로 단면을 줄 수 있다. flat은 y 반지름 배율."""
		p0, p1 = Vector(p0), Vector(p1)
		d = p1 - p0
		L = d.length
		R = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized()).to_matrix().to_4x4()
		T = Matrix.Translation(p0) @ R
		if M is not None:
			T = M @ T
		if spec is None:
			spec = [(0.0, r0, r0 * flat), (1.0, r1, r1 * flat)]
		# spec 칸: (t, rx, ry[, ox, oy]) — ox/oy는 막대의 국소 X/Y로 단면을 비키는 양
		self.tube([(s[0] * L, s[1], s[2]) + tuple(s[3:]) for s in spec], mat, n, T)

	def slab(self, quad, thick, mat, M=None):
		"""네 점 판에 두께를 준다."""
		t = Vector(thick)
		lo = [tuple(Vector(p)) for p in quad]
		hi = [tuple(Vector(p) + t) for p in quad]
		self.loft([lo, hi], mat, M)

	def prism_x(self, profile_yz, x0, x1, mat, M=None, cap=True):
		"""YZ 평면의 볼록 다각형을 X로 밀어낸다."""
		a = [(x0, y, z) for (y, z) in profile_yz]
		b = [(x1, y, z) for (y, z) in profile_yz]
		self.loft([a, b], mat, M, cap, cap)

	def dome(self, c, r, mat, front, back, side=0.0, n=10, rings=4, jit=0.0, M=None, hang=0.06, start=0.0):
		"""머리를 덮는 껍데기(머리카락 · 두건 · 투구).

		front / back / side는 정수리에서 잰 각도(도). 앞(이마)은 front까지, 뒤(뒤통수)는 back까지
		내려오고, 옆은 그 사이에 side만큼 더 내려온다. 90도 아래는 곧게 늘어뜨린다.
		start를 주면 정수리 대신 그 각도부터 시작한다 — 모자 챙 아래로 보이는 띠만 남긴다.
		"""
		rows = []
		last = 0 if start > 0 else 1
		for k in range(rings, last - 1, -1):
			t = k / rings
			row = []
			for i in range(n):
				a = math.pi / n + TAU * i / n
				rel = a + math.pi / 2          # 0 = 앞(-Y), π = 뒤
				w = (1.0 - math.cos(rel)) / 2.0
				end = front + (back - front) * w + side * math.sin(rel) ** 2
				lat = math.radians(start + max(end - start, 0.0) * t)
				if lat <= math.pi / 2:
					radial = math.sin(lat)
				else:
					radial = 1.0 - hang * (lat - math.pi / 2) / (math.pi / 4)
				k_ = 1.0 + (self.rnd.uniform(-jit, jit) if jit else 0.0)
				row.append((c[0] + math.cos(a) * r[0] * radial * k_,
				            c[1] + math.sin(a) * r[1] * radial * k_,
				            c[2] + r[2] * math.cos(lat)))
			rows.append(row)
		rows.append([(c[0], c[1], c[2] + (r[2] if start == 0 else 0.0))])
		rows.insert(0, [(c[0], c[1], c[2])])   # 안쪽 한 점으로 닫는다 — 머리 속이라 보이지 않는다
		self.loft(rows, mat, M, False, False)


# ═══ 캐릭터 — 3등신 ═════════════════════════════════════════════════════
#
# 키 1.2 (타일 1.2칸), 머리 0.42 = 키의 1/3. 모든 파트는 같은 "캐릭터 공간"에 놓여 있어서
# 그대로 겹쳐 그리면 사람 하나가 된다. 파트 하나는 뼈 하나에 통째로 붙는다(가중치 없음).
#
# 뼈대 — (이름, 부모, 관절 위치). 오른쪽(-X)만 적고 왼쪽은 거울로 만든다.
SHOULDER = (-0.20, 0.0, 0.755)
ELBOW = (-0.222, 0.0, 0.635)
WRIST = (-0.25, -0.005, 0.46)    # 손 뼈 — 손에 드는 것의 원점이 여기 붙는다
HIP = (-0.085, 0.0, 0.42)
KNEE = (-0.088, 0.0, 0.255)
ANKLE = (-0.09, 0.0, 0.10)


def human_bones():
	bones = [("Root", None, (0.0, 0.0, 0.0)),
	         ("Hips", "Root", (0.0, 0.0, 0.42)),
	         ("Spine", "Hips", (0.0, 0.0, 0.46)),
	         ("Head", "Spine", (0.0, 0.0, 0.78))]
	for side, sx in (("R", 1.0), ("L", -1.0)):
		mx = lambda p: (p[0] * sx, p[1], p[2])
		bones += [("UpperArm." + side, "Spine", mx(SHOULDER)),
		          ("LowerArm." + side, "UpperArm." + side, mx(ELBOW)),
		          ("Hand." + side, "LowerArm." + side, mx(WRIST)),
		          ("UpperLeg." + side, "Hips", mx(HIP)),
		          ("LowerLeg." + side, "UpperLeg." + side, mx(KNEE)),
		          ("Foot." + side, "LowerLeg." + side, mx(ANKLE))]
	return bones


SOCKETS = {"HandR": WRIST, "HandL": (-WRIST[0], WRIST[1], WRIST[2])}

HEAD_C = (0.0, 0.0, 0.99)
HAIR_C = (0.0, 0.008, 1.0)
HAIR_R = (0.238, 0.222, 0.228)

TUNIC = {
	"M": [(0.36, 0.20, 0.155), (0.44, 0.185, 0.145), (0.56, 0.16, 0.13), (0.70, 0.18, 0.135),
	      (0.78, 0.17, 0.125), (0.83, 0.10, 0.09)],
	"F": [(0.24, 0.235, 0.20), (0.36, 0.20, 0.17), (0.50, 0.15, 0.125), (0.58, 0.13, 0.11),
	      (0.70, 0.16, 0.125), (0.78, 0.15, 0.115), (0.83, 0.09, 0.08)],
}
ROBE = {
	"M": [(0.05, 0.22, 0.19), (0.20, 0.21, 0.175), (0.40, 0.18, 0.15), (0.56, 0.16, 0.13),
	      (0.70, 0.18, 0.135), (0.78, 0.17, 0.125), (0.83, 0.10, 0.09)],
	"F": [(0.05, 0.22, 0.19), (0.22, 0.20, 0.17), (0.42, 0.16, 0.135), (0.56, 0.135, 0.11),
	      (0.70, 0.16, 0.125), (0.78, 0.15, 0.115), (0.83, 0.09, 0.08)],
}
ARMOR = {
	"M": [(0.34, 0.215, 0.175), (0.44, 0.20, 0.16), (0.56, 0.17, 0.14), (0.70, 0.20, 0.15),
	      (0.79, 0.175, 0.13), (0.84, 0.11, 0.095)],
	"F": [(0.30, 0.225, 0.185), (0.42, 0.19, 0.155), (0.55, 0.145, 0.12), (0.70, 0.175, 0.135),
	      (0.79, 0.16, 0.12), (0.84, 0.10, 0.085)],
}


def band(m, spec, z0, z1, pad, mat, n=8):
	r0 = rad_at(spec, z0)
	r1 = rad_at(spec, z1)
	m.tube([(z0, r0[0] + pad, r0[1] + pad), (z1, r1[0] + pad, r1[1] + pad)], mat, n)


def front_panel(m, spec, z0, z1, half_w0, half_w1, mat, pad=0.012, thick=0.018):
	"""몸통 앞면을 따라 붙는 판(앞치마 · 겉옷 자락)."""
	y0 = -(rad_at(spec, z0)[1] + pad)
	y1 = -(rad_at(spec, z1)[1] + pad)
	quad = [(-half_w0, y0, z0), (half_w0, y0, z0), (half_w1, y1, z1), (-half_w1, y1, z1)]
	m.slab(quad, (0.0, -thick, 0.0), mat)


def strap(m, spec, z_mid, deg, mat, back=False, length=0.40):
	"""어깨에서 반대쪽 허리로 내려가는 끈."""
	ry = rad_at(spec, z_mid)[1] + 0.012
	y = ry if back else -ry
	m.box((0.0, y, z_mid), (0.045, 0.02, length), mat, M=at(0, 0, 0) @ (at(0.0, y, z_mid) @ rot("Y", deg) @ at(0.0, -y, -z_mid)))


def build_head(m, g):
	if g == "M":
		spec = [(0.785, 0.11, 0.10), (0.83, 0.195, 0.175), (0.92, 0.225, 0.205), (1.02, 0.225, 0.205),
		        (1.11, 0.19, 0.175), (1.17, 0.12, 0.11), (1.20, 0.0, 0.0)]
	else:
		spec = [(0.79, 0.08, 0.075), (0.84, 0.18, 0.165), (0.92, 0.22, 0.202), (1.02, 0.225, 0.205),
		        (1.11, 0.19, 0.175), (1.17, 0.12, 0.11), (1.20, 0.0, 0.0)]
	m.tube(spec, "Skin", 8)
	# 귀 · 코
	for sx in (-1, 1):
		m.sphere((sx * 0.222, 0.01, 0.96), (0.03, 0.045, 0.055), "Skin", 6, 3)
	m.box((0.0, -0.205, 0.925), (0.035, 0.03, 0.035), "Skin", taper=(0.7, 0.6))
	# 눈 · 눈썹
	ew, eh = (0.042, 0.066) if g == "M" else (0.05, 0.076)
	for sx in (-1, 1):
		m.box((sx * 0.075, -0.197, 0.955), (ew, 0.02, eh), "Eye")
		if g == "M":
			m.box((sx * 0.078, -0.198, 1.025), (0.07, 0.02, 0.018), "Hair", M=at(sx * 0.078, -0.198, 1.025) @ rot("Y", sx * 8) @ at(-sx * 0.078, 0.198, -1.025))
		else:
			m.box((sx * 0.108, -0.19, 0.99), (0.03, 0.016, 0.014), "Eye", M=at(sx * 0.108, -0.19, 0.99) @ rot("Y", -sx * 25) @ at(-sx * 0.108, 0.19, -0.99))
			m.box((sx * 0.078, -0.199, 1.03), (0.06, 0.016, 0.012), "Hair")


# ── 머리카락 ──
#
# 머리카락마다 두 벌을 만든다. 맨머리용(Chr_Hair_<키>)과, 챙 있는 모자 아래에 깔리는 것
# (Chr_Hair_<키>_Hat). 모자 아래 판은 챙 밑으로 보이는 띠만 남기고 삐친 머리 · 앞머리를 뺀다.
# 정수리를 덮는 판을 그대로 쓰면 투구를 뚫고 나온다.

HAT_LINE = 80.0   # 정수리에서 이 각도 아래만 모자 밖으로 보인다


def hair_cap(m, hat, front, back, side=0.0, jit=0.03):
	m.dome(HAIR_C, HAIR_R, "Hair", front, back, side, jit=jit, start=HAT_LINE if hat else 0.0)


def hair_crop(m, hat=False):
	hair_cap(m, hat, 62, 112, 0)
	for sx in (-1, 1):
		m.box((sx * 0.216, -0.03, 0.935), (0.03, 0.06, 0.10), "Hair")


def hair_messy(m, hat=False):
	hair_cap(m, hat, 58, 108, 4, jit=0.07)
	if hat:
		return
	for (x, y, z, dx, dy, dz) in [(0.0, 0.0, 1.20, 0.02, 0.05, 0.11), (0.10, 0.05, 1.17, 0.09, 0.04, 0.08),
	                              (-0.11, 0.04, 1.17, -0.09, 0.05, 0.08), (0.04, 0.15, 1.12, 0.02, 0.10, 0.06),
	                              (-0.05, -0.08, 1.18, -0.03, -0.06, 0.08)]:
		m.rod((x, y, z), (x + dx, y + dy, z + dz), 0.05, 0.0, "Hair", 5)
	for x in (-0.11, -0.02, 0.08):
		m.rod((x, -0.17, 1.13), (x * 1.2 + 0.015, -0.24, 1.04), 0.045, 0.0, "Hair", 4)


def hair_bob(m, hat=False):
	hair_cap(m, hat, 55, 128, 36)
	if hat:
		return
	for x in (-0.12, -0.04, 0.04, 0.12):
		m.rod((x, -0.16, 1.15), (x * 1.1, -0.235, 1.05), 0.05, 0.0, "Hair", 4)


def hair_long_straight(m, hat=False):
	hair_cap(m, hat, 58, 112, 34)
	m.tube([(0.60, 0.17, 0.05, 0.0, 0.20), (0.80, 0.215, 0.07, 0.0, 0.19),
	        (0.95, 0.225, 0.085, 0.0, 0.15), (1.08, 0.19, 0.07, 0.0, 0.10)], "Hair", 8)
	for sx in (-1, 1):
		m.rod((sx * 0.20, -0.07, 0.99), (sx * 0.19, -0.05, 0.70), 0.05, 0.03, "Hair", 5)


def hair_ponytail(m, hat=False):
	hair_cap(m, hat, 60, 105, 10)
	m.tube([(1.02, 0.05, 0.05, 0.0, 0.21), (1.08, 0.05, 0.05, 0.0, 0.215)], "Cloth_Sub", 6)
	m.tube([(0.72, 0.0, 0.0, 0.0, 0.29), (0.86, 0.06, 0.055, 0.0, 0.32), (0.98, 0.075, 0.07, 0.0, 0.30),
	        (1.06, 0.045, 0.045, 0.0, 0.24)], "Hair", 6)


def hair_braid(m, hat=False):
	hair_cap(m, hat, 58, 112, 20)
	for k, (z, r) in enumerate([(0.94, 0.06), (0.86, 0.055), (0.78, 0.05), (0.70, 0.045), (0.62, 0.04)]):
		m.sphere((0.0, 0.245 - k * 0.004, z), (r, r * 0.9, r * 1.1), "Hair", 6, 3)
	m.tube([(0.575, 0.035, 0.035, 0.0, 0.228), (0.60, 0.035, 0.035, 0.0, 0.228)], "Cloth_Sub", 6)
	m.tube([(0.50, 0.0, 0.0, 0.0, 0.228), (0.575, 0.04, 0.035, 0.0, 0.228)], "Hair", 5)


def hair_bun(m, hat=False):
	hair_cap(m, hat, 62, 106, 6)
	if hat:
		# 모자를 쓰면 쪽을 목덜미로 내려 묶는다
		m.sphere((0.0, 0.215, 0.90), (0.085, 0.075, 0.08), "Hair", 7, 4, jit=0.05)
		m.tube([(0.94, 0.06, 0.05, 0.0, 0.205), (0.965, 0.06, 0.05, 0.0, 0.205)], "Cloth_Sub", 6)
		return
	m.sphere((0.0, 0.13, 1.21), (0.10, 0.10, 0.09), "Hair", 7, 4, jit=0.05)
	m.tube([(1.14, 0.07, 0.06, 0.0, 0.13), (1.17, 0.07, 0.06, 0.0, 0.13)], "Cloth_Sub", 6)


# ── 수염 ──

def beard_mustache(m):
	for sx in (-1, 1):
		m.box((sx * 0.042, -0.208, 0.902), (0.075, 0.03, 0.03), "Hair",
		      M=at(sx * 0.042, -0.208, 0.902) @ rot("Y", sx * 18) @ at(-sx * 0.042, 0.208, -0.902))


def beard_full(m):
	m.tube([(0.75, 0.0, 0.0, 0.0, -0.15), (0.79, 0.12, 0.07, 0.0, -0.145), (0.86, 0.205, 0.13, 0.0, -0.10),
	        (0.93, 0.215, 0.10, 0.0, -0.06)], "Hair", 8, jit=0.04)
	beard_mustache(m)


def beard_long(m):
	m.tube([(0.58, 0.0, 0.0, 0.0, -0.21), (0.68, 0.08, 0.05, 0.0, -0.20), (0.78, 0.15, 0.09, 0.0, -0.17),
	        (0.87, 0.205, 0.125, 0.0, -0.11), (0.94, 0.215, 0.10, 0.0, -0.06)], "Hair", 8, jit=0.04)
	beard_mustache(m)


# ── 머리에 쓰는 것 ──

def hat_hood(m):
	m.dome((0.0, 0.02, 1.0), (0.268, 0.252, 0.258), "Cloth_Sub", 50, 140, 44, n=10, rings=5)
	m.rod((0.0, 0.20, 1.12), (0.0, 0.37, 0.92), 0.075, 0.0, "Cloth_Sub", 6)
	m.tube([(0.70, 0.235, 0.185), (0.78, 0.215, 0.168), (0.86, 0.16, 0.14)], "Cloth_Sub", 10)


def hat_helmet(m):
	m.dome((0.0, 0.01, 1.0), (0.258, 0.248, 0.255), "Metal", 82, 96, 0, n=10, rings=4)
	m.tube([(1.035, 0.335, 0.32), (1.06, 0.32, 0.305)], "Metal", 10)
	m.tube([(1.24, 0.03, 0.03), (1.29, 0.0, 0.0)], "Metal", 6)


def hat_helm_closed(m):
	m.tube([(0.79, 0.232, 0.222), (1.10, 0.248, 0.238), (1.20, 0.212, 0.202), (1.255, 0.0, 0.0)], "Metal", 8)
	m.box((0.0, -0.232, 1.0), (0.27, 0.03, 0.035), "Eye")
	m.box((0.0, -0.236, 0.94), (0.03, 0.025, 0.16), "Metal")
	for z in (0.88, 0.85):
		for sx in (-1, 1):
			m.box((sx * 0.07, -0.229, z), (0.03, 0.02, 0.012), "Eye")
	m.tube([(1.24, 0.05, 0.12, 0.0, 0.02), (1.33, 0.045, 0.14, 0.0, 0.06), (1.40, 0.0, 0.0, 0.0, 0.16)], "Cloth_Main", 6)


def hat_cap_feather(m):
	m.dome((0.0, 0.02, 1.03), (0.245, 0.235, 0.22), "Cloth_Main", 72, 92, 0, n=10, rings=3)
	m.tube([(1.02, 0.275, 0.265, 0.0, 0.02), (1.065, 0.27, 0.26, 0.0, 0.03)], "Cloth_Main", 10)
	m.rod((0.17, 0.08, 1.10), (0.31, 0.27, 1.40), 0.035, 0.0, "Paper", 4, flat=0.35)


def hat_coif(m):
	m.dome((0.0, 0.012, 0.99), (0.248, 0.232, 0.238), "Cloth_Sub", 50, 150, 40, n=10, rings=5)
	m.tube([(0.70, 0.205, 0.165), (0.78, 0.19, 0.15), (0.84, 0.15, 0.13)], "Cloth_Sub", 10)


def hat_straw(m):
	m.tube([(1.07, 0.40, 0.38), (1.10, 0.36, 0.34)], "Thatch", 10, jit=0.03)
	m.tube([(1.09, 0.215, 0.205), (1.23, 0.165, 0.155), (1.27, 0.12, 0.11)], "Thatch", 9)
	m.tube([(1.10, 0.218, 0.208), (1.14, 0.205, 0.195)], "Cloth_Main", 9)


def hat_wizard(m):
	m.tube([(1.065, 0.345, 0.325), (1.095, 0.30, 0.28)], "Cloth_Main", 10)
	m.tube([(1.08, 0.222, 0.212), (1.25, 0.15, 0.14, 0.0, 0.02), (1.40, 0.08, 0.075, 0.0, 0.08),
	        (1.53, 0.0, 0.0, 0.0, 0.18)], "Cloth_Main", 8)
	m.tube([(1.09, 0.226, 0.216), (1.13, 0.21, 0.20)], "Cloth_Sub", 8)


def hat_plague_mask(m):
	m.rod((0.0, -0.17, 0.95), (0.0, -0.48, 0.85), 0.095, 0.0, "Leather", 6)
	for sx in (-1, 1):
		m.tube([(0.96, 0.045, 0.012, sx * 0.08, -0.205), (1.02, 0.045, 0.012, sx * 0.08, -0.205)], "Glass", 8,
		       M=at(sx * 0.08, -0.205, 0.99) @ rot("X", 90) @ at(-sx * 0.08, 0.205, -0.99))
	m.dome((0.0, 0.0, 0.99), (0.232, 0.215, 0.222), "Leather", 70, 120, 30, n=10, rings=3)
	m.tube([(1.10, 0.37, 0.35), (1.125, 0.35, 0.33)], "Cloth_Main", 10)
	m.tube([(1.11, 0.215, 0.205), (1.31, 0.20, 0.19)], "Cloth_Main", 9)


# ── 몸통 (성별 × 의상) ──

def torso_tunic(m, g):
	spec = TUNIC[g]
	m.tube(spec, "Cloth_Main", 8)
	if g == "M":
		band(m, spec, 0.52, 0.565, 0.01, "Leather")
		m.box((0.0, -0.152, 0.543), (0.045, 0.012, 0.036), "Metal")
	else:
		band(m, spec, 0.55, 0.60, 0.01, "Cloth_Sub")
		band(m, spec, 0.24, 0.28, 0.008, "Cloth_Sub", 8)
	band(m, spec, 0.77, 0.825, 0.012, "Cloth_Sub")


def torso_armor(m, g):
	spec = ARMOR[g]
	inner = TUNIC[g]
	low = 0.26 if g == "M" else 0.22
	m.tube([(low, rad_at(spec, 0.34)[0] - 0.012, rad_at(spec, 0.34)[1] - 0.012),
	        (0.40, rad_at(spec, 0.40)[0] - 0.02, rad_at(spec, 0.40)[1] - 0.02)], "Cloth_Main", 8)
	m.tube(spec, "Metal", 8)
	band(m, spec, 0.50, 0.545, 0.01, "Leather")
	band(m, spec, 0.79, 0.84, 0.014, "Metal")
	front_panel(m, spec, 0.33, 0.48, 0.085, 0.07, "Cloth_Main")
	front_panel(m, spec, 0.56, 0.74, 0.07, 0.085, "Cloth_Main")
	for sx in (-1, 1):
		m.sphere((sx * 0.19, 0.0, 0.775), (0.092, 0.098, 0.068), "Metal", 8, 3)


def torso_archer(m, g):
	spec = TUNIC[g] if g == "M" else [(0.30, 0.215, 0.18)] + TUNIC["F"][1:]
	m.tube(spec, "Cloth_Main", 8)
	band(m, spec, 0.42, 0.75, 0.012, "Leather")
	band(m, spec, 0.50, 0.535, 0.022, "WoodDark")
	m.tube([(0.73, 0.21, 0.16), (0.80, 0.18, 0.14), (0.85, 0.12, 0.10)], "Cloth_Sub", 10)
	m.rod((0.0, 0.15, 0.84), (0.0, 0.24, 0.70), 0.06, 0.0, "Cloth_Sub", 6)
	strap(m, spec, 0.60, 34, "Leather")
	strap(m, spec, 0.60, -34, "Leather", back=True)


def torso_robe(m, g):
	spec = ROBE[g]
	m.tube(spec, "Cloth_Main", 10)
	band(m, spec, 0.05, 0.11, 0.008, "Cloth_Sub", 10)
	band(m, spec, 0.54, 0.575, 0.012, "Rope")
	m.rod((0.06, -0.135, 0.545), (0.075, -0.15, 0.36), 0.014, 0.012, "Rope", 5)
	m.sphere((0.075, -0.15, 0.355), (0.022, 0.022, 0.022), "Rope", 5, 3)
	front_panel(m, spec, 0.58, 0.80, 0.045, 0.06, "Cloth_Sub", pad=0.008, thick=0.012)


def torso_apron(m, g):
	torso_tunic(m, g)
	spec = TUNIC[g]
	if g == "M":
		front_panel(m, spec, 0.30, 0.57, 0.16, 0.13, "Cloth_Sub", pad=0.016)
	else:
		front_panel(m, spec, 0.26, 0.60, 0.17, 0.11, "Cloth_Sub", pad=0.016)
	front_panel(m, spec, 0.57, 0.74, 0.085, 0.075, "Cloth_Sub", pad=0.016)
	for sx in (-1, 1):
		m.rod((sx * 0.07, -0.16, 0.74), (sx * 0.06, -0.06, 0.83), 0.012, 0.012, "Cloth_Sub", 4)


# ── 팔 (오른팔을 빚고 왼팔은 거울로) ──
#
# 팔은 위팔(어깨~팔꿈치)과 아래팔(팔꿈치~손) 두 토막, 다리는 넓적다리 · 정강이 · 발 세 토막.
# 토막마다 뼈가 하나라서 팔꿈치와 무릎이 굽고, 디딘 발은 땅에 평평하게 붙어 있을 수 있다.
# 관절에는 구를 하나씩 넣어 굽혀도 틈이 보이지 않게 한다.

def arm_cloth_upper(m):
	m.sphere(SHOULDER, (0.066, 0.066, 0.06), "Cloth_Main", 6, 3)
	m.rod((-0.20, 0.0, 0.76), ELBOW, 0.066, 0.06, "Cloth_Main", 6)
	m.sphere(ELBOW, (0.058, 0.058, 0.058), "Cloth_Main", 6, 3)


def arm_cloth_lower(m):
	m.rod((-0.2215, 0.0, 0.645), (-0.245, 0.0, 0.52), 0.058, 0.054, "Cloth_Main", 6)
	m.rod((-0.243, 0.0, 0.55), (-0.248, 0.0, 0.505), 0.06, 0.06, "Cloth_Sub", 6)
	m.sphere(WRIST, (0.055, 0.055, 0.06), "Skin", 6, 3)


def arm_armor_upper(m):
	m.sphere(SHOULDER, (0.07, 0.07, 0.064), "Metal", 6, 3)
	m.rod((-0.20, 0.0, 0.76), ELBOW, 0.07, 0.064, "Metal", 6)
	m.sphere((-0.224, 0.012, 0.635), (0.064, 0.064, 0.056), "Metal", 6, 3)


def arm_armor_lower(m):
	m.rod((-0.2215, 0.0, 0.645), (-0.245, 0.0, 0.53), 0.062, 0.058, "Metal", 6)
	m.rod((-0.245, 0.0, 0.53), (-0.25, 0.0, 0.49), 0.068, 0.062, "Leather", 6)
	m.sphere((-0.25, -0.005, 0.455), (0.062, 0.06, 0.062), "Metal", 6, 3)


def arm_leather_lower(m):
	m.rod((-0.2215, 0.0, 0.645), (-0.245, 0.0, 0.52), 0.058, 0.054, "Cloth_Main", 6)
	m.rod((-0.234, 0.0, 0.60), (-0.248, 0.0, 0.50), 0.063, 0.06, "Leather", 6)
	m.sphere(WRIST, (0.055, 0.055, 0.06), "Skin", 6, 3)


# ── 다리 (오른다리를 빚고 왼다리는 거울로) ──
#
# 발(장화)의 뒤꿈치는 발목보다 0.06 뒤, 발끝은 0.12 앞이다. 걸을 때 뒤꿈치로 딛고 발끝으로 찬다.
HEEL_Y = 0.06
TOE_Y = -0.12


def boot(m, mat, h=0.13):
	m.box((-0.09, -0.03, h / 2), (0.115, 0.18, h), mat, taper=(0.95, 0.75))


def leg_pants_upper(m):
	m.rod((-0.085, 0.0, 0.43), KNEE, 0.08, 0.074, "Cloth_Sub", 6)
	m.sphere(KNEE, (0.073, 0.073, 0.07), "Cloth_Sub", 6, 3)


def leg_pants_lower(m):
	m.rod((-0.088, 0.0, 0.265), (-0.09, 0.0, 0.11), 0.072, 0.068, "Cloth_Sub", 6)
	m.tube([(0.10, 0.074, 0.074, -0.09, 0.0), (0.17, 0.078, 0.078, -0.09, 0.0)], "Leather", 6)


def leg_pants_foot(m):
	boot(m, "Leather")


def leg_armor_upper(m):
	m.rod((-0.085, 0.0, 0.43), KNEE, 0.082, 0.076, "Metal", 6)
	m.sphere(KNEE, (0.075, 0.075, 0.07), "Metal", 6, 3)


def leg_armor_lower(m):
	m.rod((-0.088, 0.0, 0.265), (-0.09, 0.0, 0.11), 0.074, 0.07, "Metal", 6)
	m.sphere((-0.088, -0.032, 0.255), (0.062, 0.05, 0.055), "Metal", 6, 3)


def leg_armor_foot(m):
	boot(m, "Metal", 0.12)


def leg_robe_upper(m):
	m.rod((-0.085, 0.0, 0.40), KNEE, 0.06, 0.058, "Cloth_Sub", 6)


def leg_robe_lower(m):
	m.rod(KNEE, (-0.09, 0.0, 0.085), 0.058, 0.055, "Cloth_Sub", 6)


def leg_robe_foot(m):
	m.box((-0.09, -0.06, 0.04), (0.10, 0.17, 0.08), "Leather", taper=(0.9, 0.8))


def mirrored(fn):
	def build(m):
		m.xf = MIRROR_X
		fn(m)
		m.xf = Matrix.Identity(4)
	return build


# ── 등에 메는 것 ──

def back_cloak(m):
	m.tube([(0.73, 0.225, 0.172), (0.80, 0.198, 0.152), (0.85, 0.125, 0.105)], "Cloth_Sub", 10)
	m.tube([(0.08, 0.25, 0.045, 0.0, 0.25), (0.35, 0.235, 0.045, 0.0, 0.218),
	        (0.60, 0.215, 0.045, 0.0, 0.182), (0.80, 0.18, 0.045, 0.0, 0.14)], "Cloth_Sub", 8)


def back_quiver(m):
	m.rod((0.08, 0.19, 0.40), (-0.06, 0.21, 0.78), 0.055, 0.06, "Leather", 6)
	m.rod((-0.05, 0.21, 0.76), (-0.06, 0.21, 0.79), 0.064, 0.064, "WoodDark", 6)
	for (dx, dy) in ((0.0, 0.0), (0.03, 0.02), (-0.025, 0.025)):
		p0 = (-0.06 + dx, 0.21 + dy, 0.74)
		p1 = (-0.10 + dx, 0.22 + dy, 0.93)
		m.rod(p0, p1, 0.008, 0.008, "Wood", 4)
		m.box(p1, (0.035, 0.008, 0.06), "Paper", M=at(*p1) @ rot("Y", 12) @ at(-p1[0], -p1[1], -p1[2]))


def back_pack(m):
	m.box((0.0, 0.215, 0.58), (0.26, 0.13, 0.28), "Leather", taper=(0.92, 0.9))
	m.box((0.0, 0.215, 0.70), (0.27, 0.142, 0.05), "WoodDark")
	m.box((0.0, 0.284, 0.57), (0.12, 0.012, 0.11), "Leather")
	m.rod((-0.16, 0.22, 0.765), (0.16, 0.22, 0.765), 0.058, 0.058, "Cloth_Sub", 8)
	for sx in (-1, 1):
		m.rod((sx * 0.1, 0.13, 0.80), (sx * 0.12, -0.12, 0.66), 0.014, 0.014, "Leather", 4)


def back_satchel(m):
	m.box((0.15, 0.14, 0.44), (0.17, 0.075, 0.14), "Leather", taper=(0.95, 0.9))
	m.box((0.15, 0.14, 0.495), (0.175, 0.082, 0.04), "WoodDark")
	m.box((0.15, 0.181, 0.45), (0.035, 0.008, 0.04), "Metal")
	spec = TUNIC["M"]
	strap(m, spec, 0.62, -36, "Leather", length=0.44)
	strap(m, spec, 0.62, 36, "Leather", back=True, length=0.44)


# ── 손에 드는 것 (원점 = 손잡이, 든 자세 그대로 빚는다) ──

def prop_sword(m):
	m.xf = rot("X", 30)
	m.rod((0, 0, -0.06), (0, 0, 0.05), 0.02, 0.02, "Leather", 6)
	m.sphere((0, 0, -0.075), (0.028, 0.028, 0.028), "Metal", 6, 3)
	m.box((0, 0, 0.065), (0.15, 0.035, 0.03), "Metal")
	m.tube([(0.08, 0.034, 0.009), (0.47, 0.03, 0.008), (0.56, 0.0, 0.0)], "Steel", 4, phase=0.0)
	m.xf = Matrix.Identity(4)


def prop_shield(m):
	outline = [(-0.15, 0.17), (-0.15, 0.0), (-0.08, -0.13), (0.0, -0.19), (0.08, -0.13), (0.15, 0.0), (0.15, 0.17)]
	# 바깥쪽(-Y)이 앞면. 테두리는 Metal, 앞면은 집안의 빛깔(Cloth_Main), 뒷면은 나무
	front = [(x, -0.09, z) for (x, z) in outline]
	backp = [(x, -0.06, z) for (x, z) in outline]
	m.loft([backp, front], "Metal", cap0=False, cap1=False)
	m._add(list(reversed(front)), [list(range(len(front)))], "Cloth_Main")
	m._add(backp, [list(range(len(backp)))], "Wood")
	m.box((0.0, -0.095, 0.03), (0.05, 0.012, 0.26), "Cloth_Sub")
	m.box((0.0, -0.095, 0.08), (0.24, 0.012, 0.05), "Cloth_Sub")
	m.rod((0.0, -0.06, 0.0), (0.0, -0.01, 0.0), 0.02, 0.02, "Leather", 4)


def prop_bow(m):
	# 활의 면이 정면과 옆 사이(60도)를 보게 돌려 둔다 — 정면에서 칼날처럼 얇아 보이지 않게
	m.xf = rot("Z", 60)
	R = 0.40
	pts = []
	for k in range(9):
		t = math.radians(-64 + 128 * k / 8)
		pts.append((0.0, R - R * math.cos(t), R * math.sin(t)))
	for k, (a, b) in enumerate(zip(pts, pts[1:])):
		r = 0.022 if 2 <= k <= 5 else 0.016
		m.rod(a, b, r, r, "Wood", 5)
	m.rod(pts[0], pts[-1], 0.005, 0.005, "Rope", 3)
	m.rod((0, 0, -0.05), (0, 0, 0.05), 0.027, 0.027, "Leather", 5)
	m.xf = Matrix.Identity(4)


def prop_spear(m):
	m.rod((0, 0, -0.42), (0, 0, 0.80), 0.02, 0.018, "Wood", 5)
	m.rod((0, 0, 0.79), (0, 0, 0.83), 0.026, 0.026, "Metal", 5)
	m.tube([(0.83, 0.04, 0.012), (0.88, 0.045, 0.012), (1.00, 0.0, 0.0)], "Steel", 4, phase=0.0)


def prop_staff(m):
	m.rod((0, 0, -0.42), (0.01, 0, 0.30), 0.026, 0.024, "Wood", 5)
	m.rod((0.01, 0, 0.30), (-0.01, 0, 0.62), 0.024, 0.03, "Wood", 5)
	m.sphere((-0.01, 0, 0.64), (0.045, 0.045, 0.04), "WoodDark", 6, 3)
	m.tube([(0.66, 0.0, 0.0, -0.01, 0.0), (0.72, 0.035, 0.035, -0.01, 0.0), (0.80, 0.0, 0.0, -0.01, 0.0)], "Glow", 4)


def prop_hammer(m):
	m.xf = rot("X", 20)
	m.rod((0, 0, -0.08), (0, 0, 0.30), 0.02, 0.02, "Wood", 5)
	m.box((0, 0, 0.32), (0.17, 0.075, 0.085), "Metal")
	m.xf = Matrix.Identity(4)


def prop_pickaxe(m):
	m.xf = rot("X", 20)
	m.rod((0, 0, -0.08), (0, 0, 0.36), 0.02, 0.02, "Wood", 5)
	m.box((0, 0, 0.36), (0.06, 0.05, 0.05), "Metal")
	for sx in (-1, 1):
		m.rod((sx * 0.02, 0, 0.36), (sx * 0.18, 0, 0.30), 0.028, 0.006, "Metal", 4)
	m.xf = Matrix.Identity(4)


def lantern(m, scale=1.0, hang=0.0):
	s = scale
	z0 = -hang
	for sx in (-1, 1):
		m.rod((0, 0, z0 + 0.005 * s), (sx * 0.04 * s, 0, z0 - 0.055 * s), 0.006 * s, 0.006 * s, "Metal", 4)
	m.tube([(z0 - 0.095 * s, 0.066 * s, 0.066 * s), (z0 - 0.07 * s, 0.05 * s, 0.05 * s), (z0 - 0.05 * s, 0.0, 0.0)], "Metal", 6)
	m.tube([(z0 - 0.20 * s, 0.052 * s, 0.052 * s), (z0 - 0.095 * s, 0.058 * s, 0.058 * s)], "Glow", 6)
	m.tube([(z0 - 0.225 * s, 0.062 * s, 0.062 * s), (z0 - 0.20 * s, 0.062 * s, 0.062 * s)], "Metal", 6)


def prop_lantern(m):
	lantern(m)


def prop_torch(m):
	m.rod((0, 0, -0.12), (0, 0, 0.27), 0.02, 0.03, "Wood", 5)
	m.tube([(0.22, 0.036, 0.036), (0.29, 0.04, 0.04)], "Rope", 6)
	m.tube([(0.29, 0.05, 0.05), (0.36, 0.055, 0.05), (0.47, 0.0, 0.0, 0.01, 0.0)], "Flame", 5, jit=0.15)
	m.tube([(0.29, 0.028, 0.028), (0.40, 0.0, 0.0)], "FlameCore", 4)


def prop_book(m):
	m.box((0.0, -0.01, 0.0), (0.045, 0.16, 0.21), "Leather")
	m.box((0.0, -0.016, 0.0), (0.036, 0.152, 0.196), "Paper")
	m.box((0.0, -0.02, 0.0), (0.048, 0.03, 0.212), "Leather")


def prop_basket(m):
	m.tube([(-0.24, 0.085, 0.07), (-0.10, 0.11, 0.09)], "Wood", 8)
	m.tube([(-0.11, 0.115, 0.095), (-0.085, 0.115, 0.095)], "WoodDark", 8)
	for k in range(5):
		a = TAU * k / 5
		m.sphere((math.cos(a) * 0.05, math.sin(a) * 0.04, -0.09), (0.045, 0.04, 0.03), "Leaf", 5, 3)
	m.rod((-0.10, 0, -0.10), (-0.03, 0, 0.0), 0.01, 0.01, "WoodDark", 4)
	m.rod((-0.03, 0, 0.0), (0.03, 0, 0.0), 0.01, 0.01, "WoodDark", 4)
	m.rod((0.03, 0, 0.0), (0.10, 0, -0.10), 0.01, 0.01, "WoodDark", 4)


def prop_letter(m):
	m.rod((-0.06, -0.03, 0.0), (0.06, -0.03, 0.0), 0.024, 0.024, "Paper", 6)
	m.box((0.0, -0.055, 0.0), (0.025, 0.012, 0.025), "Potion")


# ═══ 환경 ═══════════════════════════════════════════════════════════════
#
# 원점은 차지하는 칸들의 가운데, 땅 높이. 집은 앞면(문 쪽)이 -Y(화면 아래쪽)를 본다.
#

HOUSE_SIZES = [(3, 2), (3, 3), (4, 2), (4, 3)]
WALL_H = 1.7


def house_dims(W, D):
	wx, wy = W / 2 - 0.1, D / 2 - 0.1
	ox, oy = 0.18, 0.24
	X, Ye = wx + ox, wy + oy
	Ez = WALL_H - 0.06
	Rz = WALL_H + 0.42 * D + 0.25
	return wx, wy, X, Ye, Ez, Rz


def house_frame(m, W, D, wx, wy, h):
	"""목조 뼈대 · 창."""
	t = 0.09
	posts = [-wx + k * (2 * wx / W) for k in range(W + 1)]
	for x in posts:
		for y in (-wy, wy):
			m.box((x, y, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
	for z in (1.22, h - 0.05):
		for y in (-wy, wy):
			m.box((0.0, y, z), (2 * wx + t, t, 0.07), "Timber")
		for x in (-wx, wx):
			m.box((x, 0.0, z), (t, 2 * wy + t, 0.07), "Timber")
	for x in (-wx, wx):
		m.box((x, 0.0, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
	bays = [(a + b) / 2 for a, b in zip(posts, posts[1:])]
	for x in bays:
		m.box((x, -wy - 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
		m.box((x, -wy - 0.03, 1.285), (0.36, 0.08, 0.04), "Timber")
	for x in bays[::2]:
		m.box((x, wy + 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
	for x in (-wx, wx):
		sx = 1 if x > 0 else -1
		m.box((x + sx * 0.01, 0.0, 0.70), (0.05, 0.30, 0.28), "Window")
		m.box((x + sx * 0.03, 0.0, 0.545), (0.08, 0.36, 0.04), "Timber")


def roof_slab(m, x0, x1, Ye, Ez, Rz, side, mat="Roof", thick=0.09, M=None):
	"""한쪽 지붕면. side = -1 앞, +1 뒤."""
	if side < 0:
		quad = [(x0, -Ye, Ez), (x1, -Ye, Ez), (x1, 0.0, Rz), (x0, 0.0, Rz)]
	else:
		quad = [(x0, 0.0, Rz), (x1, 0.0, Rz), (x1, Ye, Ez), (x0, Ye, Ez)]
	m.slab(quad, (0.0, 0.0, thick), mat, M)


def roof_courses(m, X, Ye, Ez, Rz, thick=0.09):
	"""지붕면에 가로로 도드라진 줄 — 2D 그림의 기와 줄(course)과 같은 자리."""
	ang = math.degrees(math.atan2(Rz - Ez, Ye))
	for side in (-1, 1):
		for f in (0.3, 0.62):
			y = side * Ye * (1 - f)
			z = Ez + (Rz - Ez) * f + thick
			m.box((0.0, y, z), (2 * X - 0.06, 0.07, 0.03), "Roof", M=at(0, y, z) @ rot("X", -side * ang) @ at(0, -y, -z))


def build_house(m, W, D, ruined):
	wx, wy, X, Ye, Ez, Rz = house_dims(W, D)
	m.box((0.0, 0.0, 0.08), (2 * wx + 0.12, 2 * wy + 0.12, 0.16), "StoneDark")
	if not ruined:
		m.box((0.0, 0.0, (0.16 + WALL_H) / 2), (2 * wx, 2 * wy, WALL_H - 0.16), "Plaster")
		house_frame(m, W, D, wx, wy, WALL_H)
		zs = Ez + (Rz - Ez) * (0.24 / Ye)
		gable = [(-wy, WALL_H - 0.01), (wy, WALL_H - 0.01), (wy, zs), (0.0, Rz - 0.02), (-wy, zs)]
		m.prism_x(gable, -wx, wx, "Plaster")
		roof_slab(m, -X, X, Ye, Ez, Rz, -1)
		roof_slab(m, -X, X, Ye, Ez, Rz, 1)
		roof_courses(m, X, Ye, Ez, Rz)
		m.box((0.0, 0.0, Rz + 0.08), (2 * X + 0.04, 0.12, 0.08), "Timber")
		cx = wx - 0.55
		m.box((cx, 0.25, (Rz + 0.3 + WALL_H) / 2), (0.32, 0.32, Rz + 0.3 - WALL_H), "StoneDark")
		m.box((cx, 0.25, Rz + 0.33), (0.38, 0.38, 0.06), "Stone")
		return
	# 폐가 — 오른쪽 위가 내려앉았다
	low = 1.15
	m.box((0.0, 0.0, (0.16 + low) / 2), (2 * wx, 2 * wy, low - 0.16), "Plaster")
	m.box((-wx / 2 - 0.05, 0.0, (low + WALL_H) / 2), (wx - 0.1, 2 * wy, WALL_H - low), "Plaster")
	for (x, h) in [(0.05, 0.28), (0.25, 0.16), (0.42, 0.09)]:
		m.box((x, 0.0, low + h / 2), (0.2, 2 * wy, h), "Plaster")
	t = 0.09
	posts = [-wx + k * (2 * wx / W) for k in range(W + 1)]
	for x in posts:
		h = WALL_H if x < 0 else low + 0.1
		for y in (-wy, wy):
			m.box((x, y, (0.16 + h) / 2), (t, t, h - 0.16), "Timber")
	for y in (-wy, wy):
		m.box((0.0, y, 1.1), (2 * wx + t, t, 0.07), "Timber")
	bays = [(a + b) / 2 for a, b in zip(posts, posts[1:])]
	for x in bays[:1]:
		m.box((x, -wy - 0.01, 1.43), (0.30, 0.05, 0.26), "Window")
	m.box((-wx - 0.01, 0.0, 0.70), (0.05, 0.30, 0.28), "Window")
	# 왼쪽 반만 남은 지붕, 기울었다
	tilt = at(-X, 0.0, Ez) @ rot("Y", -6) @ at(X, 0.0, -Ez)
	roof_slab(m, -X, -0.25, Ye, Ez, Rz - 0.25, -1, M=tilt)
	roof_slab(m, -X, -0.55, Ye, Ez, Rz - 0.25, 1, M=tilt)
	m.box((-X / 2 - 0.1, 0.0, Rz - 0.18), (X - 0.1, 0.12, 0.08), "Timber", M=tilt)
	# 무너진 들보와 잔해
	m.box((0.45, -0.1, 0.95), (1.5, 0.11, 0.11), "Timber", M=at(0.45, -0.1, 0.95) @ rot("Y", 28) @ rot("Z", 18) @ at(-0.45, 0.1, -0.95))
	m.box((0.7, 0.2, 0.75), (1.2, 0.1, 0.1), "Timber", M=at(0.7, 0.2, 0.75) @ rot("Y", -35) @ rot("Z", -25) @ at(-0.7, -0.2, -0.75))
	for k in range(7):
		x = m.rnd.uniform(0.1, wx + 0.3)
		y = m.rnd.uniform(-wy - 0.25, -wy + 0.1)
		s = m.rnd.uniform(0.12, 0.22)
		m.sphere((x, y, s * 0.4), (s, s * 0.8, s * 0.6), m.rnd.choice(["StoneDark", "Rubble", "Plaster"]), 5, 3, jit=0.2)
	for k in range(4):
		x = m.rnd.uniform(0.3, wx + 0.2)
		m.slab([(x, -wy - 0.35, 0.03), (x + 0.32, -wy - 0.30, 0.03), (x + 0.30, -wy - 0.05, 0.10), (x - 0.02, -wy - 0.1, 0.10)],
		       (0, 0, 0.04), "Roof")


def build_door(m, broken):
	# 원점 = 문 아래 가운데, 앞벽 바깥면
	m.box((0.0, -0.05, 0.03), (0.66, 0.16, 0.06), "StoneDark")
	m.box((-0.30, -0.02, 0.58), (0.07, 0.06, 1.0), "Timber")
	m.box((0.30, -0.02, 0.58), (0.07, 0.06, 1.0), "Timber")
	m.box((0.0, -0.02, 1.10), (0.70, 0.07, 0.08), "Timber")
	if not broken:
		m.box((0.0, -0.01, 0.58), (0.52, 0.04, 0.96), "Wood")
		for x in (-0.13, 0.0, 0.13):
			m.box((x, -0.034, 0.58), (0.012, 0.01, 0.94), "WoodDark")
		m.box((0.0, -0.034, 0.30), (0.50, 0.012, 0.05), "Metal")
		m.box((0.0, -0.034, 0.86), (0.50, 0.012, 0.05), "Metal")
		m.sphere((0.17, -0.045, 0.58), (0.025, 0.02, 0.025), "Metal", 5, 3)
	else:
		m.box((0.0, 0.0, 0.58), (0.52, 0.02, 0.96), "Window")
		p = (0.12, -0.20, 0.40)
		m.box(p, (0.48, 0.04, 0.80), "Wood", M=at(*p) @ rot("X", -28) @ rot("Z", 22) @ at(-p[0], -p[1], -p[2]))


def build_bell_tower(m):
	m.box((0, 0, 0.15), (2.1, 2.1, 0.3), "StoneDark")
	m.box((0, 0, 1.95), (1.7, 1.7, 3.3), "Stone", taper=(0.94, 0.94))
	for sx in (-1, 1):
		for sy in (-1, 1):
			m.box((sx * 0.86, sy * 0.86, 1.2), (0.3, 0.3, 1.8), "StoneDark", taper=(0.7, 0.7))
	m.box((0, -0.86, 0.85), (0.62, 0.08, 1.1), "Timber")
	m.box((0, -0.875, 0.85), (0.52, 0.06, 0.96), "WoodDark")
	m.tube([(1.4, 0.31, 0.04, 0.0, -0.86), (1.42, 0.31, 0.04, 0.0, -0.86)], "Timber", 4, phase=0.0)
	for z in (2.1, 2.9):
		m.box((0, -0.82, z), (0.12, 0.06, 0.42), "Window")
		m.box((0.82, 0, z), (0.06, 0.12, 0.42), "Window")
		m.box((-0.82, 0, z), (0.06, 0.12, 0.42), "Window")
	m.box((0, 0, 3.67), (1.95, 1.95, 0.15), "StoneDark")
	for sx in (-1, 1):
		for sy in (-1, 1):
			m.box((sx * 0.8, sy * 0.8, 4.35), (0.3, 0.3, 1.2), "Stone")
	for (x, y, sx, sy) in [(0, -0.8, 1.3, 0.2), (0, 0.8, 1.3, 0.2), (-0.8, 0, 0.2, 1.3), (0.8, 0, 0.2, 1.3)]:
		m.box((x, y, 3.88), (sx, sy, 0.28), "Stone")
	m.box((0, 0, 4.86), (1.75, 0.16, 0.16), "Timber")
	m.box((0, 0, 5.01), (2.15, 2.15, 0.14), "StoneDark")
	m.tube([(5.08, 1.58, 1.58), (6.35, 0.0, 0.0)], "Roof", 4, phase=math.pi / 4)
	m.rod((0, 0, 6.2), (0, 0, 6.75), 0.025, 0.02, "Metal", 4)
	m.box((0, 0, 6.58), (0.24, 0.03, 0.03), "Metal")


BELL_PIVOT = (0.0, 0.0, 4.78)   # 종탑 공간에서 종이 매달린 곳 — 종 메시의 원점


def build_bell(m):
	m.tube([(-0.74, 0.43, 0.43), (-0.68, 0.42, 0.42), (-0.50, 0.33, 0.33), (-0.25, 0.27, 0.27),
	        (-0.12, 0.24, 0.24), (-0.07, 0.15, 0.15), (-0.06, 0.0, 0.0)], "Bronze", 12)
	m.tube([(-0.62, 0.425, 0.425), (-0.58, 0.40, 0.40)], "Gold", 12)
	m.box((0, 0, -0.03), (0.5, 0.14, 0.1), "WoodDark")


def build_bell_rope(m):
	m.rod((0.28, -0.98, 3.62), (0.30, -1.06, 0.95), 0.022, 0.022, "Rope", 5)
	m.rod((0.30, -1.06, 1.35), (0.302, -1.065, 1.0), 0.045, 0.045, "Cloth_Main", 6)
	m.rod((0.302, -1.065, 1.0), (0.303, -1.068, 0.82), 0.022, 0.016, "Rope", 5)


# ── 울타리 · 성벽 (한 칸, X 방향으로 놓인다) ──

def fence_wood(m):
	m.box((0, 0, 0.42), (0.11, 0.11, 0.84), "WoodDark")
	m.tube([(0.84, 0.078, 0.078), (0.92, 0.0, 0.0)], "WoodDark", 4, phase=math.pi / 4)
	for z in (0.30, 0.62):
		m.box((0, 0.0, z), (1.0, 0.05, 0.09), "Wood")


def fence_corner(m):
	m.box((0, 0, 0.48), (0.16, 0.16, 0.96), "WoodDark")
	m.tube([(0.96, 0.113, 0.113), (1.06, 0.0, 0.0)], "WoodDark", 4, phase=math.pi / 4)


def gate_post(m):
	m.box((0, 0, 0.75), (0.2, 0.2, 1.5), "Timber")
	m.box((0, 0, 1.53), (0.26, 0.26, 0.06), "WoodDark")
	m.box((0, -0.2, 1.35), (0.06, 0.42, 0.06), "Timber")


def gate_lantern(m):
	# 문 옆 기둥의 팔 끝에 걸린 등. 되찾은 마을에서만 그린다
	m.rod((0, -0.38, 1.35), (0, -0.38, 1.25), 0.006, 0.006, "Metal", 4)
	m.xf = at(0, -0.38, 1.25)
	lantern(m, 1.3)
	m.xf = Matrix.Identity(4)


def wall_stone(m):
	rows = [(0.0, 0.32), (0.32, 0.30), (0.62, 0.30)]
	for r, (z, h) in enumerate(rows):
		x = -0.5
		widths = [0.36, 0.30, 0.34] if r % 2 == 0 else [0.22, 0.38, 0.40]
		for w in widths:
			mat = "Stone" if m.rnd.random() < 0.6 else "StoneDark"
			j = m.rnd.uniform(-0.015, 0.015)
			m.box((x + w / 2, j, z + h / 2), (w - 0.02, 0.5, h - 0.02), mat)
			x += w
	m.box((0, 0, 0.98), (1.0, 0.56, 0.1), "StoneDark")


def wall_stone_corner(m):
	m.box((0, 0, 0.62), (0.72, 0.72, 1.24), "Stone", taper=(0.92, 0.92))
	m.box((0, 0, 1.30), (0.8, 0.8, 0.12), "StoneDark")
	m.tube([(1.36, 0.42, 0.42), (1.6, 0.0, 0.0)], "Roof", 4, phase=math.pi / 4)


# ── 나무 · 바위 · 풀 ──

def trunk(m, h, r0, r1, mat="Bark", lean=(0.0, 0.0)):
	m.tube([(0.0, r0 * 1.25, r0 * 1.25), (0.12, r0, r0), (h * 0.6, (r0 + r1) / 2, (r0 + r1) / 2, lean[0] * 0.6, lean[1] * 0.6),
	        (h, r1, r1, lean[0], lean[1])], mat, 6, jit=0.08)


def blob(m, c, r, mat, n=7, rings=4, jit=0.14):
	m.sphere(c, r, mat, n, rings, jit=jit)


def tree_broadleaf_a(m):
	trunk(m, 1.2, 0.12, 0.07)
	m.rod((0.0, 0.0, 0.9), (0.28, 0.05, 1.25), 0.05, 0.03, "Bark", 5)
	m.rod((0.0, 0.0, 0.95), (-0.26, -0.04, 1.28), 0.05, 0.03, "Bark", 5)
	blob(m, (0.0, 0.02, 1.62), (0.62, 0.58, 0.52), "Leaf")
	blob(m, (0.34, 0.12, 1.36), (0.40, 0.38, 0.36), "LeafLight")
	blob(m, (-0.32, -0.08, 1.40), (0.42, 0.40, 0.36), "Leaf")
	blob(m, (0.05, -0.22, 1.92), (0.34, 0.32, 0.30), "LeafLight")


def tree_broadleaf_b(m):
	trunk(m, 1.5, 0.11, 0.06, lean=(0.06, 0.02))
	m.rod((0.04, 0.0, 1.1), (-0.3, 0.06, 1.45), 0.045, 0.025, "Bark", 5)
	blob(m, (0.08, 0.02, 1.95), (0.48, 0.46, 0.50), "LeafDry")
	blob(m, (-0.28, 0.06, 1.55), (0.36, 0.34, 0.32), "Leaf")
	blob(m, (0.30, -0.06, 1.62), (0.32, 0.30, 0.30), "LeafDry")


def pine_tiers(m, tiers, mat="Pine", x=0.0, y=0.0):
	for (z0, z1, r) in tiers:
		m.tube([(z0, r, r * 0.95, x, y), (z0 + (z1 - z0) * 0.25, r * 0.92, r * 0.88, x, y), (z1, 0.0, 0.0, x, y)], mat, 7, jit=0.10)


def tree_pine_a(m):
	trunk(m, 0.6, 0.10, 0.08)
	pine_tiers(m, [(0.35, 1.25, 0.64), (0.85, 1.72, 0.50), (1.30, 2.15, 0.34)])


def tree_pine_b(m):
	trunk(m, 0.55, 0.09, 0.07)
	pine_tiers(m, [(0.30, 1.05, 0.50), (0.70, 1.45, 0.42), (1.10, 1.90, 0.34), (1.55, 2.55, 0.24)])


def tree_dead_a(m):
	trunk(m, 1.6, 0.11, 0.035, "DeadWood", lean=(0.05, -0.03))
	for (p0, p1, r) in [((0.0, 0.0, 0.8), (0.42, 0.10, 1.25), 0.045), ((0.02, 0.0, 1.05), (-0.40, -0.05, 1.45), 0.04),
	                    ((0.03, 0.0, 1.3), (0.22, -0.2, 1.75), 0.03), ((0.3, 0.07, 1.12), (0.55, 0.05, 1.18), 0.02),
	                    ((-0.25, -0.03, 1.3), (-0.42, 0.10, 1.62), 0.02)]:
		m.rod(p0, p1, r, r * 0.3, "DeadWood", 4)


def tree_dead_b(m):
	m.tube([(0.0, 0.17, 0.17), (0.1, 0.13, 0.13), (0.7, 0.11, 0.11), (0.95, 0.10, 0.09, 0.02, 0.0)], "DeadWood", 6, jit=0.1)
	for k in range(5):
		a = TAU * k / 5
		h = 0.95 + m.rnd.uniform(0.08, 0.28)
		m.rod((math.cos(a) * 0.05, math.sin(a) * 0.05, 0.9), (math.cos(a) * 0.08, math.sin(a) * 0.08, h), 0.04, 0.0, "DeadWood", 4)
	m.rod((0.08, 0.0, 0.6), (0.35, 0.05, 0.82), 0.035, 0.01, "DeadWood", 4)


def woods_clump(m, variant):
	# 깊은 숲(World::kWoods) 한 칸을 메우는 덩어리. 나무 셋을 한 메시로 묶어 그리는 수를 줄인다
	spots = [(-0.25, 0.2, 1.0), (0.28, 0.12, 0.85), (0.0, -0.28, 0.9)] if variant == 0 else \
	        [(-0.22, -0.18, 0.95), (0.25, -0.1, 1.05), (0.02, 0.28, 0.8)]
	for (x, y, s) in spots:
		m.tube([(0.0, 0.07 * s, 0.07 * s, x, y), (0.4 * s, 0.05 * s, 0.05 * s, x, y)], "Bark", 5)
		pine_tiers(m, [(0.25 * s, 1.1 * s, 0.5 * s), (0.7 * s, 1.6 * s, 0.38 * s), (1.15 * s, 2.0 * s, 0.25 * s)], x=x, y=y)


def nat_stump(m):
	m.tube([(0.0, 0.22, 0.21), (0.08, 0.17, 0.165), (0.26, 0.15, 0.15)], "Bark", 7, jit=0.08)
	m.tube([(0.26, 0.15, 0.15), (0.27, 0.13, 0.13)], "Wood", 7)
	for k in range(3):
		a = TAU * k / 3 + 0.4
		m.rod((math.cos(a) * 0.1, math.sin(a) * 0.1, 0.06), (math.cos(a) * 0.32, math.sin(a) * 0.32, 0.0), 0.05, 0.02, "Bark", 4)


def nat_log(m):
	m.rod((-0.5, 0.0, 0.13), (0.5, 0.03, 0.12), 0.13, 0.12, "Bark", 7)
	m.rod((-0.505, 0.0, 0.13), (-0.51, 0.0, 0.13), 0.115, 0.115, "Wood", 7)
	m.rod((0.15, 0.02, 0.2), (0.3, -0.1, 0.38), 0.03, 0.01, "Bark", 4)
	blob(m, (-0.1, 0.0, 0.24), (0.14, 0.1, 0.05), "Moss", 6, 3, 0.2)


def rock(m, c, r, mat="Stone", n=6, jit=0.22):
	m.sphere(c, r, mat, n, 3, jit=jit)


def nat_rock_small_a(m):
	rock(m, (0, 0, 0.06), (0.16, 0.13, 0.11))


def nat_rock_small_b(m):
	rock(m, (0.02, 0, 0.05), (0.13, 0.15, 0.09), "StoneDark")
	rock(m, (-0.12, 0.08, 0.03), (0.07, 0.06, 0.05), "Stone")


def nat_rock_medium(m):
	rock(m, (0, 0, 0.14), (0.36, 0.30, 0.26), "Stone", 7)
	blob(m, (0.02, 0.06, 0.32), (0.22, 0.18, 0.06), "Moss", 6, 3, 0.2)


def nat_rock_large(m):
	rock(m, (0, 0.05, 0.28), (0.60, 0.48, 0.48), "Stone", 7, 0.18)
	rock(m, (0.42, -0.25, 0.14), (0.30, 0.26, 0.24), "StoneDark", 6)
	rock(m, (-0.38, -0.30, 0.08), (0.18, 0.15, 0.12), "Stone", 6)


def nat_rock_flat(m):
	rock(m, (0, 0, 0.03), (0.42, 0.34, 0.07), "StoneDark", 7, 0.15)


def blades(m, k, h, mat, spread=0.12, lean=0.08):
	for i in range(k):
		a = TAU * i / k + m.rnd.uniform(-0.3, 0.3)
		r = m.rnd.uniform(0.0, spread)
		x, y = math.cos(a) * r, math.sin(a) * r
		hh = h * m.rnd.uniform(0.7, 1.15)
		m.rod((x, y, 0.0), (x + math.cos(a) * lean, y + math.sin(a) * lean, hh), 0.022, 0.0, mat, 3)


def nat_grass_a(m):
	blades(m, 7, 0.24, "Grass")


def nat_grass_b(m):
	blades(m, 9, 0.34, "GrassDry", 0.16, 0.12)


def nat_bush_a(m):
	blob(m, (0.0, 0.0, 0.2), (0.34, 0.30, 0.24), "Leaf")
	blob(m, (0.2, -0.1, 0.16), (0.2, 0.18, 0.16), "LeafLight")


def nat_bush_b(m):
	blob(m, (-0.12, 0.0, 0.16), (0.24, 0.22, 0.2), "LeafDry")
	blob(m, (0.16, 0.06, 0.18), (0.26, 0.22, 0.22), "Leaf")
	blob(m, (0.0, -0.14, 0.1), (0.16, 0.14, 0.12), "LeafDry")


def nat_flowers(m):
	blades(m, 5, 0.16, "Grass", 0.1, 0.05)
	for i in range(5):
		a = TAU * i / 5 + 0.3
		x, y = math.cos(a) * 0.1, math.sin(a) * 0.1
		h = m.rnd.uniform(0.16, 0.26)
		m.rod((x, y, 0.0), (x, y, h), 0.008, 0.008, "Grass", 3)
		m.tube([(h - 0.01, 0.035, 0.035, x, y), (h + 0.02, 0.025, 0.025, x, y)], "Flower" if i % 2 else "FlowerDusk", 5)


def nat_reeds(m):
	blades(m, 9, 0.6, "GrassDry", 0.14, 0.06)
	for i in range(3):
		a = TAU * i / 3
		x, y = math.cos(a) * 0.07, math.sin(a) * 0.07
		m.rod((x, y, 0.0), (x, y, 0.62), 0.008, 0.008, "GrassDry", 3)
		m.tube([(0.50, 0.022, 0.022, x, y), (0.62, 0.022, 0.022, x, y)], "WoodDark", 5)


def nat_mushrooms(m):
	for (x, y, h, r) in [(0, 0, 0.12, 0.07), (0.1, 0.05, 0.08, 0.05), (-0.07, 0.08, 0.06, 0.04)]:
		m.rod((x, y, 0.0), (x, y, h), 0.016, 0.014, "Paper", 4)
		m.tube([(h - 0.01, r, r, x, y), (h + 0.02, r * 0.7, r * 0.7, x, y), (h + 0.035, 0.0, 0.0, x, y)], "Mushroom", 6)


# ── 바닥 (1x1 칸, 윗면이 땅 높이 0) ──

def ground(m, mat):
	m.box((0, 0, -0.05), (1.0, 1.0, 0.1), mat)


def gnd_plaza(m):
	ground(m, "StoneDark")
	for (x, y) in [(-0.25, -0.25), (0.25, -0.25), (-0.25, 0.25), (0.25, 0.25)]:
		w = 0.44 + m.rnd.uniform(-0.03, 0.02)
		m.box((x, y, 0.01), (w, w, 0.02), "Plaza", taper=(0.95, 0.95))


def gnd_woods(m):
	ground(m, "Moss")
	for k in range(4):
		x, y = m.rnd.uniform(-0.4, 0.4), m.rnd.uniform(-0.4, 0.4)
		m.box((x, y, 0.005), (0.12, 0.08, 0.01), "LeafDry", M=at(x, y, 0) @ rot("Z", m.rnd.uniform(0, 180)) @ at(-x, -y, 0))


# ── 마을의 물건 ──

def crate(m, c, s, M=None):
	x, y, z = c
	m.box((x, y, z + s / 2), (s, s, s), "Wood", M)
	for zz in (z + 0.03, z + s - 0.03):
		m.box((x, y, zz), (s + 0.02, s + 0.02, 0.05), "Timber", M)
	for (dx, dy) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
		m.box((x + dx * s / 2, y + dy * s / 2, z + s / 2), (0.05, 0.05, s), "Timber", M)


def prp_crate(m):
	crate(m, (0, 0, 0), 0.5)


def prp_crates(m):
	crate(m, (-0.27, 0.0, 0.0), 0.48)
	crate(m, (0.26, 0.04, 0.0), 0.44)
	crate(m, (0.0, 0.02, 0.44), 0.4, M=at(0, 0.02, 0) @ rot("Z", 14) @ at(0, -0.02, 0))


def prp_barrel(m):
	spec = [(0.0, 0.2, 0.2), (0.12, 0.23, 0.23), (0.32, 0.245, 0.245), (0.52, 0.23, 0.23), (0.64, 0.2, 0.2)]
	m.tube(spec, "Wood", 10)
	for z in (0.1, 0.54):
		band(m, spec, z - 0.025, z + 0.025, 0.008, "Metal", 10)
	m.tube([(0.64, 0.18, 0.18), (0.65, 0.17, 0.17)], "WoodDark", 10)


def prp_supply(m):
	crate(m, (0, 0, 0), 0.46)
	blob(m, (0.0, 0.0, 0.58), (0.24, 0.2, 0.15), "Supply", 7, 4, 0.1)
	m.tube([(0.5, 0.24, 0.02), (0.68, 0.18, 0.02)], "Rope", 4, phase=0.0)


def prp_rubble(m):
	for k in range(9):
		x, y = m.rnd.uniform(-0.38, 0.38), m.rnd.uniform(-0.3, 0.3)
		s = m.rnd.uniform(0.1, 0.22)
		m.sphere((x, y, s * 0.35), (s, s * 0.85, s * 0.6), m.rnd.choice(["StoneDark", "Rubble", "Stone"]), 5, 3, jit=0.25)
	m.box((0.05, 0.0, 0.18), (0.9, 0.1, 0.1), "Timber", M=at(0.05, 0, 0.18) @ rot("Y", 14) @ rot("Z", 25) @ at(-0.05, 0, -0.18))


def prp_sign(m):
	m.box((-0.3, 0, 0.75), (0.1, 0.1, 1.5), "WoodDark")
	m.box((-0.05, 0, 1.38), (0.56, 0.07, 0.07), "WoodDark")
	for x in (-0.06, 0.18):
		m.rod((x, 0, 1.35), (x, 0, 1.24), 0.006, 0.006, "Metal", 3)
	m.box((0.06, 0, 1.06), (0.36, 0.05, 0.36), "Wood")
	m.box((0.06, -0.03, 1.06), (0.22, 0.015, 0.22), "Cloth_Main")


def prp_lantern_post(m):
	m.box((0, 0, 0.85), (0.12, 0.12, 1.7), "Timber")
	m.box((0, 0, 0.06), (0.22, 0.22, 0.12), "StoneDark")
	m.box((0.16, 0, 1.62), (0.36, 0.07, 0.07), "Timber")
	m.rod((0.3, 0, 1.6), (0.3, 0, 1.52), 0.006, 0.006, "Metal", 3)
	m.xf = at(0.3, 0, 1.52)
	lantern(m, 1.3)
	m.xf = Matrix.Identity(4)


def prp_planter(m):
	m.box((0, 0, 0.12), (0.56, 0.36, 0.24), "Wood", taper=(1.05, 1.05))
	m.box((0, 0, 0.245), (0.5, 0.3, 0.02), "Dirt")
	blob(m, (-0.13, 0.0, 0.33), (0.13, 0.12, 0.12), "Leaf", 6, 3)
	blob(m, (0.12, 0.02, 0.35), (0.14, 0.12, 0.13), "LeafLight", 6, 3)
	for (x, mat) in ((-0.05, "Flower"), (0.2, "FlowerDusk")):
		m.tube([(0.42, 0.03, 0.03, x, -0.06), (0.45, 0.022, 0.022, x, -0.06)], mat, 5)


def prp_banner(m):
	m.box((0, 0.05, 0.95), (0.08, 0.08, 1.9), "WoodDark")
	m.box((0, 0.05, 0.05), (0.2, 0.2, 0.1), "StoneDark")
	m.box((0.0, 0.0, 1.78), (0.62, 0.05, 0.05), "WoodDark")
	m.slab([(-0.26, 0.0, 1.0), (0.26, 0.0, 1.0), (0.26, 0.0, 1.76), (-0.26, 0.0, 1.76)], (0, -0.02, 0), "Cloth_Main")
	m.slab([(-0.26, 0.0, 1.0), (0.0, 0.0, 1.12), (0.0, 0.0, 0.86), (-0.26, 0.0, 0.84)], (0, -0.02, 0), "Cloth_Main")
	m.slab([(0.0, 0.0, 1.12), (0.26, 0.0, 1.0), (0.26, 0.0, 0.84), (0.0, 0.0, 0.86)], (0, -0.02, 0), "Cloth_Main")
	m.tube([(1.28, 0.0, 0.0, 0.0, -0.03), (1.38, 0.09, 0.012, 0.0, -0.03), (1.48, 0.0, 0.0, 0.0, -0.03)], "Cloth_Sub", 4, phase=0.0)
	m.box((0, -0.012, 1.72), (0.54, 0.03, 0.05), "Cloth_Sub")


def prp_bench(m):
	m.box((0, 0, 0.33), (0.95, 0.3, 0.06), "Wood")
	for x in (-0.38, 0.38):
		for y in (-0.1, 0.1):
			m.box((x, y, 0.15), (0.06, 0.06, 0.3), "WoodDark")
		m.box((x, 0, 0.1), (0.06, 0.24, 0.05), "WoodDark")


def prp_well(m):
	m.tube([(0.0, 0.5, 0.5), (0.5, 0.48, 0.48)], "Stone", 10)
	m.tube([(0.5, 0.40, 0.40), (0.51, 0.40, 0.40)], "Water", 10)
	for k in range(10):
		a = TAU * (k + 0.5) / 10
		x, y = math.cos(a) * 0.45, math.sin(a) * 0.45
		m.box((x, y, 0.56), (0.17, 0.12, 0.12), "StoneDark" if k % 2 else "Stone",
		      M=at(x, y, 0.56) @ rot("Z", math.degrees(a) + 90) @ at(-x, -y, -0.56))
	for sx in (-1, 1):
		m.box((sx * 0.46, 0, 0.95), (0.08, 0.08, 0.9), "WoodDark")
	m.rod((-0.46, 0, 1.2), (0.46, 0, 1.2), 0.035, 0.035, "Wood", 6)
	for side in (-1, 1):
		roof_slab(m, -0.6, 0.6, 0.38, 1.36, 1.62, side, thick=0.05)
	m.rod((0.0, 0.0, 1.17), (0.0, 0.0, 0.92), 0.008, 0.008, "Rope", 3)
	m.tube([(0.78, 0.07, 0.07), (0.92, 0.085, 0.085)], "Wood", 6)


def prp_campfire(m):
	for k in range(8):
		a = TAU * k / 8
		rock(m, (math.cos(a) * 0.3, math.sin(a) * 0.3, 0.05), (0.08, 0.07, 0.06), "Stone" if k % 2 else "StoneDark", 5, 0.2)
	for k in range(4):
		a = TAU * k / 4 + 0.3
		m.rod((math.cos(a) * 0.24, math.sin(a) * 0.24, 0.02), (math.cos(a) * 0.03, math.sin(a) * 0.03, 0.28), 0.035, 0.025, "Wood", 5)
	m.tube([(0.04, 0.15, 0.15), (0.20, 0.13, 0.12), (0.40, 0.06, 0.06), (0.58, 0.0, 0.0, 0.02, 0.0)], "Flame", 6, jit=0.18)
	m.tube([(0.04, 0.08, 0.08), (0.32, 0.0, 0.0)], "FlameCore", 5, jit=0.1)


def prp_torch(m):
	m.rod((0, 0, 0.0), (0, 0, 1.05), 0.03, 0.025, "WoodDark", 5)
	m.tube([(1.0, 0.04, 0.04), (1.08, 0.065, 0.065)], "Metal", 6)
	m.tube([(1.08, 0.06, 0.06), (1.16, 0.065, 0.06), (1.30, 0.0, 0.0, 0.01, 0.0)], "Flame", 5, jit=0.15)
	m.tube([(1.08, 0.035, 0.035), (1.20, 0.0, 0.0)], "FlameCore", 4)


def prp_gravestone_a(m):
	p = (0.0, 0.0, 0.0)
	tilt = rot("X", -6) @ rot("Y", 4)
	m.box((0, 0, 0.2), (0.38, 0.12, 0.4), "Stone", M=tilt)
	m.rod((-0.19, 0, 0.4), (0.19, 0, 0.4), 0.19, 0.19, "Stone", 8, M=tilt, flat=0.32)
	m.sphere((0, -0.25, 0.0), (0.24, 0.3, 0.07), "Dirt", 7, 3)


def prp_gravestone_b(m):
	tilt = rot("Y", -8)
	m.box((0, 0, 0.34), (0.07, 0.06, 0.68), "WoodDark", M=tilt)
	m.box((0, 0, 0.5), (0.34, 0.06, 0.06), "WoodDark", M=tilt)
	m.sphere((0, -0.25, 0.0), (0.24, 0.3, 0.07), "Dirt", 7, 3)


def wheel(m, c, r, M=None):
	pts = []
	for k in range(8):
		a = TAU * k / 8
		pts.append((c[0] + math.cos(a) * r, c[1], c[2] + math.sin(a) * r))
	for a, b in zip(pts, pts[1:] + pts[:1]):
		m.rod(a, b, 0.035, 0.035, "Wood", 4, M=M)
	m.rod((c[0], c[1] - 0.05, c[2]), (c[0], c[1] + 0.05, c[2]), 0.06, 0.06, "WoodDark", 6, M=M)
	for k in range(4):
		a = TAU * k / 8
		m.rod((c[0] + math.cos(a) * r, c[1], c[2] + math.sin(a) * r), (c[0] - math.cos(a) * r, c[1], c[2] - math.sin(a) * r),
		      0.018, 0.018, "Wood", 4, M=M)


def prp_cart_broken(m):
	tilt = at(-0.5, 0, 0) @ rot("Y", -12) @ at(0.5, 0, 0)
	m.box((0, 0, 0.36), (1.0, 0.6, 0.06), "Wood", M=tilt)
	for y in (-0.3, 0.3):
		m.box((0, y, 0.48), (1.0, 0.05, 0.2), "Wood", M=tilt)
	m.box((-0.5, 0, 0.48), (0.05, 0.6, 0.2), "Wood", M=tilt)
	wheel(m, (-0.2, -0.36, 0.3), 0.3)
	wheel(m, (0.0, 0.0, 0.0), 0.3, M=at(0.55, 0.55, 0.04) @ rot("X", 90) @ rot("Z", 20))
	for y in (-0.22, 0.22):
		m.rod((0.5, y, 0.32), (1.05, y * 1.1, 0.02), 0.03, 0.025, "WoodDark", 4)
	crate(m, (-0.2, 0.05, 0.42), 0.26, M=tilt)


def prp_haystack(m):
	blob(m, (0, 0, 0.25), (0.48, 0.42, 0.32), "Thatch", 8, 4, 0.1)
	m.tube([(0.4, 0.28, 0.25), (0.72, 0.0, 0.0)], "Thatch", 8, jit=0.12)
	m.rod((0.1, 0.0, 0.5), (0.3, -0.1, 0.95), 0.015, 0.015, "Wood", 4)


# ── 줍는 것 (원점 = 땅) ──

def itm_heal(m):
	m.tube([(0.0, 0.07, 0.07), (0.03, 0.10, 0.10), (0.14, 0.10, 0.10), (0.19, 0.05, 0.05), (0.25, 0.034, 0.034), (0.28, 0.034, 0.034)], "Potion", 8)
	m.tube([(0.27, 0.03, 0.03), (0.32, 0.028, 0.028)], "Wood", 6)
	m.tube([(0.2, 0.052, 0.052), (0.22, 0.05, 0.05)], "Rope", 6)


def itm_oil(m):
	m.tube([(0.0, 0.11, 0.08), (0.04, 0.13, 0.095), (0.12, 0.12, 0.09), (0.17, 0.05, 0.05), (0.25, 0.035, 0.035)], "Oil", 8)
	m.tube([(0.24, 0.032, 0.032), (0.29, 0.03, 0.03)], "Wood", 6)
	m.tube([(0.13, 0.1, 0.075), (0.15, 0.085, 0.065)], "Leather", 8)


def itm_torch(m):
	M = at(0, 0, 0.05) @ rot("Y", 80)
	m.rod((0, 0, -0.18), (0, 0, 0.16), 0.022, 0.032, "Wood", 5, M=M)
	m.rod((0, 0, 0.10), (0, 0, 0.20), 0.042, 0.042, "Rope", 6, M=M)


def crystal(m, c, h, r, mat, M=None):
	m.tube([(c[2], 0.0, 0.0, c[0], c[1]), (c[2] + h * 0.35, r, r, c[0], c[1]), (c[2] + h, 0.0, 0.0, c[0], c[1])], mat, 5, M=M)


def itm_weapon_stone(m):
	crystal(m, (0, 0, 0), 0.30, 0.07, "Crystal")
	crystal(m, (0.0, 0.0, 0.0), 0.22, 0.05, "Crystal", M=at(0.07, 0.02, 0) @ rot("Y", 25))
	crystal(m, (0.0, 0.0, 0.0), 0.18, 0.045, "Crystal", M=at(-0.06, -0.03, 0) @ rot("Y", -30))
	rock(m, (0, 0, 0.02), (0.13, 0.11, 0.04), "StoneDark", 6, 0.15)


def itm_soul_stone(m):
	crystal(m, (0, 0, 0.14), 0.30, 0.09, "Soul")


def itm_gold(m):
	for k, (x, y) in enumerate([(0, 0), (0.005, 0.004), (-0.004, 0.0)]):
		m.tube([(k * 0.028, 0.07, 0.07, x, y), (k * 0.028 + 0.026, 0.07, 0.07, x, y)], "Gold", 10)
	m.rod((0.11, -0.02, 0.07), (0.11, 0.006, 0.07), 0.07, 0.07, "Gold", 10, M=at(0.11, 0, 0.07) @ rot("Z", 30) @ at(-0.11, 0, -0.07))


def itm_magnet(m):
	pts = [(-0.08, 0, 0.28), (-0.08, 0, 0.12)]
	arc = [(-0.08 * math.cos(t), 0, 0.12 - 0.08 * math.sin(t)) for t in [math.radians(a) for a in (0, 45, 90, 135, 180)]]
	m.rod((-0.08, 0, 0.30), (-0.08, 0, 0.12), 0.03, 0.03, "Magnet", 6)
	m.rod((0.08, 0, 0.30), (0.08, 0, 0.12), 0.03, 0.03, "Magnet", 6)
	for a, b in zip(arc, arc[1:]):
		m.rod(a, b, 0.03, 0.03, "Magnet", 6)
	for x in (-0.08, 0.08):
		m.rod((x, 0, 0.30), (x, 0, 0.35), 0.031, 0.031, "Steel", 6)


# ── 까마귀 ──

def crow_body(m, flying):
	m.rod((0, 0.12, 0.14), (0, -0.10, 0.20), 0.0, 0.0, "Crow", 6,
	      spec=[(0.0, 0.035, 0.03), (0.35, 0.075, 0.07), (0.85, 0.058, 0.058), (1.0, 0.03, 0.03)])
	m.sphere((0, -0.12, 0.235), (0.052, 0.055, 0.05), "Crow", 6, 3)
	m.rod((0, -0.16, 0.235), (0, -0.235, 0.222), 0.02, 0.0, "Beak", 4)
	for sx in (-1, 1):
		m.box((sx * 0.032, -0.15, 0.25), (0.012, 0.012, 0.012), "Eye")
	m.rod((0, 0.10, 0.16), (0, 0.25, 0.13 if not flying else 0.17), 0.05, 0.035, "Crow", 4, flat=0.22)
	if not flying:
		for sx in (-1, 1):
			m.rod((sx * 0.055, -0.06, 0.20), (sx * 0.05, 0.16, 0.15), 0.045, 0.02, "Crow", 4, flat=0.4)
			m.rod((sx * 0.025, 0.0, 0.12), (sx * 0.025, 0.0, 0.0), 0.007, 0.007, "Beak", 3)
	else:
		for sx in (-1, 1):
			m.rod((sx * 0.03, -0.02, 0.2), (sx * 0.22, 0.02, 0.27), 0.0, 0.0, "Crow", 4,
			      spec=[(0.0, 0.06, 0.012), (0.6, 0.075, 0.01), (1.0, 0.04, 0.008)])
			m.rod((sx * 0.21, 0.02, 0.27), (sx * 0.38, 0.06, 0.22), 0.0, 0.0, "Crow", 4,
			      spec=[(0.0, 0.045, 0.01), (1.0, 0.0, 0.0)])


# ═══ 파트 목록 ══════════════════════════════════════════════════════════
#
# 슬롯마다 인덱스가 순서대로 매겨진다. **순서를 바꾸지 말고 뒤에 덧붙일 것.**
# npc_looks.txt에 인덱스가 숫자로 박혀 있다. -1은 언제나 "없음".
#

GENDERS = [("M", "Chr_Head_M"), ("F", "Chr_Head_F")]

HAIRS = [
	# key              길이     메시
	("Short_Crop",     "short", hair_crop),
	("Short_Messy",    "short", hair_messy),
	("Short_Bob",      "short", hair_bob),
	("Long_Straight",  "long",  hair_long_straight),
	("Long_Ponytail",  "long",  hair_ponytail),
	("Long_Braid",     "long",  hair_braid),
	("Long_Bun",       "long",  hair_bun),
]

BEARDS = [
	("Mustache", beard_mustache),
	("Full",     beard_full),
	("Long",     beard_long),
]

HEADWEAR = [
	# key            머리카락을 가리나  수염을 가리나
	("Hood",         True,  False, hat_hood),
	("Helmet",       False, False, hat_helmet),
	("HelmClosed",   True,  True,  hat_helm_closed),
	("CapFeather",   False, False, hat_cap_feather),
	("Coif",         True,  False, hat_coif),
	("Straw",        False, False, hat_straw),
	("Wizard",       False, False, hat_wizard),
	("PlagueMask",   False, True,  hat_plague_mask),
]

OUTFITS = [
	# key       몸통 빚기      팔 갈래     다리 갈래
	("Pants",   torso_tunic,  "Cloth",    "Pants"),
	("Armor",   torso_armor,  "Armor",    "Armor"),
	("Archer",  torso_archer, "Leather",  "Pants"),
	("Robe",    torso_robe,   "Cloth",    "Robe"),
	("Apron",   torso_apron,  "Cloth",    "Pants"),
]

BACKS = [
	("Cloak",   back_cloak),
	("Quiver",  back_quiver),
	("Pack",    back_pack),
	("Satchel", back_satchel),
]

PROPS = [
	("Sword",   prop_sword),
	("Shield",  prop_shield),
	("Bow",     prop_bow),
	("Spear",   prop_spear),
	("Staff",   prop_staff),
	("Hammer",  prop_hammer),
	("Pickaxe", prop_pickaxe),
	("Lantern", prop_lantern),
	("Torch",   prop_torch),
	("Book",    prop_book),
	("Basket",  prop_basket),
	("Letter",  prop_letter),
]

# 팔 · 다리 갈래마다 토막 빚기. 메시 이름은 Chr_Arm_<갈래>_<토막>_<R|L>, Chr_Leg_<갈래>_<토막>_<R|L>
ARM_KINDS = {
	"Cloth":   {"Upper": arm_cloth_upper, "Lower": arm_cloth_lower},
	"Armor":   {"Upper": arm_armor_upper, "Lower": arm_armor_lower},
	"Leather": {"Upper": arm_cloth_upper, "Lower": arm_leather_lower},
}
LEG_KINDS = {
	"Pants": {"Upper": leg_pants_upper, "Lower": leg_pants_lower, "Foot": leg_pants_foot},
	"Armor": {"Upper": leg_armor_upper, "Lower": leg_armor_lower, "Foot": leg_armor_foot},
	"Robe":  {"Upper": leg_robe_upper, "Lower": leg_robe_lower, "Foot": leg_robe_foot},
}
ARM_BONES = {"Upper": "UpperArm", "Lower": "LowerArm"}
LEG_BONES = {"Upper": "UpperLeg", "Lower": "LowerLeg", "Foot": "Foot"}

TREE_KINDS = [
	# World::Tree::kind 순서
	("Broadleaf", ["Nat_Tree_Broadleaf_A", "Nat_Tree_Broadleaf_B"]),
	("Pine",      ["Nat_Tree_Pine_A", "Nat_Tree_Pine_B"]),
	("Dead",      ["Nat_Tree_Dead_A", "Nat_Tree_Dead_B"]),
]

PROP_KINDS = [
	# World::kProp… 순서
	("Rubble", "Prp_Rubble"),
	("Supply", "Prp_Supply"),
	("Barrel", "Prp_Barrel"),
]

DECOR_KINDS = [
	# Professions.h Decor 순서
	("Sign",    "Prp_Sign"),
	("Lantern", "Prp_LanternPost"),
	("Planter", "Prp_Planter"),
	("Banner",  "Prp_Banner"),
	("Bench",   "Prp_Bench"),
	("Crates",  "Prp_Crates"),
]

TILE_KINDS = [
	# World 타일 번호 → 바닥 메시 (집 · 나무 · 울타리 칸은 바닥이 풀이고 그 위에 물체가 선다)
	(0, "Grass", "Gnd_Grass"),
	(1, "Path",  "Gnd_Path"),
	(2, "Plaza", "Gnd_Plaza"),
	(6, "Woods", "Gnd_Woods"),
]

ITEM_KINDS = [
	("HealPack",    "Itm_HealPack"),
	("Torch",       "Itm_Torch"),
	("Oil",         "Itm_Oil"),
	("WeaponStone", "Itm_WeaponStone"),
	("SoulStone",   "Itm_SoulStone"),
	("Gold",        "Itm_Gold"),
	("Magnet",      "Itm_Magnet"),
]


# 리그 없는 메시의 분류 — 분류마다 Env_<분류>.glb 하나
STATIC_FOLDERS = ("Building", "Nature", "Ground", "Prop", "Item", "Creature", "Effect", "Pickup", "Marker", "Interior")


def collect_builders():
	"""(메시 이름, 분류 폴더, 빚는 함수) 목록. 이 순서대로 만든다."""
	out = []
	add = lambda name, folder, fn: out.append((name, folder, fn))

	for g, name in GENDERS:
		add(name, "Character", lambda m, g=g: build_head(m, g))
	for key, _, fn in HAIRS:
		add("Chr_Hair_" + key, "Character", fn)
	for key, _, fn in HAIRS:
		add("Chr_Hair_%s_Hat" % key, "Character", lambda m, fn=fn: fn(m, True))
	for key, fn in BEARDS:
		add("Chr_Beard_" + key, "Character", fn)
	for key, _, _, fn in HEADWEAR:
		add("Chr_Hat_" + key, "Character", fn)
	for key, torso, _, _ in OUTFITS:
		for g, _ in GENDERS:
			add("Chr_Torso_%s_%s" % (g, key), "Character", lambda m, g=g, torso=torso: torso(m, g))
	for kind, pieces in ARM_KINDS.items():
		for piece, fn in pieces.items():
			add("Chr_Arm_%s_%s_R" % (kind, piece), "Character", fn)
			add("Chr_Arm_%s_%s_L" % (kind, piece), "Character", mirrored(fn))
	for kind, pieces in LEG_KINDS.items():
		for piece, fn in pieces.items():
			add("Chr_Leg_%s_%s_R" % (kind, piece), "Character", fn)
			add("Chr_Leg_%s_%s_L" % (kind, piece), "Character", mirrored(fn))
	for key, fn in BACKS:
		add("Chr_Back_" + key, "Character", fn)
	for key, fn in PROPS:
		add("Chr_Prop_" + key, "Character", fn)

	for (W, D) in HOUSE_SIZES:
		add("Bld_House_%dx%d" % (W, D), "Building", lambda m, W=W, D=D: build_house(m, W, D, False))
		add("Bld_House_%dx%d_Ruined" % (W, D), "Building", lambda m, W=W, D=D: build_house(m, W, D, True))
	add("Bld_House_Door", "Building", lambda m: build_door(m, False))
	add("Bld_House_Door_Broken", "Building", lambda m: build_door(m, True))
	add("Bld_BellTower", "Building", build_bell_tower)
	add("Bld_BellTower_Bell", "Building", build_bell)
	add("Bld_BellTower_Rope", "Building", build_bell_rope)
	add("Bld_Fence_Wood", "Building", fence_wood)
	add("Bld_Fence_Corner", "Building", fence_corner)
	add("Bld_Fence_GatePost", "Building", gate_post)
	add("Bld_Fence_GateLantern", "Building", gate_lantern)
	add("Bld_Wall_Stone", "Building", wall_stone)
	add("Bld_Wall_Stone_Corner", "Building", wall_stone_corner)

	add("Nat_Tree_Broadleaf_A", "Nature", tree_broadleaf_a)
	add("Nat_Tree_Broadleaf_B", "Nature", tree_broadleaf_b)
	add("Nat_Tree_Pine_A", "Nature", tree_pine_a)
	add("Nat_Tree_Pine_B", "Nature", tree_pine_b)
	add("Nat_Tree_Dead_A", "Nature", tree_dead_a)
	add("Nat_Tree_Dead_B", "Nature", tree_dead_b)
	add("Nat_Woods_A", "Nature", lambda m: woods_clump(m, 0))
	add("Nat_Woods_B", "Nature", lambda m: woods_clump(m, 1))
	add("Nat_Stump", "Nature", nat_stump)
	add("Nat_Log", "Nature", nat_log)
	add("Nat_Rock_Small_A", "Nature", nat_rock_small_a)
	add("Nat_Rock_Small_B", "Nature", nat_rock_small_b)
	add("Nat_Rock_Medium", "Nature", nat_rock_medium)
	add("Nat_Rock_Large", "Nature", nat_rock_large)
	add("Nat_Rock_Flat", "Nature", nat_rock_flat)
	add("Nat_Grass_A", "Nature", nat_grass_a)
	add("Nat_Grass_B", "Nature", nat_grass_b)
	add("Nat_Bush_A", "Nature", nat_bush_a)
	add("Nat_Bush_B", "Nature", nat_bush_b)
	add("Nat_Flowers", "Nature", nat_flowers)
	add("Nat_Reeds", "Nature", nat_reeds)
	add("Nat_Mushrooms", "Nature", nat_mushrooms)

	add("Gnd_Grass", "Ground", lambda m: ground(m, "Grass"))
	add("Gnd_Path", "Ground", lambda m: ground(m, "Dirt"))
	add("Gnd_Plaza", "Ground", gnd_plaza)
	add("Gnd_Woods", "Ground", gnd_woods)

	add("Prp_Crate", "Prop", prp_crate)
	add("Prp_Crates", "Prop", prp_crates)
	add("Prp_Barrel", "Prop", prp_barrel)
	add("Prp_Supply", "Prop", prp_supply)
	add("Prp_Rubble", "Prop", prp_rubble)
	add("Prp_Sign", "Prop", prp_sign)
	add("Prp_LanternPost", "Prop", prp_lantern_post)
	add("Prp_Planter", "Prop", prp_planter)
	add("Prp_Banner", "Prop", prp_banner)
	add("Prp_Bench", "Prop", prp_bench)
	add("Prp_Well", "Prop", prp_well)
	add("Prp_Campfire", "Prop", prp_campfire)
	add("Prp_Torch", "Prop", prp_torch)
	add("Prp_Gravestone_A", "Prop", prp_gravestone_a)
	add("Prp_Gravestone_B", "Prop", prp_gravestone_b)
	add("Prp_Cart_Broken", "Prop", prp_cart_broken)
	add("Prp_Haystack", "Prop", prp_haystack)

	add("Itm_HealPack", "Item", itm_heal)
	add("Itm_Oil", "Item", itm_oil)
	add("Itm_Torch", "Item", itm_torch)
	add("Itm_WeaponStone", "Item", itm_weapon_stone)
	add("Itm_SoulStone", "Item", itm_soul_stone)
	add("Itm_Gold", "Item", itm_gold)
	add("Itm_Magnet", "Item", itm_magnet)

	add("Crt_Crow_Perched", "Creature", lambda m: crow_body(m, False))
	add("Crt_Crow_Flying", "Creature", lambda m: crow_body(m, True))
	out += fx.builders()     # 발사체 · 효과 · 줍는 것 · 머리 위 표식 · 숲의 수관
	out += interior.builders(sys.modules[__name__])   # 집 안 가구 · 속이 빈 집 조각 (Models/Interior/README.md)
	return out


# ═══ Blender로 옮기기 · 내보내기 ═══════════════════════════════════════

def make_materials():
	mats = {}
	for name, (rgb, emit, _) in MATERIALS.items():
		mat = bpy.data.materials.new(name)
		mat.diffuse_color = (*rgb, 1.0)
		try:
			mat.use_nodes = True
		except Exception:
			pass
		tree = getattr(mat, "node_tree", None)
		if tree is not None:
			bsdf = tree.nodes.get("Principled BSDF")
			if bsdf is not None:
				bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
				bsdf.inputs["Roughness"].default_value = 0.9
				if emit > 0 and "Emission Color" in bsdf.inputs:
					bsdf.inputs["Emission Color"].default_value = (*rgb, 1.0)
					bsdf.inputs["Emission Strength"].default_value = emit * 0.4
		mats[name] = mat
	return mats


def to_blender(m, mats):
	names = []
	for mat in m.mats:
		if mat not in names:
			names.append(mat)
	me = bpy.data.meshes.new(m.name)
	me.from_pydata([tuple(v) for v in m.verts], [], m.faces)
	for name in names:
		me.materials.append(mats[name])
	for poly, mat in zip(me.polygons, m.mats):
		poly.material_index = names.index(mat)
	me.update()
	bm = bmesh.new()
	bm.from_mesh(me)
	bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
	bm.to_mesh(me)
	bm.free()
	me.update()
	ob = bpy.data.objects.new(m.name, me)
	return ob


def write_obj(obs, path, title=None):
	"""메시들을 OBJ 하나로. 메시마다 'o 이름'이 하나씩 — 정점 번호는 파일 전체에서 이어진다."""
	if not isinstance(obs, (list, tuple)):
		obs = [obs]
	head, body, normals, nidx = [], [], [], {}
	base, tris = 0, 0
	for ob in obs:
		me = ob.data
		verts = [v.co.copy() for v in me.vertices]
		groups, order = {}, []
		for poly in me.polygons:
			mat = me.materials[poly.material_index].name
			if mat not in groups:
				groups[mat] = []
				order.append(mat)
			vs = list(poly.vertices)
			for i in range(1, len(vs) - 1):
				tri = (vs[0], vs[i], vs[i + 1])
				a, b, c = (verts[k] for k in tri)
				n = (b - a).cross(c - a)
				if n.length < 1e-9:
					continue
				groups[mat].append((tri, n.normalized()))
				tris += 1
		body.append("o %s" % ob.name)
		for v in verts:
			body.append("v %.4f %.4f %.4f" % (v.x, v.z, -v.y))
		for mat in order:
			body.append("usemtl %s" % mat)
			for tri, n in groups[mat]:
				key = (round(n.x, 4), round(n.z, 4), round(-n.y, 4))
				if key not in nidx:
					nidx[key] = len(normals) + 1
					normals.append(key)
				k = nidx[key]
				body.append("f %d//%d %d//%d %d//%d" % (tri[0] + 1 + base, k, tri[1] + 1 + base, k, tri[2] + 1 + base, k))
		base += len(verts)
	head = ["# 종소리가 닿는 곳까지 — %s" % (title or obs[0].name),
	        "# tools/models/build_models.py가 만들었다. 손으로 고치지 말 것.",
	        "# Y 위, 앞 +Z, 1 = 타일 한 칸. 메시 %d개, 삼각형 %d개" % (len(obs), tris),
	        "mtllib ../materials.mtl"]
	head += ["vn %.4f %.4f %.4f" % nrm for nrm in normals]
	head.append("s off")
	with open(path, "w", encoding="utf-8") as f:
		f.write("\n".join(head + body) + "\n")
	return tris


def write_mtl(path):
	lines = ["# 종소리가 닿는 곳까지 — 모든 모델이 함께 쓰는 재질",
	         "# tools/models/build_models.py가 만들었다. 손으로 고치지 말 것.",
	         "# Kd는 기본 빛깔. '# tint <팔레트>'가 붙은 재질은 NPC · 집마다 parts.txt의 팔레트로 갈아 끼운다.",
	         "# Ke는 발광(색 x 세기). Window는 되찾은 마을에서만 켠다.", ""]
	for name, (rgb, emit, tint) in MATERIALS.items():
		lines.append("newmtl %s" % name)
		if tint:
			lines.append("# tint %s" % tint)
		lines.append("Kd %.3f %.3f %.3f" % rgb)
		if emit > 0:
			lines.append("Ke %.3f %.3f %.3f" % tuple(c * emit for c in rgb))
		lines.append("")
	with open(path, "w", encoding="utf-8") as f:
		f.write("\n".join(lines))


def obj_coords(p):
	return (p[0] + 0.0, p[2] + 0.0, -p[1] + 0.0)   # + 0.0으로 -0.0을 지운다


def write_parts(path, stats, mob_rigs, rigs=()):
	L = []
	w = L.append
	w("# 종소리가 닿는 곳까지 — 파트 목록")
	w("#")
	w("# tools/models/build_models.py가 만든다. 손으로 고치지 말고 스크립트를 고쳐 다시 돌릴 것.")
	w("# 한 줄에 하나, 칸은 공백으로 나뉜다. '#' 뒤는 설명. [이름]이 구역의 시작이다.")
	w("# 인덱스는 구역마다 0부터. -1은 '없음'. 새 파트는 언제나 구역 맨 뒤에 덧붙는다.")
	w("#")
	w("# 좌표는 OBJ와 같다: Y 위, 캐릭터는 +Z를 본다, 캐릭터의 오른손은 -X, 1 = 타일 한 칸(32px).")
	w("# 캐릭터 파트는 모두 같은 캐릭터 공간에 놓여 있다 — 원점(발밑)에 그대로 겹쳐 그리면 사람 하나가 된다.")
	w("# 손에 드는 것(prop)만 원점이 손잡이라서 손 뼈(Hand.R / Hand.L) 자리로 옮겨 붙인다.")
	w("# 어느 파트가 어느 뼈에 붙는지, 뼈대와 애니메이션은 Anim/<뼈대>.anim 에 있다.")
	w("")
	w("[gender]          # 인덱스 키 머리메시")
	for i, (g, name) in enumerate(GENDERS):
		w("%d  %s  %s" % (i, g, name))
	w("")
	w("[hair]            # 인덱스 키 길이(short/long) 맨머리메시 모자아래메시")
	for i, (key, length, _) in enumerate(HAIRS):
		w("%d  %s  %s  Chr_Hair_%s  Chr_Hair_%s_Hat" % (i, key, length, key, key))
	w("")
	w("[beard]           # 인덱스 키 메시")
	for i, (key, _) in enumerate(BEARDS):
		w("%d  %s  Chr_Beard_%s" % (i, key, key))
	w("")
	w("[headwear]        # 인덱스 키 메시 머리카락(0 = 모자아래메시로 바꿔 그림, 1 = 그리지 않음) 수염(0 그림 / 1 가림)")
	for i, (key, hides_hair, hides_beard, _) in enumerate(HEADWEAR):
		w("%d  %s  Chr_Hat_%s  %d  %d" % (i, key, key, hides_hair, hides_beard))
	w("")
	w("[outfit]          # 인덱스 키 몸통(남) 몸통(여) 팔갈래 다리갈래")
	w("# 팔 메시 = Chr_Arm_<팔갈래>_<Upper|Lower>_<R|L>        → 뼈 UpperArm.* / LowerArm.*")
	w("# 다리 메시 = Chr_Leg_<다리갈래>_<Upper|Lower|Foot>_<R|L> → 뼈 UpperLeg.* / LowerLeg.* / Foot.*")
	for i, (key, _, arm, leg) in enumerate(OUTFITS):
		w("%d  %s  Chr_Torso_M_%s  Chr_Torso_F_%s  %s  %s" % (i, key, key, key, arm, leg))
	w("")
	w("[back]            # 인덱스 키 메시")
	for i, (key, _) in enumerate(BACKS):
		w("%d  %s  Chr_Back_%s" % (i, key, key))
	w("")
	w("[prop]            # 인덱스 키 메시   (오른손 · 왼손 어느 쪽에나 붙는다)")
	for i, (key, _) in enumerate(PROPS):
		w("%d  %s  Chr_Prop_%s" % (i, key, key))
	w("")
	w("[rig]             # 이름 뼈대파일   — 뼈 · 파트가 붙는 뼈 · 키프레임 클립")
	w("Human  Anim/Human.anim")
	for c, _ in mob_rigs:
		w("%s  Anim/%s.anim" % (c["key"], c["key"]))
	w("")
	w("[clip]            # 모든 뼈대가 같은 이름의 클립 일곱 개를 가진다")
	w("Idle Walk Run Jump TurnL90 TurnR90 Turn180")
	w("")
	w("[anim]            # 뼈대 클립 길이(초) 반복(0|1) 속도(타일/초) 끝나면돌아간각도(도, + 왼쪽)")
	w("# .anim의 clip 줄과 같은 값. glTF에는 이 값들이 없으므로 GLB로 읽을 때는 여기서 가져간다")
	for r in rigs:
		for c in r.clips:
			w("%-6s %-8s %.4f %d %.4f %.1f" % (r.name, c.name, c.duration, 1 if c.loop else 0, c.speed, c.yaw))
	w("")
	w("[glb]             # 파일 내용   — GLB/ 아래. 노드 이름 = 메시 이름(손에 드는 것은 .R / .L이 붙는다)")
	w("Human.glb  Human 뼈대 + 사람 파트 83개(손에 드는 것은 양손에 하나씩) + 클립 일곱 개")
	for c, _ in mob_rigs:
		w("%s.glb  %s 뼈대 + 토막 + 클립 일곱 개" % (c["key"], c["key"]))
	for folder in STATIC_FOLDERS:
		w("Env_%s.glb  %s/*.obj와 같은 메시들 — 리그 없음, 모두 원점" % (folder, folder))
	w("")
	w("[mob]             # 인덱스 키 종류 메시파일 뼈대파일 털(Fur) 털(FurSub)  — 털은 [palette.fur]")
	for i, (c, _) in enumerate(mob_rigs):
		w("%d  %s  %s  Mob/%s.obj  Anim/%s.anim  %d  %d   # %s" % (i, c["key"], c["kind"], c["key"], c["key"], c["fur"][0], c["fur"][1], c["title"]))
	w("")
	for pal, rows in PALETTES.items():
		w("[palette.%s]    # 인덱스 키 r g b" % pal)
		for i, (key, rgb) in enumerate(rows):
			w("%d  %s  %.3f %.3f %.3f" % (i, key, *rgb))
		w("")
	w("[tint]            # 재질 팔레트 NPC칸   — 이 재질은 NPC(또는 집)마다 팔레트 색으로 갈아 끼운다")
	w("Skin        skin   skin")
	w("Hair        hair   hairColor")
	w("Cloth_Main  cloth  clothMain")
	w("Cloth_Sub   cloth  clothSub")
	w("Roof        roof   House::style")
	w("Fur         fur    [mob] 털(Fur)")
	w("FurSub      fur    [mob] 털(FurSub)")
	w("")
	w("# ── 환경 ──")
	w("# 원점은 차지하는 칸들의 가운데, 땅 높이(y = 0). 집은 앞면(문 쪽)이 +Z(화면 아래쪽)를 본다.")
	w("")
	w("[house]           # 가로칸 세로칸 메시 폐가메시   — World::House width/depth. 지붕 색은 style로 [palette.roof]")
	for (W, D) in HOUSE_SIZES:
		w("%d %d  Bld_House_%dx%d  Bld_House_%dx%d_Ruined" % (W, D, W, D, W, D))
	w("")
	w("[house.door]      # 메시 폐가메시  — 문 원점은 앞벽 바깥면 아래 가운데.")
	w("# x = House::door x (가로칸/2 - 0.55),  z = 세로칸/2 - 0.1  (집 원점 기준)")
	w("Bld_House_Door  Bld_House_Door_Broken")
	w("")
	w("[bell]            # 메시 원점(종탑 공간)   — 종탑은 2x2칸. 종은 이 점을 축으로 흔든다")
	w("Bld_BellTower       0.000 0.000 0.000")
	w("Bld_BellTower_Bell  %.3f %.3f %.3f" % obj_coords(BELL_PIVOT))
	w("Bld_BellTower_Rope  0.000 0.000 0.000")
	w("")
	w("[wall]            # 종류 메시   — 한 칸짜리. X 방향으로 놓여 있으니 남북 울타리는 90도 돌린다")
	w("Fence        Bld_Fence_Wood")
	w("FenceCorner  Bld_Fence_Corner")
	w("GatePost     Bld_Fence_GatePost")
	w("GateLantern  Bld_Fence_GateLantern   # 문 옆 기둥에 겹쳐 그린다. 되찾은 마을에서만")
	w("Stone        Bld_Wall_Stone")
	w("StoneCorner  Bld_Wall_Stone_Corner")
	w("")
	w("[tree]            # World::Tree::kind 키 메시들(칸 좌표로 골라 쓴다)")
	for i, (key, meshes) in enumerate(TREE_KINDS):
		w("%d  %s  %s" % (i, key, "  ".join(meshes)))
	w("")
	w("[tile]            # World 타일 번호 키 바닥메시")
	for (num, key, mesh) in TILE_KINDS:
		w("%d  %s  %s" % (num, key, mesh))
	w("6  WoodsFill  Nat_Woods_A  Nat_Woods_B   # 깊은 숲 칸 위에 세우는 덩어리")
	w("")
	w("[worldprop]       # World::kProp… 키 메시")
	for i, (key, mesh) in enumerate(PROP_KINDS):
		w("%d  %s  %s" % (i, key, mesh))
	w("")
	w("[decor]           # Decor 순서 키 메시   — Cloth_Main은 그 사람의 직업 빛깔")
	for i, (key, mesh) in enumerate(DECOR_KINDS):
		w("%d  %s  %s" % (i, key, mesh))
	w("")
	w("[interior]        # 게임의 Furniture(Interior.h 순서) 메시   — 원점 = 바닥 면 가운데, +Z가 방 안쪽. 게임이 바닥 높이 0.16만큼 올린다")
	for key, mesh in interior.FURNITURE_KINDS:
		w("%-11s %s" % (key, mesh))
	w("")
	w("[interior.next]   # 아직 배치 코드가 없는 가구 — 명세(Models/Interior/README.md) §5")
	w("  ".join(interior.FURNITURE_NEXT))
	w("")
	w("[house.parts]     # 가로칸 세로칸 무너짐(0|1) 벽 앞벽(문 왼쪽) 앞벽(가운데) 앞벽(오른쪽) 지붕")
	w("# 셋을 겹치면 [house]의 메시와 바깥 모양이 같다. 벽 안쪽 면은 충돌 벽과 같은 자리(발자국에서 0.1875 안쪽),")
	w("# 앞벽의 문 구멍은 폭 0.8125(26px) · 높이 바닥에서 1.12. 들어가면 지붕은 통째로 감추고 벽만 0.62 위를 자른다")
	for (W, D) in HOUSE_SIZES:
		for ruined in (False, True):
			n = interior.house_piece_names(W, D, ruined)
			w("%d %d %d  %s  %s  %s  %s  %s" % (W, D, int(ruined), n["shell"], n["front"][-1], n["front"][0], n["front"][1], n["roof"]))
	w("")
	w("[canopy]          # 메시들   — 깊은 숲(타일 6) 칸마다 하나를 칸 좌표로 골라 세운다. Nat_Woods보다 가볍다(2D DrawCanopy와 같은 두 겹)")
	w("  ".join(fx.CANOPY))
	w("")
	w("[projectile]      # 키 게임쪽 메시들   — 원점 = 무게 중심, 앞(+Z) = 날아가는 쪽. Stone의 둘째는 원한을 품고 던진 돌")
	for key, game, meshes in fx.PROJECTILES:
		w("%-9s %-29s %s" % (key, game, "  ".join(meshes)))
	w("")
	w("[effect]          # 키 게임쪽 메시들   — 원점 = 땅의 가운데, 반지름 1로 빚었다. Cloth_Main은 그 효과의 빛깔(tint)")
	for key, game, meshes in fx.EFFECTS:
		w("%-9s %-29s %s" % (key, game, "  ".join(meshes)))
	w("")
	w("[pickup]          # PickupKind 키 메시   — 원점 = 물건 가운데. 땅에서 띄워 오르내리며 돈다")
	for i, (key, mesh) in enumerate(fx.PICKUPS):
		w("%d  %s  %s" % (i, key, mesh))
	w("")
	w("[marker]          # 키 메시   — 머리 위 표식. 원점 = 표식 가운데, 앞(+Z)이 카메라를 보게 세운다")
	for key, mesh in fx.MARKERS:
		w("%-10s %s" % (key, mesh))
	w("")
	w("[item]            # 인덱스 키 메시   — 키 이름으로 찾을 것: HealPack~WeaponStone은 ItemKind(None이 0이라 값 = 인덱스+1), 나머지는 떨어지는 것(영혼석 · 골드 · 자석)")
	for i, (key, mesh) in enumerate(ITEM_KINDS):
		w("%d  %s  %s" % (i, key, mesh))
	w("")
	w("[mesh]            # 메시 파일 삼각형수 — 모든 메시")
	for name, file, tris in stats:
		w("%s  %s  %d" % (name, file, tris))
	with open(path, "w", encoding="utf-8") as f:
		f.write("\n".join(L) + "\n")


# ═══ NPC 데이터 읽기 ════════════════════════════════════════════════════

LOOK_COLUMNS = ["key", "gender", "hair", "beard", "headwear", "outfit", "back", "propR", "propL",
                "skin", "hairColor", "clothMain", "clothSub", "scale"]


def read_looks():
	looks = []
	if not os.path.exists(LOOKS_PATH):
		print("npc_looks.txt가 없다 — NPC 미리보기를 건너뛴다")
		return looks
	limits = {"gender": len(GENDERS), "hair": len(HAIRS), "beard": len(BEARDS), "headwear": len(HEADWEAR),
	          "outfit": len(OUTFITS), "back": len(BACKS), "propR": len(PROPS), "propL": len(PROPS),
	          "skin": len(PALETTES["skin"]), "hairColor": len(PALETTES["hair"]),
	          "clothMain": len(PALETTES["cloth"]), "clothSub": len(PALETTES["cloth"])}
	with open(LOOKS_PATH, encoding="utf-8") as f:
		for n, line in enumerate(f, 1):
			text = line.split("#", 1)[0].strip()
			if not text:
				continue
			cols = text.split()
			if len(cols) < len(LOOK_COLUMNS):
				raise ValueError("npc_looks.txt %d줄: 칸이 모자란다" % n)
			row = {"key": cols[0], "name": " ".join(cols[len(LOOK_COLUMNS):])}
			for col, val in zip(LOOK_COLUMNS[1:-1], cols[1:len(LOOK_COLUMNS) - 1]):
				v = int(val)
				lo = 0 if col in ("gender", "outfit", "skin", "hairColor", "clothMain", "clothSub") else -1
				if not (lo <= v < limits[col]):
					raise ValueError("npc_looks.txt %d줄 %s: %s칸 %d는 범위 밖" % (n, cols[0], col, v))
				row[col] = v
			row["scale"] = float(cols[len(LOOK_COLUMNS) - 1])
			looks.append(row)
	return looks


def look_parts(look):
	"""NPC 한 명이 쓰는 (메시 이름, 붙는 뼈, 손에 드는 것인가) 목록. 게임 쪽 조립 규칙과 같아야 한다."""
	g, gname = GENDERS[look["gender"]]
	parts = [(gname, "Head", False)]
	hat = HEADWEAR[look["headwear"]] if look["headwear"] >= 0 else None
	if look["hair"] >= 0 and not (hat and hat[1]):
		parts.append(("Chr_Hair_" + HAIRS[look["hair"]][0] + ("_Hat" if hat else ""), "Head", False))
	if look["beard"] >= 0 and not (hat and hat[2]):
		parts.append(("Chr_Beard_" + BEARDS[look["beard"]][0], "Head", False))
	if hat:
		parts.append(("Chr_Hat_" + hat[0], "Head", False))
	key, _, arm, leg = OUTFITS[look["outfit"]]
	parts.append(("Chr_Torso_%s_%s" % (g, key), "Spine", False))
	for side in ("R", "L"):
		for piece, bone in ARM_BONES.items():
			parts.append(("Chr_Arm_%s_%s_%s" % (arm, piece, side), "%s.%s" % (bone, side), False))
		for piece, bone in LEG_BONES.items():
			parts.append(("Chr_Leg_%s_%s_%s" % (leg, piece, side), "%s.%s" % (bone, side), False))
	if look["back"] >= 0:
		parts.append(("Chr_Back_" + BACKS[look["back"]][0], "Spine", False))
	if look["propR"] >= 0:
		parts.append(("Chr_Prop_" + PROPS[look["propR"]][0], "Hand.R", True))
	if look["propL"] >= 0:
		parts.append(("Chr_Prop_" + PROPS[look["propL"]][0], "Hand.L", True))
	return parts


def human_bindings():
	"""모든 사람 파트가 붙는 뼈 — Human.anim의 part 줄. 손에 드는 것은 Hand.R로 적지만 왼손이면 Hand.L."""
	out = [(name, "Head", False) for _, name in GENDERS]
	out += [("Chr_Hair_" + k, "Head", False) for k, _, _ in HAIRS]
	out += [("Chr_Hair_%s_Hat" % k, "Head", False) for k, _, _ in HAIRS]
	out += [("Chr_Beard_" + k, "Head", False) for k, _ in BEARDS]
	out += [("Chr_Hat_" + k, "Head", False) for k, _, _, _ in HEADWEAR]
	out += [("Chr_Torso_%s_%s" % (g, k), "Spine", False) for k, _, _, _ in OUTFITS for g, _ in GENDERS]
	for side in ("R", "L"):
		out += [("Chr_Arm_%s_%s_%s" % (kind, piece, side), "%s.%s" % (ARM_BONES[piece], side), False)
		        for kind, pieces in ARM_KINDS.items() for piece in pieces]
		out += [("Chr_Leg_%s_%s_%s" % (kind, piece, side), "%s.%s" % (LEG_BONES[piece], side), False)
		        for kind, pieces in LEG_KINDS.items() for piece in pieces]
	out += [("Chr_Back_" + k, "Spine", False) for k, _ in BACKS]
	out += [("Chr_Prop_" + k, "Hand.R", True) for k, _ in PROPS]
	return out


# ═══ .blend 정리와 미리보기 ═════════════════════════════════════════════

def new_collection(name, parent=None):
	col = bpy.data.collections.new(name)
	(parent or bpy.context.scene.collection).children.link(col)
	return col


def label(text, loc, col, size=0.12, rot_euler=(math.radians(62), 0, 0)):
	cu = bpy.data.curves.new("Label_" + text, "FONT")
	cu.body = text
	cu.size = size
	cu.align_x = "CENTER"
	ob = bpy.data.objects.new("Label_" + text, cu)
	ob.location = loc
	ob.rotation_euler = rot_euler
	col.objects.link(ob)
	return ob


def tinted_material(mats, cache, base, palette_index):
	_, _, pal = MATERIALS[base]
	key = (base, palette_index)
	if key not in cache:
		rgb = PALETTES[pal][palette_index][1]
		mat = mats[base].copy()
		mat.name = "%s.%s" % (base, PALETTES[pal][palette_index][0])
		mat.diffuse_color = (*rgb, 1.0)
		tree = getattr(mat, "node_tree", None)
		if tree is not None and tree.nodes.get("Principled BSDF") is not None:
			tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*rgb, 1.0)
		cache[key] = mat
	return cache[key]


def place_look(look, objs, mats, cache, origin, col):
	tint = {"skin": look["skin"], "hair": look["hairColor"]}
	s = look["scale"]
	root = bpy.data.objects.new("NPC_" + look["key"], None)
	root.location = origin
	root.scale = (s, s, s)
	col.objects.link(root)
	for mesh_name, bone, prop in look_parts(look):
		src = objs[mesh_name]
		ob = bpy.data.objects.new("%s.%s" % (look["key"], mesh_name), src.data)
		ob.parent = root
		if prop:
			ob.location = SOCKETS["HandR" if bone == "Hand.R" else "HandL"]
		for i, slot in enumerate(ob.material_slots):
			base = src.data.materials[i].name
			pal = MATERIALS[base][2]
			if pal in ("skin", "hair"):
				idx = tint[pal]
			elif base == "Cloth_Main":
				idx = look["clothMain"]
			elif base == "Cloth_Sub":
				idx = look["clothSub"]
			else:
				continue
			slot.link = "OBJECT"
			slot.material = tinted_material(mats, cache, base, idx)
		col.objects.link(ob)
	return root


def layout_grid(names, objs, col, origin, per_row, step_x, step_y, with_labels=True, size=0.1):
	for i, name in enumerate(names):
		r, c = divmod(i, per_row)
		loc = (origin[0] + c * step_x, origin[1] + r * step_y, origin[2])
		ob = objs[name]
		ob.location = loc
		col.objects.link(ob)
		if with_labels:
			label(name.split("_", 1)[1], (loc[0], loc[1] - 0.45, 0.0), col, size)


def setup_render():
	sc = bpy.context.scene
	try:
		sc.render.engine = "BLENDER_WORKBENCH"
	except TypeError:
		pass
	sh = sc.display.shading
	sh.light = "STUDIO"
	sh.color_type = "MATERIAL"
	sh.show_shadows = True
	sh.shadow_intensity = 0.35
	sh.show_cavity = False
	sh.show_object_outline = True
	sh.object_outline_color = (0.05, 0.05, 0.06)
	world = bpy.data.worlds.new("Preview")
	world.color = (0.16, 0.17, 0.20)
	sc.world = world
	sc.view_settings.view_transform = "Standard"
	sc.view_settings.exposure = 1.1
	sc.render.film_transparent = False
	sc.render.image_settings.file_format = "JPEG"
	sc.render.image_settings.color_mode = "RGB"
	sc.render.image_settings.quality = 88
	sc.render.resolution_percentage = 100
	cam_data = bpy.data.cameras.new("PreviewCam")
	cam_data.type = "ORTHO"
	cam = bpy.data.objects.new("PreviewCam", cam_data)
	sc.collection.objects.link(cam)
	sc.camera = cam
	return cam


def collection_bounds(col):
	lo = Vector((1e9, 1e9, 1e9))
	hi = Vector((-1e9, -1e9, -1e9))
	for ob in col.all_objects:
		if ob.type not in ("MESH", "FONT"):
			continue
		for corner in ob.bound_box:
			p = ob.matrix_world @ Vector(corner)
			lo = Vector(map(min, lo, p))
			hi = Vector(map(max, hi, p))
	return lo, hi


def render_sheet(cam, col, path, res, rot_deg=(62.0, 0.0, 0.0)):
	sc = bpy.context.scene
	bpy.context.view_layer.update()
	for c in sc.collection.children:
		c.hide_render = (c != col)
	sc.render.resolution_x, sc.render.resolution_y = res
	cam.rotation_euler = tuple(math.radians(a) for a in rot_deg)
	bpy.context.view_layer.update()
	lo, hi = collection_bounds(col)
	center = (lo + hi) / 2
	R = cam.rotation_euler.to_matrix()
	right, up, fwd = R @ Vector((1, 0, 0)), R @ Vector((0, 1, 0)), R @ Vector((0, 0, -1))
	ex_r = ex_u = 0.0
	for x in (lo.x, hi.x):
		for y in (lo.y, hi.y):
			for z in (lo.z, hi.z):
				d = Vector((x, y, z)) - center
				ex_r = max(ex_r, abs(d.dot(right)))
				ex_u = max(ex_u, abs(d.dot(up)))
	aspect = res[0] / res[1]
	cam.data.ortho_scale = max(2 * ex_r, 2 * ex_u * aspect) * 1.06
	cam.location = center - fwd * 60.0
	cam.data.clip_end = 200.0
	sc.render.filepath = path
	bpy.ops.render.render(write_still=True)


def build_interior_previews(objs, mats, cache, looks, cols):
	"""집 안 미리보기 두 장 — 가구(사람 하나를 옆에 세워 크기를 본다)와, 집 조각(원래 집 · 조각을 겹친 집 · 들어간 집)."""
	def put(name, col, loc, yaw=0.0, tint=None):
		ob = bpy.data.objects.new("Pv." + name, objs[name].data)
		ob.location = loc
		ob.rotation_euler = (0.0, 0.0, yaw)
		col.objects.link(ob)
		for i, slot in enumerate(ob.material_slots):
			base = ob.data.materials[i].name
			if tint and base in tint:
				slot.link = "OBJECT"
				slot.material = tinted_material(mats, cache, base, tint[base])
		return ob

	def put_cut(name, col, loc, height=0.62):
		# 게임처럼 들어간 집의 벽을 높이 0.62(Interior::kCutHeight) 위로 잘라 낸 복사본
		me = objs[name].data.copy()
		bm = bmesh.new()
		bm.from_mesh(me)
		bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0.0, 0.0, height),
		                       plane_no=(0.0, 0.0, 1.0), clear_outer=True)
		bm.to_mesh(me)
		bm.free()
		ob = bpy.data.objects.new("Pv.cut." + name, me)
		ob.location = loc
		col.objects.link(ob)
		return ob

	room_tint = {"Cloth_Main": 25, "Cloth_Sub": 18}     # 미리보기용 집주인 빛깔(포도주색) · 테두리(삼베)
	person = next((l for l in looks if l["key"] == "Commoner_M1"), None)

	col = new_collection("Interior_Furniture")
	cols["Interior"] = col
	x = 0.0
	for name, _, sx, sz, h in interior.FURNITURE:
		put(name, col, (x + sx / 2, 90.0, 0.0), tint=room_tint)
		label(name.split("_", 1)[1], (x + sx / 2, 89.4, 0.0), col, 0.09)
		x += sx + 0.35
		if name == "Int_Rug" and person:
			place_look(person, objs, mats, cache, (x + 0.2, 90.0, 0.0), col)   # 키 1.2의 사람 — 크기 비교
			x += 0.9

	col = new_collection("House_Rooms")
	cols["Rooms"] = col
	y = 110.0
	for (W, D) in ((4, 3), (3, 2)):
		n = interior.house_piece_names(W, D, False)
		r = interior.house_piece_names(W, D, True)
		x = 0.0
		step = W + 1.2
		put("Bld_House_%dx%d" % (W, D), col, (x, y, 0.0))                       # 원래 집
		label("Bld_House_%dx%d" % (W, D), (x, y - D / 2 - 0.5, 0.0), col, 0.18)
		x += step
		for name in (n["shell"], n["front"][0], n["roof"]):                     # 조각을 겹친 집 — 바깥이 같아야 한다
			put(name, col, (x, y, 0.0))
		label("Shell + Front_C + Roof", (x, y - D / 2 - 0.5, 0.0), col, 0.18)
		x += step
		for name in (n["shell"], n["front"][-1]):                               # 들어간 집 — 지붕을 감추고 벽을 잘랐다
			put_cut(name, col, (x, y, 0.0))
		for name, fx_, fz, yaw in interior.layout(W, D, -1, 1.0):
			put(name, col, (x + fx_, y - fz, interior.FLOOR_TOP), yaw, room_tint)
		if person:
			rx, rz = 1.0 * (W * 0.5 - interior.WALL_IN - 0.65), -D * 0.5 + interior.WALL_IN + 0.85
			place_look(person, objs, mats, cache, (x + rx, y - rz, interior.FLOOR_TOP), col)
		label("Shell + Front_L, cut at 0.62", (x, y - D / 2 - 0.5, 0.0), col, 0.18)
		x += step
		for name in (r["shell"], r["front"][0], r["roof"]):                     # 폐가
			put(name, col, (x, y, 0.0))
		label("Ruined", (x, y - D / 2 - 0.5, 0.0), col, 0.18)
		x += step
		for name in (r["shell"], r["front"][1]):
			put_cut(name, col, (x, y, 0.0))
		put("Int_HearthCold", col, (x - (W * 0.5 - interior.WALL_IN - 0.32), y - (-D * 0.5 + interior.WALL_IN + 0.2), interior.FLOOR_TOP))
		label("Ruined, cut at 0.62", (x, y - D / 2 - 0.5, 0.0), col, 0.18)
		y += D + 2.5


def build_rigs(mats, objs, looks):
	"""뼈대 여덟 개(사람 + 몹 일곱)를 만들고 애니메이션을 굽고 내보낸다."""
	meshes = {name: ob.data for name, ob in objs.items()}
	rigs = []

	human = rig.human_rig(human_bones(), human_bindings())
	# 사람 리그는 바지 입은 주민 한 사람으로 보여 준다 — 망토를 두르면 다리가 가려 걸음새를 볼 수 없다
	model = next((l for l in looks if l["key"] == "Commoner_M1"), looks[0] if looks else None)
	show = look_parts(model) if model else []
	tint = {"Skin": model["skin"], "Hair": model["hairColor"], "Cloth_Main": model["clothMain"],
	        "Cloth_Sub": model["clothSub"]} if model else {}
	rigs.append((human, show, tint))

	mob_rigs = []
	for c, bones, parts in mobs.build(Mesh):
		blender_parts = []
		for bone, m in parts.items():
			ob = to_blender(m, mats)
			objs[m.name] = ob
			meshes[m.name] = ob.data
			blender_parts.append(ob)
		os.makedirs(os.path.join(OUT_MODELS, "Mob"), exist_ok=True)
		tris = write_obj(blender_parts, os.path.join(OUT_MODELS, "Mob", c["key"] + ".obj"), "Mob_" + c["key"])
		binding = [(m.name, bone, False) for bone, m in parts.items()]
		r = rig.bird_rig(c, bones, binding) if c["key"] == "Hen" else rig.quad_rig(c, bones, binding)
		rigs.append((r, binding, {"Fur": c["fur"][0], "FurSub": c["fur"][1]}))
		mob_rigs.append((c, r))
		print("몹 %-6s 뼈 %2d개, 토막 %2d개, 삼각형 %d개" % (c["key"], len(bones), len(parts), tris))

	for r, show, _ in rigs:
		rig.write_anim(r, os.path.join(OUT_MODELS, "Anim", r.name + ".anim"))
		saved, r.parts = r.parts, (show if r.name == "Human" else r.parts)
		bad = ["%s 닿지못함 %.3f 파묻힘 %.3f" % row for row in rig.check_feet(r, meshes) if row[1] > 0.004 or row[2] > 0.012]
		r.parts = saved
		print("검사 %-6s %s" % (r.name, "  ".join(bad) if bad else "발 이상 없음"))
		print("애니 %-6s %s" % (r.name, "  ".join("%s %.2fs%s" % (c.name, c.duration, (" %.2f/s" % c.speed) if c.speed else "")
		                                         for c in r.clips)))
	return rigs, mob_rigs, meshes


def main():
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.context.preferences.filepaths.save_version = 0   # models.blend1 같은 백업을 남기지 않는다
	bpy.context.preferences.edit.keyframe_new_interpolation_type = "LINEAR"   # 내보낸 키와 똑같이 보간
	bpy.context.scene.render.fps = rig.FPS     # 키는 30fps 프레임에 찍는다 — 기본값 24로 두면 glb 클립이 25% 느려진다
	bpy.context.scene.render.fps_base = 1.0
	mats = make_materials()
	builders = collect_builders()

	os.makedirs(OUT_MODELS, exist_ok=True)
	objs, stats = {}, []
	for name, folder, fn in builders:
		m = Mesh(name)
		fn(m)
		ob = to_blender(m, mats)
		objs[name] = ob
		os.makedirs(os.path.join(OUT_MODELS, folder), exist_ok=True)
		tris = write_obj(ob, os.path.join(OUT_MODELS, folder, name + ".obj"))
		stats.append((name, "%s/%s.obj" % (folder, name), tris))

	bad = interior.check_furniture({name: ob.data for name, ob in objs.items()})
	print("검사 가구   " + ("  ".join(bad) if bad else "바닥 크기 · 높이 · 원점 · 삼각형 예산 이상 없음 (%d개)" % len(interior.FURNITURE)))

	looks = read_looks()
	rigs, mob_rigs, meshes = build_rigs(mats, objs, looks)
	for c, r in mob_rigs:
		for mesh, _, _ in r.parts:
			stats.append((mesh, "Mob/%s.obj" % c["key"], sum(len(p.vertices) - 2 for p in meshes[mesh].polygons)))
	write_mtl(os.path.join(OUT_MODELS, "materials.mtl"))
	write_parts(os.path.join(OUT_MODELS, "parts.txt"), stats, [(c, r) for c, r in mob_rigs], [r for r, _, _ in rigs])
	print("메시 %d개, 삼각형 %d개" % (len(stats), sum(s[2] for s in stats)))

	# ── .blend 배치: 분류마다 모음 하나 ──
	by_folder = {}
	for name, folder, _ in builders:
		by_folder.setdefault(folder, []).append(name)

	cols = {}
	cols["Character"] = new_collection("Character_Parts")
	layout_grid(by_folder["Character"], objs, cols["Character"], (0, 0, 0), 12, 1.0, 2.6)

	cols["Building"] = new_collection("Buildings")
	x = 0.0
	for name in by_folder["Building"]:
		w = 5.0 if name.startswith("Bld_House_") and "Door" not in name else (3.0 if "BellTower" in name and name == "Bld_BellTower" else 1.6)
		objs[name].location = (x + w / 2, 30.0, 0.0)
		cols["Building"].objects.link(objs[name])
		label(name.split("_", 1)[1], (x + w / 2, 28.4, 0.0), cols["Building"], 0.22)
		x += w
	# 종과 밧줄은 종탑 자리에 겹쳐 둔다
	tower = objs["Bld_BellTower"].location
	objs["Bld_BellTower_Bell"].location = tower + Vector(BELL_PIVOT)
	objs["Bld_BellTower_Rope"].location = tower
	objs["Bld_Fence_GateLantern"].location = objs["Bld_Fence_GatePost"].location

	cols["World"] = new_collection("Nature_Props_Items")
	world_names = by_folder["Nature"] + by_folder["Ground"] + by_folder["Prop"] + by_folder["Item"] + by_folder["Creature"]
	layout_grid(world_names, objs, cols["World"], (0, 45.0, 0), 11, 2.0, 4.2, size=0.14)

	cols["NPC"] = new_collection("NPC_Looks")
	cache = {}   # (재질, 팔레트 인덱스) → 물들인 재질 — NPC와 리그가 함께 쓴다
	per_row = 12
	for i, look in enumerate(looks):
		r, c = divmod(i, per_row)
		origin = (c * 0.95, -20.0 + r * 3.4, 0.0)
		place_look(look, objs, mats, cache, origin, cols["NPC"])
		label(look["key"], (origin[0], origin[1] - 0.5, 0.0), cols["NPC"], 0.09)

	cols["Fx"] = new_collection("Effects_Pickups_Markers")
	layout_grid(by_folder["Effect"] + by_folder["Pickup"] + by_folder["Marker"], objs, cols["Fx"], (0, 75.0, 0), 9, 1.4, 2.0, size=0.1)
	build_interior_previews(objs, mats, cache, looks, cols)

	# 미리보기에서만 Cloth_Main(그때그때 칠하는 빛깔)을 보기 좋은 색으로 — 효과는 금빛, 체력 · 느낌표는 붉게
	for name in by_folder["Effect"] + by_folder["Marker"]:
		ob = objs[name]
		for i, slot in enumerate(ob.material_slots):
			if ob.data.materials[i].name == "Cloth_Main":
				slot.link = "OBJECT"
				slot.material = tinted_material(mats, cache, "Cloth_Main", 9 if name.startswith("Ui_") else 1)

	# ── 리그: 뼈대마다 아마추어 + 액션 ──
	def tinter(choice):
		def decorate(ob):
			for i, slot in enumerate(ob.material_slots):
				base = ob.data.materials[i].name
				if base in choice:
					slot.link = "OBJECT"
					slot.material = tinted_material(mats, cache, base, choice[base])
		return decorate

	# 원본 메시 오브젝트는 이름을 비켜 둔다 — glTF 노드 이름(= 오브젝트 이름)을 메시 이름 그대로 쓰기 위해
	for ob in objs.values():
		ob.name = "Src." + ob.name

	armatures = []
	x = 0.0
	for r, show, tint in rigs:
		col = new_collection("Rig_" + r.name)
		attach = r.parts
		if r.name == "Human":
			# 사람 glb에는 파트 83개를 모두 붙인다. 손에 드는 것은 양손에 하나씩
			attach = r.parts + [(m, "Hand.L", True) for m, b, p in r.parts if p]
		arm = rig.build_armature(r, col, meshes, attach, tinter(tint))
		acts = rig.bake_actions(r, arm)
		armatures.append((r, arm, acts, col, show))

	os.makedirs(OUT_ART, exist_ok=True)
	glb_dir = os.path.join(OUT_MODELS, "GLB")
	os.makedirs(glb_dir, exist_ok=True)
	for r, arm, acts, col, show in armatures:
		rig.export_glb(arm, col, acts, os.path.join(glb_dir, r.name + ".glb"))
	for i, (r, arm, acts, col, show) in enumerate(armatures):
		arm.location = (i * 3.0, -40.0, 0.0)
		if r.name == "Human":
			# .blend에서는 한 사람 몫만 보인다
			keep = {m + ("." + b.split(".")[-1] if p else "") for m, b, p in show}
			for ob in col.objects:
				if ob.type == "MESH" and ob.name not in keep:
					ob.hide_viewport = True
					ob.hide_render = True

	# 리그 없는 메시 — 분류마다 glb 하나. 원점에 새 오브젝트를 세워 내보내고 지운다
	tmp = new_collection("GLB_Export")
	for folder in STATIC_FOLDERS:
		obs = []
		for name in by_folder[folder]:
			ob = bpy.data.objects.new(name, meshes[name])
			tmp.objects.link(ob)
			obs.append(ob)
		rig.export_static_glb(obs, os.path.join(glb_dir, "Env_%s.glb" % folder))
		for ob in obs:
			bpy.data.objects.remove(ob)
	bpy.data.collections.remove(tmp)

	cam = setup_render()
	ground = bpy.data.materials.new("PreviewGround")
	ground.diffuse_color = (0.30, 0.31, 0.33, 1.0)
	sheet_cols = []
	for r, show, tint in rigs:
		col = new_collection("Poses_" + r.name)
		rig.pose_sheet(r, meshes, col, show, ground_mat=ground, decorate=tinter(tint))
		sheet_cols.append((r, col))

	blend_path = os.path.join(OUT_ART, "models.blend")
	bpy.ops.wm.save_as_mainfile(filepath=blend_path, compress=True)
	print("저장:", blend_path)

	if NO_RENDER:
		return
	prev = os.path.join(OUT_ART, "previews")
	os.makedirs(prev, exist_ok=True)
	render_sheet(cam, cols["NPC"], os.path.join(prev, "npc_looks.jpg"), (2400, 1500))
	render_sheet(cam, cols["Character"], os.path.join(prev, "character_parts.jpg"), (2400, 1500))
	render_sheet(cam, cols["Building"], os.path.join(prev, "buildings.jpg"), (2800, 900))
	render_sheet(cam, cols["World"], os.path.join(prev, "nature_props_items.jpg"), (2400, 1600))
	render_sheet(cam, cols["Fx"], os.path.join(prev, "effects_pickups_markers.jpg"), (2400, 1400))
	render_sheet(cam, cols["Interior"], os.path.join(prev, "interior_furniture.jpg"), (2400, 1000))
	render_sheet(cam, cols["Rooms"], os.path.join(prev, "house_rooms.jpg"), (2400, 1500), rot_deg=(55.0, 0.0, 0.0))
	anim_dir = os.path.join(prev, "anim")
	os.makedirs(anim_dir, exist_ok=True)
	for r, col in sheet_cols:
		render_sheet(cam, col, os.path.join(anim_dir, "poses_%s.jpg" % r.name), (2400, 2000), rot_deg=(84.0, 0.0, -90.0))
	if "--no-video" not in sys.argv:
		for r, arm, acts, col, show in armatures:
			saved = arm.location.copy()
			rig.render_reel(r, arm, acts, col, cam, os.path.join(anim_dir, r.name + ".mp4"))
			arm.location = saved
	for c in bpy.context.scene.collection.children:
		c.hide_render = False
	bpy.ops.wm.save_as_mainfile(filepath=blend_path, compress=True)


if __name__ == "__main__":
	main()

#
# 리그와 키프레임 애니메이션.
#
# build_models.py가 불러 쓴다. 뼈대마다 클립 일곱 개를 만든다.
#
#   Idle  Walk  Run  Jump  TurnL90  TurnR90  Turn180
#
# 파트는 뼈 하나에 통째로 붙는다(가중치 없는 강체 리그). 그래서 게임은 뼈마다 행렬 하나를 구해
# 그 뼈에 붙은 파트를 그 행렬로 그리기만 하면 된다.
#
# 다리는 손으로 각도를 찍지 않고, 발이 디딜 자리를 먼저 정한 뒤 IK로 넓적다리 · 정강이 · 발의
# 각도를 풀어 키프레임으로 굽는다. 디딘 발이 미끄러지지 않고(걷는 속도 = 발이 뒤로 가는 속도),
# 몸이 오르내려도 발은 땅에 붙어 있다.
#
# 좌표: Blender 안에서 Z 위, 앞 -Y. 바인드 자세에서 모든 뼈의 방향은 단위 행렬이다(축이 캐릭터
# 축과 나란하다). 뼈의 국소 변환 = T(부모 관절에서 내 관절까지 + 애니메이션 이동) · R(회전).
#

import math
import os

import bpy
from mathutils import Matrix, Quaternion, Vector

FPS = 30
KEY_STEP = 1      # 키프레임 간격(프레임). 1 = 초당 30키 — 빠른 동작(질주하는 앞발)은 2프레임 사이에도 크게 돈다
TO_OBJ = Matrix(((1.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, -1.0, 0.0)))   # Blender(Z 위) → OBJ(Y 위)
ID = Quaternion()


# ═══ 작은 도구 ══════════════════════════════════════════════════════════

def rad(d):
	return math.radians(d)


def qx(d):
	return Quaternion((1.0, 0.0, 0.0), rad(d))


def qy(d):
	return Quaternion((0.0, 1.0, 0.0), rad(d))


def qz(d):
	return Quaternion((0.0, 0.0, 1.0), rad(d))


def qe(x=0.0, y=0.0, z=0.0):
	"""캐릭터 축 기준 회전(도). 좌우(z) · 앞뒤(x) · 옆(y) 순으로 겹친다."""
	return qz(z) @ qx(x) @ qy(y)


def V(x=0.0, y=0.0, z=0.0):
	return Vector((x, y, z))


def clamp01(x):
	return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def smooth(x):
	x = clamp01(x)
	return x * x * (3.0 - 2.0 * x)


def lerp(a, b, t):
	return a + (b - a) * t


def pw(pts, s):
	"""(위치, 값) 점들 사이를 곧게 잇는다."""
	if s <= pts[0][0]:
		return pts[0][1]
	for (s0, v0), (s1, v1) in zip(pts, pts[1:]):
		if s <= s1:
			return lerp(v0, v1, (s - s0) / (s1 - s0) if s1 > s0 else 1.0)
	return pts[-1][1]


def pws(pts, s):
	"""(위치, 값) 점들 사이를 부드럽게(smoothstep) 잇는다. 점에서 속도가 0이 된다."""
	if s <= pts[0][0]:
		return pts[0][1]
	for (s0, v0), (s1, v1) in zip(pts, pts[1:]):
		if s <= s1:
			return lerp(v0, v1, smooth((s - s0) / (s1 - s0)) if s1 > s0 else 1.0)
	return pts[-1][1]


def mirror_side(name):
	if name.endswith(".R"):
		return name[:-2] + ".L"
	if name.endswith(".L"):
		return name[:-2] + ".R"
	return {"R": "L", "L": "R", "FR": "FL", "FL": "FR", "HR": "HL", "HL": "HR"}.get(name, name)


# ═══ 뼈대 · 정기구학 ════════════════════════════════════════════════════

class Skeleton:
	def __init__(self, name, bones):
		self.name = name
		self.names = []
		self.parent = {}
		self.head = {}
		for n, p, h in bones:
			assert p is None or p in self.head, (n, p)   # 부모가 먼저 나와야 한다
			self.names.append(n)
			self.parent[n] = p
			self.head[n] = Vector(h)

	def offset(self, n):
		p = self.parent[n]
		return self.head[n] - (self.head[p] if p else Vector())

	def index(self, n):
		return self.names.index(n)


def fk(skel, pose):
	"""pose = {뼈: (이동, 회전)} → {뼈: 월드 행렬}. 빠진 뼈는 바인드 자세."""
	W = {}
	for n in skel.names:
		loc, q = pose.get(n, (None, None))
		M = Matrix.Translation(skel.offset(n) + (loc if loc is not None else Vector())) @ (q if q is not None else ID).to_matrix().to_4x4()
		p = skel.parent[n]
		W[n] = W[p] @ M if p else M
	return W


# ═══ 다리 IK ════════════════════════════════════════════════════════════

def frame(b, u):
	"""굽힘 축 b와 뼈 방향 u로 만든 좌표계. X = 굽힘 축, Z = 뼈를 거슬러 오르는 쪽."""
	z = -u.normalized()
	x = (b - z * b.dot(z)).normalized()
	y = z.cross(x)
	return Matrix((x, y, z)).transposed()


class Leg:
	"""세 토막 다리(위 · 아래 · 발). 발 끝이 땅에 닿는 점(contact)을 목표로 삼는다.

	pole은 무릎(팔꿈치)이 튀어나가는 쪽 — 사람 무릎과 짐승 뒷다리 무릎은 앞(-Y),
	짐승 앞다리 팔꿈치는 뒤(+Y). heel / toe는 발을 굴릴 때의 받침점(contact 기준 Y).
	발을 앞으로 숙이면(pitch > 0, 뒤꿈치가 들림) 발끝을, 뒤로 젖히면 뒤꿈치를 축으로 돈다.
	"""

	def __init__(self, skel, name, kind, upper, lower, foot, contact, pole, heel=0.0, toe=0.0):
		self.name, self.kind = name, kind
		self.upper, self.lower, self.foot = upper, lower, foot
		self.parent = skel.parent[upper]
		self.ph = skel.head[self.parent].copy()
		self.J0 = skel.head[upper].copy()
		self.J1 = skel.head[lower].copy()
		self.J2 = skel.head[foot].copy()
		self.l1 = (self.J1 - self.J0).length
		self.l2 = (self.J2 - self.J1).length
		self.C0 = Vector(contact)
		self.pole0 = Vector(pole).normalized()
		self.heel, self.toe = heel, toe
		d = (self.J2 - self.J0).normalized()
		b, _ = self.bend(d, self.pole0)
		self.F1r = frame(b, (self.J1 - self.J0).normalized())
		self.F2r = frame(b, (self.J2 - self.J1).normalized())
		self.height = self.J0.z
		self.reach_err = 0.0    # 발이 목표에 닿지 못한 가장 큰 거리 — check_feet가 본다

	@staticmethod
	def bend(d, pole):
		n = pole - d * pole.dot(d)
		if n.length < 1e-6:
			n = Vector((0.0, -1.0, 0.0))
		n.normalize()
		return n.cross(d).normalized(), n

	def solve(self, W, C, pitch, yaw, fold=0.0):
		"""fold = 0이면 발을 땅 위 받침점(발끝/뒤꿈치)으로 굴리고, 1이면 발목에서 접는다(들린 발)."""
		Ry = Matrix.Rotation(yaw, 3, "Z")
		Rf = Ry @ Matrix.Rotation(pitch, 3, "X")
		piv = self.C0 + Vector((0.0, self.toe if pitch > 0 else self.heel, 0.0))
		Pt = C + Ry @ (piv - self.C0)
		J2t = Pt + Rf @ (self.J2 - piv)
		if fold > 0.0:
			J2t = J2t.lerp(C + Ry @ (self.J2 - self.C0), fold)
		# 발끝 · 뒤꿈치가 땅 밑으로 들어가면 그만큼 발목을 들어 올린다
		low = min((J2t + Rf @ (self.C0 + Vector((0.0, y, 0.0)) - self.J2)).z for y in (self.toe, self.heel))
		if low < 0.0:
			J2t.z -= low
		J0w = W[self.parent] @ (self.J0 - self.ph)
		dv = J2t - J0w
		self.reach_err = max(self.reach_err, dv.length - (self.l1 + self.l2))
		D = min(max(dv.length, abs(self.l1 - self.l2) + 1e-4), self.l1 + self.l2 - 1e-5)
		d = dv.normalized()
		b, n = self.bend(d, Ry @ self.pole0)
		ca = max(-1.0, min(1.0, (self.l1 ** 2 + D ** 2 - self.l2 ** 2) / (2.0 * self.l1 * D)))
		sa = math.sqrt(1.0 - ca * ca)
		K = J0w + self.l1 * (ca * d + sa * n)
		u1 = (K - J0w).normalized()
		u2 = (J0w + D * d - K).normalized()
		Q1 = frame(b, u1) @ self.F1r.transposed()
		Q2 = frame(b, u2) @ self.F2r.transposed()
		Rp = W[self.parent].to_3x3().normalized()
		return ((Rp.transposed() @ Q1).to_quaternion(),
		        (Q1.transposed() @ Q2).to_quaternion(),
		        (Q2.transposed() @ Rf).to_quaternion())

	def air(self, W, dy=0.0, lift=0.0):
		"""발을 몸에 매단 자리 — 다리를 곧게 늘어뜨린 데서 dy만큼 앞뒤로, lift만큼 위로."""
		return W[self.parent] @ (self.J0 - self.ph) + (self.C0 - self.J0) + V(0.0, dy, lift)


class Rig:
	def __init__(self, name, skel, legs, parts, title=""):
		self.name = name
		self.skel = skel
		self.legs = legs
		self.parts = parts       # [(메시 이름, 뼈, 손에 드는 것인가)]
		self.title = title
		self.clips = []

	def leg(self, name):
		return next(l for l in self.legs if l.name == name)


def make_pose(rig, body, feet_fn):
	pose = dict(body)
	W = fk(rig.skel, pose)
	feet = feet_fn(W)
	for leg in rig.legs:
		target = feet[leg.name]
		q1, q2, q3 = leg.solve(W, *target)
		pose[leg.upper] = (Vector(), q1)
		pose[leg.lower] = (Vector(), q2)
		pose[leg.foot] = (Vector(), q3)
	return pose


class Clip:
	def __init__(self, name, frames, loop, fn, speed=0.0, yaw=0.0):
		assert frames % KEY_STEP == 0, (name, frames)
		self.name, self.frames, self.loop, self.fn = name, frames, loop, fn
		self.speed = speed     # 이 클립이 그대로 재생될 때 몸이 나아가는 속도(타일/초)
		self.yaw = yaw         # 클립이 끝났을 때 몸이 돌아가 있는 각도(도, + = 왼쪽)

	@property
	def duration(self):
		return self.frames / FPS

	def keys(self):
		return [(f, f / FPS) for f in range(0, self.frames + 1, KEY_STEP)]

	def pose(self, t):
		return self.fn(t)


# ═══ 걸음새 ═════════════════════════════════════════════════════════════

class Gait:
	"""한 바퀴 도는 걸음. 발마다 위상이 있고, duty(땅을 딛고 있는 몫) 동안 발은 땅에 붙어
	속도 v로 뒤로 밀려나고, 나머지 동안 들려서 앞으로 돌아온다.

	stride는 한 발이 딛는 동안 뒤로 밀려나는 거리. 속도 = stride / (주기 · duty).
	"""

	def __init__(self, frames, duty, stride, phases, lift, profiles, delay=0.0):
		self.frames = frames
		self.T = frames / FPS
		self.duty = duty
		self.stride = stride
		self.phases = phases          # {다리 이름: 위상 0~1} — 0이면 t=0에 막 딛는다
		self.lift = lift              # {다리 종류: 드는 높이}
		self.profiles = profiles      # {다리 종류: (딛는 동안 발목 각, 드는 동안 발목 각)} — 도
		self.delay = delay            # 들린 뒤 앞으로 나가기 전에 뒤에 머무는 몫(뛸 때 뒤꿈치 차올림)
		self.speed = stride / (self.T * duty)

	def foot(self, leg, t):
		p = (t / self.T + self.phases[leg.name]) % 1.0
		stance, swing = self.profiles[leg.kind]
		C = leg.C0.copy()
		if p < self.duty:
			s = p / self.duty
			C.y += self.stride * (s - 0.5)
			pitch = pw(stance, s)
		else:
			s = (p - self.duty) / (1.0 - self.duty)
			e = smooth((s - self.delay) / (1.0 - self.delay))
			C.y += self.stride * (0.5 - e)
			C.z += self.lift[leg.kind] * math.sin(math.pi * s) ** 0.7
			pitch = pw(swing, s)
			# 땅을 차고 오른 발은 곧 발목에서 접히고, 디디기 직전에 다시 받침점 굴리기로 돌아온다
			fold = smooth(s / 0.25) * (1.0 - smooth((s - 0.8) / 0.2))
			return C, rad(pitch), 0.0, fold
		return C, rad(pitch), 0.0


def locomotion(rig, name, gait, body_fn):
	T = gait.T

	def fn(t):
		body = body_fn(t % T, T)
		return make_pose(rig, body, lambda W: {leg.name: gait.foot(leg, t) for leg in rig.legs})
	return Clip(name, gait.frames, True, fn, speed=gait.speed)


def standing(rig, name, frames, body_fn):
	T = frames / FPS

	def fn(t):
		return make_pose(rig, body_fn(t, T), lambda W: {leg.name: (leg.C0.copy(), 0.0, 0.0) for leg in rig.legs})
	return Clip(name, frames, True, fn)


def turn(rig, name, frames, angle, order, step_profile, lift, body_fn, step_deg=100.0):
	"""제자리에서 angle도 돌기. 몸(Root)이 돌아가는 동안 발이 order 순서대로 하나씩 새 자리로 옮겨 딛는다.

	디딘 발은 땅(월드)에 박혀 있으므로, 몸이 많이 돌 동안 한 발을 오래 두면 다리가 닿지 못한다.
	그래서 step_deg만큼 돌 때마다 모든 발이 한 번씩 딛는다(네발짐승은 작게 여러 번). 새로 디딜 자리는
	그 발이 다음에 들릴 때까지 몸이 돌아가 있을 각도의 한가운데로 잡는다.
	"""
	T = frames / FPS
	n = max(1, math.ceil(abs(angle) / step_deg - 1e-6))
	if angle < 0:
		order = [mirror_side(o) for o in order]
	seq = [(leg, k) for k in range(n) for leg in order]
	M = len(seq)
	a0, a1 = 0.04, 0.94
	win = min(0.55, (a1 - a0) * 2.2 / M)
	starts = [a0 + i * ((a1 - a0) - win) / max(M - 1, 1) for i in range(M)]
	total = rad(angle)
	sign = 1.0 if angle > 0 else -1.0

	def body_yaw(u):
		return total * smooth((u - 0.06) / 0.84)

	steps = {}     # 다리 → [(들림, 디딤, 디딘 뒤 발의 방향)]
	for i, (leg, k) in enumerate(seq):
		steps.setdefault(leg, []).append([starts[i], starts[i] + win, 0.0])
	for leg, ws in steps.items():
		for j, w in enumerate(ws):
			w[2] = total if j == len(ws) - 1 else body_yaw((w[1] + ws[j + 1][0]) / 2.0)

	def fn(t):
		u = t / T
		body = body_fn(u, sign)
		body["Root"] = (V(), Quaternion((0.0, 0.0, 1.0), body_yaw(u)))

		def feet(W):
			out = {}
			for leg in rig.legs:
				yaw0, active = 0.0, None
				for (s0, s1, yaw1) in steps[leg.name]:
					if u >= s1:
						yaw0 = yaw1
					elif u > s0:
						active = (s0, s1, yaw1)
						break
					else:
						break
				if active:
					s0, s1, yaw1 = active
					s = (u - s0) / (s1 - s0)
					yy = lerp(yaw0, yaw1, smooth(s))
					C = Matrix.Rotation(yy, 3, "Z") @ leg.C0
					C.z += lift[leg.kind] * math.sin(math.pi * s)
					out[leg.name] = (C, rad(pw(step_profile[leg.kind], s)), yy)
				else:
					out[leg.name] = (Matrix.Rotation(yaw0, 3, "Z") @ leg.C0, 0.0, yaw0)
			return out
		return make_pose(rig, body, feet)
	return Clip(name, frames, False, fn, yaw=angle)


def turn_set(rig, frames90, frames180, order, step_profile, lift, body_fn, step_deg=100.0):
	return [turn(rig, "TurnL90", frames90, 90.0, order, step_profile, lift, body_fn, step_deg),
	        turn(rig, "TurnR90", frames90, -90.0, order, step_profile, lift, body_fn, step_deg),
	        turn(rig, "Turn180", frames180, 180.0, order, step_profile, lift, body_fn, step_deg)]


def parabola(u, a, b, H):
	x = (u - a) / (b - a)
	return H * 4.0 * x * (1.0 - x) if 0.0 < x < 1.0 else 0.0


def blend_air(leg, W, w, dy, lift, pitch):
	C = leg.C0.lerp(leg.air(W, dy, lift), w)
	C.z = max(C.z, 0.0)     # 내려앉는 몸이 발보다 먼저 땅에 닿아도 발은 땅을 뚫지 않는다
	return C, rad(pitch), 0.0


# ═══ 사람 ═══════════════════════════════════════════════════════════════
#
# 3등신이라 다리가 짧다(엉덩이 0.42). 보폭이 다리 길이를 넘지 않게 걸을 때 엉덩이를 조금 낮춘다.

HUMAN_PROFILES_WALK = {"human": ([(0.0, -14.0), (0.12, 0.0), (0.68, 0.0), (1.0, 36.0)],
                                 [(0.0, 36.0), (0.35, 10.0), (0.75, 0.0), (1.0, -14.0)])}
HUMAN_PROFILES_RUN = {"human": ([(0.0, -6.0), (0.15, 0.0), (0.5, 0.0), (1.0, 45.0)],
                                [(0.0, 45.0), (0.35, 60.0), (0.8, 0.0), (1.0, -6.0)])}


def human_arms(body, swing, elbow_base, elbow_extra, w, abduct=5.0):
	"""팔은 같은 쪽 다리와 반대로 흔든다. 오른다리가 앞일 때(cos w = 1) 오른팔은 뒤."""
	c = math.cos(w)
	body["UpperArm.R"] = (V(), qe(x=swing * c, y=abduct))
	body["UpperArm.L"] = (V(), qe(x=-swing * c, y=-abduct))
	body["LowerArm.R"] = (V(), qx(-(elbow_base + elbow_extra * (1.0 - c) / 2.0)))
	body["LowerArm.L"] = (V(), qx(-(elbow_base + elbow_extra * (1.0 + c) / 2.0)))


def human_walk_body(t, T):
	w = math.tau * t / T
	b = {"Hips": (V(0.0, 0.0, -0.03 - 0.014 * math.cos(2 * w)), qe(x=2.0, y=3.0 * math.sin(w), z=6.0 * math.cos(w))),
	     "Spine": (V(), qe(x=4.0, y=-2.0 * math.sin(w), z=-10.0 * math.cos(w))),
	     "Head": (V(), qe(x=-4.0 + 1.5 * math.cos(2 * w), z=4.0 * math.cos(w)))}
	human_arms(b, 22.0, 12.0, 18.0, w)
	return b


def human_run_body(t, T):
	w = math.tau * t / T
	mid = math.tau * 0.18      # 오른발 딛기의 한가운데 — 가장 낮다
	b = {"Hips": (V(0.0, 0.0, -0.07 - 0.03 * math.cos(2 * (w - mid))), qe(x=5.0, y=3.0 * math.sin(w), z=8.0 * math.cos(w))),
	     "Spine": (V(), qe(x=12.0, y=-2.0 * math.sin(w), z=-13.0 * math.cos(w))),
	     "Head": (V(), qe(x=-12.0 + 2.0 * math.cos(2 * (w - mid)), z=5.0 * math.cos(w)))}
	human_arms(b, 50.0, 78.0, 18.0, w, abduct=7.0)
	return b


def human_idle_body(t, T):
	w = math.tau * t / T
	b = {"Hips": (V(0.006 * math.sin(w), 0.0, -0.014 + 0.004 * math.sin(2 * w)), qe(y=-1.2 * math.sin(w))),
	     "Spine": (V(), qe(x=2.0 + 1.2 * math.sin(2 * w), y=1.0 * math.sin(w))),
	     "Head": (V(), qe(x=-2.0 - 1.0 * math.sin(2 * w + 0.6), z=12.0 * math.sin(w) * smooth(abs(math.sin(w)) * 1.4)))}
	human_arms(b, 3.0 * math.sin(2 * w + 0.5), 12.0, 4.0, 0.0)
	return b


def human_turn_body(u, sign):
	lead = math.sin(math.pi * clamp01(u * 1.5))
	b = {"Hips": (V(0.0, 0.0, -0.025 * math.sin(math.pi * u)), qe(x=2.0)),
	     "Spine": (V(), qe(x=4.0, z=sign * 10.0 * math.sin(math.pi * u))),
	     "Head": (V(), qe(x=-3.0, z=sign * 22.0 * lead))}
	human_arms(b, 0.0, 14.0, 0.0, 0.0, abduct=6.0 + 6.0 * math.sin(math.pi * u))
	return b


def human_jump(rig, frames=30, H=0.42):
	T = frames / FPS
	off, land = 0.30, 0.72

	def fn(t):
		u = t / T
		crouch = pws([(0, 0), (0.18, -0.10), (0.28, -0.01), (0.32, 0.0), (0.70, 0.0), (0.76, -0.11), (0.86, -0.05), (1, 0)], u)
		lean = pws([(0, 0), (0.18, 20), (0.30, -4), (0.5, 0), (0.70, 6), (0.78, 22), (1, 0)], u)
		arm = pws([(0, 0), (0.18, 45), (0.32, -150), (0.55, -110), (0.72, -40), (0.80, -15), (1, 0)], u)
		elbow = pws([(0, 12), (0.18, 20), (0.32, 25), (0.6, 50), (0.8, 30), (1, 12)], u)
		body = {"Root": (V(0.0, 0.0, parabola(u, off, land, H)), ID),
		        "Hips": (V(0.0, 0.0, crouch), qx(lean * 0.25)),
		        "Spine": (V(), qx(lean * 0.75)),
		        "Head": (V(), qx(-lean * 0.6)),
		        "UpperArm.R": (V(), qe(x=arm, y=8)), "UpperArm.L": (V(), qe(x=arm, y=-8)),
		        "LowerArm.R": (V(), qx(-elbow)), "LowerArm.L": (V(), qx(-elbow))}
		w = pws([(0, 0), (off - 0.02, 0), (off + 0.06, 1), (land - 0.06, 1), (land, 0), (1, 0)], u)
		tuck = pws([(off, 0.0), (0.46, 0.16), (0.6, 0.12), (land, 0.0)], u)
		push = pws([(0.0, 0), (0.18, 0), (0.28, 40), (off + 0.02, 50), (0.42, 20), (0.6, 0), (land - 0.04, -12), (land, 0), (1, 0)], u)

		def feet(W):
			return {leg.name: blend_air(leg, W, w, -0.04 if leg.name == "R" else 0.03, tuck, push) for leg in rig.legs}
		return make_pose(rig, body, feet)
	return Clip("Jump", frames, False, fn)


def human_rig(bones, parts):
	skel = Skeleton("Human", bones)
	legs = [Leg(skel, side, "human", "UpperLeg." + side, "LowerLeg." + side, "Foot." + side,
	            (skel.head["Foot." + side].x, 0.0, 0.0), (0.0, -1.0, 0.0), heel=0.06, toe=-0.12)
	        for side in ("R", "L")]
	rig = Rig("Human", skel, legs, parts, "사람")
	walk = Gait(22, 0.6, 0.26, {"R": 0.0, "L": 0.5}, {"human": 0.06}, HUMAN_PROFILES_WALK)
	run = Gait(16, 0.36, 0.32, {"R": 0.0, "L": 0.5}, {"human": 0.14}, HUMAN_PROFILES_RUN, delay=0.15)
	rig.clips = [standing(rig, "Idle", 120, human_idle_body),
	             locomotion(rig, "Walk", walk, human_walk_body),
	             locomotion(rig, "Run", run, human_run_body),
	             human_jump(rig)]
	rig.clips += turn_set(rig, 16, 24, ["L", "R"], {"human": [(0, 15), (0.5, 5), (1, 0)]}, {"human": 0.07}, human_turn_body)
	return rig


# ═══ 네발짐승 ═══════════════════════════════════════════════════════════

QUAD_WALK_PROFILES = {
	"front": ([(0.0, 0.0), (0.72, 0.0), (1.0, 35.0)], [(0.0, 35.0), (0.35, 90.0), (0.8, 5.0), (1.0, -5.0)]),
	"hind":  ([(0.0, 0.0), (0.72, 0.0), (1.0, 28.0)], [(0.0, 28.0), (0.4, 50.0), (0.85, -5.0), (1.0, 0.0)]),
}
QUAD_RUN_PROFILES = {
	"front": ([(0.0, -10.0), (0.4, 0.0), (1.0, 50.0)], [(0.0, 50.0), (0.3, 110.0), (0.8, 0.0), (1.0, -12.0)]),
	"hind":  ([(0.0, -5.0), (0.5, 0.0), (1.0, 45.0)], [(0.0, 45.0), (0.4, 65.0), (0.85, -15.0), (1.0, -5.0)]),
}
QUAD_TURN_PROFILE = {"front": [(0, 30), (0.4, 70), (1, 0)], "hind": [(0, 25), (0.4, 45), (1, 0)]}

# 네 발 걷기 — 옆 순서(lateral sequence): 왼뒤 → 왼앞 → 오른뒤 → 오른앞, 1/4씩
QUAD_WALK_PHASES = {"HL": 0.0, "FL": 0.75, "HR": 0.5, "FR": 0.25}


def tail_bones(skel):
	return [n for n in skel.names if n.startswith("Tail")]


def quad_tail(body, skel, yaw, pitch, lag_w=None):
	for i, n in enumerate(tail_bones(skel)):
		k = 1.0 + 0.4 * i
		body[n] = (V(), qe(x=pitch * k, z=yaw(i) * k))


def quad_walk_body(c, skel):
	h = c["height"]

	def f(t, T):
		w = math.tau * t / T
		bob = c.get("bob_walk", 0.012) * h
		nod = c.get("nod", 4.0)
		b = {"Hips": (V(0.0, 0.0, -0.02 * h - bob * math.cos(2 * w)), qe(y=2.0 * math.sin(w), z=2.0 * math.cos(w))),
		     "Chest": (V(), qe(y=-1.5 * math.sin(w), z=-3.5 * math.cos(w))),
		     "Neck": (V(), qe(x=nod * math.cos(2 * w - 1.2), z=2.0 * math.cos(w))),
		     "Head": (V(), qe(x=-0.6 * nod * math.cos(2 * w - 1.2)))}
		tail = c.get("tail_sway", 10.0)
		quad_tail(b, skel, lambda i: tail * math.sin(w - 0.7 * i), c.get("tail_rest", 0.0))
		return b
	return f


def quad_run_body(c, skel, gait, contacts):
	h = c["height"]
	F = c.get("flex", 10.0)
	A = c.get("bob_run", 0.06) * h
	# 앞발이 땅을 떠난 직후 네 다리를 몸 밑으로 모으고 등을 둥글게 만다(모은 뜀)
	gather = (max(contacts["FL"], contacts["FR"]) + gait.duty + 0.08) % 1.0

	def f(t, T):
		w = math.tau * t / T
		g = math.cos(w - math.tau * gather)        # +1 = 모음, -1 = 폄
		b = {"Hips": (V(0.0, 0.0, -0.05 * h + A * g), qe(x=-0.6 * F * g)),
		     "Chest": (V(), qe(x=1.2 * F * g)),
		     "Neck": (V(), qe(x=-0.7 * F * g - c.get("run_neck", 8.0))),
		     "Head": (V(), qe(x=c.get("run_neck", 8.0) * 0.6))}
		quad_tail(b, skel, lambda i: 4.0 * math.sin(w - 0.8 * i), c.get("tail_run", 20.0) + 8.0 * g)
		return b
	return f


def quad_idle_body(c, skel):
	h = c["height"]
	style = c.get("idle", "look")

	def f(t, T):
		u = t / T
		w = math.tau * u
		b = {"Hips": (V(0.004 * h * math.sin(w), 0.0, 0.003 * h * math.sin(2 * w)), ID),
		     "Chest": (V(0.0, 0.0, 0.006 * h * math.sin(4 * w)), qe(x=0.6 * math.sin(4 * w)))}
		if style == "graze":
			# 풀 뜯기 — 고개를 땅까지 내렸다가 들어 올려 씹는다
			down = pws([(0, 0), (0.12, 1), (0.55, 1), (0.68, 0), (1, 0)], u)
			chew = math.sin(w * 12.0) * (1.0 - down) * pws([(0.68, 0), (0.75, 1), (0.95, 1), (1, 0)], u)
			b["Chest"] = (V(0.0, 0.0, -0.03 * h * down), qe(x=8.0 * down))
			b["Neck"] = (V(), qe(x=c.get("graze", 55.0) * down, z=6.0 * math.sin(w)))
			b["Head"] = (V(), qe(x=30.0 * down + 3.0 * math.sin(w * 7.0) * down + 2.0 * chew))
		elif style == "sniff":
			b["Neck"] = (V(), qe(x=8.0 + 4.0 * math.sin(w * 2.0), z=20.0 * math.sin(w)))
			b["Head"] = (V(), qe(x=3.0 * math.sin(w * 16.0) + 6.0, z=8.0 * math.sin(w * 3.0)))
		else:
			look = pws([(0, 0), (0.15, 0), (0.25, 1), (0.45, 1), (0.55, -1), (0.75, -1), (0.85, 0), (1, 0)], u)
			b["Neck"] = (V(), qe(x=-3.0 + 2.0 * math.sin(2 * w), z=c.get("look", 18.0) * look))
			b["Head"] = (V(), qe(x=2.0 * math.sin(2 * w), z=c.get("look", 18.0) * 0.5 * look))
		quad_tail(b, skel, lambda i: c.get("tail_sway", 10.0) * 0.6 * math.sin(2 * w - 0.7 * i), c.get("tail_rest", 0.0))
		return b
	return f


def quad_turn_body(c, skel):
	h = c["height"]

	def f(u, sign):
		lead = math.sin(math.pi * clamp01(u * 1.4))
		b = {"Hips": (V(0.0, 0.0, -0.02 * h * math.sin(math.pi * u)), ID),
		     "Chest": (V(), qe(z=sign * 12.0 * math.sin(math.pi * u))),
		     "Neck": (V(), qe(z=sign * 18.0 * lead)),
		     "Head": (V(), qe(z=sign * 10.0 * lead))}
		quad_tail(b, skel, lambda i: -sign * 15.0 * math.sin(math.pi * u), c.get("tail_rest", 0.0))
		return b
	return f


def quad_jump(rig, c):
	j = c["jump"]
	frames, H, style = j["frames"], j["H"], j.get("style", "leap")
	T = frames / FPS
	h = c["height"]
	if style == "leap":
		fo, ho, fl, hl, r0, r1 = 0.28, 0.36, 0.74, 0.80, 0.36, 0.76
	else:   # pronk — 네 발을 모아 곧게 튀어 오른다(초식동물이 놀랐을 때)
		fo, ho, fl, hl, r0, r1 = 0.34, 0.34, 0.74, 0.74, 0.34, 0.74
	skel = rig.skel

	def fn(t):
		u = t / T
		crouch = pws([(0, 0), (0.22, -0.12), (fo, -0.02), (0.4, 0), (fl - 0.02, 0), (hl, -0.10), (0.9, -0.03), (1, 0)], u) * h
		if style == "leap":
			pitch = j.get("pitch", 1.0) * pws([(0, 0), (0.22, 4), (fo + 0.02, -16), (0.48, -6), (0.62, 6), (fl, 12), (hl, 2), (0.9, -2), (1, 0)], u)
			arch = pws([(0.2, 0), (0.3, -6), (0.45, -8), (0.6, 4), (fl, 6), (0.9, 0)], u)
		else:
			pitch = pws([(0, 0), (0.22, 2), (0.34, 0), (0.74, 0), (0.82, 2), (1, 0)], u)
			arch = pws([(0.25, 0), (0.42, 12), (0.64, 12), (0.76, 0)], u)
		body = {"Root": (V(0.0, 0.0, parabola(u, r0, r1, H)), ID),
		        "Hips": (V(0.0, 0.0, crouch), qx(pitch - arch * 0.5)),
		        "Chest": (V(), qx(arch)),
		        "Neck": (V(), qx(-pitch * 0.7 - pws([(0, 0), (0.22, -8), (0.4, 6), (0.7, 0), (0.85, 6), (1, 0)], u))),
		        "Head": (V(), qx(-pitch * 0.3))}
		quad_tail(body, skel, lambda i: 0.0, c.get("tail_rest", 0.0) + pws([(0.2, 0), (0.4, 25), (0.7, 10), (0.85, -5), (1, 0)], u))

		def feet(W):
			out = {}
			for leg in rig.legs:
				front = leg.kind == "front"
				off, land = (fo, fl) if front else (ho, hl)
				mid = (off + land) / 2.0
				lh = leg.height
				w = pws([(0, 0), (off - 0.05, 0), (off + 0.03, 1), (land - 0.05, 1), (land, 0), (1, 0)], u)
				if front:
					dy = pws([(off, 0), (mid, -0.04), (land - 0.1, -0.20), (land, -0.06)], u) * lh
					lift = pws([(off, 0), (mid, 0.45), (land - 0.12, 0.15), (land, 0)], u) * lh
					pitch_f = pws([(0, 0), (off - 0.08, 0), (off, 35), (mid, 100), (land - 0.1, 10), (land, -8), (land + 0.06, 0), (1, 0)], u)
				else:
					dy = pws([(off, 0), (off + 0.08, 0.22), (mid + 0.1, -0.04), (land, 0)], u) * lh
					lift = pws([(off, 0), (off + 0.1, 0.08), (mid + 0.1, 0.30), (land, 0)], u) * lh
					pitch_f = pws([(0, 0), (off - 0.1, 0), (off, 45), (off + 0.1, 60), (mid + 0.1, 40), (land, -5), (land + 0.05, 0), (1, 0)], u)
				if style != "leap":
					dy, lift, pitch_f = 0.0, lift * 0.25, pitch_f * 0.3
				out[leg.name] = blend_air(leg, W, w, dy, lift, pitch_f)
			return out
		return make_pose(rig, body, feet)
	return Clip("Jump", frames, False, fn)


def quad_rig(c, bones, parts):
	skel = Skeleton(c["key"], bones)
	legs = []
	for side in ("L", "R"):
		legs.append(Leg(skel, "F" + side, "front", "FrontUpper." + side, "FrontLower." + side, "FrontFoot." + side,
		                c["contact"]["front." + side], (0.0, 1.0, 0.0), heel=c["heel"], toe=c["toe"]))
		legs.append(Leg(skel, "H" + side, "hind", "HindUpper." + side, "HindLower." + side, "HindFoot." + side,
		                c["contact"]["hind." + side], (0.0, -1.0, 0.0), heel=c["heel"], toe=c["toe"]))
	rig = Rig(c["key"], skel, legs, parts, c["title"])
	c["height"] = sum(l.height for l in legs) / len(legs)
	lift_w = {"front": 0.12 * rig.leg("FL").height, "hind": 0.09 * rig.leg("HL").height}
	lift_r = {"front": 0.22 * rig.leg("FL").height, "hind": 0.16 * rig.leg("HL").height}
	wk, rn = c["walk"], c["run"]
	walk = Gait(wk["frames"], wk.get("duty", 0.7), wk["stride"], QUAD_WALK_PHASES, lift_w, QUAD_WALK_PROFILES)
	# 뛰기는 발이 땅에 닿는 순간(주기 안의 몫)으로 적는다 — 위상 = 1 - 닿는 순간
	run = Gait(rn["frames"], rn["duty"], rn["stride"], {k: (1.0 - v) % 1.0 for k, v in rn["contacts"].items()},
	           lift_r, QUAD_RUN_PROFILES)
	t90, t180 = c.get("turn", (24, 40))
	rig.clips = [standing(rig, "Idle", c.get("idle_frames", 120), quad_idle_body(c, skel)),
	             locomotion(rig, "Walk", walk, quad_walk_body(c, skel)),
	             locomotion(rig, "Run", run, quad_run_body(c, skel, run, rn["contacts"])),
	             quad_jump(rig, c)]
	lift_t = {"front": 0.14 * rig.leg("FL").height, "hind": 0.10 * rig.leg("HL").height}
	rig.clips += turn_set(rig, t90, t180, ["FL", "HR", "FR", "HL"], QUAD_TURN_PROFILE, lift_t, quad_turn_body(c, skel),
	                      c.get("turn_step", 30.0))
	return rig


# ═══ 두발 새(닭) ════════════════════════════════════════════════════════

BIRD_PROFILES_WALK = {"bird": ([(0.0, -10.0), (0.1, 0.0), (0.75, 0.0), (1.0, 40.0)],
                               [(0.0, 40.0), (0.3, 75.0), (0.8, 0.0), (1.0, -10.0)])}
BIRD_PROFILES_RUN = {"bird": ([(0.0, -5.0), (0.15, 0.0), (0.6, 0.0), (1.0, 45.0)],
                              [(0.0, 45.0), (0.3, 80.0), (0.8, 0.0), (1.0, -5.0)])}


def wings(body, open_deg):
	body["Wing.R"] = (V(), qy(open_deg))
	body["Wing.L"] = (V(), qy(-open_deg))


def bird_walk_body(speed):
	def f(t, T):
		w = math.tau * t / T
		# 닭 걸음의 머리 — 발 하나 딛는 동안 머리는 땅에 박힌 듯 제자리에 있다가(몸만 나아감) 휙 앞으로 내민다
		q = (2.0 * t / T) % 1.0
		hold = 0.6
		Ah = speed * hold * T / 2.0
		hy = (-Ah / 2.0 + Ah * q / hold) if q < hold else (Ah / 2.0 - Ah * smooth((q - hold) / (1.0 - hold)))
		b = {"Body": (V(0.0, 0.0, -0.006 - 0.004 * math.cos(2 * w)), qe(x=-3.0, y=5.0 * math.sin(w), z=3.0 * math.cos(w))),
		     "Neck": (V(), qe(z=-2.0 * math.cos(w))),
		     "Head": (V(0.0, hy, 0.0), qe(x=3.0))}
		wings(b, 4.0 + 2.0 * math.sin(2 * w))
		return b
	return f


def bird_run_body(t, T):
	w = math.tau * t / T
	b = {"Body": (V(0.0, 0.0, -0.012 - 0.008 * math.cos(2 * w)), qe(x=18.0, y=4.0 * math.sin(w))),
	     "Neck": (V(), qe(x=-12.0)),
	     "Head": (V(), qe(x=-6.0))}
	wings(b, 45.0 + 22.0 * math.sin(4 * w))
	return b


def bird_idle_body(t, T):
	u = t / T
	w = math.tau * u
	# 닭은 고개를 부드럽게 돌리지 않고 딱딱 끊어 돌린다
	look = pw([(0, 0), (0.18, 0), (0.2, 35), (0.38, 35), (0.4, -25), (0.58, -25), (0.6, 0), (0.7, 0),
	           (0.72, 0), (0.86, 0), (1, 0)], u)
	peck = pws([(0.7, 0), (0.74, 1), (0.78, 0), (0.82, 1), (0.86, 0)], u)
	b = {"Body": (V(0.0, 0.0, 0.002 * math.sin(4 * w)), qe(x=-2.0 + 10.0 * peck)),
	     "Neck": (V(), qe(x=50.0 * peck, z=0.6 * look)),
	     "Head": (V(), qe(x=20.0 * peck, z=0.4 * look, y=8.0 * math.sin(w * 2.0) * (1 - peck)))}
	wings(b, 3.0)
	return b


def bird_turn_body(u, sign):
	lead = pw([(0, 0), (0.1, 1), (0.8, 1), (1, 0)], u)
	b = {"Body": (V(0.0, 0.0, -0.004 * math.sin(math.pi * u)), ID),
	     "Neck": (V(), qe(z=sign * 25.0 * lead)),
	     "Head": (V(), qe(z=sign * 15.0 * lead))}
	wings(b, 8.0 * math.sin(math.pi * u))
	return b


def bird_jump(rig, frames=26, H=0.3):
	T = frames / FPS
	off, land = 0.30, 0.74

	def fn(t):
		u = t / T
		crouch = pws([(0, 0), (0.2, -0.04), (0.3, 0.0), (0.72, 0.0), (0.8, -0.04), (1, 0)], u)
		x = clamp01((u - 0.22) / (land - 0.22))
		flap = 50.0 + 40.0 * math.sin(math.tau * 3.0 * x) if 0.22 < u < land + 0.04 else 4.0
		body = {"Root": (V(0.0, 0.0, parabola(u, off, land, H)), ID),
		        "Body": (V(0.0, 0.0, crouch), qx(pws([(0, 0), (0.2, 15), (0.35, -15), (0.6, -5), (0.75, 10), (1, 0)], u))),
		        "Neck": (V(), qx(pws([(0, 0), (0.2, -10), (0.4, 10), (0.75, -5), (1, 0)], u))),
		        "Head": (V(), ID)}
		wings(body, flap)
		w = pws([(0, 0), (off - 0.02, 0), (off + 0.06, 1), (land - 0.06, 1), (land, 0), (1, 0)], u)
		tuck = pws([(off, 0), (0.5, 0.06), (land, 0)], u)
		push = pws([(0, 0), (0.2, 0), (off, 45), (0.5, 70), (land - 0.05, -5), (land, 0), (1, 0)], u)
		return make_pose(rig, body, lambda W: {leg.name: blend_air(leg, W, w, 0.0, tuck, push) for leg in rig.legs})
	return Clip("Jump", frames, False, fn)


def bird_rig(c, bones, parts):
	skel = Skeleton(c["key"], bones)
	legs = [Leg(skel, side, "bird", "LegUpper." + side, "LegLower." + side, "Foot." + side,
	            c["contact"][side], (0.0, -1.0, 0.0), heel=0.035, toe=-0.06) for side in ("R", "L")]
	rig = Rig(c["key"], skel, legs, parts, c["title"])
	walk = Gait(18, 0.6, 0.07, {"R": 0.0, "L": 0.5}, {"bird": 0.045}, BIRD_PROFILES_WALK)
	run = Gait(10, 0.4, 0.10, {"R": 0.0, "L": 0.5}, {"bird": 0.06}, BIRD_PROFILES_RUN, delay=0.1)
	rig.clips = [standing(rig, "Idle", 90, bird_idle_body),
	             locomotion(rig, "Walk", walk, bird_walk_body(walk.speed)),
	             locomotion(rig, "Run", run, bird_run_body),
	             bird_jump(rig)]
	rig.clips += turn_set(rig, 14, 22, ["L", "R"], {"bird": [(0, 30), (0.4, 60), (1, 0)]}, {"bird": 0.04}, bird_turn_body)
	return rig


# ═══ 내보내기 ═══════════════════════════════════════════════════════════

def obj_vec(v):
	o = TO_OBJ @ Vector(v)
	return (o.x + 0.0, o.y + 0.0, o.z + 0.0)


def obj_quat(q):
	r = (TO_OBJ @ q.to_matrix() @ TO_OBJ.transposed()).to_quaternion()
	if r.w < 0:
		r.negate()
	return r


def write_anim(rig, path):
	skel = rig.skel
	L = []
	w = L.append
	w("# 종소리가 닿는 곳까지 — 리그와 애니메이션: %s (%s)" % (rig.name, rig.title))
	w("# tools/models/build_models.py가 만들었다. 손으로 고치지 말 것.")
	w("#")
	w("# 좌표는 OBJ와 같다(Y 위, 앞 +Z). 바인드 자세에서 모든 뼈의 방향은 단위 행렬이다.")
	w("#")
	w("#   bone <번호> <이름> <부모 번호, 없으면 -1> <관절 x y z>   — 부모가 언제나 먼저 나온다")
	w("#   part <메시> <뼈> <0|1>   — 1이면 손에 드는 것(원점이 손잡이)")
	w("#   clip <이름> <키 수> <길이(초)> <반복 0|1> <속도(타일/초)> <끝나면 돌아가 있는 각도(도, + 왼쪽)>")
	w("#   key <시각(초)>  다음 줄부터 뼈 순서대로 한 줄씩:  qx qy qz qw  tx ty tz")
	w("#     (q, t)는 뼈의 국소 변환이다: 국소 = T(t) · R(q). t는 부모 관절에서 이 관절까지의 거리에")
	w("#     애니메이션 이동이 더해진 값이라 바인드 자세에서는 (관절 - 부모 관절)과 같다.")
	w("#")
	w("# 그리는 법")
	w("#   월드(뼈) = 월드(부모) · T(t) · R(q)                       (Root는 부모 대신 액터의 변환)")
	w("#   보통 파트:     월드(뼈) · T(-관절)   로 메시의 정점을 옮긴다 (메시가 바인드 공간에 있으므로)")
	w("#   손에 드는 것:  월드(손 뼈)           로 옮긴다             (원점이 손잡이므로)")
	w("#   두 키 사이는 q를 slerp, t를 lerp. 반복 클립은 마지막 키가 첫 키와 같다.")
	w("#")
	w("# 몸이 나아가는 것(걷기 · 달리기)은 클립에 들어 있지 않다(제자리 걸음). 게임이 액터를 옮기고,")
	w("# 재생 빠르기 = 실제 속도 / (클립 속도 x 크기 배율)  로 맞추면 발이 미끄러지지 않는다.")
	w("# 도는 클립은 Root가 돌아간다. 끝나면 액터의 방향에 그 각도를 더하고 Root를 처음으로 되돌린다.")
	w("# 점프의 높이도 Root에 들어 있다(땅에서 뜨는 만큼).")
	w("")
	w("rig %s" % rig.name)
	w("fps %d" % FPS)
	w("bones %d" % len(skel.names))
	for i, n in enumerate(skel.names):
		p = skel.parent[n]
		w("bone %d %s %d  %.4f %.4f %.4f" % ((i, n, skel.index(p) if p else -1) + obj_vec(skel.head[n])))
	w("parts %d" % len(rig.parts))
	for mesh, bone, prop in rig.parts:
		w("part %s %s %d" % (mesh, bone, 1 if prop else 0))
	w("clips %d" % len(rig.clips))
	for clip in rig.clips:
		keys = clip.keys()
		w("clip %s %d %.4f %d %.4f %.1f" % (clip.name, len(keys), clip.duration, 1 if clip.loop else 0, clip.speed, clip.yaw))
		prev = {}
		for f, t in keys:
			pose = clip.pose(t)
			w("key %.4f" % t)
			for n in skel.names:
				loc, q = pose.get(n, (None, None))
				tr = skel.offset(n) + (loc if loc is not None else Vector())
				oq = obj_quat(q if q is not None else ID)
				if n in prev and oq.dot(prev[n]) < 0:
					oq.negate()
				prev[n] = oq
				ov = obj_vec(tr)
				w("%.5f %.5f %.5f %.5f  %.4f %.4f %.4f" % (oq.x, oq.y, oq.z, oq.w, ov[0], ov[1], ov[2]))
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path, "w", encoding="utf-8") as f:
		f.write("\n".join(L) + "\n")


# ═══ Blender: 아마추어 · 액션 ═══════════════════════════════════════════

def build_armature(rig, col, meshes, parts=None, decorate=None):
	"""아마추어를 세우고 파트 메시를 뼈에 붙인다. meshes = {메시 이름: 메시 데이터}.
	parts를 주면 그 파트만 붙인다(사람은 파트가 수십 개라 한 사람 몫만 보인다)."""
	skel = rig.skel
	data = bpy.data.armatures.new(rig.name + "_Armature")
	arm = bpy.data.objects.new(rig.name, data)     # glTF에서 뼈대 노드 이름이 된다
	col.objects.link(arm)
	data.display_type = "STICK"
	bpy.context.view_layer.objects.active = arm
	bpy.ops.object.mode_set(mode="EDIT")
	children = {}
	for n in skel.names:
		if skel.parent[n]:
			children.setdefault(skel.parent[n], []).append(n)
	for n in skel.names:
		eb = data.edit_bones.new(n)
		eb.head = skel.head[n]
		tail = None
		kids = children.get(n, [])
		if len(kids) == 1 and (skel.head[kids[0]] - skel.head[n]).length > 0.02:
			tail = skel.head[kids[0]]
		if tail is None:
			tail = skel.head[n] + Vector((0.0, 0.0, 0.06))
		eb.tail = tail
	for n in skel.names:
		if skel.parent[n]:
			data.edit_bones[n].parent = data.edit_bones[skel.parent[n]]
	bpy.ops.object.mode_set(mode="OBJECT")
	bpy.context.view_layer.update()
	objs = []
	for mesh, bone, prop in (parts or rig.parts):
		# 오브젝트 이름 = glTF 노드 이름. 손에 드는 것은 양손에 하나씩 있으므로 .R / .L을 붙인다
		name = mesh + ("." + bone.split(".")[-1] if prop else "")
		ob = bpy.data.objects.new(name, meshes[mesh])
		col.objects.link(ob)
		if decorate:
			decorate(ob)
		ob.parent = arm
		ob.parent_type = "BONE"
		ob.parent_bone = bone
		objs.append((ob, Matrix.Translation(skel.head[bone]) if prop else Matrix.Identity(4)))
	bpy.context.view_layer.update()
	for ob, world in objs:
		ob.matrix_world = world
	return arm


def bake_actions(rig, arm):
	skel = rig.skel
	bones = arm.data.bones
	B = {n: bones[n].matrix_local.copy() for n in skel.names}
	R0 = {n: B[n].to_3x3().normalized().to_4x4() for n in skel.names}
	rel = {n: ((B[skel.parent[n]].inverted() @ B[n]).inverted() if skel.parent[n] else B[n].inverted()) for n in skel.names}
	for pb in arm.pose.bones:
		pb.rotation_mode = "QUATERNION"
	arm.animation_data_create()
	actions = []
	for clip in rig.clips:
		act = bpy.data.actions.new("%s_%s" % (rig.name, clip.name))
		act.use_fake_user = True
		act["loop"] = int(clip.loop)
		act["speed"] = clip.speed
		act["turn_yaw"] = clip.yaw
		arm.animation_data.action = act
		prev = {}
		for f, t in clip.keys():
			W = fk(skel, clip.pose(t))
			P = {n: W[n] @ R0[n] for n in skel.names}
			for n in skel.names:
				p = skel.parent[n]
				pb = arm.pose.bones[n]
				pb.matrix_basis = rel[n] @ (P[p].inverted() @ P[n] if p else P[n])
				q = pb.rotation_quaternion.copy()
				if n in prev and q.dot(prev[n]) < 0:
					q.negate()
					pb.rotation_quaternion = q
				prev[n] = q
				pb.keyframe_insert("location", frame=f, group=n)
				pb.keyframe_insert("rotation_quaternion", frame=f, group=n)
		actions.append(act)
	arm.animation_data.action = None
	for pb in arm.pose.bones:
		pb.matrix_basis = Matrix.Identity(4)
	return actions


def nla_reel(arm, actions, clips, gap=6):
	"""모든 클립을 차례로 이어 붙인다(미리보기 영상용). 반복 클립은 여러 번."""
	ad = arm.animation_data
	ad.action = None
	track = ad.nla_tracks.new()
	track.name = "Reel"
	start = 1
	for act, clip in zip(actions, clips):
		strip = track.strips.new(act.name, int(start), act)
		if hasattr(strip, "action_slot") and len(getattr(act, "slots", [])) > 0:
			try:
				strip.action_slot = act.slots[0]
			except Exception:
				pass
		if clip.loop and clip.name != "Idle":
			strip.repeat = max(2.0, math.ceil(2.0 / clip.duration))
		try:
			strip.extrapolation = "NOTHING"
		except Exception:
			pass
		start = strip.frame_end + gap
	return int(start)


# ═══ 포즈 띠 (미리보기 그림) ═══════════════════════════════════════════
#
# 클립마다 한 줄, 고르게 고른 순간 여덟 개. 게임이 할 계산(월드(뼈) · T(-관절))을 그대로 써서
# 파트를 놓으므로, 이 그림이 맞으면 내보낸 데이터도 맞다.

def pose_sheet(rig, meshes, col, parts=None, columns=8, step=None, row=None, ground_mat=None, decorate=None):
	skel = rig.skel
	parts = parts or rig.parts
	lo = Vector((1e9, 1e9, 1e9))
	hi = Vector((-1e9, -1e9, -1e9))
	for mesh, bone, prop in parts:
		for v in meshes[mesh].vertices:
			p = v.co + (skel.head[bone] if prop else Vector())
			lo = Vector(map(min, lo, p))
			hi = Vector(map(max, hi, p))
	size = hi - lo
	step = step or max(size.y, size.x) * 1.35 + 0.15
	row = row or (size.z * 1.75 + 0.3)
	for r, clip in enumerate(rig.clips):
		z0 = -r * row
		n = columns
		for c in range(n):
			t = clip.duration * c / (n if clip.loop else (n - 1))
			W = fk(skel, clip.pose(t))
			base = Matrix.Translation((0.0, -c * step, z0))
			for mesh, bone, prop in parts:
				ob = bpy.data.objects.new("%s_%s_%d_%s" % (rig.name, clip.name, c, mesh), meshes[mesh])
				ob.matrix_world = base @ W[bone] @ (Matrix.Identity(4) if prop else Matrix.Translation(-skel.head[bone]))
				col.objects.link(ob)
				if decorate:
					decorate(ob)
		g = bpy.data.meshes.new("Ground_%s_%s" % (rig.name, clip.name))
		y0, y1 = step * 0.6, -step * (n - 0.4)
		g.from_pydata([(-0.6, y0, z0), (0.6, y0, z0), (0.6, y1, z0), (-0.6, y1, z0)], [], [(0, 1, 2, 3)])
		if ground_mat:
			g.materials.append(ground_mat)
		gob = bpy.data.objects.new("Ground_%s_%s" % (rig.name, clip.name), g)
		col.objects.link(gob)
		cu = bpy.data.curves.new("Label_%s_%s" % (rig.name, clip.name), "FONT")
		cu.body = clip.name
		cu.size = max(0.12, row * 0.12)
		cu.align_x = "RIGHT"
		lab = bpy.data.objects.new("Label_%s_%s" % (rig.name, clip.name), cu)
		lab.location = (0.0, step * 0.75, z0 + row * 0.25)
		lab.rotation_euler = (math.radians(90), 0.0, math.radians(-90))
		col.objects.link(lab)


# ═══ glTF · 미리보기 영상 ═══════════════════════════════════════════════

def export_static_glb(objs, path):
	"""리그 없는 메시들을 .glb 하나로 — 메시마다 노드 하나, 모두 원점에."""
	for ob in bpy.context.view_layer.objects:
		ob.select_set(False)
	for ob in objs:
		ob.select_set(True)
	try:
		bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_animations=False)
		print("glb:", path)
	except Exception as e:   # noqa: BLE001
		print("glb 내보내기 실패 (%s): %s" % (os.path.basename(path), e))
	for ob in objs:
		ob.select_set(False)


def export_glb(arm, col, actions, path):
	"""아마추어와 붙은 메시, 액션 전부를 .glb 하나로. 실패해도 나머지 작업은 이어 간다."""
	for ob in bpy.context.view_layer.objects:
		ob.select_set(False)
	for ob in col.objects:
		ob.select_set(True)
	bpy.context.view_layer.objects.active = arm
	saved = arm.location.copy()
	arm.location = (0.0, 0.0, 0.0)
	# 액션마다 NLA 트랙 하나 — 트랙 이름이 glTF 애니메이션 이름이 된다. ACTIONS 모드는 다른 뼈대의
	# 액션까지 끌어오므로 쓰지 않는다.
	ad = arm.animation_data
	ad.action = None
	tracks = []
	for act in actions:
		tr = ad.nla_tracks.new()
		tr.name = act.name.split("_", 1)[1]
		strip = tr.strips.new(tr.name, 0, act)
		if hasattr(strip, "action_slot") and len(getattr(act, "slots", [])) > 0:
			try:
				strip.action_slot = act.slots[0]
			except Exception:
				pass
		tracks.append(tr)
	try:
		bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True,
		                          export_animations=True, export_animation_mode="NLA_TRACKS")
		print("glb:", path)
	except Exception as e:   # noqa: BLE001
		print("glb 내보내기 실패 (%s): %s" % (os.path.basename(path), e))
	for tr in tracks:
		ad.nla_tracks.remove(tr)
	arm.location = saved
	for ob in col.objects:
		ob.select_set(False)


def render_reel(rig, arm, actions, col, cam, path):
	"""클립을 차례로 이어 붙인 영상. 옆에서 조금 위로 비껴 본다."""
	sc = bpy.context.scene
	end = nla_reel(arm, actions, rig.clips)
	for c in sc.collection.children:
		c.hide_render = (c != col)
	saved_loc = arm.location.copy()
	arm.location = (0.0, 0.0, 0.0)
	bpy.context.view_layer.update()
	lo = Vector((1e9, 1e9, 1e9))
	hi = Vector((-1e9, -1e9, -1e9))
	for ob in col.objects:
		if ob.type != "MESH":
			continue
		for corner in ob.bound_box:
			p = ob.matrix_world @ Vector(corner)
			lo = Vector(map(min, lo, p))
			hi = Vector(map(max, hi, p))
	size = hi - lo
	center = (lo + hi) / 2 + Vector((0.0, 0.0, size.z * 0.12))
	cam.rotation_euler = (math.radians(76), 0.0, math.radians(-62))
	fwd = cam.rotation_euler.to_matrix() @ Vector((0, 0, -1))
	cam.location = center - fwd * 30.0
	cam.data.ortho_scale = max(size.x, size.y, size.z) * 2.9
	sc.frame_start, sc.frame_end = 1, end
	sc.render.fps = FPS
	sc.render.resolution_x, sc.render.resolution_y = 720, 480
	ok = False
	img = sc.render.image_settings
	try:
		if hasattr(img, "media_type"):
			img.media_type = "VIDEO"
		img.file_format = "FFMPEG"
		sc.render.ffmpeg.format = "MPEG4"
		sc.render.ffmpeg.codec = "H264"
		sc.render.ffmpeg.constant_rate_factor = "MEDIUM"
		sc.render.filepath = path
		bpy.ops.render.render(animation=True)
		ok = True
	except Exception as e:   # noqa: BLE001
		print("영상 만들기 실패 (%s): %s" % (os.path.basename(path), e))
	try:
		if hasattr(img, "media_type"):
			img.media_type = "IMAGE"
		img.file_format = "JPEG"
	except Exception:
		pass
	arm.location = saved_loc
	for track in list(arm.animation_data.nla_tracks):
		arm.animation_data.nla_tracks.remove(track)
	if ok:
		print("영상:", path)


# ═══ 검사 ═══════════════════════════════════════════════════════════════

def check_feet(rig, meshes):
	"""클립마다 두 가지를 잰다. 미리보기를 눈으로 보기 전에 숫자로 먼저 걸러낸다.

	  닿지 못함   IK가 발 목표까지 다리를 다 펴도 모자란 거리. 크면 디딘 발이 뜨거나 미끄러진다.
	  파묻힘      땅(z = 0) 아래로 들어간 발의 가장 깊은 곳(점프의 Root 높이는 빼고 잰다).
	"""
	skel = rig.skel
	feet = {leg.foot for leg in rig.legs}
	verts = {}
	for mesh, bone, prop in rig.parts:
		if bone in feet and mesh in meshes:
			verts.setdefault(bone, []).extend(v.co.copy() for v in meshes[mesh].vertices)
	report = []
	for clip in rig.clips:
		sink, reach_all = 0.0, 0.0
		for f, t in clip.keys():
			for leg in rig.legs:
				leg.reach_err = 0.0
			pose = clip.pose(t)
			# 공중에서 땅을 향해 다리를 뻗는 것은 의도다 — 몸(Root)이 땅에 있을 때만 잰다
			if pose.get("Root", (V(), ID))[0].z < 0.01:
				reach_all = max(reach_all, max(leg.reach_err for leg in rig.legs))
			W = fk(skel, pose)
			for bone, vs in verts.items():
				M = W[bone] @ Matrix.Translation(-skel.head[bone])
				sink = min(sink, min((M @ v).z for v in vs))
		reach = max(reach_all, 0.0)
		report.append((clip.name, reach, -sink))
	return report

#include "stdafx.h"
#include "ModelData.h"

#include <algorithm>
#include <cmath>

//
// 포즈 — 클립과 시각 → 뼈마다 (q, t) → 뼈마다 월드 행렬 → 파트를 그릴 행렬.
// 그리고 클립 재생 규칙(Animator). docs/MODEL_LOADER.md §8 그대로다.
//
namespace
{
	// 서 있다가 걷기 시작하는 문턱(타일/초). 그보다 느리면 서 있는 것으로 친다.
	const float kStandStill = 0.05f;

	// 걷기 → 뛰기로 바꾸는 속도(타일/초, 몸집으로 나눈 값)와 뛰기 → 걷기로 돌아오는 속도.
	// 걷기 클립은 0.59, 뛰기 클립은 1.67타일/초라서 그 사이(1.0)에서 갈아탄다.
	const float kRunEnter = 1.0f;
	const float kRunExit = 0.85f;

	// 재생 빠르기를 사람이 낼 수 있는 박자에 가둔다. 뛰기 클립 한 바퀴가 0.53초(걸음 둘)라 1.25배면
	// 초당 4.7걸음 — 전력 질주의 박자다. 게임의 걸음(초당 6타일)에 맞추면 그 세 배가 되어 팔다리가 난장판이 된다.
	const float kWalkRateMin = 0.65f;
	const float kWalkRateMax = 1.3f;
	const float kRunRateMin = 0.8f;
	const float kRunRateMax = 1.25f;

	// 빠르기를 속도에 맞춰 따라가는 데 걸리는 시간(초)
	const float kRateSmoothSeconds = 0.3f;

	// 크게 돌 때만 돌기 클립을 쓴다. 그 아래는 액터가 직접 부드럽게 돈다(§8.6)
	const float kTurnClipFrom = 45.0f;
	const float kTurn180From = 135.0f;
}

void SamplePose(const Clip& clip, int boneCount, float time, std::vector<BoneKey>& out)
{
	out.resize(static_cast<size_t>(std::max(0, boneCount)));
	const size_t keyCount = clip.times.size();
	const size_t bones = out.size();
	if (keyCount == 0 || clip.keys.size() < keyCount * bones)
	{
		for (BoneKey& key : out)
		{
			key = BoneKey();
		}
		return;
	}

	// [0, 길이]로 맞춘다. 반복은 감고, 아니면 자른다.
	float t = time;
	if (clip.loop && clip.duration > 0.0f)
	{
		t = std::fmod(t, clip.duration);
		if (t < 0.0f)
		{
			t += clip.duration;
		}
	}
	else
	{
		t = std::max(0.0f, std::min(clip.duration, t));
	}

	// times[i] ≤ t < times[i + 1] 인 i. 키 간격을 가정하지 않는다.
	const std::vector<float>::const_iterator upper = std::upper_bound(clip.times.begin(), clip.times.end(), t);
	size_t i = (upper == clip.times.begin()) ? 0 : static_cast<size_t>(upper - clip.times.begin()) - 1;
	if (i + 1 >= keyCount)
	{
		const BoneKey* last = &clip.keys[(keyCount - 1) * bones];
		std::copy(last, last + bones, out.begin());
		return;
	}

	const float span = clip.times[i + 1] - clip.times[i];
	const float a = (span > 0.0f) ? (t - clip.times[i]) / span : 0.0f;
	const BoneKey* from = &clip.keys[i * bones];
	const BoneKey* to = &clip.keys[(i + 1) * bones];
	for (size_t b = 0; b < bones; ++b)
	{
		out[b].q = Slerp(from[b].q, to[b].q, a);
		out[b].t = Lerp(from[b].t, to[b].t, a);
	}
}

void BlendPose(const std::vector<BoneKey>& a, const std::vector<BoneKey>& b, float w,
               std::vector<BoneKey>& out)
{
	const size_t bones = std::min(a.size(), b.size());
	out.resize(bones);
	for (size_t i = 0; i < bones; ++i)
	{
		out[i].q = Slerp(a[i].q, b[i].q, w);   // 부호가 반대면 Slerp가 뒤집어 짧은 쪽으로 간다
		out[i].t = Lerp(a[i].t, b[i].t, w);
	}
}

Mat4 ActorMatrix(const Vec3& position, float yawRadians, float scale)
{
	return Mat4::Translation(position) * Mat4::RotationY(yawRadians) * Mat4::Scale(scale);
}

float YawFromDirection(float dx, float dy)
{
	// 타일 좌표 (dx, dy) → 3D (x, z). Ry(yaw)는 +Z를 (sin yaw, 0, cos yaw)로 보낸다.
	return std::atan2(dx, dy);
}

void ComputeWorld(const Rig& rig, const std::vector<BoneKey>& pose, const Mat4& actor,
                  std::vector<Mat4>& world)
{
	const size_t bones = std::min(rig.bones.size(), pose.size());
	world.resize(rig.bones.size());
	for (size_t b = 0; b < bones; ++b)
	{
		const Mat4 local = Mat4::FromTranslationRotation(pose[b].t, pose[b].q);
		const int parent = rig.bones[b].parent;
		world[b] = (parent < 0) ? actor * local : world[static_cast<size_t>(parent)] * local;
	}
	for (size_t b = bones; b < world.size(); ++b)
	{
		world[b] = actor;   // 포즈가 모자라면 액터 자리에(일어나지 않아야 한다)
	}
}

Mat4 PartMatrix(const Rig* rig, const std::vector<Mat4>& world, const DrawPart& part, const Mat4& actor)
{
	if (rig == nullptr || part.bone < 0 || part.bone >= static_cast<int>(world.size()))
	{
		return actor;
	}
	const Mat4& bone = world[static_cast<size_t>(part.bone)];
	if (part.prop)
	{
		return bone;   // 원점이 손잡이 — 손 뼈 자리에 그대로
	}
	// 메시가 바인드 공간에 있으므로 관절을 원점으로 옮긴 뒤 뼈를 따라간다
	return bone * Mat4::Translation(-rig->bones[static_cast<size_t>(part.bone)].joint);
}

// ═══ Animator ═════════════════════════════════════════════════════

void Animator::SetRig(const Rig* rig)
{
	m_Rig = rig;
	ResolveClips();
	m_Current = Track();
	m_Previous = Track();
	m_Current.clip = m_Idle;
	m_Blend = 1.0f;
	m_Locomotion = m_Idle;
	m_LocomotionRate = 1.0f;
	m_PendingTurnYaw = 0.0f;
}

void Animator::ResolveClips()
{
	auto find = [&](const char* name) { return (m_Rig != nullptr) ? m_Rig->FindClip(name) : -1; };
	m_Idle = find("Idle");
	m_Walk = find("Walk");
	m_Run = find("Run");
	m_Jump = find("Jump");
	m_TurnL90 = find("TurnL90");
	m_TurnR90 = find("TurnR90");
	m_Turn180 = find("Turn180");
}

void Animator::Play(int clip, float blendSeconds)
{
	StartClip(clip, 0.0f, 1.0f, blendSeconds);
}

void Animator::Play(const std::string& clip, float blendSeconds)
{
	if (m_Rig != nullptr)
	{
		Play(m_Rig->FindClip(clip), blendSeconds);
	}
}

void Animator::StartClip(int clip, float time, float rate, float blendSeconds)
{
	if (m_Rig == nullptr || clip < 0 || clip >= static_cast<int>(m_Rig->clips.size()))
	{
		return;
	}
	if (clip == m_Current.clip)
	{
		m_Current.rate = rate;   // 같은 클립이면 처음부터 다시 하지 않는다
		return;
	}

	m_Previous = m_Current;
	m_Current = Track();
	m_Current.clip = clip;
	m_Current.time = time;
	m_Current.rate = rate;

	m_BlendSeconds = blendSeconds;
	m_Blend = (blendSeconds > 0.0f && m_Previous.clip >= 0) ? 0.0f : 1.0f;
}

bool Animator::IsTurning() const
{
	return m_Rig != nullptr && m_Current.clip >= 0
	    && m_Rig->clips[static_cast<size_t>(m_Current.clip)].turnYawDegrees != 0.0f;
}

bool Animator::IsJumping() const
{
	return m_Current.clip >= 0 && m_Current.clip == m_Jump;
}

//
// 걷기 · 뛰기 — 제자리 클립(§8.4). 재생 빠르기 = 실제 속도 / (클립 속도 x 배율).
// 빠르기가 0.6~1.8 밖이면 걷기 ↔ 뛰기를 바꾼다. 바꾸는 기준을 양쪽에서 따로 재므로
// 그 사이에서 오락가락하지 않는다.
//
void Animator::Locomote(float tilesPerSecond, float scale, float deltaSeconds)
{
	if (m_Rig == nullptr)
	{
		return;
	}
	scale = std::max(0.01f, scale);

	int target = m_Idle;
	float rate = 1.0f;
	if (tilesPerSecond >= kStandStill && m_Walk >= 0)
	{
		// 몸집으로 나눈 속도. 걷기에서 뛰기로 넘어가는 문턱은 둘이 다르다(오락가락하지 않게)
		const float speed = tilesPerSecond / scale;
		const bool running = (m_Locomotion == m_Run && m_Run >= 0);
		const bool wantsRun = m_Run >= 0 && speed >= (running ? kRunExit : kRunEnter);
		target = wantsRun ? m_Run : m_Walk;

		const float clipSpeed = m_Rig->clips[static_cast<size_t>(target)].speed;
		rate = (clipSpeed > 0.0f) ? speed / clipSpeed : 1.0f;
		rate = wantsRun ? std::max(kRunRateMin, std::min(kRunRateMax, rate))
		                : std::max(kWalkRateMin, std::min(kWalkRateMax, rate));
	}

	const bool gait = (target == m_Walk || target == m_Run) && target >= 0;
	const bool wasGait = (m_Current.clip == m_Walk || m_Current.clip == m_Run) && m_Current.clip >= 0;
	if (gait && wasGait && deltaSeconds > 0.0f)
	{
		// 속도의 작은 흔들림이 박자의 흔들림이 되지 않게 천천히 따라간다
		m_GaitRate += (rate - m_GaitRate) * std::min(1.0f, deltaSeconds / kRateSmoothSeconds);
	}
	else
	{
		m_GaitRate = rate;
	}
	const float playRate = gait ? m_GaitRate : 1.0f;

	m_Locomotion = target;
	m_LocomotionRate = playRate;

	// 돌거나 뛰는 동안에는 끝나고 돌아갈 곳만 바꿔 둔다
	if (IsTurning() || IsJumping())
	{
		return;
	}

	if (m_Current.clip == target)
	{
		m_Current.rate = playRate;
		return;
	}

	// 걷기 ↔ 뛰기는 정규화 시각을 이어 받는다 — 둘 다 같은 발로 딛기 시작하므로 발이 엇갈리지 않는다
	float time = 0.0f;
	const bool gaitChange = wasGait && gait;
	if (gaitChange)
	{
		const float from = m_Rig->clips[static_cast<size_t>(m_Current.clip)].duration;
		const float to = m_Rig->clips[static_cast<size_t>(target)].duration;
		if (from > 0.0f)
		{
			time = (m_Current.time / from) * to;
		}
	}
	StartClip(target, time, playRate, kBlendSeconds);
}

bool Animator::StartTurn(float deltaYawDegrees)
{
	if (m_Rig == nullptr || IsTurning() || IsJumping())
	{
		return false;
	}
	const float size = std::fabs(deltaYawDegrees);
	if (size < kTurnClipFrom)
	{
		return false;   // 작게 도는 것은 액터가 직접
	}
	const int clip = (size >= kTurn180From) ? m_Turn180 : (deltaYawDegrees > 0.0f ? m_TurnL90 : m_TurnR90);
	if (clip < 0)
	{
		return false;
	}
	StartClip(clip, 0.0f, 1.0f, kBlendSeconds);
	return true;
}

void Animator::Jump()
{
	if (m_Rig == nullptr || m_Jump < 0 || IsJumping())
	{
		return;
	}
	StartClip(m_Jump, 0.0f, 1.0f, kBlendSeconds);
}

float Animator::TakeTurnYaw()
{
	const float yaw = m_PendingTurnYaw;
	m_PendingTurnYaw = 0.0f;
	return yaw;
}

bool Animator::Finished(const Track& track) const
{
	if (m_Rig == nullptr || track.clip < 0)
	{
		return false;
	}
	const Clip& clip = m_Rig->clips[static_cast<size_t>(track.clip)];
	return !clip.loop && track.time >= clip.duration;
}

void Animator::Update(float deltaSeconds)
{
	if (m_Rig == nullptr || m_Current.clip < 0)
	{
		return;
	}

	// 섞는 동안 두 클립 모두 시간이 흐른다
	m_Current.time += deltaSeconds * m_Current.rate;
	if (m_Blend < 1.0f && m_Previous.clip >= 0)
	{
		m_Previous.time += deltaSeconds * m_Previous.rate;
		m_Blend = (m_BlendSeconds > 0.0f) ? std::min(1.0f, m_Blend + deltaSeconds / m_BlendSeconds) : 1.0f;
	}
	else
	{
		m_Blend = 1.0f;
	}

	// 반복 클립은 시각을 감아 둔다(정규화 시각을 이어 받을 때 필요하다)
	const Clip& clip = m_Rig->clips[static_cast<size_t>(m_Current.clip)];
	if (clip.loop && clip.duration > 0.0f)
	{
		m_Current.time = std::fmod(m_Current.time, clip.duration);
	}

	// 돌기 · 점프가 끝났다 → 서 있기 · 걷기로 돌아간다
	if (Finished(m_Current))
	{
		m_Current.time = clip.duration;
		if (clip.turnYawDegrees != 0.0f)
		{
			// 액터 yaw에 각도를 더할 차례다. 나가는 포즈의 Root 회전은 되돌린 뒤 섞는다(§8.6).
			m_PendingTurnYaw += clip.turnYawDegrees;
			m_Current.resetRootRotation = true;
		}
		const int next = (m_Locomotion >= 0) ? m_Locomotion : m_Idle;
		StartClip(next, 0.0f, m_LocomotionRate, kBlendSeconds);
	}
}

void Animator::SampleTrack(const Track& track, std::vector<BoneKey>& out) const
{
	const Clip& clip = m_Rig->clips[static_cast<size_t>(track.clip)];
	SamplePose(clip, static_cast<int>(m_Rig->bones.size()), track.time, out);
	if (track.resetRootRotation && !out.empty())
	{
		out[0].q = Quat::Identity();
	}
}

void Animator::Evaluate(std::vector<BoneKey>& out) const
{
	if (m_Rig == nullptr)
	{
		out.clear();
		return;
	}
	if (m_Current.clip < 0)
	{
		m_Rig->BindPose(out);
		return;
	}

	SampleTrack(m_Current, out);
	if (m_Blend < 1.0f && m_Previous.clip >= 0)
	{
		SampleTrack(m_Previous, m_ScratchA);
		BlendPose(m_ScratchA, out, m_Blend, m_ScratchB);
		out = m_ScratchB;
	}

	// 게임이 점프 높이를 물리로 다룬다면 Root의 이동을 바인드 값으로 비운다(§8.5)
	const bool jumpInvolved = IsJumping() || (m_Blend < 1.0f && m_Previous.clip == m_Jump && m_Jump >= 0);
	if (!m_JumpFromClip && jumpInvolved && !out.empty())
	{
		out[0].t = m_Rig->bones[0].joint;
	}
}

float Animator::JumpHeight() const
{
	if (m_Rig == nullptr || !IsJumping())
	{
		return 0.0f;
	}
	SampleTrack(m_Current, m_ScratchA);
	return m_ScratchA.empty() ? 0.0f : m_ScratchA[0].t.y - m_Rig->bones[0].joint.y;
}

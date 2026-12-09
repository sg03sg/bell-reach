#include "stdafx.h"
#include "CharacterModel.h"

#include <algorithm>
#include <cmath>

namespace
{
	const float kPi = 3.14159265358979f;
	const float kTwoPi = 6.28318530717959f;

	const float kTile = 32.0f;

	// 이만큼 한 프레임에 움직이면 걸어서 간 것이 아니라 옮겨진 것이다(이사 · 다시 일어서기). 속도로 치지 않는다
	const float kTeleportPixels = 160.0f;

	// 속도의 흔들림을 거르는 시간. 걸음을 멈추면 이 정도 뒤에 서 있기로 돌아간다
	const float kSmoothSeconds = 0.15f;

	// 이보다 느리면(타일/초) 서 있는 것으로 본다. 벽에 비비며 미끄러지는 정도의 떨림을 걸러 낸다
	const float kStandStill = 0.22f;

	// 몸을 돌리는 빠르기(라디안/초). 180도를 0.2초쯤에 돈다
	const float kTurnRate = 15.0f;

	float WrapAngle(float angle)
	{
		while (angle > kPi)  { angle -= kTwoPi; }
		while (angle < -kPi) { angle += kTwoPi; }
		return angle;
	}
}

bool CharacterModel::SetLook(const ModelLibrary& models, const std::string& key)
{
	if (m_Look != nullptr && m_Key == key)
	{
		return true;
	}

	const NpcLook* look = models.FindLook(key);
	const Rig* human = models.HumanRig();
	if (look == nullptr || human == nullptr)
	{
		return false;
	}

	m_Look = look;
	m_Key = key;
	m_Asset = nullptr;
	m_AssetTried = false;
	m_Animator.SetRig(human);

	// 모두 같은 박자로 숨 쉬지 않게 key마다 다른 자리에서 시작한다
	unsigned int hash = 2166136261u;
	for (size_t i = 0; i < key.size(); ++i)
	{
		hash = (hash ^ static_cast<unsigned char>(key[i])) * 16777619u;
	}
	m_Animator.Update(static_cast<float>(hash % 400u) * 0.01f);
	return true;
}

void CharacterModel::Update(float deltaSeconds, float worldX, float worldY,
                            bool hasFocus, float focusX, float focusY, float timeScale)
{
	if (m_Look == nullptr || deltaSeconds <= 0.0f)
	{
		return;
	}

	// ── 얼마나 움직였나 ──
	if (m_HasLast)
	{
		const float dx = worldX - m_LastX;
		const float dy = worldY - m_LastY;
		const float distance = std::sqrt(dx * dx + dy * dy);
		if (distance > kTeleportPixels)
		{
			m_Speed = 0.0f;
		}
		else
		{
			const float instant = distance / deltaSeconds / kTile;
			m_Speed += (instant - m_Speed) * std::min(1.0f, deltaSeconds / kSmoothSeconds);
			if (instant >= kStandStill)
			{
				m_MoveX = dx;
				m_MoveY = dy;
			}
		}
	}
	m_HasLast = true;
	m_LastX = worldX;
	m_LastY = worldY;

	const float walking = (m_Speed >= kStandStill) ? m_Speed : 0.0f;

	// ── 어디를 볼까 ── 가는 쪽이 먼저, 서 있으면 바라볼 곳
	bool hasTarget = false;
	float targetYaw = m_Yaw;
	if (walking > 0.0f)
	{
		targetYaw = std::atan2(m_MoveX, m_MoveY);
		hasTarget = true;
	}
	else if (hasFocus)
	{
		const float fx = focusX - worldX;
		const float fy = focusY - worldY;
		if (fx * fx + fy * fy > 4.0f)
		{
			targetYaw = std::atan2(fx, fy);
			hasTarget = true;
		}
	}
	if (hasTarget)
	{
		const float delta = WrapAngle(targetYaw - m_Yaw);
		const float step = kTurnRate * deltaSeconds;
		m_Yaw = WrapAngle(m_Yaw + std::max(-step, std::min(step, delta)));
	}

	// ── 몸짓 ──
	m_Animator.Locomote(walking, m_Look->scale, deltaSeconds);
	m_Animator.Update(deltaSeconds * timeScale);
}

ModelParams CharacterModel::MakeParams() const
{
	ModelParams params;
	if (m_Look != nullptr)
	{
		params.colors = m_Look->Colors();
	}
	return params;
}

bool CharacterModel::Draw(ModelRenderer& renderer, float worldX, float worldY, const ModelParams& params,
                          float scaleMultiplier) const
{
	if (m_Look == nullptr || !renderer.Enabled())
	{
		return false;
	}
	if (!m_AssetTried)
	{
		m_Asset = renderer.NpcAsset(m_Key);
		m_AssetTried = true;
	}
	if (m_Asset == nullptr || m_Asset->rig == nullptr)
	{
		return false;
	}

	const float scale = m_Look->scale * std::max(0.01f, scaleMultiplier);
	if (!renderer.IsVisible(worldX, worldY, m_Asset->radius * scale, m_Asset->height * scale))
	{
		return true;   // 그릴 것이 없다. 실패가 아니다
	}

	const Mat4 actor = renderer.ActorMatrix(worldX, worldY, m_Yaw, scale, params.lift);
	m_Animator.Evaluate(m_Pose);
	ComputeWorld(*m_Asset->rig, m_Pose, actor, m_World);

	const size_t count = m_Asset->parts.size();
	m_Parts.resize(count);
	for (size_t i = 0; i < count; ++i)
	{
		m_Parts[i] = PartMatrix(m_Asset->rig, m_World, m_Asset->parts[i], actor);
	}

	renderer.Submit(m_Asset, m_Parts.data(), static_cast<int>(count), params);
	return true;
}

// ═══ 게임의 사람 → 모델의 key ═════════════════════════════════════

namespace ModelKeys
{
	std::string ForPerk(int perkIndex)
	{
		// Perks · Skills · 대사의 순서와 같다
		static const char* const kPerks[8] =
		{
			"Blacksmith", "Miner", "Monk", "Herbalist", "Hunter", "Scribe", "BellKeeper", "WanderSoldier"
		};
		const int count = 8;
		return kPerks[((perkIndex % count) + count) % count];
	}

	std::string ForVillager(Profession profession, Calling calling, int perkIndex, unsigned int look)
	{
		if (perkIndex >= 0)
		{
			return ForPerk(perkIndex);
		}

		const bool female = ((look >> 7) & 1u) != 0u;
		const char* suffix = female ? "_F" : "_M";

		if (profession == Profession::Commoner)
		{
			// 주민은 여섯 가지 모습이 있다(남 셋, 여 셋)
			return std::string(female ? "Commoner_F" : "Commoner_M") + std::to_string((look >> 9) % 3u + 1u);
		}

		const char* name = nullptr;
		switch (profession)
		{
		case Profession::Merchant:  name = "Merchant"; break;
		case Profession::Hunter:    name = "Hunter"; break;
		case Profession::Doctor:    name = "Doctor"; break;
		case Profession::Informant: name = "Informant"; break;
		case Profession::Guard:     name = "Guard"; break;
		case Profession::Knight:    name = "Knight"; break;
		case Profession::Courier:   name = "Courier"; break;
		case Profession::Adventurer:
			switch (calling)
			{
			case Calling::Warrior:  name = "Warrior"; break;
			case Calling::Archer:   name = "Archer"; break;
			case Calling::Healer:   name = "Healer"; break;
			case Calling::Mage:     name = "Mage"; break;
			case Calling::Guardian: name = "Guardian"; break;
			default:                name = "Warrior"; break;
			}
			break;
		default:
			return std::string("Commoner_M1");
		}
		return std::string(name) + suffix;
	}

	std::string ForEnemy(EnemyKind kind)
	{
		switch (kind)
		{
		case EnemyKind::Wraith: return "Shade";
		case EnemyKind::Husk:   return "Swallowed";
		default:                return "Warden";
		}
	}
}

#pragma once

#include <string>
#include <vector>

#include "Combat.h"
#include "ModelData.h"
#include "ModelRenderer.h"
#include "Professions.h"

//
// 3D 사람 · 몬스터 하나의 몸짓.
//
// 액터가 하나씩 들고 있다. 액터는 평소처럼 걷고 서고 싸우기만 하고, 이 객체가 그 움직임을 지켜보다
//
//   · 얼마나 빨리 움직였나로 서 있기 · 걷기 · 뛰기를 고르고 발이 미끄러지지 않게 빠르기를 맞춘다
//   · 움직이는 쪽으로 몸을 돌린다. 서 있을 때는 바라볼 곳(플레이어 · 적)이 있으면 그쪽으로
//
// 그림은 OnDraw에서 Draw로 한다. 그리는 것은 ModelRenderer가 나중에 한꺼번에 한다.
//
// 어떤 사람인지는 npc_looks.txt의 key로 정한다. 모델을 못 읽었거나 key가 없으면 Ready()가 false라서
// 액터는 예전의 2D 그림으로 그린다.
//
class CharacterModel
{
public:
	// 같은 key를 거듭 불러도 처음 한 번만 정한다. 그릴 수 있으면 true
	bool SetLook(const ModelLibrary& models, const std::string& key);
	bool Ready() const { return m_Look != nullptr; }
	const NpcLook* Look() const { return m_Look; }
	const std::string& Key() const { return m_Key; }

	// 매 프레임(OnUpdate). 발밑의 월드 좌표 — 지난 프레임과의 차이가 곧 속도다.
	// focus가 있으면 서 있을 때 그쪽을 본다. timeScale이 0이면 몸짓이 멈춘다(굳은 사람).
	void Update(float deltaSeconds, float worldX, float worldY,
	            bool hasFocus = false, float focusX = 0.0f, float focusY = 0.0f, float timeScale = 1.0f);

	// 이 사람 그대로의 색 칸(피부 · 머리 · 옷). 눈 · 굳음은 호출한 쪽이 얹는다.
	ModelParams MakeParams() const;

	// 그림을 제출한다. 모델을 쓸 수 없으면 false — 호출한 쪽이 2D로 그려야 한다.
	// 화면 밖이면 아무것도 하지 않고 true. scaleMultiplier는 쓰러지는 적처럼 크기가 변할 때
	bool Draw(ModelRenderer& renderer, float worldX, float worldY, const ModelParams& params,
	          float scaleMultiplier = 1.0f) const;

	float Yaw() const { return m_Yaw; }
	void SetYaw(float yaw) { m_Yaw = yaw; }

private:
	const NpcLook* m_Look = nullptr;
	std::string m_Key;
	Animator m_Animator;

	float m_Yaw = 0.0f;           // 0이면 남쪽(화면 아래, 보는 사람 쪽)을 본다
	bool m_HasLast = false;
	float m_LastX = 0.0f;
	float m_LastY = 0.0f;
	float m_Speed = 0.0f;         // 타일/초. 잠깐의 흔들림을 걸러 낸 값
	float m_MoveX = 0.0f;         // 마지막으로 움직인 방향(월드 좌표의 차이)
	float m_MoveY = 1.0f;

	mutable const ModelAsset* m_Asset = nullptr;
	mutable bool m_AssetTried = false;
	mutable std::vector<BoneKey> m_Pose;
	mutable std::vector<Mat4> m_World;
	mutable std::vector<Mat4> m_Parts;
};

// ── 게임의 사람 → 모델의 key ──
namespace ModelKeys
{
	// 마을 사람. 되찾아 온 사람이면 그 직업, 모험가면 갈래, 아니면 직업. 남녀와 주민의 모습은 look 값으로 고른다
	std::string ForVillager(Profession profession, Calling calling, int perkIndex, unsigned int look);

	// 되찾은 사람의 직업(Perks · Skills의 번호) → 대장장이 · 광부 · 수도승 …
	std::string ForPerk(int perkIndex);

	std::string ForEnemy(EnemyKind kind);
}

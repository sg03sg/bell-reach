#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ModelData.h"

class Renderer;
enum class Furniture : unsigned char;

//
// 3D 모델을 그린다.
//
// 지금까지 화면은 2D 도형을 모아 그리는 렌더러가 만들었다. 모델은 그 위에 얹는 별도의 패스다.
//
//   · 액터는 OnDraw에서 그리지 않고 "제출"만 한다(Submit). 행렬과 색을 쌓아 둔다
//   · 장면의 땅과 2D 물건을 다 그린 뒤 Flush가 쌓은 것을 한꺼번에 그린다. 깊이 버퍼로 가려지므로
//     쌓은 순서는 상관없다 — 사람이 집 뒤로 돌아가면 집에 가려진다
//   · 그림자 · 체력 막대 · 느낌표 같은 2D 장식은 액터가 그대로 그린다. 모델 아래에 깔린다
//
// 카메라는 비스듬히 내려다보는 직교 투영이다. 땅은 지금까지처럼 1타일 = 32픽셀로 그대로 놓이고
// (z가 화면 아래로 커진다), 높이만 위로 솟는다. 이렇게 하면 2D 땅과 충돌 판정이 그대로 맞는다.
//
//   화면 x = 월드 x
//   화면 y = −월드 z + 높이 x cot(pitch)
//   깊이   = 높이 x sin(pitch) + 월드 z x cos(pitch)       (클수록 보는 사람에 가깝다)
//
// 월드 픽셀 (wx, wy)는 3D의 (x = wx / 32, z = wy / 32), 높이가 y다(docs/MODEL_LOADER.md §2).
// 모든 행렬은 카메라 기준(화면 가운데가 원점)으로 만들어 넘긴다 — 멀리 갔을 때도 float 정밀도가 유지된다.
//
// 모델 파일은 ModelLibrary가 읽는다. 여기서는 그 메시를 GPU에 올리고(처음 쓸 때 한 번), 그린다.
//

// 한 번에 올려 둔 모델. 사람은 파트 열댓 개를 하나로 합쳐 한 번에 그린다.
struct ModelAsset
{
	unsigned int vao = 0;
	unsigned int vbo = 0;
	int vertexCount = 0;
	std::vector<DrawPart> parts;     // 정점의 파트 번호가 이 목록의 번호다
	const Rig* rig = nullptr;        // 사람 · 짐승이면 그 뼈대. 집 · 나무면 NULL
	float radius = 1.0f;             // 발밑에서 가로로 가장 먼 거리(타일). 몸짓 여유를 더했다
	float height = 1.0f;             // 가장 높은 곳(타일)

	int PartCount() const { return static_cast<int>(parts.size()); }
};

// 그릴 때마다 다른 것들
struct ModelParams
{
	ColorChoice colors;              // 갈아 끼우는 재질을 무슨 색으로 칠하나 · 굳음 · 눈 · 창
	float shade = 1.0f;              // 안개 속에서 얼마나 보이나(Game::StructureShade)
	float warmth = 0.0f;             // 불빛이 닿아 따뜻해지는 만큼
	float flash = 0.0f;              // 맞은 순간 하얗게(0~1)
	float glow = 0.0f;               // 통째로 이만큼 빛나게(울린 종). 0이면 재질대로
	float emissiveScale = 1.0f;      // 재질이 빛나는 곳의 세기에 곱한다(등불 · 불꽃)
	float windowFlicker = 1.0f;      // 켜진 창의 깜빡임. colors.windowsLit일 때만 쓴다
	float cutHeight = 1000.0f;       // 이 높이(타일)보다 위는 그리지 않는다 — 플레이어가 들어간 집의 지붕과 벽 윗부분
	float lift = 0.0f;               // 땅에서 이만큼(타일) 올려 세운다 — 집 안 마룻바닥 위의 사람
};

class ModelRenderer
{
public:
	// 비스듬한 정도. 90이면 곧바로 내려다보고, 낮출수록 사람의 정면이 많이 보인다.
	// 사람 키(1.2타일)가 화면에서 약 30픽셀 — 지금까지의 2D 사람과 비슷하다.
	static constexpr float kPitchDegrees = 52.0f;

	// 셰이더와 버퍼를 만든다. 실패하면 false — 그러면 2D로 그린다.
	bool Initialize(Renderer* renderer, const ModelLibrary* library);
	bool IsReady() const { return m_Ready; }

	// 켜고 끈다(V). 끄면 액터들이 예전의 2D 그림으로 그린다.
	void SetEnabled(bool enabled) { m_Enabled = enabled; }
	bool IsEnabled() const { return m_Enabled; }
	bool Enabled() const { return m_Ready && m_Enabled; }

	// ── 한 프레임 ──
	// 카메라의 월드 픽셀 좌표와 창 크기. 깊이를 비운다. 장면을 그리기 전에 부른다.
	void BeginFrame(float cameraX, float cameraY, int windowWidth, int windowHeight);
	// 쌓은 것을 그린다. 2D로 그린 것이 다 나간 뒤, 연무 앞에서 부른다.
	void Flush(Renderer* renderer);

	// ── 월드 ↔ 모델 공간 ──
	// 발밑이 (worldX, worldY)인 액터의 행렬: 카메라 기준 이동 · yaw(+Y축, 라디안) · 배율.
	// height는 땅에서 얼마나 떠 있나(타일) — 종탑 지붕에 앉은 까마귀처럼
	Mat4 ActorMatrix(float worldX, float worldY, float yaw, float scale, float height = 0.0f) const;
	// 높이 h타일이 화면에서 위로 몇 픽셀인가. 모델 머리 위에 2D 표식을 얹을 자리를 잡을 때
	float ScreenHeight(float heightTiles) const;
	// 화면 밖이면 false — 그릴 필요가 없다. radius · height는 타일 단위
	bool IsVisible(float worldX, float worldY, float radiusTiles, float heightTiles) const;

	// ── 모델 ──
	// 처음 쓸 때 GPU에 올린다. 없으면 NULL.
	const ModelAsset* NpcAsset(const std::string& lookKey);
	// 집 안 가구. 모델이 있는 것은 그 모델을, 없는 것은 상자를 쌓아 만든다(Interior.h)
	const ModelAsset* FurnitureAsset(Furniture kind);
	const ModelAsset* MobAsset(const std::string& mobKey);
	const ModelAsset* MeshAsset(const std::string& meshName);

	// ── 제출 ──
	// 파트마다 행렬 하나(asset->PartCount()개). 행렬은 카메라 기준이다.
	void Submit(const ModelAsset* asset, const Mat4* partMatrices, int count, const ModelParams& params);
	// 파트가 하나인 것(집 · 나무 · 울타리 · 물건)
	void SubmitStatic(const ModelAsset* asset, const Mat4& transform, const ModelParams& params);

	// 이번 프레임에 쌓인 개수(진단용)
	int PendingCount() const { return static_cast<int>(m_Items.size()); }
	int LastDrawCalls() const { return m_LastDrawCalls; }

	const ModelLibrary* Library() const { return m_Library; }

private:
	// constexpr로 둔다 — std::min처럼 참조로 받는 곳에 넘겨도 링크 에러가 나지 않는다
	static constexpr int kMaxParts = 24;       // Model.vs의 kMaxParts와 같아야 한다
	static constexpr int kFloatsPerVertex = 12;
	static constexpr int kSlots = 8;

	struct Item
	{
		const ModelAsset* asset = nullptr;
		size_t matrixOffset = 0;           // m_Matrices 안의 위치(float 단위)
		int partCount = 0;
		float slots[kSlots * 3] = {};      // 1~7만 쓴다
		float shade = 1.0f;
		float warmth = 0.0f;
		float flash = 0.0f;
		float glow = 0.0f;
		float emissiveScale = 1.0f;
		float windowLit = 0.0f;
		float eye[3] = { 0.0f, 0.0f, 0.0f };
		float eyeGlow = 0.0f;
		float darkness = 0.0f;
		float cutHeight = 1000.0f;
	};

	ModelAsset* Build(const std::string& key, const std::vector<DrawPart>& parts, const Rig* rig);
	void FillItem(Item& item, const ModelParams& params) const;
	void SetViewProjection(int windowWidth, int windowHeight);

	const ModelLibrary* m_Library = nullptr;
	bool m_Ready = false;
	bool m_Enabled = true;

	unsigned int m_Program = 0;
	// 유니폼 위치. 이름으로 찾는 일은 한 번만 한다.
	struct Locations
	{
		int parts = -1, viewProj = -1, slot = -1, flame = -1, windowLit = -1, windowGlow = -1;
		int eyeColor = -1, eyeGlow = -1, frozen = -1, darkness = -1, glow = -1, cutHeight = -1;
		int lightDir = -1, ambient = -1, shade = -1, warmth = -1, flash = -1, emissiveScale = -1;
	};
	Locations m_Loc;

	// 갈아 끼우는 재질의 번호(ModelLibrary::Materials()). 슬롯 1~7과 같은 순서
	int m_SlotMaterial[kSlots];

	float m_CameraX = 0.0f;
	float m_CameraY = 0.0f;
	int m_WindowWidth = 960;
	int m_WindowHeight = 640;
	float m_ViewProj[16];

	std::unordered_map<std::string, std::unique_ptr<ModelAsset> > m_Assets;
	// 코드로 만든 메시(가구). ModelAsset의 파트가 가리키므로 렌더러가 끝까지 들고 있는다
	std::vector<std::unique_ptr<ModelMesh> > m_ProceduralMeshes;
	std::vector<Item> m_Items;
	std::vector<float> m_Matrices;     // 파트마다 3x4(열 우선 Mat4의 위 세 행을 행 우선으로)
	int m_LastDrawCalls = 0;
};

//
// 파트가 하나인 모델(집 · 나무 · 울타리 · 물건)을 액터가 처음 그릴 때 한 번만 찾아 둔다.
// 메시 이름으로 매번 찾으면 문자열을 만들고 해시를 도는 값이 프레임마다 든다.
//
class StaticModel
{
public:
	// find는 메시를 찾아 돌려주는 함수(람다) — 처음 한 번만 부른다. 메시가 없으면 NULL이 남는다
	template <typename Finder>
	const ModelAsset* Get(ModelRenderer& renderer, Finder find) const
	{
		if (!m_Tried)
		{
			m_Tried = true;
			const ModelMesh* mesh = find();
			m_Asset = (mesh != nullptr) ? renderer.MeshAsset(mesh->name) : nullptr;
		}
		return m_Asset;
	}

private:
	mutable const ModelAsset* m_Asset = nullptr;
	mutable bool m_Tried = false;
};

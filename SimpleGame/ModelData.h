#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Math3D.h"

//
// 3D 모델 · 리그 · 애니메이션 — 읽기와 조립과 포즈.
//
// SimpleGame/Models/ 아래의 생성 파일(OBJ · MTL · parts.txt · .anim)과 사람이 고치는
// npc_looks.txt를 읽어 메모리 구조로 만든다. 형식과 계산 규칙은 docs/MODEL_LOADER.md 그대로다.
//
//   ModelLibrary  파일을 모두 읽고, NPC · 몹 · 환경 물건을 "그릴 파트 목록"으로 조립한다
//   SamplePose …  클립과 시각 → 뼈마다 (q, t) → 뼈마다 월드 행렬 → 파트마다 그릴 행렬
//   Animator      클립 재생 규칙 — 반복, 걷기 · 뛰기 속도 맞추기, 돌기, 점프, 섞기
//
// 여기는 OpenGL을 부르지 않는다. 정점 배열과 재질 구간과 행렬까지만 내준다.
// 버퍼를 올리고 그리는 일은 렌더러 몫이다(ModelMesh의 vao · vbo 자리를 렌더러가 채운다).
//
// 좌표: Y 위, 앞 +Z, 오른쪽 +X, 1 = 타일 한 칸(32px). 원점은 발밑 가운데.
// 게임 월드의 픽셀 (wx, wy) → 3D (x = wx / 32, z = wy / 32), 높이는 y.
//

// ── 재질 ─────────────────────────────────────────────────────────

// 팔레트 색으로 갈아 끼우는 재질이 어느 칸의 값을 쓰는가(MODEL_LOADER.md §5의 표)
enum class TintSlot
{
	None,
	Skin,        // palette.skin  ← NPC의 skin
	Hair,        // palette.hair  ← NPC의 hairColor (수염 · 눈썹도)
	ClothMain,   // palette.cloth ← NPC의 clothMain, 환경 물건이면 주인의 직업 빛깔
	ClothSub,    // palette.cloth ← NPC의 clothSub
	Roof,        // palette.roof  ← World::House::style
	Fur,         // palette.fur   ← [mob]의 털(Fur)
	FurSub,      // palette.fur   ← [mob]의 털(FurSub)
	Count
};

enum class PaletteKind
{
	None = -1,
	Skin = 0,
	Hair,
	Cloth,
	Roof,
	Fur,
	Count
};

struct ModelMaterial
{
	std::string name;
	float kd[3] = { 1.0f, 1.0f, 1.0f };   // 기본 빛깔(선형 RGB)
	float ke[3] = { 0.0f, 0.0f, 0.0f };   // 발광(색 x 세기). 0이면 빛나지 않는다
	PaletteKind palette = PaletteKind::None;   // '# tint <팔레트>'
	TintSlot slot = TintSlot::None;            // 그 팔레트에서 어느 칸의 값을 고르나
	bool emissive = false;
};

struct PaletteColor
{
	std::string key;
	float rgb[3] = { 1.0f, 1.0f, 1.0f };
};

// ── 메시 ─────────────────────────────────────────────────────────

// 재질 하나가 칠하는 삼각형 구간
struct MeshRange
{
	int material = 0;     // ModelLibrary::Materials()의 번호
	int firstTri = 0;
	int triCount = 0;
};

// OBJ의 o 하나. flat shading이라 정점을 면마다 복제해 둔다.
struct ModelMesh
{
	std::string name;
	std::string file;                     // Models 기준 경로
	std::vector<float> vertices;          // 삼각형마다 (px py pz nx ny nz) x 3
	std::vector<MeshRange> ranges;
	int triangles = 0;

	// 렌더러가 채운다. 로더는 건드리지 않는다.
	unsigned int vao = 0;
	unsigned int vbo = 0;

	static const int kFloatsPerVertex = 6;
};

// ── 리그 · 클립 ──────────────────────────────────────────────────

struct Bone
{
	std::string name;
	int parent = -1;      // 언제나 자기보다 앞 번호
	Vec3 joint;           // 바인드 자세에서 이 뼈의 머리(회전 중심). 바인드 자세의 방향은 단위 행렬
};

// 뼈 하나의 국소 변환: 국소 = T(t) · R(q)
struct BoneKey
{
	Quat q;
	Vec3 t;
};

struct Clip
{
	std::string name;
	float duration = 0.0f;
	bool loop = false;
	float speed = 0.0f;           // 걷기 · 뛰기가 제 빠르기로 재생될 때의 이동 속도(타일/초). 나머지는 0
	float turnYawDegrees = 0.0f;  // 끝나면 돌아가 있는 각도(+ 왼쪽)
	std::vector<float> times;     // K
	std::vector<BoneKey> keys;    // K x N — 키 i의 뼈 b = keys[i * N + b]
};

// 어느 메시가 어느 뼈에 붙나(.anim의 part 줄)
struct PartBinding
{
	std::string mesh;
	int bone = -1;
	bool prop = false;            // 손에 드는 것 — 원점이 손잡이
};

struct Rig
{
	std::string name;
	float fps = 30.0f;
	std::vector<Bone> bones;
	std::vector<PartBinding> parts;
	std::vector<Clip> clips;

	int FindBone(const std::string& boneName) const;
	int FindClip(const std::string& clipName) const;
	const PartBinding* FindPart(const std::string& meshName) const;

	// 바인드 자세 — q는 단위, t는 (관절 − 부모 관절)
	void BindPose(std::vector<BoneKey>& out) const;
};

// ── 조립 결과 ────────────────────────────────────────────────────

// 그릴 파트 하나: 메시 + 붙는 뼈. 색은 그릴 때 재질 구간마다 ResolveColor로 정한다.
struct DrawPart
{
	const ModelMesh* mesh = nullptr;
	int bone = -1;                // -1이면 뼈가 없다(환경 물건) — 행렬은 액터 변환 그대로
	bool prop = false;
};

// 색을 정하는 데 필요한 값. 칸마다 그 팔레트의 인덱스다(-1이면 재질의 Kd).
struct ColorChoice
{
	int skin = -1;
	int hairColor = -1;
	int clothMain = -1;
	int clothSub = -1;
	int roof = -1;
	int fur = -1;
	int furSub = -1;

	bool clothMainOverride = false;   // 환경 물건의 천 — 주인의 직업 빛깔(ProfessionOf(p).tint)
	float clothMainRgb[3] = { 1.0f, 1.0f, 1.0f };

	bool windowsLit = false;          // 되찾은 마을이면 Window 재질이 빛난다
	bool eyeGlow = false;             // 몬스터 · 어둠에 물든 짐승은 눈이 빛난다
	float eyeRgb[3] = { 0.0f, 0.0f, 0.0f };
	float eyeIntensity = 3.0f;

	float darkness = 0.0f;            // 굳어 가는 만큼 모든 색을 Art::kFrozen 쪽으로 섞는다(0~1)
};

// ── NPC · 몹 · 환경 표 ───────────────────────────────────────────

struct NpcLook
{
	std::string key;
	int gender = 0;
	int hair = -1;
	int beard = -1;
	int headwear = -1;
	int outfit = 0;
	int back = -1;
	int propR = -1;
	int propL = -1;
	int skin = 0;
	int hairColor = 0;
	int clothMain = 0;
	int clothSub = 0;
	float scale = 1.0f;
	std::string name;             // 화면에 나오는 이름(공백 포함)

	ColorChoice Colors() const;   // 이 사람의 색 칸
};

struct MobInfo
{
	int index = -1;
	std::string key;
	bool predator = false;        // predator(위험한 짐승) / herbivore(초식 · 가축)
	std::string objPath;
	std::string animPath;
	int fur = 0;
	int furSub = 0;
	std::string displayName;      // '# 늑대' 같은 줄 끝 주석
	const Rig* rig = nullptr;
};

// ── 라이브러리 ───────────────────────────────────────────────────

class ModelLibrary
{
public:
	// root 폴더(보통 "./Models")의 파일을 모두 읽는다. 문제는 경고로 찍고, 읽을 수 있는 데까지 읽는다.
	// 메시 하나도 못 읽었으면 false.
	bool Load(const std::string& root);
	bool IsLoaded() const { return !m_Meshes.empty(); }

	// 읽은 것이 파일의 선언(삼각형 수 · 파트 수 · 쿼터니언 길이 · 반복 클립 끝)과 맞는지 본다.
	// 어긋난 것을 하나씩 찍고, 어긋난 수를 돌려준다(0이면 모두 맞다).
	int Validate() const;

	// ── 찾기 ──
	const ModelMesh* FindMesh(const std::string& name) const;
	const Rig* FindRig(const std::string& name) const;
	const NpcLook* FindLook(const std::string& key) const;
	const MobInfo* FindMob(const std::string& key) const;
	int FindMaterial(const std::string& name) const;

	const std::vector<ModelMesh>& Meshes() const { return m_Meshes; }
	std::vector<ModelMesh>& Meshes() { return m_Meshes; }   // 렌더러가 vao · vbo를 채울 때
	const std::vector<ModelMaterial>& Materials() const { return m_Materials; }
	const std::vector<NpcLook>& Looks() const { return m_Looks; }
	const std::vector<MobInfo>& Mobs() const { return m_Mobs; }
	const std::vector<std::string>& ClipNames() const { return m_ClipNames; }
	int TotalTriangles() const;

	// ── 조립 (§9) ──
	// NPC 한 줄 → 그릴 파트 목록(13~18개). 뼈대는 Human. 액터 배율은 look.scale.
	bool AssembleNpc(const NpcLook& look, std::vector<DrawPart>& out) const;
	// 몹 하나 → 그 .anim의 part 줄 그대로
	bool AssembleMob(const MobInfo& mob, std::vector<DrawPart>& out) const;
	const Rig* HumanRig() const { return FindRig("Human"); }

	// ── 색 (§8.8) ──
	// 재질 하나의 그릴 색과 발광. 발광은 rgb x 세기로 이미 곱해 둔다.
	void ResolveColor(int material, const ColorChoice& choice, float outRgb[3], float outEmissive[3]) const;
	const PaletteColor* Palette(PaletteKind kind, int index) const;
	int PaletteSize(PaletteKind kind) const;
	int FindPaletteKey(PaletteKind kind, const std::string& key) const;   // 없으면 -1
	// 몹의 털 색. 어둠에 물들면 palette.fur의 Shade · ShadeSub(키 이름으로 찾는다)
	ColorChoice MobColors(const MobInfo& mob, bool darkened) const;

	// ── 환경 (§5 환경 표) ──
	const ModelMesh* HouseMesh(int width, int depth, bool ruined) const;
	const ModelMesh* DoorMesh(bool broken) const;
	// 집 원점 기준 문 자리. door ∈ −1 0 1(World::House::door)
	static Vec3 DoorOffset(int width, int depth, int door);

	struct BellPart
	{
		const ModelMesh* mesh = nullptr;
		Vec3 origin;              // 종탑 공간의 축. 종은 이 점에 옮겨 그 자리에서 흔든다
	};
	const std::vector<BellPart>& BellParts() const { return m_Bell; }

	// 울타리 한 칸. kind: Fence FenceCorner GatePost GateLantern Stone StoneCorner
	const ModelMesh* WallMesh(const std::string& kind) const;
	// 나무 종류(World::Tree::kind) 중 칸 좌표의 해시로 하나
	const ModelMesh* TreeMesh(int kind, int tileX, int tileY) const;
	// 바닥 타일(World 타일 번호). 숲(6)의 바닥
	const ModelMesh* TileMesh(int tile) const;
	// 깊은 숲 칸 위에 세우는 덩어리(칸 좌표의 해시로 하나)
	const ModelMesh* WoodsFillMesh(int tileX, int tileY) const;
	const ModelMesh* WorldPropMesh(int kind) const;      // World::kProp…
	const ModelMesh* DecorMesh(int decor) const;         // Decor 순서
	const ModelMesh* ItemMesh(const std::string& key) const;   // HealPack Torch Oil WeaponStone SoulStone Gold Magnet

private:
	struct HairInfo { std::string key; bool longHair = false; std::string bare; std::string underHat; };
	struct HeadwearInfo { std::string key; std::string mesh; bool hidesHair = false; bool hidesBeard = false; };
	struct OutfitInfo { std::string key; std::string torsoM; std::string torsoF; std::string arm; std::string leg; };
	struct KeyedMesh { std::string key; std::string mesh; };
	struct HouseEntry { int width = 0; int depth = 0; std::string mesh; std::string ruined; };
	struct TreeEntry { std::string key; std::vector<std::string> meshes; };
	struct DeclaredMesh { std::string name; std::string file; int triangles = 0; };

	bool LoadMaterials(const std::string& path);
	bool LoadParts(const std::string& path);
	bool LoadLooks(const std::string& path);
	bool LoadObj(const std::string& root, const std::string& file);
	bool LoadRig(const std::string& root, const std::string& name, const std::string& file);
	void CheckLook(NpcLook& look, int line) const;
	const ModelMesh* MeshOrWarn(const std::string& name) const;
	const ModelMesh* PickByHash(const std::vector<std::string>& meshes, int tileX, int tileY) const;

	std::vector<ModelMaterial> m_Materials;
	std::unordered_map<std::string, int> m_MaterialIndex;

	std::vector<ModelMesh> m_Meshes;
	std::unordered_map<std::string, int> m_MeshIndex;
	std::vector<DeclaredMesh> m_Declared;          // [mesh] 구역
	std::unordered_map<std::string, int> m_ObjCounts;   // 파일마다 읽은 o 수(검사용)

	std::vector<Rig> m_Rigs;
	std::unordered_map<std::string, int> m_RigIndex;
	std::vector<std::pair<std::string, std::string> > m_RigFiles;   // [rig] 이름 · .anim 경로
	std::vector<std::string> m_ClipNames;

	// 캐릭터 파트 표
	std::vector<std::string> m_GenderHeads;
	std::vector<HairInfo> m_Hair;
	std::vector<KeyedMesh> m_Beard;
	std::vector<HeadwearInfo> m_Headwear;
	std::vector<OutfitInfo> m_Outfits;
	std::vector<KeyedMesh> m_Back;
	std::vector<KeyedMesh> m_Props;

	std::vector<PaletteColor> m_Palettes[static_cast<int>(PaletteKind::Count)];

	std::vector<NpcLook> m_Looks;
	std::unordered_map<std::string, int> m_LookIndex;
	std::vector<MobInfo> m_Mobs;

	// 환경
	std::vector<HouseEntry> m_Houses;
	std::string m_Door;
	std::string m_DoorBroken;
	std::vector<BellPart> m_Bell;
	std::vector<std::string> m_BellNames;
	std::unordered_map<std::string, std::string> m_Walls;
	std::unordered_map<int, TreeEntry> m_Trees;
	std::unordered_map<int, std::string> m_Tiles;
	std::vector<std::string> m_WoodsFill;
	std::unordered_map<int, std::string> m_WorldProps;
	std::unordered_map<int, std::string> m_Decor;
	std::unordered_map<std::string, std::string> m_Items;
};

// ── 포즈 (§8) ────────────────────────────────────────────────────

// 클립의 시각 t(초)에서 뼈마다 (q, t). 반복 클립은 t를 감고, 아니면 [0, 길이]로 자른다.
void SamplePose(const Clip& clip, int boneCount, float time, std::vector<BoneKey>& out);

// 두 포즈를 섞는다. w = 0이면 a, 1이면 b. 쿼터니언 부호가 반대면 뒤집어 짧은 쪽으로.
void BlendPose(const std::vector<BoneKey>& a, const std::vector<BoneKey>& b, float w,
               std::vector<BoneKey>& out);

// 액터 변환 = T(위치) · Ry(yaw) · S(배율). 위치는 모델 공간(x = 픽셀 x / 32, z = 픽셀 y / 32).
Mat4 ActorMatrix(const Vec3& position, float yawRadians, float scale);

// 게임 방향 벡터(타일 좌표의 dx, dy — dy는 화면 아래로 커진다) → yaw
float YawFromDirection(float dx, float dy);

// 뼈마다 월드 행렬. 부모가 언제나 앞 번호라 한 번 돌면 끝난다.
void ComputeWorld(const Rig& rig, const std::vector<BoneKey>& pose, const Mat4& actor,
                  std::vector<Mat4>& world);

// 파트를 그릴 행렬. 보통 파트는 월드[뼈] · T(−관절), 손에 드는 것은 월드[손 뼈].
// 뼈가 없는 파트(환경)는 actor 그대로.
Mat4 PartMatrix(const Rig* rig, const std::vector<Mat4>& world, const DrawPart& part, const Mat4& actor);

//
// 클립 재생 규칙(§8.4 ~ §8.7).
//
// 액터마다 하나씩 들고, 매 프레임 Update로 시간을 흘리고 Evaluate로 포즈를 꺼낸다.
//
//   Locomote(속도)   서 있기 · 걷기 · 뛰기를 고르고 재생 빠르기를 맞춘다(발이 미끄러지지 않게).
//                    걷기 ↔ 뛰기는 정규화 시각을 이어 받아 발이 엇갈리지 않는다
//   StartTurn(각도)  서서 크게 방향을 바꿀 때. 45° 미만이면 클립 없이(false) — 액터가 직접 돈다.
//                    끝나면 TakeTurnYaw()가 그 각도를 한 번 돌려준다 → 액터 yaw에 더한다
//   Jump()           점프. 높이는 Root t.y에 있다. SetJumpFromClip(false)면 Root t를 0으로 비우고
//                    JumpHeight()로 높이만 알려 준다(게임이 물리로 다룰 때)
//   Play(클립)       그 밖의 클립을 직접
//
// 클립을 바꿀 때마다 0.15초 섞는다. 섞는 동안 두 클립 모두 시간이 흐른다.
// 돌기가 끝나 넘어갈 때는 나가는 포즈의 Root 회전을 단위로 되돌린 뒤 섞는다
// (액터 yaw에 이미 각도를 더했으므로, 안 그러면 두 번 돈다).
//
class Animator
{
public:
	static constexpr float kBlendSeconds = 0.15f;

	void SetRig(const Rig* rig);
	const Rig* GetRig() const { return m_Rig; }

	void Play(int clip, float blendSeconds = kBlendSeconds);
	void Play(const std::string& clip, float blendSeconds = kBlendSeconds);

	// 실제 이동 속도(타일/초)와 액터 배율. 0이면 서 있기. deltaSeconds는 재생 빠르기를 부드럽게 따라가게 하는 데 쓴다.
	//
	// 게임의 걸음은 모델의 걸음보다 훨씬 빠르다(플레이어는 초당 6타일, 뛰기 클립은 1.7타일).
	// 속도에 맞춰 재생을 끝없이 빠르게 하면 팔다리가 난장판이 되므로, 걸음의 박자는 사람이 낼 수 있는
	// 범위(걷기 0.65~1.3배, 뛰기 0.8~1.25배)에 가두고 모자란 속도는 발이 미끄러지는 대로 둔다.
	void Locomote(float tilesPerSecond, float scale, float deltaSeconds = 0.0f);
	bool StartTurn(float deltaYawDegrees);
	void Jump();

	void Update(float deltaSeconds);

	// 돌기가 막 끝났으면 그 각도(도). 한 번 꺼내면 0이 된다.
	float TakeTurnYaw();
	bool IsTurning() const;
	bool IsJumping() const;

	void SetJumpFromClip(bool fromClip) { m_JumpFromClip = fromClip; }
	float JumpHeight() const;     // 지금 포즈의 Root t.y (모델 공간)

	int CurrentClip() const { return m_Current.clip; }
	float CurrentTime() const { return m_Current.time; }
	float Rate() const { return m_Current.rate; }

	void Evaluate(std::vector<BoneKey>& out) const;

private:
	struct Track
	{
		int clip = -1;
		float time = 0.0f;
		float rate = 1.0f;
		bool resetRootRotation = false;   // 돌기를 끝내고 나가는 포즈
	};

	void StartClip(int clip, float time, float rate, float blendSeconds);
	void SampleTrack(const Track& track, std::vector<BoneKey>& out) const;
	bool Finished(const Track& track) const;
	void ResolveClips();

	const Rig* m_Rig = nullptr;
	Track m_Current;
	Track m_Previous;
	float m_Blend = 1.0f;          // 0 → 1. 1이면 m_Current만
	float m_BlendSeconds = kBlendSeconds;

	// 걷기 · 뛰기 · 돌기 · 점프가 끝나면 돌아갈 곳
	int m_Locomotion = -1;         // 지금 고른 서 있기 · 걷기 · 뛰기
	float m_LocomotionRate = 1.0f;
	float m_GaitRate = 1.0f;       // 걷기 · 뛰기의 재생 빠르기를 부드럽게 따라가는 값
	float m_PendingTurnYaw = 0.0f;
	bool m_JumpFromClip = true;

	int m_Idle = -1, m_Walk = -1, m_Run = -1, m_Jump = -1;
	int m_TurnL90 = -1, m_TurnR90 = -1, m_Turn180 = -1;

	mutable std::vector<BoneKey> m_ScratchA;
	mutable std::vector<BoneKey> m_ScratchB;
};

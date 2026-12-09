#pragma once

#include <deque>
#include <set>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Actor.h"
#include "Combat.h"
#include "ExploredMap.h"
#include "Interior.h"
#include "Items.h"
#include "LightGrid.h"
#include "ModelData.h"
#include "ModelRenderer.h"
#include "Perks.h"
#include "Professions.h"
#include "Regions.h"
#include "SceneGraph.h"
#include "World.h"

class Renderer;
class Input;
class PlayerActor;
class CompanionActor;
class EnemyActor;
class VillagerActor;
struct Color;

//
// 게임 한 판.
//
// 화면에 놓이는 것은 전부 액터이고, 액터의 순서는 SceneGraph가 맡는다.
// Game이 직접 그리는 것은 화면에 붙는 것들뿐이다 — 체력, 대화창, 지도, 가방.
//
// Game이 맡는 것은 세계를 굴리는 일이다.
//
//   · 세계의 자료 : World(지형) · Regions(구역) · LightGrid(빛) · ExploredMap(기억)
//   · 액터 관리   : 청크가 가까워지면 지형 액터를 놓고, 멀어지면 치운다
//   · 흐름        : 대화, 종 울리기, 적을 내보내는 일, 쓰러졌다 일어서는 일
//   · 질문 받기   : 액터들이 "여기 밝은가, 막혔는가, 누가 있는가"를 물어 온다
//
// 월드 좌표는 상한이 없고 음수도 유효하다. y축은 아래로 증가한다.
//
class Game
{
public:
	void Initialize(int windowWidth, int windowHeight, unsigned int seed);
	void Update(float deltaSeconds, const Input& input);
	void Render(Renderer* renderer);

	// 후처리가 끝난 화면 위에 그린다. 비네트에 가려지거나 번지지 않게.
	void RenderHud(Renderer* renderer);

	// ── 모니터링 ──
	// 지금 이 순간의 상태를 JSON 한 덩어리로 만든다. 브라우저가 받아 간다.
	std::string BuildStatusJson(float fps) const;

	// ── 진단 ──
	size_t LitChunks() const { return m_Light.LiveChunks(); }
	size_t MapChunks() const { return m_World.CachedChunks(); }
	size_t ActorCount() const { return m_Scene.ActorCount(); }
	size_t EnemyCount() const { return m_Enemies.size(); }
	int Level() const;
	float Health() const;
	float Oil() const;
	int RungRegions() const { return m_Regions.RungRegionCount(); }
	bool HasCompanion() const { return m_Companion != NULL; }

	// ── 되찾은 사람들이 주는 것 ──
	// 액터들이 능력치를 셀 때 이 값을 얹는다.
	const Perks::Modifiers& Mods() const { return m_Perks.Mods(); }
	const Perks::Set& GetPerks() const { return m_Perks; }
	float CompanionDarkness() const;
	bool IsTalking() const { return m_Dialogue.active; }
	float RingProgress() const { return m_RingProgress; }

	// 어둠 위의 연무. 켜고 끄며 차이를 볼 수 있게 한다.
	void ToggleMist() { m_ShowMist = !m_ShowMist; }
	bool IsMistVisible() const { return m_ShowMist; }

	// 열린 창(큰 지도 · 가방 · 거래)을 하나 닫는다. 닫은 것이 있으면 true — ESC가 쓴다.
	bool CloseOverlay();

	// 고용한 모험가들(마을 사람 번호). 줄 선 차례대로다.
	const std::vector<int>& Party() const { return m_Party; }

	// 개발용 캡처(--shot-house): 사람이 사는 가까운 집에 플레이어를 들여보낸다.
	// night이면 밤으로 돌리고 그 집 사람을 침대 앞에 재운다
	void DebugEnterHouse(bool night);
	// 개발용 캡처(--shot-search · --shot-sleeper): 둘째 마을의 단서가 남은 집(쓰러진 사람이나 벽 글씨가
	// 있으면 그 집) / 굳은 사람이 있는 집에 들어가 그 앞에 선다
	void DebugSearchHouse(bool sleeper);

	// 3D 모델 · 리그 · 애니메이션(./Models)과 그리는 쪽
	const ModelLibrary& Models() const { return m_Models; }
	ModelRenderer& ModelDrawer() { return m_ModelRenderer; }
	// V — 3D 모델과 예전의 2D 그림을 오간다
	void ToggleModels();
	bool IsModelsOn() const { return m_ModelRenderer.Enabled(); }

	// ═══ 액터들이 세계에 묻는 것 ═══════════════════════════════════
	const World& GetWorld() const { return m_World; }
	Regions& GetRegions() { return m_Regions; }
	const Regions& GetRegions() const { return m_Regions; }
	const LightGrid& GetLight() const { return m_Light; }

	float PlayerX() const { return m_PlayerX; }
	float PlayerY() const { return m_PlayerY; }

	// 지형
	bool IsBlockedAtWorld(float worldX, float worldY) const;
	bool IsBodyBlocked(float worldX, float worldY, float halfSize) const;
	// 축을 나눠 옮긴다. 벽에 부딪히면 미끄러지고, 원하면 종소리가 닿는 곳을 피한다.
	bool MoveBody(float& x, float& y, float dx, float dy, float radius, bool avoidBeacons) const;

	// ── 집 안(Interior.h) ──
	// 집 안은 바깥과 떨어진 곳이다. 문으로 들어서면 "방 띠"(월드 y가 아주 큰 곳)에 놓인 그 집의 방으로
	// 옮겨 간다. 방은 바깥에서 보는 집보다 넓다(가로 2w+2 · 세로 2d+2칸). 바깥의 집 칸은 통째로 막혀 있다.
	// 방 띠의 좌표로 지형(World)을 묻지 않는다 — 세계 쪽 일(구역 · 마을 · 지도 · 적이 나오는 곳)은
	// ToOutside로 문 밖 자리로 바꿔 묻는다.
	static bool InPocketBand(float worldY);
	const World::House* HouseAtWorld(float worldX, float worldY) const;   // 이 자리가 어느 집의 방 안인가
	bool IsIndoors(float worldX, float worldY) const { return InPocketBand(worldY); }
	const World::House* PlayerHouse() const { return m_PlayerInside ? &m_PlayerHouse : NULL; }
	bool IsPlayerIn(const World::House& house) const;
	// 방의 가운데(월드 px). Interior의 방 좌표(타일, 가운데가 0)에 tile을 곱해 더하면 월드 자리다
	void RoomCenter(const World::House& house, float& worldX, float& worldY) const;
	// 문 밖(바깥 집 앞) · 문 안(방의 앞벽 바로 안쪽)
	void DoorOutside(const World::House& house, float& worldX, float& worldY) const;
	void DoorInside(const World::House& house, float& worldX, float& worldY) const;
	// 방 띠의 자리면 그 집 문 밖으로 바꾸고 true. 바깥 자리는 그대로 두고 false
	bool ToOutside(float& worldX, float& worldY) const;
	// 플레이어가 세계의 어디쯤 있는가. 집 안이면 그 집 문 밖이다
	float AnchorX() const { return m_AnchorX; }
	float AnchorY() const { return m_AnchorY; }
	// 무너진 집인가. 마을 사람들이 고친 폐가는 더 이상 무너진 집이 아니다
	bool IsRuined(const World::House& house) const;
	RoomStyle StyleOf(const World::House& house) const;
	// 가구 배치. 수색 판의 단서(쓰러진 사람 · 벽 글씨)도 여기 든다
	const std::vector<FurnitureSpot>& InteriorOf(const World::House& house) const;
	// 방 안의 밝기(0~1). 사람 사는 집은 화덕과 창으로 밝고, 빈집은 등불을 비춰야 보인다
	float RoomLight(const World::House& house) const;
	// 집 key로 드나드는 자리: [0] 문 밖 · [1] 문 안 · [2] 쉬는 자리(침대 앞). 모르는 집이면 false
	bool HouseEntry(long long key, std::vector<std::pair<float, float> >& inward) const;
	// 그 집에 사는 사람(없으면 NULL)
	const VillagerActor* HouseOwner(long long key) const;
	// 마을 사람을 제 집 문 앞까지 걷게 한다 / 문 앞에 닿았으면 방 안 침대 앞으로 들인다 /
	// 방에서 문 밖으로 내보내 집 앞까지 걷게 한다. 집이 없으면(또는 문 앞이 아니면) false
	bool SendIndoors(VillagerActor* villager);
	bool StepIndoors(VillagerActor* villager);
	bool SendOutdoors(VillagerActor* villager);
	// 방 띠에 있는 사람을 그 집 문 밖에 세운다. 길을 따라 바깥으로 가야 하는데 아직 방 안일 때 쓴다
	bool StepOutside(float& worldX, float& worldY) const { return ToOutside(worldX, worldY); }

	// ── 1막 수색(Search.cpp) ──
	// 종을 울리지 않은 마을의 집은 비어 있다. 대개 아무것도 없고, 몇 집에는 쓸 만한 것이,
	// 몇 집에는 굳은 사람이 있는 집을 좁혀 주는 단서가, 한두 집에는 숨어 있던 어둠이 있다.
	// 굳은 사람은 그 마을의 집 한 채 안에 있다.
	bool SleeperPosition(const Regions::Region& region, float& worldX, float& worldY) const;
	// 지도에 굳은 사람을 표시할 자리(문 밖). 아직 모르면 false
	bool SleeperMapPoint(const Regions::Region& region, float& worldX, float& worldY) const;
	// 이 집의 이 가구를 이미 뒤졌는가
	bool IsSearched(const World::House& house, int spotIndex) const;
	// 그 폐가를 아직 고치는 중이면 일할 자리(앞벽 앞 어딘가)를 주고 true
	bool RepairSpot(int village, long long houseKey, float& worldX, float& worldY);

	// ── 하루 ──
	// 세계는 플레이어가 가만히 있어도 흘러간다. 하루는 6분이고 밤에는 사람들이 집에 들어가 잔다.
	static constexpr float kDaySeconds = 360.0f;
	float DayPhase() const;     // 0~1. 0이 새벽, 0.5가 한낮
	bool IsNight() const;
	int Day() const;            // 1일째부터

	// ── 이웃 사이 ──
	// 마을 사람끼리 얼마나 가까운가(0~100). 수다를 떨면 오르고 도둑맞으면 내려간다.
	int Bond(int a, int b) const;
	void AddBond(int a, int b, int amount);
	// a가 b에게 말을 걸었다. 둘이 잠시 서서 이야기하고, 가까우면 선물을 건넨다
	void Converse(VillagerActor* a, VillagerActor* b);
	// 고치는 중인 폐가에서 하루치 일을 했다
	void AddRepairWork(int village, long long houseKey, float amount);

	// 빛
	float BeaconBrightness(float worldX, float worldY) const;
	float TotalBrightness(float worldX, float worldY) const;
	float StructureShade(float worldX, float worldY) const;
	float GlowAt(float worldX, float worldY) const;

	// 흐름
	float PowerAt(float worldX, float worldY) const;
	bool IsRingingAt(int regionX, int regionY) const;
	bool IsTalkingWith(int regionX, int regionY) const;
	bool IsRespawning() const { return m_PendingRespawn; }
	void RequestRespawn();
	void NotifyWardenDefeated(int regionX, int regionY);

	// 적 명부. 자동 조준과 서로 밀어내기가 이 목록을 본다.
	void RegisterEnemy(EnemyActor* enemy);
	void UnregisterEnemy(EnemyActor* enemy);
	const std::vector<EnemyActor*>& Enemies() const { return m_Enemies; }
	EnemyActor* FindEnemy(int id) const;
	int NextEnemyId() { return m_NextEnemyId++; }

	// 마을 사람도 과녁이 된다. 적과 목록을 나눠 두는 것은,
	// 자동 조준이 적을 먼저 보고 사람은 적이 없을 때만 보게 하기 위해서다.
	void RegisterVillager(VillagerActor* villager);
	void UnregisterVillager(VillagerActor* villager);
	const std::vector<VillagerActor*>& Villagers() const { return m_Villagers; }

	// 이 둘레의 마을 사람들이 함께 원한을 품는다. 누가 한 사람을 때리면 부른다.
	void RallyVillagers(float worldX, float worldY, float radius, float seconds);

	// ── 마을의 살림(Trade.cpp) ──
	// 마을 사람은 번호로 서로를 부른다. 포인터를 들고 있으면 상대가 사라졌을 때 위험하다.
	int NextVillagerId() { return m_NextVillagerId++; }
	VillagerActor* FindVillager(int id) const;
	VillagerActor* FindProfession(Profession profession, int village) const;
	VillagerActor* RichestVillagerNear(float worldX, float worldY, float radius, int excludeId, int village) const;
	bool GuardNear(float worldX, float worldY, float radius) const;
	void RallyGuards(float worldX, float worldY, float radius, int thiefId, float seconds);
	void EndQuarrelsAbout(int villagerId);

	// owner의 집 둘레에 index번째 장식을 놓는다
	void PlaceDecoration(VillagerActor* owner, int index);

	bool IsTrading() const { return m_Trade.active; }

	// ── 마을들의 삶(Villages.cpp) ──
	// 사람이 사는 마을은 첫 마을과 종을 울린 마을이다. 마을마다 주민 스무 명이
	// 저마다의 집에 살고, 이웃 마을과 편지로 소식을 주고받으며, 소식을 듣고
	// 마음이 움직이면 호위를 사서 이사를 간다.
	bool IsPopulated(int village) const;
	int VillageOf(float worldX, float worldY) const;          // 숲이면 -1
	void VillageCenter(int village, float& worldX, float& worldY) const;
	void NoteTheft(int village);                               // 도둑질은 마을의 소문이 된다

	float RandomRange(float low, float high);
	bool Roll(int percent);

	void SpawnFloatingText(float worldX, float worldY, const std::string& label, int number,
	                       const float color[3], float size);

	// 떠오르는 글자는 후처리 뒤에 그려야 또렷하므로 Game이 대신 그린다.
	void DrawFloatingText(const DrawContext& context, const FloatingText& text,
	                      float worldX, float worldY) const;

private:
	struct DialoguePage
	{
		std::string speaker;
		std::string text;       // '\n'으로 줄을 나눈다
		bool fromPlayer;
	};

	struct DialogueState
	{
		bool active = false;
		int regionX = 0;
		int regionY = 0;
		std::vector<DialoguePage> pages;
		size_t page = 0;
		float revealed = 0.0f;  // 이번 페이지에서 적힌 글자 수
	};

	// 이미 종을 울린 종탑이 주변을 밝히는 범위
	struct Beacon
	{
		float x;
		float y;
	};

	// ── 첫 마을 ──
	// 처음부터 밝고 적이 오지 않는 곳. 되찾아 온 사람들이 여기 자리를 잡는다.
	static const int kHomeRegionX = 0;
	static const int kHomeRegionY = 0;
	static const int kHomeRegionVillage = 0;   // 첫 마을은 길의 0번째 마을
	void SettleHomeVillage();
	// village번째 마을의 빈집을 하나 얻어 그 문 앞에 마을 사람을 놓는다.
	VillagerActor* SpawnVillager(int village, Profession profession, int perkIndex, unsigned int look,
	                             Calling calling = Calling::None);

	// ── 마을들의 삶(Villages.cpp) ──
	struct Rumor
	{
		int about;              // 어느 마을 소식인가
		float prosperity;       // 그 마을이 넉넉한가
		float danger;           // 그 마을이 위험한가
		int thefts;             // 도둑이 들끓는가
	};

	struct VillageLife
	{
		bool populated = false;
		int residents = 0;
		float prosperity = 0.0f;     // 한 사람 몫의 돈 + 장식
		float danger = 0.0f;         // 뒤쪽 마을일수록, 도둑과 다친 사람이 많을수록
		float thefts = 0.0f;         // 최근 도둑질(시간이 지나며 잊힌다)
		float mailTimer = 60.0f;     // 다음 편지를 쓰기까지
		bool mailTo[2] = { false, false };   // [0] 앞 마을로, [1] 다음 마을로 부칠 편지
		std::vector<Rumor> rumors;   // 이웃 마을에서 온 소식

		// 마을 살림. 넉넉한 사람이 조금씩 내고, 모이면 폐가를 고친다
		int fund = 0;
		int repairs = 0;             // 지금까지 고친 집
		long long repairHouse = -1;  // 고치는 중인 폐가(-1이면 없다)
		float repairWork = 0.0f;     // 쌓인 일(kRepairWork가 되면 다 고쳤다)
		float settlerTimer = 90.0f;  // 빈집이 있고 살 만하면 새 식구가 숲길을 건너온다
	};

	// 숲길을 건너는 일행
	struct Trip
	{
		int id = 0;
		int from = 0;
		int to = 0;
		std::vector<int> passengers;   // 이사 가는 사람, 편지를 든 전령
		std::vector<int> escorts;      // 기사 · 모험가 · 사냥꾼
		std::vector<long long> houses; // 이사 가는 사람마다 맡아 둔 새 집(passengers와 같은 순서)
		bool mail = false;             // 편지를 들고 가는가
		bool returning = false;        // 호위가 제 마을로 돌아가는 길인가
		int phase = 0;                 // 0 모이는 중, 1 숲길을 건너는 중
		float timer = 0.0f;
		float ambush = 12.0f;          // 화면 밖에서 습격을 굴리기까지
		std::vector<std::pair<float, float> > path;
	};

	void PopulateVillage(int village);
	bool ClaimHouse(int village, Profession profession, float& doorX, float& doorY, long long& key);
	void ReleaseHouse(long long key);
	void DoorOf(long long key, float& doorX, float& doorY) const;
	void UpdateVillages(float deltaSeconds);
	void UpdateVillageLife(int village, VillageLife& life);
	void SpreadNews(int toVillage, int aboutVillage);
	void FormTrips();
	void UpdateTrips(float deltaSeconds);
	void FinishTrip(Trip& trip);
	bool GatePoint(int village, int toward, float& worldX, float& worldY) const;
	bool FindPath(float fromX, float fromY, float toX, float toY,
	              std::vector<std::pair<float, float> >& out) const;
	void SendHome(VillagerActor* villager, float fromX, float fromY);
	void UpdateRepairs(int village, VillageLife& life);
	void ArriveSettler(int village, VillageLife& life);
	void UpdateIndoors();                       // 플레이어가 어느 집 안에 있는가
	void UpdateDoors(const Input& input, float deltaSeconds);   // 문 앞에서 위로 걸으면 들어가고, 문 자리로 내려서면 나온다
	void EnterHouse(const World::House& house);
	void LeaveHouse();
	void PlaceFollowers(float worldX, float worldY, float spreadY);   // 동행자 · 파티를 함께 옮긴다
	float PocketLight(float worldX, float worldY) const;      // 방 띠의 바탕 밝기
	void DrawClock(Renderer* renderer);
	static long long BondKey(int a, int b);
	void DeliverPlayerLetter(VillagerActor* receiver);
	int NearestPopulatedVillage() const;

	// ── 1막 수색(Search.cpp) ──
	enum class HouseRole : unsigned char { Empty, Item, Clue, Monster, Sleeper };
	enum class ClueCarrier : unsigned char { Diary, Remains, Scratches };
	struct SearchPlan
	{
		bool built = false;
		long long sleeperHouse = -1;
		World::House sleeper = {};                      // 굳은 사람이 있는 집
		bool hasSleeper = false;
		std::unordered_map<long long, HouseRole> roles;
		std::unordered_map<long long, int> clueOf;      // 단서가 있는 집 → 몇 번째 단서인가
		std::vector<ClueCarrier> carriers;              // 단서마다 무엇에 남아 있는가
		std::vector<std::string> titles;                // 단서마다 쪽지의 제목
		std::vector<std::string> clues;                 // 단서마다 적힌 말
		std::vector<std::string> summaries;             // 단서 기록에 남는 한 줄
		std::vector<bool> found;
		bool sleeperFound = false;
	};
	struct SearchState
	{
		long long house = -1;
		int spot = -1;
		float progress = 0.0f;     // 0~1. Space를 누르고 있는 동안 찬다
		bool armed = false;        // 이 가구 앞에서 새로 눌렀는가
	};
	struct NoteState
	{
		bool open = false;
		std::string title;
		std::string text;          // '\n'으로 줄을 나눈다
		float age = 0.0f;
	};
	SearchPlan& PlanFor(int regionX, int regionY) const;
	SearchPlan* PlanOfHouse(const World::House& house) const;
	HouseRole RoleOf(const World::House& house) const;
	void BuildPlan(int regionX, int regionY, SearchPlan& plan) const;
	int NearestSpot(bool& readable) const;          // 플레이어가 손 닿는 가구(없으면 -1)
	void UpdateSearch(float deltaSeconds, const Input& input, bool pressed);
	void FinishSearch(const World::House& house, int spotIndex);
	void ReadClue(const World::House& house, int clueIndex);
	void OnEnterHouse(const World::House& house);
	void UpdateAmbush(float deltaSeconds);
	void DrawSearchPrompt(Renderer* renderer);
	void DrawNote(Renderer* renderer);
	void DrawClueLog(Renderer* renderer);
	unsigned int HouseHash(const World::House& house, unsigned int salt) const;

	// ── 파티(Party.cpp) ──
	// 모험가를 다음 마을까지 고용한다. 그 사람이 하는 대답을 돌려준다.
	std::string HireAdventurer(VillagerActor* adventurer);
	void UpdateParty();
	// 계약이 끝났다. arrived면 데려다준 마을에 자리가 있으면 거기 머문다. 아니면 집으로 간다.
	void EndContract(VillagerActor* member, bool arrived);
	void PlaceParty(float worldX, float worldY);   // 쓰러졌다 일어선 자리로 함께 옮긴다
	void DrawPartyHud(Renderer* renderer);

	// ── 파티 창(PartyUI.cpp) — P ──
	void OpenPartyScreen(const Input& input);
	void UpdatePartyScreen(const Input& input);
	void DrawPartyScreen(Renderer* renderer);

	// ── 가방 · 단축칸(InventoryUI.cpp) ──
	bool UseItem(ItemKind kind);
	void UseHotkeys();
	void UpdateInventory();
	void DrawHotbar(Renderer* renderer);
	void DrawInventory(Renderer* renderer);
	void DrawItemNote(Renderer* renderer);
	void NoteItem(const std::string& text);
	int BagSlotAt(float x, float y) const;
	int HotbarSlotAt(float x, float y) const;
	int PartyButtonAt(float x, float y) const;

	// ── 지도(MapView.cpp) ──
	// 밝혀 본 칸을 기억하고 지도 그림에 칠한다.
	void MarkSeen(int tileX, int tileY);
	void PaintMapTile(int tileX, int tileY);
	// 종이 울려 종지기가 있는 마을은 지도에 통째로 밝힌다.
	void RevealVillage(int village);
	// 구역마다 한 장인 지도 그림을 화면에 깐다. scale은 월드 1px이 화면 몇 px인가.
	void DrawMapSheets(Renderer* renderer, float worldCenterX, float worldCenterY, float scale,
	                   float screenCenterX, float screenCenterY, float halfWidth, float halfHeight);
	void UpdateBigMap();
	// 지도에 찍을 자리. 집 안에 있는 것은 그 집 문 앞에 찍는다
	std::pair<float, float> OnMap(float worldX, float worldY) const { ToOutside(worldX, worldY); return std::make_pair(worldX, worldY); }
	void DrawBigMap(Renderer* renderer);

	// ── 입력 ──
	// 매 프레임 처음에 한 번, 이번 프레임에 새로 눌린 키와 단추를 잰다.
	void TrackInput(const Input& input);
	bool KeyPressed(unsigned char key) const { return m_KeyEdge[key]; }

	// ── 거래(Trade.cpp) ──
	VillagerActor* FindTalkableVillager() const;
	bool TryStartTrade();
	void UpdateTrade(const Input& input);
	void Buy(VillagerActor* seller, int option);
	void TellNextVillage(VillagerActor* informant);
	void DrawTrade(Renderer* renderer);
	std::string Greeting(const VillagerActor* villager) const;
	bool IsHomeRegion(int regionX, int regionY) const
	{
		return regionX == kHomeRegionX && regionY == kHomeRegionY;
	}

	// ── 액터 놓고 치우기 ──
	void StreamActors();
	void LoadChunk(int chunkX, int chunkY);
	void UnloadKey(long long key);
	void LoadRegion(int regionX, int regionY);

	// ── 세계 ──
	void BuildLights();
	void RecordExplored();
	void RefreshNearbyRegions();

	// ── 흐름 ──
	void HandleInteraction(float deltaSeconds, const Input& input);
	void UpdateRinging(float deltaSeconds, bool holding);
	void UpdateSpawning(float deltaSeconds);
	void SpawnWardens();
	void SpawnEnemies(float deltaSeconds);
	void SpawnOutskirts(float deltaSeconds);
	void RespawnPlayer();

	// ── 대화 ──
	const Regions::Region* FindTalkableSleeper() const;
	bool TryStartTalk();
	void StartDialogue(const Regions::Region& region);
	void UpdateDialogue(float deltaSeconds, const Input& input);
	void FinishDialogue();

	// ── 화면에 붙는 것들 ──
	void DrawHud(Renderer* renderer);
	void DrawCombatHud(Renderer* renderer);
	void DrawStatus(Renderer* renderer);
	void DrawMist(Renderer* renderer);
	void DrawPerks(Renderer* renderer);
	void DrawDialogue(Renderer* renderer);
	void DrawPrompts(Renderer* renderer);
	void DrawPrompt(Renderer* renderer, const std::string& text, float centerX, float bottomY);
	void DrawMinimap(Renderer* renderer);
	float DrawDigits(Renderer* renderer, const std::string& text, float size,
	                 float left, float top, const Color& color);
	float MeasureDigits(Renderer* renderer, const std::string& text, float size);

	const PlayerCombat& Stats() const;

	// 화면에 붙는 것들이 월드 좌표를 얹을 때 쓴다. 액터는 DrawContext의 것을 쓴다.
	float ToRenderX(float worldX) const { return worldX - m_CameraX; }
	float ToRenderY(float worldY) const { return m_CameraY - worldY; }

	int m_WindowWidth = 0;
	int m_WindowHeight = 0;
	float m_Time = 0.0f;

	float m_CameraX = 0.0f;
	float m_CameraY = 0.0f;

	// 플레이어 액터의 자리를 베껴 둔다. 세계 쪽 코드가 매번 액터를 거치지 않도록.
	float m_PlayerX = 0.0f;
	float m_PlayerY = 0.0f;
	float m_StartX = 0.0f;           // 되찾은 종탑이 없을 때 다시 일어서는 자리
	float m_StartY = 0.0f;

	// ── 장면 ──
	SceneGraph m_Scene;
	PlayerActor* m_Player = NULL;
	CompanionActor* m_Companion = NULL;
	std::vector<EnemyActor*> m_Enemies;
	std::vector<VillagerActor*> m_Villagers;
	int m_NextEnemyId = 1;

	// 놓여 있는 청크와 구역. 키가 곧 액터의 StreamKey다.
	std::unordered_set<long long> m_LoadedChunks;
	std::unordered_set<long long> m_LoadedRegions;

	// ── 세계의 자료 ──
	World m_World;
	Regions m_Regions;
	LightGrid m_Light;
	ExploredMap m_Explored;
	std::mt19937 m_Random;

	std::vector<Beacon> m_Beacons;
	std::vector<Regions::Region> m_NearbyRegions;

	// ── 흐름 ──
	float m_RingProgress = 0.0f;
	bool m_RingAvailable = false;
	bool m_WardenBlocking = false;   // 종탑지기가 살아 있어 종을 못 울리는 중
	float m_RingTowerX = 0.0f;
	float m_RingTowerY = 0.0f;
	DialogueState m_Dialogue;

	// 마을 사람과의 거래. 열려 있는 동안 세계가 멈춘다(대화처럼).
	struct TradeState
	{
		bool active = false;
		int villagerId = -1;
		std::string reply;        // 산 뒤나 못 샀을 때 그 사람이 하는 말
		float replyTime = 0.0f;
	};
	TradeState m_Trade;

	// 마을들의 삶
	std::unordered_map<int, VillageLife> m_Lives;
	std::vector<Trip> m_Trips;
	int m_NextTripId = 1;
	std::unordered_map<long long, World::House> m_Houses;   // 누군가 사는 집(열쇠 → 집)
	float m_VillageTick = 0.0f;

	// 집 안
	std::unordered_set<long long> m_RepairedHouses;          // 고친 폐가
	mutable std::unordered_map<long long, std::vector<FurnitureSpot> > m_Interiors;   // 가구 배치(처음 볼 때 만든다)
	bool m_PlayerInside = false;
	World::House m_PlayerHouse = {};
	float m_AnchorX = 0.0f;                                   // 집 안이면 그 집 문 밖
	float m_AnchorY = 0.0f;
	float m_DoorCooldown = 0.0f;
	float m_RoomLight = 0.0f;                                 // 플레이어가 든 방의 바탕 밝기                              // 드나든 직전에는 문이 다시 당기지 않는다

	// 1막 수색
	mutable std::unordered_map<long long, SearchPlan> m_SearchPlans;   // 구역 → 수색 판(처음 물을 때 만든다)
	std::set<std::pair<long long, int> > m_SearchedSpots;    // (집, 가구 번호)
	std::unordered_set<long long> m_VisitedHouses;            // 한 번이라도 들어가 본 집
	SearchState m_Search;
	NoteState m_Note;
	long long m_AmbushHouse = -1;
	float m_AmbushTimer = 0.0f;

	// 하루와 이웃 사이
	float m_Clock = kDaySeconds * 0.3f;                   // 아침 늦게 시작한다
	std::unordered_map<long long, int> m_Bonds;           // BondKey(a, b) → 0~100

	// 플레이어가 맡은 편지
	struct LetterState
	{
		bool carrying = false;
		int from = -1;
		int to = -1;
	};
	LetterState m_Letter;
	bool m_PrevTorch = false;
	bool m_PrevHealPack = false;
	int m_NextVillagerId = 1;
	Perks::Set m_Perks;
	float m_PerkNotice = 0.0f;      // 방금 합류한 사람을 화면에 알리는 시간
	int m_PerkNoticeIndex = -1;
	bool m_PrevInteract = false;
	bool m_PrevPlaceFire = false;
	float m_SpawnTimer = 4.0f;
	float m_OutskirtTimer = 3.0f;    // 첫 마을 외곽에 어둠이 몰려오기까지
	bool m_PendingRespawn = false;
	float m_RespawnTimer = 0.0f;

	// ── 상태 창 · 연무 ──
	bool m_ShowStatus = false;           // Tab을 누르고 있는 동안
	bool m_ShowMist = true;
	unsigned int m_MistImage = 0;
	int m_MistColumns = 0;
	int m_MistRows = 0;
	std::vector<unsigned char> m_MistPixels;

	// ── 입력 ──
	bool m_KeyHeld[256] = {};
	bool m_KeyEdge[256] = {};
	float m_MouseX = 0.0f;
	float m_MouseY = 0.0f;
	bool m_MouseHeld[2] = { false, false };
	bool m_MousePressed[2] = { false, false };    // 이번 프레임에 눌렀다
	bool m_MouseReleased[2] = { false, false };   // 이번 프레임에 뗐다
	float m_WheelSeen = 0.0f;
	float m_WheelDelta = 0.0f;

	// ── 가방 · 단축칸 ──
	Inventory m_Inventory;
	bool m_InventoryOpen = false;
	struct DragState
	{
		bool active = false;
		bool fromHotbar = false;   // 단축칸에서 끌었는가(아니면 가방 칸)
		int index = -1;
		ItemKind kind = ItemKind::None;
		float startX = 0.0f;
		float startY = 0.0f;
		bool moved = false;        // 조금이라도 끌었는가. 아니면 그냥 누른 것이다
	};
	DragState m_Drag;
	int m_LastClickSlot = -1;      // 두 번 눌러 쓰기
	float m_LastClickTime = -10.0f;
	std::string m_ItemNote;        // 방금 쓴 것이나 못 쓴 까닭
	float m_ItemNoteTime = 0.0f;

	// ── 파티 ──
	std::vector<int> m_Party;

	// ── 파티 창(P) ──
	// 고른 칸은 빈자리여도 된다. 방향키는 Game이 글자 키처럼 눌린 순간을 따로
	// 받지 못하므로, 지난 프레임에 눌려 있었는지를 여기 들고 있는다.
	struct PartyScreen
	{
		bool open = false;
		int selected = 0;
		bool up = false;
		bool down = false;
		bool left = false;
		bool right = false;
	};
	PartyScreen m_PartyScreen;

	// ── 3D 모델 ──
	ModelLibrary m_Models;
	ModelRenderer m_ModelRenderer;
	bool m_ModelsStarted = false;     // GL을 쓰는 준비는 처음 그릴 때 한다(그릴 곳이 있을 때)

	// ── 지도 ──
	// 구역마다 한 장. 밝혀 본 칸만 색이 있고 나머지는 투명하다(그 뒤의 검은 바탕이 보인다).
	struct MapSheet
	{
		std::vector<unsigned char> pixels;   // RGBA, 0행이 구역의 맨 위
		unsigned int image = 0;
		bool dirty = true;
	};
	std::unordered_map<long long, MapSheet> m_MapSheets;
	float m_MapUploadAge = 0.0f;   // 칠한 것을 그림으로 올린 뒤 지난 시간

	struct BigMapState
	{
		bool open = false;
		float centerX = 0.0f;      // 화면 가운데에 오는 월드 좌표
		float centerY = 0.0f;
		float scale = 0.05f;       // 월드 1px이 화면 몇 px인가
		bool dragging = false;
		float grabX = 0.0f;
		float grabY = 0.0f;
		float grabCenterX = 0.0f;
		float grabCenterY = 0.0f;
	};
	BigMapState m_BigMap;
	std::vector<Regions::Region> m_MapRegions;
	std::vector<World::Prop> m_MapProps;
};

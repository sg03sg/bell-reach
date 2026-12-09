#include "stdafx.h"
#include "Game.h"

#include "Actors.h"
#include "Art.h"
#include "Input.h"
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace Art;

//
// 1막 — 등불을 들고 집집마다.
//
// 종을 울리지 않은 마을의 집은 비어 있다. 한 마을의 집들은 저마다 맡은 몫이 있다.
//
//   · 빈집     — 대개 아무것도 없다. 아주 가끔 동전 몇 닢
//   · 쓸 것    — 가구 하나에 기름병 · 회복약 · 횃불 · 장작이 남아 있다
//   · 단서     — 굳은 사람이 있는 집을 좁혀 주는 말. 일기장(가구를 뒤져야 나온다),
//                쓰러진 사람의 쪽지, 벽에 긁어 쓴 글씨 셋 중 하나에 남아 있다
//   · 숨은 어둠 — 처음 들어서면 구석에서 덮쳐 온다(한두 집)
//   · 굳은 사람 — 한 집. 식은 화덕 앞에 웅크리고 있다
//
// 단서는 그 집의 겉모습 하나씩을 말한다 — 종탑에서 어느 쪽인가, 지붕이 무엇인가,
// 문이 어디에 났는가, 집이 얼마나 큰가. 바깥에서 보이는 것들이라 둘셋을 모으면
// 마을의 백 채 가까운 집이 서너 채로 줄어든다.
//
// 판은 구역 좌표와 마을 집들로 정해진다. 저장할 것은 뒤진 가구와 찾은 단서뿐이다.
//

namespace
{
	const float kSearchSeconds = 0.8f;    // 가구 하나를 뒤지는 데 Space를 누르고 있는 시간
	const float kSearchReach = 22.0f;     // 가구 가장자리에서 이만큼 안이면 손이 닿는다(px)

	long long PlanKey(int regionX, int regionY)
	{
		return (static_cast<long long>(regionY) << 32) | static_cast<long long>(static_cast<unsigned int>(regionX));
	}

	unsigned int Scramble(unsigned int h)
	{
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		return h;
	}

	// 판을 짤 때 쓰는 작은 난수. 구역마다 같은 씨앗이면 같은 판이 나온다
	struct PlanRandom
	{
		unsigned int state;
		unsigned int Next() { state = Scramble(state + 0x9E3779B9u); return state; }
		int Below(int count) { return count <= 0 ? 0 : static_cast<int>(Next() % static_cast<unsigned int>(count)); }
	};

	// ── 집의 겉모습 ── 단서가 말하는 것들
	enum Trait { kTraitDirection, kTraitRoof, kTraitDoor, kTraitSize, kTraitCount };

	int TraitValue(const World::House& house, int trait, float towerX, float towerY)
	{
		const float tile = static_cast<float>(kTileSize);
		switch (trait)
		{
		case kTraitDirection:
		{
			const float dx = (house.tileX + house.width * 0.5f) * tile - towerX;
			const float dy = (house.tileY + house.depth * 0.5f) * tile - towerY;
			if (std::fabs(dx) >= std::fabs(dy))
			{
				return (dx >= 0.0f) ? 0 : 1;   // 동 · 서
			}
			return (dy < 0.0f) ? 2 : 3;        // 북 · 남(월드 y는 아래로 커진다)
		}
		case kTraitRoof:
			return house.style % 3;
		case kTraitDoor:
			return house.door + 1;             // 0 왼쪽 · 1 가운데 · 2 오른쪽
		default:
			return (house.width >= 4 ? 1 : 0) + (house.depth >= 3 ? 2 : 0);
		}
	}

	// 단서에 적히는 말("종탑 동쪽 집") · 단서 기록에 남는 짧은 말("종탑 동쪽")
	std::string TraitPhrase(int trait, int value)
	{
		static const char* const kDirections[4] = { "동", "서", "북", "남" };
		static const char* const kRoofs[3] = { "기와", "청석", "초가" };
		static const char* const kDoors[3] = { "왼쪽", "가운데", "오른쪽" };
		static const char* const kSizes[4] = { "작은 집", "옆으로 긴 집", "안으로 깊은 집", "큰 집" };
		switch (trait)
		{
		case kTraitDirection: return std::string("종탑 ") + kDirections[value & 3] + "쪽 집";
		case kTraitRoof:      return std::string(kRoofs[value % 3]) + " 지붕 집";
		case kTraitDoor:      return std::string("문이 ") + kDoors[value % 3] + "에 난 집";
		default:              return kSizes[value & 3];
		}
	}

	// 이 집에서 무엇인가 나오는 가구(뒤질 수 있는 것 가운데 하나). 없으면 -1
	int SpecialSpot(const std::vector<FurnitureSpot>& spots, unsigned int hash)
	{
		std::vector<int> searchable;
		for (size_t i = 0; i < spots.size(); ++i)
		{
			if (Interior::IsSearchable(spots[i].kind))
			{
				searchable.push_back(static_cast<int>(i));
			}
		}
		if (searchable.empty())
		{
			return -1;
		}
		return searchable[hash % searchable.size()];
	}
}

// ═══ 판 ═══════════════════════════════════════════════════════════

unsigned int Game::HouseHash(const World::House& house, unsigned int salt) const
{
	return Scramble(static_cast<unsigned int>(house.tileX) * 0x27D4EB2Du
	              ^ static_cast<unsigned int>(house.tileY) * 0x165667B1u
	              ^ (salt + 1u) * 0x9E3779B9u);
}

Game::SearchPlan& Game::PlanFor(int regionX, int regionY) const
{
	SearchPlan& plan = m_SearchPlans[PlanKey(regionX, regionY)];
	if (!plan.built)
	{
		plan.built = true;
		BuildPlan(regionX, regionY, plan);
	}
	return plan;
}

Game::SearchPlan* Game::PlanOfHouse(const World::House& house) const
{
	const int regionX = Regions::RegionOfTile(house.tileX);
	const int regionY = Regions::RegionOfTile(house.tileY);
	if (m_Regions.VillageIndex(regionX, regionY) < 0)
	{
		return NULL;   // 숲속 외딴집 — 판이 없다
	}
	return &PlanFor(regionX, regionY);
}

Game::HouseRole Game::RoleOf(const World::House& house) const
{
	const SearchPlan* plan = PlanOfHouse(house);
	if (plan == NULL)
	{
		return HouseRole::Empty;
	}
	auto found = plan->roles.find(World::HouseKey(house));
	return (found == plan->roles.end()) ? HouseRole::Empty : found->second;
}

void Game::BuildPlan(int regionX, int regionY, SearchPlan& plan) const
{
	const Regions::Region region = m_Regions.At(regionX, regionY);
	if (region.village < 0)
	{
		return;
	}

	// 울타리 안의 집들
	const int span = Regions::RegionTileSpan();
	std::vector<World::House> houses;
	std::vector<World::Tree> trees;
	m_World.CollectStructures(regionX * span + World::kWallLow + 1, regionY * span + World::kWallLow + 1,
	                          regionX * span + World::kWallHigh - 1, regionY * span + World::kWallHigh - 1,
	                          houses, trees);
	if (houses.empty())
	{
		return;
	}

	// 종탑에서 가까운 차례로
	const float towerX = TileToWorld(region.towerTileX);
	const float towerY = TileToWorld(region.towerTileY);
	const float tile = static_cast<float>(kTileSize);
	auto distance = [&](const World::House& house)
	{
		return Distance((house.tileX + house.width * 0.5f) * tile, (house.tileY + house.depth * 0.5f) * tile, towerX, towerY);
	};
	std::sort(houses.begin(), houses.end(), [&](const World::House& a, const World::House& b)
	{
		return distance(a) < distance(b);
	});

	const int count = static_cast<int>(houses.size());
	PlanRandom random = { region.personSeed * 0x2545F491u + 0x6A09E667u };
	std::vector<bool> taken(houses.size(), false);
	auto take = [&](int index, HouseRole role)
	{
		taken[index] = true;
		plan.roles[World::HouseKey(houses[index])] = role;
	};
	// [first, last) 가운데 아직 몫이 없는 집 하나. 없으면 -1
	auto pick = [&](int first, int last)
	{
		first = std::max(0, std::min(first, count));
		last = std::max(first, std::min(last, count));
		std::vector<int> free;
		for (int i = first; i < last; ++i)
		{
			if (!taken[i])
			{
				free.push_back(i);
			}
		}
		return free.empty() ? -1 : free[random.Below(static_cast<int>(free.size()))];
	};

	// 첫 마을은 이미 되찾은 곳이다. 빈집 몇 채에 쓸 것만 남아 있다
	const bool searching = (region.village > 0);

	if (searching)
	{
		// 굳은 사람 — 종탑 바로 둘레는 피한다(처음 들어간 집에서 끝나지 않게)
		int sleeper = pick(std::min(count - 1, std::max(4, count / 3)), count);
		if (sleeper < 0)
		{
			sleeper = pick(0, count);
		}
		take(sleeper, HouseRole::Sleeper);
		plan.sleeperHouse = World::HouseKey(houses[sleeper]);
		plan.sleeper = houses[sleeper];
		plan.hasSleeper = true;

		// 단서 — 종탑 둘레의 집들에. 처음 몇 집을 뒤지다 보면 하나는 만난다.
		// 단서마다 굳은 사람 집의 겉모습 하나. 남은 후보를 가장 많이 줄이는 것부터 고른다
		std::vector<int> candidates;
		for (int i = 0; i < count; ++i)
		{
			candidates.push_back(i);
		}
		bool used[kTraitCount] = { false, false, false, false };
		const int clueCount = std::min(3, count - 1);
		for (int c = 0; c < clueCount; ++c)
		{
			const int at = pick(0, std::min(count, 14));
			if (at < 0)
			{
				break;
			}
			int bestTrait = -1;
			size_t bestLeft = 0;
			for (int trait = 0; trait < kTraitCount; ++trait)
			{
				if (used[trait])
				{
					continue;
				}
				const int value = TraitValue(houses[sleeper], trait, towerX, towerY);
				size_t left = 0;
				for (int i : candidates)
				{
					left += (TraitValue(houses[i], trait, towerX, towerY) == value) ? 1u : 0u;
				}
				// 같으면 뽑기로 — 마을마다 단서의 결이 달라지게
				if (bestTrait < 0 || left < bestLeft || (left == bestLeft && random.Below(2) == 0))
				{
					bestTrait = trait;
					bestLeft = left;
				}
			}
			if (bestTrait < 0)
			{
				break;
			}
			used[bestTrait] = true;
			const int value = TraitValue(houses[sleeper], bestTrait, towerX, towerY);
			std::vector<int> narrowed;
			for (int i : candidates)
			{
				if (TraitValue(houses[i], bestTrait, towerX, towerY) == value)
				{
					narrowed.push_back(i);
				}
			}
			candidates.swap(narrowed);

			take(at, HouseRole::Clue);
			const ClueCarrier carrier = static_cast<ClueCarrier>((c + random.Below(3)) % 3);
			const std::string phrase = TraitPhrase(bestTrait, value);
			std::string title;
			std::string text;
			switch (carrier)
			{
			case ClueCarrier::Diary:
				title = "누군가의 일기";
				text = "불씨를 지키겠다던 이웃이 있었다.\n" + phrase + "에 남겠다고 했다.\n나는 겁이 나서 끝내 가 보지 못했다.";
				break;
			case ClueCarrier::Remains:
				title = "쓰러진 사람";
				text = "식은 손에 쪽지가 쥐어져 있다.\n'" + phrase + "에서 아직 불빛이 새어 나왔소.\n누가 좀 가 봐 주시오.'";
				break;
			default:
				title = "벽에 긁어 쓴 글씨";
				text = "손톱으로 긁어 쓴 글씨가 벽에 남아 있다.\n'" + phrase + "에 사람이 있다\n우리는 들어가지 못했다'";
				break;
			}
			plan.clueOf[World::HouseKey(houses[at])] = static_cast<int>(plan.clues.size());
			plan.carriers.push_back(carrier);
			plan.titles.push_back(title);
			plan.clues.push_back(text);
			plan.summaries.push_back(phrase);
			plan.found.push_back(false);
		}

		// 숨은 어둠 — 한두 집
		const int monsters = 1 + random.Below(2);
		for (int m = 0; m < monsters; ++m)
		{
			const int at = pick(3, count);
			if (at >= 0)
			{
				take(at, HouseRole::Monster);
			}
		}
	}

	// 쓸 것이 남은 집 — 여섯에 하나쯤
	const int items = std::max(2, count / 6);
	for (int k = 0; k < items; ++k)
	{
		const int at = pick(0, count);
		if (at >= 0)
		{
			take(at, HouseRole::Item);
		}
	}
}

bool Game::SleeperPosition(const Regions::Region& region, float& worldX, float& worldY) const
{
	const SearchPlan& plan = PlanFor(region.regionX, region.regionY);
	if (!plan.hasSleeper)
	{
		worldX = TileToWorld(region.sleeperTileX);   // 집이 없는 마을 — 예전처럼 길 위에
		worldY = TileToWorld(region.sleeperTileY);
		return false;
	}
	float centerX = 0.0f;
	float centerY = 0.0f;
	RoomCenter(plan.sleeper, centerX, centerY);
	float x = 0.0f;
	float z = 0.0f;
	Interior::SleeperSpot(Interior::RoomOf(plan.sleeper), x, z);
	worldX = centerX + x * kTileSize;
	worldY = centerY + z * kTileSize;
	return true;
}

bool Game::SleeperMapPoint(const Regions::Region& region, float& worldX, float& worldY) const
{
	if (region.woken)
	{
		return false;
	}
	const SearchPlan& plan = PlanFor(region.regionX, region.regionY);
	if (!plan.hasSleeper)
	{
		worldX = TileToWorld(region.sleeperTileX);
		worldY = TileToWorld(region.sleeperTileY);
		return region.heard || m_Explored.IsSeen(region.sleeperTileX, region.sleeperTileY);
	}
	// 소식을 들었거나 그 집에 들어가 보았으면 지도에 그 집이 남는다
	if (!region.heard && !plan.sleeperFound)
	{
		return false;
	}
	DoorOutside(plan.sleeper, worldX, worldY);
	return true;
}

bool Game::IsSearched(const World::House& house, int spotIndex) const
{
	return m_SearchedSpots.count(std::make_pair(World::HouseKey(house), spotIndex)) > 0;
}

// ═══ 뒤지기 ═══════════════════════════════════════════════════════

int Game::NearestSpot(bool& readable) const
{
	readable = false;
	if (!m_PlayerInside)
	{
		return -1;
	}
	const World::House& house = m_PlayerHouse;
	const bool lived = HouseOwner(World::HouseKey(house)) != NULL;   // 남의 살림은 뒤지지 않는다
	const float tile = static_cast<float>(kTileSize);
	float centerX = 0.0f;
	float centerY = 0.0f;
	RoomCenter(house, centerX, centerY);

	const std::vector<FurnitureSpot>& spots = InteriorOf(house);
	int best = -1;
	float bestGap = kSearchReach;
	for (size_t i = 0; i < spots.size(); ++i)
	{
		const FurnitureSpot& spot = spots[i];
		const bool clue = (spot.kind == Furniture::Remains || spot.kind == Furniture::Scratches);
		if (!clue && (lived || !Interior::IsSearchable(spot.kind) || IsSearched(house, static_cast<int>(i))))
		{
			continue;
		}
		// 가구 사각형 가장자리까지의 거리. 벽 글씨는 벽에 붙어 있어 조금 더 멀리서도 읽힌다
		const float gapX = std::max(0.0f, std::fabs(m_PlayerX - (centerX + spot.x * tile)) - spot.halfX * tile);
		const float gapZ = std::max(0.0f, std::fabs(m_PlayerY - (centerY + spot.z * tile)) - spot.halfZ * tile);
		float gap = std::sqrt(gapX * gapX + gapZ * gapZ);
		if (spot.kind == Furniture::Scratches)
		{
			gap -= 10.0f;
		}
		if (gap < bestGap)
		{
			bestGap = gap;
			best = static_cast<int>(i);
			readable = clue;
		}
	}
	return best;
}

void Game::UpdateSearch(float deltaSeconds, const Input& input, bool pressed)
{
	bool readable = false;
	const int spot = NearestSpot(readable);
	const long long key = World::HouseKey(m_PlayerHouse);
	if (spot < 0 || m_Note.open)
	{
		m_Search = SearchState();
		return;
	}

	if (readable)
	{
		m_Search = SearchState();
		if (pressed)
		{
			const SearchPlan* plan = PlanOfHouse(m_PlayerHouse);
			if (plan != NULL)
			{
				auto clue = plan->clueOf.find(key);
				if (clue != plan->clueOf.end())
				{
					ReadClue(m_PlayerHouse, clue->second);
				}
			}
		}
		return;
	}

	if (m_Search.house != key || m_Search.spot != spot)
	{
		m_Search = SearchState();
		m_Search.house = key;
		m_Search.spot = spot;
	}
	// 새로 눌러야 시작한다 — 하나를 다 뒤진 뒤 누른 채로 옆 가구까지 뒤지지 않게
	if (pressed)
	{
		m_Search.armed = true;
	}
	if (m_Search.armed && input.Interact())
	{
		m_Search.progress += deltaSeconds / kSearchSeconds;
		if (m_Search.progress >= 1.0f)
		{
			m_Search = SearchState();
			FinishSearch(m_PlayerHouse, spot);
		}
	}
	else
	{
		m_Search.armed = false;
		m_Search.progress = std::max(0.0f, m_Search.progress - deltaSeconds * 2.0f);
	}
}

void Game::FinishSearch(const World::House& house, int spotIndex)
{
	const long long key = World::HouseKey(house);
	m_SearchedSpots.insert(std::make_pair(key, spotIndex));

	const std::vector<FurnitureSpot>& spots = InteriorOf(house);
	const bool special = (spotIndex == SpecialSpot(spots, HouseHash(house, 77)));
	const HouseRole role = RoleOf(house);
	const float textY = m_PlayerY - 44.0f;

	// 일기장
	if (role == HouseRole::Clue && special)
	{
		const SearchPlan* plan = PlanOfHouse(house);
		auto clue = (plan != NULL) ? plan->clueOf.find(key) : std::unordered_map<long long, int>::const_iterator();
		if (plan != NULL && clue != plan->clueOf.end() && plan->carriers[clue->second] == ClueCarrier::Diary)
		{
			ReadClue(house, clue->second);
			return;
		}
	}

	// 쓸 것. 숨은 어둠이 지키던 집에도 하나 남아 있다
	if ((role == HouseRole::Item || role == HouseRole::Monster) && special)
	{
		const unsigned int roll = HouseHash(house, 31) % 100u;
		if (roll >= 85u && m_Player->FiresLeft() < 3)
		{
			m_Player->AddFire();
			SpawnFloatingText(m_PlayerX, textY, "마른 장작", -1, kFlame, 14.0f);
			NoteItem("마른 장작을 찾았다 — 화톳불을 하나 더 놓을 수 있다");
			return;
		}
		const ItemKind kind = (roll < 45u) ? ItemKind::Oil : (roll < 75u ? ItemKind::HealPack : ItemKind::Torch);
		if (!m_Inventory.Add(kind))
		{
			m_SearchedSpots.erase(std::make_pair(key, spotIndex));   // 가방이 차면 그대로 두고 나온다
			NoteItem(std::string(ItemOf(kind).name) + "이 있지만 가방이 가득 찼다");
			return;
		}
		SpawnFloatingText(m_PlayerX, textY, ItemOf(kind).name, -1, kGold, 14.0f);
		NoteItem(std::string(Interior::SpotName(spots[spotIndex].kind)) + "에서 " + ItemOf(kind).name + "을 찾았다");
		return;
	}

	// 대개는 아무것도 없다. 아주 가끔 동전 몇 닢
	if (HouseHash(house, 1000u + static_cast<unsigned int>(spotIndex)) % 100u < 12u)
	{
		const int coins = 2 + static_cast<int>(HouseHash(house, 2000u + static_cast<unsigned int>(spotIndex)) % 5u);
		m_Player->AddGold(coins);
		SpawnFloatingText(m_PlayerX, textY, "", coins, kGold, 14.0f);
		NoteItem("동전 " + std::to_string(coins) + "닢");
		return;
	}
	SpawnFloatingText(m_PlayerX, textY, "아무것도 없다", -1, kStone, 12.0f);
}

void Game::ReadClue(const World::House& house, int clueIndex)
{
	SearchPlan* plan = PlanOfHouse(house);
	if (plan == NULL || clueIndex < 0 || clueIndex >= static_cast<int>(plan->clues.size()))
	{
		return;
	}
	if (!plan->found[clueIndex])
	{
		plan->found[clueIndex] = true;
		SpawnFloatingText(m_PlayerX, m_PlayerY - 44.0f, "단서", -1, kFlameCore, 15.0f);
	}
	m_Note = NoteState();
	m_Note.open = true;
	m_Note.title = plan->titles[clueIndex];
	m_Note.text = plan->clues[clueIndex];
	m_Search = SearchState();
}

void Game::OnEnterHouse(const World::House& house)
{
	const long long key = World::HouseKey(house);
	const bool first = m_VisitedHouses.insert(key).second;
	const bool firstEver = first && m_VisitedHouses.size() == 1;
	SearchPlan* plan = PlanOfHouse(house);
	const HouseRole role = RoleOf(house);
	const Regions::Region region = m_Regions.At(Regions::RegionOfTile(house.tileX), Regions::RegionOfTile(house.tileY));

	if (role == HouseRole::Sleeper && plan != NULL)
	{
		plan->sleeperFound = true;
	}
	if (first && role == HouseRole::Monster && !region.rung)
	{
		m_AmbushHouse = key;
		m_AmbushTimer = 0.8f;
	}
	if (firstEver && HouseOwner(key) == NULL)
	{
		NoteItem("가구 앞에서 Space를 누르고 있으면 뒤진다 · 문 앞에서 아래로 걸으면 나간다");
	}
}

void Game::UpdateAmbush(float deltaSeconds)
{
	if (m_AmbushHouse < 0)
	{
		return;
	}
	if (!m_PlayerInside || World::HouseKey(m_PlayerHouse) != m_AmbushHouse)
	{
		m_AmbushHouse = -1;   // 들어서자마자 나갔다. 다음에 들어오면 아무것도 없다
		return;
	}
	m_AmbushTimer -= deltaSeconds;
	if (m_AmbushTimer > 0.0f)
	{
		return;
	}
	m_AmbushHouse = -1;

	// 문에서 먼 안쪽 구석에서 일어선다
	const World::House& house = m_PlayerHouse;
	const Room room = Interior::RoomOf(house);
	const float tile = static_cast<float>(kTileSize);
	float centerX = 0.0f;
	float centerY = 0.0f;
	RoomCenter(house, centerX, centerY);
	const float halfW = room.width * 0.5f - Interior::kWall;
	const float back = -room.depth * 0.5f + Interior::kWall;
	const float power = PowerAt(m_AnchorX, m_AnchorY);
	const int count = 1 + static_cast<int>(HouseHash(house, 5) % 2u);
	const float spots[6][2] =
	{
		{ -halfW + 1.2f, back + 1.6f }, { halfW - 1.2f, back + 1.6f }, { 0.0f, back + 1.8f },
		{ -halfW + 0.8f, 0.4f }, { halfW - 0.8f, 0.4f }, { 0.0f, 0.0f }
	};
	int spawned = 0;
	for (int i = 0; i < 6 && spawned < count; ++i)
	{
		const float x = centerX + spots[(i + HouseHash(house, 6)) % 6][0] * tile;
		const float y = centerY + spots[(i + HouseHash(house, 6)) % 6][1] * tile;
		if (IsBodyBlocked(x, y, 11.0f) || Distance(x, y, m_PlayerX, m_PlayerY) < 70.0f)
		{
			continue;
		}
		std::unique_ptr<EnemyActor> enemy(new EnemyActor(
			Roll(40) ? EnemyKind::Husk : EnemyKind::Wraith, x, y, power));
		enemy->AttachToGame(this);
		m_Scene.Spawn(std::unique_ptr<Actor>(enemy.release()));
		++spawned;
	}
	if (spawned > 0)
	{
		SpawnFloatingText(m_PlayerX, m_PlayerY - 50.0f, "어둠 속에서 무언가 움직인다", -1, kEmber, 14.0f);
	}
}

// ═══ 화면 ═════════════════════════════════════════════════════════

void Game::DrawSearchPrompt(Renderer* renderer)
{
	if (m_Note.open)
	{
		return;
	}
	const float tile = static_cast<float>(kTileSize);

	if (!m_PlayerInside)
	{
		// 바깥 — 문 앞에 서 있으면 들어갈 수 있다고 알려 준다
		const int tileX = FloorToInt(m_PlayerX / kTileSize);
		const int tileY = FloorToInt((m_PlayerY - 15.0f) / kTileSize);
		if (m_World.TileAt(tileX, tileY) != World::kHouse)
		{
			return;
		}
		if (const World::House* house = m_World.HouseAt(tileX, tileY))
		{
			const float bottom = (house->tileY + house->depth) * tile;
			if (std::fabs(m_PlayerX - World::HouseDoorX(*house)) < 18.0f && m_PlayerY - 9.0f < bottom + 10.0f)
			{
				DrawPrompt(renderer, "위로 걸어 들어가기", ToRenderX(m_PlayerX), ToRenderY(m_PlayerY) + 56.0f);
			}
		}
		return;
	}

	bool readable = false;
	const int spot = NearestSpot(readable);
	if (spot >= 0)
	{
		const FurnitureSpot& furniture = InteriorOf(m_PlayerHouse)[spot];
		float centerX = 0.0f;
		float centerY = 0.0f;
		RoomCenter(m_PlayerHouse, centerX, centerY);
		const float x = ToRenderX(centerX + furniture.x * tile);
		const float y = ToRenderY(centerY + furniture.z * tile) + 46.0f;
		const std::string name = Interior::SpotName(furniture.kind);
		if (readable)
		{
			DrawPrompt(renderer, "Space  " + name + (furniture.kind == Furniture::Remains ? " 살피기" : " 읽기"), x, y);
			return;
		}
		DrawPrompt(renderer, m_Search.progress > 0.0f ? name + " 뒤지는 중" : "Space 누르고 있기  " + name + " 뒤지기", x, y);
		if (m_Search.progress > 0.0f)
		{
			const float width = 70.0f;
			renderer->DrawRoundRect(x, y - 4.0f, width + 4.0f, 7.0f, 3.5f, Color{ 0.02f, 0.022f, 0.03f, 0.85f });
			const float filled = width * std::min(1.0f, m_Search.progress);
			renderer->DrawRoundRect(x - width * 0.5f + filled * 0.5f, y - 4.0f, filled, 4.0f, 2.0f, Tint(kFlame));
		}
		return;
	}

	// 문 앞 — 나가는 길
	const Room room = Interior::RoomOf(m_PlayerHouse);
	float centerX = 0.0f;
	float centerY = 0.0f;
	RoomCenter(m_PlayerHouse, centerX, centerY);
	const float doorX = centerX + Interior::DoorX(room) * tile;
	const float frontInner = centerY + (room.depth * 0.5f - Interior::kWall) * tile;
	if (std::fabs(m_PlayerX - doorX) < tile * 0.75f && m_PlayerY > frontInner - tile * 1.2f)
	{
		DrawPrompt(renderer, "아래로 걸어 나가기", ToRenderX(m_PlayerX), ToRenderY(m_PlayerY) + 56.0f);
	}
}

void Game::DrawNote(Renderer* renderer)
{
	if (!m_Note.open)
	{
		return;
	}
	renderer->SetTag(DrawTag::Dialogue);
	const std::vector<std::string> lines = [&]()
	{
		std::vector<std::string> out;
		size_t start = 0;
		while (true)
		{
			const size_t end = m_Note.text.find('\n', start);
			out.push_back(m_Note.text.substr(start, end == std::string::npos ? std::string::npos : end - start));
			if (end == std::string::npos)
			{
				break;
			}
			start = end + 1;
		}
		return out;
	}();

	const float size = 16.0f;
	const float lineHeight = 26.0f;
	float width = renderer->MeasureLabel(m_Note.title, 18.0f);
	for (const std::string& line : lines)
	{
		width = std::max(width, renderer->MeasureLabel(line, size));
	}
	width += 56.0f;
	const float height = 92.0f + lineHeight * lines.size();
	const float fade = std::min(1.0f, m_Note.age / 0.25f + 0.2f);
	const float centerY = 40.0f;

	// 누렇게 바랜 종이
	renderer->DrawRoundRect(0.0f, centerY, width + 4.0f, height + 4.0f, 8.0f, Color{ 0.0f, 0.0f, 0.0f, 0.55f * fade });
	renderer->DrawRoundRect(0.0f, centerY, width, height, 6.0f, Color{ 0.80f, 0.74f, 0.60f, 0.97f * fade });
	renderer->DrawRoundRect(0.0f, centerY, width - 12.0f, height - 12.0f, 4.0f, Color{ 0.86f, 0.81f, 0.68f, 0.97f * fade });

	const Color ink = { 0.20f, 0.15f, 0.11f, fade };
	const Color faded = { 0.42f, 0.34f, 0.26f, fade };
	float top = centerY + height * 0.5f - 22.0f;
	const float titleWidth = renderer->MeasureLabel(m_Note.title, 18.0f);
	renderer->DrawLabel(m_Note.title, 18.0f, -titleWidth * 0.5f, top, faded);
	top -= 38.0f;
	for (const std::string& line : lines)
	{
		renderer->DrawLabel(line, size, -width * 0.5f + 28.0f, top, ink);
		top -= lineHeight;
	}
	const std::string hint = "Space  덮기";
	const float hintWidth = renderer->MeasureLabel(hint, 12.0f);
	renderer->DrawLabel(hint, 12.0f, -hintWidth * 0.5f, centerY - height * 0.5f + 24.0f, faded);
}

void Game::DrawClueLog(Renderer* renderer)
{
	if (m_InventoryOpen || m_BigMap.open || m_PartyScreen.open)
	{
		return;
	}
	const int regionX = Regions::RegionOfTile(FloorToInt(m_AnchorX / kTileSize));
	const int regionY = Regions::RegionOfTile(FloorToInt(m_AnchorY / kTileSize));
	const Regions::Region region = m_Regions.At(regionX, regionY);
	if (region.village <= 0 || region.woken)
	{
		return;
	}
	const SearchPlan& plan = PlanFor(regionX, regionY);
	std::vector<std::string> lines;
	for (size_t i = 0; i < plan.found.size(); ++i)
	{
		if (plan.found[i])
		{
			lines.push_back("· " + plan.summaries[i]);
		}
	}
	if (lines.empty())
	{
		return;
	}
	renderer->SetTag(DrawTag::Hud);

	// 미니맵과 그 범례(여섯 줄, 미니맵 아래 약 120px) 아래, 오른쪽에 붙여서
	const float right = m_WindowWidth * 0.5f - 18.0f;
	float top = m_WindowHeight * 0.5f - 18.0f - kMapViewSize - 150.0f;
	float width = renderer->MeasureLabel("굳은 사람이 있는 집", 13.0f);
	for (const std::string& line : lines)
	{
		width = std::max(width, renderer->MeasureLabel(line, 13.0f));
	}
	const float height = 30.0f + 19.0f * lines.size();
	renderer->DrawRoundRect(right - (width + 20.0f) * 0.5f, top - height * 0.5f, width + 20.0f, height, 8.0f,
	                        Color{ 0.02f, 0.022f, 0.03f, 0.72f });
	renderer->DrawLabel("굳은 사람이 있는 집", 13.0f, right - width - 10.0f, top - 6.0f, Tint(kFlame, 1.0f));
	top -= 26.0f;
	for (const std::string& line : lines)
	{
		renderer->DrawLabel(line, 13.0f, right - width - 10.0f, top, Color{ 0.88f, 0.84f, 0.74f, 0.95f });
		top -= 19.0f;
	}
}

// ═══ 개발용 ═══════════════════════════════════════════════════════

void Game::DebugSearchHouse(bool sleeper)
{
	int regionX = 0;
	int regionY = 0;
	m_Regions.VillagePosition(1, regionX, regionY);
	const SearchPlan& plan = PlanFor(regionX, regionY);

	World::House target = {};
	bool found = false;
	if (sleeper && plan.hasSleeper)
	{
		target = plan.sleeper;
		found = true;
	}
	else
	{
		// 쓰러진 사람이나 벽 글씨가 있는 단서 집을 먼저(눈에 보이는 단서)
		for (int pass = 0; pass < 2 && !found; ++pass)
		{
			for (const auto& entry : plan.clueOf)
			{
				if (pass == 0 && plan.carriers[entry.second] == ClueCarrier::Diary)
				{
					continue;
				}
				const int tileX = static_cast<int>(static_cast<unsigned int>(entry.first & 0xFFFFFFFFll));
				const int tileY = static_cast<int>(entry.first >> 32);
				if (const World::House* house = m_World.HouseAt(tileX, tileY))
				{
					target = *house;
					found = true;
					break;
				}
			}
		}
	}
	if (!found)
	{
		std::cout << "[캡처] 둘째 마을에 들어갈 집이 없다\n";
		return;
	}

	EnterHouse(target);
	// 방 가운데쯤 — 단서와 가구가 한눈에 들어오게
	float centerX = 0.0f;
	float centerY = 0.0f;
	RoomCenter(target, centerX, centerY);
	float x = centerX;
	float y = centerY + kTileSize * 0.6f;
	if (sleeper)
	{
		SleeperPosition(m_Regions.At(regionX, regionY), x, y);
		y += kTileSize * 0.9f;
	}
	if (!IsBodyBlocked(x, y, 9.0f))
	{
		m_Player->PlaceAt(x, y);
		m_PlayerX = x;
		m_PlayerY = y;
		m_CameraX = x;
		m_CameraY = y;
		UpdateIndoors();
	}
	std::cout << "[캡처] " << (sleeper ? "굳은 사람의 집" : "단서가 남은 집") << " ("
	          << target.tileX << ", " << target.tileY << ")\n";
}

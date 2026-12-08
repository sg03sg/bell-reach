#include "stdafx.h"
#include "Interior.h"

#include <algorithm>
#include <cmath>

namespace
{
	const float kPi = 3.14159265f;
	const float kWall = Interior::kWall;

	FurnitureSpot Spot(Furniture kind, float x, float z, float yaw, float halfX, float halfZ, bool blocks)
	{
		FurnitureSpot spot;
		spot.kind = kind;
		spot.x = x;
		spot.z = z;
		spot.yaw = yaw;
		// 옆으로 돌렸으면 차지하는 가로 · 세로가 바뀐다
		const bool sideways = std::fabs(std::sin(yaw)) > 0.5f;
		spot.halfX = sideways ? halfZ : halfX;
		spot.halfZ = sideways ? halfX : halfZ;
		spot.blocks = blocks;
		return spot;
	}

	// 침대가 놓이는 쪽(+1 오른쪽, −1 왼쪽)
	float BedSide(const Room& room)
	{
		return (room.hash & 1u) ? 1.0f : -1.0f;
	}

	// 방 안쪽(벽 안)의 반 너비 · 뒷벽 안쪽 면 · 앞벽 안쪽 면
	float HalfWidth(const Room& room) { return room.width * 0.5f - kWall; }
	float Back(const Room& room)      { return -room.depth * 0.5f + kWall; }
	float Front(const Room& room)     { return room.depth * 0.5f - kWall; }
}

namespace Interior
{
	Room RoomOf(const World::House& house)
	{
		Room room;
		room.width = house.width * 2 + 2;
		room.depth = house.depth * 2 + 2;
		room.doorTile = (house.door < 0) ? 1 : (house.door == 0 ? room.width / 2 : room.width - 2);
		unsigned int h = static_cast<unsigned int>(house.tileX) * 0x9E3779B1u ^ static_cast<unsigned int>(house.tileY) * 0x85EBCA77u;
		h ^= h >> 15;
		h *= 0x2C1B3C6Du;
		h ^= h >> 12;
		room.hash = h;
		return room;
	}

	float DoorX(const Room& room)
	{
		return static_cast<float>(room.doorTile) + 0.5f - room.width * 0.5f;
	}

	void RestSpot(const Room& room, float& x, float& z)
	{
		// 침대 바로 앞
		x = BedSide(room) * (HalfWidth(room) - 0.75f);
		z = Back(room) + 0.95f;
	}

	void SleeperSpot(const Room& room, float& x, float& z)
	{
		// 식은 화덕 앞에 웅크리고 있다 — 마지막 불씨 곁에서 굳었다
		x = -BedSide(room) * (HalfWidth(room) - 0.6f);
		z = Back(room) + 0.95f;
	}

	FurnitureSpot RemainsSpot(const Room& room)
	{
		// 침대 쪽 앞, 문에서 들어와 바로 눈에 띄는 곳
		const float side = BedSide(room);
		return Spot(Furniture::Remains, side * 1.0f, Front(room) - 1.1f, 0.0f, 0.45f, 0.2f, false);
	}

	FurnitureSpot ScratchesSpot(const Room& room)
	{
		// 뒷벽 한가운데, 벽 안쪽 면에 붙어 있다
		return Spot(Furniture::Scratches, 0.0f, Back(room) + 0.02f, 0.0f, 0.5f, 0.06f, false);
	}

	void Layout(const Room& room, RoomStyle style, std::vector<FurnitureSpot>& out)
	{
		out.clear();
		const unsigned int hash = room.hash;
		const float halfW = HalfWidth(room);
		const float back = Back(room);
		const float front = Front(room);
		const float doorX = DoorX(room);
		const float side = BedSide(room);
		const bool home = (style == RoomStyle::Home);
		const bool ruined = (style == RoomStyle::Ruined);
		// 떠난 집은 세간이 비뚤어져 있다
		const float tilt = home ? 0.0f : ((hash & 8u) ? 0.45f : -0.4f);

		// ── 뒷벽 ── 침대는 한쪽 끝에, 화덕은 다른 쪽 끝에
		out.push_back(Spot(Furniture::Bed, side * (halfW - 0.7f), back + 0.32f, (side > 0.0f) ? kPi : 0.0f, 0.55f, 0.3f, true));
		out.push_back(Spot(home ? Furniture::Hearth : Furniture::HearthCold, -side * (halfW - 0.5f), back + 0.2f,
		                   0.0f, 0.32f, 0.2f, true));
		out.push_back(Spot(Furniture::Shelf, -side * (halfW - 1.55f), back + 0.14f, 0.0f, 0.42f, 0.14f, true));
		out.push_back(Spot(Furniture::Barrel, side * (halfW - 1.75f), back + 0.25f, 0.0f, 0.24f, 0.24f, true));
		if (halfW >= 4.4f)
		{
			out.push_back(Spot(Furniture::Shelf, side * 0.3f, back + 0.14f, 0.0f, 0.42f, 0.14f, true));
		}

		// ── 옆벽 ── 침대 쪽에 벤치, 화덕 쪽에 상자 더미와 나무통(깊으면 자루도)
		out.push_back(Spot(Furniture::Bench, side * (halfW - 0.16f), 0.2f, side * kPi * 0.5f + tilt, 0.47f, 0.15f, true));
		out.push_back(Spot(Furniture::Crates, -side * (halfW - 0.3f), -0.3f, 0.0f, 0.27f, 0.24f, true));
		out.push_back(Spot(Furniture::Barrel, -side * (halfW - 0.27f), 0.55f, 0.0f, 0.24f, 0.24f, true));
		if (room.depth >= 8)
		{
			out.push_back(Spot(Furniture::Supply, -side * (halfW - 0.28f), 1.45f, 0.0f, 0.26f, 0.26f, true));
		}

		// ── 가운데 ── 깔개, 화덕 쪽으로 비켜 놓은 식탁과 의자 둘
		out.push_back(Spot(Furniture::Rug, 0.0f, -0.2f, 0.0f, 0.6f, 0.33f, false));
		const float tableX = -side * 1.45f;
		const float tableZ = 0.25f;
		out.push_back(Spot(Furniture::Table, tableX, tableZ, tilt, 0.31f, 0.23f, true));
		out.push_back(Spot(Furniture::Chair, tableX - 0.48f, tableZ, kPi * 0.5f + tilt * 2.0f, 0.13f, 0.13f, false));
		out.push_back(Spot(Furniture::Chair, tableX + 0.48f, tableZ, -kPi * 0.5f + (home ? 0.0f : 1.2f), 0.13f, 0.13f, false));

		// ── 앞쪽 ── 문에서 먼 구석에 궤짝
		const float awayFromDoor = (doorX > 0.0f) ? -1.0f : 1.0f;
		out.push_back(Spot(Furniture::Crate, awayFromDoor * (halfW - 0.35f), front - 0.35f, 0.0f, 0.3f, 0.3f, true));

		// ── 사정 ──
		if (ruined)
		{
			// 지붕이 내려앉아 잔해가 쌓였다. 문에서 침대 앞까지는 비워 둔다
			out.push_back(Spot(Furniture::Rubble, side * 0.4f, front - 1.0f, (hash & 2u) ? 0.0f : kPi, 0.45f, 0.32f, true));
			out.push_back(Spot(Furniture::Rubble, -side * (halfW - 1.0f), front - 0.6f, kPi * 0.5f, 0.45f, 0.32f, true));
		}
		else if (!home)
		{
			out.push_back(Spot(Furniture::Rubble, -side * (halfW - 1.1f), front - 0.55f, tilt, 0.45f, 0.32f, true));
		}

		// ── 문 앞 통로 ── 문으로 들어서는 자리부터 방 안쪽으로 한 칸 반은 비운다.
		// 걸리는 가구는 통로 옆으로 비켜 놓고, 비킬 자리가 없으면 치운다(들어서자마자 갇히지 않게)
		const float laneHalf = 0.75f;
		const float laneTop = front - 1.6f;
		for (size_t i = 0; i < out.size(); )
		{
			FurnitureSpot& spot = out[i];
			const bool inLane = spot.blocks
			                 && std::fabs(spot.x - doorX) < laneHalf + spot.halfX
			                 && spot.z + spot.halfZ > laneTop;
			if (!inLane)
			{
				++i;
				continue;
			}
			const float away = (spot.x >= doorX) ? 1.0f : -1.0f;
			bool moved = false;
			for (int attempt = 0; attempt < 2 && !moved; ++attempt)
			{
				const float dir = (attempt == 0) ? away : -away;
				const float x = doorX + dir * (laneHalf + spot.halfX + 0.05f);
				if (std::fabs(x) + spot.halfX <= halfW)
				{
					spot.x = x;
					moved = true;
				}
			}
			if (moved)
			{
				++i;
			}
			else
			{
				out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
			}
		}
	}

	bool IsSearchable(Furniture kind)
	{
		switch (kind)
		{
		case Furniture::Bed:
		case Furniture::Shelf:
		case Furniture::Crate:
		case Furniture::Crates:
		case Furniture::Barrel:
		case Furniture::Supply:
		case Furniture::Table:
			return true;
		default:
			return false;
		}
	}

	const char* SpotName(Furniture kind)
	{
		switch (kind)
		{
		case Furniture::Bed:       return "침대 밑";
		case Furniture::Shelf:     return "선반";
		case Furniture::Crate:     return "궤짝";
		case Furniture::Crates:    return "상자 더미";
		case Furniture::Barrel:    return "나무통";
		case Furniture::Supply:    return "자루";
		case Furniture::Table:     return "식탁 서랍";
		case Furniture::Remains:   return "쓰러진 사람";
		case Furniture::Scratches: return "벽 글씨";
		default:                   return "";
		}
	}

	bool Boxes(Furniture kind, std::vector<Box>& out)
	{
		out.clear();
		auto box = [&](float x, float y, float z, float sx, float sy, float sz, const char* material)
		{
			Box b = { x, y, z, sx, sy, sz, material };
			out.push_back(b);
		};

		switch (kind)
		{
		case Furniture::Bed:
			// 머리맡이 −x 쪽이다
			box(0.0f, 0.0f, 0.0f, 1.1f, 0.22f, 0.6f, "WoodDark");          // 틀
			box(0.03f, 0.22f, 0.0f, 1.0f, 0.08f, 0.54f, "Paper");          // 요
			box(0.15f, 0.30f, 0.0f, 0.76f, 0.05f, 0.57f, "Cloth_Main");    // 이불 — 그 집 사람의 빛깔
			box(-0.38f, 0.30f, 0.0f, 0.2f, 0.07f, 0.4f, "Paper");          // 베개
			box(-0.53f, 0.0f, 0.0f, 0.06f, 0.52f, 0.6f, "WoodDark");       // 머리판
			return true;

		case Furniture::Table:
			box(0.0f, 0.40f, 0.0f, 0.62f, 0.06f, 0.46f, "Wood");           // 상판
			box(-0.26f, 0.0f, -0.18f, 0.06f, 0.40f, 0.06f, "WoodDark");    // 다리 넷
			box(0.26f, 0.0f, -0.18f, 0.06f, 0.40f, 0.06f, "WoodDark");
			box(-0.26f, 0.0f, 0.18f, 0.06f, 0.40f, 0.06f, "WoodDark");
			box(0.26f, 0.0f, 0.18f, 0.06f, 0.40f, 0.06f, "WoodDark");
			box(0.12f, 0.46f, -0.06f, 0.05f, 0.10f, 0.05f, "Paper");       // 초
			box(0.12f, 0.56f, -0.06f, 0.03f, 0.06f, 0.03f, "Flame");       // 촛불(빛난다)
			box(-0.12f, 0.46f, 0.06f, 0.14f, 0.04f, 0.14f, "Bronze");      // 그릇
			return true;

		case Furniture::Chair:
			box(0.0f, 0.24f, 0.0f, 0.26f, 0.05f, 0.26f, "Wood");           // 앉는 판
			box(-0.1f, 0.0f, -0.1f, 0.04f, 0.24f, 0.04f, "WoodDark");
			box(0.1f, 0.0f, -0.1f, 0.04f, 0.24f, 0.04f, "WoodDark");
			box(-0.1f, 0.0f, 0.1f, 0.04f, 0.24f, 0.04f, "WoodDark");
			box(0.1f, 0.0f, 0.1f, 0.04f, 0.24f, 0.04f, "WoodDark");
			box(0.0f, 0.29f, -0.11f, 0.26f, 0.30f, 0.04f, "WoodDark");     // 등받이(−z) — 앞(+z)의 식탁을 본다
			return true;

		case Furniture::Shelf:
			box(0.0f, 0.0f, -0.12f, 0.84f, 0.95f, 0.04f, "WoodDark");      // 뒤판
			box(-0.4f, 0.0f, 0.0f, 0.04f, 0.95f, 0.28f, "Wood");           // 옆판
			box(0.4f, 0.0f, 0.0f, 0.04f, 0.95f, 0.28f, "Wood");
			box(0.0f, 0.02f, 0.0f, 0.8f, 0.04f, 0.28f, "Wood");            // 칸
			box(0.0f, 0.32f, 0.0f, 0.8f, 0.04f, 0.28f, "Wood");
			box(0.0f, 0.62f, 0.0f, 0.8f, 0.04f, 0.28f, "Wood");
			box(0.0f, 0.91f, 0.0f, 0.8f, 0.04f, 0.28f, "Wood");
			box(-0.25f, 0.36f, 0.02f, 0.10f, 0.14f, 0.10f, "Potion");      // 약병
			box(-0.08f, 0.36f, 0.02f, 0.08f, 0.10f, 0.08f, "Glass");
			box(0.18f, 0.66f, 0.0f, 0.22f, 0.18f, 0.16f, "Leather");       // 책
			box(-0.2f, 0.66f, 0.0f, 0.16f, 0.05f, 0.12f, "Paper");         // 두루마리
			box(0.2f, 0.06f, 0.02f, 0.22f, 0.16f, 0.18f, "Supply");        // 자루
			return true;

		case Furniture::Hearth:
		case Furniture::HearthCold:
		{
			const bool lit = (kind == Furniture::Hearth);
			box(0.0f, 0.0f, 0.0f, 0.64f, 0.12f, 0.40f, "StoneDark");       // 바닥돌
			box(-0.25f, 0.12f, 0.0f, 0.14f, 0.45f, 0.36f, "Stone");        // 양 기둥
			box(0.25f, 0.12f, 0.0f, 0.14f, 0.45f, 0.36f, "Stone");
			box(0.0f, 0.12f, -0.15f, 0.36f, 0.45f, 0.10f, "StoneDark");    // 안쪽 벽
			box(0.0f, 0.57f, 0.0f, 0.64f, 0.13f, 0.40f, "Stone");          // 이맛돌
			box(0.0f, 0.70f, -0.05f, 0.40f, 0.55f, 0.26f, "Stone");        // 굴뚝
			box(0.0f, 0.12f, 0.02f, 0.26f, 0.06f, 0.12f, "WoodDark");      // 장작
			if (lit)
			{
				box(0.0f, 0.16f, 0.02f, 0.18f, 0.16f, 0.08f, "Flame");       // 불(빛난다)
				box(0.0f, 0.17f, 0.04f, 0.08f, 0.10f, 0.05f, "FlameCore");
			}
			else
			{
				box(0.0f, 0.12f, 0.03f, 0.28f, 0.03f, 0.16f, "Dust");        // 재
			}
			return true;
		}

		case Furniture::Rug:
			box(0.0f, 0.0f, 0.0f, 1.2f, 0.012f, 0.66f, "Cloth_Sub");       // 테두리
			box(0.0f, 0.0f, 0.0f, 1.08f, 0.02f, 0.54f, "Cloth_Main");      // 가운데 — 그 집 사람의 빛깔
			return true;

		case Furniture::Wall:
			// 길이 1타일, 두께 kWall, X로 뻗는다. 아래는 돌, 가운데는 회벽, 허리와 위에 나무띠
			box(0.0f, 0.0f, 0.0f, 1.0f, 0.12f, kWall + 0.04f, "StoneDark");
			box(0.0f, 0.12f, 0.0f, 1.0f, Interior::kWallHeight - 0.24f, kWall, "Plaster");
			box(0.0f, 0.42f, 0.0f, 1.0f, 0.06f, kWall + 0.02f, "Timber");
			box(0.0f, Interior::kWallHeight - 0.12f, 0.0f, 1.0f, 0.12f, kWall + 0.02f, "Timber");
			return true;

		case Furniture::Remains:
			// X로 누운 사람 — 덮인 천과 가죽 옷, 내민 손 곁의 쪽지
			box(0.0f, 0.0f, 0.0f, 0.9f, 0.12f, 0.34f, "Cloth_Sub");
			box(0.08f, 0.12f, 0.0f, 0.55f, 0.07f, 0.28f, "Leather");
			box(-0.42f, 0.0f, 0.02f, 0.17f, 0.14f, 0.17f, "Bandage");   // 머리
			box(0.32f, 0.0f, 0.24f, 0.2f, 0.015f, 0.14f, "Paper");      // 쪽지
			return true;

		case Furniture::Scratches:
			// 벽 안쪽 면에 긁힌 자국 — 가로 · 세로 획을 엇갈려 글씨처럼
			for (int i = 0; i < 5; ++i)
			{
				const float x = -0.36f + i * 0.18f;
				box(x, 0.55f + (i % 2) * 0.08f, 0.02f, 0.025f, 0.32f, 0.02f, "Dust");
				box(x + 0.05f, 0.7f + (i % 3) * 0.05f, 0.02f, 0.12f, 0.025f, 0.02f, "Dust");
			}
			box(0.0f, 0.42f, 0.02f, 0.8f, 0.03f, 0.02f, "Rust");   // 아래로 흘러내린 얼룩
			return true;

		case Furniture::Floor:
			// 널 세 장. 윗면이 바닥 높이와 거의 같도록 살짝 묻는다. 칸마다 깔아 이어지게 한다
			box(0.0f, -0.02f, -0.333f, 1.0f, 0.024f, 0.32f, "Wood");
			box(0.0f, -0.02f,  0.0f,   1.0f, 0.022f, 0.32f, "WoodDark");
			box(0.0f, -0.02f,  0.333f, 1.0f, 0.024f, 0.32f, "Wood");
			return true;

		default:
			return false;
		}
	}

	const char* MeshName(Furniture kind)
	{
		switch (kind)
		{
		case Furniture::Barrel: return "Prp_Barrel";
		case Furniture::Crate:  return "Prp_Crate";
		case Furniture::Crates: return "Prp_Crates";
		case Furniture::Bench:  return "Prp_Bench";
		case Furniture::Supply: return "Prp_Supply";
		case Furniture::Rubble: return "Prp_Rubble";
		default:                return nullptr;
		}
	}

	const char* ModelName(Furniture kind)
	{
		switch (kind)
		{
		case Furniture::Bed:        return "Int_Bed";
		case Furniture::Table:      return "Int_Table";
		case Furniture::Chair:      return "Int_Chair";
		case Furniture::Shelf:      return "Int_Shelf";
		case Furniture::Hearth:     return "Int_Hearth";
		case Furniture::HearthCold: return "Int_HearthCold";
		case Furniture::Rug:        return "Int_Rug";
		case Furniture::Floor:      return "Int_Floor";
		case Furniture::Wall:       return "Int_Wall";
		case Furniture::Remains:    return "Int_Remains";
		case Furniture::Scratches:  return "Int_Scratches";
		default:                    return nullptr;
		}
	}

	void FlatColor(Furniture kind, float rgb[3])
	{
		float r = 0.42f, g = 0.32f, b = 0.22f;   // 나무
		switch (kind)
		{
		case Furniture::Bed:        r = 0.62f; g = 0.56f; b = 0.46f; break;
		case Furniture::Chair:
		case Furniture::Shelf:      r = 0.30f; g = 0.22f; b = 0.15f; break;
		case Furniture::Hearth:     r = 0.55f; g = 0.40f; b = 0.30f; break;
		case Furniture::HearthCold: r = 0.40f; g = 0.40f; b = 0.42f; break;
		case Furniture::Rug:        r = 0.45f; g = 0.30f; b = 0.26f; break;
		case Furniture::Supply:     r = 0.55f; g = 0.48f; b = 0.34f; break;
		case Furniture::Rubble:     r = 0.45f; g = 0.42f; b = 0.38f; break;
		case Furniture::Floor:      r = 0.36f; g = 0.26f; b = 0.17f; break;
		case Furniture::Wall:       r = 0.52f; g = 0.48f; b = 0.42f; break;
		case Furniture::Remains:    r = 0.40f; g = 0.36f; b = 0.32f; break;
		case Furniture::Scratches:  r = 0.20f; g = 0.16f; b = 0.14f; break;
		default: break;
		}
		rgb[0] = r;
		rgb[1] = g;
		rgb[2] = b;
	}
}

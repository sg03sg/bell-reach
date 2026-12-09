#include "stdafx.h"
#include "Actors.h"

#include "Art.h"
#include "Game.h"
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Art;

//
// 지형에서 나온 액터들.
//
// 땅, 집, 나무, 떨어진 물건, 종탑, 굳은 사람, 화톳불.
// 모두 제자리에 가만히 있고, 세계가 밝아지는 만큼 모습을 드러낸다.
//

// ═══ 땅 ═══════════════════════════════════════════════════════════
// 타일 수천 칸을 액터 하나가 그린다. 칸마다 액터를 두면 장면 그래프가
// 지형 때문에 터져 버리고, 땅은 서로 앞뒤를 가릴 일도 없기 때문이다.
namespace
{
	//
	// 집 안 — 방 띠에 놓인 그 집의 방. 바깥과 이어져 있지 않으므로 땅이 바깥 대신 방을 그린다.
	//
	// 마루는 2D로 깐다(3D에서도). 칸마다 그 자리의 밝기를 따르므로, 빈집에서는 등불이 닿는 데만
	// 마루가 드러난다. 3D에서는 벽 · 가구를 모델로 세우고, 앞벽은 허리 아래로 잘라 방 안이 보이게 한다.
	//
	void DrawPocket(const DrawContext& context, const World::House& house)
	{
		Renderer* r = context.renderer;
		const Game* game = context.game;
		const float tile = static_cast<float>(kTileSize);
		const Room room = Interior::RoomOf(house);
		float centerX = 0.0f;
		float centerY = 0.0f;
		game->RoomCenter(house, centerX, centerY);
		const float left = centerX - room.width * 0.5f * tile;
		const float top = centerY - room.depth * 0.5f * tile;
		const float right = left + room.width * tile;
		const float bottom = top + room.depth * tile;
		const float wall = Interior::kWall * tile;
		const float doorX = centerX + Interior::DoorX(room) * tile;
		const RoomStyle style = game->StyleOf(house);
		const bool ruined = (style == RoomStyle::Ruined);
		const bool models3D = (context.models != NULL && context.models->Enabled());

		// 방 밖은 아무것도 없다
		r->DrawRoundRect(0.0f, 0.0f, context.windowWidth + 8.0f, context.windowHeight + 8.0f, 0.0f,
		                 Color{ 0.0f, 0.0f, 0.0f, 1.0f });

		// 문틈으로 바깥빛이 조금 든다
		{
			const float outside = std::max(0.08f, game->IsNight() ? 0.1f : 0.32f);
			const Color spill = { 0.36f * outside, 0.40f * outside, 0.30f * outside, 1.0f };   // 문 밖 풀밭
			r->DrawRoundRect(context.ToRenderX(doorX), context.ToRenderY(bottom + tile * 0.5f), tile * 0.9f, tile, 2.0f, spill);
		}

		// 마루 — 가로로 뻗은 널. 칸마다 그 자리의 밝기로
		for (int row = 0; row < room.depth; ++row)
		{
			for (int column = 0; column < room.width; ++column)
			{
				const float x = left + (column + 0.5f) * tile;
				const float y = top + (row + 0.5f) * tile;
				const float light = game->TotalBrightness(x, y);
				const float shade = std::max(0.05f, light) * (ruined ? 0.72f : 1.0f);
				const float warmth = game->GlowAt(x, y) * 0.3f;
				for (int plank = 0; plank < 3; ++plank)
				{
					const float* wood = ((row * 3 + plank) % 2 == 0) ? kWood : kWoodDark;
					const Color color = { Mix(wood[0], kFlame[0], warmth) * shade,
					                      Mix(wood[1], kFlame[1], warmth) * shade,
					                      Mix(wood[2], kFlame[2], warmth) * shade, 1.0f };
					r->DrawRoundRect(context.ToRenderX(x), context.ToRenderY(top + row * tile + (plank + 0.5f) * tile / 3.0f),
					                 tile, tile / 3.0f - 1.0f, 0.5f, color);
				}
			}
		}

		const std::vector<FurnitureSpot>& spots = game->InteriorOf(house);
		const float flicker = 0.8f + 0.2f * std::sin(context.time * 7.3f + centerX * 0.21f)
		                    + 0.08f * std::sin(context.time * 13.1f);

		if (models3D)
		{
			ModelRenderer& models = *context.models;

			// 벽 — 한 칸에 한 토막. 앞벽은 허리 아래만, 문 칸은 비운다
			if (const ModelAsset* segment = models.FurnitureAsset(Furniture::Wall))
			{
				auto place = [&](float x, float y, float yaw, float cut)
				{
					ModelParams params;
					params.shade = game->StructureShade(x, y) * (ruined ? 0.8f : 1.0f);
					params.warmth = game->GlowAt(x, y) * 0.3f;
					params.cutHeight = cut;
					models.SubmitStatic(segment, models.ActorMatrix(x, y, yaw, 1.0f), params);
				};
				const float kPi = 3.14159265f;
				for (int column = 0; column < room.width; ++column)
				{
					const float x = left + (column + 0.5f) * tile;
					place(x, top + wall * 0.5f, 0.0f, 100.0f);
					if (column != room.doorTile)
					{
						place(x, bottom - wall * 0.5f, 0.0f, Interior::kFrontWallCut);
					}
				}
				for (int row = 0; row < room.depth; ++row)
				{
					const float y = top + (row + 0.5f) * tile;
					// 앞쪽 두 칸은 낮춘다 — 앞모서리의 벽이 방 안 사람을 가리지 않게
					const float cut = (row >= room.depth - 2) ? Interior::kFrontWallCut + 0.35f : 100.0f;
					place(left + wall * 0.5f, y, kPi * 0.5f, cut);
					place(right - wall * 0.5f, y, kPi * 0.5f, cut);
				}
			}

			// 가구. 이불과 깔개는 그 집 사람의 직업 빛깔, 빈집은 바랜 천. 뒤진 것은 조금 어둡다
			ModelParams base;
			base.cutHeight = 100.0f;
			base.colors.clothMainOverride = true;
			const float faded[3] = { 0.46f, 0.42f, 0.36f };
			const float* tint = faded;
			if (const VillagerActor* owner = game->HouseOwner(World::HouseKey(house)))
			{
				tint = owner->IsRescued() ? kCloak : ProfessionOf(owner->GetProfession()).tint;
			}
			for (int k = 0; k < 3; ++k)
			{
				base.colors.clothMainRgb[k] = tint[k];
			}
			for (size_t i = 0; i < spots.size(); ++i)
			{
				const FurnitureSpot& spot = spots[i];
				const ModelAsset* asset = models.FurnitureAsset(spot.kind);
				if (asset == NULL)
				{
					continue;
				}
				const float x = centerX + spot.x * tile;
				const float y = centerY + spot.z * tile;
				ModelParams item = base;
				item.shade = game->StructureShade(x, y) * (game->IsSearched(house, static_cast<int>(i)) ? 0.62f : 1.0f);
				item.warmth = 0.12f + game->GlowAt(x, y) * 0.3f;
				item.emissiveScale = flicker;
				models.SubmitStatic(asset, models.ActorMatrix(x, y, spot.yaw, 1.0f), item);
			}
			return;
		}

		// ── 2D ── 위에서 내려다본 가구와 벽
		for (int pass = 0; pass < 2; ++pass)
		{
			for (size_t i = 0; i < spots.size(); ++i)
			{
				const FurnitureSpot& spot = spots[i];
				if (spot.blocks != (pass == 1))
				{
					continue;
				}
				const float wx = centerX + spot.x * tile;
				const float wy = centerY + spot.z * tile;
				const float shade = std::max(0.08f, game->StructureShade(wx, wy))
				                  * (game->IsSearched(house, static_cast<int>(i)) ? 0.62f : 1.0f);
				float rgb[3];
				Interior::FlatColor(spot.kind, rgb);
				const float x = context.ToRenderX(wx);
				const float y = context.ToRenderY(wy);
				r->DrawRoundRect(x, y, spot.halfX * 2.0f * tile, spot.halfZ * 2.0f * tile, 2.0f, Tint(rgb, shade),
				                 -spot.yaw * ((std::fabs(std::sin(spot.yaw)) > 0.5f) ? 0.0f : 1.0f));
				if (spot.kind == Furniture::Hearth)
				{
					r->DrawCircle(x, y, 4.5f * flicker, Tint(kFlame, 1.0f), 0.8f);
					r->DrawCircle(x, y, 2.2f * flicker, Tint(kFlameCore, 1.0f), 1.0f);
				}
			}
		}

		const Color stone = Tint(kStone, std::max(0.4f, game->StructureShade(centerX, centerY)) * 1.4f);
		auto block = [&](float x0, float y0, float x1, float y1)
		{
			if (x1 - x0 <= 0.0f || y1 - y0 <= 0.0f)
			{
				return;
			}
			r->DrawRoundRect(context.ToRenderX((x0 + x1) * 0.5f), context.ToRenderY((y0 + y1) * 0.5f),
			                 x1 - x0, y1 - y0, 1.0f, stone);
		};
		block(left, top, right, top + wall);
		block(left, top, left + wall, bottom);
		block(right - wall, top, right, bottom);
		block(left, bottom - wall, doorX - tile * 0.5f, bottom);
		block(doorX + tile * 0.5f, bottom - wall, right, bottom);
	}
}

GroundActor::GroundActor()
	: Actor("Ground")
{
	SetLayer(Layer::Ground);
}

void GroundActor::OnDraw(const DrawContext& context) const
{
	const Game* game = context.game;
	Renderer* renderer = context.renderer;
	const World& world = game->GetWorld();

	// 집 안 — 카메라는 방 띠에 있다. 바깥 땅 대신 그 방을 그린다
	if (const World::House* house = game->PlayerHouse())
	{
		renderer->SetTag(DrawTag::House);
		DrawPocket(context, *house);
		return;
	}

	const float halfWidth = context.windowWidth * 0.5f;
	const float halfHeight = context.windowHeight * 0.5f;
	const float worldLeft = context.cameraX - halfWidth;
	const float worldRight = context.cameraX + halfWidth;
	const float worldTop = context.cameraY - halfHeight;
	const float worldBottom = context.cameraY + halfHeight;

	const int firstTileX = FloorToInt(worldLeft / kTileSize);
	const int lastTileX  = FloorToInt(worldRight / kTileSize);
	const int firstTileY = FloorToInt(worldTop / kTileSize);
	const int lastTileY  = FloorToInt(worldBottom / kTileSize);

	// ── 안개 층 ──
	// 배경색 자체가 연기다. 땅을 아주 어둡게 깔아 길과 광장의 윤곽만 남긴다.
	// 되찾은 구역 안에서는 이 하한이 종탑의 밝기까지 올라간다.
	for (int tileY = firstTileY; tileY <= lastTileY; ++tileY)
	{
		for (int tileX = firstTileX; tileX <= lastTileX; ++tileX)
		{
			const float worldX = TileToWorld(tileX);
			const float worldY = TileToWorld(tileY);
			const float brightness = std::max(kFogBrightness, game->BeaconBrightness(worldX, worldY));

			float ground[3];
			GroundColor(world.TileAt(tileX, tileY), tileX, tileY, ground);

			renderer->DrawSolidRect(context.ToRenderX(worldX), context.ToRenderY(worldY),
			                        0.0f, static_cast<float>(kTileSize),
			                        ground[0] * brightness,
			                        ground[1] * brightness,
			                        ground[2] * brightness,
			                        1.0f);
		}
	}

	// ── 조명 층 ──
	// 안개나 종탑 불빛보다 밝은 칸만 다시 그린다.
	// 안개 층과 따로 세야 어느 쪽이 무거운지 보인다.
	renderer->SetTag(DrawTag::GroundLight);

	const LightGrid& light = game->GetLight();
	const int firstCellX = light.CellOf(worldLeft);
	const int lastCellX  = light.CellOf(worldRight);
	const int firstCellY = light.CellOf(worldTop);
	const int lastCellY  = light.CellOf(worldBottom);

	for (int cellY = firstCellY; cellY <= lastCellY; ++cellY)
	{
		for (int cellX = firstCellX; cellX <= lastCellX; ++cellX)
		{
			const float dynamic = light.Brightness(cellX, cellY);
			if (dynamic < kFogBrightness)
			{
				continue;
			}

			const float worldX = (cellX + 0.5f) * kLightCell;
			const float worldY = (cellY + 0.5f) * kLightCell;

			const float floorLevel = std::max(kFogBrightness, game->BeaconBrightness(worldX, worldY));
			if (dynamic <= floorLevel + 0.01f)
			{
				continue;
			}

			const int tileX = FloorToInt(worldX / kTileSize);
			const int tileY = FloorToInt(worldY / kTileSize);
			float ground[3];
			GroundColor(world.TileAt(tileX, tileY), tileX, tileY, ground);

			// 불이 직접 비추는 곳은 따뜻하게, 남은 발자국은 차갑게 식어간다.
			const float warmth = light.Glow(cellX, cellY) * 0.35f;

			renderer->DrawSolidRect(
				context.ToRenderX(worldX), context.ToRenderY(worldY), 0.0f, kLightCell,
				Mix(ground[0], kFlame[0], warmth) * dynamic,
				Mix(ground[1], kFlame[1], warmth) * dynamic,
				Mix(ground[2], kFlame[2], warmth) * dynamic,
				1.0f);
		}
	}

	// ── 수관 층 ──
	// 깊은 숲(kWoods)은 나무 액터 대신 여기서 둥근 수관을 겹쳐 그린다.
	// 조명 층 위에 그려야 등불이 숲 가장자리를 비출 때 네모난 빛 칸이 수관을
	// 덮지 않는다. 밝기는 집·나무와 같은 규칙(StructureShade)을 따른다 —
	// 연기 너머로 숲의 윤곽은 희미하게 보이되, 불을 비춰야 또렷해진다.
	renderer->SetTag(DrawTag::Canopy);
	for (int tileY = firstTileY; tileY <= lastTileY + 1; ++tileY)
	{
		for (int tileX = firstTileX - 1; tileX <= lastTileX + 1; ++tileX)
		{
			if (world.TileAt(tileX, tileY) != World::kWoods)
			{
				continue;
			}
			const float worldX = TileToWorld(tileX);
			const float worldY = TileToWorld(tileY);
			DrawCanopy(renderer, context.ToRenderX(worldX), context.ToRenderY(worldY), tileX, tileY,
			           game->StructureShade(worldX, worldY) * 0.85f,
			           game->GlowAt(worldX, worldY) * 0.25f);
		}
	}
}

// ═══ 울타리 ═══════════════════════════════════════════════════════
// 울타리 한 칸이 액터 하나다. 집과 나무처럼 서 있는 것이라 사람과 앞뒤를
// 다퉈야 하기 때문이다 — 남쪽 울타리 바로 뒤에 선 사람은 울타리에 가린다.
WallActor::WallActor(const World::Wall& wall)
	: Actor("Wall")
	, m_Wall(wall)
{
	SetPosition(TileToWorld(wall.tileX), TileToWorld(wall.tileY));
}

void WallActor::OnDraw(const DrawContext& context) const
{
	const Game* game = context.game;

	// 되찾은 마을이면 문 기둥에 불이 켜진다. 종탑 불빛 안에 있는가로 판단한다.
	const bool lit = m_Wall.post && game->BeaconBrightness(WorldX(), WorldY()) > 0.3f;

	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();

		// 어떤 조각인가. 돌 성벽의 문 기둥에는 굵은 모서리 기둥을 쓴다(문 기둥 모델은 나무 울타리의 것이다).
		const char* kind = m_Wall.stone ? ((m_Wall.corner || m_Wall.post) ? "StoneCorner" : "Stone")
		                                : (m_Wall.corner ? "FenceCorner" : (m_Wall.post ? "GatePost" : "Fence"));
		const ModelAsset* body = m_Body.Get(models, [&]() { return library.WallMesh(kind); });
		if (body != NULL)
		{
			if (models.IsVisible(WorldX(), WorldY(), 0.8f, 1.8f))
			{
				// 북 · 남쪽은 X로, 서 · 동쪽은 Z로 뻗는다. 기둥의 등은 마을 안쪽(모델의 +Z)을 보게 돌린다.
				const float kPi = 3.14159265f;
				const float yaw[4] = { 0.0f, kPi, kPi * 0.5f, -kPi * 0.5f };
				const Mat4 place = models.ActorMatrix(WorldX(), WorldY(), yaw[m_Wall.side & 3], 1.0f);

				ModelParams params;
				params.shade = game->StructureShade(WorldX(), WorldY());
				params.warmth = game->GlowAt(WorldX(), WorldY()) * 0.3f;
				models.SubmitStatic(body, place, params);

				if (lit && !m_Wall.stone)
				{
					const ModelAsset* lantern = m_Lantern.Get(models, [&]() { return library.WallMesh("GateLantern"); });
					if (lantern != NULL)
					{
						ModelParams lamp = params;
						lamp.emissiveScale = 0.85f + 0.15f * std::sin(context.time * 9.0f + WorldX() * 0.37f);
						models.SubmitStatic(lantern, place, lamp);
					}
				}
			}
			return;
		}
	}

	DrawWall(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()), m_Wall,
	         game->StructureShade(WorldX(), WorldY()),
	         game->GlowAt(WorldX(), WorldY()) * 0.3f, lit, context.time);
}

// ═══ 집 ═══════════════════════════════════════════════════════════
HouseActor::HouseActor(const World::House& house)
	: Actor("House")
	, m_House(house)
{
	// 자리는 앞벽의 아래 모서리. 집은 거기서 위로 자란다.
	SetPosition(static_cast<float>(house.tileX * kTileSize),
	            static_cast<float>((house.tileY + house.depth) * kTileSize));
}

// 3D 모델로 그린다. 그릴 수 없으면 false — 예전의 2D 그림으로 그려야 한다.
bool HouseActor::DrawModel(const DrawContext& context) const
{
	if (context.models == NULL || !context.models->Enabled())
	{
		return false;
	}
	ModelRenderer& models = *context.models;
	const ModelLibrary& library = *models.Library();
	const Game* game = context.game;
	const bool ruined = game->IsRuined(m_House);

	const StaticModel& bodyModel = ruined ? m_BodyRuined : m_Body;
	const ModelAsset* body = bodyModel.Get(models, [&]()
	{
		return library.HouseMesh(m_House.width, m_House.depth, ruined);
	});
	if (body == NULL)
	{
		return false;
	}

	// 모델의 원점은 집이 차지한 칸들의 가운데다
	const float tile = static_cast<float>(kTileSize);
	const float centerX = m_House.tileX * tile + m_House.width * tile * 0.5f;
	const float centerY = m_House.tileY * tile + m_House.depth * tile * 0.5f;
	const float reach = std::max(m_House.width, m_House.depth) * 0.5f + 0.9f;
	if (!models.IsVisible(centerX, centerY, reach, 3.8f))
	{
		return true;   // 화면 밖 — 그릴 것이 없다
	}

	const float frontY = WorldY() - tile * 0.5f;
	const bool lived = game->BeaconBrightness(centerX, frontY) > 0.0f;

	// 땅에 드리운 그림자(2D). 모델 아래에 깔린다.
	const Color shadow = { 0.0f, 0.0f, 0.0f, 0.38f };
	context.renderer->DrawEllipse(context.ToRenderX(centerX), context.ToRenderY(centerY),
	                              m_House.width * tile * 0.62f, m_House.depth * tile * 0.55f,
	                              shadow, 0.0f, 0.0f, 6.0f);

	ModelParams params;
	params.colors.roof = m_House.style;                    // 0 기와 · 1 청석 · 2 초가
	params.colors.windowsLit = lived && !ruined;           // 되찾은 마을의 집에는 사람이 돌아와 창에 불이 켜진다
	// 낮에는 창이 은은하고, 밤에는 집집마다 불을 밝힌다
	const float night = game->IsNight() ? 1.0f : 0.55f;
	params.windowFlicker = (0.85f + 0.15f * std::sin(context.time * 2.3f + centerX * 0.1f)) * night;
	params.shade = game->StructureShade(centerX, frontY);
	params.warmth = game->GlowAt(centerX, frontY) * 0.3f;

	const Mat4 place = models.ActorMatrix(centerX, centerY, 0.0f, 1.0f);

	models.SubmitStatic(body, place, params);

	// 문은 따로 그린다. 앞벽 바깥면의 문 자리에 놓는다
	const StaticModel& doorModel = ruined ? m_DoorRuined : m_Door;
	const ModelAsset* door = doorModel.Get(models, [&]() { return library.DoorMesh(ruined); });
	if (door != NULL)
	{
		const Vec3 offset = ModelLibrary::DoorOffset(m_House.width, m_House.depth, m_House.door);
		models.SubmitStatic(door, models.ActorMatrix(centerX + offset.x * tile, centerY + offset.z * tile, 0.0f, 1.0f), params);
	}

	return true;
}

void HouseActor::OnDraw(const DrawContext& context) const
{
	if (DrawModel(context))
	{
		return;
	}

	const float left = WorldX();
	const float bottom = WorldY();
	const float frontX = left + m_House.width * kTileSize * 0.5f;
	const float frontY = bottom - kTileSize * 0.5f;

	// 되찾은 마을의 집에는 사람이 돌아와 창에 불이 켜진다.
	const bool lived = context.game->BeaconBrightness(frontX, frontY) > 0.0f;

	World::House shown = m_House;
	shown.ruined = context.game->IsRuined(m_House);
	DrawHouse(context.renderer, context.ToRenderX(left), context.ToRenderY(bottom), shown,
	          context.game->StructureShade(frontX, frontY),
	          context.game->GlowAt(frontX, frontY) * 0.3f, lived, context.time);
}

// ═══ 나무 ═════════════════════════════════════════════════════════
TreeActor::TreeActor(const World::Tree& tree)
	: Actor("Tree")
	, m_Tree(tree)
{
	// 밑동이 칸 한가운데보다 조금 아래에 있어야 앞뒤 정렬이 자연스럽다.
	SetPosition(TileToWorld(tree.tileX), TileToWorld(tree.tileY) + 6.0f);
}

void TreeActor::OnDraw(const DrawContext& context) const
{
	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();
		const ModelAsset* asset = m_Model.Get(models, [&]()
		{
			return library.TreeMesh(m_Tree.kind, m_Tree.tileX, m_Tree.tileY);
		});
		if (asset != NULL)
		{
			// 좌표로 크기와 돌아선 방향을 정해 숲이 똑같아 보이지 않게 한다(2D 나무와 같은 해시)
			const unsigned int hash = PropHash(m_Tree.tileX * 7 + 3, m_Tree.tileY * 13 + 1);
			const float size = 0.85f + static_cast<float>(hash % 30u) / 100.0f;
			if (models.IsVisible(WorldX(), WorldY(), asset->radius * size, asset->height * size))
			{
				const Color shadow = { 0.0f, 0.0f, 0.0f, 0.38f };
				context.renderer->DrawEllipse(context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
				                              13.0f * size, 4.5f * size, shadow, 0.0f, 0.0f, 3.0f);

				ModelParams params;
				params.shade = context.game->StructureShade(WorldX(), WorldY());
				params.warmth = context.game->GlowAt(WorldX(), WorldY()) * 0.3f;
				const float yaw = static_cast<float>((hash >> 8) % 628u) * 0.01f;
				models.SubmitStatic(asset, models.ActorMatrix(WorldX(), WorldY(), yaw, size), params);
			}
			return;
		}
	}

	DrawTree(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()), m_Tree,
	         context.game->StructureShade(WorldX(), WorldY()),
	         context.game->GlowAt(WorldX(), WorldY()) * 0.3f, context.time);
}

// ═══ 떨어져 있는 물건 ═════════════════════════════════════════════
PropActor::PropActor(const World::Prop& prop)
	: Actor("Prop")
	, m_Prop(prop)
{
	SetPosition(TileToWorld(prop.tileX), TileToWorld(prop.tileY));
}

void PropActor::OnDraw(const DrawContext& context) const
{
	// 사물은 사람과 달리 안개 속에서 보이지 않는다. 불을 가져가야 드러난다.
	const float brightness = context.game->TotalBrightness(WorldX(), WorldY());
	if (brightness < kRevealAt)
	{
		return;
	}

	// 밝기 문턱을 막 넘긴 것은 희미하게, 충분히 밝으면 또렷하게.
	const float reveal = std::min(1.0f, (brightness - kRevealAt) / 0.35f);

	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();
		const ModelAsset* asset = m_Model.Get(models, [&]() { return library.WorldPropMesh(m_Prop.kind); });
		if (asset != NULL)
		{
			if (models.IsVisible(WorldX(), WorldY(), asset->radius, asset->height))
			{
				ModelParams params;
				params.shade = 0.45f + 0.55f * std::max(0.0f, reveal);   // 문턱을 막 넘었으면 어둑하게
				models.SubmitStatic(asset, models.ActorMatrix(WorldX(), WorldY(), 0.0f, 1.0f), params);
			}
			return;
		}
	}

	DrawProp(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
	         m_Prop, std::max(0.0f, reveal));
}

// ═══ 종탑 ═════════════════════════════════════════════════════════
TowerActor::TowerActor(int regionX, int regionY, float worldX, float worldY)
	: Actor("Tower")
	, m_RegionX(regionX)
	, m_RegionY(regionY)
{
	SetPosition(worldX, worldY);
}

// 종을 당기는 사람이 서는 자리와, 그 사람이 마주 보는 탑(모델의 앞면 바로 앞)
namespace
{
	const float kKeeperAcross = 0.30f;   // 탑 가운데에서 오른쪽으로(타일). 종에서 내려온 밧줄 자리
	const float kKeeperFront = 1.55f;    // 탑 가운데에서 앞(남쪽)으로(타일)
}

void TowerActor::OnUpdate(const ActorContext& context)
{
	// 울린 종탑에 남아 종을 당기는 사람. 서 있기만 해서 몸짓만 흘려 준다.
	if (!m_Keeper.Ready())
	{
		m_Keeper.SetLook(context.game->Models(), "BellKeeper");
	}
	if (m_Keeper.Ready())
	{
		m_Keeper.Update(context.deltaSeconds, WorldX() + kKeeperAcross * kTileSize,
		                WorldY() + kKeeperFront * kTileSize, true, WorldX(), WorldY());
	}
}

// 3D 모델로 그린다. 그릴 수 없으면 false — 예전의 2D 그림으로 그려야 한다.
bool TowerActor::DrawModel(const DrawContext& context, const Regions::Region& region) const
{
	if (context.models == NULL || !context.models->Enabled())
	{
		return false;
	}
	ModelRenderer& models = *context.models;
	const ModelLibrary& library = *models.Library();
	const std::vector<ModelLibrary::BellPart>& parts = library.BellParts();
	if (parts.empty())
	{
		return false;
	}
	if (!models.IsVisible(WorldX(), WorldY(), 1.8f, 7.2f))
	{
		return true;
	}

	const float tile = static_cast<float>(kTileSize);
	const bool ringing = context.game->IsRingingAt(m_RegionX, m_RegionY);
	const float progress = context.game->RingProgress();

	// 침묵한 종탑도 연기 너머로는 어렴풋이 보인다. 울린 종탑은 돌이 종의 불빛을 받아 따뜻하다.
	ModelParams params;
	params.shade = region.rung ? 1.0f : 0.55f;
	params.warmth = region.rung ? 0.22f : 0.0f;
	params.colors.windowsLit = region.rung;   // 울린 종루는 안이 불빛으로 차 있다
	params.windowFlicker = 0.85f + 0.15f * std::sin(context.time * 2.3f);

	DrawShadow(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()), 42.0f, 0.4f);

	for (size_t i = 0; i < parts.size() && i < 3; ++i)
	{
		const ModelMesh* mesh = parts[i].mesh;
		const ModelAsset* asset = m_Parts[i].Get(models, [&]() { return mesh; });
		if (asset == NULL)
		{
			continue;
		}

		// 종은 축에 매달려 좌우로 흔들린다. 당기는 중이면 당긴 만큼 크게. 울린 종은 멀리서도 보이게 빛난다.
		const std::string& name = mesh->name;
		const bool bell = name.size() >= 5 && name.compare(name.size() - 5, 5, "_Bell") == 0;
		const float originX = WorldX() + parts[i].origin.x * tile;
		const float originY = WorldY() + parts[i].origin.z * tile;
		Mat4 place = models.ActorMatrix(originX, originY, 0.0f, 1.0f, parts[i].origin.y);

		ModelParams partParams = params;
		if (bell)
		{
			const float swing = ringing ? std::sin(context.time * 9.0f) * 0.35f * progress : 0.0f;
			place = place * Mat4::RotationZ(swing);
			partParams.glow = region.rung ? kGlowBell : 0.0f;
		}
		models.SubmitStatic(asset, place, partParams);
	}

	if (!region.rung)
	{
		// 까마귀 떼. 아직 침묵한 종탑의 표식이다. 처마 끝에 앉는다.
		struct Perch { float x; float z; float yaw; };
		const Perch perches[3] = { { -0.80f, 1.00f, 2.9f }, { 0.55f, 1.08f, -0.4f }, { -1.02f, -0.10f, -1.6f } };
		const ModelAsset* crow = m_Crow.Get(models, [&]() { return library.FindMesh("Crt_Crow_Perched"); });
		if (crow != NULL)
		{
			ModelParams crowParams;
			crowParams.shade = params.shade;
			for (int i = 0; i < 3; ++i)
			{
				models.SubmitStatic(crow, models.ActorMatrix(WorldX() + perches[i].x * tile,
				                                             WorldY() + perches[i].z * tile,
				                                             perches[i].yaw, 1.0f, 5.08f), crowParams);
			}
		}
	}
	else
	{
		// 종탑에 남아 종을 울리는 사람. 밧줄을 쥐고 탑을 마주 본다.
		m_Keeper.Draw(models, WorldX() + kKeeperAcross * tile, WorldY() + kKeeperFront * tile, m_Keeper.MakeParams());
	}

	// 종을 당기는 중이면 탑 꼭대기 위로 불씨 눈금이 찬다(2D — 모델 위로 솟은 자리에)
	if (ringing)
	{
		const float x = context.ToRenderX(WorldX());
		const float y = context.ToRenderY(WorldY()) + models.ScreenHeight(6.95f) + 14.0f;
		const int pips = 8;
		const int filled = static_cast<int>(progress * pips + 0.5f);
		for (int i = 0; i < pips; ++i)
		{
			const bool lit = i < filled;
			context.renderer->DrawCircle(x - 28.0f + i * 8.0f, y, lit ? 3.0f : 2.2f,
			                             lit ? Tint(kFlame) : Tint(kStoneDark, 0.8f),
			                             lit ? kGlowGauge : 0.0f);
		}
	}
	return true;
}

void TowerActor::OnDraw(const DrawContext& context) const
{
	// 구역의 상태는 Regions가 들고 있다. 울렸는지 매 프레임 물어본다.
	const Regions::Region region = context.game->GetRegions().At(m_RegionX, m_RegionY);
	if (DrawModel(context, region))
	{
		return;
	}
	DrawTower(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()), region,
	          context.game->RingProgress(), context.game->IsRingingAt(m_RegionX, m_RegionY),
	          context.time);
}

// ═══ 굳어 있는 사람 ═══════════════════════════════════════════════
SleeperActor::SleeperActor(int regionX, int regionY, float worldX, float worldY)
	: Actor("Sleeper")
	, m_RegionX(regionX)
	, m_RegionY(regionY)
{
	SetPosition(worldX, worldY);
}

void SleeperActor::OnUpdate(const ActorContext& context)
{
	Game* game = context.game;
	Regions::Region region = game->GetRegions().At(m_RegionX, m_RegionY);

	// 따라나섰으면 이 자리에는 더 이상 아무도 없다.
	if (region.woken)
	{
		Destroy();
		return;
	}

	// 불을 비추고 있는 동안 조금씩 생기를 되찾는다. 등불은 내가 선 자리만
	// 밝히므로, 자리를 뜨면 다시 식기 시작한다. 그래서 데려가려면 말을 걸어
	// 따라오게 하는 수밖에 없다.
	const float brightness = game->TotalBrightness(WorldX(), WorldY());
	float warmth = region.warmth;
	warmth += (brightness >= kRevealAt)
		? context.deltaSeconds / kReviveSeconds
		: -context.deltaSeconds / kChillSeconds;
	warmth = std::max(0.0f, std::min(1.0f, warmth));

	if (warmth != region.warmth)
	{
		game->GetRegions().SetWarmth(m_RegionX, m_RegionY, warmth);
	}

	// 3D 몸짓. 생기가 돌아올수록 숨을 쉬고, 다 굳었으면 멈춰 있다. 플레이어 쪽을 본다.
	if (!m_Model.Ready())
	{
		m_Model.SetLook(game->Models(), ModelKeys::ForPerk(Perks::Wrap(static_cast<int>(region.personSeed))));
	}
	if (m_Model.Ready())
	{
		m_Model.Update(context.deltaSeconds, WorldX(), WorldY(), true, game->PlayerX(), game->PlayerY(), warmth);
	}
}

void SleeperActor::OnDraw(const DrawContext& context) const
{
	const Regions::Region region = context.game->GetRegions().At(m_RegionX, m_RegionY);
	const float facing = (context.game->PlayerX() >= WorldX()) ? 1.0f : -1.0f;

	// 3D 모델이 있으면 몸은 그것이 그린다. 굳은 만큼 색이 빠져 있다.
	if (context.models != NULL && context.models->Enabled() && m_Model.Ready())
	{
		const float x = context.ToRenderX(WorldX());
		const float y = context.ToRenderY(WorldY());
		DrawShadow(context.renderer, x, y, 10.0f);

		ModelParams params = m_Model.MakeParams();
		params.colors.darkness = 1.0f - region.warmth;
		if (m_Model.Draw(*context.models, WorldX(), WorldY(), params))
		{
			// 생기가 다 차면 머리 위에 불씨가 떠오른다. 말을 걸 수 있다는 뜻이다.
			if (region.warmth >= 1.0f)
			{
				const float hover = y + context.models->ScreenHeight(1.5f * m_Model.Look()->scale)
				                  + std::sin(context.time * 3.0f) * 1.5f;
				context.renderer->DrawRoundRect(x, hover, 4.6f, 4.6f, 1.0f, Tint(kFlame), 0.7854f, kGlowSpark);
				context.renderer->DrawCircle(x, hover, 1.2f, Tint(kFlameCore), kGlowSpark * 1.5f);
			}
			return;
		}
	}

	// 말을 거는 동안에는 생기와 상관없이 일어서서 마주 본다.
	DrawSleeper(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
	            region.warmth, context.game->IsTalkingWith(m_RegionX, m_RegionY), facing, context.time);
}

// ═══ 횃불 ═════════════════════════════════════════════════════════
TorchActor::TorchActor(float worldX, float worldY)
	: Actor("Torch")
	, m_Seed(worldX * 0.017f + worldY * 0.029f)
{
	SetPosition(worldX, worldY);
}

void TorchActor::OnDraw(const DrawContext& context) const
{
	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();
		const ModelAsset* asset = m_Model.Get(models, [&]() { return library.FindMesh("Prp_Torch"); });
		if (asset != NULL)
		{
			if (models.IsVisible(WorldX(), WorldY(), asset->radius, asset->height))
			{
				ModelParams params;
				params.emissiveScale = 0.85f + 0.15f * std::sin(context.time * 11.0f + m_Seed * 7.0f);
				models.SubmitStatic(asset, models.ActorMatrix(WorldX(), WorldY(), 0.0f, 1.0f), params);
			}
			return;
		}
	}

	DrawTorch(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
	          context.time, m_Seed);
}

bool TorchActor::GetLight(float& radius, bool& leavesTrail) const
{
	// 화톳불보다 작게 비추지만 꺼지지 않는다
	radius = 95.0f;
	leavesTrail = false;
	return true;
}

// ═══ 장식 ═════════════════════════════════════════════════════════
DecorActor::DecorActor(Decor kind, float worldX, float worldY, const float tint[3], unsigned int seed)
	: Actor("Decor")
	, m_Kind(kind)
	, m_Seed(seed)
{
	SetPosition(worldX, worldY);
	m_Tint[0] = tint[0];
	m_Tint[1] = tint[1];
	m_Tint[2] = tint[2];
}

void DecorActor::OnDraw(const DrawContext& context) const
{
	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();
		const ModelAsset* asset = m_Model.Get(models, [&]() { return library.DecorMesh(static_cast<int>(m_Kind)); });
		if (asset != NULL)
		{
			if (models.IsVisible(WorldX(), WorldY(), asset->radius, asset->height))
			{
				ModelParams params;
				params.colors.clothMainOverride = true;   // 간판 · 깃발 · 화분의 천은 그 사람의 빛깔
				for (int k = 0; k < 3; ++k)
				{
					params.colors.clothMainRgb[k] = m_Tint[k];
				}
				params.shade = context.game->StructureShade(WorldX(), WorldY());
				params.warmth = context.game->GlowAt(WorldX(), WorldY()) * 0.3f;
				models.SubmitStatic(asset, models.ActorMatrix(WorldX(), WorldY(), 0.0f, 1.0f), params);
			}
			return;
		}
	}

	DrawDecor(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()), m_Kind, m_Tint,
	          context.game->StructureShade(WorldX(), WorldY()),
	          context.game->GlowAt(WorldX(), WorldY()) * 0.3f, context.time, m_Seed);
}

bool DecorActor::GetLight(float& radius, bool& leavesTrail) const
{
	// 등 기둥만 빛난다
	if (m_Kind != Decor::Lantern)
	{
		return false;
	}
	radius = 70.0f;
	leavesTrail = false;
	return true;
}

// ═══ 화톳불 ═══════════════════════════════════════════════════════
FireActor::FireActor(float worldX, float worldY, float radius)
	: Actor("Bonfire")
	, m_Radius(radius)
	, m_Seed(worldX * 0.013f + worldY * 0.021f)
{
	SetPosition(worldX, worldY);
}

void FireActor::OnDraw(const DrawContext& context) const
{
	if (context.models != NULL && context.models->Enabled())
	{
		ModelRenderer& models = *context.models;
		const ModelLibrary& library = *models.Library();
		const ModelAsset* asset = m_Model.Get(models, [&]() { return library.FindMesh("Prp_Campfire"); });
		if (asset != NULL)
		{
			if (models.IsVisible(WorldX(), WorldY(), asset->radius, asset->height))
			{
				// 불에 그은 땅(2D)과 일렁이는 불꽃
				const Color scorch = { 0.0f, 0.0f, 0.0f, 0.45f };
				context.renderer->DrawEllipse(context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
				                              15.0f, 5.5f, scorch, 0.0f, 0.0f, 2.5f);

				ModelParams params;
				params.emissiveScale = 0.8f + 0.2f * std::sin(context.time * 10.0f + m_Seed * 5.0f)
				                     + 0.1f * std::sin(context.time * 17.0f + m_Seed);
				models.SubmitStatic(asset, models.ActorMatrix(WorldX(), WorldY(), 0.0f, 1.0f), params);
			}
			return;
		}
	}

	DrawBonfire(context.renderer, context.ToRenderX(WorldX()), context.ToRenderY(WorldY()),
	            context.time, m_Seed);
}

bool FireActor::GetLight(float& radius, bool& leavesTrail) const
{
	// 화톳불은 그 자리에 계속 있으므로 발자국을 남길 필요가 없다.
	radius = m_Radius;
	leavesTrail = false;
	return true;
}

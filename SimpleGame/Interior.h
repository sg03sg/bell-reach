#pragma once

#include <vector>

#include "World.h"

//
// 집 안 — 문으로 들어가면 옮겨 가는 넓은 방과 그 안의 가구.
//
// 바깥의 집은 작다(3x2 ~ 4x3칸). 문으로 걸어 들어가면 월드 먼 곳에 집마다 하나씩 있는 방(주머니 공간)으로
// 옮겨 간다. 방은 집의 두 배쯤이다(8x6 ~ 10x8칸) — 바깥은 작고 안은 넓다. 자리는 Game::PocketRect가 정한다.
//
// 가구 배치는 집의 좌표로 늘 같게 정해진다. 저장할 것이 없고, 다시 와도 그대로다.
//
//   뒷벽   침대 · 화덕 · 선반 · 나무통
//   옆벽   벤치 / 상자 더미 · 나무통 · 자루
//   가운데 깔개, 한쪽으로 비켜 놓은 식탁과 의자 둘
//   앞쪽   문에서 먼 구석에 궤짝
//
// 문에서 침대 앞까지는 늘 비워 둔다(문 앞 → 침대 앞 높이 → 침대 앞, 두 번 꺾는 길).
// 사람이 떠난 집(종이 울리지 않은 마을)은 화덕이 식고 세간이 뒤엎어져 있고, 무너진 집은 잔해가 쌓여 있다.
//
// 가구 모델은 Int_* 메시가 있으면 그것을, 없으면 상자를 쌓아 만든다(Boxes).
// 좌표는 방 가운데를 원점으로 한 타일 단위다. +x가 오른쪽, +z가 앞(문 쪽, 화면 아래). 바닥 높이는 0이다.
//
enum class Furniture : unsigned char
{
	Bed,
	Table,
	Chair,
	Shelf,
	Hearth,        // 불이 타는 화덕
	HearthCold,    // 식은 화덕
	Rug,
	Barrel,
	Crate,
	Crates,
	Bench,
	Supply,
	Rubble,
	Floor,         // 마룻바닥 한 칸(1x1 타일). 칸마다 깐다 — Layout에는 들어가지 않는다
	Wall,          // 벽 한 칸(길이 1타일, X로 뻗는다). 방 둘레에 깐다 — Layout에는 들어가지 않는다
	Remains,       // 쓰러진 사람(단서) — 바닥에 누운 천 더미와 쪽지
	Scratches,     // 벽에 긁힌 글씨(단서) — 뒷벽 안쪽 면에 붙는다
	Count
};

struct FurnitureSpot
{
	Furniture kind = Furniture::Crate;
	float x = 0.0f;          // 방 가운데에서(타일)
	float z = 0.0f;
	float yaw = 0.0f;        // 0이면 앞을 본다
	float halfX = 0.25f;     // 바닥에 차지하는 반 크기(타일). yaw를 반영한 값
	float halfZ = 0.25f;
	bool blocks = true;      // 몸이 부딪히는가. 깔개 · 의자 · 쓰러진 사람은 false
};

// 방이 어떤 사정인가
enum class RoomStyle : unsigned char
{
	Home,        // 사람이 사는 집 — 화덕이 타고 세간이 제자리에
	Abandoned,   // 사람이 떠난 집 — 화덕이 식고 세간이 뒤엎어져 있다
	Ruined       // 지붕이 내려앉은 집 — 잔해
};

// 방의 크기와 문
struct Room
{
	int width = 8;         // 가로 칸 수
	int depth = 6;         // 세로 칸 수
	int doorTile = 4;      // 앞벽에서 문이 난 칸(왼쪽부터)
	unsigned int hash = 0; // 집 좌표로 늘 같은 값
};

namespace Interior
{
	constexpr int kRoomScale = 4;           // 방의 원점 칸 = 집의 칸 x 4. 이웃 집의 방과 겹치지 않는다
	constexpr int kPocketBandTiles = 40000; // 방들이 놓이는 띠(세로 칸). 걸어서는 닿지 않는 먼 곳
	constexpr float kWall = 0.25f;          // 벽 두께(타일) = 8px
	constexpr float kWallHeight = 1.5f;
	constexpr float kFrontWallCut = 0.5f;   // 앞벽은 이 높이 위를 잘라 그린다 — 방 안이 가리지 않게

	Room RoomOf(const World::House& house);
	float DoorX(const Room& room);          // 앞벽 문의 가운데(방 가운데 기준 타일)

	// 방 하나의 가구
	void Layout(const Room& room, RoomStyle style, std::vector<FurnitureSpot>& out);

	// 사람이 쉬는 자리(침대 앞) · 굳은 사람이 웅크린 자리(식은 화덕 앞)
	void RestSpot(const Room& room, float& x, float& z);
	void SleeperSpot(const Room& room, float& x, float& z);
	// 단서가 놓이는 자리
	FurnitureSpot RemainsSpot(const Room& room);
	FurnitureSpot ScratchesSpot(const Room& room);

	// 뒤져 볼 수 있는 가구인가, 뒤질 때 부르는 이름("선반", "침대 밑" …)
	bool IsSearchable(Furniture kind);
	const char* SpotName(Furniture kind);

	// 상자 하나. (x, y, z)는 바닥 면의 가운데(y가 바닥 높이), size는 전체 크기. 가구 원점 기준 타일 단위
	struct Box
	{
		float x;
		float y;
		float z;
		float sizeX;
		float sizeY;
		float sizeZ;
		const char* material;   // materials.mtl의 재질 이름
	};

	// 상자로 만드는 가구면 그 상자들을 채우고 true
	bool Boxes(Furniture kind, std::vector<Box>& out);
	// 이미 있는 모델을 쓰는 가구면 그 메시 이름, 아니면 NULL
	const char* MeshName(Furniture kind);
	// 가구 전용 모델의 이름(Int_Bed …). 이 메시가 모델 파일에 생기면 상자 대신 그것으로 그린다
	const char* ModelName(Furniture kind);
	// 위에서 내려다본 2D 그림의 색(3D 모델을 끈 때)
	void FlatColor(Furniture kind, float rgb[3]);
}

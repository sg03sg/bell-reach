#include "stdafx.h"
#include "Game.h"

#include "Actors.h"
#include "Art.h"
#include "Input.h"
#include "Professions.h"
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace Art;

//
// 파티 창(P) — 고용한 모험가를 한 사람씩 들여다본다.
//
//   ┌ 파티 ─────────────────────────────────────── 일행 2/5 ┐
//   │ ▌정보                                   ◀  2/5  ▶     │
//   │  ▲   ┌──────────────┐   이름   모험가 · 궁수            │
//   │ [1]  │              │   갈래   [궁수] [원거리]          │
//   │ [2]◀ │   큰 모습     │   출신   1번째 마을               │
//   │ [3]  │              │   계약   2번째 마을까지           │
//   │ [ ]  ├──────────────┤   지갑   …                        │
//   │ [ ]  │ 이름 · 체력   │   체력   ━━━━━━━━━━━━━  72/90      │
//   │  ▼   └──────────────┘   솜씨 · 갈래 설명       [보내기]  │
//   └──────────────────────────────── W S · ↑↓ 고르기 … ─────┘
//
//   · 왼쪽 칸은 언제나 다섯이다. 아무도 없어도 빈칸으로 선다 —
//     몇 자리가 남았는지가 한눈에 보여야 한다.
//   · W S · ↑ ↓(A D · ← →도 같다)로 고르고, 칸이나 화살표를 눌러도 고른다.
//     빈칸도 고를 수 있다. 그러면 어떻게 채우는지를 알려 준다.
//   · "보내기"로 돌려보낸다. 낸 품삯은 돌려받지 못한다.
//   · 열려 있는 동안 세계는 멈춘다(가방 · 지도와 같다).
//
// 동행자(종탑까지 데려가는 사람)는 파티에 세지 않으므로 여기 나오지 않는다.
//
namespace
{
	// ── 창 ──
	const float kPanelWidth = 860.0f;
	const float kPanelHeight = 470.0f;
	const float kPanelCenterY = 6.0f;
	const float kPanelLeft = -kPanelWidth * 0.5f;
	const float kPanelRight = kPanelWidth * 0.5f;
	const float kPanelTop = kPanelCenterY + kPanelHeight * 0.5f;
	const float kPanelBottom = kPanelCenterY - kPanelHeight * 0.5f;
	const float kHeaderHeight = 42.0f;
	const float kTabHeight = 34.0f;
	const float kFooterHeight = 36.0f;
	const float kBodyTop = kPanelTop - kHeaderHeight - kTabHeight;
	const float kBodyBottom = kPanelBottom + kFooterHeight;

	// ── 왼쪽 칸 목록 ── (kMaxParty가 다섯일 때 몸통 높이에 꼭 맞는다)
	const float kColumnWidth = 80.0f;
	const float kSlotX = kPanelLeft + kColumnWidth * 0.5f;
	const float kSlot = 52.0f;
	const float kSlotPitch = 60.0f;
	const float kFirstSlotY = kBodyTop - 36.0f - kSlot * 0.5f;
	const float kArrowRadius = 11.0f;
	const float kArrowUpY = kBodyTop - 17.0f;
	const float kArrowDownY = kFirstSlotY - kSlotPitch * static_cast<float>(kMaxParty - 1) - kSlot * 0.5f - 19.0f;

	// ── 가운데 초상 카드 ──
	const float kCardLeft = kPanelLeft + kColumnWidth + 16.0f;
	const float kCardWidth = 340.0f;
	const float kCardRight = kCardLeft + kCardWidth;
	const float kCardTop = kBodyTop - 14.0f;
	const float kCardBottom = kBodyBottom + 14.0f;
	const float kCardCenterX = (kCardLeft + kCardRight) * 0.5f;
	const float kStripHeight = 64.0f;                    // 카드 아래 이름 띠
	const float kStripTop = kCardBottom + kStripHeight;
	const float kPortraitScale = 6.0f;                   // Art::DrawFigure의 몇 배로 그리는가
	const float kPortraitFeetY = kStripTop + 26.0f;

	// ── 오른쪽 정보 ──
	const float kInfoLeft = kCardRight + 26.0f;
	const float kInfoRight = kPanelRight - 26.0f;
	const float kValueLeft = kInfoLeft + 112.0f;
	const float kRowPitch = 34.0f;
	const float kSkillDrop = 66.0f;                      // 체력 줄에서 솜씨 줄까지

	// ── 정보 머리줄의 넘기기 화살표 ──
	const float kTabY = kPanelTop - kHeaderHeight - kTabHeight * 0.5f;
	const float kTabCenterX = (kInfoLeft + kInfoRight) * 0.5f;
	const float kTabArrowGap = 48.0f;

	// ── 보내기 ──
	const float kButtonWidth = 86.0f;
	const float kButtonHeight = 26.0f;
	const float kButtonX = kInfoRight - kButtonWidth * 0.5f;
	const float kButtonY = kBodyBottom + 24.0f;

	const float kQuarterTurn = 1.5707963f;

	const Color kShade      = { 0.0f, 0.0f, 0.0f, 0.5f };
	const Color kRim        = { 0.42f, 0.36f, 0.24f, 0.6f };
	const Color kPanel      = { 0.035f, 0.038f, 0.050f, 0.96f };
	const Color kBandColor  = { 0.13f, 0.11f, 0.075f, 1.0f };    // 머리 · 발 띠
	const Color kTabColor   = { 0.018f, 0.020f, 0.028f, 1.0f };
	const Color kColumnTint = { 0.020f, 0.022f, 0.030f, 0.7f };
	const Color kCardColor  = { 0.055f, 0.060f, 0.078f, 1.0f };
	const Color kStripColor = { 0.020f, 0.022f, 0.030f, 1.0f };
	const Color kSlotFilled = { 0.075f, 0.080f, 0.100f, 1.0f };
	const Color kSlotVacant = { 0.040f, 0.043f, 0.055f, 1.0f };
	const Color kSlotPicked = { 0.22f, 0.17f, 0.09f, 1.0f };
	const Color kSlotRim    = { 0.22f, 0.22f, 0.26f, 1.0f };
	const Color kSlotHover  = { 0.48f, 0.42f, 0.30f, 1.0f };
	const Color kRowRule    = { 0.20f, 0.21f, 0.25f, 0.8f };
	const Color kHover      = { 0.96f, 0.80f, 0.46f, 1.0f };
	const Color kTitle      = { 0.96f, 0.88f, 0.68f, 1.0f };
	const Color kKey        = { 0.86f, 0.70f, 0.40f, 1.0f };     // 정보 줄의 이름
	const Color kLabel      = { 0.56f, 0.58f, 0.63f, 1.0f };
	const Color kValue      = { 0.93f, 0.93f, 0.95f, 1.0f };
	const Color kVacant     = { 0.36f, 0.38f, 0.43f, 1.0f };
	const Color kBarTrack   = { 0.07f, 0.075f, 0.09f, 1.0f };
	const Color kBarLow     = { 0.85f, 0.25f, 0.20f, 1.0f };
	const Color kArrowFace  = { 0.82f, 0.80f, 0.74f, 1.0f };
	const Color kArrowInk   = { 0.06f, 0.065f, 0.08f, 1.0f };

	std::string Fixed(const char* format, float value)
	{
		char text[32];
		std::snprintf(text, sizeof(text), format, value);
		return std::string(text);
	}

	float SlotY(int index)
	{
		return kFirstSlotY - kSlotPitch * static_cast<float>(index);
	}

	bool Inside(float x, float y, float centerX, float centerY, float halfWidth, float halfHeight)
	{
		return std::fabs(x - centerX) <= halfWidth && std::fabs(y - centerY) <= halfHeight;
	}

	// 마우스가 가리키는 것. 0 ~ kMaxParty-1은 칸이다.
	const int kHitNone = -1;
	const int kHitPrev = 100;
	const int kHitNext = 101;
	const int kHitDismiss = 102;

	int HitAt(float x, float y, bool canDismiss)
	{
		for (int i = 0; i < kMaxParty; ++i)
		{
			if (Inside(x, y, kSlotX, SlotY(i), kSlot * 0.5f, kSlot * 0.5f))
			{
				return i;
			}
		}
		const float reach = kArrowRadius + 4.0f;
		if (Distance(x, y, kSlotX, kArrowUpY) <= reach || Distance(x, y, kTabCenterX - kTabArrowGap, kTabY) <= reach)
		{
			return kHitPrev;
		}
		if (Distance(x, y, kSlotX, kArrowDownY) <= reach || Distance(x, y, kTabCenterX + kTabArrowGap, kTabY) <= reach)
		{
			return kHitNext;
		}
		if (canDismiss && Inside(x, y, kButtonX, kButtonY, kButtonWidth * 0.5f, kButtonHeight * 0.5f))
		{
			return kHitDismiss;
		}
		return kHitNone;
	}

	// 동그란 바탕에 화살촉. rotation 0이면 위를 가리킨다.
	void DrawArrow(Renderer* r, float x, float y, float rotation, bool hot)
	{
		r->DrawCircle(x, y, kArrowRadius, hot ? kHover : kArrowFace);
		r->DrawTriangle(x, y, 10.0f, 7.0f, kArrowInk, rotation);
	}

	// 갈래 이름 같은 짧은 말을 둥근 띠에 얹는다. 띠의 폭을 돌려준다.
	float DrawPill(Renderer* r, const std::string& text, float size, float left, float centerY,
	               const Color& fill, const Color& ink)
	{
		const float width = r->MeasureLabel(text, size) + size * 1.2f;
		const float height = size + 10.0f;
		r->DrawRoundRect(left + width * 0.5f, centerY, width, height, height * 0.5f, fill);
		r->DrawLabel(text, size, left + size * 0.6f, centerY + size * 0.66f, ink);
		return width;
	}

	// 체력 막대. 3할 남짓 아래로 떨어지면 붉게.
	void DrawHealthBar(Renderer* r, float left, float centerY, float width, float height,
	                   float ratio, const Color& tint)
	{
		ratio = std::max(0.0f, std::min(1.0f, ratio));
		r->DrawRoundRect(left + width * 0.5f, centerY, width, height, height * 0.5f, kBarTrack);
		if (ratio > 0.0f)
		{
			r->DrawRoundRect(left + width * ratio * 0.5f, centerY, width * ratio, height, height * 0.5f,
			                 (ratio < 0.35f) ? kBarLow : tint);
		}
	}

	//
	// 모험가의 모습. Art::DrawFigure(바로 선 자세)를 scale배로 키우고, 갈래마다 손에 든 것을 얹는다.
	// (x, y)는 발밑이다. 칸 안의 작은 모습과 카드의 큰 모습이 같은 그림이다.
	//
	void DrawAdventurer(Renderer* r, float x, float y, float s, Calling calling, float alpha)
	{
		const CallingInfo& info = CallingOf(calling);
		const Color body = Tint(info.tint, 1.0f, alpha);
		const Color dark = Tint(info.tint, 0.62f, alpha);
		const Color skin = Tint(kLiving, 1.0f, alpha);
		const Color hair = Tint(kHair, 1.0f, alpha);
		const Color steel = Tint(kSteel, 1.15f, alpha);
		const Color wood = Tint(kWood, 1.0f, alpha);
		const bool hooded = (calling == Calling::Healer || calling == Calling::Mage);

		r->DrawEllipse(x, y, 11.0f * s, 3.0f * s, Color{ 0.0f, 0.0f, 0.0f, 0.35f * alpha }, 0.0f, 0.0f, 1.5f * s);

		// 손에 든 것보다 몸이 뒤에 온다. 방패만 팔 앞에 든다.
		const float torsoY = y + 16.0f * s;
		const float shoulderX = x + 3.0f * s;
		const float shoulderY = torsoY + 4.0f * s;
		const float handX = x + 8.0f * s;
		const float handY = y + 11.0f * s;

		r->DrawTriangle(x, y + 9.0f * s, 19.0f * s, 18.0f * s, dark);                 // 망토 자락
		r->DrawRoundRect(x, torsoY, 12.0f * s, 14.0f * s, 5.0f * s, body);             // 몸통
		r->DrawRoundRect(x, torsoY - 3.5f * s, 12.0f * s, 1.6f * s, 0.8f * s, dark);   // 허리띠

		// 머리
		const float headX = x;
		const float headY = y + 26.0f * s;
		if (hooded)
		{
			r->DrawEllipse(headX - 0.6f * s, headY + 0.6f * s, 6.4f * s, 6.6f * s, dark);
			r->DrawTriangle(headX - 3.8f * s, headY + 4.2f * s, 6.0f * s, 6.5f * s, dark, 0.9f);
			r->DrawEllipse(headX + 1.9f * s, headY - 0.6f * s, 3.2f * s, 3.8f * s, skin);
		}
		else
		{
			r->DrawCircle(headX, headY, 5.2f * s, skin);
			r->DrawEllipse(headX - 1.0f * s, headY + 2.4f * s, 5.4f * s, 3.2f * s, hair, -0.2f);
		}
		r->DrawCircle(headX + 2.6f * s, headY - 0.2f * s, 0.6f * s, Color{ 0.08f, 0.07f, 0.06f, alpha });   // 눈

		// 손에 든 것(방패 말고)
		switch (calling)
		{
		case Calling::Warrior:   // 칼 — 위로 세워 든다
			r->DrawSegment(handX + 0.4f * s, handY + 2.0f * s, handX + 2.2f * s, handY + 17.0f * s, 1.6f * s, steel);
			r->DrawSegment(handX - 2.4f * s, handY + 2.0f * s, handX + 2.8f * s, handY + 1.6f * s, 1.2f * s, wood);
			break;
		case Calling::Archer:    // 활 — 앞으로 굽은 등, 몸 쪽으로 시위
			r->DrawSegment(handX, handY, handX - 1.2f * s, handY + 5.0f * s, 1.1f * s, wood);
			r->DrawSegment(handX - 1.2f * s, handY + 5.0f * s, handX - 3.4f * s, handY + 9.0f * s, 1.0f * s, wood);
			r->DrawSegment(handX, handY, handX - 1.2f * s, handY - 5.0f * s, 1.1f * s, wood);
			r->DrawSegment(handX - 1.2f * s, handY - 5.0f * s, handX - 3.4f * s, handY - 9.0f * s, 1.0f * s, wood);
			r->DrawSegment(handX - 3.4f * s, handY + 9.0f * s, handX - 3.4f * s, handY - 9.0f * s, 0.3f * s,
			               Color{ 0.85f, 0.82f, 0.74f, alpha });
			break;
		case Calling::Healer:    // 지팡이 끝에 따뜻한 빛
		case Calling::Mage:      // 지팡이 끝에 제 빛깔의 불
		{
			const Color orb = (calling == Calling::Healer) ? Tint(kFlameCore, 1.0f, alpha) : Tint(info.tint, 1.35f, alpha);
			r->DrawSegment(handX, y + 1.0f * s, handX, y + 32.0f * s, 1.2f * s, wood);
			r->DrawCircle(handX, y + 33.5f * s, 3.4f * s, Tint(info.tint, 1.0f, 0.25f * alpha), 0.0f, 1.5f * s);
			r->DrawCircle(handX, y + 33.5f * s, 2.0f * s, orb);
			break;
		}
		default:
			break;
		}

		// 팔과 손
		r->DrawSegment(shoulderX, shoulderY, handX, handY, 3.6f * s, body);
		r->DrawCircle(handX, handY, 1.7f * s, skin);

		if (calling == Calling::Guardian)   // 방패 — 팔 앞에
		{
			r->DrawRoundRect(handX + 1.0f * s, handY + 3.0f * s, 10.0f * s, 13.0f * s, 3.5f * s, steel);
			r->DrawRoundRect(handX + 1.0f * s, handY + 3.0f * s, 7.6f * s, 10.6f * s, 2.6f * s, dark);
			r->DrawCircle(handX + 1.0f * s, handY + 3.0f * s, 1.4f * s, steel);
		}
	}
}

// ═══ 열기 · 고르기 ════════════════════════════════════════════════

void Game::OpenPartyScreen(const Input& input)
{
	m_PartyScreen.open = true;
	m_PartyScreen.selected = std::max(0, std::min(kMaxParty - 1, m_PartyScreen.selected));

	// 연 순간 눌려 있던 방향키로 한 칸 넘어가지 않게, 지금 상태를 지난 상태로 삼는다
	m_PartyScreen.up = input.MoveUp();
	m_PartyScreen.down = input.MoveDown();
	m_PartyScreen.left = input.MoveLeft();
	m_PartyScreen.right = input.MoveRight();

	// 가방 · 지도와는 한 번에 하나만
	m_InventoryOpen = false;
	m_Drag = DragState();
	m_BigMap.open = false;
	m_BigMap.dragging = false;
}

void Game::UpdatePartyScreen(const Input& input)
{
	PartyScreen& screen = m_PartyScreen;

	const bool up = input.MoveUp();
	const bool down = input.MoveDown();
	const bool left = input.MoveLeft();
	const bool right = input.MoveRight();

	int step = 0;
	if ((up && !screen.up) || (left && !screen.left))
	{
		--step;
	}
	if ((down && !screen.down) || (right && !screen.right))
	{
		++step;
	}
	screen.up = up;
	screen.down = down;
	screen.left = left;
	screen.right = right;

	const size_t index = static_cast<size_t>(screen.selected);
	VillagerActor* member = (index < m_Party.size()) ? FindVillager(m_Party[index]) : NULL;

	if (m_MousePressed[Input::kMouseLeft])
	{
		const int hit = HitAt(m_MouseX, m_MouseY, member != NULL);
		if (hit >= 0 && hit < kMaxParty)
		{
			screen.selected = hit;
		}
		else if (hit == kHitPrev)
		{
			--step;
		}
		else if (hit == kHitNext)
		{
			++step;
		}
		else if (hit == kHitDismiss && member != NULL)
		{
			// 뒷사람이 앞으로 당겨진다. 고른 칸은 그대로 두어 다음 사람을 보여 준다.
			NoteItem(member->DisplayName() + " — 돌려보냈다");
			EndContract(member, false);
		}
	}

	screen.selected = ((screen.selected + step) % kMaxParty + kMaxParty) % kMaxParty;
}

// ═══ 그리기 ═══════════════════════════════════════════════════════

void Game::DrawPartyScreen(Renderer* renderer)
{
	Renderer* r = renderer;
	r->SetTag(DrawTag::Hud);

	const int selected = m_PartyScreen.selected;
	const VillagerActor* member = (static_cast<size_t>(selected) < m_Party.size())
		? FindVillager(m_Party[static_cast<size_t>(selected)]) : NULL;
	const int hover = HitAt(m_MouseX, m_MouseY, member != NULL);

	// ── 창 ──
	r->DrawRoundRect(0.0f, 0.0f, static_cast<float>(m_WindowWidth), static_cast<float>(m_WindowHeight), 0.0f, kShade);
	r->DrawRoundRect(0.0f, kPanelCenterY, kPanelWidth + 3.0f, kPanelHeight + 3.0f, 12.0f, kRim);
	r->DrawRoundRect(0.0f, kPanelCenterY, kPanelWidth, kPanelHeight, 11.0f, kPanel);

	// 머리 띠 — 위 모서리만 둥글게
	r->DrawRoundRect(0.0f, kPanelTop - kHeaderHeight * 0.5f, kPanelWidth, kHeaderHeight, 11.0f, kBandColor);
	r->DrawRoundRect(0.0f, kPanelTop - kHeaderHeight + 6.0f, kPanelWidth, 12.0f, 0.0f, kBandColor);
	{
		const float iconX = kPanelLeft + 28.0f;
		const float iconY = kPanelTop - kHeaderHeight * 0.5f;
		r->DrawCircle(iconX, iconY, 10.0f, Tint(kBronze, 1.2f));
		r->DrawCircle(iconX, iconY, 7.0f, kBandColor);
		r->DrawTriangle(iconX, iconY + 0.5f, 7.0f, 7.5f, Tint(kGold, 1.1f));   // 작은 종
		r->DrawLabel("파티", 19.0f, kPanelLeft + 46.0f, kPanelTop - 9.0f, kTitle);

		const std::string count = std::to_string(m_Party.size()) + "/" + std::to_string(kMaxParty);
		const float countWidth = MeasureDigits(r, count, 15.0f);
		const float countLeft = kPanelRight - 24.0f - countWidth;
		DrawDigits(r, count, 15.0f, countLeft, kPanelTop - 12.0f, kValue);
		const float labelWidth = r->MeasureLabel("일행", 12.0f);
		r->DrawLabel("일행", 12.0f, countLeft - labelWidth - 4.0f, kPanelTop - 14.0f, kLabel);
	}

	// 정보 머리줄 — 지금 몇 번째 칸을 보는지와 넘기기 화살표
	r->DrawRoundRect(0.0f, kTabY, kPanelWidth, kTabHeight, 0.0f, kTabColor);
	r->DrawRoundRect(kPanelLeft + 22.0f, kTabY, 4.0f, 18.0f, 1.0f, kHover);
	r->DrawLabel("정보", 15.0f, kPanelLeft + 32.0f, kTabY + 10.0f, kValue);
	{
		DrawArrow(r, kTabCenterX - kTabArrowGap, kTabY, kQuarterTurn, hover == kHitPrev);
		DrawArrow(r, kTabCenterX + kTabArrowGap, kTabY, -kQuarterTurn, hover == kHitNext);
		const std::string page = std::to_string(selected + 1) + "/" + std::to_string(kMaxParty);
		DrawDigits(r, page, 14.0f, kTabCenterX - MeasureDigits(r, page, 14.0f) * 0.5f, kTabY + 9.0f, kValue);
	}

	// ── 왼쪽: 칸 다섯 ──
	r->DrawRoundRect(kSlotX, (kBodyTop + kBodyBottom) * 0.5f, kColumnWidth, kBodyTop - kBodyBottom, 0.0f, kColumnTint);
	DrawArrow(r, kSlotX, kArrowUpY, 0.0f, hover == kHitPrev);
	DrawArrow(r, kSlotX, kArrowDownY, 2.0f * kQuarterTurn, hover == kHitNext);

	for (int i = 0; i < kMaxParty; ++i)
	{
		const float y = SlotY(i);
		const VillagerActor* who = (static_cast<size_t>(i) < m_Party.size())
			? FindVillager(m_Party[static_cast<size_t>(i)]) : NULL;
		const bool picked = (i == selected);

		const Color rim = picked ? kHover : (hover == i ? kSlotHover : kSlotRim);
		const Color fill = picked ? kSlotPicked : (who != NULL ? kSlotFilled : kSlotVacant);
		r->DrawRoundRect(kSlotX, y, kSlot + 3.0f, kSlot + 3.0f, 8.0f, rim);
		r->DrawRoundRect(kSlotX, y, kSlot - 1.0f, kSlot - 1.0f, 7.0f, fill);
		if (picked)   // 가운데 카드 쪽을 가리킨다
		{
			r->DrawTriangle(kSlotX + kSlot * 0.5f + 8.0f, y, 10.0f, 7.0f, kHover, -kQuarterTurn);
		}
		DrawDigits(r, std::to_string(i + 1), 10.0f, kSlotX - kSlot * 0.5f + 4.0f, y + kSlot * 0.5f - 2.0f,
		           picked ? kHover : kVacant);

		if (who == NULL)
		{
			const float width = r->MeasureLabel("빈자리", 10.0f);
			r->DrawLabel("빈자리", 10.0f, kSlotX - width * 0.5f, y + 6.0f, kVacant);
			continue;
		}

		const CallingInfo& calling = CallingOf(who->GetCalling());
		const Color tint = { calling.tint[0], calling.tint[1], calling.tint[2], 1.0f };
		DrawAdventurer(r, kSlotX - 2.0f, y - 18.0f, 1.2f, who->GetCalling(), 1.0f);
		DrawHealthBar(r, kSlotX - 19.0f, y - kSlot * 0.5f + 5.0f, 38.0f, 3.0f,
		              who->Health() / std::max(1.0f, who->MaxHealth()), tint);
	}

	// ── 가운데: 큰 모습과 이름 띠 ──
	const float cardHeight = kCardTop - kCardBottom;
	r->DrawRoundRect(kCardCenterX, (kCardTop + kCardBottom) * 0.5f, kCardWidth + 2.0f, cardHeight + 2.0f, 11.0f,
	                 member != NULL ? kSlotRim : Color{ 0.15f, 0.16f, 0.19f, 1.0f });
	r->DrawRoundRect(kCardCenterX, (kCardTop + kCardBottom) * 0.5f, kCardWidth, cardHeight, 10.0f, kCardColor);

	// 뒤에 번지는 종소리 고리
	{
		const float ringY = (kCardTop + kStripTop) * 0.5f;
		const float radii[3] = { 120.0f, 94.0f, 68.0f };
		for (int k = 0; k < 3; ++k)
		{
			const float strength = (member != NULL) ? 0.10f + 0.05f * static_cast<float>(k) : 0.05f;
			r->DrawCircle(kCardCenterX, ringY, radii[k], Color{ 0.55f, 0.50f, 0.40f, strength });
			r->DrawCircle(kCardCenterX, ringY, radii[k] - 3.0f, kCardColor);
		}
	}

	// 이름 띠 — 아래 모서리만 둥글게
	r->DrawRoundRect(kCardCenterX, kCardBottom + kStripHeight * 0.5f, kCardWidth, kStripHeight, 10.0f, kStripColor);
	r->DrawRoundRect(kCardCenterX, kStripTop - 8.0f, kCardWidth, 16.0f, 0.0f, kStripColor);

	if (member != NULL)
	{
		const CallingInfo& calling = CallingOf(member->GetCalling());
		const Color tint = { calling.tint[0], calling.tint[1], calling.tint[2], 1.0f };

		DrawAdventurer(r, kCardCenterX - 10.0f, kPortraitFeetY, kPortraitScale, member->GetCalling(), 1.0f);

		r->DrawRoundRect(kCardLeft + 22.0f, kStripTop - 20.0f, 10.0f, 10.0f, 2.0f, tint, 0.7854f);
		r->DrawLabel(member->DisplayName(), 17.0f, kCardLeft + 36.0f, kStripTop - 9.0f, kValue);

		float x = kCardLeft + 36.0f;
		x += r->DrawLabel("체력", 11.0f, x, kStripTop - 38.0f, kLabel) + 4.0f;
		DrawDigits(r, std::to_string(static_cast<int>(member->Health() + 0.5f)) + "/"
		              + std::to_string(static_cast<int>(member->MaxHealth() + 0.5f)),
		           13.0f, x, kStripTop - 37.0f, kValue);

		// 오른쪽 아래에 갈래 표 — 이 사람이 무엇을 하는 사람인지
		const float pillWidth = r->MeasureLabel(calling.name, 11.0f) + 11.0f * 1.2f;
		DrawPill(r, calling.name, 11.0f, kCardRight - 16.0f - pillWidth, kStripTop - 46.0f, tint, kArrowInk);
	}
	else
	{
		// 아무도 없는 칸도 같은 자리에 같은 모양으로 — 흐린 그림자만 선다
		const Color ghost = { 0.30f, 0.32f, 0.37f, 1.0f };
		const float s = kPortraitScale;
		const float x = kCardCenterX - 10.0f;
		const float y = kPortraitFeetY;
		r->DrawTriangle(x, y + 9.0f * s, 19.0f * s, 18.0f * s, Color{ ghost.r, ghost.g, ghost.b, 0.10f });
		r->DrawRoundRect(x, y + 16.0f * s, 12.0f * s, 14.0f * s, 5.0f * s, Color{ ghost.r, ghost.g, ghost.b, 0.12f });
		r->DrawCircle(x, y + 26.0f * s, 5.2f * s, Color{ ghost.r, ghost.g, ghost.b, 0.12f });
		const float mark = r->MeasureLabel("?", 40.0f);
		r->DrawLabel("?", 40.0f, x - mark * 0.5f, y + 26.0f * s + 24.0f, Color{ ghost.r, ghost.g, ghost.b, 0.55f });

		r->DrawRoundRect(kCardLeft + 22.0f, kStripTop - 20.0f, 10.0f, 10.0f, 2.0f, kVacant, 0.7854f);
		r->DrawLabel("빈자리", 17.0f, kCardLeft + 36.0f, kStripTop - 9.0f, kVacant);
		r->DrawLabel("모험가에게 말을 걸어 품삯을 내면 함께 간다", 11.0f, kCardLeft + 36.0f, kStripTop - 38.0f, kVacant);
	}

	// ── 오른쪽: 이 사람의 사정 ──
	auto key = [&](int row, const char* label)
	{
		const float y = kBodyTop - 14.0f - kRowPitch * static_cast<float>(row);
		r->DrawLabel(label, 13.0f, kInfoLeft, y, kKey);
		r->DrawRoundRect((kInfoLeft + kInfoRight) * 0.5f, y - kRowPitch + 12.0f, kInfoRight - kInfoLeft, 1.0f, 0.5f,
		                 kRowRule);
		return y;
	};

	if (member != NULL)
	{
		const CallingInfo& calling = CallingOf(member->GetCalling());
		const Color tint = { calling.tint[0], calling.tint[1], calling.tint[2], 1.0f };

		float y = key(0, "이름");
		r->DrawLabel(member->DisplayName(), 15.0f, kValueLeft, y + 1.0f, kValue);

		y = key(1, "갈래");
		{
			const float centerY = y - 8.0f;
			const float width = DrawPill(r, calling.name, 12.0f, kValueLeft, centerY, tint, kArrowInk);
			DrawPill(r, calling.role, 12.0f, kValueLeft + width + 6.0f, centerY, Color{ 0.16f, 0.17f, 0.21f, 1.0f },
			         kValue);
		}

		y = key(2, "출신");
		{
			const float width = DrawDigits(r, std::to_string(member->Village() + 1), 15.0f, kValueLeft, y + 1.0f, kValue);
			r->DrawLabel("번째 마을", 13.0f, kValueLeft + width + 3.0f, y, kLabel);
		}

		y = key(3, "계약");
		{
			const float width = DrawDigits(r, std::to_string(member->HiredUntil() + 1), 15.0f, kValueLeft, y + 1.0f, kValue);
			r->DrawLabel("번째 마을까지", 13.0f, kValueLeft + width + 3.0f, y, kLabel);
		}

		y = key(4, "지갑");
		{
			r->DrawEllipse(kValueLeft + 5.0f, y - 8.0f, 5.0f, 5.0f, Tint(kGold), 0.0f, 0.6f);
			const float width = DrawDigits(r, std::to_string(member->Gold()), 15.0f, kValueLeft + 16.0f, y + 1.0f,
			                               Tint(kGold, 1.1f));
			r->DrawLabel("골드", 13.0f, kValueLeft + 16.0f + width + 3.0f, y, kLabel);
		}

		// 체력 — 숫자는 오른쪽 끝에, 막대는 그 아래 한 줄을 다 쓴다
		y = kBodyTop - 14.0f - kRowPitch * 5.0f;
		r->DrawLabel("체력", 13.0f, kInfoLeft, y, kKey);
		{
			const std::string health = std::to_string(static_cast<int>(member->Health() + 0.5f)) + "/"
			                         + std::to_string(static_cast<int>(member->MaxHealth() + 0.5f));
			DrawDigits(r, health, 15.0f, kInfoRight - MeasureDigits(r, health, 15.0f), y + 1.0f, kValue);
			DrawHealthBar(r, kValueLeft, y - 26.0f, kInfoRight - kValueLeft, 7.0f,
			              member->Health() / std::max(1.0f, member->MaxHealth()), tint);

			const std::string taken = std::to_string(static_cast<int>(calling.toughness * 100.0f + 0.5f)) + "%";
			const float takenWidth = MeasureDigits(r, taken, 12.0f);
			DrawDigits(r, taken, 12.0f, kInfoRight - takenWidth, y - 34.0f, kValue);
			const float labelWidth = r->MeasureLabel("받는 피해", 11.0f);
			r->DrawLabel("받는 피해", 11.0f, kInfoRight - takenWidth - labelWidth - 2.0f, y - 35.0f, kLabel);
		}

		// 솜씨 — 수치는 싸우는 코드(VillagerActor::ServeParty)와 같은 공식이다
		y -= kSkillDrop;
		r->DrawRoundRect((kInfoLeft + kInfoRight) * 0.5f, y + 10.0f, kInfoRight - kInfoLeft, 1.0f, 0.5f, kRowRule);
		r->DrawLabel("솜씨", 13.0f, kInfoLeft, y, kKey);
		{
			const float power = 1.0f + 0.12f * static_cast<float>(Stats().level - 1);
			float x = kValueLeft;
			x += r->DrawLabel("피해", 12.0f, x, y, kLabel) + 3.0f;
			x += DrawDigits(r, Fixed("%.0f", calling.damage * power), 14.0f, x, y + 1.0f, kValue) + 12.0f;
			x += r->DrawLabel("거리", 12.0f, x, y, kLabel) + 3.0f;
			x += DrawDigits(r, Fixed("%.0f", calling.reach), 14.0f, x, y + 1.0f, kValue) + 12.0f;
			x += r->DrawLabel("간격", 12.0f, x, y, kLabel) + 3.0f;
			x += DrawDigits(r, Fixed("%.1f", calling.every), 14.0f, x, y + 1.0f, kValue);
			r->DrawLabel("초", 11.0f, x + 2.0f, y - 1.0f, kLabel);
		}
		r->DrawLabel(calling.note, 12.0f, kInfoLeft, y - 26.0f, kValue);

		// 보내기
		r->DrawLabel("낸 품삯은 돌려받지 못한다", 11.0f, kInfoLeft, kButtonY + 7.0f, kVacant);
		const bool hot = (hover == kHitDismiss);
		r->DrawRoundRect(kButtonX, kButtonY, kButtonWidth, kButtonHeight, 7.0f,
		                 hot ? kHover : Color{ 0.30f, 0.26f, 0.20f, 1.0f });
		r->DrawRoundRect(kButtonX, kButtonY, kButtonWidth - 2.0f, kButtonHeight - 2.0f, 6.0f,
		                 hot ? Color{ 0.22f, 0.17f, 0.10f, 1.0f } : Color{ 0.10f, 0.09f, 0.08f, 1.0f });
		const float labelWidth = r->MeasureLabel("보내기", 12.0f);
		r->DrawLabel("보내기", 12.0f, kButtonX - labelWidth * 0.5f, kButtonY + 8.0f, hot ? kHover : kValue);
	}
	else
	{
		// 빈칸 — 줄은 그대로 두고 값만 비운다. 어떻게 채우는지를 아래에 적는다.
		const char* labels[6] = { "이름", "갈래", "출신", "계약", "지갑", "체력" };
		for (int row = 0; row < 6; ++row)
		{
			const float y = (row < 5) ? key(row, labels[row]) : kBodyTop - 14.0f - kRowPitch * 5.0f;
			if (row == 5)
			{
				r->DrawLabel(labels[row], 13.0f, kInfoLeft, y, kKey);
				DrawHealthBar(r, kValueLeft, y - 26.0f, kInfoRight - kValueLeft, 7.0f, 0.0f, kVacant);
			}
			r->DrawLabel("—", 15.0f, kValueLeft, y + 1.0f, kVacant);
		}

		const float y = kBodyTop - 14.0f - kRowPitch * 5.0f - kSkillDrop;
		r->DrawRoundRect((kInfoLeft + kInfoRight) * 0.5f, y + 10.0f, kInfoRight - kInfoLeft, 1.0f, 0.5f, kRowRule);
		r->DrawLabel("마을의 모험가에게 말을 걸어 품삯을 내면", 12.0f, kInfoLeft, y, kValue);
		r->DrawLabel("다음 마을까지 이 자리에서 함께 싸운다.", 12.0f, kInfoLeft, y - 20.0f, kValue);
		r->DrawLabel("한 번에 다섯 명까지 데리고 다닐 수 있다.", 11.0f, kInfoLeft, kButtonY + 7.0f, kVacant);
	}

	// ── 발 띠: 조작 ──
	r->DrawRoundRect(0.0f, kPanelBottom + kFooterHeight * 0.5f, kPanelWidth, kFooterHeight, 11.0f, kBandColor);
	r->DrawRoundRect(0.0f, kPanelBottom + kFooterHeight - 6.0f, kPanelWidth, 12.0f, 0.0f, kBandColor);
	{
		const std::string hint = "W S · ↑ ↓  고르기      칸 · 화살표 누르기  고르기      P · ESC  닫기";
		const float width = r->MeasureLabel(hint, 12.0f);
		r->DrawLabel(hint, 12.0f, kPanelRight - 24.0f - width, kPanelBottom + kFooterHeight * 0.5f + 8.0f, kLabel);
	}
}

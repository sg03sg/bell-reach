# 3D 모델 — 로우폴리

《종소리가 닿는 곳까지》의 3D 로우폴리 모델. 사람은 3등신이고, 사람 · 건물 · 자연 · 물건이 모두
같은 팔레트(`Art.cpp`)로 칠해져 있다. 암울한 저채도가 기본이고, 빛나는 것(등불 · 불꽃 · 영혼석 ·
되찾은 집의 창)만 발광 재질을 쓴다.

**메시를 손으로 고치지 말 것.** 모두 `tools/models/build_models.py`가 숫자로 만든다.
고치려면 스크립트를 고친 뒤 다시 돌린다.

```bash
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P tools/models/build_models.py
```

| 파일 | 내용 | 누가 쓰나 |
|---|---|---|
| `<분류>/<메시>.obj` | 메시 하나에 파일 하나. 파일 이름 = OBJ 안의 `o` 이름 = 메시 이름 | 생성기 |
| `materials.mtl` | 모든 OBJ가 함께 쓰는 재질 | 생성기 |
| `parts.txt` | 파트 목록 · 인덱스 · 관절 · 손 자리 · 팔레트 · 환경 매핑 | 생성기 |
| `npc_looks.txt` | NPC마다 파트 인덱스 | **손으로** |
| `../../art/models.blend` | Blender 원본 (모든 메시 + 조립된 NPC 43명) | 생성기 |
| `../../art/previews/*.jpg` | 미리보기 | 생성기 |

## 좌표

- **Y 위, 앞이 +Z.** 캐릭터는 +Z(카메라 쪽)를 보고, 캐릭터의 오른손은 **-X**에 있다
- **1 = 타일 한 칸(32px).** 사람 키 1.2, 집 벽 1.7, 종탑 6.7
- 원점은 **발밑(땅 높이) 가운데**. 집 · 종탑은 차지하는 칸들의 가운데
- 면은 모두 삼각형, 법선은 면마다 하나(flat). 정점 색 · UV 없음 — 색은 재질(`usemtl`)로만 정한다

## 이름 규칙

`<분류>_<슬롯>_<변형>` — 이름만 보고 어디에 쓰는지 알 수 있게 했다.

| 접두사 | 폴더 | 예 |
|---|---|---|
| `Chr_` | `Character/` | `Chr_Head_F`, `Chr_Hair_Long_Braid`, `Chr_Torso_M_Armor`, `Chr_Arm_Leather_R`, `Chr_Prop_Bow` |
| `Bld_` | `Building/` | `Bld_House_4x3`, `Bld_House_4x3_Ruined`, `Bld_BellTower_Bell` |
| `Nat_` | `Nature/` | `Nat_Tree_Pine_A`, `Nat_Rock_Large`, `Nat_Grass_B` |
| `Gnd_` | `Ground/` | `Gnd_Plaza` |
| `Prp_` | `Prop/` | `Prp_Barrel`, `Prp_Campfire`, `Prp_Gravestone_A` |
| `Itm_` | `Item/` | `Itm_HealPack`, `Itm_SoulStone` |
| `Crt_` | `Creature/` | `Crt_Crow_Perched`, `Crt_Crow_Flying` |

`_R` / `_L`은 **캐릭터 자신의** 오른쪽 / 왼쪽이다.

## 캐릭터 — 레고처럼 조립한다

모든 캐릭터 파트는 **같은 캐릭터 공간**에 놓여 있다. 고른 파트를 전부 원점에 겹쳐 그리면 사람 하나가 된다.
손에 드는 것만 원점이 손잡이라서 `[socket]` 자리(`HandR` / `HandL`)로 옮겨 붙인다.

```
성별(2) ─┬─ 머리 메시           Chr_Head_M / Chr_Head_F
         └─ 몸통 메시가 갈린다  Chr_Torso_<M|F>_<의상>
머리카락(7)   짧은 머리 3 · 긴 머리 4   — 모자를 쓰면 _Hat 판으로 바뀐다
수염(3)
머리에 쓰는 것(8)
의상(5)       바지 · 갑옷 · 궁수 · 로브 · 작업복  → 몸통 + 양팔 + 양다리
등(4)
손(12)        오른손 · 왼손 어느 쪽에나
색            살 5 · 머리 8 · 옷 27 (주색 · 보조색 둘)
```

메시는 캐릭터용 65개뿐인데, 모양 조합만 240만 가지가 넘고(2 × 8 × 4 × 9 × 5 × 5 × 13 × 13) 색까지 치면 사실상 끝이 없다.

### 조립 규칙 (`npc_looks.txt` 한 줄 → 그릴 메시 목록)

1. `[gender]`에서 머리 메시
2. 머리카락: `headwear`의 머리카락 칸이 `1`이면 그리지 않는다. 모자가 있고 `0`이면 `[hair]`의 **모자아래메시**(`_Hat`), 모자가 없으면 맨머리메시
3. 수염: `headwear`의 수염 칸이 `1`이면 그리지 않는다
4. 머리에 쓰는 것
5. `[outfit]`에서 성별에 맞는 몸통, 오른팔, 왼팔, 오른다리, 왼다리
6. 등
7. `propR`은 `HandR`로, `propL`은 `HandL`로 옮겨 그린다
8. 전체에 `scale`을 곱한다

이 규칙은 생성기의 `look_parts()`에 그대로 있다. 미리보기가 그 함수로 조립되므로, 게임 쪽 조립이
미리보기와 같으면 맞게 구현된 것이다.

### 색 갈아 끼우기

재질 다섯 개만 팔레트로 색을 바꾼다. 나머지는 `materials.mtl`의 `Kd` 그대로다.

| 재질 | 팔레트 | 고르는 칸 |
|---|---|---|
| `Skin` | `[palette.skin]` | `skin` |
| `Hair` | `[palette.hair]` | `hairColor` (수염 · 눈썹도) |
| `Cloth_Main` | `[palette.cloth]` | `clothMain` — 겉옷 · 방패 앞면 · 모자 · 깃발 |
| `Cloth_Sub` | `[palette.cloth]` | `clothSub` — 바지 · 두건 · 망토 · 앞치마 · 깃 |
| `Roof` | `[palette.roof]` | `World::House::style` (0 기와 · 1 청석 · 2 초가) |

`materials.mtl`에도 해당 재질 위에 `# tint <팔레트>` 주석이 달려 있다.

### 게임 규칙과 이어지는 곳

- **굳은 사람 · 침식**은 메시가 아니라 색이다. 모든 재질 색을 `Art::kFrozen` 쪽으로 섞는다 (지금 2D와 같은 방식)
- **몬스터(삼켜진 자들)**는 따로 빚지 않았다. 기획서대로 원래 주민이므로 같은 파트에 그림자 팔레트
  (`skin 4`, `hairColor 7`, `cloth 21/22`)를 입힌다. `Eye` 재질만 `kEyeRed` / `kEyePale`로 빛나게 그린다
- 발광 재질: `Glow`(등불 유리 · 지팡이 끝), `Flame` / `FlameCore`(불꽃), `Soul`(영혼석), `Window`(되찾은 마을에서만 켠다)

### 애니메이션

뼈대는 없다. `[pivot]`의 관절을 축으로 파트를 통째로 돌린다.

| 관절 | 함께 도는 것 |
|---|---|
| `Head` | 머리 · 머리카락 · 수염 · 모자 |
| `ArmR` / `ArmL` | 그쪽 팔 · 그쪽 손에 든 것 |
| `LegR` / `LegL` | 그쪽 다리 |

## 환경

| 게임 데이터 | `parts.txt` 구역 | 비고 |
|---|---|---|
| `World::House` width × depth | `[house]` | 3x2 · 3x3 · 4x2 · 4x3, 각각 폐가판. 앞면(문)이 +Z |
| `House::door` | `[house.door]` | 문은 따로 그린다. x = door × (가로/2 − 0.55), z = 세로/2 − 0.1 |
| 종탑 | `[bell]` | 2x2칸. 종(`Bld_BellTower_Bell`)은 원점이 매달린 점이라 그대로 흔들면 된다. 밧줄도 따로 |
| `World::Wall` | `[wall]` | 한 칸짜리, X 방향. 남북 울타리는 90도 돌린다. `GateLantern`은 되찾은 마을에서만 |
| `World::Tree::kind` | `[tree]` | 종류마다 두 벌. 칸 좌표로 골라 쓰면 숲이 단조롭지 않다 |
| 타일 | `[tile]` | 바닥 1x1. 깊은 숲(6)은 `Nat_Woods_A/B` 덩어리를 그 위에 세운다 — 나무 셋이 메시 하나 |
| `World::kProp…` | `[worldprop]` | 잔해 · 보급품 · 나무통 |
| `Decor` | `[decor]` | `Cloth_Main`에 그 사람의 직업 빛깔 |
| `ItemKind` | `[item]` | |

장식용(배치 코드가 아직 없는 것): 덤불 · 꽃 · 갈대 · 버섯 · 바위 다섯 종 · 그루터기 · 통나무 ·
우물 · 화톳불 · 횃불 · 무덤 둘 · 부서진 수레 · 건초더미 · 까마귀 둘.

## 새 파트를 늘릴 때

1. `build_models.py`에 빚는 함수를 쓰고 해당 목록(`HAIRS`, `HEADWEAR`, `OUTFITS`, `PROPS` …)의 **맨 뒤에** 넣는다
2. 다시 돌린다 — `parts.txt`에 새 인덱스가 붙는다
3. `npc_looks.txt`에서 그 인덱스를 쓴다. 생성기가 범위를 검사하고 미리보기에 조립해 준다

목록 중간에 끼우면 뒤의 인덱스가 밀려 `npc_looks.txt`가 엉뚱한 파트를 가리킨다.

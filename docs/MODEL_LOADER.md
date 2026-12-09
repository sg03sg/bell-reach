# 3D 모델 · 리그 · 애니메이션 로더 구현 명세

> **읽는 사람: 로더를 구현할 코딩 에이전트.**
> 이 문서만 읽고 `SimpleGame/Models/` 아래의 파일을 읽어 들여, NPC · 몹 · 환경 메시를 조립하고
> 애니메이션 포즈를 계산하는 C++ 코드를 짤 수 있게 썼다. 파일 형식은 실제 파일에서 확인한 그대로다.
> 배경 설명(왜 이렇게 만들었나)은 `SimpleGame/Models/README.md`에 있다.

---

## 0. 범위

**할 일 (로더)**

1. 파일을 읽어 메모리 구조로 만든다 — OBJ, MTL, `parts.txt`, `npc_looks.txt`, `.anim`
2. NPC 한 줄 / 몹 하나를 **그릴 메시 목록**(메시 + 붙는 뼈 + 색)으로 조립한다
3. 클립과 시각을 받아 **뼈마다 월드 행렬**을 계산하고, **파트마다 그릴 행렬**을 내준다
4. 클립 재생 규칙(반복 · 속도 맞추기 · 돌기 · 점프 · 섞기)을 구현한다

**두 길 — 하나만 고른다.** 같은 데이터가 두 가지 형식으로 들어 있고, 어느 쪽으로 읽어도 결과가 같다
(파트 위치 차이 0.0005타일 이하로 확인했다).

| | 가) OBJ + `.anim` | 나) GLB |
|---|---|---|
| 파일 | `Character/*.obj` 등 + `Mob/*.obj` + `Anim/*.anim` | `GLB/*.glb` |
| 파싱 | 줄 단위 텍스트. 라이브러리 필요 없음 | glTF 2.0 바이너리(JSON + 버퍼). JSON 파서가 필요하다 |
| 뼈 방향 | 바인드에서 단위 행렬 → 계산이 짧다 | Blender 뼈 방향 그대로 → 표준 glTF 노드 계층으로 계산 |
| 이 문서 | §3 · §4 · §7 · §8 | §7b (공통: §5 · §6 · §8.4~8.8 · §9) |

저장소 방침이 "외부 라이브러리 추가 없음"이라 가)가 기본이다. 나)를 고르면 JSON 파서를 직접 짜거나
단일 헤더 라이브러리(예: cgltf)를 들일지 사용자에게 먼저 묻는다. 어느 쪽이든 `parts.txt`와 `npc_looks.txt`는 읽는다.

**하지 않을 일**

- 3D 렌더 파이프라인(깊이 버퍼 · 3D 셰이더 · 카메라)은 이 문서의 범위가 아니다. 지금 `Renderer`는 2D SDF
  도형 렌더러다. 로더는 "정점/삼각형 배열 + 재질별 구간 + 파트 행렬"까지 내주면 된다
- 생성된 파일(OBJ · MTL · `parts.txt` · `.anim`)을 손으로 고치지 않는다. 모두
  `tools/models/build_models.py`(Blender 스크립트)가 만든다. 데이터가 틀렸으면 고치지 말고 알린다
- `npc_looks.txt`만 사람이 고치는 데이터다

**프로젝트 제약** (`docs/STATE.md`, 저장소 관례)

- C++17, OpenGL 3.3 Core, 외부 라이브러리 추가 없음 (JSON/OBJ 라이브러리 없이 직접 파싱)
- macOS `Makefile`(소스 와일드카드라 자동) + Windows `SimpleGame.vcxproj` / `.vcxproj.filters`(**새 파일은 손으로 등록**)
- 실행 시 작업 폴더는 `SimpleGame/`이다. 셰이더를 `"./Shaders/…"`로 읽듯이 모델은 `"./Models/…"`로 읽는다
- 빌드와 실행 확인은 사용자가 직접 한다

---

## 1. 파일 한눈에

```
SimpleGame/Models/
├── materials.mtl          재질 77개 (모든 OBJ가 공유)
├── parts.txt              파트 목록 · 인덱스 · 팔레트 · 몹 · 뼈대 · 환경 매핑 · 전체 메시 목록
├── npc_looks.txt          NPC 43명의 파트 인덱스 (사람이 고치는 데이터)
├── Character/*.obj        사람 파트 83개 — 파일 하나에 메시 하나
├── Building/*.obj         59개 (집 · 종탑 · 울타리 19 + 속이 빈 집 조각 40 — Models/Interior/README.md §7.2)
├── Nature/*.obj           25개 (숲의 수관 Nat_Canopy 셋 포함)
├── Ground/*.obj           4개
├── Prop/*.obj             17개
├── Item/*.obj             7개
├── Creature/*.obj         2개 (까마귀 — 리그 없음)
├── Effect/*.obj           17개 — 발사체 · 효과 (§13)
├── Pickup/*.obj           5개 — 떨어진 보급품 (§13)
├── Marker/*.obj           5개 — 체력 막대 · 느낌표 같은 머리 위 표식 (§13)
├── Interior/*.obj         15개 — 집 안 가구 Int_* (Models/Interior/README.md)
├── Mob/<짐승>.obj          7개 — 파일 하나에 메시(o) 여러 개, 뼈 하나에 하나
├── Anim/<뼈대>.anim        8개 — Human, Wolf, Bear, Boar, Rat, Deer, Sheep, Hen
└── GLB/                   나) 길 — 위의 OBJ + .anim과 같은 내용
    ├── <뼈대>.glb          8개 — 뼈대 + 붙은 메시 + 클립 일곱 개 (Human.glb는 사람 파트 83개 전부)
    └── Env_<분류>.glb      10개 — Building Nature Ground Prop Item Creature Effect Pickup Marker Interior, 리그 없음
```

- 메시는 모두 **355개, 삼각형 42,818개**. `parts.txt`의 `[mesh]` 구역에 메시마다 `이름 파일 삼각형수`가 있으므로
  전부 미리 읽으려면 그 구역을 돌면 된다
- `art/`(`.blend`, `.glb`, 미리보기 그림 · 영상)와 `tools/`는 런타임에 필요 없다

---

## 2. 공통 규칙

| | |
|---|---|
| 인코딩 | UTF-8(BOM 없음), 줄 끝 LF. 메시 · 뼈 · 재질 이름은 전부 ASCII. 한글은 주석과 `npc_looks.txt`의 이름에만 있다 |
| 주석 | `#`부터 줄 끝까지. **예외: `materials.mtl`의 `# tint <팔레트>` 줄은 의미가 있다** (§4) |
| 토큰 | 공백(스페이스 여러 개)으로 나뉜다. 탭은 없다 |
| 빈 줄 | 무시 |

### 좌표계 — 모든 파일이 같다

- **Y 위, 앞이 +Z, 오른쪽이 +X** (OpenGL 오른손 좌표계)
- 캐릭터 · 짐승은 **+Z를 본다**. 그 몸의 **오른쪽은 -X**, 왼쪽은 +X. 이름의 `.R` / `_R`은 그 몸 자신의 오른쪽이다
- **1 = 타일 한 칸 = 32px.** 사람 키 1.2, 집 벽 1.7, 종탑 6.7
- 원점은 **발밑(땅 높이 y = 0) 가운데**. 집 · 종탑은 차지하는 칸들의 가운데

### 게임 월드와 맞추기

- 타일 좌표 `(tx, ty)`(ty는 화면 아래로 커진다) → 3D `(x = tx, z = ty)`, 높이가 y. 그러면 "집의 앞면은 아래(남)"가
  모델의 +Z와 맞는다
- 액터 방향: 게임 방향 벡터 `(dx, dy)`(타일 좌표) → Y축 회전 `yaw = atan2(dx, dy)`. 이 회전은 +Z를 `(sin yaw, 0, cos yaw)`로 보낸다
- Y축 양의 회전이 **왼쪽으로 돌기**다(위에서 보아 반시계). 돌기 클립의 각도 부호도 같다(§8.6)

---

## 3. OBJ — 이 프로젝트가 쓰는 부분집합

나오는 줄은 **이것뿐이다**: `#`, `mtllib`, `vn`, `s`, `o`, `v`, `usemtl`, `f`.
`vt`(UV)와 정점 색은 없다. 면은 **전부 삼각형**이다.

### 실제 순서 (`Character/Chr_Head_F.obj`)

```
# 종소리가 닿는 곳까지 — Chr_Head_F
# tools/models/build_models.py가 만들었다. 손으로 고치지 말 것.
# Y 위, 앞 +Z, 1 = 타일 한 칸. 메시 1개, 삼각형 226개
mtllib ../materials.mtl
vn 0.3413 -0.8666 -0.3640          ← 법선이 파일 맨 앞에 모두 모여 있다 (파일 전체가 함께 쓴다)
vn …
s off
o Chr_Head_F                       ← 메시 시작
v 0.0739 0.7900 -0.0287
v …
usemtl Skin                        ← 이 아래 면들의 재질
f 1//1 2//1 10//1                  ← 정점번호//법선번호, 1부터
f …
usemtl Eye
f …
```

몹 파일(`Mob/Wolf.obj`)은 `o`가 여러 번 나온다:

```
mtllib ../materials.mtl
vn … (파일 전체 법선)
s off
o Mob_Wolf_Hips
v … / usemtl … / f …
o Mob_Wolf_Chest
v … / usemtl … / f …
…
```

### 파싱 규칙 — 꼭 지킬 것

1. **정점 번호는 파일 전체에서 이어진다.** 두 번째 `o`의 첫 정점은 1이 아니라 앞 메시들의 정점 수 + 1이다.
   법선 번호도 파일 전체 기준이다. → 파일 단위로 `v` · `vn` 배열을 모으고, 메시를 잘라낼 때 번호를 다시 매긴다
2. `f`는 언제나 `a//n b//n c//n` 꼴이고, 세 정점의 법선 번호가 같다(면마다 법선 하나, flat shading)
3. 면은 앞면이 반시계(CCW, OpenGL 기본)이고 법선은 바깥을 향한다. 컬링해도 된다
4. 같은 재질이 한 메시 안에서 한 구간으로 모여 있다(`usemtl`이 메시마다 재질 수만큼만 나온다)
5. `mtllib`은 무시하고 `Models/materials.mtl` 하나만 한 번 읽으면 된다. `s off`도 무시

### 렌더용으로 만들 것

flat shading이라 정점을 면마다 복제하는 게 가장 간단하다: 삼각형마다 `(위치, 법선) x 3`.
메시 하나 = 정점 배열 하나 + `재질 구간 [(재질 번호, 첫 삼각형, 삼각형 수)]`.

---

## 4. `materials.mtl`

```
newmtl Skin
# tint skin              ← 이 재질은 팔레트 색으로 갈아 끼운다(팔레트 이름 skin)
Kd 0.920 0.740 0.580     ← 기본 빛깔 (선형 RGB, 0~1)

newmtl Glow
Kd 1.000 0.820 0.500
Ke 8.000 6.560 4.000     ← 발광 = Kd x 세기. 없으면 발광 없음
```

- 줄은 `newmtl`, `# tint`, `Kd`, `Ke`뿐이다. `Ka` · `Ks` · `Ns` · `map_*` 없음
- `# tint <팔레트>`는 `newmtl` 바로 다음 줄에 온다. 팔레트 이름: `skin hair cloth roof fur`
- 색은 게임 팔레트(`Art.cpp`)와 같은 값이다. 게임이 빛 밝기를 곱해 그리므로 값 자체는 어둡다
- 발광 재질: `Glow`(등불 유리 · 지팡이 끝) 8, `Flame` 5, `FlameCore` 9, `Soul` 3.5, `Window` 2.5.
  **`Window`는 되찾은 마을에서만 발광**시킨다(나머지 때는 Kd만). `Eye`는 Ke가 없지만 몬스터 · 어둠에 물든 짐승은
  `Art::kEyeRed` / `kEyePale`로 빛나게 그린다(§8.8)

---

## 5. `parts.txt`

`[이름]` 줄이 구역의 시작이다. 구역 이름 뒤의 `# …`는 칸 설명(주석)이다. 칸 수가 정해지지 않은 구역이 있으니
**토큰 수로 검사하지 말고 앞에서부터 필요한 만큼만 읽는다.** 모르는 구역은 건너뛴다(나중에 구역이 늘어날 수 있다).
**인덱스는 구역마다 0부터, 언제나 뒤에만 덧붙는다** — 순서가 바뀌지 않는다.

### 캐릭터

| 구역 | 칸 | 예 |
|---|---|---|
| `[gender]` | 인덱스 키 머리메시 | `1  F  Chr_Head_F` |
| `[hair]` | 인덱스 키 길이(`short`/`long`) 맨머리메시 모자아래메시 | `5  Long_Braid  long  Chr_Hair_Long_Braid  Chr_Hair_Long_Braid_Hat` |
| `[beard]` | 인덱스 키 메시 | `2  Long  Chr_Beard_Long` |
| `[headwear]` | 인덱스 키 메시 머리카락가림(0/1) 수염가림(0/1) | `7  PlagueMask  Chr_Hat_PlagueMask  0  1` |
| `[outfit]` | 인덱스 키 몸통(남) 몸통(여) 팔갈래 다리갈래 | `2  Archer  Chr_Torso_M_Archer  Chr_Torso_F_Archer  Leather  Pants` |
| `[back]` | 인덱스 키 메시 | `0  Cloak  Chr_Back_Cloak` |
| `[prop]` | 인덱스 키 메시 | `7  Lantern  Chr_Prop_Lantern` |

팔 · 다리 메시 이름은 갈래에서 만든다:

```
Chr_Arm_<팔갈래>_<Upper|Lower>_<R|L>              팔갈래 ∈ Cloth Armor Leather
Chr_Leg_<다리갈래>_<Upper|Lower|Foot>_<R|L>        다리갈래 ∈ Pants Armor Robe
```

### 뼈대 · 몹

| 구역 | 칸 | 예 |
|---|---|---|
| `[rig]` | 이름 `.anim` 경로(Models 기준) | `Human  Anim/Human.anim` |
| `[clip]` | 한 줄에 클립 이름 일곱 개 | `Idle Walk Run Jump TurnL90 TurnR90 Turn180` |
| `[mob]` | 인덱스 키 종류 OBJ경로 `.anim`경로 털(Fur) 털(FurSub) `# 한글이름` | `0  Wolf  predator  Mob/Wolf.obj  Anim/Wolf.anim  0  1   # 늑대` |
| `[anim]` | 뼈대 클립 길이(초) 반복(0/1) 속도 돌아간각도 — `.anim`의 `clip` 줄과 같은 값. **GLB에는 이 값이 없으니 나) 길은 여기서 읽는다** | `Human  Walk     0.7333 1 0.5909 0.0` |
| `[glb]` | 파일 설명… (사람이 읽는 표) | `Human.glb  Human 뼈대 + 사람 파트 83개 …` |

종류는 `predator`(위험한 짐승) / `herbivore`(초식 · 가축).

### 팔레트 · 갈아 끼우기

| 구역 | 칸 |
|---|---|
| `[palette.skin]` `[palette.hair]` `[palette.cloth]` `[palette.fur]` `[palette.roof]` | 인덱스 키 r g b |
| `[tint]` | 재질 팔레트 설명… — **사람이 읽는 표다. 셋째 칸부터는 공백이 든 설명이니 파싱하지 말고 아래 표대로 코드에 둔다** |

| 재질 | 팔레트 | 고르는 값 |
|---|---|---|
| `Skin` | skin | NPC의 `skin` |
| `Hair` | hair | NPC의 `hairColor` (수염 · 눈썹도 이 재질) |
| `Cloth_Main` | cloth | NPC의 `clothMain` (환경 물건이면 그 주인의 직업 빛깔, §8.8) |
| `Cloth_Sub` | cloth | NPC의 `clothSub` |
| `Roof` | roof | 집의 `World::House::style` (0 기와 · 1 청석 · 2 초가) |
| `Fur` | fur | 몹 `[mob]`의 털(Fur) — 어둠에 물들면 14 |
| `FurSub` | fur | 몹 `[mob]`의 털(FurSub) — 어둠에 물들면 15 |

### 환경 (게임 데이터 → 메시)

| 구역 | 칸 | 게임 쪽 값 |
|---|---|---|
| `[house]` | 가로칸 세로칸 메시 폐가메시 | `World::House` `width`, `depth`, `ruined`. 지붕 색은 `style` |
| `[house.door]` | 문메시 부서진문메시 (한 줄) | 문은 따로 그린다. 집 원점 기준 `x = door × (width/2 − 0.55)`, `z = depth/2 − 0.1` (`door` ∈ −1 0 1) |
| `[bell]` | 메시 x y z | 종탑(2x2칸)과 종 · 밧줄. 셋 다 종탑 원점에 놓는다. 종 메시의 원점은 `(0, 4.78, 0)` — **종은 이 점에 옮겨 그 자리에서 흔든다** |
| `[wall]` | 종류 메시 | 울타리 한 칸. X 방향으로 놓여 있다 — 남북 쪽 울타리는 Y축 90도 회전. `GateLantern`은 `GatePost`에 겹쳐, 되찾은 마을에서만 |
| `[tree]` | `World::Tree::kind` 키 메시… | 종류마다 메시 두 개. 칸 좌표의 해시로 하나를 고른다 |
| `[tile]` | 타일번호 키 메시… | 바닥 1x1 (윗면이 y = 0). **타일 6이 두 줄**이다: `Woods`는 바닥, `WoodsFill`은 그 위에 세우는 숲 덩어리(메시 두 개 중 하나) |
| `[worldprop]` | `World::kProp…` 키 메시 | 0 잔해 · 1 보급품 · 2 나무통 |
| `[decor]` | `Decor` 순서 키 메시 | `Professions.h`의 `Decor`와 같은 순서 |
| `[item]` | 인덱스 키 메시 | **키 이름으로 찾는다.** HealPack · Torch · Oil · WeaponStone은 `ItemKind`인데 `ItemKind::None`이 0이라 **값 = 인덱스 + 1**. SoulStone · Gold · Magnet은 `ItemKind`가 아니라 떨어지는 것(영혼석 · 골드 · 자석) |
| `[canopy]` `[projectile]` `[effect]` `[pickup]` `[marker]` | §13 | 발사체 · 효과 · 줍는 것 · 머리 위 표식 · 숲의 수관 |
| `[interior]` | 게임의 `Furniture` 메시 | 집 안 가구(`Interior.h` 순서). 원점 = 바닥 면 가운데, +Z가 방 안쪽. 명세는 `Models/Interior/README.md` |
| `[interior.next]` | 메시들 | 아직 배치 코드가 없는 가구(상인 진열대 · 모루 · 무기 걸이 …) |
| `[house.parts]` | 가로 세로 무너짐 벽 앞벽(L C R) 지붕 | 속이 빈 집 조각. 셋을 겹치면 `[house]`의 집과 바깥이 같다. 들어가면 지붕을 감춘다 |
| `[mesh]` | 메시 파일 삼각형수 | 모든 메시 355개. 몹 메시는 파일이 `Mob/<짐승>.obj`로 같다 |

환경 메시는 리그가 없다. `월드 행렬 = T(위치) · Ry(회전)`으로 그대로 그린다.
`Nature/` 장식(덤불 · 꽃 · 갈대 · 버섯 · 바위 · 그루터기 · 통나무)과 `Prop/`의 우물 · 화톳불 · 횃불 · 무덤 · 수레 · 건초,
`Creature/`의 까마귀는 아직 게임에 배치 코드가 없다.

---

## 6. `npc_looks.txt` (사람이 고치는 데이터)

```
# key            gen hair beard hat outfit back propR propL skin hairC main sub scale  name
Player            0   1   -1    0    0     0    -1    7     0    0    16   14  1.00  견습 종지기
Warrior_F         1   4   -1   -1    1    -1     0   -1     0    4     9   23  1.00  모험가 · 전사
```

| 칸 | 뜻 | 참조 | 범위 |
|---|---|---|---|
| 0 `key` | 코드에서 찾을 이름 | | ASCII, 빈칸 없음 |
| 1 `gender` | 0 남 · 1 여 | `[gender]` | 0~1 |
| 2 `hair` | | `[hair]` | -1 = 없음 |
| 3 `beard` | | `[beard]` | -1 = 없음 |
| 4 `headwear` | | `[headwear]` | -1 = 없음 |
| 5 `outfit` | | `[outfit]` | 0 이상 (없음 불가) |
| 6 `back` | | `[back]` | -1 = 없음 |
| 7 `propR` | 오른손 | `[prop]` | -1 = 없음 |
| 8 `propL` | 왼손 | `[prop]` | -1 = 없음 |
| 9 `skin` | | `[palette.skin]` | 0 이상 |
| 10 `hairColor` | | `[palette.hair]` | 0 이상 |
| 11 `clothMain` | | `[palette.cloth]` | 0 이상 |
| 12 `clothSub` | | `[palette.cloth]` | 0 이상 |
| 13 `scale` | 전체 배율 (실수) | | 아이 0.72, 종탑지기 1.8 |
| 14~ `name` | 화면에 나오는 이름 | | **줄 끝까지 전부** — 공백 · `·`이 들어 있다 |

파싱: `#` 뒤를 먼저 잘라내고, 토큰 0~13을 읽은 뒤 남은 토큰을 공백 하나로 이어 이름으로 삼는다.
범위 밖 인덱스는 경고를 찍고 그 칸을 "없음"(또는 0)으로 둔다 — 사람이 고치는 파일이라 틀릴 수 있다.

---

## 7. `.anim` — 뼈대 · 파트 · 키프레임

### 문법 (줄 순서가 정확히 이렇다)

```
# … 주석 여러 줄 …
rig Human                                   뼈대 이름
fps 30                                      (참고용. 키 시각은 key 줄에 초로 적혀 있다)
bones 16                                    뼈 수 N
bone 0 Root -1  0.0000 0.0000 0.0000        bone <번호> <이름> <부모번호|-1> <관절 x y z>   x N줄
bone 1 Hips 0  0.0000 0.4200 0.0000
…
parts 83                                    파트 줄 수 P
part Chr_Head_M Head 0                      part <메시이름> <뼈이름> <손에드는것 0|1>   x P줄
…
clips 7                                     클립 수 C
clip Idle 61 4.0000 1 0.0000 0.0            clip <이름> <키수 K> <길이초> <반복 0|1> <속도> <돌아간각도>
key 0.0000                                  key <시각초>
0.00000 0.00000 0.00000 1.00000  0.0000 0.0000 0.0000      ← 뼈 0 :  qx qy qz qw  tx ty tz
0.0… (뼈 1)                                                ← 뼈 순서대로 N줄
…
key 0.0667
… N줄
… (K개의 key 블록)
clip Walk 12 0.7333 1 0.5909 0.0
…
```

- `bone`은 **부모가 언제나 먼저** 나온다 → 번호 순서대로 한 번 돌면 정기구학이 끝난다
- 관절 위치는 바인드 자세에서 그 뼈의 머리(회전 중심)다. **바인드 자세에서 모든 뼈의 방향은 단위 행렬**이다
- 키 줄의 `(q, t)`는 **국소 변환**이다: `국소 = T(t) · R(q)`. `t`는 "부모 관절 → 이 관절" 거리에 애니메이션 이동이
  더해진 값이라, 움직이지 않는 뼈는 언제나 `t = 관절 − 부모관절`이다. **이동은 Root · Hips뿐 아니라 어떤 뼈에나
  있을 수 있다**(닭 머리는 앞뒤로 움직인다) — 모든 뼈의 `t`를 그대로 쓴다
- 쿼터니언은 `x y z w` 순서, 단위 길이. 한 클립 안에서 이웃한 키끼리 내적이 0 이상이 되게 부호를 맞춰 두었다
- 키는 1/30초 간격(매 프레임)이지만 **간격을 가정하지 말고 `key` 시각을 쓴다**
- **반복 클립은 마지막 키가 첫 키와 같다**(시각 = 길이). 반복하지 않는 클립의 마지막 키는 끝 자세다

### 뼈대 여덟 개

| 뼈대 | 뼈 수 | 파트 줄 | 뼈 이름 |
|---|---|---|---|
| Human | 16 | 83 (사람 파트 전부) | `Root Hips Spine Head UpperArm.R LowerArm.R Hand.R UpperLeg.R LowerLeg.R Foot.R` + `.L` 여섯 |
| Wolf | 19 | 18 | `Root Hips Chest Neck Head Tail1 Tail2` + `FrontUpper FrontLower FrontFoot HindUpper HindLower HindFoot` x `.L .R` |
| Bear · Boar · Deer · Sheep | 18 | 17 | 위와 같고 꼬리가 `Tail1` 하나 |
| Rat | 20 | 19 | 꼬리 `Tail1 Tail2 Tail3` |
| Hen | 12 | 11 | `Root Body Neck Head` + `Wing LegUpper LegLower Foot` x `.R .L` |

- 몹의 `part` 줄은 `Mob/<짐승>.obj`의 `o` 이름과 같다 (`part Mob_Wolf_Head Head 0`)
- **Human의 `part` 줄은 사람 파트 83개가 각각 어느 뼈에 붙는지 적은 표**다. 한 NPC가 쓰는 것은 그중 일부(§9)
- 손에 드는 것은 `Hand.R`로 적혀 있지만 **왼손(`propL`)에 들면 `Hand.L`에 붙인다**

---

## 7b. GLB로 읽을 때 (나) 길)

glTF 2.0 바이너리다. 다음만 알면 된다.

**노드 계층** (`Human.glb`)

```
Human                ← 장면의 뿌리. 뼈대 이름(아마추어). 변환은 단위
└── Root
    └── Hips
        ├── Spine
        │   ├── Head
        │   │   ├── Chr_Head_M          ← 메시 노드. 이름 = 메시 이름
        │   │   ├── Chr_Hair_Short_Crop …
        │   ├── UpperArm.R
        │   │   └── LowerArm.R
        │   │       ├── Chr_Arm_Cloth_Lower_R …
        │   │       └── Hand.R
        │   │           └── Chr_Prop_Sword.R …   ← 손에 드는 것은 양손에 하나씩: .R 노드, .L 노드
        …
```

- 뼈 노드 이름 = `.anim`의 뼈 이름. 메시 노드는 자기가 붙은 뼈 노드의 자식이다. 몹도 같다(`Wolf` → `Root` → …, 메시 노드 `Mob_Wolf_Head` …)
- **`Human.glb`에는 사람 파트 83개와 손에 드는 것 12개 x 양손 = 메시 노드 95개가 모두 들어 있다.** 바인드 자세에서 다 겹쳐 있으므로
  NPC마다 §9.1 규칙으로 고른 노드만 그린다. 왼손 물건은 `<메시>.L` 노드를 그린다
- `Env_<분류>.glb`는 메시 노드만 있다(이름 = 메시 이름, 모두 원점, 변환 단위). 놓는 법은 §5 환경 표 그대로

**계산** — 표준 glTF 그대로다.

```
노드 국소 = T(translation) · R(rotation) · S(scale)       // 애니메이션 채널이 있으면 그 값으로 바꿔 끼운다
노드 월드 = 부모 월드 · 노드 국소                          // 뿌리 노드의 부모 = 액터 변환 (§8.2의 A)
메시 노드는 자기 월드 행렬로 그린다                         // T(−관절) 같은 보정이 필요 없다 — 노드 변환에 이미 들어 있다
```

- 메시 속성은 `POSITION`, `NORMAL`, 인덱스뿐이다(UV · 색 · `JOINTS_0` · `WEIGHTS_0` 없음)
- `skins`가 하나 들어 있지만 가중치가 없으므로 **무시한다**. 정점 스키닝을 하지 않는다
- **뼈 노드의 쉬는 자세 회전은 단위가 아니다**(Blender 뼈 방향). `.anim`의 쿼터니언과 섞어 쓰지 않는다 — 한 길만 쓴다

**애니메이션**

- 이름 = 클립 이름(`Idle Walk Run Jump TurnL90 TurnR90 Turn180`). 시각은 초, 0부터
- 채널은 뼈 노드의 `translation` · `rotation` · `scale`. 보간은 **`LINEAR`와 `STEP` 둘 다 나온다**(값이 그대로인
  구간은 내보내기가 `STEP`으로 줄인다) — 둘 다 구현한다. `CUBICSPLINE`은 없다
- 채널이 없는 노드는 쉬는 자세 그대로다
- 반복 · 속도 · 돌아간 각도는 GLB에 없다 → `parts.txt` `[anim]`에서 읽는다. 돌기 · 점프 규칙(§8.4~8.6)은 같다:
  돌기는 `Root` 노드의 회전, 점프 높이는 `Root` 노드의 `translation.y`

**재질**

- 이름이 `재질` 또는 `재질.팔레트키` 꼴이다: `Skin.Fair`, `Hair.DarkBrown`, `Cloth_Main.Commoner`, `Fur.WolfGrey`, `Leather`.
  **`.` 앞이 재질 이름(§4의 77개 중 하나)이고, 뒤는 미리보기용으로 칠해 둔 기본 색의 팔레트 키다**
- 색을 정하는 규칙은 §8.8 그대로 — `.` 앞 이름이 `[tint]` 재질이면 팔레트 색으로 갈아 끼운다. glTF의
  `baseColorFactor`는 기본 색으로만 쓴다
- 발광은 glTF `emissiveFactor`(색) + `KHR_materials_emissive_strength`(세기)로 들어 있다. **세기는 Blender 미리보기에 맞춘
  값(§4의 0.4배)이니 게임에서는 §4 표의 세기(`materials.mtl`의 Ke)를 쓴다.** 어느 재질이 빛나는지와 `Window` · `Eye` 규칙은 §4와 같다

---

## 8. 런타임 계산

### 8.1 포즈 샘플링 — 클립, 시각 → 뼈마다 (q, t)

```
t를 [0, 길이]로 맞춘다      반복: t = fmod(t, 길이) (음수면 + 길이) / 반복 아님: clamp
k = key[i].시각 ≤ t < key[i+1].시각 인 i  (이진 탐색 또는 앞 프레임 i에서 앞으로)
a = (t − key[i].시각) / (key[i+1].시각 − key[i].시각)
뼈마다  q = slerp(q_i, q_{i+1}, a),  t = lerp(t_i, t_{i+1}, a)
```

slerp는 내적이 0.9995보다 크면 nlerp로 대신한다. 파일 안에서 이웃 키의 부호는 맞춰 두었지만, **두 클립을 섞을 때는**
내적이 음수면 한쪽을 뒤집고 slerp한다.

### 8.2 정기구학 — 뼈마다 월드 행렬

```
A        = T(액터 위치) · Ry(액터 yaw) · S(scale)       // scale = npc_looks의 scale, 몹은 1 (또는 게임이 정한 값)
월드[0]  = A · T(t_0) · R(q_0)                           // 뼈 0 = Root
월드[b]  = 월드[부모(b)] · T(t_b) · R(q_b)               // 번호 순서대로
```

열벡터 규약(`행렬 · 정점`), OpenGL 열 우선 저장 기준이다.

### 8.3 파트 행렬

```
보통 파트 (part 줄의 마지막 칸 0):   M = 월드[뼈] · T(−관절[뼈])
손에 드는 것 (1):                    M = 월드[손 뼈]
```

메시는 바인드 공간에 놓여 있으므로 바인드 자세(`q` = 단위, `t` = 관절 − 부모관절)에서 보통 파트의 `M`은 단위 행렬이
된다. **"바인드 자세로 그리면 OBJ를 그냥 겹친 것과 똑같아야 한다"**가 첫 검증이다.
손에 드는 것은 원점이 손잡이라 `T(−관절)`을 곱하지 않는다. 바인드 자세에서 손 뼈 관절은
`Hand.R (−0.25, 0.46, 0.005)`, `Hand.L (0.25, 0.46, 0.005)`이다.

정점 법선은 `M`의 회전 부분으로 돌린다(배율이 균일하므로 역전치가 필요 없다).

### 8.4 걷기 · 뛰기 — 제자리 클립

몸이 나아가는 것은 클립에 없다. 액터는 게임이 옮기고, 발이 미끄러지지 않게 재생 빠르기를 맞춘다.

```
재생 빠르기 = 실제 이동 속도(타일/초) / (클립 속도 × scale)
```

`clip` 줄의 다섯째 칸이 클립 속도다. 걷기 · 뛰기만 0이 아니다. 빠르기가 너무 크거나 작으면(예: 0.6~1.8 밖)
걷기 ↔ 뛰기를 바꾸는 기준으로 쓴다.

### 8.5 점프

높이가 **Root의 `t.y`**에 들어 있다(사람 최대 약 0.41, 늑대 0.55). 게임이 점프 높이를 물리로 직접 다루려면
Root의 `t`를 바인드 값 `(0,0,0)`으로 바꿔 쓰고 높이는 액터 위치로 준다. 웅크림 · 착지 버팀은 Hips 쪽에 있어 그대로 남는다.
점프는 제자리다(앞으로 나가는 거리는 게임 몫).

### 8.6 돌기 — `TurnL90` `TurnR90` `Turn180`

- 클립 동안 Root가 Y축으로 돈다. 끝 키에서 Root 회전 = `clip` 줄 여섯째 칸 각도
  (TurnL90 끝: `q = (0, 0.70711, 0, 0.70711)`, Turn180 끝: `(0, 1, 0, 0)`). 양수 = 왼쪽
- 끝나면: **액터 yaw += 각도**, 그리고 다음 클립(보통 Idle)으로 **0.15초쯤 섞어** 넘어간다(§8.7).
  두 발은 같은 자리지만 몸 자세는 같지 않다 — 사람은 Idle에서 무릎을 살짝 굽히고 서 있어서 돌기 끝 자세와
  관절 각도가 최대 33도까지 다르다(늑대는 6.5도). 섞지 않고 붙이면 튄다
- 섞을 때는 나가는 쪽(돌기 끝) 포즈의 Root 회전을 먼저 단위 회전으로 되돌린 뒤 섞는다.
  액터 yaw에 이미 각도를 더했으므로, 안 그러면 Root가 한 번 더 돌아 두 배로 돈다
- 쓰는 곳: 서 있다가 방향을 크게 바꿀 때(목표 방향과 차이가 45~135° → 90, 135° 이상 → 180). 걸으면서 조금씩
  도는 것은 클립 없이 액터 yaw를 부드럽게 돌리면 된다

### 8.7 클립 섞기

클립을 바꿀 때 0.1~0.2초 동안 뼈마다 `(q, t)`를 섞는다: `q = slerp(나가는, 들어오는, w)`, `t = lerp(…)`, `w` 0 → 1.
섞는 동안 두 클립 모두 시간이 흐른다. 걷기 ↔ 뛰기는 정규화 시각(t / 길이)을 이어 받으면 발이 엇갈리지 않는다
(둘 다 시각 0에서 오른발이 딛기 시작한다 — 사람 · 닭은 `R`, 네발짐승은 왼뒷발).

### 8.8 색 정하기 — 그리기마다 재질 구간별로

```
색 = 재질이 [tint]에 있으면 → 팔레트[고르는 값]의 rgb
     아니면                → materials.mtl의 Kd
발광 = Ke (Window는 되찾은 마을에서만, Eye는 몬스터 · 어둠에 물든 짐승일 때 kEyeRed/kEyePale)
```

- **굳은 사람 · 침식**은 메시가 아니라 색이다: 모든 재질 색을 `darkness`만큼 `Art::kFrozen` 쪽으로 섞는다
  (지금 2D `FigureLook`과 같은 규칙)
- **삼켜진 자(몬스터)**는 사람 파트에 그림자 팔레트를 입힌 NPC 줄이다(`Shade`, `Swallowed`, `Warden` —
  `skin 4`, `hairColor 7`, `cloth 21/22`)
- **어둠에 물든 짐승**은 털 `Fur = 14`, `FurSub = 15`로 바꾼다
- 환경 물건의 `Cloth_Main`(간판 · 깃발 · 화분의 천)은 그 주인의 직업 빛깔(`ProfessionOf(p).tint`)

---

## 9. 조립 규칙

### 9.1 NPC 한 줄 → (메시, 뼈, 손에 드는가) 목록

생성기의 `look_parts()`(`tools/models/build_models.py`)와 **똑같이** 해야 한다. 미리보기
(`art/previews/npc_looks.jpg`)가 이 규칙으로 조립되어 있다.

```
hat = headwear >= 0 ? [headwear][headwear] : 없음
1. [gender][gender].머리메시                             → Head
2. hair >= 0 이고 (hat 없음 또는 hat.머리카락가림 == 0) 이면
       hat 있음 ? [hair][hair].모자아래메시 : [hair][hair].맨머리메시  → Head
3. beard >= 0 이고 (hat 없음 또는 hat.수염가림 == 0) 이면 [beard][beard].메시  → Head
4. hat 있음 → hat.메시                                    → Head
5. o = [outfit][outfit]
   몸통 = gender == 0 ? o.몸통(남) : o.몸통(여)          → Spine
   side ∈ {R, L}:
       Chr_Arm_<o.팔갈래>_Upper_<side>                   → UpperArm.<side>
       Chr_Arm_<o.팔갈래>_Lower_<side>                   → LowerArm.<side>
       Chr_Leg_<o.다리갈래>_Upper_<side>                 → UpperLeg.<side>
       Chr_Leg_<o.다리갈래>_Lower_<side>                 → LowerLeg.<side>
       Chr_Leg_<o.다리갈래>_Foot_<side>                  → Foot.<side>
6. back >= 0 → [back][back].메시                          → Spine
7. propR >= 0 → [prop][propR].메시  (손에 듦)             → Hand.R
   propL >= 0 → [prop][propL].메시  (손에 듦)             → Hand.L
뼈대 = Human, 액터 배율 = scale
```

한 NPC는 메시 13~18개(아이 13, 떠돌이 병사 18). 뼈 이름은 `Human.anim`의 `part` 표와 같다(직접 정해도 결과가 같다).

### 9.2 몹 하나 → 목록

`[mob]` 줄의 `.anim`을 읽고, 그 `part` 줄을 그대로 쓴다(메시는 같은 줄의 OBJ 안 `o`). 털 색은 `[mob]`의 두 값
(어둠에 물들면 14 / 15).

---

## 10. 권장 구조 (스케치)

이름 · 나눔은 자유다. 저장소 관례는 클래스 PascalCase, 멤버 `m_`, 탭 들여쓰기, 한국어 주석이다.

```cpp
struct MeshRange { int material; int firstTri; int triCount; };
struct ModelMesh                         // OBJ의 o 하나
{
	std::string name;
	std::vector<float> vertices;         // 삼각형마다 (px py pz nx ny nz) x 3
	std::vector<MeshRange> ranges;
	GLuint vao = 0, vbo = 0;             // 렌더 쪽에서 채운다
};

struct Material { std::string name; float kd[3]; float ke[3]; int tintPalette; };   // tintPalette -1 = 없음

struct Bone { std::string name; int parent; Vec3 joint; };
struct BoneKey { Quat q; Vec3 t; };
struct Clip
{
	std::string name; float duration; bool loop; float speed; float turnYawDeg;
	std::vector<float> times;            // K
	std::vector<BoneKey> keys;           // K x N (키 i의 뼈 b = keys[i * N + b])
};
struct PartBinding { std::string mesh; int bone; bool prop; };
struct Rig
{
	std::string name;
	std::vector<Bone> bones;
	std::vector<PartBinding> parts;
	std::vector<Clip> clips;             // 이름으로 찾는 표를 함께 두면 편하다
};

struct DrawPart { const ModelMesh* mesh; int bone; bool prop; /* 재질별 색 선택 정보 */ };

// 포즈
void SamplePose(const Clip&, float t, std::vector<BoneKey>& out);
void BlendPose(const std::vector<BoneKey>& a, const std::vector<BoneKey>& b, float w, std::vector<BoneKey>& out);
void ComputeWorld(const Rig&, const std::vector<BoneKey>& pose, const Mat4& actor, std::vector<Mat4>& world);
Mat4 PartMatrix(const Rig&, const std::vector<Mat4>& world, const PartBinding&);
```

수학 타입(`Vec3`, `Quat`, `Mat4`)은 아직 저장소에 없다. 작은 헤더 하나로 직접 만든다(외부 라이브러리 금지).

**성능**: 메시는 270개, 삼각형 2.7만 개로 작다. 메시마다 VBO 하나를 한 번 올리고, 그리기는 재질 구간마다 색 uniform만
바꿔 부른다. NPC 하나가 메시 13~18개 x 재질 2~3구간이라 사람이 많아지면 그리기 횟수가 는다 — 같은 메시를 쓰는
파트끼리 인스턴싱하는 것은 나중 일이다(지금 2D 렌더러가 이미 인스턴싱을 하고 있으니 같은 방식을 따르면 된다).

---

## 11. 검증 체크리스트 — 파일에서 뽑은 기대값

**읽기**

- [ ] 메시 355개, 삼각형 합 42,818 (`[mesh]` 구역의 합과 같다). 모든 `f`가 삼각형
- [ ] `Mob/` 파일의 `o` 수: Wolf 18, Bear 17, Boar 17, Rat 19, Deer 17, Sheep 17, Hen 11 — 각 `.anim`의 `parts` 수와 같다
- [ ] 재질 77개, `# tint` 붙은 것 7개 (`Skin Hair Cloth_Main Cloth_Sub Roof Fur FurSub`)
- [ ] `npc_looks.txt` 43줄, 이름에 공백이 든 줄이 제대로 읽힌다 (`Player` → "견습 종지기")
- [ ] 뼈 수: Human 16, Wolf 19, Bear · Boar · Deer · Sheep 18, Rat 20, Hen 12. 모두 클립 7개
- [ ] 키 수: Human = Idle 121 · Walk 23 · Run 17 · Jump 31 · TurnL90 17 · TurnR90 17 · Turn180 25 (매 프레임, 끝 포함)
- [ ] 모든 키의 쿼터니언 길이 1 (오차 1e-3)

**계산**

- [ ] **바인드 자세로 그린 NPC가 `art/previews/npc_looks.jpg`와 같다** (파트 행렬이 전부 단위 행렬)
- [ ] `Human.anim` Walk 첫 키의 Hips 줄 = `0.01743 0.05233 -0.00091 0.99848  0.0000 0.3760 0.0000`
- [ ] 반복 클립은 첫 키와 마지막 키가 같다 (Human Walk: 같음)
- [ ] TurnL90 마지막 키의 Root `q = (0, 0.70711, 0, 0.70711)` — 돌린 뒤 캐릭터가 **자기 왼쪽(+X였던 쪽)**을 본다
- [ ] Jump 동안 Root `t.y`의 최대 = 사람 0.4148, 늑대 0.5499. 시작과 끝은 0
- [ ] 걷기를 클립 속도 그대로(빠르기 1, 사람 0.59타일/초) 옮기면 디딘 발이 땅에서 미끄러지지 않는다
- [ ] 움직임이 `art/previews/anim/<뼈대>.mp4` · `poses_<뼈대>.jpg`와 같다

**GLB (나) 길을 골랐을 때)**

- [ ] 메시 노드 수: Human 95, Wolf 18, Bear 17, Boar 17, Rat 19, Deer 17, Sheep 17, Hen 11 / Env_Building 59, Env_Nature 25,
  Env_Ground 4, Env_Prop 17, Env_Item 7, Env_Creature 2, Env_Effect 17, Env_Pickup 5, Env_Marker 5, Env_Interior 15. 모든 GLB의 애니메이션은 7개(Env는 0)
- [ ] 쉬는 자세에서 모든 메시 노드의 월드 행렬이 단위 행렬(손에 드는 것은 손 관절로의 이동) — 예: `Chr_Prop_Sword.R` 월드 이동 `(−0.25, 0.46, 0.005)`
- [ ] Human Walk 애니메이션의 마지막 시각이 0.7333초 (예전 파일은 24fps로 잘못 나가 0.9167초였다 — 그 값이 보이면 옛 파일이다)
- [ ] 같은 시각에서 GLB로 구한 메시 노드 월드 행렬과 가) 길(§8.3)로 구한 파트 행렬이 같다(0.001타일 이내)

---

## 12. 하지 말 것 · 주의

- 생성 파일을 손으로 고치지 않는다. 형식이 이 문서와 다르면 생성기 쪽 문제다 — 고치지 말고 알린다
- **`parts.txt` 인덱스를 코드에 숫자로 박지 않는다.** 키 이름으로 찾거나 파일에서 읽는다(인덱스는 늘기만 하지만,
  `[item]`처럼 게임 enum과 어긋나는 구역이 있다)
- OBJ 정점 번호를 메시마다 1부터라고 가정하지 않는다(§3) — 몹 파일에서 깨진다
- 법선을 정점마다 매끄럽게 다시 계산하지 않는다 — 로우폴리는 면마다 평평해야 한다
- Root만 이동이 있다고 가정하지 않는다(§7)
- 왼손 물건을 `Hand.R`에 붙이지 않는다(§7, §9.1)
- 새 `.cpp` · `.h`는 `SimpleGame.vcxproj`와 `.vcxproj.filters`에도 넣는다
- 경로는 `"./Models/…"`. Windows에서도 같은 상대 경로가 맞다(메시 · 파일 이름은 전부 ASCII)

---

## 13. 발사체 · 효과 · 줍는 것 · 머리 위 표식 · 숲의 수관

지금 2D로 그리는 것(`ActorsAllies.cpp`, `Art.cpp`의 `DrawPickup` · `DrawEmber` · `DrawOrb` · `DrawCanopy`,
`ActorsCharacters.cpp`의 체력 막대 · 느낌표)을 3D로 옮긴 메시다. 크기는 2D 픽셀을 32로 나눈 타일, 색은 같은 상수다.
모두 리그가 없다 — `ModelRenderer::MeshAsset(이름)` + `SubmitStatic`으로 그린다(GLB 길이면 `Env_Effect` ·
`Env_Pickup` · `Env_Marker` · `Env_Nature`의 같은 이름 노드).

### 13.0 공통 규칙

- **투명도가 없다.** 지금 3D 패스는 불투명이다. 2D에서 알파로 흐려지던 것은 **배율을 줄여(작아지며) 또는 땅으로
  내려(가라앉으며)** 사라지게 한다 — 아래 표의 `fade`는 "배율에 곱한다"는 뜻이다. 반투명이 꼭 필요하면 `ModelParams`에
  알파를 더하고 블렌딩 패스를 따로 두는 렌더러 작업이 먼저다(이 메시들은 그대로 쓸 수 있다)
- **그때그때 색이 바뀌는 것은 `Cloth_Main` 재질로 빚었다** — 효과의 tint(`EffectActor::m_Tint`), 체력 막대의 채움, 느낌표.
  `ColorChoice.clothMainOverride = true`, `clothMainRgb = 그 색`으로 칠하고 `ModelParams.glow`로 빛낸다
  (2D에서 그 도형에 준 발광 값을 그대로 쓰면 된다)
- **배율이 균일하지 않을 때가 있다**(고리의 두께, 체력 막대의 길이). `ActorMatrix(…)`는 균일 배율만 받으므로
  그 오른쪽에 `S(sx, sy, sz)`를 곱한다
- **높이**: 2D에서 "발밑 위 N픽셀"이던 것은 3D 높이 `h = N / ScreenHeight(1.0)` 타일이다(지금 투영에서 1타일 높이가
  화면 25픽셀이므로 50픽셀 ≈ 2.0타일). 땅 위의 가로 · 세로 거리(반지름 등)는 그냥 32로 나눈다
- **카메라를 보게 세운 것**(머리 위 표식, 베는 궤적): 메시는 +Z(카메라 쪽)를 보고 똑바로 서 있다. 이 렌더러의 투영
  (높이 × cot 52° = 0.78)에서는 똑바로 선 판이 세로로 0.78배 납작해 보인다. **2D와 같은 비율로 보이려면 X축으로
  −14도(윗부분이 뒤로) 눕힌다** — `sin b + cos b × cot(pitch) = 1`의 해다. 액터의 yaw는 곱하지 않는다(늘 카메라를 본다)

### 13.1 발사체 — `[projectile]`

원점 = 무게 중심, **앞(+Z) = 날아가는 쪽**. yaw = `atan2(vx, vy)`(월드 픽셀 속도, §2). 높이는 0.45타일(손 · 가슴 높이)을
권한다 — 2D에는 높이가 없었다.

| 키 | 게임 | 메시 | 그리는 법 |
|---|---|---|---|
| Ember | `ProjectileActor` | `Fx_Ember` | 불꽃 꼬리가 뒤로 빠진다. `emissiveScale`로 2D의 `kGlowEmber` 느낌 |
| Orb | `OrbActor` | `Fx_Orb` | 배율 `0.8 + 0.2 sin(12t + seed·0.1)`, 둘레 조각은 Y축으로 돌린다 |
| Stone | `ThrownActor` Stone | `Fx_Stone` / `Fx_Stone_Angry` | `Team::HitsPlayer`(원한)면 둘째. `m_Spin`으로 X축 회전 |
| Arrow | Arrow | `Fx_Arrow` | 날아가는 쪽을 본다. 돌리지 않는다 |
| Bomb | Bomb | `Fx_Bomb` | 포물선 높이 `sin(π·t) × min(64, range × 0.3)` 픽셀 → 32로 나눈 타일(t = 날아온 몫). 심지 끝이 빛난다 |
| Light | Light | `Fx_Light` | 금빛(`Holy`, 발광 2.2) 낱알과 꼬리 |
| Fireball | Fireball | `Fx_Fireball` | 배율 `0.8 + 0.2 sin(31t)`로 일렁인다. 앞에 노란 속불 |

### 13.2 효과 — `[effect]`

원점 = 땅의 가운데(효과의 자리). 반지름 1로 빚었으니 가로 배율 = 반지름(타일) = `m_Radius / 32`.
`t = age / life`, `fade = 1 − t`, `ease = 1 − (1 − t)²`. `Cloth_Main` = `m_Tint`.

| 키 | 메시 | 그리는 법 (2D 식을 옮긴 것) |
|---|---|---|
| Shockwave | `Fx_Ring` + `Fx_Puff_Dust` x 6 | 고리: 가로 배율 `r(0.25 + 0.75·ease)`, 세로(두께) 배율 `fade`, glow `1.3·fade`. 먼지: 각도 `2πi/6 + 0.4`, 거리 `0.9 × 고리 반지름`, 지름 `2(4 + 5t)/32`, 높이 `+t·10px`, 배율에 `fade` |
| BellRing | `Fx_Ring` x 2 + `Fx_Burst` | 고리 둘째는 0.25 늦게 떠난다: `k = min(1, (t − 0.25·ring)/0.75)`, 반지름 `r(0.2 + 0.8(1 − (1−k)²))`, 두께 · glow `1 − k`. 번쩍임(`t < 0.3`): 높이 18px, 배율(반지름) `26/32 × (1 − t/0.3)` |
| Slash | `Fx_Slash` | 몸 가운데(높이 14px)에 세운다. **2D의 `m_Angle`을 그대로 +Z(카메라) 축 회전으로** — 메시가 오른쪽(+X)을 가운데로 위아래 115도라 2D와 같다. 배율 `r`, 그다음 −14도 눕힘(13.0), glow `0.9·fade`, 배율에 `fade` |
| Blast | `Fx_Burst` + `Fx_Ring` + `Fx_Puff_Smoke` x 5 | 번쩍임: 높이 8px, 배율 `0.6r(1 − 0.4t)·fade²`, glow `2.2·fade`. 고리: 가로 `r(0.3 + 0.7·ease)`, 두께 `fade`. 연기: 각도 `2πi/5`, 거리 `0.35r`, 높이 `(10 + 34t)px`, 지름 `2(10 + 12t)/32 × fade` |
| Blessing | `Fx_Blessing` + `Fx_Mote` x 6 | 빛줄기: 가로 배율 `1 − 0.5t`, 세로 배율 `fade`(가라앉는다), glow `0.9·fade`. 낱알: 가로 `sin(1.7i + 5t) × 14px`, 높이 `(6 + 64t + 7i)px`, 배율 `fade`. **기둥을 통째로 세우지 않았다** — 불투명이면 그 안의 사람이 가려진다 |
| Poison | `Fx_Puff_Poison` x 7 | 자리 `(cos(2.4i + 0.35·time), sin(1.7i + 0.45·time)) × 0.55r`, 지름 `0.68r`, 배율에 `fadeIn × fadeOut`(ZoneActor의 식) |
| Seal | `Fx_Ring` x 2 + `Fx_Rune` x 8 | 고리 둘: 반지름 `r`, `0.72r`, `Cloth_Main` = 봉인의 잉크색 `(0.62, 0.56, 1.0)`. 글자: 각도 `2πi/8 + 0.6·time`, 거리 `0.86r`, 고리의 접선을 보게 yaw = 각도 + 90°, 배율에 `fade` |

`Fx_Puff_*`는 색만 다른 같은 모양이다(먼지 · 연기 · 독). `Fx_Mote`는 다른 불티에도 쓸 수 있다.

### 13.3 떨어진 보급품 — `[pickup]` (`PickupKind` 순서)

원점 = 물건 가운데. 높이 `7px + sin(3·time + seed·0.05) × 1.5px`(13.0의 높이 환산), Y축으로 천천히 돌린다.
그림자는 지금처럼 2D 타원으로 둔다. 사라지기 전 5초의 깜빡임은 알파 대신 **그리고 안 그리기를 번갈아** 한다.

| 키 | 메시 | |
|---|---|---|
| Soul | `Pku_Soul` | 빛나는 마름모(`Soul`). 배율 `(6 + min(4, value × 0.5)) / 6.4` (2D는 45도 돌린 정사각형이라 꼭짓점 사이가 한 변의 1.41배, 메시는 위아래 9px) |
| Heal | `Pku_Heal` | 붉은 병, 앞뒤에 흰 십자 |
| Weapon | `Pku_Weapon` | 비스듬한 짧은 칼과 금빛 고리 |
| Magnet | `Pku_Magnet` | 말굽 자석 |
| Gold | `Pku_Gold` | 세로로 선 금화. 배율 `(4.6 + min(2.5, value × 0.4)) / 3.5`, 2D의 반짝임 대신 Y축으로 `2.6·time` 돈다 |

`[item]`의 `Itm_*`(가방 속 물건 · 땅에 놓인 물건)과는 따로다 — 줍는 것은 2D 아이콘의 생김새를 따랐다.

### 13.4 머리 위 표식 — `[marker]`

원점 = 표식 가운데, +Z(카메라)를 보고 서 있다 → 13.0의 대로 −14도 눕히고 yaw는 곱하지 않는다.
어둠에 묻히지 않게 glow를 조금(0.5~1.5) 준다.

| 키 | 메시 | 그리는 법 |
|---|---|---|
| HealthBack | `Ui_HealthBar_Back` | 막대 바탕(0.82 x 0.15타일). 적: 머리 위 6px, 고용된 마을 사람: 발밑 위 50px |
| HealthFill | `Ui_HealthBar_Fill` | **원점이 왼쪽 끝**이다. 바탕 원점에서 `(−0.375, 0, 0)`에 놓고(앞으로 0.03 나온 것은 메시에 이미 들어 있다) X로 `남은 체력 / 최대` 배율. 색(`Cloth_Main`): 적 `kEyeRed × 0.9`, 고용된 사람 갈래 빛깔(35% 밑이면 `(0.85, 0.25, 0.2)`) |
| Exclaim | `Ui_Exclaim` | 발밑 위 `50px + bob`. 검은 바탕 원판이 붙어 있다. 색: 화남 `kAngerRed (0.92, 0.20, 0.15)`, 다툼 `kQuarrelOrange (1.0, 0.62, 0.2)`, glow `1.4·fade`, 배율에 `fade` |
| Purse | `Ui_Purse` | 훔친 돈주머니. 발밑 위 `48px + bob` |
| TalkSpark | `Ui_TalkSpark` | 말을 걸 수 있게 된 사람(굳었다 깨어남) 머리 위의 불씨. 높이 `1.5 × scale` 타일 + bob, Y축으로 돈다 |

### 13.5 깊은 숲의 수관 — `[canopy]`

깊은 숲 칸(`World::kWoods`)마다 `Nat_Canopy_A/B/C` 중 하나를 세운다. 2D `DrawCanopy`와 같은 두 겹 침엽수라 삼각형
52~62개 — 나무 셋을 묶은 `Nat_Woods`(282개)보다 다섯 배 가볍다. 숲띠가 넓으므로 이쪽을 권한다.
2D와 같은 해시를 쓰면 지금 숲과 같은 자리 · 크기로 선다:

```
hash = PropHash(tileX * 3 + 11, tileY * 5 + 7)
x 흔들기 = ((hash & 0xFF) / 255 − 0.5) × 12px        → /32 타일
z 흔들기 = (((hash >> 8) & 0xFF) / 255 − 0.5) × 8px  → /32 타일
배율     = 0.85 + ((hash >> 16) & 0xF) / 15 × 0.35
밝기     = 0.8 + ((hash >> 20) & 0xF) / 15 × 0.35    → ModelParams.shade에 곱한다(2D는 StructureShade × 0.85 × 이것)
메시     = (hash >> 24) % 3 → A / B / C,  yaw = ((hash >> 12) & 0xFF) / 255 × 2π     ← 이 줄만 3D에서 새로 정했다
```

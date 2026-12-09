#version 330

// 3D 모델 하나(또는 사람 하나)를 그린다.
//
// 정점은 자기가 어느 파트에 붙었는지(a_Part)를 들고 있고, 파트마다 행렬이 하나 있다(u_Parts).
// 걷는 사람은 파트가 열댓 개라 행렬이 열댓 개, 집이나 나무는 하나다. 행렬은 CPU가 이미
// "카메라 기준 타일 좌표"로 만들어 넘기므로 여기서는 곱하고 투영만 한다.
//
// 색은 정점에서 정한다. 재질이 갈아 끼우는 것(피부 · 머리 · 옷 · 지붕 · 털)이면 이 그리기의
// 색을, 아니면 정점에 구워 둔 색을 쓴다. 창과 눈은 따로 다룬다 — 켜졌는지는 그릴 때마다 다르다.
layout(location = 0) in vec3  a_Position;
layout(location = 1) in vec3  a_Normal;
layout(location = 2) in float a_Part;       // 파트 번호
layout(location = 3) in float a_Slot;       // 0 고정색, 1~7 갈아 끼우는 재질, 8 창, 9 눈
layout(location = 4) in vec3  a_Color;      // 고정색(Kd)
layout(location = 5) in float a_Emissive;   // 스스로 빛나는 세기. 0이면 빛나지 않는다

const int kMaxParts = 24;

uniform vec4 u_Parts[kMaxParts * 3];        // 파트마다 3x4 행렬의 세 줄(행 우선)
uniform mat4 u_ViewProj;

uniform vec3  u_Slot[8];                    // 1~7: 갈아 끼우는 재질의 색
uniform vec3  u_Flame;                      // 켜진 창의 색
uniform float u_WindowLit;                  // 0이면 꺼짐, 0보다 크면 깜빡임 세기
uniform float u_WindowGlow;
uniform vec3  u_EyeColor;
uniform float u_EyeGlow;                    // 0이면 눈은 그냥 검다
uniform vec3  u_Frozen;
uniform float u_Darkness;                   // 굳은 만큼 모든 색이 u_Frozen 쪽으로
uniform float u_Glow;                       // 이 값 이상으로 통째로 빛난다(울린 종)

out vec3  v_Color;
out vec3  v_Normal;
out float v_Emissive;
out float v_Height;   // 땅에서의 높이(타일). 들어간 집의 윗부분을 잘라 낼 때 쓴다

void main()
{
	int part = int(a_Part + 0.5);
	vec4 p = vec4(a_Position, 1.0);
	vec4 r0 = u_Parts[part * 3];
	vec4 r1 = u_Parts[part * 3 + 1];
	vec4 r2 = u_Parts[part * 3 + 2];

	vec3 world = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
	v_Normal = vec3(dot(r0.xyz, a_Normal), dot(r1.xyz, a_Normal), dot(r2.xyz, a_Normal));
	v_Height = world.y;
	gl_Position = u_ViewProj * vec4(world, 1.0);

	int slot = int(a_Slot + 0.5);
	vec3 color = a_Color;
	float emissive = a_Emissive;

	if (slot >= 1 && slot <= 7)
	{
		color = u_Slot[slot];
		emissive = 0.0;
	}
	else if (slot == 8)
	{
		// 창 — 되찾은 마을의 집에서만 켜진다. 꺼져 있으면 어두운 유리다.
		emissive = 0.0;
		if (u_WindowLit > 0.0)
		{
			color = u_Flame * u_WindowLit;
			emissive = u_WindowGlow;
		}
	}
	else if (slot == 9)
	{
		// 눈 — 어둠의 것들만 빛난다
		emissive = 0.0;
		if (u_EyeGlow > 0.0)
		{
			color = u_EyeColor;
			emissive = u_EyeGlow;
		}
	}

	emissive = max(emissive, u_Glow);

	// 굳는 것은 색이다. 스스로 빛나는 것은 굳지 않는다.
	if (emissive <= 0.0)
	{
		color = mix(color, u_Frozen, u_Darkness);
	}

	v_Color = color;
	v_Emissive = emissive;
}

#version 330

// 3D 모델의 색. 2D 도형과 똑같이 두 곳에 쓴다 — 장면과 발광(Bloom의 원본).
//
// 빛은 한 방향뿐이다(왼쪽 위 앞에서). 면마다 법선이 하나라 낮은 면 수의 면들이 그대로 드러난다.
// 안개 속에서 얼마나 보이는가(u_Shade)와 불빛이 닿아 따뜻해지는 것(u_Warmth)은 2D 그림과 같은 규칙이다 —
// 색 = Mix(색, 불꽃, 따뜻함) x 안개.
// 스스로 빛나는 곳은 빛을 받지 않고 제 색 그대로다. 그 색에 세기를 곱한 것이 발광 버퍼로 간다.
in vec3  v_Color;
in vec3  v_Normal;
in float v_Emissive;
in float v_Height;

uniform vec3  u_LightDir;      // 빛이 오는 쪽(정규화)
uniform float u_Ambient;       // 빛이 안 닿는 면의 밝기
uniform vec3  u_Flame;
uniform float u_Shade;
uniform float u_Warmth;
uniform float u_Flash;         // 맞은 순간 하얗게
uniform float u_EmissiveScale; // 빛나는 곳의 세기에 곱한다(등불 · 불꽃이 일렁이게)
uniform float u_CutHeight;     // 이보다 높은 곳은 그리지 않는다 — 플레이어가 들어간 집을 위에서 들여다보게

layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 EmissiveColor;

void main()
{
	if (v_Height > u_CutHeight)
	{
		discard;
	}

	if (v_Emissive > 0.0)
	{
		vec3 glowing = mix(v_Color, vec3(1.0), u_Flash);
		FragColor = vec4(glowing, 1.0);
		EmissiveColor = vec4(glowing * v_Emissive * u_EmissiveScale, 1.0);
		return;
	}

	// 잘라 낸 집은 벽의 안쪽 면(바깥을 향한 법선의 뒷면)이 보인다. 그 집만 양면으로 빛을 받게 한다
	float facing = dot(normalize(v_Normal), u_LightDir);
	float diffuse = (u_CutHeight < 100.0) ? abs(facing) * 0.85 : max(facing, 0.0);
	float light = u_Ambient + (1.0 - u_Ambient) * diffuse;

	vec3 color = mix(v_Color, u_Flame, u_Warmth) * (u_Shade * light);
	color = mix(color, vec3(1.0), u_Flash);

	FragColor = vec4(color, 1.0);
	EmissiveColor = vec4(0.0, 0.0, 0.0, 1.0);   // 불투명한 것은 그 뒤의 빛을 가린다
}

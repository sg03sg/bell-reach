#pragma once

#include <cmath>

//
// 3D 모델에 쓰는 작은 수학.
//
// 좌표는 모델 파일과 같다: Y 위, 앞이 +Z, 오른쪽이 +X(OpenGL 오른손 좌표계), 1 = 타일 한 칸.
// 행렬은 열벡터 규약(행렬 · 정점)이고 OpenGL처럼 열 우선으로 저장한다 — m[열 * 4 + 행].
// 그래서 glUniformMatrix4fv(…, GL_FALSE, m)으로 그대로 넘길 수 있다.
//
// 외부 라이브러리 없이 모델 로더가 쓰는 만큼만 둔다.
//
struct Vec3
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;

	Vec3() {}
	Vec3(float ax, float ay, float az) : x(ax), y(ay), z(az) {}

	Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
	Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
	Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
	Vec3 operator-() const { return Vec3(-x, -y, -z); }
};

inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t)
{
	return Vec3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
}

// 단위 쿼터니언. 파일과 같은 x y z w 순서.
struct Quat
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float w = 1.0f;

	Quat() {}
	Quat(float ax, float ay, float az, float aw) : x(ax), y(ay), z(az), w(aw) {}

	static Quat Identity() { return Quat(); }

	// Y축으로 radians만큼. 양수 = 위에서 보아 반시계 = 캐릭터가 왼쪽으로 돈다.
	static Quat AroundY(float radians)
	{
		return Quat(0.0f, std::sin(radians * 0.5f), 0.0f, std::cos(radians * 0.5f));
	}

	float Length() const { return std::sqrt(x * x + y * y + z * z + w * w); }
};

inline float Dot(const Quat& a, const Quat& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

inline Quat Normalize(const Quat& q)
{
	const float length = q.Length();
	if (length < 1.0e-8f)
	{
		return Quat();
	}
	const float inverse = 1.0f / length;
	return Quat(q.x * inverse, q.y * inverse, q.z * inverse, q.w * inverse);
}

//
// 두 회전 사이. 내적이 음수면 b를 뒤집어 짧은 쪽으로 돈다(같은 회전의 두 표현).
// 거의 같으면(0.9995 넘게) 정규화한 선형 보간으로 대신한다 — 각도가 0에 가까우면
// slerp의 sin 나눗셈이 불안정하다.
//
inline Quat Slerp(const Quat& a, Quat b, float t)
{
	float cosine = Dot(a, b);
	if (cosine < 0.0f)
	{
		b = Quat(-b.x, -b.y, -b.z, -b.w);
		cosine = -cosine;
	}

	if (cosine > 0.9995f)
	{
		return Normalize(Quat(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
		                      a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t));
	}

	const float angle = std::acos(cosine);
	const float sine = std::sin(angle);
	const float wa = std::sin((1.0f - t) * angle) / sine;
	const float wb = std::sin(t * angle) / sine;
	return Quat(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb);
}

// 4x4 행렬. m[열 * 4 + 행].
struct Mat4
{
	float m[16];

	Mat4()
	{
		for (int i = 0; i < 16; ++i)
		{
			m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
		}
	}

	static Mat4 Identity() { return Mat4(); }

	static Mat4 Translation(const Vec3& t)
	{
		Mat4 r;
		r.m[12] = t.x;
		r.m[13] = t.y;
		r.m[14] = t.z;
		return r;
	}

	static Mat4 Scale(float s)
	{
		Mat4 r;
		r.m[0] = s;
		r.m[5] = s;
		r.m[10] = s;
		return r;
	}

	static Mat4 RotationY(float radians)
	{
		const float c = std::cos(radians);
		const float s = std::sin(radians);
		Mat4 r;
		r.m[0] = c;     // 열 0: X축이 가는 곳
		r.m[2] = -s;
		r.m[8] = s;     // 열 2: Z축이 가는 곳 — +Z는 (sin, 0, cos)으로 간다
		r.m[10] = c;
		return r;
	}

	// Z축으로 radians만큼(종이 좌우로 흔들릴 때)
	static Mat4 RotationZ(float radians)
	{
		const float c = std::cos(radians);
		const float s = std::sin(radians);
		Mat4 r;
		r.m[0] = c;
		r.m[1] = s;
		r.m[4] = -s;
		r.m[5] = c;
		return r;
	}

	static Mat4 FromQuat(const Quat& q)
	{
		const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
		const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
		const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

		Mat4 r;
		r.m[0] = 1.0f - 2.0f * (yy + zz);
		r.m[1] = 2.0f * (xy + wz);
		r.m[2] = 2.0f * (xz - wy);

		r.m[4] = 2.0f * (xy - wz);
		r.m[5] = 1.0f - 2.0f * (xx + zz);
		r.m[6] = 2.0f * (yz + wx);

		r.m[8] = 2.0f * (xz + wy);
		r.m[9] = 2.0f * (yz - wx);
		r.m[10] = 1.0f - 2.0f * (xx + yy);
		return r;
	}

	// 국소 = T(t) · R(q). 뼈의 키프레임이 이 꼴이다.
	static Mat4 FromTranslationRotation(const Vec3& t, const Quat& q)
	{
		Mat4 r = FromQuat(q);
		r.m[12] = t.x;
		r.m[13] = t.y;
		r.m[14] = t.z;
		return r;
	}

	Mat4 operator*(const Mat4& b) const
	{
		Mat4 r;
		for (int column = 0; column < 4; ++column)
		{
			for (int row = 0; row < 4; ++row)
			{
				float sum = 0.0f;
				for (int k = 0; k < 4; ++k)
				{
					sum += m[k * 4 + row] * b.m[column * 4 + k];
				}
				r.m[column * 4 + row] = sum;
			}
		}
		return r;
	}

	Vec3 TransformPoint(const Vec3& p) const
	{
		return Vec3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
		            m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
		            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
	}

	// 법선처럼 이동 없이 돌리기만 한다(배율이 균일할 때만 맞다 — 이 게임의 모델은 늘 균일하다)
	Vec3 TransformDirection(const Vec3& d) const
	{
		return Vec3(m[0] * d.x + m[4] * d.y + m[8] * d.z,
		            m[1] * d.x + m[5] * d.y + m[9] * d.z,
		            m[2] * d.x + m[6] * d.y + m[10] * d.z);
	}

	Vec3 Origin() const { return Vec3(m[12], m[13], m[14]); }
};

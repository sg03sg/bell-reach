#include "stdafx.h"
#include "ModelRenderer.h"

#include "Art.h"
#include "Interior.h"
#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <iostream>

//
// 3D 모델 그리기 — 투영, GPU 버퍼, 제출과 한꺼번에 그리기.
// 정점 하나는 12개의 float이다: 위치 3, 법선 3, 파트 번호, 슬롯, 고정색 3, 발광 세기.
//
namespace
{
	const float kPi = 3.14159265358979f;

	// 깊이를 −1~1에 담는 범위(타일). 화면 가장자리에서 종탑 꼭대기까지 넉넉히 든다
	const float kDepthRange = 40.0f;

	// 빛이 오는 쪽 — 왼쪽 위 앞. 정면(+Z)은 0.55, 윗면은 0.75, 왼쪽 면은 0.35, 오른쪽 면은 빛이 닿지 않는다
	const float kLightDir[3] = { -0.352f, 0.755f, 0.553f };
	const float kAmbient = 0.58f;

	// 재질 → 슬롯 번호(Model.vs)
	int SlotOf(const ModelMaterial& material)
	{
		if (material.name == "Window") { return 8; }
		if (material.name == "Eye")    { return 9; }
		switch (material.slot)
		{
		case TintSlot::Skin:      return 1;
		case TintSlot::Hair:      return 2;
		case TintSlot::ClothMain: return 3;
		case TintSlot::ClothSub:  return 4;
		case TintSlot::Roof:      return 5;
		case TintSlot::Fur:       return 6;
		case TintSlot::FurSub:    return 7;
		default:                  return 0;
		}
	}

	// 스스로 빛나는 세기. Ke = Kd x 세기이므로 가장 밝은 채널끼리 나누면 세기가 나온다
	float EmissiveIntensity(const ModelMaterial& material)
	{
		const float ke = std::max(material.ke[0], std::max(material.ke[1], material.ke[2]));
		const float kd = std::max(material.kd[0], std::max(material.kd[1], material.kd[2]));
		return (ke > 0.0f && kd > 1.0e-4f) ? ke / kd : 0.0f;
	}
}

bool ModelRenderer::Initialize(Renderer* renderer, const ModelLibrary* library)
{
	m_Ready = false;
	m_Library = library;
	if (renderer == nullptr || library == nullptr || !library->IsLoaded())
	{
		return false;
	}

	m_Program = renderer->CompileShaders("./Shaders/Model.vs", "./Shaders/Model.fs");
	if (m_Program == 0)
	{
		std::cout << "3D 모델 셰이더를 불러오지 못해 모델 없이 2D로 그립니다.\n";
		return false;
	}

	auto uniform = [&](const char* name) { return glGetUniformLocation(m_Program, name); };
	m_Loc.parts = uniform("u_Parts");
	m_Loc.viewProj = uniform("u_ViewProj");
	m_Loc.slot = uniform("u_Slot");
	m_Loc.flame = uniform("u_Flame");
	m_Loc.windowLit = uniform("u_WindowLit");
	m_Loc.windowGlow = uniform("u_WindowGlow");
	m_Loc.eyeColor = uniform("u_EyeColor");
	m_Loc.eyeGlow = uniform("u_EyeGlow");
	m_Loc.frozen = uniform("u_Frozen");
	m_Loc.darkness = uniform("u_Darkness");
	m_Loc.glow = uniform("u_Glow");
	m_Loc.lightDir = uniform("u_LightDir");
	m_Loc.ambient = uniform("u_Ambient");
	m_Loc.shade = uniform("u_Shade");
	m_Loc.warmth = uniform("u_Warmth");
	m_Loc.flash = uniform("u_Flash");
	m_Loc.emissiveScale = uniform("u_EmissiveScale");
	m_Loc.cutHeight = uniform("u_CutHeight");

	if (m_Loc.parts < 0 || m_Loc.viewProj < 0 || m_Loc.slot < 0)
	{
		std::cout << "3D 모델 셰이더의 입력을 찾지 못해 모델 없이 2D로 그립니다.\n";
		return false;
	}

	// 갈아 끼우는 재질의 번호. 슬롯 번호 순서(Model.vs · SlotOf)와 같다
	const char* const names[kSlots] = { "", "Skin", "Hair", "Cloth_Main", "Cloth_Sub", "Roof", "Fur", "FurSub" };
	for (int i = 0; i < kSlots; ++i)
	{
		m_SlotMaterial[i] = (i == 0) ? -1 : library->FindMaterial(names[i]);
	}

	m_Items.reserve(512);
	m_Matrices.reserve(512 * 12);
	m_Ready = true;
	std::cout << "3D 모델 렌더러 준비 완료 (V: 3D 모델 켜고 끄기)\n";
	return true;
}

// ═══ 투영 ═════════════════════════════════════════════════════════

void ModelRenderer::SetViewProjection(int windowWidth, int windowHeight)
{
	// 카메라 기준 타일 좌표 (x', y, z')를 클립 공간으로. 열 우선 — m[열 * 4 + 행].
	//   x = 64 / W x x'
	//   y = (64 cot / H) y − (64 / H) z'
	//   z = −(sin y + cos z') / D        (가까울수록 작다 — GL의 깊이 비교와 같은 방향)
	const float pitch = kPitchDegrees * kPi / 180.0f;
	const float s = std::sin(pitch);
	const float c = std::cos(pitch);
	const float width = static_cast<float>(std::max(1, windowWidth));
	const float height = static_cast<float>(std::max(1, windowHeight));

	for (int i = 0; i < 16; ++i)
	{
		m_ViewProj[i] = 0.0f;
	}
	m_ViewProj[0] = 64.0f / width;
	m_ViewProj[5] = 64.0f * (c / s) / height;
	m_ViewProj[9] = -64.0f / height;
	m_ViewProj[6] = -s / kDepthRange;
	m_ViewProj[10] = -c / kDepthRange;
	m_ViewProj[15] = 1.0f;
}

void ModelRenderer::BeginFrame(float cameraX, float cameraY, int windowWidth, int windowHeight)
{
	m_CameraX = cameraX;
	m_CameraY = cameraY;
	m_WindowWidth = windowWidth;
	m_WindowHeight = windowHeight;
	m_Items.clear();
	m_Matrices.clear();

	if (!Enabled())
	{
		return;
	}
	SetViewProjection(windowWidth, windowHeight);

	// 장면 버퍼의 깊이를 비운다. 2D는 깊이를 쓰지 않으므로 그 사이에는 영향이 없다.
	glDepthMask(GL_TRUE);
	glClear(GL_DEPTH_BUFFER_BIT);
}

Mat4 ModelRenderer::ActorMatrix(float worldX, float worldY, float yaw, float scale, float height) const
{
	const float tile = static_cast<float>(Art::kTileSize);
	const Vec3 position((worldX - m_CameraX) / tile, height, (worldY - m_CameraY) / tile);
	return ::ActorMatrix(position, yaw, scale);
}

float ModelRenderer::ScreenHeight(float heightTiles) const
{
	const float pitch = kPitchDegrees * kPi / 180.0f;
	return heightTiles * static_cast<float>(Art::kTileSize) * (std::cos(pitch) / std::sin(pitch));
}

bool ModelRenderer::IsVisible(float worldX, float worldY, float radiusTiles, float heightTiles) const
{
	const float tile = static_cast<float>(Art::kTileSize);
	const float cotangent = std::cos(kPitchDegrees * kPi / 180.0f) / std::sin(kPitchDegrees * kPi / 180.0f);

	const float screenX = worldX - m_CameraX;
	const float screenUp = m_CameraY - worldY;
	const float reach = radiusTiles * tile + 16.0f;
	const float halfWidth = m_WindowWidth * 0.5f;
	const float halfHeight = m_WindowHeight * 0.5f;

	return screenX + reach >= -halfWidth && screenX - reach <= halfWidth
	    && screenUp + reach + heightTiles * tile * cotangent >= -halfHeight
	    && screenUp - reach <= halfHeight;
}

// ═══ GPU에 올리기 ═════════════════════════════════════════════════

ModelAsset* ModelRenderer::Build(const std::string& key, const std::vector<DrawPart>& parts, const Rig* rig)
{
	if (!m_Ready || parts.empty() || static_cast<int>(parts.size()) > kMaxParts)
	{
		if (static_cast<int>(parts.size()) > kMaxParts)
		{
			std::cout << "[모델] " << key << ": 파트가 " << parts.size() << "개라 " << kMaxParts << "개까지만 그릴 수 있다\n";
		}
		return nullptr;
	}

	std::vector<float> vertices;
	float radius = 0.0f;
	float height = 0.0f;

	for (size_t p = 0; p < parts.size(); ++p)
	{
		const ModelMesh* mesh = parts[p].mesh;
		if (mesh == nullptr)
		{
			continue;
		}
		for (const MeshRange& range : mesh->ranges)
		{
			const ModelMaterial& material = m_Library->Materials()[static_cast<size_t>(range.material)];
			const float slot = static_cast<float>(SlotOf(material));
			const float emissive = EmissiveIntensity(material);

			for (int t = 0; t < range.triCount * 3; ++t)
			{
				const float* v = &mesh->vertices[static_cast<size_t>(range.firstTri * 3 + t) * ModelMesh::kFloatsPerVertex];
				const float row[kFloatsPerVertex] =
				{
					v[0], v[1], v[2], v[3], v[4], v[5],
					static_cast<float>(p), slot,
					material.kd[0], material.kd[1], material.kd[2],
					emissive
				};
				vertices.insert(vertices.end(), row, row + kFloatsPerVertex);

				radius = std::max(radius, std::sqrt(v[0] * v[0] + v[2] * v[2]));
				height = std::max(height, v[1]);
			}
		}
	}
	if (vertices.empty())
	{
		return nullptr;
	}

	std::unique_ptr<ModelAsset> asset(new ModelAsset());
	asset->parts = parts;
	asset->rig = rig;
	asset->vertexCount = static_cast<int>(vertices.size() / kFloatsPerVertex);
	// 걷고 뛰는 몸짓이 가장자리를 넘어도 잘리지 않게 여유를 둔다(리그가 있을 때만)
	asset->radius = radius + (rig != nullptr ? 0.6f : 0.1f);
	asset->height = height + (rig != nullptr ? 0.5f : 0.1f);

	glGenVertexArrays(1, &asset->vao);
	glGenBuffers(1, &asset->vbo);
	glBindVertexArray(asset->vao);
	glBindBuffer(GL_ARRAY_BUFFER, asset->vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)), vertices.data(), GL_STATIC_DRAW);

	const GLsizei stride = static_cast<GLsizei>(kFloatsPerVertex * sizeof(float));
	auto attribute = [&](GLuint location, GLint size, int firstFloat)
	{
		glEnableVertexAttribArray(location);
		glVertexAttribPointer(location, size, GL_FLOAT, GL_FALSE, stride,
		                      reinterpret_cast<const void*>(static_cast<size_t>(firstFloat) * sizeof(float)));
	};
	attribute(0, 3, 0);    // 위치
	attribute(1, 3, 3);    // 법선
	attribute(2, 1, 6);    // 파트 번호
	attribute(3, 1, 7);    // 슬롯
	attribute(4, 3, 8);    // 고정색
	attribute(5, 1, 11);   // 발광 세기

	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	ModelAsset* raw = asset.get();
	m_Assets[key] = std::move(asset);
	return raw;
}

const ModelAsset* ModelRenderer::NpcAsset(const std::string& lookKey)
{
	if (!m_Ready)
	{
		return nullptr;
	}
	const std::string key = "npc:" + lookKey;
	auto found = m_Assets.find(key);
	if (found != m_Assets.end())
	{
		return found->second.get();
	}

	const NpcLook* look = m_Library->FindLook(lookKey);
	std::vector<DrawPart> parts;
	if (look == nullptr || !m_Library->AssembleNpc(*look, parts))
	{
		m_Assets[key] = nullptr;   // 없는 것을 다시 찾아보지 않는다
		return nullptr;
	}
	return Build(key, parts, m_Library->HumanRig());
}

const ModelAsset* ModelRenderer::MobAsset(const std::string& mobKey)
{
	if (!m_Ready)
	{
		return nullptr;
	}
	const std::string key = "mob:" + mobKey;
	auto found = m_Assets.find(key);
	if (found != m_Assets.end())
	{
		return found->second.get();
	}

	const MobInfo* mob = m_Library->FindMob(mobKey);
	std::vector<DrawPart> parts;
	if (mob == nullptr || !m_Library->AssembleMob(*mob, parts))
	{
		m_Assets[key] = nullptr;
		return nullptr;
	}
	return Build(key, parts, mob->rig);
}

const ModelAsset* ModelRenderer::MeshAsset(const std::string& meshName)
{
	if (!m_Ready)
	{
		return nullptr;
	}
	const std::string key = "mesh:" + meshName;
	auto found = m_Assets.find(key);
	if (found != m_Assets.end())
	{
		return found->second.get();
	}

	std::vector<DrawPart> parts(1);
	parts[0].mesh = m_Library->FindMesh(meshName);
	parts[0].bone = -1;
	parts[0].prop = false;
	if (parts[0].mesh == nullptr)
	{
		m_Assets[key] = nullptr;
		return nullptr;
	}
	return Build(key, parts, nullptr);
}

// ═══ 집 안 가구 ═══════════════════════════════════════════════════
//
// 아트가 없는 가구는 상자를 쌓아 만든다. 상자마다 다섯 면(바닥면은 보이지 않아 뺀다),
// 면마다 법선 하나 — 다른 로우폴리 모델과 같은 납작한 음영이 된다.
// 같은 재질의 상자끼리 모아 한 구간으로 만든다(재질 구간이 모델 파일과 같은 꼴이 되도록).
//
namespace
{
	void AddQuad(ModelMesh& mesh, const float corners[4][3], float nx, float ny, float nz)
	{
		const int order[6] = { 0, 1, 2, 0, 2, 3 };
		for (int i = 0; i < 6; ++i)
		{
			const float* c = corners[order[i]];
			const float vertex[6] = { c[0], c[1], c[2], nx, ny, nz };
			mesh.vertices.insert(mesh.vertices.end(), vertex, vertex + 6);
		}
		mesh.triangles += 2;
	}

	void AddBox(ModelMesh& mesh, const Interior::Box& box)
	{
		const float x0 = box.x - box.sizeX * 0.5f;
		const float x1 = box.x + box.sizeX * 0.5f;
		const float y0 = box.y;
		const float y1 = box.y + box.sizeY;
		const float z0 = box.z - box.sizeZ * 0.5f;
		const float z1 = box.z + box.sizeZ * 0.5f;

		const float right[4][3] = { { x1, y0, z1 }, { x1, y0, z0 }, { x1, y1, z0 }, { x1, y1, z1 } };
		const float left[4][3]  = { { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 }, { x0, y1, z0 } };
		const float top[4][3]   = { { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x0, y1, z0 } };
		const float front[4][3] = { { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
		const float back[4][3]  = { { x1, y0, z0 }, { x0, y0, z0 }, { x0, y1, z0 }, { x1, y1, z0 } };
		AddQuad(mesh, right, 1.0f, 0.0f, 0.0f);
		AddQuad(mesh, left, -1.0f, 0.0f, 0.0f);
		AddQuad(mesh, top, 0.0f, 1.0f, 0.0f);
		AddQuad(mesh, front, 0.0f, 0.0f, 1.0f);
		AddQuad(mesh, back, 0.0f, 0.0f, -1.0f);
	}
}

const ModelAsset* ModelRenderer::FurnitureAsset(Furniture kind)
{
	if (!m_Ready)
	{
		return nullptr;
	}
	if (const char* meshName = Interior::MeshName(kind))
	{
		return MeshAsset(meshName);
	}
	// 가구 전용 모델이 생겼으면 그것을 쓴다(Models/Interior/README.md). 없으면 아래에서 상자로 만든다
	if (const char* modelName = Interior::ModelName(kind))
	{
		if (m_Library->FindMesh(modelName) != nullptr)
		{
			return MeshAsset(modelName);
		}
	}

	const std::string key = "furniture:" + std::to_string(static_cast<int>(kind));
	auto found = m_Assets.find(key);
	if (found != m_Assets.end())
	{
		return found->second.get();
	}

	std::vector<Interior::Box> boxes;
	if (!Interior::Boxes(kind, boxes))
	{
		m_Assets[key] = nullptr;
		return nullptr;
	}

	// 재질 번호를 매기고 같은 재질끼리 모은다. 없는 재질 이름이면 나무로
	const int fallback = std::max(0, m_Library->FindMaterial("Wood"));
	std::vector<std::pair<int, size_t> > order;
	for (size_t i = 0; i < boxes.size(); ++i)
	{
		const int material = m_Library->FindMaterial(boxes[i].material);
		order.push_back(std::make_pair(material >= 0 ? material : fallback, i));
	}
	std::stable_sort(order.begin(), order.end(),
	                 [](const std::pair<int, size_t>& a, const std::pair<int, size_t>& b) { return a.first < b.first; });

	std::unique_ptr<ModelMesh> mesh(new ModelMesh());
	mesh->name = key;
	for (size_t i = 0; i < order.size(); ++i)
	{
		if (mesh->ranges.empty() || mesh->ranges.back().material != order[i].first)
		{
			MeshRange range;
			range.material = order[i].first;
			range.firstTri = mesh->triangles;
			mesh->ranges.push_back(range);
		}
		const int before = mesh->triangles;
		AddBox(*mesh, boxes[order[i].second]);
		mesh->ranges.back().triCount += mesh->triangles - before;
	}

	std::vector<DrawPart> parts(1);
	parts[0].mesh = mesh.get();
	parts[0].bone = -1;
	parts[0].prop = false;
	m_ProceduralMeshes.push_back(std::move(mesh));
	return Build(key, parts, nullptr);
}

// ═══ 제출 ═════════════════════════════════════════════════════════

void ModelRenderer::FillItem(Item& item, const ModelParams& params) const
{
	const ColorChoice& colors = params.colors;
	float emissive[3];
	for (int slot = 1; slot < kSlots; ++slot)
	{
		float* rgb = &item.slots[slot * 3];
		if (m_SlotMaterial[slot] >= 0)
		{
			// 굳음은 셰이더가 한꺼번에 한다 — 여기서는 칸의 색만 정한다
			m_Library->ResolveColor(m_SlotMaterial[slot], colors, rgb, emissive);
		}
		else
		{
			rgb[0] = rgb[1] = rgb[2] = 1.0f;
		}
	}

	item.shade = params.shade;
	item.warmth = params.warmth;
	item.flash = params.flash;
	item.glow = params.glow;
	item.emissiveScale = params.emissiveScale;
	item.windowLit = colors.windowsLit ? std::max(0.01f, params.windowFlicker) : 0.0f;
	item.darkness = std::max(0.0f, std::min(1.0f, colors.darkness));
	item.cutHeight = params.cutHeight;
	item.eyeGlow = colors.eyeGlow ? colors.eyeIntensity : 0.0f;
	for (int k = 0; k < 3; ++k)
	{
		item.eye[k] = colors.eyeRgb[k];
	}
}

void ModelRenderer::Submit(const ModelAsset* asset, const Mat4* partMatrices, int count, const ModelParams& params)
{
	if (!Enabled() || asset == nullptr || partMatrices == nullptr || count <= 0)
	{
		return;
	}
	// 상수는 값으로만 비교한다(std::min처럼 참조로 넘기면 정의가 없는 정적 상수는 링크 에러가 난다)
	if (count > asset->PartCount()) { count = asset->PartCount(); }
	if (count > kMaxParts) { count = kMaxParts; }

	Item item;
	item.asset = asset;
	item.partCount = count;
	item.matrixOffset = m_Matrices.size();
	FillItem(item, params);

	// 행렬을 3x4로 — 셰이더가 정점에 줄마다 내적한다. Mat4는 열 우선이라 행을 골라 낸다
	for (int i = 0; i < count; ++i)
	{
		const float* m = partMatrices[i].m;
		for (int row = 0; row < 3; ++row)
		{
			m_Matrices.push_back(m[0 * 4 + row]);
			m_Matrices.push_back(m[1 * 4 + row]);
			m_Matrices.push_back(m[2 * 4 + row]);
			m_Matrices.push_back(m[3 * 4 + row]);
		}
	}
	m_Items.push_back(item);
}

void ModelRenderer::SubmitStatic(const ModelAsset* asset, const Mat4& transform, const ModelParams& params)
{
	Submit(asset, &transform, 1, params);
}

// ═══ 그리기 ═══════════════════════════════════════════════════════

void ModelRenderer::Flush(Renderer* renderer)
{
	m_LastDrawCalls = 0;
	if (!Enabled() || m_Items.empty() || renderer == nullptr)
	{
		m_Items.clear();
		m_Matrices.clear();
		return;
	}

	// 2D로 쌓아 둔 것이 먼저 나가야 한다(땅 · 그림자 · 2D 물건). 이 모델들은 그 위에 얹힌다.
	renderer->Flush();

	GLint previousVao = 0;
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);

	glUseProgram(m_Program);
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);   // 모델은 불투명하다. 뒤의 발광까지 덮는다

	glUniformMatrix4fv(m_Loc.viewProj, 1, GL_FALSE, m_ViewProj);
	glUniform3f(m_Loc.lightDir, kLightDir[0], kLightDir[1], kLightDir[2]);
	glUniform1f(m_Loc.ambient, kAmbient);
	glUniform3f(m_Loc.flame, Art::kFlame[0], Art::kFlame[1], Art::kFlame[2]);
	glUniform3f(m_Loc.frozen, Art::kFrozen[0], Art::kFrozen[1], Art::kFrozen[2]);
	glUniform1f(m_Loc.windowGlow, Art::kGlowWindow);

	int triangles = 0;
	for (size_t i = 0; i < m_Items.size(); ++i)
	{
		const Item& item = m_Items[i];

		glUniform4fv(m_Loc.parts, item.partCount * 3, &m_Matrices[item.matrixOffset]);
		glUniform3fv(m_Loc.slot, kSlots, item.slots);
		glUniform1f(m_Loc.shade, item.shade);
		glUniform1f(m_Loc.warmth, item.warmth);
		glUniform1f(m_Loc.flash, item.flash);
		glUniform1f(m_Loc.glow, item.glow);
		glUniform1f(m_Loc.emissiveScale, item.emissiveScale);
		glUniform1f(m_Loc.windowLit, item.windowLit);
		glUniform3f(m_Loc.eyeColor, item.eye[0], item.eye[1], item.eye[2]);
		glUniform1f(m_Loc.eyeGlow, item.eyeGlow);
		glUniform1f(m_Loc.darkness, item.darkness);
		glUniform1f(m_Loc.cutHeight, item.cutHeight);

		glBindVertexArray(item.asset->vao);
		glDrawArrays(GL_TRIANGLES, 0, item.asset->vertexCount);

		++m_LastDrawCalls;
		triangles += item.asset->vertexCount / 3;
	}

	// 2D 렌더러가 기대하는 상태로 되돌린다
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glBindVertexArray(static_cast<GLuint>(previousVao));

	renderer->AddDraws(DrawTag::Model3D, m_LastDrawCalls, static_cast<int>(m_Items.size()));
	(void)triangles;

	m_Items.clear();
	m_Matrices.clear();
}

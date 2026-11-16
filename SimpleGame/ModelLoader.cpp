#include "stdafx.h"
#include "ModelData.h"

#include "Art.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unordered_set>

//
// 모델 파일 읽기 · 조립 · 색 — docs/MODEL_LOADER.md §3 ~ §9.
//
// 파일은 모두 생성기(tools/models/build_models.py)가 만든다. 형식이 문서와 다르면 고치지 않고
// 경고만 찍는다 — 생성기 쪽 문제다. npc_looks.txt만 사람이 고치므로 범위를 하나하나 본다.
//
// 공통: UTF-8, 줄 끝 LF('\r'도 지운다), '#'부터 줄 끝은 주석, 칸은 공백 여러 개로 나뉜다.
//
namespace
{
	int g_Warnings = 0;

	void Warn(const std::string& where, const std::string& what)
	{
		++g_Warnings;
		std::cout << "[모델] " << where << ": " << what << "\n";
	}

	bool ReadLines(const std::string& path, std::vector<std::string>& lines)
	{
		std::ifstream file(path.c_str(), std::ios::binary);
		if (!file)
		{
			return false;
		}
		std::string line;
		while (std::getline(file, line))
		{
			if (!line.empty() && line[line.size() - 1] == '\r')
			{
				line.erase(line.size() - 1);
			}
			lines.push_back(line);
		}
		return true;
	}

	std::string Trim(const std::string& text)
	{
		const size_t first = text.find_first_not_of(" \t");
		if (first == std::string::npos)
		{
			return std::string();
		}
		const size_t last = text.find_last_not_of(" \t");
		return text.substr(first, last - first + 1);
	}

	// '#' 앞이 내용, 뒤가 주석. 주석은 몹의 한글 이름처럼 쓰일 때가 있어 따로 돌려준다.
	std::string StripComment(const std::string& line, std::string* comment = nullptr)
	{
		const size_t hash = line.find('#');
		if (hash == std::string::npos)
		{
			if (comment != nullptr) { comment->clear(); }
			return line;
		}
		if (comment != nullptr)
		{
			*comment = Trim(line.substr(hash + 1));
		}
		return line.substr(0, hash);
	}

	// 공백으로 나눈다. 정점 줄이 수만 개라 istringstream 대신 직접 훑는다(디버그 빌드에서 열 배 빠르다).
	std::vector<std::string> Tokens(const std::string& text)
	{
		std::vector<std::string> tokens;
		const size_t length = text.size();
		size_t i = 0;
		while (i < length)
		{
			while (i < length && (text[i] == ' ' || text[i] == '\t'))
			{
				++i;
			}
			const size_t start = i;
			while (i < length && text[i] != ' ' && text[i] != '\t')
			{
				++i;
			}
			if (i > start)
			{
				tokens.push_back(text.substr(start, i - start));
			}
		}
		return tokens;
	}

	bool ToInt(const std::string& text, int& out)
	{
		if (text.empty())
		{
			return false;
		}
		char* end = nullptr;
		const long value = std::strtol(text.c_str(), &end, 10);
		if (end == nullptr || *end != '\0')
		{
			return false;
		}
		out = static_cast<int>(value);
		return true;
	}

	bool ToFloat(const std::string& text, float& out)
	{
		if (text.empty())
		{
			return false;
		}
		char* end = nullptr;
		const float value = std::strtof(text.c_str(), &end);
		if (end == nullptr || *end != '\0')
		{
			return false;
		}
		out = value;
		return true;
	}

	std::string Join(const std::string& root, const std::string& file)
	{
		if (root.empty())
		{
			return file;
		}
		const char last = root[root.size() - 1];
		return (last == '/' || last == '\\') ? root + file : root + "/" + file;
	}

	std::string Where(const std::string& file, int line)
	{
		return file + ":" + std::to_string(line);
	}

	// 구역마다 0부터 매긴 인덱스 칸에 넣는다. 인덱스는 뒤에만 덧붙지만 줄 순서를 믿지 않고 칸 값을 쓴다.
	template <typename T>
	bool StoreAt(std::vector<T>& table, int index, const T& value, const std::string& where)
	{
		if (index < 0 || index > 4096)
		{
			Warn(where, "인덱스가 이상하다: " + std::to_string(index));
			return false;
		}
		if (static_cast<int>(table.size()) <= index)
		{
			table.resize(static_cast<size_t>(index) + 1);
		}
		table[static_cast<size_t>(index)] = value;
		return true;
	}

	// 재질 이름 → 팔레트 칸(MODEL_LOADER.md §5의 표 — [tint] 구역은 사람이 읽는 표라 읽지 않는다)
	TintSlot SlotOfMaterial(const std::string& name)
	{
		if (name == "Skin")       { return TintSlot::Skin; }
		if (name == "Hair")       { return TintSlot::Hair; }
		if (name == "Cloth_Main") { return TintSlot::ClothMain; }
		if (name == "Cloth_Sub")  { return TintSlot::ClothSub; }
		if (name == "Roof")       { return TintSlot::Roof; }
		if (name == "Fur")        { return TintSlot::Fur; }
		if (name == "FurSub")     { return TintSlot::FurSub; }
		return TintSlot::None;
	}

	PaletteKind PaletteOfName(const std::string& name)
	{
		if (name == "skin")  { return PaletteKind::Skin; }
		if (name == "hair")  { return PaletteKind::Hair; }
		if (name == "cloth") { return PaletteKind::Cloth; }
		if (name == "roof")  { return PaletteKind::Roof; }
		if (name == "fur")   { return PaletteKind::Fur; }
		return PaletteKind::None;
	}

	// 칸 좌표로 늘 같은 하나를 고른다
	unsigned int TileHash(int x, int y)
	{
		unsigned int h = static_cast<unsigned int>(x) * 0x8DA6B343u ^ static_cast<unsigned int>(y) * 0xD8163841u;
		h ^= h >> 13;
		h *= 0x85EBCA6Bu;
		h ^= h >> 16;
		return h;
	}
}

// ═══ Rig ══════════════════════════════════════════════════════════

int Rig::FindBone(const std::string& boneName) const
{
	for (size_t i = 0; i < bones.size(); ++i)
	{
		if (bones[i].name == boneName)
		{
			return static_cast<int>(i);
		}
	}
	return -1;
}

int Rig::FindClip(const std::string& clipName) const
{
	for (size_t i = 0; i < clips.size(); ++i)
	{
		if (clips[i].name == clipName)
		{
			return static_cast<int>(i);
		}
	}
	return -1;
}

const PartBinding* Rig::FindPart(const std::string& meshName) const
{
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].mesh == meshName)
		{
			return &parts[i];
		}
	}
	return nullptr;
}

void Rig::BindPose(std::vector<BoneKey>& out) const
{
	out.resize(bones.size());
	for (size_t b = 0; b < bones.size(); ++b)
	{
		const int parent = bones[b].parent;
		out[b].q = Quat::Identity();
		out[b].t = (parent >= 0) ? bones[b].joint - bones[static_cast<size_t>(parent)].joint : bones[b].joint;
	}
}

// ═══ 읽기 ═════════════════════════════════════════════════════════

bool ModelLibrary::Load(const std::string& root)
{
	*this = ModelLibrary();
	g_Warnings = 0;

	if (!LoadMaterials(Join(root, "materials.mtl")))
	{
		Warn(root, "materials.mtl을 읽지 못했다");
	}
	if (!LoadParts(Join(root, "parts.txt")))
	{
		Warn(root, "parts.txt를 읽지 못했다 — 모델을 읽지 않는다");
		return false;
	}

	// [mesh] 구역에 적힌 파일을 한 번씩 읽는다(몹은 파일 하나에 메시 여럿)
	std::unordered_set<std::string> files;
	for (const DeclaredMesh& declared : m_Declared)
	{
		if (files.insert(declared.file).second)
		{
			LoadObj(root, declared.file);
		}
	}

	// 메시를 다 읽은 뒤에 찾는 표를 만든다. 벡터가 더 자라지 않으니 포인터가 그대로 유지된다.
	m_MeshIndex.clear();
	for (size_t i = 0; i < m_Meshes.size(); ++i)
	{
		if (!m_MeshIndex.insert(std::make_pair(m_Meshes[i].name, static_cast<int>(i))).second)
		{
			Warn(m_Meshes[i].file, "같은 이름의 메시가 또 있다: " + m_Meshes[i].name);
		}
	}

	for (size_t i = 0; i < m_Bell.size(); ++i)
	{
		m_Bell[i].mesh = MeshOrWarn(m_BellNames[i]);
	}

	// 뼈대 — [rig] 구역의 파일. 다 읽은 뒤에는 m_Rigs가 자라지 않으니 몹이 포인터를 들고 있어도 된다.
	m_Rigs.reserve(m_RigFiles.size());
	for (const auto& entry : m_RigFiles)
	{
		LoadRig(root, entry.first, entry.second);
	}

	for (MobInfo& mob : m_Mobs)
	{
		for (const auto& entry : m_RigFiles)
		{
			if (entry.second == mob.animPath)
			{
				mob.rig = FindRig(entry.first);
			}
		}
		if (mob.rig == nullptr)
		{
			Warn("parts.txt [mob]", mob.key + "의 뼈대(" + mob.animPath + ")를 찾지 못했다");
		}
	}

	LoadLooks(Join(root, "npc_looks.txt"));

	std::cout << "모델: 메시 " << m_Meshes.size() << "개(삼각형 " << TotalTriangles() << ")"
	          << "  재질 " << m_Materials.size()
	          << "  뼈대 " << m_Rigs.size()
	          << "  NPC " << m_Looks.size()
	          << "  몹 " << m_Mobs.size();
	if (g_Warnings > 0)
	{
		std::cout << "  — 경고 " << g_Warnings << "개";
	}
	std::cout << "\n";

	return !m_Meshes.empty();
}

//
// materials.mtl — newmtl · '# tint <팔레트>' · Kd · Ke 뿐이다.
// 여기서만 '#' 줄이 뜻을 가진다(newmtl 바로 다음 줄의 tint).
//
bool ModelLibrary::LoadMaterials(const std::string& path)
{
	std::vector<std::string> lines;
	if (!ReadLines(path, lines))
	{
		return false;
	}

	ModelMaterial* current = nullptr;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string line = Trim(lines[i]);
		if (line.empty())
		{
			continue;
		}

		if (line[0] == '#')
		{
			const std::vector<std::string> words = Tokens(line.substr(1));
			if (current != nullptr && words.size() >= 2 && words[0] == "tint")
			{
				current->palette = PaletteOfName(words[1]);
				if (current->palette == PaletteKind::None)
				{
					Warn(Where("materials.mtl", static_cast<int>(i) + 1), "모르는 팔레트: " + words[1]);
				}
			}
			continue;
		}

		const std::vector<std::string> words = Tokens(line);
		if (words[0] == "newmtl" && words.size() >= 2)
		{
			ModelMaterial material;
			material.name = words[1];
			m_Materials.push_back(material);
			current = &m_Materials.back();
			continue;
		}
		if (current == nullptr)
		{
			continue;
		}
		if ((words[0] == "Kd" || words[0] == "Ke") && words.size() >= 4)
		{
			float* target = (words[0] == "Kd") ? current->kd : current->ke;
			for (int k = 0; k < 3; ++k)
			{
				if (!ToFloat(words[static_cast<size_t>(k) + 1], target[k]))
				{
					Warn(Where("materials.mtl", static_cast<int>(i) + 1), "숫자가 아니다: " + line);
				}
			}
		}
	}

	for (size_t i = 0; i < m_Materials.size(); ++i)
	{
		ModelMaterial& material = m_Materials[i];
		material.slot = SlotOfMaterial(material.name);
		material.emissive = material.ke[0] > 0.0f || material.ke[1] > 0.0f || material.ke[2] > 0.0f;
		if ((material.palette != PaletteKind::None) != (material.slot != TintSlot::None))
		{
			Warn("materials.mtl", material.name + ": '# tint'와 갈아 끼우는 재질 표가 맞지 않는다");
		}
		m_MaterialIndex[material.name] = static_cast<int>(i);
	}
	return true;
}

bool ModelLibrary::LoadParts(const std::string& path)
{
	std::vector<std::string> lines;
	if (!ReadLines(path, lines))
	{
		return false;
	}

	std::string section;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string where = Where("parts.txt", static_cast<int>(i) + 1);
		std::string comment;
		const std::string content = Trim(StripComment(lines[i], &comment));
		if (content.empty())
		{
			continue;
		}
		if (content[0] == '[')
		{
			const size_t close = content.find(']');
			section = (close == std::string::npos) ? content.substr(1) : content.substr(1, close - 1);
			continue;
		}

		const std::vector<std::string> t = Tokens(content);
		int index = 0;
		const bool indexed = ToInt(t[0], index);
		auto need = [&](size_t count)
		{
			if (t.size() < count)
			{
				Warn(where, "[" + section + "] 칸이 모자라다: " + content);
				return false;
			}
			return true;
		};

		if (section == "gender")
		{
			if (indexed && need(3)) { StoreAt(m_GenderHeads, index, t[2], where); }
		}
		else if (section == "hair")
		{
			if (indexed && need(5))
			{
				HairInfo hair;
				hair.key = t[1];
				hair.longHair = (t[2] == "long");
				hair.bare = t[3];
				hair.underHat = t[4];
				StoreAt(m_Hair, index, hair, where);
			}
		}
		else if (section == "beard" || section == "back" || section == "prop")
		{
			if (indexed && need(3))
			{
				KeyedMesh entry;
				entry.key = t[1];
				entry.mesh = t[2];
				std::vector<KeyedMesh>& table = (section == "beard") ? m_Beard : (section == "back") ? m_Back : m_Props;
				StoreAt(table, index, entry, where);
			}
		}
		else if (section == "headwear")
		{
			if (indexed && need(5))
			{
				HeadwearInfo hat;
				hat.key = t[1];
				hat.mesh = t[2];
				hat.hidesHair = (t[3] == "1");
				hat.hidesBeard = (t[4] == "1");
				StoreAt(m_Headwear, index, hat, where);
			}
		}
		else if (section == "outfit")
		{
			if (indexed && need(6))
			{
				OutfitInfo outfit;
				outfit.key = t[1];
				outfit.torsoM = t[2];
				outfit.torsoF = t[3];
				outfit.arm = t[4];
				outfit.leg = t[5];
				StoreAt(m_Outfits, index, outfit, where);
			}
		}
		else if (section == "rig")
		{
			// 파일은 메시를 다 읽은 뒤에 읽는다(part 줄이 메시 이름을 가리키므로). 이름과 경로만 적어 둔다.
			if (need(2))
			{
				m_RigFiles.push_back(std::make_pair(t[0], t[1]));
			}
		}
		else if (section == "clip")
		{
			m_ClipNames.insert(m_ClipNames.end(), t.begin(), t.end());
		}
		else if (section == "mob")
		{
			if (indexed && need(7))
			{
				MobInfo mob;
				mob.index = index;
				mob.key = t[1];
				mob.predator = (t[2] == "predator");
				mob.objPath = t[3];
				mob.animPath = t[4];
				ToInt(t[5], mob.fur);
				ToInt(t[6], mob.furSub);
				mob.displayName = comment;
				m_Mobs.push_back(mob);
			}
		}
		else if (section.compare(0, 8, "palette.") == 0)
		{
			const PaletteKind kind = PaletteOfName(section.substr(8));
			if (kind == PaletteKind::None)
			{
				continue;   // 모르는 팔레트 — 나중에 늘어날 수 있다
			}
			if (indexed && need(5))
			{
				PaletteColor color;
				color.key = t[1];
				for (int k = 0; k < 3; ++k)
				{
					ToFloat(t[static_cast<size_t>(k) + 2], color.rgb[k]);
				}
				StoreAt(m_Palettes[static_cast<int>(kind)], index, color, where);
			}
		}
		else if (section == "house")
		{
			HouseEntry house;
			if (need(4) && ToInt(t[0], house.width) && ToInt(t[1], house.depth))
			{
				house.mesh = t[2];
				house.ruined = t[3];
				m_Houses.push_back(house);
			}
		}
		else if (section == "house.door")
		{
			if (need(2))
			{
				m_Door = t[0];
				m_DoorBroken = t[1];
			}
		}
		else if (section == "bell")
		{
			if (need(4))
			{
				BellPart part;
				part.mesh = nullptr;
				ToFloat(t[1], part.origin.x);
				ToFloat(t[2], part.origin.y);
				ToFloat(t[3], part.origin.z);
				m_Bell.push_back(part);
				m_BellNames.push_back(t[0]);
			}
		}
		else if (section == "wall")
		{
			if (need(2)) { m_Walls[t[0]] = t[1]; }
		}
		else if (section == "tree")
		{
			if (indexed && need(3))
			{
				TreeEntry tree;
				tree.key = t[1];
				tree.meshes.assign(t.begin() + 2, t.end());
				m_Trees[index] = tree;
			}
		}
		else if (section == "tile")
		{
			// 타일 6은 두 줄이다: Woods는 바닥, WoodsFill은 그 위에 세우는 숲 덩어리
			if (indexed && need(3))
			{
				if (t[1] == "WoodsFill")
				{
					m_WoodsFill.assign(t.begin() + 2, t.end());
				}
				else
				{
					m_Tiles[index] = t[2];
				}
			}
		}
		else if (section == "worldprop" || section == "decor")
		{
			if (indexed && need(3))
			{
				(section == "worldprop" ? m_WorldProps : m_Decor)[index] = t[2];
			}
		}
		else if (section == "item")
		{
			if (indexed && need(3)) { m_Items[t[1]] = t[2]; }   // 키 이름으로 찾는다(§5)
		}
		else if (section == "mesh")
		{
			DeclaredMesh declared;
			if (need(3) && ToInt(t[2], declared.triangles))
			{
				declared.name = t[0];
				declared.file = t[1];
				m_Declared.push_back(declared);
			}
		}
		// 모르는 구역([tint] 포함)은 건너뛴다
	}
	return true;
}

//
// OBJ — #, mtllib, vn, s, o, v, usemtl, f 뿐이다(§3).
// 정점 · 법선 번호는 파일 전체에서 이어진다. 그래서 파일 단위로 모으고, 메시마다 면을 풀어 정점을 복제한다.
//
bool ModelLibrary::LoadObj(const std::string& root, const std::string& file)
{
	std::vector<std::string> lines;
	if (!ReadLines(Join(root, file), lines))
	{
		Warn(file, "파일을 읽지 못했다");
		return false;
	}

	std::vector<Vec3> positions;
	std::vector<Vec3> normals;
	int material = -1;
	int objects = 0;
	ModelMesh* mesh = nullptr;

	// 파일 하나의 메시는 끝까지 읽은 뒤 한꺼번에 넣는다(읽는 동안 m_Meshes가 자라도 mesh가 흔들리지 않게)
	std::vector<ModelMesh> loaded;

	auto resolve = [&](int number, int count) -> int
	{
		// 1부터. 음수면 끝에서부터(형식상 나오지 않지만 받아 준다)
		return (number > 0) ? number - 1 : count + number;
	};

	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string content = Trim(StripComment(lines[i]));
		if (content.empty())
		{
			continue;
		}
		const std::vector<std::string> t = Tokens(content);
		const std::string& head = t[0];

		if (head == "v" || head == "vn")
		{
			Vec3 value;
			if (t.size() < 4 || !ToFloat(t[1], value.x) || !ToFloat(t[2], value.y) || !ToFloat(t[3], value.z))
			{
				Warn(Where(file, static_cast<int>(i) + 1), "좌표가 이상하다: " + content);
			}
			(head == "v" ? positions : normals).push_back(value);
		}
		else if (head == "o")
		{
			loaded.push_back(ModelMesh());
			mesh = &loaded.back();
			mesh->name = (t.size() >= 2) ? t[1] : file;
			mesh->file = file;
			material = -1;
			++objects;
		}
		else if (head == "usemtl")
		{
			material = (t.size() >= 2) ? FindMaterial(t[1]) : -1;
			if (material < 0)
			{
				Warn(Where(file, static_cast<int>(i) + 1), "모르는 재질: " + (t.size() >= 2 ? t[1] : std::string()));
				material = 0;
			}
		}
		else if (head == "f")
		{
			if (mesh == nullptr)
			{
				// o 없이 면부터 나오면 파일 이름으로 메시 하나를 연다
				loaded.push_back(ModelMesh());
				mesh = &loaded.back();
				mesh->file = file;
				const size_t slash = file.find_last_of('/');
				const size_t dot = file.find_last_of('.');
				mesh->name = file.substr(slash == std::string::npos ? 0 : slash + 1,
				                         (dot == std::string::npos ? file.size() : dot) - (slash == std::string::npos ? 0 : slash + 1));
				++objects;
			}

			// 정점번호//법선번호. v/t/n, v도 받아 준다
			struct Corner { int v; int n; };
			std::vector<Corner> corners;
			bool broken = false;
			for (size_t k = 1; k < t.size(); ++k)
			{
				const std::string& token = t[k];
				const size_t first = token.find('/');
				const size_t last = token.rfind('/');
				Corner corner = { -1, -1 };
				int number = 0;
				if (!ToInt(token.substr(0, first), number))
				{
					broken = true;
					break;
				}
				corner.v = resolve(number, static_cast<int>(positions.size()));
				if (first != std::string::npos && last + 1 < token.size() && ToInt(token.substr(last + 1), number))
				{
					corner.n = resolve(number, static_cast<int>(normals.size()));
				}
				if (corner.v < 0 || corner.v >= static_cast<int>(positions.size())
				    || corner.n >= static_cast<int>(normals.size()))
				{
					broken = true;
					break;
				}
				corners.push_back(corner);
			}
			if (broken || corners.size() < 3)
			{
				Warn(Where(file, static_cast<int>(i) + 1), "면을 읽지 못했다: " + content);
				continue;
			}
			if (corners.size() > 3)
			{
				Warn(Where(file, static_cast<int>(i) + 1), "삼각형이 아니다 — 부채꼴로 나눈다");
			}

			const int useMaterial = (material < 0) ? 0 : material;
			for (size_t k = 1; k + 1 < corners.size(); ++k)
			{
				const Corner triangle[3] = { corners[0], corners[k], corners[k + 1] };

				// 법선 번호가 없으면 면 법선을 만든다(flat shading 그대로)
				Vec3 faceNormal(0.0f, 1.0f, 0.0f);
				if (triangle[0].n < 0 || triangle[1].n < 0 || triangle[2].n < 0)
				{
					const Vec3 a = positions[static_cast<size_t>(triangle[0].v)];
					const Vec3 b = positions[static_cast<size_t>(triangle[1].v)];
					const Vec3 c = positions[static_cast<size_t>(triangle[2].v)];
					const Vec3 u = b - a;
					const Vec3 w = c - a;
					Vec3 n(u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x);
					const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
					if (length > 1.0e-8f)
					{
						faceNormal = n * (1.0f / length);
					}
				}

				// 재질이 바뀌었으면 새 구간
				if (mesh->ranges.empty() || mesh->ranges.back().material != useMaterial)
				{
					MeshRange range;
					range.material = useMaterial;
					range.firstTri = mesh->triangles;
					mesh->ranges.push_back(range);
				}
				++mesh->ranges.back().triCount;
				++mesh->triangles;

				for (int c = 0; c < 3; ++c)
				{
					const Vec3& p = positions[static_cast<size_t>(triangle[c].v)];
					const Vec3& n = (triangle[c].n >= 0) ? normals[static_cast<size_t>(triangle[c].n)] : faceNormal;
					const float vertex[6] = { p.x, p.y, p.z, n.x, n.y, n.z };
					mesh->vertices.insert(mesh->vertices.end(), vertex, vertex + 6);
				}
			}
		}
		// mtllib, s 는 무시한다(재질은 materials.mtl 하나)
	}

	m_ObjCounts[file] = objects;
	for (ModelMesh& entry : loaded)
	{
		m_Meshes.push_back(std::move(entry));
	}
	return true;
}

//
// .anim — rig, fps, bones, bone x N, parts, part x P, clips, (clip, (key, N줄) x K) x C. 줄 순서가 이렇다(§7).
//
bool ModelLibrary::LoadRig(const std::string& root, const std::string& name, const std::string& file)
{
	std::vector<std::string> lines;
	if (file.empty() || !ReadLines(Join(root, file), lines))
	{
		Warn(file.empty() ? name : file, "뼈대 파일을 읽지 못했다");
		return false;
	}

	Rig rig;
	rig.name = name;
	int declaredBones = -1;
	int declaredParts = -1;
	int declaredClips = -1;
	Clip* clip = nullptr;
	int declaredKeys = 0;

	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string where = Where(file, static_cast<int>(i) + 1);
		const std::string content = Trim(StripComment(lines[i]));
		if (content.empty())
		{
			continue;
		}
		const std::vector<std::string> t = Tokens(content);
		const std::string& head = t[0];

		if (head == "rig")
		{
			if (t.size() >= 2 && t[1] != name)
			{
				Warn(where, "뼈대 이름이 parts.txt와 다르다: " + t[1]);
			}
		}
		else if (head == "fps" && t.size() >= 2)
		{
			ToFloat(t[1], rig.fps);
		}
		else if (head == "bones" && t.size() >= 2)
		{
			ToInt(t[1], declaredBones);
		}
		else if (head == "bone" && t.size() >= 7)
		{
			Bone bone;
			int number = 0;
			ToInt(t[1], number);
			bone.name = t[2];
			ToInt(t[3], bone.parent);
			ToFloat(t[4], bone.joint.x);
			ToFloat(t[5], bone.joint.y);
			ToFloat(t[6], bone.joint.z);
			if (number != static_cast<int>(rig.bones.size()))
			{
				Warn(where, "뼈 번호가 순서대로가 아니다");
			}
			if (bone.parent >= static_cast<int>(rig.bones.size()))
			{
				Warn(where, "부모가 뒤에 나온다 — 정기구학이 틀린다");
				bone.parent = -1;
			}
			rig.bones.push_back(bone);
		}
		else if (head == "parts" && t.size() >= 2)
		{
			ToInt(t[1], declaredParts);
		}
		else if (head == "part" && t.size() >= 4)
		{
			PartBinding part;
			part.mesh = t[1];
			part.bone = rig.FindBone(t[2]);
			part.prop = (t[3] == "1");
			if (part.bone < 0)
			{
				Warn(where, "모르는 뼈: " + t[2]);
			}
			rig.parts.push_back(part);
		}
		else if (head == "clips" && t.size() >= 2)
		{
			ToInt(t[1], declaredClips);
		}
		else if (head == "clip" && t.size() >= 7)
		{
			Clip entry;
			entry.name = t[1];
			ToInt(t[2], declaredKeys);
			ToFloat(t[3], entry.duration);
			entry.loop = (t[4] == "1");
			ToFloat(t[5], entry.speed);
			ToFloat(t[6], entry.turnYawDegrees);
			entry.times.reserve(static_cast<size_t>(std::max(0, declaredKeys)));
			entry.keys.reserve(static_cast<size_t>(std::max(0, declaredKeys)) * rig.bones.size());
			rig.clips.push_back(entry);
			clip = &rig.clips.back();
		}
		else if (head == "key" && t.size() >= 2)
		{
			if (clip == nullptr)
			{
				Warn(where, "clip 줄보다 key가 먼저 나왔다");
				continue;
			}
			float time = 0.0f;
			ToFloat(t[1], time);
			clip->times.push_back(time);

			// 다음 줄부터 뼈 순서대로 N줄: qx qy qz qw tx ty tz
			size_t read = 0;
			while (read < rig.bones.size() && i + 1 < lines.size())
			{
				++i;
				const std::string row = Trim(StripComment(lines[i]));
				if (row.empty())
				{
					continue;
				}
				const std::vector<std::string> v = Tokens(row);
				BoneKey key;
				float numbers[7] = { 0, 0, 0, 1, 0, 0, 0 };
				bool good = v.size() >= 7;
				for (size_t k = 0; good && k < 7; ++k)
				{
					good = ToFloat(v[k], numbers[k]);
				}
				if (!good)
				{
					Warn(Where(file, static_cast<int>(i) + 1), "키 줄이 이상하다: " + row);
				}
				key.q = Quat(numbers[0], numbers[1], numbers[2], numbers[3]);
				key.t = Vec3(numbers[4], numbers[5], numbers[6]);
				clip->keys.push_back(key);
				++read;
			}
		}
	}

	if (declaredBones != static_cast<int>(rig.bones.size()))
	{
		Warn(file, "bones " + std::to_string(declaredBones) + "인데 bone 줄이 " + std::to_string(rig.bones.size()) + "개");
	}
	if (declaredParts != static_cast<int>(rig.parts.size()))
	{
		Warn(file, "parts " + std::to_string(declaredParts) + "인데 part 줄이 " + std::to_string(rig.parts.size()) + "개");
	}
	if (declaredClips != static_cast<int>(rig.clips.size()))
	{
		Warn(file, "clips " + std::to_string(declaredClips) + "인데 clip이 " + std::to_string(rig.clips.size()) + "개");
	}
	for (const Clip& entry : rig.clips)
	{
		if (entry.keys.size() != entry.times.size() * rig.bones.size() || entry.times.empty())
		{
			Warn(file, entry.name + ": 키 블록이 모자라다");
		}
	}

	m_RigIndex[name] = static_cast<int>(m_Rigs.size());
	m_Rigs.push_back(rig);
	return true;
}

//
// npc_looks.txt — 사람이 고친다. '#' 뒤를 먼저 자르고 토큰 0~13, 나머지는 이름(공백 하나로 잇는다).
//
bool ModelLibrary::LoadLooks(const std::string& path)
{
	std::vector<std::string> lines;
	if (!ReadLines(path, lines))
	{
		Warn(path, "파일을 읽지 못했다");
		return false;
	}

	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string content = Trim(StripComment(lines[i]));
		if (content.empty())
		{
			continue;
		}
		const std::vector<std::string> t = Tokens(content);
		const std::string where = Where("npc_looks.txt", static_cast<int>(i) + 1);
		if (t.size() < 15)
		{
			Warn(where, "칸이 모자라다(열다섯 칸 이상이어야 한다): " + content);
			continue;
		}

		NpcLook look;
		look.key = t[0];
		int* const fields[12] = { &look.gender, &look.hair, &look.beard, &look.headwear, &look.outfit, &look.back,
		                          &look.propR, &look.propL, &look.skin, &look.hairColor, &look.clothMain, &look.clothSub };
		bool good = true;
		for (int k = 0; k < 12; ++k)
		{
			if (!ToInt(t[static_cast<size_t>(k) + 1], *fields[k]))
			{
				Warn(where, look.key + "의 " + std::to_string(k + 1) + "번째 칸이 정수가 아니다: " + t[static_cast<size_t>(k) + 1]);
				*fields[k] = (k == 0 || k == 4 || k >= 8) ? 0 : -1;
				good = false;
			}
		}
		if (!ToFloat(t[13], look.scale) || look.scale <= 0.0f)
		{
			Warn(where, look.key + "의 scale이 이상하다: " + t[13]);
			look.scale = 1.0f;
			good = false;
		}
		for (size_t k = 14; k < t.size(); ++k)
		{
			look.name += (k > 14 ? " " : "") + t[k];
		}
		(void)good;

		CheckLook(look, static_cast<int>(i) + 1);

		if (!m_LookIndex.insert(std::make_pair(look.key, static_cast<int>(m_Looks.size()))).second)
		{
			Warn(where, "같은 key가 또 있다: " + look.key + " — 뒤의 줄은 쓰지 않는다");
			continue;
		}
		m_Looks.push_back(look);
	}
	return true;
}

// 범위 밖 인덱스는 경고하고 "없음"(필수 칸은 0)으로 둔다
void ModelLibrary::CheckLook(NpcLook& look, int line) const
{
	const std::string where = Where("npc_looks.txt", line) + " " + look.key;
	auto check = [&](int& value, int size, bool optional, const char* field)
	{
		const int lowest = optional ? -1 : 0;
		if (value < lowest || value >= size)
		{
			Warn(where, std::string(field) + " " + std::to_string(value) + "은(는) 범위 밖이다(0~"
			     + std::to_string(size - 1) + (optional ? ", -1 = 없음" : "") + ")");
			value = optional ? -1 : 0;
		}
	};
	check(look.gender, static_cast<int>(m_GenderHeads.size()), false, "gender");
	check(look.hair, static_cast<int>(m_Hair.size()), true, "hair");
	check(look.beard, static_cast<int>(m_Beard.size()), true, "beard");
	check(look.headwear, static_cast<int>(m_Headwear.size()), true, "headwear");
	check(look.outfit, static_cast<int>(m_Outfits.size()), false, "outfit");
	check(look.back, static_cast<int>(m_Back.size()), true, "back");
	check(look.propR, static_cast<int>(m_Props.size()), true, "propR");
	check(look.propL, static_cast<int>(m_Props.size()), true, "propL");
	check(look.skin, PaletteSize(PaletteKind::Skin), false, "skin");
	check(look.hairColor, PaletteSize(PaletteKind::Hair), false, "hairColor");
	check(look.clothMain, PaletteSize(PaletteKind::Cloth), false, "clothMain");
	check(look.clothSub, PaletteSize(PaletteKind::Cloth), false, "clothSub");
}

// ═══ 찾기 ═════════════════════════════════════════════════════════

const ModelMesh* ModelLibrary::FindMesh(const std::string& name) const
{
	auto found = m_MeshIndex.find(name);
	return (found == m_MeshIndex.end()) ? nullptr : &m_Meshes[static_cast<size_t>(found->second)];
}

const ModelMesh* ModelLibrary::MeshOrWarn(const std::string& name) const
{
	const ModelMesh* mesh = FindMesh(name);
	if (mesh == nullptr && !name.empty())
	{
		Warn("모델", "메시가 없다: " + name);
	}
	return mesh;
}

const Rig* ModelLibrary::FindRig(const std::string& name) const
{
	auto found = m_RigIndex.find(name);
	return (found == m_RigIndex.end()) ? nullptr : &m_Rigs[static_cast<size_t>(found->second)];
}

const NpcLook* ModelLibrary::FindLook(const std::string& key) const
{
	auto found = m_LookIndex.find(key);
	return (found == m_LookIndex.end()) ? nullptr : &m_Looks[static_cast<size_t>(found->second)];
}

const MobInfo* ModelLibrary::FindMob(const std::string& key) const
{
	for (const MobInfo& mob : m_Mobs)
	{
		if (mob.key == key)
		{
			return &mob;
		}
	}
	return nullptr;
}

int ModelLibrary::FindMaterial(const std::string& name) const
{
	auto found = m_MaterialIndex.find(name);
	return (found == m_MaterialIndex.end()) ? -1 : found->second;
}

int ModelLibrary::TotalTriangles() const
{
	int total = 0;
	for (const ModelMesh& mesh : m_Meshes)
	{
		total += mesh.triangles;
	}
	return total;
}

const PaletteColor* ModelLibrary::Palette(PaletteKind kind, int index) const
{
	if (kind == PaletteKind::None || index < 0)
	{
		return nullptr;
	}
	const std::vector<PaletteColor>& palette = m_Palettes[static_cast<int>(kind)];
	return (index < static_cast<int>(palette.size())) ? &palette[static_cast<size_t>(index)] : nullptr;
}

int ModelLibrary::PaletteSize(PaletteKind kind) const
{
	return (kind == PaletteKind::None) ? 0 : static_cast<int>(m_Palettes[static_cast<int>(kind)].size());
}

int ModelLibrary::FindPaletteKey(PaletteKind kind, const std::string& key) const
{
	for (int i = 0; i < PaletteSize(kind); ++i)
	{
		if (m_Palettes[static_cast<int>(kind)][static_cast<size_t>(i)].key == key)
		{
			return i;
		}
	}
	return -1;
}

// ═══ 조립 (§9) ════════════════════════════════════════════════════
//
// 생성기의 look_parts()와 똑같은 순서 · 규칙이다. 붙는 뼈는 규칙으로 정한다
// (Human.anim의 part 표와 같다 — Validate가 맞춰 본다).
//
bool ModelLibrary::AssembleNpc(const NpcLook& look, std::vector<DrawPart>& out) const
{
	out.clear();
	const Rig* rig = HumanRig();
	if (rig == nullptr)
	{
		return false;
	}

	auto add = [&](const std::string& mesh, const char* bone, bool prop)
	{
		DrawPart part;
		part.mesh = MeshOrWarn(mesh);
		part.bone = rig->FindBone(bone);
		part.prop = prop;
		if (part.mesh != nullptr && part.bone >= 0)
		{
			out.push_back(part);
		}
	};

	const HeadwearInfo* hat = (look.headwear >= 0 && look.headwear < static_cast<int>(m_Headwear.size()))
		? &m_Headwear[static_cast<size_t>(look.headwear)] : nullptr;

	// 1. 머리
	if (look.gender >= 0 && look.gender < static_cast<int>(m_GenderHeads.size()))
	{
		add(m_GenderHeads[static_cast<size_t>(look.gender)], "Head", false);
	}
	// 2. 머리카락 — 모자가 가리면 그리지 않고, 모자가 있으면 모자 아래 판
	if (look.hair >= 0 && look.hair < static_cast<int>(m_Hair.size()) && (hat == nullptr || !hat->hidesHair))
	{
		const HairInfo& hair = m_Hair[static_cast<size_t>(look.hair)];
		add(hat != nullptr ? hair.underHat : hair.bare, "Head", false);
	}
	// 3. 수염
	if (look.beard >= 0 && look.beard < static_cast<int>(m_Beard.size()) && (hat == nullptr || !hat->hidesBeard))
	{
		add(m_Beard[static_cast<size_t>(look.beard)].mesh, "Head", false);
	}
	// 4. 머리에 쓰는 것
	if (hat != nullptr)
	{
		add(hat->mesh, "Head", false);
	}
	// 5. 몸통 · 팔 · 다리
	if (look.outfit >= 0 && look.outfit < static_cast<int>(m_Outfits.size()))
	{
		const OutfitInfo& outfit = m_Outfits[static_cast<size_t>(look.outfit)];
		add(look.gender == 0 ? outfit.torsoM : outfit.torsoF, "Spine", false);
		const char* const sides[2] = { "R", "L" };
		for (int s = 0; s < 2; ++s)
		{
			const std::string side = sides[s];
			add("Chr_Arm_" + outfit.arm + "_Upper_" + side, ("UpperArm." + side).c_str(), false);
			add("Chr_Arm_" + outfit.arm + "_Lower_" + side, ("LowerArm." + side).c_str(), false);
			add("Chr_Leg_" + outfit.leg + "_Upper_" + side, ("UpperLeg." + side).c_str(), false);
			add("Chr_Leg_" + outfit.leg + "_Lower_" + side, ("LowerLeg." + side).c_str(), false);
			add("Chr_Leg_" + outfit.leg + "_Foot_" + side, ("Foot." + side).c_str(), false);
		}
	}
	// 6. 등
	if (look.back >= 0 && look.back < static_cast<int>(m_Back.size()))
	{
		add(m_Back[static_cast<size_t>(look.back)].mesh, "Spine", false);
	}
	// 7. 손에 드는 것 — 왼손이면 Hand.L에(part 표에는 Hand.R로 적혀 있다)
	if (look.propR >= 0 && look.propR < static_cast<int>(m_Props.size()))
	{
		add(m_Props[static_cast<size_t>(look.propR)].mesh, "Hand.R", true);
	}
	if (look.propL >= 0 && look.propL < static_cast<int>(m_Props.size()))
	{
		add(m_Props[static_cast<size_t>(look.propL)].mesh, "Hand.L", true);
	}
	return !out.empty();
}

bool ModelLibrary::AssembleMob(const MobInfo& mob, std::vector<DrawPart>& out) const
{
	out.clear();
	if (mob.rig == nullptr)
	{
		return false;
	}
	for (const PartBinding& binding : mob.rig->parts)
	{
		DrawPart part;
		part.mesh = MeshOrWarn(binding.mesh);
		part.bone = binding.bone;
		part.prop = binding.prop;
		if (part.mesh != nullptr && part.bone >= 0)
		{
			out.push_back(part);
		}
	}
	return !out.empty();
}

// ═══ 색 (§8.8) ════════════════════════════════════════════════════

ColorChoice NpcLook::Colors() const
{
	ColorChoice choice;
	choice.skin = skin;
	choice.hairColor = hairColor;
	choice.clothMain = clothMain;
	choice.clothSub = clothSub;
	return choice;
}

ColorChoice ModelLibrary::MobColors(const MobInfo& mob, bool darkened) const
{
	ColorChoice choice;
	choice.fur = mob.fur;
	choice.furSub = mob.furSub;
	if (darkened)
	{
		// 인덱스를 박지 않고 키로 찾는다(§12)
		const int shade = FindPaletteKey(PaletteKind::Fur, "Shade");
		const int shadeSub = FindPaletteKey(PaletteKind::Fur, "ShadeSub");
		if (shade >= 0) { choice.fur = shade; }
		if (shadeSub >= 0) { choice.furSub = shadeSub; }
		choice.eyeGlow = true;
		for (int k = 0; k < 3; ++k)
		{
			choice.eyeRgb[k] = Art::kEyeRed[k];
		}
	}
	return choice;
}

void ModelLibrary::ResolveColor(int material, const ColorChoice& choice, float outRgb[3], float outEmissive[3]) const
{
	if (material < 0 || material >= static_cast<int>(m_Materials.size()))
	{
		outRgb[0] = outRgb[1] = outRgb[2] = 1.0f;
		outEmissive[0] = outEmissive[1] = outEmissive[2] = 0.0f;
		return;
	}
	const ModelMaterial& m = m_Materials[static_cast<size_t>(material)];
	for (int k = 0; k < 3; ++k)
	{
		outRgb[k] = m.kd[k];
		outEmissive[k] = m.ke[k];
	}

	// 갈아 끼우는 재질
	int pick = -1;
	switch (m.slot)
	{
	case TintSlot::Skin:      pick = choice.skin; break;
	case TintSlot::Hair:      pick = choice.hairColor; break;
	case TintSlot::ClothMain: pick = choice.clothMain; break;
	case TintSlot::ClothSub:  pick = choice.clothSub; break;
	case TintSlot::Roof:      pick = choice.roof; break;
	case TintSlot::Fur:       pick = choice.fur; break;
	case TintSlot::FurSub:    pick = choice.furSub; break;
	default: break;
	}
	if (m.slot == TintSlot::ClothMain && choice.clothMainOverride)
	{
		for (int k = 0; k < 3; ++k)
		{
			outRgb[k] = choice.clothMainRgb[k];
		}
	}
	else if (const PaletteColor* color = Palette(m.palette, pick))
	{
		for (int k = 0; k < 3; ++k)
		{
			outRgb[k] = color->rgb[k];
		}
	}

	// 창은 되찾은 마을에서만 빛난다
	if (m.name == "Window" && !choice.windowsLit)
	{
		outEmissive[0] = outEmissive[1] = outEmissive[2] = 0.0f;
	}
	// 몬스터 · 어둠에 물든 짐승의 눈
	if (m.name == "Eye" && choice.eyeGlow)
	{
		for (int k = 0; k < 3; ++k)
		{
			outRgb[k] = choice.eyeRgb[k];
			outEmissive[k] = choice.eyeRgb[k] * choice.eyeIntensity;
		}
	}

	// 굳은 사람 · 침식은 색이다 — 2D FigureLook과 같은 규칙
	if (choice.darkness > 0.0f)
	{
		const float d = std::min(1.0f, choice.darkness);
		for (int k = 0; k < 3; ++k)
		{
			outRgb[k] = outRgb[k] + (Art::kFrozen[k] - outRgb[k]) * d;
		}
	}
}

// ═══ 환경 ═════════════════════════════════════════════════════════

const ModelMesh* ModelLibrary::HouseMesh(int width, int depth, bool ruined) const
{
	for (const HouseEntry& house : m_Houses)
	{
		if (house.width == width && house.depth == depth)
		{
			return MeshOrWarn(ruined ? house.ruined : house.mesh);
		}
	}
	return nullptr;
}

const ModelMesh* ModelLibrary::DoorMesh(bool broken) const
{
	return MeshOrWarn(broken ? m_DoorBroken : m_Door);
}

Vec3 ModelLibrary::DoorOffset(int width, int depth, int door)
{
	return Vec3(static_cast<float>(door) * (static_cast<float>(width) * 0.5f - 0.55f),
	            0.0f,
	            static_cast<float>(depth) * 0.5f - 0.1f);
}

const ModelMesh* ModelLibrary::WallMesh(const std::string& kind) const
{
	auto found = m_Walls.find(kind);
	return (found == m_Walls.end()) ? nullptr : MeshOrWarn(found->second);
}

const ModelMesh* ModelLibrary::PickByHash(const std::vector<std::string>& meshes, int tileX, int tileY) const
{
	if (meshes.empty())
	{
		return nullptr;
	}
	return MeshOrWarn(meshes[TileHash(tileX, tileY) % meshes.size()]);
}

const ModelMesh* ModelLibrary::TreeMesh(int kind, int tileX, int tileY) const
{
	auto found = m_Trees.find(kind);
	return (found == m_Trees.end()) ? nullptr : PickByHash(found->second.meshes, tileX, tileY);
}

const ModelMesh* ModelLibrary::TileMesh(int tile) const
{
	auto found = m_Tiles.find(tile);
	return (found == m_Tiles.end()) ? nullptr : MeshOrWarn(found->second);
}

const ModelMesh* ModelLibrary::WoodsFillMesh(int tileX, int tileY) const
{
	return PickByHash(m_WoodsFill, tileX, tileY);
}

const ModelMesh* ModelLibrary::WorldPropMesh(int kind) const
{
	auto found = m_WorldProps.find(kind);
	return (found == m_WorldProps.end()) ? nullptr : MeshOrWarn(found->second);
}

const ModelMesh* ModelLibrary::DecorMesh(int decor) const
{
	auto found = m_Decor.find(decor);
	return (found == m_Decor.end()) ? nullptr : MeshOrWarn(found->second);
}

const ModelMesh* ModelLibrary::ItemMesh(const std::string& key) const
{
	auto found = m_Items.find(key);
	return (found == m_Items.end()) ? nullptr : MeshOrWarn(found->second);
}

// ═══ 검사 ═════════════════════════════════════════════════════════
//
// 파일 스스로의 선언과 맞는지만 본다(개수를 코드에 박지 않는다 — 모델은 계속 늘어난다).
// docs/MODEL_LOADER.md §11의 고정 기대값은 그 문서의 체크리스트로 따로 맞춰 본다.
//
int ModelLibrary::Validate() const
{
	int problems = 0;
	auto fail = [&](const std::string& what)
	{
		++problems;
		std::cout << "[모델 검사] " << what << "\n";
	};

	// 메시 — [mesh] 구역의 선언과 삼각형 수
	int declaredTriangles = 0;
	for (const DeclaredMesh& declared : m_Declared)
	{
		declaredTriangles += declared.triangles;
		const ModelMesh* mesh = FindMesh(declared.name);
		if (mesh == nullptr)
		{
			fail("메시가 없다: " + declared.name + " (" + declared.file + ")");
		}
		else if (mesh->triangles != declared.triangles)
		{
			fail(declared.name + " 삼각형 " + std::to_string(mesh->triangles) + " — 선언은 " + std::to_string(declared.triangles));
		}
	}
	if (static_cast<int>(m_Declared.size()) != static_cast<int>(m_Meshes.size()))
	{
		fail("메시 " + std::to_string(m_Meshes.size()) + "개 — [mesh] 선언은 " + std::to_string(m_Declared.size()) + "개");
	}
	if (declaredTriangles != TotalTriangles())
	{
		fail("삼각형 합 " + std::to_string(TotalTriangles()) + " — 선언은 " + std::to_string(declaredTriangles));
	}

	// 몹 — OBJ의 o 수와 .anim의 parts 수
	for (const MobInfo& mob : m_Mobs)
	{
		auto objects = m_ObjCounts.find(mob.objPath);
		const int count = (objects == m_ObjCounts.end()) ? 0 : objects->second;
		if (mob.rig == nullptr || count != static_cast<int>(mob.rig->parts.size()))
		{
			fail(mob.key + ": " + mob.objPath + "의 메시 " + std::to_string(count) + "개 — 뼈대의 파트는 "
			     + std::to_string(mob.rig != nullptr ? mob.rig->parts.size() : 0) + "개");
		}
	}

	// 뼈대 · 클립
	for (const Rig& rig : m_Rigs)
	{
		for (const PartBinding& part : rig.parts)
		{
			if (FindMesh(part.mesh) == nullptr)
			{
				fail(rig.name + ": part의 메시가 없다: " + part.mesh);
			}
		}
		for (const std::string& name : m_ClipNames)
		{
			if (rig.FindClip(name) < 0)
			{
				fail(rig.name + ": 클립이 없다: " + name);
			}
		}

		const size_t bones = rig.bones.size();
		for (const Clip& clip : rig.clips)
		{
			const size_t keyCount = clip.times.size();
			if (keyCount == 0 || clip.keys.size() != keyCount * bones)
			{
				fail(rig.name + "." + clip.name + ": 키가 모자라다");
				continue;
			}
			for (size_t k = 1; k < keyCount; ++k)
			{
				if (clip.times[k] <= clip.times[k - 1])
				{
					fail(rig.name + "." + clip.name + ": 키 시각이 늘지 않는다");
					break;
				}
			}
			if (std::fabs(clip.times[0]) > 1.0e-4f || std::fabs(clip.times[keyCount - 1] - clip.duration) > 1.0e-3f)
			{
				fail(rig.name + "." + clip.name + ": 키가 0에서 시작해 길이에서 끝나지 않는다");
			}
			for (const BoneKey& key : clip.keys)
			{
				if (std::fabs(key.q.Length() - 1.0f) > 1.0e-3f)
				{
					fail(rig.name + "." + clip.name + ": 쿼터니언 길이가 1이 아니다");
					break;
				}
			}
			if (clip.loop)
			{
				for (size_t b = 0; b < bones; ++b)
				{
					const BoneKey& first = clip.keys[b];
					const BoneKey& last = clip.keys[(keyCount - 1) * bones + b];
					const float dq = std::fabs(Dot(first.q, last.q)) - 1.0f;
					const Vec3 dt = first.t - last.t;
					if (std::fabs(dq) > 1.0e-4f || std::fabs(dt.x) + std::fabs(dt.y) + std::fabs(dt.z) > 1.0e-3f)
					{
						fail(rig.name + "." + clip.name + ": 반복 클립의 처음과 끝이 다르다(뼈 " + rig.bones[b].name + ")");
						break;
					}
				}
			}
		}
	}

	// 재질 — 갈아 끼우는 재질은 팔레트가 있어야 한다
	for (const ModelMaterial& material : m_Materials)
	{
		if (material.slot != TintSlot::None && PaletteSize(material.palette) == 0)
		{
			fail(material.name + ": 팔레트가 비어 있다");
		}
	}

	// NPC — 모두 조립되고, 규칙으로 정한 뼈가 Human.anim의 part 표와 같다
	const Rig* human = HumanRig();
	std::vector<DrawPart> parts;
	for (const NpcLook& look : m_Looks)
	{
		if (!AssembleNpc(look, parts))
		{
			fail(look.key + ": 조립하지 못했다");
			continue;
		}
		for (const DrawPart& part : parts)
		{
			const PartBinding* binding = (human != nullptr) ? human->FindPart(part.mesh->name) : nullptr;
			if (binding == nullptr)
			{
				fail(look.key + ": " + part.mesh->name + "이(가) Human.anim의 part 표에 없다");
			}
			else if (!part.prop && binding->bone != part.bone)
			{
				fail(look.key + ": " + part.mesh->name + "의 뼈가 part 표와 다르다");
			}
			else if (part.prop != binding->prop)
			{
				fail(look.key + ": " + part.mesh->name + "의 손에 드는가가 part 표와 다르다");
			}
		}
	}
	for (const MobInfo& mob : m_Mobs)
	{
		if (!AssembleMob(mob, parts))
		{
			fail(mob.key + ": 조립하지 못했다");
		}
	}

	std::cout << "[모델 검사] " << (problems == 0 ? std::string("이상 없음") : "어긋난 것 " + std::to_string(problems) + "개") << "\n";
	return problems;
}

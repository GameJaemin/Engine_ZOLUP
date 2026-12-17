#include "HakkoResources.h"

#include "Asset.h"
#include "Core/Log.h"
#include "Core/Math/Vector3.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Texture/BakedEnvironment.h"
#include "Texture/Texture2D.h"
#include "Texture/TextureCube.h"
#include "Texture/TexturePixelData.h"
#include "UI/GlyphCache.h"

#include "DataHub.h"
#include "DataHub_Interface.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
	// Hakko에 등록할 에셋 리소스 이름이다. 경로 대신 에셋 객체의 실행 중 번호를 써서, 파일 없이 만든 에셋도 등록할 수 있다.
	// 같은 파일은 AssetManager가 같은 객체로 돌려주므로 번호가 같으면 같은 리소스다.
	std::string MakeHakkoAssetName(std::string_view kind, const Asset& asset)
	{
		return std::format("Asset.{}.{}", kind, asset.GetInstanceID());
	}

	// Hakko의 텍스처와 메시 이름은 wchar_t 문자열이다. 위 이름은 ASCII 글자만 쓰므로 글자마다 그대로 넓힌다.
	std::wstring ToWideName(const std::string& name)
	{
		return std::wstring(name.begin(), name.end());
	}

	// StaticMesh 실행 중 번호별 Hakko 등록 이름이다. 번호는 다시 쓰이지 않고 이름은 번호로만 정해지므로 지우지 않는다.
	// ID는 여기 저장하지 않는다. 메시 해제로 다른 메시의 ID가 옮겨질 수 있어, ID를 보관하는 쪽은 meshIdVersion으로 맞는지 가린다.
	std::unordered_map<std::uint64_t, std::wstring> staticMeshNames;

	// 해제를 요청했지만 Hakko가 아직 처리하지 않은 메시 이름이다. 처리되면 이름표에서 빠져 GetMeshId가 0이 된다.
	std::vector<std::wstring> pendingMeshReleases;
	// 해제 요청한 메시가 실제로 사라진 것을 볼 때마다 오른다. UpdateMeshIdVersion이 돌려준다.
	std::uint64_t meshIdVersion = 0;

	const std::wstring& GetStaticMeshName(const StaticMesh& mesh)
	{
		const std::uint64_t instanceID = mesh.GetInstanceID();
		const auto found = staticMeshNames.find(instanceID);
		if (found != staticMeshNames.end()) { return found->second; }

		// 처음 보는 메시만 이름을 만든다. 다 만든 뒤 넣어, 만드는 중 예외가 나도 빈 이름이 남지 않게 한다.
		std::wstring name = ToWideName(MakeHakkoAssetName("StaticMesh", mesh));
		const auto [entry, isInserted] = staticMeshNames.emplace(instanceID, std::move(name));
		return entry->second;
	}

	/**
	 * 픽셀 데이터를 읽기 전용 Hakko 텍스처로 옮긴다. textureType은 2D(면 1개) 또는 큐브(면 6개)이고 면 수와 맞아야 한다.
	 * 성공하면 outTexture에 업로드용 복사본을 담는다. 실패하면 오류를 기록하고 false를 반환하며 outTexture는 바꾸지 않는다.
	 */
	bool MakeHakkoTexture(const TexturePixelData& data, Hakko::DataHub::TextureType textureType, Hakko::DataHub::Texture& outTexture)
	{
		if (!data.IsValid())
		{
			Log::Write(LogLevel::Error, "RenderScene", "Invalid texture pixel data");
			return false;
		}

		const bool is2D = textureType == Hakko::DataHub::TextureType_2D && data.faceCount == 1;
		const bool isCube = textureType == Hakko::DataHub::TextureType_Cube && data.faceCount == 6;
		if (!is2D && !isCube)
		{
			Log::Write(LogLevel::Error, "RenderScene", "Texture face count does not match its texture type");
			return false;
		}

		Hakko::DataHub::Texture renderTexture{};
		switch (data.format)
		{
		case TextureFormat::RGBA8UNorm:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::RGBA8_UNorm;
			break;
		case TextureFormat::RGBA8SRGB:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::RGBA8_SRGB;
			break;
		case TextureFormat::RGBA16Float:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::RGBA16_Float;
			break;
		case TextureFormat::RGBA32Float:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::RGBA32_Float;
			break;
		case TextureFormat::BC7UNorm:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::BC7_UNorm;
			break;
		case TextureFormat::BC7SRGB:
			renderTexture.data.format = Hakko::DataHub::TextureReadFormat::BC7_SRGB;
			break;
		default:
			Log::Write(LogLevel::Error, "RenderScene", "Unsupported texture format");
			return false;
		}

		renderTexture.data.textureType = textureType;
		renderTexture.data.width = data.width;
		renderTexture.data.height = data.height;
		renderTexture.data.depth = 1;
		renderTexture.data.mipLevels = data.mipLevels;
		renderTexture.data.arraySize = data.faceCount;
		renderTexture.usage = Hakko::DataHub::TextureUsage_ReadOnly;

		// Hakko는 면마다 밉 0부터 차례로 받는다. TexturePixelData의 배치와 같은 순서라 위치만 옮겨 적는다.
		// 블록 압축 형식의 rowPitch는 블록 한 행의 바이트 수이며 D3D12_SUBRESOURCE_DATA의 RowPitch와 같은 뜻이다.
		// 행 바이트 수는 IsValid가 uint32 범위를 보장하고, 한 장의 바이트 수는 Hakko 한계를 여기서 확인한다.
		constexpr std::size_t maxPitch = (std::numeric_limits<std::uint32_t>::max)();
		renderTexture.subresources.reserve(static_cast<std::size_t>(data.faceCount) * data.mipLevels);
		for (std::uint32_t face = 0; face < data.faceCount; ++face)
		{
			for (std::uint32_t mip = 0; mip < data.mipLevels; ++mip)
			{
				TextureSubresourceLayout layout;
				if (!data.GetSubresourceLayout(face, mip, layout))
				{
					Log::Write(LogLevel::Error, "RenderScene", "Failed to compute texture subresource layout");
					return false;
				}
				if (layout.size > maxPitch)
				{
					Log::Write(LogLevel::Error, "RenderScene", "Texture slice pitch exceeds the Hakko limit");
					return false;
				}
				renderTexture.subresources.push_back({
					.offset = layout.offset,
					.rowPitch = layout.rowPitch,
					.slicePitch = static_cast<std::uint32_t>(layout.size)
				});
			}
		}

		// 공유 CPU 에셋의 픽셀은 유지하고 업로드용 복사본을 만든다.
		renderTexture.rawData = data.pixels;

		outTexture = std::move(renderTexture);
		return true;
	}

	/**
	 * 에셋의 픽셀 데이터를 "Asset.<kind>.<번호>" 이름의 Hakko 텍스처로 등록하고 ID를 출력한다. 이미 등록돼 있으면 그 ID를 재사용한다.
	 * 실패하면 오류를 기록하고 false를 반환하며 outTextureID는 0이다. 성공은 GPU 업로드 완료를 뜻하지 않는다.
	 */
	bool RegisterAssetTexture(std::string_view kind, const Asset& asset, const TexturePixelData& pixelData,
		Hakko::DataHub::TextureType textureType, Hakko::DataHub::TexID& outTextureID)
	{
		outTextureID = 0;

		const std::string hakkoName = MakeHakkoAssetName(kind, asset);
		const std::wstring name = ToWideName(hakkoName);

		const Hakko::DataHub::TexID existingTextureID = Hakko::DataHub::GetTexId(name);
		if (existingTextureID != 0)
		{
			outTextureID = existingTextureID;
			return true;
		}

		Hakko::DataHub::Texture renderTexture{};
		if (!MakeHakkoTexture(pixelData, textureType, renderTexture)) { return false; }

		const Hakko::DataHub::TexID textureID = Hakko::DataHub::CreateTexture(name.c_str(), std::move(renderTexture));
		if (textureID == 0)
		{
			// 파일 없이 만든 텍스처는 경로가 비어 있어 이름과 경로를 함께 남긴다.
			Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to register texture {} ('{}')", hakkoName, asset.GetPath()));
			return false;
		}

		// 다른 자원 요청 비트를 유지하면서 이번 프레임의 업로드를 요청한다.
		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);

		outTextureID = textureID;
		return true;
	}
}

Hakko::DataHub::VertexSkinned HakkoResources::MakeSkinnedVertex(const StaticMesh& mesh, std::size_t index)
{
	const MeshVertex& vertex = mesh.vertices[index];

	// 스킨 정점은 일반 정점을 상속하므로 공통 칸을 채운 뒤 뼈 칸을 채운다. 일반 정점이 필요하면 공통 칸만 잘라 쓴다.
	Hakko::DataHub::VertexSkinned renderVertex{};
	renderVertex.Pos = { vertex.position.x, vertex.position.y, vertex.position.z };
	renderVertex.UV = { vertex.uv.x, vertex.uv.y };
	renderVertex.Normal = { vertex.normal.x, vertex.normal.y, vertex.normal.z };
	renderVertex.Tangent = { vertex.tangent.x, vertex.tangent.y, vertex.tangent.z };
	// 엔진 정점에는 색상이 없으므로 흰색으로 채운다.
	renderVertex.Color = { 1.0f, 1.0f, 1.0f, 1.0f };

	if (mesh.skinWeights.empty()) { return renderVertex; }

	for (std::size_t c = 0; c < 4; ++c)
	{
		renderVertex.BoneIdx[c] = mesh.skinWeights[index].joints[c];
		renderVertex.BoneWeight[c] = mesh.skinWeights[index].weights[c];
	}
	return renderVertex;
}

Hakko::DataHub::MeshID HakkoResources::PrepareStaticMesh(const StaticMesh& mesh)
{
	const std::wstring& name = GetStaticMeshName(mesh);
	if (const Hakko::DataHub::MeshID existing = Hakko::DataHub::GetMeshId(name); existing != 0) { return existing; }

	// 스킨 메시는 정점마다 뼈 번호와 가중치를 더한 스킨 정점으로 등록한다. skinWeights는 vertices와 같은 개수와 순서다.
	const bool isSkinned = !mesh.skinWeights.empty();

	Hakko::DataHub::Mesh renderMesh{};
	renderMesh.vertexType = isSkinned ? Hakko::DataHub::VertexType_Skinned : Hakko::DataHub::VertexType_Static;
	if (isSkinned) { renderMesh.verticesSkinned.reserve(mesh.vertices.size()); }
	else { renderMesh.verticesStatic.reserve(mesh.vertices.size()); }

	for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
	{
		const Hakko::DataHub::VertexSkinned skinnedVertex = MakeSkinnedVertex(mesh, i);
		if (isSkinned) { renderMesh.verticesSkinned.push_back(skinnedVertex); }
		else { renderMesh.verticesStatic.push_back(skinnedVertex); }
	}

	// Hakko의 인덱스 타입이 std::uint32_t로 전환된 것을 전제로 한다.
	renderMesh.indices = mesh.indices;

	// 섹션 번호가 렌더러의 서브메시 번호다. 인덱스가 정점 전체 기준 번호라 baseVertex는 0이다.
	// 섹션이 하나뿐인 메시도 같은 방식으로 넣는다(비워 두면 렌더러가 전체를 서브메시 0으로 본다).
	renderMesh.subMeshes.reserve(mesh.GetSectionCount());
	for (std::size_t sectionIndex = 0; sectionIndex < mesh.GetSectionCount(); ++sectionIndex)
	{
		const StaticMeshSection section = mesh.GetSection(sectionIndex);
		renderMesh.subMeshes.push_back({ section.firstIndex, section.indexCount, 0 });
	}

	const Hakko::DataHub::MeshID meshId = Hakko::DataHub::CreateMesh(name.c_str(), std::move(renderMesh));

	if (meshId == 0)
	{
		Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to register static mesh {} ('{}')", MakeHakkoAssetName("StaticMesh", mesh), mesh.GetPath()));

		return 0;
	}

	Hakko::DataHub::RTB_UpdateResources upload{};
	upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
	Hakko::DataHub::SendRTB(upload);

	return meshId;
}

bool HakkoResources::ReleaseMesh(std::wstring_view name)
{
	if (!Hakko::DataHub::ReleaseMesh(name)) { return false; }
	pendingMeshReleases.emplace_back(name);
	return true;
}

std::uint64_t HakkoResources::UpdateMeshIdVersion()
{
	const auto released = std::ranges::remove_if(pendingMeshReleases, [](const std::wstring& name) { return Hakko::DataHub::GetMeshId(name) == 0; });
	if (!released.empty())
	{
		pendingMeshReleases.erase(released.begin(), released.end());
		++meshIdVersion;
	}
	return meshIdVersion;
}

namespace
{
	// 텍스처 조합의 정체다. 칸마다 넣은 Texture2D의 실행 중 번호이고, 0이면 그 칸은 기본 텍스처다.
	// slot3Kind는 칸 3 텍스처의 뜻('E' 발광, 'M' 털 마스크)이다. 칸 3이 비어도 뜻마다 기본 텍스처가 달라 항상 넣는다.
	struct TexturePropKey
	{
		std::uint64_t baseColor = 0;
		std::uint64_t normal = 0;
		std::uint64_t orm = 0;
		std::uint64_t slot3 = 0;
		char slot3Kind = 0;

		bool operator==(const TexturePropKey&) const = default;
	};

	// seed에 value의 해시를 섞는다. 계산식은 boost::hash_combine과 같고, 상수는 비트를 고르게 퍼뜨리려는 고정값이다.
	template <typename T>
	void HashCombine(std::size_t& seed, const T& value)
	{
		seed ^= std::hash<T>{}(value) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
	}

	struct TexturePropKeyHash
	{
		std::size_t operator()(const TexturePropKey& key) const noexcept
		{
			std::size_t seed = 0;
			HashCombine(seed, key.baseColor);
			HashCombine(seed, key.normal);
			HashCombine(seed, key.orm);
			HashCombine(seed, key.slot3);
			HashCombine(seed, key.slot3Kind);
			return seed;
		}
	};

	// 이미 등록한 조합의 ID다. 엔진은 에셋 텍스처와 조합을 Hakko에서 해제하지 않고 Hakko도 한 번만 초기화하므로 계속 유효하다.
	// 조합을 해제하면 Hakko가 다른 조합의 ID를 옮기므로, 에셋 텍스처나 조합을 해제하는 코드를 추가하면 이 표를 함께 비워야 한다.
	std::unordered_map<TexturePropKey, Hakko::DataHub::TexPropID, TexturePropKeyHash> preparedTextureProps;

	std::uint64_t GetTextureInstanceID(const Texture2D* texture)
	{
		return texture != nullptr ? texture->GetInstanceID() : 0;
	}

	/**
	 * PrepareTextureProp와 PrepareFurTextureProp의 공통 본문이다. 칸 3에는 slot3Texture를 넣고, 없으면 발광은 흰색(세기는 emissionScale로 조절), 털 마스크는 검정 기본값을 넣는다.
	 * slot3Kind는 칸 3 텍스처의 뜻('E' 또는 'M')이다. 같은 텍스처라도 칸 3의 뜻이 다르면 다른 조합이 된다.
	 */
	bool PrepareTexturePropWithSlot3(const Material* material, const Texture2D* slot3Texture, char slot3Kind, Hakko::DataHub::TexPropID& outTexturePropID)
	{
		outTexturePropID = 0;

		// 재질 미지정은 오류용 조합 0을 사용한다.
		if (material == nullptr) { return true; }

		// 같은 칸 구성이면 처음 준비한 ID를 그대로 쓴다. 키는 재질의 현재 값으로 만들므로 재질을 다시 읽거나 리임포트하면 새 키가 된다.
		const MaterialParameters& parameters = material->parameters;
		const TexturePropKey key{
			GetTextureInstanceID(parameters.baseColorTexture.get()),
			GetTextureInstanceID(parameters.normalTexture.get()),
			GetTextureInstanceID(parameters.ormTexture.get()),
			GetTextureInstanceID(slot3Texture),
			slot3Kind };
		if (const auto found = preparedTextureProps.find(key); found != preparedTextureProps.end())
		{
			outTexturePropID = found->second;
			return true;
		}

		// 색상 텍스처가 없으면 흰색을 곱해 재질의 기본 색상 계수를 그대로 적용한다.
		Hakko::DataHub::TexID baseColorTextureID = RESERVED_TEX_NONE_DIFFUSE_ID;
		std::string name = "__DEFAULT_BASE_COLOR";
		if (material->parameters.baseColorTexture != nullptr)
		{
			const Texture2D& texture = *material->parameters.baseColorTexture;
			if (!HakkoResources::PrepareTexture2D(texture, baseColorTextureID)) { return false; }
			name = MakeHakkoAssetName("Texture", texture);
		}

		// 노멀 텍스처가 없으면 평평한 기본 노멀을 쓰고 조합 이름도 색 텍스처 조각만 쓴다.
		// 있으면 이름에 노멀 조각을 더해, 색이 같고 노멀만 다른 재질이 같은 조합을 쓰지 않게 한다.
		Hakko::DataHub::TexID normalTextureID = RESERVED_TEX_NONE_NORMAL_ID;
		if (material->parameters.normalTexture != nullptr)
		{
			const Texture2D& normalTexture = *material->parameters.normalTexture;
			if (!HakkoResources::PrepareTexture2D(normalTexture, normalTextureID)) { return false; }
			name += "|N=" + MakeHakkoAssetName("Texture", normalTexture);
		}

		// ORM 텍스처가 없으면 흰색(모두 1)을 써서 차폐 없이 거칠기와 금속성 계수를 그대로 적용한다.
		// 있으면 이름에 ORM 조각을 더해, 색과 노멀이 같고 ORM만 다른 재질이 같은 조합을 쓰지 않게 한다.
		// 같은 텍스처가 여러 칸에 쓰일 수 있어 N=, O=, E=(발광), M=(털 마스크) 표시로 자리를 구분한다.
		Hakko::DataHub::TexID ormTextureID = RESERVED_TEX_NONE_DIFFUSE_ID;
		if (material->parameters.ormTexture != nullptr)
		{
			const Texture2D& ormTexture = *material->parameters.ormTexture;
			if (!HakkoResources::PrepareTexture2D(ormTexture, ormTextureID)) { return false; }
			name += "|O=" + MakeHakkoAssetName("Texture", ormTexture);
		}

		// 칸 3이 비었을 때 발광은 흰색을 넣어 emissionScale(재질의 emissiveStrength)만으로 밝기를 정하고, 털 마스크는 기존 검정을 유지한다.
		// 기본 텍스처가 뜻마다 다르므로 비었을 때도 이름에 칸 3 조각을 붙여, 텍스처가 같은 털 재질과 일반 재질이 조합을 나눠 쓰지 않게 한다.
		const bool isEmission = slot3Kind == 'E';
		Hakko::DataHub::TexID slot3TextureID = isEmission ? RESERVED_TEX_NONE_DIFFUSE_ID : RESERVED_TEX_NONE_EMISSION_ID;
		const char slot3Tag[] = { '|', slot3Kind, '=', '\0' };
		if (slot3Texture != nullptr)
		{
			if (!HakkoResources::PrepareTexture2D(*slot3Texture, slot3TextureID)) { return false; }
			name += slot3Tag + MakeHakkoAssetName("Texture", *slot3Texture);
		}
		else
		{
			name += std::string(slot3Tag) + (isEmission ? "None_Diffuse" : "None_Emission");
		}

		const Hakko::DataHub::TexPropID existingTexturePropID = Hakko::DataHub::GetTexPropId(name);
		if (existingTexturePropID != 0)
		{
			preparedTextureProps.emplace(key, existingTexturePropID);
			outTexturePropID = existingTexturePropID;
			return true;
		}

		Hakko::DataHub::TextureProp prop{};
		prop.texId[0] = baseColorTextureID;
		prop.texId[1] = normalTextureID;
		prop.texId[2] = ormTextureID;
		prop.texId[3] = slot3TextureID;

		const Hakko::DataHub::TexPropID texturePropID = Hakko::DataHub::CreateTexProp(name.c_str(), prop);
		if (texturePropID == 0)
		{
			Log::Write(LogLevel::Error, "RenderScene", "Failed to register texture combination: " + name);
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Prop;
		Hakko::DataHub::SendRTB(upload);

		preparedTextureProps.emplace(key, texturePropID);
		outTexturePropID = texturePropID;

		return true;
	}
}

bool HakkoResources::PrepareTextureProp(const Material* material, Hakko::DataHub::TexPropID& outTexturePropID)
{
	return PrepareTexturePropWithSlot3(material, material != nullptr ? material->parameters.emissiveTexture.get() : nullptr, 'E', outTexturePropID);
}

bool HakkoResources::PrepareFurTextureProp(const Material* material, Hakko::DataHub::TexPropID& outTexturePropID)
{
	return PrepareTexturePropWithSlot3(material, material != nullptr ? material->parameters.furMaskTexture.get() : nullptr, 'M', outTexturePropID);
}

bool HakkoResources::PrepareParticleTextureProp(const Texture2D* texture, Hakko::DataHub::TexPropID& outTexturePropID)
{
	outTexturePropID = 0;
	if (texture == nullptr) { return true; }

	Hakko::DataHub::TexID textureID = 0;
	if (!PrepareTexture2D(*texture, textureID)) { return false; }

	// 재질 조합은 다른 칸에 기본 텍스처를 넣으므로, 같은 텍스처라도 이름을 나눠 다른 조합으로 둔다.
	const std::string name = "Particle|" + MakeHakkoAssetName("Texture", *texture);
	const Hakko::DataHub::TexPropID existingTexturePropID = Hakko::DataHub::GetTexPropId(name);
	if (existingTexturePropID != 0)
	{
		outTexturePropID = existingTexturePropID;
		return true;
	}

	// 파티클 셰이더는 0번 칸만 읽는다.
	Hakko::DataHub::TextureProp prop{};
	prop.texId[0] = textureID;

	const Hakko::DataHub::TexPropID texturePropID = Hakko::DataHub::CreateTexProp(name.c_str(), prop);
	if (texturePropID == 0)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Failed to register particle texture combination: " + name);
		return false;
	}

	Hakko::DataHub::RTB_UpdateResources upload{};
	upload.command = Hakko::DataHub::RTBCMD_Upload_Prop;
	Hakko::DataHub::SendRTB(upload);

	outTexturePropID = texturePropID;
	return true;
}

bool HakkoResources::PrepareTexture2D(const Texture2D& texture, Hakko::DataHub::TexID& outTextureID)
{
	// 같은 파일도 형식이 다르면 서로 다른 Texture2D 객체라 번호만으로 구분된다.
	return RegisterAssetTexture("Texture", texture, texture.GetPixelData(), Hakko::DataHub::TextureType_2D, outTextureID);
}

bool HakkoResources::PrepareTextureCube(const TextureCube& cube, Hakko::DataHub::TexID& outTextureID)
{
	return RegisterAssetTexture("TextureCube", cube, cube.GetPixelData(), Hakko::DataHub::TextureType_Cube, outTextureID);
}

bool HakkoResources::PrepareBakedEnvironment(const BakedEnvironment& environment, Hakko::DataHub::TexID& outSpecularID, Hakko::DataHub::TexID& outDiffuseID)
{
	outSpecularID = 0;
	outDiffuseID = 0;

	// 한 에셋에서 두 텍스처가 나오므로 종류 이름으로 구분한다. 둘 다 성공해야 출력해 반쪽 IBL을 쓰지 않게 한다.
	// 먼저 등록한 반사 큐브는 확산 큐브가 실패해도 렌더러에 남고 다음 호출에서 이름으로 재사용된다.
	Hakko::DataHub::TexID specularID = 0;
	Hakko::DataHub::TexID diffuseID = 0;
	if (!RegisterAssetTexture("EnvironmentSpecular", environment, environment.GetSpecular(), Hakko::DataHub::TextureType_Cube, specularID)) { return false; }
	if (!RegisterAssetTexture("EnvironmentDiffuse", environment, environment.GetDiffuse(), Hakko::DataHub::TextureType_Cube, diffuseID)) { return false; }

	outSpecularID = specularID;
	outDiffuseID = diffuseID;
	return true;
}

bool HakkoResources::PrepareUniformEnvironment(const Vector3& color, std::uint8_t layer, Hakko::DataHub::TexID& outTextureID)
{
	outTextureID = 0;

	// 면 6개가 모두 같은 색인 1x1 큐브다. 모든 방향의 빛이 같으면 반사 필터링과 확산 적분 결과도 그 색이라 밉 하나로 충분하다.
	TexturePixelData pixelData;
	pixelData.format = TextureFormat::RGBA16Float;
	pixelData.width = 1;
	pixelData.height = 1;
	pixelData.faceCount = 6;
	const std::uint32_t bytesPerPixel = GetTextureFormatBytesPerPixel(pixelData.format);
	pixelData.pixels.resize(static_cast<std::size_t>(bytesPerPixel) * pixelData.faceCount);
	for (std::uint32_t face = 0; face < pixelData.faceCount; ++face)
	{
		WriteRGBA16FloatTexel(pixelData.pixels.data() + static_cast<std::size_t>(face) * bytesPerPixel, color.x, color.y, color.z);
	}

	Hakko::DataHub::Texture renderTexture{};
	if (!MakeHakkoTexture(pixelData, Hakko::DataHub::TextureType_Cube, renderTexture)) { return false; }
	// 색이 바뀔 때 새로 만들지 않고 내용만 덮어쓰도록 동적 텍스처로 둔다. 동적 텍스처는 ReadOnly와 밉 1단계만 받는다.
	renderTexture.isDynamic = true;

	// 레이어마다 다른 World가 다른 색을 쓸 수 있어 이름을 레이어로 나눈다.
	const std::wstring name = ToWideName(std::format("Engine.UniformEnvironment.{}", layer));

	Hakko::DataHub::TexID textureID = Hakko::DataHub::GetTexId(name);
	if (textureID == 0)
	{
		textureID = Hakko::DataHub::CreateTexture(name.c_str(), std::move(renderTexture));
		if (textureID == 0)
		{
			Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to register uniform environment texture for layer {}", layer));
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);
	}
	else
	{
		// 매 호출 48바이트를 덮어쓴다. 색이 바뀌었는지 기억하는 상태를 두지 않으려고 같은 색도 다시 보낸다.
		if (!Hakko::DataHub::UpdateDynamicTexture(name, std::move(renderTexture)))
		{
			Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to update uniform environment texture for layer {}", layer));
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources update{};
		update.command = Hakko::DataHub::RTBCMD_Update_Dynamic;
		Hakko::DataHub::SendRTB(update);
	}

	outTextureID = textureID;
	return true;
}

bool HakkoResources::PrepareSkyboxTexture(const std::array<const Texture2D*, 6>& faces, Hakko::DataHub::TexID& outTextureID)
{
	outTextureID = 0;

	const Texture2D* firstFace = faces.front();
	if (firstFace == nullptr)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Skybox is missing the +X face");
		return false;
	}

	const std::uint32_t size = firstFace->GetWidth();
	const TextureFormat format = firstFace->GetFormat();
	if (size == 0 ||
		(format != TextureFormat::RGBA8SRGB && format != TextureFormat::RGBA8UNorm))
	{
		Log::Write(LogLevel::Error, "RenderScene", "Invalid skybox size or format");
		return false;
	}

	for (std::size_t index = 0; index < faces.size(); ++index)
	{
		const Texture2D* face = faces[index];
		// 아래 계산은 면마다 RGBA8 한 장을 가정하므로 밉이 있는 면은 받지 않는다.
		if (face == nullptr ||
			face->GetWidth() != size || face->GetHeight() != size ||
			face->GetFormat() != format || face->GetMipLevels() != 1)
		{
			Log::Write(LogLevel::Error, "RenderScene", "Invalid skybox face at index " + std::to_string(index));
			return false;
		}
	}

	// 면 순서대로 번호를 이어 붙인다. 번호는 숫자뿐이라 경계를 따로 표시할 필요가 없다.
	// 형식은 면 텍스처 객체가 정하므로 이름에 넣지 않는다.
	std::string skyboxName = "Asset.Skybox";
	for (const Texture2D* face : faces)
	{
		skyboxName += "." + std::to_string(face->GetInstanceID());
	}
	const std::wstring name = ToWideName(skyboxName);

	const Hakko::DataHub::TexID existingID = Hakko::DataHub::GetTexId(name);
	if (existingID != 0)
	{
		outTextureID = existingID;
		return true;
	}

	// RGBA8의 한 줄과 한 면의 크기를 바이트 단위로 계산한다.
	constexpr std::uint32_t maxPitch = (std::numeric_limits<std::uint32_t>::max)();
	const std::uint64_t rowPitch = static_cast<std::uint64_t>(size) * 4;
	if (rowPitch > maxPitch)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Skybox row pitch exceeds the Hakko limit");
		return false;
	}

	const std::uint64_t slicePitch = rowPitch * size;
	if (slicePitch > maxPitch)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Skybox slice pitch exceeds the Hakko limit");
		return false;
	}

	const Hakko::DataHub::TextureReadFormat readFormat = format == TextureFormat::RGBA8SRGB ? Hakko::DataHub::TextureReadFormat::RGBA8_SRGB : Hakko::DataHub::TextureReadFormat::RGBA8_UNorm;

	Hakko::DataHub::Texture cube{};
	cube.data.format = readFormat;
	cube.data.textureType = Hakko::DataHub::TextureType_Cube;
	cube.data.width = size;
	cube.data.height = size;
	cube.data.arraySize = static_cast<std::uint32_t>(faces.size());
	cube.usage = Hakko::DataHub::TextureUsage_ReadOnly;

	if (slicePitch > cube.rawData.max_size() / faces.size())
	{
		Log::Write(LogLevel::Error, "RenderScene", "Skybox pixel data is too large");
		return false;
	}

	const std::uint32_t faceRowPitch = static_cast<std::uint32_t>(rowPitch);
	const std::uint32_t faceSlicePitch = static_cast<std::uint32_t>(slicePitch);
	cube.rawData.reserve(static_cast<std::size_t>(slicePitch) * faces.size());
	cube.subresources.reserve(faces.size());

	for (const Texture2D* face : faces)
	{
		// 현재 면의 픽셀을 붙이기 전의 바이트 수가 그 면의 시작 위치다.
		const std::size_t faceOffset = cube.rawData.size();
		const Hakko::DataHub::SubresourceData subresource{ .offset = faceOffset, .rowPitch = faceRowPitch, .slicePitch = faceSlicePitch };
		cube.subresources.push_back(subresource);

		const TexturePixelData& faceData = face->GetPixelData();
		TextureSubresourceLayout faceLayout;
		if (!faceData.GetSubresourceLayout(0, 0, faceLayout))
		{
			Log::Write(LogLevel::Error, "RenderScene", "Invalid skybox face pixel data");
			return false;
		}
		const auto faceBegin = faceData.pixels.begin() + static_cast<std::ptrdiff_t>(faceLayout.offset);
		cube.rawData.insert(cube.rawData.end(), faceBegin, faceBegin + static_cast<std::ptrdiff_t>(faceLayout.size));
	}

	const Hakko::DataHub::TexID textureID = Hakko::DataHub::CreateTexture(name.c_str(), std::move(cube));
	if (textureID == 0)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Failed to register skybox texture");
		return false;
	}

	Hakko::DataHub::RTB_UpdateResources upload{};
	upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
	Hakko::DataHub::SendRTB(upload);

	outTextureID = textureID;

	return true;
}

Hakko::DataHub::ShaderID HakkoResources::FindOrRegisterShader(const std::string& shaderPath, Hakko::DataHub::ShaderType shaderType)
{
	// 렌더러는 셰이더를 절대 경로 이름으로 등록하고 조회한다.
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(shaderPath, absolutePath))
	{
		Log::Write(LogLevel::Error, "HakkoResources", "Failed to resolve shader path: " + shaderPath);
		return 0;
	}

	// 셰이더 등록 후 그리기 설정 등록만 실패했던 경로는 셰이더를 다시 등록하지 않고 재사용한다.
	const std::wstring shaderName = absolutePath.wstring();
	Hakko::DataHub::ShaderID shaderID = Hakko::DataHub::GetShaderId(shaderName);
	if (shaderID == 0) { shaderID = Hakko::DataHub::RegisterShader(shaderName.c_str(), shaderType); }
	if (shaderID == 0) { Log::Write(LogLevel::Error, "HakkoResources", "Failed to register shader: " + shaderPath); }
	return shaderID;
}

Hakko::DataHub::ShaderID HakkoResources::FindShader(const std::string& shaderPath)
{
	// 매 프레임 조회에도 쓰므로 실패를 기록하지 않는다. 등록 실패는 FindOrRegisterShader가 이미 남겼다.
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(shaderPath, absolutePath)) { return 0; }
	return Hakko::DataHub::GetShaderId(absolutePath.wstring());
}

namespace
{
	// 언릿 뷰 모드의 픽셀 셰이더다. 불투명은 알파를 1로, 반투명은 재질 알파를 낸다.
	constexpr const char* UnlitOpaqueShaderPath = "Engine/Content/Shaders/Unlit/unlitOpaque_PS.hlsl";
	constexpr const char* UnlitTranslucentShaderPath = "Engine/Content/Shaders/Unlit/unlitTranslucent_PS.hlsl";

	/**
	 * 렌더러 기본 월드 VS와 shaderPath의 픽셀 셰이더로 drawPropName의 그리기 설정을 찾거나 만든다.
	 * 이미 있으면 그 ID를 출력한다. 실패하면 오류를 기록하고 false를 반환하며 출력값은 0이다.
	 */
	bool FindOrCreateWorldDrawProp(const std::string& drawPropName, const std::string& shaderPath, bool isBlended, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID)
	{
		outDrawPropID = 0;
		const Hakko::DataHub::DrawPropID existingDrawPropID = Hakko::DataHub::GetDrawPropId(drawPropName);
		if (existingDrawPropID != 0)
		{
			outDrawPropID = existingDrawPropID;
			return true;
		}

		const Hakko::DataHub::ShaderID pixelShaderID = HakkoResources::FindOrRegisterShader(shaderPath, Hakko::DataHub::ShaderType_PS);
		if (pixelShaderID == 0) { return false; }

		// 렌더러 기본 설정에서 픽셀 셰이더만 바꾼다.
		Hakko::DataHub::DrawProp prop{};
		prop.depthUsage = isBlended ? Hakko::DataHub::DrawProp_DepthUsage_Translucent : Hakko::DataHub::DrawProp_DepthUsage_Opaque;
		prop.cullType = Hakko::DataHub::DrawProp_CullType_Back;
		prop.blendType = isBlended ? Hakko::DataHub::DrawProp_BlendType_Alpha : Hakko::DataHub::DrawProp_BlendType_None;
		prop.fillType = Hakko::DataHub::DrawProp_FillType_Solid;
		prop.depthBias = Hakko::DataHub::DrawProp_DepthBias_None;
		prop.topology = Hakko::DataHub::DrawProp_Topology_TriangleList;
		prop.vertexType = isSkinned ? Hakko::DataHub::VertexType_Skinned : Hakko::DataHub::VertexType_Static;
		prop.VSId = RESERVED_SHADER_WORLD_VS_ID;
		prop.PSId = pixelShaderID;

		const Hakko::DataHub::DrawPropID drawPropID = Hakko::DataHub::CreateDrawProp(drawPropName.c_str(), prop);
		if (drawPropID == 0)
		{
			Log::Write(LogLevel::Error, "RenderScene", "Failed to register draw setting: " + shaderPath);
			return false;
		}

		// 셰이더(자원)와 그리기 설정(Prop)을 모두 이번 프레임에 올린다.
		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload;
		Hakko::DataHub::SendRTB(upload);

		outDrawPropID = drawPropID;
		return true;
	}
}

bool HakkoResources::PrepareMaterialDrawProp(const Material* material, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID)
{
	outDrawPropID = 0;

	const bool isBlended = material != nullptr && material->parameters.UsesAlphaBlend();
	if (material == nullptr || material->parameters.pixelShaderPath.empty())
	{
		if (isBlended) { outDrawPropID = isSkinned ? RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID : RESERVED_DRAWPROP_TRANSLUCENT_ID; }
		else { outDrawPropID = isSkinned ? RESERVED_DRAWPROP_OPAQUE_SKINNED_ID : RESERVED_DRAWPROP_OPAQUE_ID; }
		return true;
	}

	// 같은 셰이더라도 알파 처리와 정점 종류가 다르면 그리기 설정이 다르므로 이름에 함께 넣는다.
	const std::string& shaderPath = material->parameters.pixelShaderPath;
	const std::string drawPropName = std::format("__MATERIAL|{}|{}|{}", isBlended ? "Blend" : "Opaque", isSkinned ? "Skinned" : "Static", Paths::MakeAssetKey(shaderPath));
	return FindOrCreateWorldDrawProp(drawPropName, shaderPath, isBlended, isSkinned, outDrawPropID);
}

bool HakkoResources::PrepareUnlitDrawProp(bool isBlended, bool isSkinned, Hakko::DataHub::DrawPropID& outDrawPropID)
{
	const std::string drawPropName = std::format("__UNLIT|{}|{}", isBlended ? "Blend" : "Opaque", isSkinned ? "Skinned" : "Static");
	return FindOrCreateWorldDrawProp(drawPropName, isBlended ? UnlitTranslucentShaderPath : UnlitOpaqueShaderPath, isBlended, isSkinned, outDrawPropID);
}

bool HakkoResources::PrepareFontAtlasPage(const FontAtlasPage& page, bool pixelsChanged, Hakko::DataHub::TexID& outTextureID)
{
	outTextureID = 0;

	// GlyphCache는 하나뿐이라 장 번호만으로 이름이 겹치지 않는다.
	const std::wstring name = ToWideName(std::format("Engine.FontAtlas.{}", page.GetIndex()));
	Hakko::DataHub::TexID textureID = Hakko::DataHub::GetTexId(name);
	if (textureID != 0 && !pixelsChanged)
	{
		outTextureID = textureID;
		return true;
	}

	// RGB는 흰색, 알파가 글리프 모양인 선형 값이라 sRGB가 아닌 UNorm으로 읽는다.
	// 새 글리프가 더해질 때 내용만 덮어쓰도록 동적 텍스처로 둔다. 동적 텍스처는 ReadOnly와 밉 1단계만 받는다.
	Hakko::DataHub::Texture renderTexture{};
	renderTexture.data.format = Hakko::DataHub::TextureReadFormat::RGBA8_UNorm;
	renderTexture.data.textureType = Hakko::DataHub::TextureType_2D;
	renderTexture.data.width = page.GetWidth();
	renderTexture.data.height = page.GetHeight();
	renderTexture.data.depth = 1;
	renderTexture.data.mipLevels = 1;
	renderTexture.data.arraySize = 1;
	renderTexture.usage = Hakko::DataHub::TextureUsage_ReadOnly;
	renderTexture.isDynamic = true;
	const std::uint32_t rowPitch = page.GetWidth() * 4;
	renderTexture.subresources.push_back({ .offset = 0, .rowPitch = rowPitch, .slicePitch = rowPitch * page.GetHeight() });
	const std::span<const std::byte> pixels = page.GetPixels();
	renderTexture.rawData.assign(pixels.begin(), pixels.end());

	if (textureID == 0)
	{
		textureID = Hakko::DataHub::CreateTexture(name.c_str(), std::move(renderTexture));
		if (textureID == 0)
		{
			Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to register font atlas page {}", page.GetIndex()));
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources upload{};
		upload.command = Hakko::DataHub::RTBCMD_Upload_Resource;
		Hakko::DataHub::SendRTB(upload);
	}
	else
	{
		// 렌더러에 일부분만 덮어쓰는 함수가 없어 장 전체(1024 x 1024 x 4 = 4MB)를 보낸다. 새 글리프가 나온 프레임에만 생긴다.
		if (!Hakko::DataHub::UpdateDynamicTexture(name, std::move(renderTexture)))
		{
			Log::Write(LogLevel::Error, "RenderScene", std::format("Failed to update font atlas page {}", page.GetIndex()));
			return false;
		}

		Hakko::DataHub::RTB_UpdateResources update{};
		update.command = Hakko::DataHub::RTBCMD_Update_Dynamic;
		Hakko::DataHub::SendRTB(update);
	}

	outTextureID = textureID;
	return true;
}

bool HakkoResources::PreparePostProcessShader(const std::string& shaderPath, Hakko::DataHub::DrawPropID& outDrawPropID)
{
	outDrawPropID = 0;

	// 경로 키로 이름을 정해 같은 셰이더를 다시 요청하면 등록된 그리기 설정을 재사용한다.
	const std::string drawPropName = "__POST_PROCESS|" + Paths::MakeAssetKey(shaderPath);
	const Hakko::DataHub::DrawPropID existingDrawPropID = Hakko::DataHub::GetDrawPropId(drawPropName);
	if (existingDrawPropID != 0)
	{
		outDrawPropID = existingDrawPropID;
		return true;
	}

	const Hakko::DataHub::ShaderID pixelShaderID = FindOrRegisterShader(shaderPath, Hakko::DataHub::ShaderType_PS);
	if (pixelShaderID == 0) { return false; }

	// 렌더러 기본 후처리와 같은 설정이다. 화면 전체 삼각형으로 그리고 깊이와 블렌드는 쓰지 않는다.
	Hakko::DataHub::DrawProp prop{};
	prop.depthUsage = Hakko::DataHub::DrawProp_DepthUsage_Screen;
	prop.cullType = Hakko::DataHub::DrawProp_CullType_None;
	prop.blendType = Hakko::DataHub::DrawProp_BlendType_None;
	prop.vertexType = Hakko::DataHub::VertexType_Simple;
	prop.VSId = RESERVED_SHADER_PP_VS_ID;
	prop.PSId = pixelShaderID;

	const Hakko::DataHub::DrawPropID drawPropID = Hakko::DataHub::CreateDrawProp(drawPropName.c_str(), prop);
	if (drawPropID == 0)
	{
		Log::Write(LogLevel::Error, "RenderScene", "Failed to register post process draw setting: " + shaderPath);
		return false;
	}

	// 셰이더(자원)와 그리기 설정(Prop)을 모두 이번 프레임에 올린다.
	Hakko::DataHub::RTB_UpdateResources upload{};
	upload.command = Hakko::DataHub::RTBCMD_Upload;
	Hakko::DataHub::SendRTB(upload);

	outDrawPropID = drawPropID;
	return true;
}

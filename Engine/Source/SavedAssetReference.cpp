#include "SavedAssetReference.h"

#include "Animation/Sequence.h"
#include "AssetManager.h"
#include "Audio/AudioClip.h"
#include "Core/Log.h"
#include "Font.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Renderer/ParticleEffect.h"
#include "Texture/Sprite.h"
#include "Texture/TextureCube.h"
#include "UI/WidgetTree.h"

#include <array>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <utility>

namespace
{
	/** 저장한 경로(Texture2D는 색 공간까지)의 Missing 객체를 참조로 돌려준다. 같은 경로면 같은 객체다. */
	template <typename AssetType>
	AssetReference GetMissingAssetReference(AssetManager& assets, const SavedAssetReference& saved)
	{
		return AssetReference(assets.GetMissingAsset<AssetType>(saved.path, saved.textureColorSpace));
	}

	// 저장할 수 있는 에셋 타입 하나다. load는 저장한 경로로 AssetManager가 캐시한 같은 에셋을 얻어 참조로 돌려준다.
	// missing은 load가 실패했을 때 경로를 잃지 않도록 대신 쓸 Missing 객체를 돌려준다.
	struct SavedAssetType
	{
		std::type_index type;
		// 파일에 적는 이름이다. typeid의 이름은 컴파일러마다 달라 직접 정한다.
		std::string_view name;
		AssetReference (*load)(AssetManager& assets, const SavedAssetReference& saved);
		AssetReference (*missing)(AssetManager& assets, const SavedAssetReference& saved);
	};

	// type_index는 컴파일 시점 상수가 될 수 없어, 처음 부를 때 한 번 만드는 지역 정적 변수로 둔다.
	const std::array<SavedAssetType, 11>& GetSavedAssetTypes()
	{
		// Texture2D의 저장 이름은 클래스 이름을 Texture에서 바꾸기 전에 저장한 파일을 그대로 읽도록 "Texture"로 둔다.
		static const std::array<SavedAssetType, 11> types = { {
			{ typeid(StaticMesh), "StaticMesh", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadStaticMesh(saved.path)); }, &GetMissingAssetReference<StaticMesh> },
			{ typeid(Material), "Material", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadMaterial(saved.path)); }, &GetMissingAssetReference<Material> },
			{ typeid(Texture2D), "Texture", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadTexture2D(saved.path, *saved.textureColorSpace)); }, &GetMissingAssetReference<Texture2D> },
			{ typeid(TextureCube), "TextureCube", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadTextureCube(saved.path)); }, &GetMissingAssetReference<TextureCube> },
			{ typeid(Model), "Model", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadModel(saved.path)); }, &GetMissingAssetReference<Model> },
			{ typeid(AudioClip), "AudioClip", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadAudioClip(saved.path)); }, &GetMissingAssetReference<AudioClip> },
			{ typeid(ParticleEffect), "ParticleEffect", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadParticleEffect(saved.path)); }, &GetMissingAssetReference<ParticleEffect> },
			{ typeid(Font), "Font", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadFont(saved.path)); }, &GetMissingAssetReference<Font> },
			{ typeid(WidgetTree), "WidgetTree", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadWidgetTree(saved.path)); }, &GetMissingAssetReference<WidgetTree> },
			{ typeid(Sprite), "Sprite", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadSprite(saved.path)); }, &GetMissingAssetReference<Sprite> },
			{ typeid(Sequence), "Sequence", [](AssetManager& assets, const SavedAssetReference& saved) { return AssetReference(assets.LoadSequence(saved.path)); }, &GetMissingAssetReference<Sequence> },
		} };
		return types;
	}

	const SavedAssetType* FindSavedAssetType(std::type_index type)
	{
		for (const SavedAssetType& candidate : GetSavedAssetTypes())
		{
			if (candidate.type == type) { return &candidate; }
		}
		return nullptr;
	}

	const SavedAssetType* FindSavedAssetType(std::string_view name)
	{
		for (const SavedAssetType& candidate : GetSavedAssetTypes())
		{
			if (candidate.name == name) { return &candidate; }
		}
		return nullptr;
	}

	void LogFailure(std::string_view context, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "AssetReference", std::format("{}: {}", context, reason));
	}

	/** 에셋 경로의 파일 부분을 디스크 표기로 바꾸고 하위 이름은 그대로 둔다. 파일이 디스크에 없으면 nullopt를 반환한다. */
	std::optional<std::string> FindDiskAssetPath(std::string_view path)
	{
		const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
		if (!parts.has_value()) { return Paths::FindDiskPath(path); }

		const std::optional<std::string> filePath = Paths::FindDiskPath(parts->first);
		if (!filePath.has_value()) { return std::nullopt; }
		return Paths::MakeSubAssetPath(*filePath, parts->second);
	}
}

std::string_view GetSavedAssetTypeName(std::type_index type)
{
	const SavedAssetType* found = FindSavedAssetType(type);
	return found != nullptr ? found->name : std::string_view();
}

std::optional<SavedAssetReference> SaveAssetReference(const AssetReference& reference, AssetManager& assets, std::string_view context)
{
	const SavedAssetType* assetType = FindSavedAssetType(reference.GetType());
	if (assetType == nullptr)
	{
		LogFailure(context, std::format("asset type '{}' cannot be saved", reference.GetType().name()));
		return std::nullopt;
	}

	SavedAssetReference saved;
	saved.type = assetType->name;
	const std::shared_ptr<const Asset>& asset = reference.GetAsset();
	if (asset == nullptr) { return saved; }

	// 빈 경로는 코드에서 만든 에셋이라 파일에서 다시 만들 수 없다.
	// 빈 참조로 바꾸면 데이터가 조용히 사라지므로 저장 자체를 실패로 둔다.
	const std::string& path = asset->GetPath();
	if (path.empty())
	{
		LogFailure(context, std::format("{} '{}' has no path because it was not loaded from a file", assetType->name, asset->GetName()));
		return std::nullopt;
	}

	// Missing은 파일이 없어 디스크 표기를 조회할 수 없다. 이 경로를 다시 읽으면 진짜 에셋이 생기지 않는 한
	// 같은 Missing 객체가 나오므로(LoadAssetReference), 보관한 경로를 그대로 적어 참조를 잃지 않는다.
	if (asset->IsMissing())
	{
		saved.path = path;
		if (assetType->type == std::type_index(typeid(Texture2D)))
		{
			saved.textureColorSpace = static_cast<const Texture2D&>(*asset).GetColorSpace();
		}
		return saved;
	}

	// 에셋에 남은 경로는 처음 요청한 표기일 수 있어, 파일에는 디스크를 조회한 실제 표기를 기록한다(PathConvention).
	// 연 뒤에 파일이 지워졌으면 표기를 조회할 수 없다. 다시 읽으면 Missing이 되므로 Missing처럼 보관한 경로를 그대로 적는다.
	const std::optional<std::string> diskPath = FindDiskAssetPath(path);
	if (diskPath.has_value())
	{
		saved.path = *diskPath;
	}
	else
	{
		Log::Write(LogLevel::Warning, "AssetReference", std::format("{}: {} '{}' has no file on disk, keeping the path '{}'", context, assetType->name, asset->GetName(), path));
		saved.path = path;
	}

	if (assetType->type == std::type_index(typeid(Texture2D)))
	{
		// AssetReference 생성자가 보장하므로 type이 Texture2D면 asset도 Texture2D다.
		saved.textureColorSpace = static_cast<const Texture2D&>(*asset).GetColorSpace();
	}

	// 경로 모양으로 추측하지 않고, 저장한 정보로 실제로 다시 얻어 같은 객체인지 확인한다.
	// 경로만 같고 AssetManager가 만들지 않은 객체는 여기서 걸러진다.
	// 저장된 에셋은 이미 캐시에 있으므로 보통은 캐시 조회 비용만 든다.
	const AssetReference reloaded = assetType->load(assets, saved);
	if (reloaded.GetAsset() != asset)
	{
		LogFailure(context, std::format("{} '{}' cannot be loaded again as the same asset from '{}'", assetType->name, asset->GetName(), saved.path));
		return std::nullopt;
	}
	return saved;
}

std::optional<AssetReference> LoadAssetReference(const SavedAssetReference& saved, AssetManager& assets, std::string_view context)
{
	const SavedAssetType* assetType = FindSavedAssetType(saved.type);
	if (assetType == nullptr)
	{
		LogFailure(context, std::format("unknown asset type '{}'", saved.type));
		return std::nullopt;
	}

	if (saved.path.empty()) { return AssetReference(assetType->type); }

	if (assetType->type == std::type_index(typeid(Texture2D)) && !saved.textureColorSpace.has_value())
	{
		LogFailure(context, std::format("texture '{}' has no color space", saved.path));
		return std::nullopt;
	}

	// 진짜 읽기를 먼저 해서, 없던 파일이 다시 생기면 원래 에셋을 쓴다. 실패 이유는 각 Load 함수가 먼저 로그로 남긴다.
	AssetReference loaded = assetType->load(assets, saved);
	if (loaded.GetAsset() != nullptr) { return loaded; }

	// 읽지 못한 참조도 경로를 잃지 않게 내용 없는 Missing 객체로 대신한다. 맵이나 Prefab 전체를 실패시키지 않는다.
	AssetReference missing = assetType->missing(assets, saved);
	if (missing.GetAsset() == nullptr)
	{
		LogFailure(context, std::format("could not load {} '{}'", saved.type, saved.path));
		return std::nullopt;
	}
	return missing;
}

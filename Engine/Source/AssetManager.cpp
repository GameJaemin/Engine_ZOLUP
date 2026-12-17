#include "AssetManager.h"

#include "Animation/Sequence.h"
#include "Animation/SequenceFile.h"
#include "Audio/AudioClip.h"
#include "Audio/AudioClipLoader.h"
#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Font.h"
#include "GLTF/GLTFLoader.h"
#include "Image/HDRImageLoader.h"
#include "Image/Image.h"
#include "Image/ImageLoader.h"
#include "Mesh/Skin.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Renderer/Material.h"
#include "Renderer/MaterialFile.h"
#include "Renderer/ParticleEffect.h"
#include "Renderer/ParticleEffectFile.h"
#include "Texture/BakedEnvironment.h"
#include "Texture/BakedEnvironmentFile.h"
#include "Texture/EquirectToCube.h"
#include "Texture/ORMImageBuilder.h"
#include "Texture/Sprite.h"
#include "Texture/SpriteAtlas.h"
#include "Texture/Texture2D.h"
#include "Texture/TextureCube.h"
#include "UI/WidgetTree.h"
#include "UI/WidgetTreeFile.h"
#include "Texture/TexturePixelData.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

namespace
{
	/** 8비트 sRGB 값마다 선형 계수를 곱한 뒤 다시 sRGB로 저장할 바이트를 계산한다. */
	std::array<std::byte, 256> MakeEmissiveChannelTable(float factor)
	{
		std::array<std::byte, 256> table{};
		for (std::size_t index = 0; index < table.size(); ++index)
		{
			const double srgb = static_cast<double>(index) / 255.0;
			const double linear = srgb <= 0.04045 ? srgb / 12.92 : std::pow((srgb + 0.055) / 1.055, 2.4);
			const double scaled = linear * factor;
			const double encoded = scaled <= 0.0031308 ? scaled * 12.92 : 1.055 * std::pow(scaled, 1.0 / 2.4) - 0.055;
			table[index] = static_cast<std::byte>(std::lround(encoded * 255.0));
		}
		return table;
	}

	/** 모델 폴더 기준 UTF-8 uri를 modelDirectory와 합쳐 저장소 루트 기준 UTF-8 상대 경로로 바꾼다. */
	std::string MakeModelImagePath(const std::filesystem::path& modelDirectory, const std::string& uri)
	{
		const std::u8string uriUtf8(uri.begin(), uri.end());
		const std::filesystem::path imagePath = (modelDirectory / std::filesystem::path(uriUtf8)).lexically_normal();
		const std::u8string imagePathUtf8 = imagePath.generic_u8string();
		return std::string(imagePathUtf8.begin(), imagePathUtf8.end());
	}

	// 재질을 지정하지 않은 메시가 쓰는 기본 재질의 하위 이름이다. '#'로 시작해 파일의 재질 이름과 겹치지 않는다.
	constexpr std::string_view DefaultMaterialSubAssetName = "#default";

	/** assets에서 경로의 하위 이름이 subAssetName인 에셋을 찾는다. 없으면 nullptr를 반환한다. */
	template <typename T>
	std::shared_ptr<const T> FindSubAsset(const std::vector<std::shared_ptr<const T>>& assets, std::string_view subAssetName)
	{
		for (const std::shared_ptr<const T>& asset : assets)
		{
			const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(asset->GetPath());
			if (parts.has_value() && parts->second == subAssetName) { return asset; }
		}
		return nullptr;
	}

	// 저장소 루트 기준 경로를 정리한 절대 경로와 캐시 키다.
	struct ResolvedAssetPath
	{
		std::filesystem::path absolutePath;
		std::string cacheKey;
	};

	/** 저장소 루트 기준 UTF-8 경로를 정리한 절대 경로와 캐시 키로 바꾼다. 파일은 읽지 않는다. 루트 폴더를 찾지 못하면 nullopt를 반환한다. */
	std::optional<ResolvedAssetPath> ResolveAssetPath(std::string_view relativePath)
	{
		std::filesystem::path absolutePath;
		if (!Paths::GetAbsolutePath(relativePath, absolutePath)) { return std::nullopt; }

		absolutePath = absolutePath.lexically_normal();
		absolutePath.make_preferred();

		const std::u8string absolutePathUtf8 = absolutePath.u8string();
		std::string cacheKey = Paths::MakeAssetKey(std::string(absolutePathUtf8.begin(), absolutePathUtf8.end()));
		return ResolvedAssetPath{ std::move(absolutePath), std::move(cacheKey) };
	}

	/** 텍스처 에셋의 이름(파일 이름에서 확장자를 뺀 것)과 정규화한 상대 경로(구분자 /)를 만든다. */
	void MakeTextureAssetNames(std::string_view relativePath, std::string& outName, std::string& outPath)
	{
		const std::filesystem::path assetPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
		const std::u8string nameUtf8 = assetPath.stem().u8string();
		const std::u8string pathUtf8 = assetPath.generic_u8string();
		outName.assign(nameUtf8.begin(), nameUtf8.end());
		outPath.assign(pathUtf8.begin(), pathUtf8.end());
	}

	/** model에서 하위 이름이 가리키는 재질을 고른다. "#default"는 기본 재질이다. 없으면 로그 없이 nullptr를 반환한다. */
	std::shared_ptr<const Material> SelectModelMaterial(const Model& model, std::string_view subAssetName)
	{
		if (subAssetName == DefaultMaterialSubAssetName) { return model.defaultMaterial; }
		return FindSubAsset(model.materials, subAssetName);
	}

	/**
	 * 절대 경로의 재질 파일을 읽어 base와 텍스처를 불러온 값을 만든다. relativePath는 로그에만 쓴다.
	 * 파일이 틀렸거나, base가 모델 재질이 아니거나, base, 텍스처나 셰이더 파일이 없으면 로그를 남기고 nullopt를 반환한다.
	 */
	std::optional<MaterialParameters> BuildMaterialFileParameters(AssetManager& assets, std::string_view relativePath, const std::filesystem::path& absolutePath)
	{
		// 실패 이유는 ReadMaterialFileDefinition이 먼저 남긴다.
		MaterialFileDefinition definition;
		if (!ReadMaterialFileDefinition(absolutePath, definition)) { return std::nullopt; }

		// base가 없으면 MaterialParameters 기본값에서 시작한다.
		MaterialParameters parameters;
		if (definition.basePath.has_value())
		{
			// 재질 파일끼리 서로를 base로 가리키는 순환을 막으려고 모델 재질만 받는다.
			if (!Paths::SplitSubAssetPath(*definition.basePath).has_value())
			{
				Log::Write(LogLevel::Error, "AssetManager", std::format("{}: base must be a model material: {}", relativePath, *definition.basePath));
				return std::nullopt;
			}

			const std::shared_ptr<const Material> baseMaterial = assets.LoadMaterial(*definition.basePath);
			if (baseMaterial == nullptr)
			{
				Log::Write(LogLevel::Error, "AssetManager", std::format("{}: could not load base material {}", relativePath, *definition.basePath));
				return std::nullopt;
			}
			parameters = baseMaterial->parameters;
		}

		// 적힌 텍스처만 칸에 맞는 형식으로 불러와 바꾼다. 실패 이유는 LoadTexture2D가 먼저 남긴다.
		const auto replaceTexture = [&assets](const std::optional<std::string>& texturePath, TextureColorSpace colorSpace, std::shared_ptr<const Texture2D>& target)
		{
			if (!texturePath.has_value()) { return true; }
			target = assets.LoadMaterialTexture(*texturePath, colorSpace);
			return target != nullptr;
		};
		const bool texturesLoaded = replaceTexture(definition.baseColorTexturePath, TextureColorSpace::SRGB, parameters.baseColorTexture)
			&& replaceTexture(definition.normalTexturePath, TextureColorSpace::Linear, parameters.normalTexture)
			&& replaceTexture(definition.ormTexturePath, TextureColorSpace::Linear, parameters.ormTexture)
			&& replaceTexture(definition.emissiveTexturePath, TextureColorSpace::SRGB, parameters.emissiveTexture)
			&& replaceTexture(definition.furMaskTexturePath, TextureColorSpace::Linear, parameters.furMaskTexture);
		if (!texturesLoaded)
		{
			Log::Write(LogLevel::Error, "AssetManager", "Failed to load texture for material file: " + std::string(relativePath));
			return std::nullopt;
		}

		if (definition.emissiveStrength.has_value()) { parameters.emissiveStrength = *definition.emissiveStrength; }
		if (definition.baseColor.has_value()) { parameters.baseColor = *definition.baseColor; }
		if (definition.alphaMode.has_value()) { parameters.alphaMode = *definition.alphaMode; }
		if (definition.baseColorAlpha.has_value()) { parameters.baseColorAlpha = *definition.baseColorAlpha; }
		if (definition.roughness.has_value()) { parameters.roughness = *definition.roughness; }
		if (definition.metallic.has_value()) { parameters.metallic = *definition.metallic; }
		// 모델이 쓰지 않는 값은 ReadMaterialFileDefinition이 이미 거부했다.
		if (definition.shadingModel.has_value()) { parameters.shadingModel = *definition.shadingModel; }
		if (definition.fur.has_value()) { parameters.fur = *definition.fur; }
		if (definition.toon.has_value()) { parameters.toon = *definition.toon; }

		if (definition.pixelShaderPath.has_value())
		{
			// 렌더러는 처음 그릴 때 파일을 열고 그 실패를 엔진에 알리지 않으므로 불러올 때 거른다.
			std::filesystem::path shaderAbsolutePath;
			std::error_code error;
			if (!Paths::GetAbsolutePath(*definition.pixelShaderPath, shaderAbsolutePath) || !std::filesystem::is_regular_file(shaderAbsolutePath, error))
			{
				Log::Write(LogLevel::Error, "AssetManager", std::format("{}: pixel shader file not found: {}", relativePath, *definition.pixelShaderPath));
				return std::nullopt;
			}
			parameters.pixelShaderPath = *definition.pixelShaderPath;
		}

		return parameters;
	}

	/**
	 * settings.texturePath의 텍스처를 색 텍스처(sRGB)로 불러온다. 경로가 없으면 outTexture를 nullptr로 두고 true를 반환한다.
	 * 불러오지 못하면 로그를 남기고 false를 반환한다.
	 */
	bool LoadParticleTexture(AssetManager& assets, const ParticleSettings& settings, std::string_view effectPath, std::shared_ptr<const Texture2D>& outTexture)
	{
		outTexture = nullptr;
		if (!settings.texturePath.has_value()) { return true; }

		// 실패 이유는 LoadTexture2D가 먼저 남긴다.
		outTexture = assets.LoadTexture2D(*settings.texturePath, TextureColorSpace::SRGB);
		if (outTexture != nullptr) { return true; }

		Log::Write(LogLevel::Error, "AssetManager", std::format("{}: could not load particle texture {}", effectPath, *settings.texturePath));
		return false;
	}
}

Model::Model(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

AssetManager* AssetManager::instance = nullptr;

AssetManager::AssetManager()
{
	assert(instance == nullptr && "AssetManager는 한 번에 하나만 존재해야 한다.");
	instance = this;
}

AssetManager::~AssetManager()
{
	if (instance == this) { instance = nullptr; }
}

AssetManager& AssetManager::Get()
{
	assert(instance != nullptr && "AssetManager가 없을 때 Get을 호출했다.");
	return *instance;
}

std::shared_ptr<const Model> AssetManager::LoadModel(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve model path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cachedModel = models.find(resolved->cacheKey);
	if (cachedModel != models.end()) { return cachedModel->second; }

	GLTFModel gltfModel;
	if (!GLTFLoader::LoadModel(resolved->absolutePath, gltfModel))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to load model: " + std::string(relativePath));
		return nullptr;
	}

	// UTF-8 경로를 정규화하고 구분자를 /로 통일해 메시 경로의 앞부분으로 쓴다.
	const std::filesystem::path assetPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string assetPathUtf8 = assetPath.generic_u8string();
	const std::string modelPath(assetPathUtf8.begin(), assetPathUtf8.end());

	const std::u8string modelNameUtf8 = assetPath.stem().u8string();
	Model model(std::string(modelNameUtf8.begin(), modelNameUtf8.end()), modelPath);

	// 메시는 만든 뒤 바꿀 수 없으므로, 메시에 넣을 재질을 먼저 만든다.
	// glTF 재질마다 "파일경로|하위이름" 경로의 Material을 만든다. 텍스처 경로의 기준은 모델 파일이 있는 폴더다.
	const std::filesystem::path modelDirectory = assetPath.parent_path();
	model.materials.reserve(gltfModel.materials.size());
	for (const GLTFModelMaterial& source : gltfModel.materials)
	{
		std::shared_ptr<const Material> material = [this, &source, &modelDirectory](std::string path) -> std::shared_ptr<const Material>
		{
			// 계수는 로더가 범위를 확인했고 의미가 같으므로 그대로 옮긴다.
			MaterialParameters parameters;
			parameters.baseColor = source.baseColor;
			parameters.alphaMode = source.alphaMode;
			parameters.baseColorAlpha = source.baseColorAlpha;
			parameters.roughness = source.roughness;
			parameters.metallic = source.metallic;

			if (!source.baseColorImageUri.empty())
			{
				// glTF 색 텍스처의 RGB는 sRGB 값이다. 같은 이미지는 LoadTexture2D가 캐시해 공유한다.
				parameters.baseColorTexture = LoadMaterialTexture(MakeModelImagePath(modelDirectory, source.baseColorImageUri), TextureColorSpace::SRGB);
				if (parameters.baseColorTexture == nullptr) { return nullptr; }
			}

			if (!source.normalImageUri.empty())
			{
				// 노멀 텍스처의 RGB는 색이 아니라 방향 값이라 sRGB 변환 없이 선형으로 읽는다.
				parameters.normalTexture = LoadMaterialTexture(MakeModelImagePath(modelDirectory, source.normalImageUri), TextureColorSpace::Linear);
				if (parameters.normalTexture == nullptr) { return nullptr; }
			}

			if (!source.occlusionImageUri.empty() || !source.metallicRoughnessImageUri.empty())
			{
				std::string occlusionPath;
				std::string metallicRoughnessPath;

				if (!source.occlusionImageUri.empty())
				{
					occlusionPath = MakeModelImagePath(modelDirectory, source.occlusionImageUri);
				}

				if (!source.metallicRoughnessImageUri.empty())
				{
					metallicRoughnessPath = MakeModelImagePath(modelDirectory, source.metallicRoughnessImageUri);
				}

				parameters.ormTexture = LoadORMTexture(occlusionPath, metallicRoughnessPath);
				if (parameters.ormTexture == nullptr) { return nullptr; }
			}

			const Vector3& factor = source.emissiveFactor;
			if (factor.x > 0.0f || factor.y > 0.0f || factor.z > 0.0f)
			{
				std::string texturePath;
				if (!source.emissiveImageUri.empty())
				{
					texturePath = MakeModelImagePath(modelDirectory, source.emissiveImageUri);
				}

				// 칸 3이 비면 흰색이므로, 텍스처를 준비하지 못하면 세기를 0으로 두어 발광을 끈다.
				parameters.emissiveTexture = LoadEmissiveTexture(texturePath, factor);
				if (parameters.emissiveTexture == nullptr)
				{
					Log::Write(LogLevel::Warning, "AssetManager", std::format("Material '{}': could not prepare emissive texture", source.name));
				}
				else
				{
					parameters.emissiveStrength = source.emissiveStrength;
				}
			}

			return std::make_shared<const Material>(source.name, std::move(path), std::move(parameters));
		}(Paths::MakeSubAssetPath(modelPath, source.subAssetName));
		if (material == nullptr)
		{
			Log::Write(LogLevel::Error, "AssetManager", "Failed to create material for model: " + std::string(relativePath));
			return nullptr;
		}

		model.materials.push_back(std::move(material));
	}

	model.meshes.reserve(gltfModel.meshes.size());
	for (std::size_t i = 0; i < gltfModel.meshes.size(); ++i)
	{
		StaticMesh& source = gltfModel.meshes[i];

		// 경로는 만든 뒤 바꿀 수 없으므로, 이름과 "파일경로|하위이름" 경로로 메시를 새로 만든다.
		StaticMesh meshData(source.GetName(), Paths::MakeSubAssetPath(modelPath, gltfModel.meshSubAssetNames[i]));

		// 정점, 인덱스, 정점별 뼈 가중치와 섹션은 복사하지 않고 옮겨 담는다.
		meshData.vertices = std::move(source.vertices);
		meshData.indices = std::move(source.indices);
		meshData.skinWeights = std::move(source.skinWeights);
		meshData.sections = std::move(source.sections);

		// 슬롯마다 재질을 정한다. 재질 번호는 로더가 범위를 확인했다.
		// 재질이 없는 슬롯은 glTF 기본 재질을 쓰며, MaterialParameters의 기본값(흰색, 금속성 1, 거칠기 1, 텍스처 없음)이 이와 같다.
		// 기본 재질은 필요할 때 한 번만 "파일경로|#default" 경로로 만들어 공유한다.
		const std::vector<std::optional<std::size_t>>& slotMaterials = gltfModel.meshMaterials[i];
		meshData.materials.reserve(slotMaterials.size());
		for (const std::optional<std::size_t>& materialIndex : slotMaterials)
		{
			if (materialIndex.has_value())
			{
				meshData.materials.push_back(model.materials[materialIndex.value()]);
			}
			else
			{
				if (model.defaultMaterial == nullptr) { model.defaultMaterial = std::make_shared<const Material>("DefaultMaterial", Paths::MakeSubAssetPath(modelPath, DefaultMaterialSubAssetName), MaterialParameters{}); }
				meshData.materials.push_back(model.defaultMaterial);
			}
		}

		model.meshes.push_back(std::make_shared<const StaticMesh>(std::move(meshData)));
	}

	model.animations.reserve(gltfModel.animations.size());
	for (std::size_t i = 0; i < gltfModel.animations.size(); ++i)
	{
		AnimationClip& source = gltfModel.animations[i];

		// 경로는 만든 뒤 바꿀 수 없으므로, 이름과 "파일경로|하위이름" 경로로 클립을 새로 만든다.
		AnimationClip clip(source.GetName(), Paths::MakeSubAssetPath(modelPath, gltfModel.animationSubAssetNames[i]));

		// 트랙은 복사하지 않고 옮겨 담는다.
		clip.tracks = std::move(source.tracks);
		clip.duration = source.duration;

		model.animations.push_back(std::make_shared<const AnimationClip>(std::move(clip)));
	}

	// 스킨은 경로로 찾지 않으므로 메시나 클립과 달리 경로를 붙이지 않고 그대로 옮겨 담는다.
	model.skins.reserve(gltfModel.skins.size());
	for (Skin& source : gltfModel.skins)
	{
		model.skins.push_back(std::make_shared<const Skin>(std::move(source)));
	}

	model.sceneNodes = std::move(gltfModel.sceneNodes);

	std::shared_ptr<const Model> result = std::make_shared<const Model>(std::move(model));
	models.emplace(resolved->cacheKey, result);
	return result;
}

std::shared_ptr<const StaticMesh> AssetManager::LoadStaticMesh(std::string_view path)
{
	const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
	if (!parts.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Mesh path has no sub-asset name: " + std::string(path));
		return nullptr;
	}

	// 실패하면 LoadModel이 로그를 남긴다.
	const std::shared_ptr<const Model> model = LoadModel(parts->first);
	if (model == nullptr) { return nullptr; }

	std::shared_ptr<const StaticMesh> mesh = FindSubAsset(model->meshes, parts->second);
	if (mesh == nullptr) { Log::Write(LogLevel::Error, "AssetManager", "Invalid mesh path: " + std::string(path)); }
	return mesh;
}

std::shared_ptr<const AnimationClip> AssetManager::LoadAnimationClip(std::string_view path)
{
	const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
	if (!parts.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Animation clip path has no sub-asset name: " + std::string(path));
		return nullptr;
	}

	// 실패하면 LoadModel이 로그를 남긴다.
	const std::shared_ptr<const Model> model = LoadModel(parts->first);
	if (model == nullptr) { return nullptr; }

	std::shared_ptr<const AnimationClip> clip = FindSubAsset(model->animations, parts->second);
	if (clip == nullptr) { Log::Write(LogLevel::Error, "AssetManager", "Invalid animation clip path: " + std::string(path)); }
	return clip;
}

std::shared_ptr<const Material> AssetManager::LoadMaterial(std::string_view path)
{
	const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
	// 하위 이름이 없으면 파일 하나가 재질 하나인 재질 파일이다.
	if (!parts.has_value()) { return LoadMaterialFile(path); }

	// 실패하면 LoadModel이 로그를 남긴다.
	const std::shared_ptr<const Model> model = LoadModel(parts->first);
	if (model == nullptr) { return nullptr; }

	std::shared_ptr<const Material> material = SelectModelMaterial(*model, parts->second);
	if (material == nullptr)
	{
		const std::string_view reason = parts->second == DefaultMaterialSubAssetName ?"Model has no default material: " : "Invalid material path: ";
		Log::Write(LogLevel::Error, "AssetManager", std::string(reason) + std::string(path));
	}
	return material;
}

std::shared_ptr<const Material> AssetManager::ReloadMaterialFile(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve material path: " + std::string(relativePath));
		return nullptr;
	}

	// 아직 불러온 적이 없으면 쥔 곳도 없으므로 처음 불러오는 것과 같다.
	const auto cached = materialFiles.find(resolved->cacheKey);
	if (cached == materialFiles.end()) { return LoadMaterialFile(relativePath); }

	// 같은 객체의 값만 바꿔, 이 재질을 쥔 모든 곳(World, Undo 기록, Prefab 캐시)이 다음 프레임부터 새 값을 읽게 한다.
	// 실패 이유는 BuildMaterialFileParameters가 남기며, 실패하면 값을 바꾸지 않는다.
	std::optional<MaterialParameters> parameters = BuildMaterialFileParameters(*this, relativePath, resolved->absolutePath);
	if (!parameters.has_value()) { return nullptr; }
	cached->second->parameters = std::move(*parameters);
	return cached->second;
}

std::shared_ptr<const Material> AssetManager::LoadMaterialFile(std::string_view relativePath)
{
	// 재질 이름을 파일 이름에서 이 확장자를 뺀 부분으로 정하므로 확장자를 강제한다.
	constexpr std::string_view MaterialFileExtension = ".material.json";
	if (!Paths::MakeAssetKey(relativePath).ends_with(MaterialFileExtension))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Material file name must end with .material.json: " + std::string(relativePath));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve material path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cached = materialFiles.find(resolved->cacheKey);
	if (cached != materialFiles.end()) { return cached->second; }

	// 실패 이유는 BuildMaterialFileParameters가 남긴다.
	std::optional<MaterialParameters> parameters = BuildMaterialFileParameters(*this, relativePath, resolved->absolutePath);
	if (!parameters.has_value()) { return nullptr; }

	// 경로는 LoadTexture2D처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
	const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - MaterialFileExtension.size());
	const std::u8string pathUtf8 = requestedPath.generic_u8string();

	// ReloadMaterialFile이 값을 바꿀 수 있게 캐시는 const 아닌 객체로 들고, 밖에는 const로 내준다.
	std::shared_ptr<Material> material = std::make_shared<Material>(std::string(nameUtf8.begin(), nameUtf8.end()), std::string(pathUtf8.begin(), pathUtf8.end()), std::move(*parameters));
	materialFiles.emplace(resolved->cacheKey, material);
	return material;
}

std::shared_ptr<const Texture2D> AssetManager::LoadTexture2D(std::string_view relativePath, TextureColorSpace colorSpace)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve texture path: " + std::string(relativePath));
		return nullptr;
	}

	absolutePath = absolutePath.lexically_normal();
	absolutePath.make_preferred();

	const std::u8string absolutePathUtf8 = absolutePath.u8string();
	const std::string pathText(absolutePathUtf8.begin(), absolutePathUtf8.end());
	const std::pair<std::string, TextureColorSpace> cacheKey(Paths::MakeAssetKey(pathText), colorSpace);

	const auto cachedTexture = textures.find(cacheKey);
	if (cachedTexture != textures.end()) { return cachedTexture->second; }

	Image image;
	if (!ImageLoader::LoadImageFile(absolutePath, image)) { return nullptr; }

	std::string assetName;
	std::string assetRelativePath;
	MakeTextureAssetNames(relativePath, assetName, assetRelativePath);

	Texture2D textureData(assetName, assetRelativePath);
	if (!textureData.Initialize(std::move(image), GetRGBA8TextureFormat(colorSpace)))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to initialize texture: " + std::string(relativePath));
		return nullptr;
	}

	std::shared_ptr<const Texture2D> texture;
	texture = std::make_shared<const Texture2D>(std::move(textureData));

	textures.emplace(cacheKey, texture);
	return texture;
}

std::shared_ptr<const TextureCube> AssetManager::LoadTextureCube(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve texture cube path: " + std::string(relativePath));
		return nullptr;
	}

	// 형식과 면 크기가 파일 내용만으로 정해지므로 경로가 같으면 같은 큐브다.
	const auto cached = textureCubes.find(resolved->cacheKey);
	if (cached != textureCubes.end()) { return cached->second; }

	// 실패 이유와 경로는 LoadHDRImageFile이 먼저 남긴다. equirect는 이 함수가 끝나면 해제된다.
	TexturePixelData equirect;
	if (!HDRImageLoader::LoadHDRImageFile(resolved->absolutePath, equirect)) { return nullptr; }

	TexturePixelData cubeData;
	if (!ConvertEquirectToCube(equirect, GetEquirectCubeFaceSize(equirect.width), cubeData))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to create texture cube: " + std::string(relativePath));
		return nullptr;
	}

	// 경로는 다른 로더처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path assetPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string assetNameUtf8 = assetPath.stem().u8string();
	const std::u8string assetPathUtf8 = assetPath.generic_u8string();

	TextureCube cube(std::string(assetNameUtf8.begin(), assetNameUtf8.end()), std::string(assetPathUtf8.begin(), assetPathUtf8.end()));
	if (!cube.Initialize(std::move(cubeData)))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to create texture cube: " + std::string(relativePath));
		return nullptr;
	}

	std::shared_ptr<const TextureCube> texture = std::make_shared<const TextureCube>(std::move(cube));
	textureCubes.emplace(resolved->cacheKey, texture);
	return texture;
}

std::shared_ptr<const BakedEnvironment> AssetManager::LoadBakedEnvironment(const TextureCube& source)
{
	// 코드로 만든 큐브는 경로가 없어 같은 원본인지 알 수 없고, 나중에 구운 파일 이름도 정할 수 없다.
	if (source.GetPath().empty())
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("Texture cube '{}' has no path to bake an environment from", source.GetName()));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(source.GetPath());
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve baked environment source path: " + source.GetPath());
		return nullptr;
	}

	const auto cached = bakedEnvironments.find(resolved->cacheKey);
	if (cached != bakedEnvironments.end()) { return cached->second; }
	if (failedBakedEnvironments.contains(resolved->cacheKey)) { return nullptr; }

	// 구운 파일이 원본과 맞는지(해시)는 확인하지 않는다. 그 확인은 에디터의 상태 표시가 한다.
	std::array<std::uint8_t, 32> sourceHash{};
	TexturePixelData specular;
	TexturePixelData diffuse;
	if (!LoadBakedEnvironmentFile(resolved->absolutePath, sourceHash, specular, diffuse))
	{
		Log::Write(LogLevel::Warning, "AssetManager", std::format("No usable baked environment for '{}'. Bake it in the editor Inspector; IBL from this source is off", source.GetPath()));
		failedBakedEnvironments.insert(resolved->cacheKey);
		return nullptr;
	}

	// 구운 파일의 경로 규칙은 BakedEnvironmentFile 안에만 있어 경로는 비워 둔다. 이름은 원본 큐브의 이름을 쓴다.
	BakedEnvironment environment(source.GetName(), std::string());
	if (!environment.Initialize(std::move(specular), std::move(diffuse)))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Baked environment data is invalid: " + source.GetPath());
		failedBakedEnvironments.insert(resolved->cacheKey);
		return nullptr;
	}

	std::shared_ptr<const BakedEnvironment> baked = std::make_shared<const BakedEnvironment>(std::move(environment));
	bakedEnvironments.emplace(resolved->cacheKey, baked);
	return baked;
}

void AssetManager::UnloadBakedEnvironment(std::string_view sourceAssetPath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(sourceAssetPath);
	if (!resolved.has_value()) { return; }

	bakedEnvironments.erase(resolved->cacheKey);
	failedBakedEnvironments.erase(resolved->cacheKey);
}

std::shared_ptr<const Texture2D> AssetManager::LoadMaterialTexture(std::string_view relativePath, TextureColorSpace colorSpace)
{
	// LoadTexture2D와 같은 파일 키를 써서 리임포트가 두 캐시를 같은 키로 비우게 한다.
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve texture path: " + std::string(relativePath));
		return nullptr;
	}

	const std::pair<std::string, TextureColorSpace> cacheKey(resolved->cacheKey, colorSpace);
	const auto cachedTexture = materialTextures.find(cacheKey);
	if (cachedTexture != materialTextures.end()) { return cachedTexture->second; }

	// 같은 파일을 다른 표기로 불러도 같은 기록이 되게 정규화한 경로를 쓴다.
	std::string assetName;
	std::string assetRelativePath;
	MakeTextureAssetNames(relativePath, assetName, assetRelativePath);
	const TextureCacheKind kind = colorSpace == TextureColorSpace::SRGB ? TextureCacheKind::SRGB : TextureCacheKind::Linear;
	const TextureCacheSource cacheSource{ kind, assetRelativePath, std::string() };

	std::shared_ptr<const Texture2D> texture = LoadCachedTexture(cacheSource, assetName, assetRelativePath);
	if (texture == nullptr)
	{
		// 실패 이유는 LoadTexture2D가 먼저 남긴다.
		texture = LoadTexture2D(relativePath, colorSpace);
		if (texture == nullptr) { return nullptr; }
		NoteTextureCacheMiss(cacheSource, *texture);
	}

	materialTextures.emplace(cacheKey, texture);
	materialTextureSources.insert(cacheSource);
	return texture;
}

TextureCacheBuildSummary AssetManager::BuildMaterialTextureCache()
{
	TextureCacheBuildSummary summary;
	TextureCacheBuilder builder(textureSourceHashes);
	for (const TextureCacheSource& source : materialTextureSources)
	{
		switch (builder.Build(source))
		{
		case TextureCacheBuildResult::Built: ++summary.built; break;
		case TextureCacheBuildResult::AlreadyCached: ++summary.alreadyCached; break;
		case TextureCacheBuildResult::Skipped: ++summary.skipped; break;
		case TextureCacheBuildResult::Failed: ++summary.failed; break;
		}
	}
	return summary;
}

std::shared_ptr<const Texture2D> AssetManager::LoadCachedTexture(const TextureCacheSource& source, std::string name, std::string path)
{
	// 원본을 해시하지 못하면 GetCachePath가 로그를 남기고, PNG 읽기도 같은 이유로 실패한다.
	std::filesystem::path cachePath;
	if (!TextureCache::GetCachePath(source, textureSourceHashes, cachePath)) { return nullptr; }

	TexturePixelData pixelData;
	if (!TextureCache::Load(cachePath, source.kind, pixelData)) { return nullptr; }

	Texture2D textureData(std::move(name), std::move(path));
	if (!textureData.Initialize(std::move(pixelData)))
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("Failed to initialize cached texture '{}' '{}'", source.path, source.secondPath));
		return nullptr;
	}
	return std::make_shared<const Texture2D>(std::move(textureData));
}

void AssetManager::NoteTextureCacheMiss(const TextureCacheSource& source, const Texture2D& fallback)
{
	// 블록 압축은 밉 0이 4의 배수여야 해서 빌드가 건너뛰는 텍스처다. 캐시가 없는 것이 정상이다.
	const TexturePixelData& pixels = fallback.GetPixelData();
	if (pixels.width % 4 != 0 || pixels.height % 4 != 0) { return; }

	Log::Write(LogLevel::Debug, "AssetManager", std::format("No texture cache for '{}' '{}', using PNG", source.path, source.secondPath));
	if (!std::exchange(hasWarnedTextureCacheMiss, true))
	{
		Log::Write(LogLevel::Warning, "AssetManager", "Some material textures have no texture cache and load from PNG. Run '도구 > 텍스처 캐시 빌드' in the editor.");
	}
}

std::shared_ptr<const Texture2D> AssetManager::LoadORMTexture(std::string_view occlusionPath, std::string_view metallicRoughnessPath)
{
	if (occlusionPath.empty() && metallicRoughnessPath.empty()) { return nullptr; }

	std::filesystem::path occlusionAbsolutePath;
	std::filesystem::path metallicRoughnessAbsolutePath;
	std::pair<std::string, std::string> cacheKey;
	if (!occlusionPath.empty())
	{
		if (!Paths::GetAbsolutePath(occlusionPath, occlusionAbsolutePath))
		{
			Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve ORM occlusion path: " + std::string(occlusionPath));
			return nullptr;
		}
		occlusionAbsolutePath = occlusionAbsolutePath.lexically_normal();
		const std::u8string pathUtf8 = occlusionAbsolutePath.generic_u8string();
		cacheKey.first = Paths::MakeAssetKey(std::string(pathUtf8.begin(), pathUtf8.end()));
	}
	if (!metallicRoughnessPath.empty())
	{
		if (!Paths::GetAbsolutePath(metallicRoughnessPath, metallicRoughnessAbsolutePath))
		{
			Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve ORM metallic-roughness path: " + std::string(metallicRoughnessPath));
			return nullptr;
		}
		metallicRoughnessAbsolutePath = metallicRoughnessAbsolutePath.lexically_normal();
		const std::u8string pathUtf8 = metallicRoughnessAbsolutePath.generic_u8string();
		cacheKey.second = Paths::MakeAssetKey(std::string(pathUtf8.begin(), pathUtf8.end()));
	}

	const auto cachedTexture = ormTextures.find(cacheKey);
	if (cachedTexture != ormTextures.end()) { return cachedTexture->second; }

	// 합친 결과의 텍스처 캐시가 있으면 두 이미지를 디코딩하지 않는다.
	const TextureCacheSource cacheSource{ TextureCacheKind::ORM, std::string(occlusionPath), std::string(metallicRoughnessPath) };
	if (std::shared_ptr<const Texture2D> cached = LoadCachedTexture(cacheSource, "ORM", std::string()))
	{
		ormTextures.emplace(cacheKey, cached);
		materialTextureSources.insert(cacheSource);
		return cached;
	}

	const bool isSameImage = !cacheKey.first.empty() && cacheKey.first == cacheKey.second;

	Image occlusion;
	Image metallicRoughness;
	if (!occlusionPath.empty() && !ImageLoader::LoadImageFile(occlusionAbsolutePath, occlusion)) { return nullptr; }
	if (!metallicRoughnessPath.empty() && !isSameImage)
	{
		if (!ImageLoader::LoadImageFile(metallicRoughnessAbsolutePath, metallicRoughness)) { return nullptr; }
	}

	const Image* occlusionImage = occlusionPath.empty() ? nullptr : &occlusion;
	const Image* metallicRoughnessImage = nullptr;
	if (isSameImage)
	{
		// 같은 RGBA 이미지를 두 입력이 공유하여 중복 디코딩과 원본 픽셀 복사를 피한다.
		metallicRoughnessImage = &occlusion;
	}
	else if (!metallicRoughnessPath.empty())
	{
		metallicRoughnessImage = &metallicRoughness;
	}

	Image ormImage;
	if (!ORMImageBuilder::Create(occlusionImage, metallicRoughnessImage, ormImage))
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("Failed to combine ORM images: occlusion='{}', metallicRoughness='{}'", occlusionPath, metallicRoughnessPath));
		return nullptr;
	}

	// 파일에서 다시 만들 수 없는 텍스처라 빈 경로다. 같은 입력의 재사용은 ormTextures가 맡는다.
	Texture2D textureData("ORM", std::string());
	if (!textureData.Initialize(std::move(ormImage), TextureFormat::RGBA8UNorm))
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("Failed to initialize ORM texture: occlusion='{}', metallicRoughness='{}'", occlusionPath, metallicRoughnessPath));
		return nullptr;
	}

	std::shared_ptr<const Texture2D> texture = std::make_shared<const Texture2D>(std::move(textureData));
	ormTextures.emplace(cacheKey, texture);
	materialTextureSources.insert(cacheSource);
	NoteTextureCacheMiss(cacheSource, *texture);
	return texture;
}

std::shared_ptr<const Texture2D> AssetManager::LoadEmissiveTexture(std::string_view texturePath, const Vector3& factor)
{
	constexpr TextureColorSpace colorSpace = TextureColorSpace::SRGB;
	std::shared_ptr<const Texture2D> source;
	if (!texturePath.empty())
	{
		// 원본 그대로면 재질 텍스처로 불러 텍스처 캐시를 쓴다. 계수를 곱하려면 RGBA8 픽셀이 필요해 PNG를 읽고, 결과는 캐시하지 않는다.
		const bool usesOriginalColor = factor.x == 1.0f && factor.y == 1.0f && factor.z == 1.0f;
		if (usesOriginalColor) { return LoadMaterialTexture(texturePath, colorSpace); }

		source = LoadTexture2D(texturePath, colorSpace);
		if (source == nullptr) { return nullptr; }
	}

	// 같은 파일은 같은 Texture2D 객체로 돌려받으므로 원본은 객체 번호로 구분한다.
	const EmissiveTextureKey cacheKey{ source != nullptr ? source->GetInstanceID() : 0, factor.x, factor.y, factor.z };
	const auto cachedTexture = emissiveTextures.find(cacheKey);
	if (cachedTexture != emissiveTextures.end()) { return cachedTexture->second; }

	constexpr std::byte white{ 255 };
	Image image{ 1, 1, { white, white, white, white } };
	if (source != nullptr)
	{
		// 아래 색 표는 8비트 채널 전용이다. 원본에 밉이 있어도 밉 0만 쓴다.
		const TexturePixelData& sourceData = source->GetPixelData();
		const bool isRGBA8 = sourceData.format == TextureFormat::RGBA8UNorm || sourceData.format == TextureFormat::RGBA8SRGB;
		TextureSubresourceLayout mip0;
		if (!isRGBA8 || !sourceData.GetSubresourceLayout(0, 0, mip0))
		{
			Log::Write(LogLevel::Error, "AssetManager", "Emissive source texture must be RGBA8: " + std::string(texturePath));
			return nullptr;
		}

		const auto mip0Begin = sourceData.pixels.begin() + static_cast<std::ptrdiff_t>(mip0.offset);
		image = Image{ mip0.width, mip0.height, std::vector<std::byte>(mip0Begin, mip0Begin + static_cast<std::ptrdiff_t>(mip0.size)) };
	}

	const std::array<std::byte, 256> red = MakeEmissiveChannelTable(factor.x);
	const std::array<std::byte, 256> green = MakeEmissiveChannelTable(factor.y);
	const std::array<std::byte, 256> blue = MakeEmissiveChannelTable(factor.z);
	for (std::size_t offset = 0; offset < image.pixels.size(); offset += 4)
	{
		image.pixels[offset] = red[std::to_integer<std::size_t>(image.pixels[offset])];
		image.pixels[offset + 1] = green[std::to_integer<std::size_t>(image.pixels[offset + 1])];
		image.pixels[offset + 2] = blue[std::to_integer<std::size_t>(image.pixels[offset + 2])];
	}

	// 파일에서 다시 만들 수 없는 텍스처라 빈 경로다.
	Texture2D textureData("Emissive", std::string());
	if (!textureData.Initialize(std::move(image), GetRGBA8TextureFormat(colorSpace))) { return nullptr; }

	std::shared_ptr<const Texture2D> texture = std::make_shared<const Texture2D>(std::move(textureData));
	emissiveTextures.emplace(cacheKey, texture);
	return texture;
}

std::shared_ptr<const Font> AssetManager::LoadFont(std::string_view relativePath)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Warning, "AssetManager", "Failed to resolve font path: " + std::string(relativePath));
		return nullptr;
	}

	absolutePath = absolutePath.lexically_normal();
	const std::u8string absolutePathUtf8 = absolutePath.generic_u8string();
	const std::string pathText(absolutePathUtf8.begin(), absolutePathUtf8.end());
	const std::string cacheKey = Paths::MakeAssetKey(pathText);
	const auto cachedFont = fonts.find(cacheKey);
	if (cachedFont != fonts.end()) { return cachedFont->second; }

	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(absolutePath, bytes) || bytes.empty())
	{
		Log::Write(LogLevel::Warning, "AssetManager", "Failed to read font: " + std::string(relativePath));
		return nullptr;
	}

	const std::filesystem::path assetPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string nameUtf8 = assetPath.stem().u8string();
	const std::u8string pathUtf8 = assetPath.generic_u8string();
	const std::string name(nameUtf8.begin(), nameUtf8.end());
	const std::string path(pathUtf8.begin(), pathUtf8.end());
	const std::shared_ptr<const Font> font = std::make_shared<const Font>(name, path, std::move(bytes));
	fonts.emplace(cacheKey, font);
	return font;
}

std::shared_ptr<const AudioClip> AssetManager::LoadAudioClip(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved)
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("Failed to resolve audio path: {}", relativePath));
		return nullptr;
	}

	const auto cachedClip = audioClips.find(resolved->cacheKey);
	if (cachedClip != audioClips.end()) { return cachedClip->second; }

	const std::filesystem::path assetPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string pathUtf8 = assetPath.generic_u8string();
	const std::shared_ptr<const AudioClip> clip = AudioClipLoader::LoadWavFile(resolved->absolutePath, std::string(pathUtf8.begin(), pathUtf8.end()));
	if (!clip) { return nullptr; }

	audioClips.emplace(resolved->cacheKey, clip);
	return clip;
}

std::shared_ptr<const ParticleEffect> AssetManager::LoadParticleEffect(std::string_view relativePath)
{
	// 효과 이름을 파일 이름에서 이 확장자를 뺀 부분으로 정하므로 확장자를 강제한다.
	constexpr std::string_view ParticleEffectFileExtension = ".particle.json";
	if (!Paths::MakeAssetKey(relativePath).ends_with(ParticleEffectFileExtension))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Particle effect file name must end with .particle.json: " + std::string(relativePath));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve particle effect path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cached = particleEffects.find(resolved->cacheKey);
	if (cached != particleEffects.end()) { return cached->second; }

	// 실패 이유는 ReadParticleEffectFile이 남긴다.
	ParticleSettings settings;
	if (!ReadParticleEffectFile(resolved->absolutePath, settings)) { return nullptr; }
	std::shared_ptr<const Texture2D> texture;
	if (!LoadParticleTexture(*this, settings, relativePath, texture)) { return nullptr; }

	// 경로는 LoadMaterialFile처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
	const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - ParticleEffectFileExtension.size());
	const std::u8string pathUtf8 = requestedPath.generic_u8string();

	// ReloadParticleEffectFile이 값을 바꿀 수 있게 캐시는 const 아닌 객체로 들고, 밖에는 const로 내준다.
	std::shared_ptr<ParticleEffect> effect = std::make_shared<ParticleEffect>(std::string(nameUtf8.begin(), nameUtf8.end()), std::string(pathUtf8.begin(), pathUtf8.end()), settings, texture);
	particleEffects.emplace(resolved->cacheKey, effect);
	return effect;
}

std::shared_ptr<const ParticleEffect> AssetManager::ReloadParticleEffectFile(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve particle effect path: " + std::string(relativePath));
		return nullptr;
	}

	// 아직 불러온 적이 없으면 쥔 곳도 없으므로 처음 불러오는 것과 같다.
	const auto cached = particleEffects.find(resolved->cacheKey);
	if (cached == particleEffects.end()) { return LoadParticleEffect(relativePath); }

	// 같은 객체의 값만 바꿔, 이 효과를 쥔 모든 곳이 다음 프레임부터 새 값을 읽게 한다.
	// 실패 이유는 읽기 함수들이 남기며, 파일과 텍스처를 모두 읽은 뒤에만 값을 바꾼다.
	ParticleSettings settings;
	if (!ReadParticleEffectFile(resolved->absolutePath, settings)) { return nullptr; }
	std::shared_ptr<const Texture2D> texture;
	if (!LoadParticleTexture(*this, settings, relativePath, texture)) { return nullptr; }
	cached->second->settings = settings;
	cached->second->texture = texture;
	return cached->second;
}

std::shared_ptr<const Sequence> AssetManager::LoadSequence(std::string_view relativePath)
{
	// 시퀀스 이름을 파일 이름에서 이 확장자를 뺀 부분으로 정하므로 확장자를 강제한다.
	constexpr std::string_view SequenceFileExtension = ".sequence.json";
	if (!Paths::MakeAssetKey(relativePath).ends_with(SequenceFileExtension))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Sequence file name must end with .sequence.json: " + std::string(relativePath));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve sequence path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cached = sequences.find(resolved->cacheKey);
	if (cached != sequences.end()) { return cached->second; }

	// 실패 이유는 ReadSequenceFile이 남긴다.
	SequenceData data;
	if (!ReadSequenceFile(resolved->absolutePath, data)) { return nullptr; }

	// 애니메이션 구간의 클립은 여기서 한 번 불러 두어, 재생기와 에디터가 같은 결과를 쓰고 실패 경고도 한 번만 남긴다.
	for (SequenceBinding& binding : data.bindings)
	{
		for (SequenceAnimationSection& section : binding.animationSections)
		{
			section.clipAsset = LoadAnimationClip(section.clip);
			if (section.clipAsset == nullptr)
			{
				Log::Write(LogLevel::Warning, "AssetManager", std::format("Sequence {}: clip '{}' of slot '{}' is not loaded; the section is skipped", relativePath, section.clip, binding.slot));
			}
		}
	}

	// 경로는 LoadMaterialFile처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
	const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - SequenceFileExtension.size());
	const std::u8string pathUtf8 = requestedPath.generic_u8string();

	std::shared_ptr<const Sequence> sequence = std::make_shared<Sequence>(std::string(nameUtf8.begin(), nameUtf8.end()), std::string(pathUtf8.begin(), pathUtf8.end()), std::move(data));
	sequences.emplace(resolved->cacheKey, sequence);
	return sequence;
}

std::shared_ptr<const SpriteAtlas> AssetManager::LoadSpriteAtlas(std::string_view relativePath)
{
	// 아틀라스 이름을 파일 이름에서 이 확장자를 뺀 부분으로 정하므로 확장자를 강제한다.
	constexpr std::string_view SpriteAtlasFileExtension = ".spriteatlas.json";
	if (!Paths::MakeAssetKey(relativePath).ends_with(SpriteAtlasFileExtension))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Sprite atlas file name must end with .spriteatlas.json: " + std::string(relativePath));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve sprite atlas path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cached = spriteAtlases.find(resolved->cacheKey);
	if (cached != spriteAtlases.end()) { return cached->second; }

	// 실패 이유는 ReadSpriteAtlasFile과 LoadTexture2D가 남긴다.
	SpriteAtlasSettings settings;
	if (!ReadSpriteAtlasFile(resolved->absolutePath, settings)) { return nullptr; }
	std::shared_ptr<const Texture2D> texture = LoadTexture2D(settings.texturePath, TextureColorSpace::SRGB);
	if (texture == nullptr)
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("{}: could not load sprite atlas texture {}", relativePath, settings.texturePath));
		return nullptr;
	}

	// 칸 크기가 소수 픽셀이면 칸 경계가 픽셀 사이에 놓여 이웃 칸이 묻어나므로 받지 않는다.
	const std::uint32_t columns = static_cast<std::uint32_t>(settings.columns);
	const std::uint32_t rows = static_cast<std::uint32_t>(settings.rows);
	if (texture->GetWidth() % columns != 0 || texture->GetHeight() % rows != 0)
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("{}: texture size {}x{} is not divisible by {} columns and {} rows", relativePath, texture->GetWidth(), texture->GetHeight(), columns, rows));
		return nullptr;
	}

	// 경로는 LoadParticleEffect처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
	const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - SpriteAtlasFileExtension.size());
	const std::u8string pathUtf8 = requestedPath.generic_u8string();
	const std::string atlasPath(pathUtf8.begin(), pathUtf8.end());

	std::shared_ptr<SpriteAtlas> atlas = std::make_shared<SpriteAtlas>(std::string(nameUtf8.begin(), nameUtf8.end()), atlasPath);
	atlas->texture = texture;

	// 칸에는 이름이 없으므로 이름 없는 하위 이름("#번호")을 쓴다. 나중에 이름 붙은 영역이 생겨도 이 이름과 겹치지 않는다.
	const std::size_t cellCount = static_cast<std::size_t>(columns) * rows;
	const std::vector<std::string> subAssetNames = Paths::MakeSubAssetNames(std::vector<std::string>(cellCount));
	const Vector2 uvSize = { 1.0f / static_cast<float>(columns), 1.0f / static_cast<float>(rows) };
	atlas->sprites.reserve(cellCount);
	for (std::size_t index = 0; index < cellCount; ++index)
	{
		const Vector2 uvPosition = { static_cast<float>(index % columns) * uvSize.x, static_cast<float>(index / columns) * uvSize.y };
		atlas->sprites.push_back(std::make_shared<const Sprite>(subAssetNames[index], Paths::MakeSubAssetPath(atlasPath, subAssetNames[index]), texture, uvPosition, uvSize));
	}

	spriteAtlases.emplace(resolved->cacheKey, atlas);
	return atlas;
}

std::shared_ptr<const Sprite> AssetManager::LoadSprite(std::string_view path)
{
	const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
	if (!parts.has_value())
	{
		// 하위 이름이 없으면 그림 한 장 전체다. 위젯이 통째 그림과 아틀라스 칸을 같은 칸으로 받게 한다.
		constexpr std::string_view TextureFileExtension = ".png";
		if (!Paths::MakeAssetKey(path).ends_with(TextureFileExtension))
		{
			Log::Write(LogLevel::Error, "AssetManager", "Sprite path must be a .png file or have a sub-asset name: " + std::string(path));
			return nullptr;
		}

		const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(path);
		if (!resolved.has_value())
		{
			Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve sprite path: " + std::string(path));
			return nullptr;
		}

		const auto cached = textureSprites.find(resolved->cacheKey);
		if (cached != textureSprites.end()) { return cached->second; }

		// 실패 이유는 LoadTexture2D가 남긴다.
		std::shared_ptr<const Texture2D> texture = LoadTexture2D(path, TextureColorSpace::SRGB);
		if (texture == nullptr) { return nullptr; }

		// 경로는 LoadParticleEffect처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
		const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(path.begin(), path.end())).lexically_normal();
		const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
		const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - TextureFileExtension.size());
		const std::u8string pathUtf8 = requestedPath.generic_u8string();

		std::shared_ptr<const Sprite> sprite = std::make_shared<const Sprite>(std::string(nameUtf8.begin(), nameUtf8.end()), std::string(pathUtf8.begin(), pathUtf8.end()), std::move(texture), Vector2{ 0.0f, 0.0f }, Vector2{ 1.0f, 1.0f });
		textureSprites.emplace(resolved->cacheKey, sprite);
		return sprite;
	}

	// 실패하면 LoadSpriteAtlas가 로그를 남긴다.
	const std::shared_ptr<const SpriteAtlas> atlas = LoadSpriteAtlas(parts->first);
	if (atlas == nullptr) { return nullptr; }

	std::shared_ptr<const Sprite> sprite = FindSubAsset(atlas->sprites, parts->second);
	if (sprite == nullptr) { Log::Write(LogLevel::Error, "AssetManager", "Invalid sprite path: " + std::string(path)); }
	return sprite;
}

std::shared_ptr<const WidgetTree> AssetManager::LoadWidgetTree(std::string_view relativePath)
{
	// 에셋 이름을 파일 이름에서 이 확장자를 뺀 부분으로 정하므로 확장자를 강제한다.
	constexpr std::string_view WidgetTreeFileExtension = ".widget.json";
	if (!Paths::MakeAssetKey(relativePath).ends_with(WidgetTreeFileExtension))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Widget tree file name must end with .widget.json: " + std::string(relativePath));
		return nullptr;
	}

	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve widget tree path: " + std::string(relativePath));
		return nullptr;
	}

	const auto cached = widgetTrees.find(resolved->cacheKey);
	if (cached != widgetTrees.end()) { return cached->second; }

	// 실패 이유는 ReadWidgetTreeFile이 남긴다.
	WidgetNodeData root;
	if (!ReadWidgetTreeFile(resolved->absolutePath, *this, root)) { return nullptr; }

	// 경로는 LoadParticleEffect처럼 요청 경로를 정리한 값이다. 이름은 파일 이름에서 확장자를 뺀 부분이다.
	const std::filesystem::path requestedPath = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal();
	const std::u8string fileNameUtf8 = requestedPath.filename().u8string();
	const std::u8string nameUtf8 = fileNameUtf8.substr(0, fileNameUtf8.size() - WidgetTreeFileExtension.size());
	const std::u8string pathUtf8 = requestedPath.generic_u8string();

	std::shared_ptr<WidgetTree> tree = std::make_shared<WidgetTree>(std::string(nameUtf8.begin(), nameUtf8.end()), std::string(pathUtf8.begin(), pathUtf8.end()), std::move(root));
	widgetTrees.emplace(resolved->cacheKey, tree);
	return tree;
}

std::shared_ptr<const WidgetTree> AssetManager::ReloadWidgetTreeFile(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value())
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve widget tree path: " + std::string(relativePath));
		return nullptr;
	}

	// 아직 불러온 적이 없으면 쥔 곳도 없으므로 처음 불러오는 것과 같다.
	const auto cached = widgetTrees.find(resolved->cacheKey);
	if (cached == widgetTrees.end()) { return LoadWidgetTree(relativePath); }

	// 같은 객체의 값만 바꿔, 이 트리를 쥔 모든 곳이 다음에 위젯을 만들 때 새 값을 읽게 한다.
	// 실패 이유는 ReadWidgetTreeFile이 남기며, 실패하면 값을 바꾸지 않는다.
	WidgetNodeData root;
	if (!ReadWidgetTreeFile(resolved->absolutePath, *this, root)) { return nullptr; }
	cached->second->root = std::move(root);
	return cached->second;
}

std::shared_ptr<const Prefab> AssetManager::LoadPrefab(std::string_view relativePath)
{
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(relativePath, absolutePath))
	{
		Log::Write(LogLevel::Error, "AssetManager", "Failed to resolve prefab path: " + std::string(relativePath));
		return nullptr;
	}

	const std::u8string absolutePathUtf8 = absolutePath.u8string();
	const std::string pathText(absolutePathUtf8.begin(), absolutePathUtf8.end());
	const std::string cacheKey = Paths::MakeAssetKey(pathText);

	const auto cachedPrefab = prefabs.find(cacheKey);
	if (cachedPrefab != prefabs.end()) { return cachedPrefab->second; }

	// 인스턴스가 자기를 다시 담으면(A가 B를, B가 A를 담는 경우) 끝없이 불러오게 되므로, 불러오는 중인 Prefab을 다시 요청하면 실패한다.
	const bool markedAsLoading = loadingPrefabs.insert(cacheKey).second;
	if (!markedAsLoading)
	{
		Log::Write(LogLevel::Error, "AssetManager", std::format("{}: prefab instance cycle", relativePath));
		return nullptr;
	}

	// glTF는 그 모델을 그대로 Prefab으로 만들고, 그 밖의 파일은 Prefab 파일로 읽는다.
	// Apply가 같은 규칙으로 모델 원본에 쓰기를 거절하도록 IsModelPrefabPath 하나로 판단한다.
	std::optional<Prefab> objects;
	if (IsModelPrefabPath(cacheKey))
	{
		const std::shared_ptr<const Model> model = LoadModel(relativePath);
		if (model != nullptr)
		{
			objects = CreateModelPrefab(model, {});
		}
		else
		{
			Log::Write(LogLevel::Error, "AssetManager", std::format("{}: could not load the model", relativePath));
		}
	}
	else
	{
		objects = LoadPrefabFile(absolutePath, *this);
		// 파일 안의 인스턴스를 펼쳐 캐시에는 일반 객체만 둔다. 놓기(InstantiatePrefab)는 펼친 결과만 받는다.
		if (objects.has_value() && !ExpandPrefab(*objects, *this, relativePath))
		{
			objects.reset();
		}
	}
	loadingPrefabs.erase(cacheKey);
	// 실패 이유는 위 로그나 CreateModelPrefab, LoadPrefabFile, ExpandPrefabInstances가 로그로 남긴다.
	if (!objects.has_value()) { return nullptr; }

	// 놓은 인스턴스가 원본을 다시 찾을 경로다. Model 경로처럼 정리하고 구분자를 /로 맞춘다.
	const std::u8string prefabPathUtf8 = std::filesystem::path(std::u8string(relativePath.begin(), relativePath.end())).lexically_normal().generic_u8string();
	objects->path.assign(prefabPathUtf8.begin(), prefabPathUtf8.end());

	std::shared_ptr<const Prefab> result = std::make_shared<const Prefab>(std::move(*objects));
	prefabs.emplace(cacheKey, result);

	return result;
}

bool AssetManager::UnloadAssetFile(std::string_view relativePath)
{
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(relativePath);
	if (!resolved.has_value()) { return false; }
	const std::string& fileKey = resolved->cacheKey;

	// 1) 이 파일로 만든 캐시다. 텍스처는 형식마다 하나씩이고, 그 텍스처로 만든 발광 텍스처도 함께 버린다.
	models.erase(fileKey);
	textureCubes.erase(fileKey);
	audioClips.erase(fileKey);
	textureSprites.erase(fileKey);
	bakedEnvironments.erase(fileKey);
	failedBakedEnvironments.erase(fileKey);
	std::unordered_set<std::uint64_t> removedTextureIDs;
	std::erase_if(textures, [&](const auto& entry)
	{
		if (entry.first.first != fileKey) { return false; }
		removedTextureIDs.insert(entry.second->GetInstanceID());
		return true;
	});
	std::erase_if(materialTextures, [&](const auto& entry) { return entry.first.first == fileKey; });
	std::erase_if(emissiveTextures, [&](const auto& entry) { return removedTextureIDs.contains(entry.first.sourceInstanceID); });
	std::erase_if(ormTextures, [&](const auto& entry) { return entry.first.first == fileKey || entry.first.second == fileKey; });

	// 2) 다른 파일을 담아 만든 캐시다. 무엇을 담았는지 기록하지 않으므로 모두 버린다. 다시 만들 때 담긴 모델과 텍스처는 위 캐시에서 다시 쓴다.
	// 시퀀스는 다른 파일의 애니메이션 클립을 쥐므로 여기에 둔다.
	materialFiles.clear();
	sequences.clear();
	particleEffects.clear();
	spriteAtlases.clear();
	prefabs.clear();
	widgetTrees.clear();

	// 3) Missing 객체는 내용이 없으므로 모두 버려, 다음 읽기에서 파일을 다시 찾게 한다.
	missingAssets.clear();
	return true;
}

namespace
{
	/** 경로의 마지막 조각(하위 이름 또는 파일 이름)을 Missing 객체의 표시용 이름으로 쓴다. */
	std::string MakeMissingAssetName(std::string_view path)
	{
		const std::size_t cut = path.find_last_of("|/\\");
		return std::string(cut == std::string_view::npos ? path : path.substr(cut + 1));
	}

	/** 내용이 빈 AssetType 객체를 만든다. 생성자 모양이 다른 타입은 빈 값을 넘긴다. */
	template <typename AssetType>
	std::shared_ptr<AssetType> CreateEmptyAsset(std::string name, std::string path)
	{
		if constexpr (std::is_same_v<AssetType, Material>)
		{
			return std::make_shared<Material>(std::move(name), std::move(path), MaterialParameters{});
		}
		else if constexpr (std::is_same_v<AssetType, AudioClip>)
		{
			return std::make_shared<AudioClip>(std::move(name), std::move(path), std::vector<float>{}, 0u, 0u);
		}
		else if constexpr (std::is_same_v<AssetType, ParticleEffect>)
		{
			return std::make_shared<ParticleEffect>(std::move(name), std::move(path), ParticleSettings{}, nullptr);
		}
		else if constexpr (std::is_same_v<AssetType, Font>)
		{
			return std::make_shared<Font>(std::move(name), std::move(path), std::vector<std::byte>{});
		}
		else if constexpr (std::is_same_v<AssetType, WidgetTree>)
		{
			return std::make_shared<WidgetTree>(std::move(name), std::move(path), WidgetNodeData{});
		}
		else if constexpr (std::is_same_v<AssetType, Sprite>)
		{
			return std::make_shared<Sprite>(std::move(name), std::move(path), nullptr, Vector2{ 0.0f, 0.0f }, Vector2{ 0.0f, 0.0f });
		}
		else if constexpr (std::is_same_v<AssetType, Sequence>)
		{
			return std::make_shared<Sequence>(std::move(name), std::move(path), SequenceData{});
		}
		else
		{
			return std::make_shared<AssetType>(std::move(name), std::move(path));
		}
	}
}

template <typename AssetType>
std::shared_ptr<const AssetType> AssetManager::GetMissingAsset(std::string_view path, std::optional<TextureColorSpace> textureColorSpace)
{
	constexpr bool isTexture2D = std::is_same_v<AssetType, Texture2D>;
	if constexpr (isTexture2D)
	{
		if (!textureColorSpace.has_value()) { return nullptr; }
	}

	// 다른 캐시와 같은 키를 써서 표기만 다른 경로도 같은 객체로 모은다. 하위 에셋은 파일 부분만 정리하고 하위 이름을 붙인다.
	const std::optional<std::pair<std::string_view, std::string_view>> parts = Paths::SplitSubAssetPath(path);
	const std::optional<ResolvedAssetPath> resolved = ResolveAssetPath(parts.has_value() ? parts->first : path);
	if (!resolved.has_value()) { return nullptr; }
	std::string key = parts.has_value() ? std::format("{}|{}", resolved->cacheKey, parts->second) : resolved->cacheKey;

	const std::optional<TextureColorSpace> keyColorSpace = isTexture2D ? textureColorSpace : std::nullopt;
	auto cacheKey = std::make_tuple(std::type_index(typeid(AssetType)), std::move(key), keyColorSpace);
	if (const auto found = missingAssets.find(cacheKey); found != missingAssets.end())
	{
		// 키에 타입이 들어 있으므로 캐시한 객체는 AssetType이다.
		return std::static_pointer_cast<const AssetType>(found->second);
	}

	std::shared_ptr<AssetType> created = CreateEmptyAsset<AssetType>(MakeMissingAssetName(path), std::string(path));
	if constexpr (isTexture2D)
	{
		if (!created->InitializeMissing(*textureColorSpace)) { return nullptr; }
	}
	else
	{
		created->MarkMissing();
	}

	Log::Write(LogLevel::Warning, "AssetManager", std::format("Missing asset '{}': the reference is kept without content", path));
	missingAssets.emplace(std::move(cacheKey), created);
	return created;
}

// 템플릿 본문을 이 파일에 두므로, 저장할 수 있는 11개 타입만 여기서 만든다.
template std::shared_ptr<const StaticMesh> AssetManager::GetMissingAsset<StaticMesh>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Material> AssetManager::GetMissingAsset<Material>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Texture2D> AssetManager::GetMissingAsset<Texture2D>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const TextureCube> AssetManager::GetMissingAsset<TextureCube>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Model> AssetManager::GetMissingAsset<Model>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const AudioClip> AssetManager::GetMissingAsset<AudioClip>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const ParticleEffect> AssetManager::GetMissingAsset<ParticleEffect>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Font> AssetManager::GetMissingAsset<Font>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const WidgetTree> AssetManager::GetMissingAsset<WidgetTree>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Sprite> AssetManager::GetMissingAsset<Sprite>(std::string_view, std::optional<TextureColorSpace>);
template std::shared_ptr<const Sequence> AssetManager::GetMissingAsset<Sequence>(std::string_view, std::optional<TextureColorSpace>);

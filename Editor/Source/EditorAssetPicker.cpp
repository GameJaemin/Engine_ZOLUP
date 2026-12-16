#include "EditorAssetPicker.h"

#include "Animation/Sequence.h"
#include "AssetManager.h"
#include "AssetReference.h"
#include "Audio/AudioClip.h"
#include "Core/Log.h"
#include "Font.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Renderer/ParticleEffect.h"
#include "Texture/Sprite.h"
#include "Texture/SpriteAtlas.h"
#include "Texture/Texture2D.h"
#include "Texture/TextureCube.h"
#include "Texture/TexturePixelData.h"
#include "UI/WidgetTree.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <typeinfo>
#include <utility>
#include <vector>

namespace
{
	// 팝업 ID다. 행마다 호출하는 쪽이 PushID로 구분하므로 이름은 하나로 둔다.
	constexpr const char* PopupID = "AssetPicker";

	struct ModelFileEntry
	{
		// 저장소 루트 기준 UTF-8 경로이며 구분자는 /다. LoadModel과 메시 경로의 앞부분에 그대로 쓴다.
		std::string path;
		// 펼쳤을 때 불러온 모델이다. 소유하지 않는다(AssetManager가 소유). 비어 있으면 아직 불러오지 않았다.
		std::weak_ptr<const Model> model;
		// LoadModel은 실패를 캐시하지 않으므로, 실패한 파일을 매 프레임 다시 읽지 않으려고 기록한다.
		bool loadFailed = false;
	};

	// ImGui 팝업은 한 번에 하나만 열리므로 상태도 하나만 둔다. 팝업을 열 때 다시 채운다.
	std::vector<ModelFileEntry> modelFiles;
	// PickAssetFile 팝업에 보여 줄 파일 경로다. 팝업을 열 때 다시 채운다.
	std::vector<std::string> assetFiles;
	// 재질 팝업에 보여 줄 .material.json 파일 경로다. 팝업을 열 때 다시 채운다.
	std::vector<std::string> materialFiles;
	// 텍스처 팝업에 보여 줄 .png 파일 경로다. 팝업을 열 때 다시 채운다.
	std::vector<std::string> textureFiles;

	struct SpriteAtlasFileEntry
	{
		// 저장소 루트 기준 UTF-8 경로이며 구분자는 /다. LoadSpriteAtlas와 스프라이트 경로의 앞부분에 그대로 쓴다.
		std::string path;
		// 펼쳤을 때 불러온 아틀라스다. 소유하지 않는다(AssetManager가 소유). 비어 있으면 아직 불러오지 않았다.
		std::weak_ptr<const SpriteAtlas> atlas;
		// LoadSpriteAtlas는 실패를 캐시하지 않으므로, 실패한 파일을 매 프레임 다시 읽지 않으려고 기록한다.
		bool loadFailed = false;
	};

	// Sprite 팝업에 보여 줄 아틀라스 파일과 .png 파일이다. 팝업을 열 때 다시 채운다.
	std::vector<SpriteAtlasFileEntry> spriteAtlasFiles;
	std::vector<std::string> spriteImageFiles;

	// 에셋을 찾는 기본 폴더다.
	constexpr std::array<const char*, 2> ContentFolders = { "Game/Content", "Engine/Content" };
	// 쓸 수 있는 폰트가 에디터 폴더에만 있고 게임 코드도 그 폰트를 쓴다. 폰트를 Engine/Content로 옮기면 Editor/Content를 뺀다.
	constexpr std::array<const char*, 3> FontFolders = { "Game/Content", "Engine/Content", "Editor/Content" };

	/**
	 * folders(저장소 루트 기준) 아래에서 이름이 extensions 중 하나(소문자, 점 포함)로 끝나는 파일을 저장소 루트 기준 경로로 찾아 경로순으로 돌려준다.
	 * 읽지 못한 폴더는 로그를 남기고 건너뛴다.
	 */
	std::vector<std::string> FindContentFiles(std::initializer_list<std::string_view> extensions, std::span<const char* const> folders)
	{
		std::vector<std::string> found;
		std::filesystem::path root;
		if (!Paths::GetRootDirectory(root)) { return found; }

		for (const char* contentFolder : folders)
		{
			std::error_code error;
			std::filesystem::recursive_directory_iterator iterator(root / contentFolder, error);
			const std::filesystem::recursive_directory_iterator end;
			for (; !error && iterator != end; iterator.increment(error))
			{
				if (!iterator->is_regular_file(error)) { continue; }

				// 저장소 루트 기준 UTF-8 경로(구분자 /)로 바꾼다.
				const std::u8string relative = iterator->path().lexically_relative(root).generic_u8string();
				std::string path(relative.begin(), relative.end());

				// 확장자 대소문자는 Content Browser와 같은 기준(MakeAssetKey)으로 비교한다.
				const std::string key = Paths::MakeAssetKey(path);
				if (std::ranges::any_of(extensions, [&key](std::string_view extension) { return key.ends_with(extension); })) { found.push_back(std::move(path)); }
			}

			if (error) { Log::Write(LogLevel::Warning, "AssetPicker", std::format("Failed to read {}: {}", contentFolder, error.message())); }
		}

		std::sort(found.begin(), found.end());
		return found;
	}

	/** Game/Content와 Engine/Content 아래에서 이름이 extension으로 끝나는 파일을 찾는다. */
	std::vector<std::string> FindContentFiles(std::string_view extension)
	{
		return FindContentFiles({ extension }, ContentFolders);
	}

	// Missing 에셋 칸의 글자색이다.
	constexpr ImVec4 MissingTextColor(1.0f, 0.4f, 0.4f, 1.0f);

	/** 다음 선택 목록 창의 높이를 제한한다. 최대 높이는 배율 100% 기준 400픽셀에 모니터 DPI 배율을 곱한다. */
	void LimitNextListHeight()
	{
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, 400.0f * ImGui::GetStyle().FontScaleDpi));
	}

	/**
	 * 에셋 칸의 글자다. 없으면 "없음", Missing이면 "Missing: 경로", 그 밖에는 "이름 (경로)"다.
	 * 이름 없는 메시도 있어 경로를 함께 보여 준다.
	 */
	std::string MakeAssetLabel(const Asset* asset)
	{
		if (asset == nullptr) { return "없음"; }
		if (asset->IsMissing()) { return std::format("Missing: {}", asset->GetPath()); }
		return std::format("{} ({})", asset->GetName(), asset->GetPath());
	}

	/** 에셋 칸 버튼을 칸 너비로 그리고, 눌렸으면 true를 반환한다. Missing이면 붉은 글자로 그리고 이유를 툴팁으로 보여 준다. */
	bool DrawAssetButton(const Asset* asset)
	{
		const bool isMissing = asset != nullptr && asset->IsMissing();
		if (isMissing) { ImGui::PushStyleColor(ImGuiCol_Text, MissingTextColor); }
		const bool pressed = ImGui::Button(MakeAssetLabel(asset).c_str(), ImVec2(-FLT_MIN, 0.0f));
		if (isMissing)
		{
			ImGui::PopStyleColor();
			ImGui::SetItemTooltip("파일이나 하위 에셋을 찾지 못했습니다. 경로는 저장할 때 그대로 남습니다. 파일을 되돌린 뒤 콘텐츠 브라우저에서 그 파일을 우클릭해 Reimport하면 연결됩니다. 다른 에셋을 고르면 바뀝니다.");
		}
		return pressed;
	}

	/** 메시 칸을 버튼으로 그리고, 팝업에서 glTF 파일과 그 안의 메시를 고르면 edited를 바꾸고 true를 반환한다. */
	bool PickStaticMesh(AssetReference& edited)
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		if (DrawAssetButton(current.get()))
		{
			modelFiles.clear();
			for (std::string& path : FindContentFiles(".gltf")) { modelFiles.push_back(ModelFileEntry{ std::move(path) }); }
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		LimitNextListHeight();
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		// 팝업 안의 Selectable은 누르면 팝업을 닫는다(ImGui 기본 동작).
		if (ImGui::Selectable("없음", current == nullptr))
		{
			edited = AssetReference(std::shared_ptr<const StaticMesh>());
			changed = true;
		}

		// 현재 메시가 든 파일은 팝업을 처음 열 때 펼쳐 둔다.
		std::string_view currentFile;
		if (current != nullptr)
		{
			const std::optional<std::pair<std::string_view, std::string_view>> split = Paths::SplitSubAssetPath(current->GetPath());
			if (split.has_value()) { currentFile = split->first; }
		}
		const bool appearing = ImGui::IsWindowAppearing();

		for (ModelFileEntry& file : modelFiles)
		{
			if (appearing && file.path == currentFile) { ImGui::SetNextItemOpen(true); }
			if (!ImGui::TreeNode(file.path.c_str())) { continue; }

			std::shared_ptr<const Model> model = file.model.lock();
			if (model == nullptr && !file.loadFailed)
			{
				// 펼쳐서 보일 때만 불러온다. 실패 이유는 LoadModel이 로그로 남긴다.
				model = AssetManager::Get().LoadModel(file.path);
				file.model = model;
				file.loadFailed = model == nullptr;
			}

			if (model == nullptr)
			{
				ImGui::TextDisabled("불러오지 못했습니다.");
			}
			else
			{
				for (std::size_t index = 0; index < model->meshes.size(); ++index)
				{
					const std::shared_ptr<const StaticMesh>& mesh = model->meshes[index];
					const std::string meshLabel = std::format("[{}] {}", index, mesh->GetName());
					if (ImGui::Selectable(meshLabel.c_str(), mesh == current))
					{
						edited = AssetReference(mesh);
						changed = true;
					}
				}
			}

			ImGui::TreePop();
		}

		ImGui::EndPopup();
		return changed;
	}

	/**
	 * 에셋 칸을 버튼으로 그리고, 팝업에서 folders 아래의 extensions 파일을 고르면 load로 불러와 edited를 바꾸고 true를 반환한다.
	 * load가 빈 참조를 돌려주면(실패 이유는 로더가 로그로 남김) 바꾸지 않는다.
	 */
	bool PickAssetFile(AssetReference& edited, std::initializer_list<std::string_view> extensions, std::span<const char* const> folders, AssetReference (*load)(const std::string& path))
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		if (DrawAssetButton(current.get()))
		{
			assetFiles = FindContentFiles(extensions, folders);
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		LimitNextListHeight();
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		if (ImGui::Selectable("없음", current == nullptr))
		{
			edited = AssetReference(edited.GetType());
			changed = true;
		}

		for (const std::string& path : assetFiles)
		{
			// 이미 지정된 파일을 다시 누르면 바꾸지 않는다.
			const bool isCurrent = current != nullptr && current->GetPath() == path;
			if (!ImGui::Selectable(path.c_str(), isCurrent) || isCurrent) { continue; }

			// 고른 파일만 불러온다.
			AssetReference loaded = load(path);
			if (loaded.GetAsset() == nullptr) { continue; }
			edited = std::move(loaded);
			changed = true;
		}

		ImGui::EndPopup();
		return changed;
	}

	/** glTF 파일 트리를 그리고, 펼친 파일의 재질(기본 재질은 마지막)을 고르면 그 재질을 반환한다. currentPath가 든 파일은 처음 열 때 펼친다. */
	std::shared_ptr<const Material> DrawModelMaterialTree(std::string_view currentPath)
	{
		std::string_view currentFile;
		const std::optional<std::pair<std::string_view, std::string_view>> split = Paths::SplitSubAssetPath(currentPath);
		if (split.has_value()) { currentFile = split->first; }
		const bool appearing = ImGui::IsWindowAppearing();

		std::shared_ptr<const Material> chosen;
		for (ModelFileEntry& file : modelFiles)
		{
			if (appearing && file.path == currentFile) { ImGui::SetNextItemOpen(true); }
			if (!ImGui::TreeNode(file.path.c_str())) { continue; }

			std::shared_ptr<const Model> model = file.model.lock();
			if (model == nullptr && !file.loadFailed)
			{
				// 펼쳐서 보일 때만 불러온다. 실패 이유는 LoadModel이 로그로 남긴다.
				model = AssetManager::Get().LoadModel(file.path);
				file.model = model;
				file.loadFailed = model == nullptr;
			}

			if (model == nullptr)
			{
				ImGui::TextDisabled("불러오지 못했습니다.");
			}
			else
			{
				// glTF 재질 목록 순서이고, 기본 재질이 있으면 마지막에 둔다.
				std::vector<std::shared_ptr<const Material>> materials = model->materials;
				if (model->defaultMaterial != nullptr) { materials.push_back(model->defaultMaterial); }

				for (std::size_t index = 0; index < materials.size(); ++index)
				{
					const std::shared_ptr<const Material>& material = materials[index];
					const std::string materialLabel = std::format("[{}] {}", index, material->GetName());
					if (ImGui::Selectable(materialLabel.c_str(), material->GetPath() == currentPath)) { chosen = material; }
				}
			}

			ImGui::TreePop();
		}

		return chosen;
	}

	/** 재질 칸을 버튼으로 그리고, 팝업에서 재질 파일이나 glTF 재질을 고르면 edited를 바꾸고 true를 반환한다. */
	bool PickMaterial(AssetReference& edited)
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		if (DrawAssetButton(current.get()))
		{
			materialFiles = FindContentFiles(".material.json");
			modelFiles.clear();
			for (std::string& path : FindContentFiles(".gltf")) { modelFiles.push_back(ModelFileEntry{ std::move(path) }); }
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		LimitNextListHeight();
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		// 덮어쓰기 해제다. 컴포넌트는 메시에 지정된 재질로 그린다.
		if (ImGui::Selectable("없음 (메시 재질 사용)", current == nullptr))
		{
			edited = AssetReference(std::shared_ptr<const Material>());
			changed = true;
		}

		ImGui::SeparatorText("재질 파일");
		for (const std::string& path : materialFiles)
		{
			// 이미 지정된 파일을 다시 누르면 바꾸지 않는다.
			const bool isCurrent = current != nullptr && current->GetPath() == path;
			if (!ImGui::Selectable(path.c_str(), isCurrent) || isCurrent) { continue; }

			// 고른 파일만 불러온다. 실패 이유는 LoadMaterial이 로그로 남긴다.
			std::shared_ptr<const Material> material = AssetManager::Get().LoadMaterial(path);
			if (material == nullptr) { continue; }
			edited = AssetReference(std::move(material));
			changed = true;
		}

		ImGui::SeparatorText("모델 재질");
		// 현재 재질이 든 파일은 팝업을 처음 열 때 펼쳐 둔다.
		if (std::shared_ptr<const Material> chosen = DrawModelMaterialTree(current != nullptr ? current->GetPath() : std::string_view()))
		{
			edited = AssetReference(std::move(chosen));
			changed = true;
		}

		ImGui::EndPopup();
		return changed;
	}

	/** Sprite 칸을 버튼으로 그리고, 팝업에서 아틀라스 칸이나 .png를 고르면 edited를 바꾸고 true를 반환한다. */
	bool PickSprite(AssetReference& edited)
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		if (DrawAssetButton(current.get()))
		{
			spriteAtlasFiles.clear();
			for (std::string& path : FindContentFiles(".spriteatlas.json")) { spriteAtlasFiles.push_back(SpriteAtlasFileEntry{ std::move(path) }); }
			spriteImageFiles = FindContentFiles(".png");
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		LimitNextListHeight();
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		if (ImGui::Selectable("없음", current == nullptr))
		{
			edited = AssetReference(std::shared_ptr<const Sprite>());
			changed = true;
		}

		// 그림 파일이 많아 아틀라스가 묻히지 않도록 아틀라스를 먼저 둔다.
		ImGui::SeparatorText("아틀라스");
		// 현재 칸이 든 아틀라스는 팝업을 처음 열 때 펼쳐 둔다. Missing이어도 경로로 찾는다.
		std::string_view currentFile;
		if (current != nullptr)
		{
			const std::optional<std::pair<std::string_view, std::string_view>> split = Paths::SplitSubAssetPath(current->GetPath());
			if (split.has_value()) { currentFile = split->first; }
		}
		const bool appearing = ImGui::IsWindowAppearing();

		for (SpriteAtlasFileEntry& file : spriteAtlasFiles)
		{
			if (appearing && file.path == currentFile) { ImGui::SetNextItemOpen(true); }
			if (!ImGui::TreeNode(file.path.c_str())) { continue; }

			std::shared_ptr<const SpriteAtlas> atlas = file.atlas.lock();
			if (atlas == nullptr && !file.loadFailed)
			{
				// 펼쳐서 보일 때만 불러온다. 실패 이유는 LoadSpriteAtlas가 로그로 남긴다.
				atlas = AssetManager::Get().LoadSpriteAtlas(file.path);
				file.atlas = atlas;
				file.loadFailed = atlas == nullptr;
			}

			if (atlas == nullptr)
			{
				ImGui::TextDisabled("불러오지 못했습니다.");
			}
			else
			{
				for (const std::shared_ptr<const Sprite>& sprite : atlas->sprites)
				{
					if (ImGui::Selectable(sprite->GetName().c_str(), sprite == current))
					{
						edited = AssetReference(sprite);
						changed = true;
					}
				}
			}

			ImGui::TreePop();
		}

		ImGui::SeparatorText("그림");
		for (const std::string& path : spriteImageFiles)
		{
			// 이미 지정된 파일을 다시 누르면 바꾸지 않는다.
			const bool isCurrent = current != nullptr && current->GetPath() == path;
			if (!ImGui::Selectable(path.c_str(), isCurrent) || isCurrent) { continue; }

			// 고른 파일만 불러온다. 실패 이유는 LoadSprite가 로그로 남긴다.
			std::shared_ptr<const Sprite> sprite = AssetManager::Get().LoadSprite(path);
			if (sprite == nullptr) { continue; }
			edited = AssetReference(std::move(sprite));
			changed = true;
		}

		ImGui::EndPopup();
		return changed;
	}
}

bool PickAsset(AssetReference& edited)
{
	if (edited.GetType() == typeid(StaticMesh)) { return PickStaticMesh(edited); }
	// 큰 .hdr은 큐브로 바꾸는 동안 에디터가 잠깐 멈춘다.
	if (edited.GetType() == typeid(TextureCube)) { return PickAssetFile(edited, { ".hdr" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadTextureCube(path)); }); }
	if (edited.GetType() == typeid(AudioClip)) { return PickAssetFile(edited, { ".wav" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadAudioClip(path)); }); }
	if (edited.GetType() == typeid(ParticleEffect)) { return PickAssetFile(edited, { ".particle.json" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadParticleEffect(path)); }); }
	// 선택기는 필드가 원하는 형식을 모르므로 색 이미지(sRGB)로 불러온다. UI 이미지와 파티클 텍스처가 색 이미지다.
	if (edited.GetType() == typeid(Texture2D)) { return PickAssetFile(edited, { ".png" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadTexture2D(path, TextureFormat::RGBA8SRGB)); }); }
	if (edited.GetType() == typeid(Font)) { return PickAssetFile(edited, { ".ttf", ".otf" }, FontFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadFont(path)); }); }
	if (edited.GetType() == typeid(WidgetTree)) { return PickAssetFile(edited, { ".widget.json" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadWidgetTree(path)); }); }
	if (edited.GetType() == typeid(Sequence)) { return PickAssetFile(edited, { ".sequence.json" }, ContentFolders, [](const std::string& path) { return AssetReference(AssetManager::Get().LoadSequence(path)); }); }
	if (edited.GetType() == typeid(Material)) { return PickMaterial(edited); }
	if (edited.GetType() == typeid(Sprite)) { return PickSprite(edited); }

	// 아직 고르는 창이 없는 타입은 지정 여부만 읽기 전용으로 보여 준다.
	const Asset* asset = edited.GetAsset().get();
	if (asset != nullptr && asset->IsMissing()) { ImGui::TextColored(MissingTextColor, "%s", MakeAssetLabel(asset).c_str()); }
	else { ImGui::TextDisabled("%s", asset != nullptr ? "할당됨" : "없음"); }
	return false;
}

bool PickBaseMaterial(std::string_view currentPath, std::optional<std::string>& outPath)
{
	const std::string label = currentPath.empty() ? std::string("없음") : std::string(currentPath);

	if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0.0f)))
	{
		modelFiles.clear();
		for (std::string& path : FindContentFiles(".gltf")) { modelFiles.push_back(ModelFileEntry{ std::move(path) }); }
		ImGui::OpenPopup(PopupID);
	}

	// 목록이 길면 스크롤하도록 높이를 제한한다.
	LimitNextListHeight();
	if (!ImGui::BeginPopup(PopupID)) { return false; }

	bool chosen = false;
	if (ImGui::Selectable("없음 (기본값)", currentPath.empty()))
	{
		outPath.reset();
		chosen = true;
	}

	// 재질 파일은 base로 걸 수 없으므로 glTF 재질만 보여 준다.
	ImGui::SeparatorText("모델 재질");
	if (const std::shared_ptr<const Material> material = DrawModelMaterialTree(currentPath))
	{
		outPath = material->GetPath();
		chosen = true;
	}

	ImGui::EndPopup();
	return chosen;
}

bool PickTextureFile(const Texture2D* current, const char* noneLabel, std::optional<std::string>& outPath)
{
	// glTF ORM과 발광처럼 불러올 때 합쳐 만든 텍스처는 파일 경로가 없다.
	const std::string label = current == nullptr ? std::string("없음") : current->GetPath().empty() ? std::string("(합성 텍스처)") : current->GetPath();

	if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0.0f)))
	{
		textureFiles = FindContentFiles(".png");
		ImGui::OpenPopup(PopupID);
	}

	// 목록이 길면 스크롤하도록 높이를 제한한다.
	LimitNextListHeight();
	if (!ImGui::BeginPopup(PopupID)) { return false; }

	bool chosen = false;
	if (ImGui::Selectable(noneLabel))
	{
		outPath.reset();
		chosen = true;
	}
	ImGui::Separator();

	for (const std::string& path : textureFiles)
	{
		// 이미 지정된 파일을 다시 누르면 바꾸지 않는다.
		const bool isCurrent = current != nullptr && current->GetPath() == path;
		if (!ImGui::Selectable(path.c_str(), isCurrent) || isCurrent) { continue; }
		outPath = path;
		chosen = true;
	}

	ImGui::EndPopup();
	return chosen;
}

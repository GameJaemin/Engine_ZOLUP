#include "EditorAssetPicker.h"

#include "AssetManager.h"
#include "AssetReference.h"
#include "Core/Log.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Texture/TextureCube.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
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
	// 큐브 팝업에 보여 줄 .hdr 파일 경로다. 팝업을 열 때 다시 채운다.
	std::vector<std::string> cubeFiles;

	/** Game/Content와 Engine/Content 아래에서 이름이 extension(소문자, 점 포함)으로 끝나는 파일을 저장소 루트 기준 경로로 찾아 경로순으로 돌려준다. 읽지 못한 폴더는 로그를 남기고 건너뛴다. */
	std::vector<std::string> FindContentFiles(std::string_view extension)
	{
		std::vector<std::string> found;
		std::filesystem::path root;
		if (!Paths::GetRootDirectory(root)) { return found; }

		for (const char* contentFolder : { "Game/Content", "Engine/Content" })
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
				if (Paths::MakeAssetKey(path).ends_with(extension)) { found.push_back(std::move(path)); }
			}

			if (error) { Log::Write(LogLevel::Warning, "AssetPicker", std::format("Failed to read {}: {}", contentFolder, error.message())); }
		}

		std::sort(found.begin(), found.end());
		return found;
	}

	/** 메시 칸을 버튼으로 그리고, 팝업에서 glTF 파일과 그 안의 메시를 고르면 edited를 바꾸고 true를 반환한다. */
	bool PickStaticMesh(AssetReference& edited)
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		// 이름 없는 메시도 있으므로 경로를 함께 보여 준다.
		const std::string label = current == nullptr ? std::string("None") : std::format("{} ({})", current->GetName(), current->GetPath());

		if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0.0f)))
		{
			modelFiles.clear();
			for (std::string& path : FindContentFiles(".gltf")) { modelFiles.push_back(ModelFileEntry{ std::move(path) }); }
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, 400.0f));
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		// 팝업 안의 Selectable은 누르면 팝업을 닫는다(ImGui 기본 동작).
		if (ImGui::Selectable("None", current == nullptr))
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
				ImGui::TextDisabled("Failed to load");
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

	/** 큐브 칸을 버튼으로 그리고, 팝업에서 .hdr 파일을 고르면 불러와 edited를 바꾸고 true를 반환한다. */
	bool PickTextureCube(AssetReference& edited)
	{
		const std::shared_ptr<const Asset>& current = edited.GetAsset();
		const std::string label = current == nullptr ? std::string("None") : std::format("{} ({})", current->GetName(), current->GetPath());

		if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0.0f)))
		{
			cubeFiles = FindContentFiles(".hdr");
			ImGui::OpenPopup(PopupID);
		}

		// 목록이 길면 스크롤하도록 높이를 제한한다.
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, 400.0f));
		if (!ImGui::BeginPopup(PopupID)) { return false; }

		bool changed = false;
		if (ImGui::Selectable("None", current == nullptr))
		{
			edited = AssetReference(std::shared_ptr<const TextureCube>());
			changed = true;
		}

		for (const std::string& path : cubeFiles)
		{
			// 이미 지정된 파일을 다시 누르면 바꾸지 않는다.
			const bool isCurrent = current != nullptr && current->GetPath() == path;
			if (!ImGui::Selectable(path.c_str(), isCurrent) || isCurrent) { continue; }

			// 고른 파일만 불러온다. 큰 .hdr은 큐브로 바꾸는 동안 에디터가 잠깐 멈춘다. 실패 이유는 로더가 로그로 남긴다.
			std::shared_ptr<const TextureCube> cube = AssetManager::Get().LoadTextureCube(path);
			if (cube == nullptr) { continue; }
			edited = AssetReference(std::move(cube));
			changed = true;
		}

		ImGui::EndPopup();
		return changed;
	}
}

bool PickAsset(AssetReference& edited)
{
	if (edited.GetType() == typeid(StaticMesh)) { return PickStaticMesh(edited); }
	if (edited.GetType() == typeid(TextureCube)) { return PickTextureCube(edited); }

	// 아직 고르는 창이 없는 타입은 지정 여부만 읽기 전용으로 보여 준다.
	ImGui::TextDisabled("%s", edited.GetAsset() != nullptr ? "Assigned" : "None");
	return false;
}

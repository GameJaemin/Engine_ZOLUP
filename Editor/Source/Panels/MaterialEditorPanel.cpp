#include "MaterialEditorPanel.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "EditorAssetPicker.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Renderer/MaterialFile.h"

#include <imgui.h>

#include <filesystem>
#include <string_view>
#include <utility>

namespace
{
	constexpr const char* WindowName = "Material Editor";
}

void MaterialEditorPanel::Open(const std::string& relativePath)
{
	// 실패 이유는 LoadMaterial이 남긴다.
	std::shared_ptr<const Material> opened = AssetManager::Get().LoadMaterial(relativePath);
	if (!IsAssetUsable(opened))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not open material: " + relativePath);
		return;
	}

	material = std::move(opened);
	basePathCache.reset();
	shouldFocusWindow = true;
}

void MaterialEditorPanel::Draw()
{
	if (material == nullptr) { return; }

	if (shouldFocusWindow)
	{
		ImGui::SetNextWindowFocus();
		shouldFocusWindow = false;
	}

	// 제목에 파일을 보이되, ### 뒤의 이름으로 창 위치와 크기를 파일과 상관없이 기억한다.
	const std::string title = std::string(WindowName) + " - " + material->GetPath() + "###MaterialEditor";
	ImGui::SetNextWindowSize(ImVec2{ 420.0f, 220.0f }, ImGuiCond_FirstUseEver);
	bool isOpen = true;
	const bool isVisible = ImGui::Begin(title.c_str(), &isOpen);
	if (!isOpen)
	{
		ImGui::End();
		material.reset();
		return;
	}
	if (!isVisible)
	{
		ImGui::End();
		return;
	}

	// 칸 이름, 지금 텍스처, 재질 파일 항목이다.
	struct TextureSlot
	{
		const char* label;
		const Texture2D* current;
		std::optional<std::string> MaterialFileDefinition::* path;
	};
	const MaterialParameters& parameters = material->parameters;
	const TextureSlot slots[] = {
		{ "색상", parameters.baseColorTexture.get(), &MaterialFileDefinition::baseColorTexturePath },
		{ "노멀", parameters.normalTexture.get(), &MaterialFileDefinition::normalTexturePath },
		{ "ORM", parameters.ormTexture.get(), &MaterialFileDefinition::ormTexturePath },
		{ "발광", parameters.emissiveTexture.get(), &MaterialFileDefinition::emissiveTexturePath },
	};

	const std::optional<std::string>& currentBase = GetCachedBasePath();
	bool baseChosen = false;
	std::optional<std::string> chosenBase;
	const TextureSlot* chosenSlot = nullptr;
	std::optional<std::string> chosenPath;
	if (ImGui::BeginTable("MaterialTextures", 2, ImGuiTableFlags_SizingStretchProp))
	{
		ImGui::PushID("Base");
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Base");
		ImGui::TableSetColumnIndex(1);
		if (PickBaseMaterial(currentBase.has_value() ? std::string_view(*currentBase) : std::string_view(), chosenBase)) { baseChosen = true; }
		ImGui::PopID();

		for (const TextureSlot& slot : slots)
		{
			ImGui::PushID(slot.label);
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(slot.label);
			ImGui::TableSetColumnIndex(1);
			if (PickTextureFile(slot.current, "base 값 사용", chosenPath)) { chosenSlot = &slot; }
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	ImGui::End();
	if (!baseChosen && chosenSlot == nullptr) { return; }

	// 실패 이유는 읽기, 쓰기, 다시 읽기 함수가 남긴다.
	std::filesystem::path absolutePath;
	MaterialFileDefinition definition;
	if (!Paths::GetAbsolutePath(material->GetPath(), absolutePath) || !ReadMaterialFileDefinition(absolutePath, definition)) { return; }
	if (baseChosen) { definition.basePath = chosenBase; }
	else { definition.*(chosenSlot->path) = chosenPath; }
	if (!WriteMaterialFileDefinition(absolutePath, definition)) { return; }
	if (baseChosen) { basePathCache.emplace(chosenBase); }
	// 같은 객체의 값이 바뀌므로 이 재질을 쥔 곳은 다시 지정하지 않아도 다음 프레임부터 새 텍스처로 그린다.
	AssetManager::Get().ReloadMaterialFile(material->GetPath());
}

const std::optional<std::string>& MaterialEditorPanel::GetCachedBasePath()
{
	if (!basePathCache.has_value())
	{
		std::filesystem::path absolutePath;
		MaterialFileDefinition definition;
		if (Paths::GetAbsolutePath(material->GetPath(), absolutePath)) { ReadMaterialFileDefinition(absolutePath, definition); }
		basePathCache = definition.basePath;
	}
	return *basePathCache;
}

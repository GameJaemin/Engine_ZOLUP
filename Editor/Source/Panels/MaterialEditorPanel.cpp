#include "MaterialEditorPanel.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "EditorAssetPicker.h"
#include "FieldEditor.h"
#include "Renderer/FurMaterialFields.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Renderer/MaterialFile.h"

#include <imgui.h>

#include <cfloat>
#include <filesystem>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* WindowName = "Material Editor";

	/** GetFurMaterialFields의 원소 주소를 목록 순서대로 담는다. 원본 목록이 프로그램 끝까지 살아 있어 주소가 유효하다. */
	const std::vector<const FieldInfo<FurMaterialParameters>*>& GetFurMaterialFieldPointers()
	{
		static const std::vector<const FieldInfo<FurMaterialParameters>*> pointers = []
		{
			std::vector<const FieldInfo<FurMaterialParameters>*> result;
			for (const FieldInfo<FurMaterialParameters>& field : GetFurMaterialFields()) { result.push_back(&field); }
			return result;
		}();
		return pointers;
	}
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
	isFurEdited = false;
	shouldFocusWindow = true;
}

void MaterialEditorPanel::ReopenAfterAssetReload()
{
	if (material == nullptr) { return; }

	// 옛 객체를 놓기 전에 경로를 복사해 둔다. 실패 이유는 LoadMaterial이 남긴다.
	const std::string path = material->GetPath();
	std::shared_ptr<const Material> reloaded = AssetManager::Get().LoadMaterial(path);
	if (!IsAssetUsable(reloaded))
	{
		Log::Write(LogLevel::Warning, "Editor", "Closed the material editor because the material could not be reloaded: " + path);
		material.reset();
		return;
	}
	material = std::move(reloaded);
	// base 경로와 털 값 사본은 옛 파일 내용에서 왔으므로 새 객체에서 다시 채운다.
	basePathCache.reset();
	isFurEdited = false;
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
	// 처음 열 때 크기다. 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	const float dpi = ImGui::GetStyle().FontScaleDpi;
	ImGui::SetNextWindowSize(ImVec2{ 420.0f * dpi, 220.0f * dpi }, ImGuiCond_FirstUseEver);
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
	const bool isFur = parameters.shadingModel == MaterialShadingModel::Fur;
	// 모델이 쓰는 칸만 보인다. 두 모델 모두 색상 텍스처를 쓴다.
	std::vector<TextureSlot> slots = { { "색상", parameters.baseColorTexture.get(), &MaterialFileDefinition::baseColorTexturePath } };
	if (isFur)
	{
		slots.push_back({ "털 마스크", parameters.furMaskTexture.get(), &MaterialFileDefinition::furMaskTexturePath });
	}
	else
	{
		slots.push_back({ "노멀", parameters.normalTexture.get(), &MaterialFileDefinition::normalTexturePath });
		slots.push_back({ "ORM", parameters.ormTexture.get(), &MaterialFileDefinition::ormTexturePath });
		slots.push_back({ "발광", parameters.emissiveTexture.get(), &MaterialFileDefinition::emissiveTexturePath });
	}
	if (!isFurEdited) { editedFur = parameters.fur; }

	const std::optional<std::string>& currentBase = GetCachedBasePath();
	bool baseChosen = false;
	std::optional<std::string> chosenBase;
	const TextureSlot* chosenSlot = nullptr;
	std::optional<std::string> chosenPath;
	std::optional<MaterialShadingModel> chosenModel;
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

		ImGui::PushID("ShadingModel");
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Shading Model");
		ImGui::TableSetColumnIndex(1);
		ImGui::SetNextItemWidth(-FLT_MIN);
		int modelIndex = static_cast<int>(parameters.shadingModel);
		if (ImGui::Combo("##ShadingModel", &modelIndex, "DefaultLit\0Fur\0") && modelIndex != static_cast<int>(parameters.shadingModel))
		{
			chosenModel = static_cast<MaterialShadingModel>(modelIndex);
		}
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

	if (isFur)
	{
		ImGui::Separator();
		EditFieldList("FurFields", GetFurMaterialFieldPointers(), editedFur, nullptr, [this](const FieldInfo<FurMaterialParameters>&) { isFurEdited = true; }, [](std::string_view) {});
	}
	ImGui::End();

	// 드래그 중에는 쓰지 않고, 입력 칸을 모두 놓은 뒤 한 번 쓴다.
	const bool shouldWriteFur = isFurEdited && !ImGui::IsAnyItemActive();
	if (!baseChosen && chosenSlot == nullptr && !chosenModel.has_value() && !shouldWriteFur) { return; }
	if (shouldWriteFur)
	{
		isFurEdited = false;
		// 드래그 범위를 벗어나게 직접 입력한 값은 쓰지 않고 다음 프레임에 재질 값으로 되돌린다.
		if (const std::optional<std::string_view> invalidField = FindInvalidFurMaterialField(editedFur))
		{
			Log::Write(LogLevel::Warning, "Editor", std::format("Fur value '{}' is out of range and was not saved", *invalidField));
			return;
		}
	}

	// 실패 이유는 읽기, 쓰기, 다시 읽기 함수가 남긴다.
	std::filesystem::path absolutePath;
	MaterialFileDefinition definition;
	if (!Paths::GetAbsolutePath(material->GetPath(), absolutePath) || !ReadMaterialFileDefinition(absolutePath, definition)) { return; }
	if (baseChosen) { definition.basePath = chosenBase; }
	else if (chosenSlot != nullptr) { definition.*(chosenSlot->path) = chosenPath; }
	else if (chosenModel.has_value())
	{
		// DefaultLit은 항목을 쓰지 않는 기본값이다. Fur로 바꾸면 털 값을 기본값으로 채우고, 새 모델이 쓰지 않는 항목은 지운다.
		const bool toFur = *chosenModel == MaterialShadingModel::Fur;
		definition.shadingModel = toFur ? std::optional<MaterialShadingModel>(MaterialShadingModel::Fur) : std::nullopt;
		if (toFur && !definition.fur.has_value()) { definition.fur = FurMaterialParameters{}; }
		RemoveValuesUnusedByShadingModel(definition);
	}
	else { definition.fur = editedFur; }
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

#include "MaterialEditorPanel.h"

#include "AssetManager.h"
#include "AssetPreviewViewport.h"
#include "AssetReference.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/AABB.h"
#include "Core/Math/Transform.h"
#include "EditorAssetPicker.h"
#include "FieldEditor.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/FurMaterialFields.h"
#include "Paths.h"
#include "Renderer/Material.h"
#include "Renderer/MaterialFile.h"
#include "Renderer/ToonShadeFields.h"
#include "SubViewportImage.h"
#include "World.h"

#include <imgui.h>

#include <cfloat>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* WindowName = "Material Editor";
	// 반지름 50cm이고 원점이 중심인 구다. 고른 메시가 없을 때 이 파일의 첫 메시를 쓴다.
	constexpr const char* PreviewSpherePath = "Engine/Content/EditorMeshes/Sphere.gltf";

	/**
	 * path("모델경로|하위이름")의 메시다. 비었거나 찾지 못하면(이유는 LoadStaticMesh가 남김) 기본 구다.
	 * 구도 없으면 경고를 남기고 nullptr이다(읽지 못한 이유는 LoadModel이 남김). 캐시에 있으면 다시 읽지 않는다.
	 */
	std::shared_ptr<const StaticMesh> LoadPreviewMesh(const std::string& path)
	{
		if (!path.empty())
		{
			std::shared_ptr<const StaticMesh> mesh = AssetManager::Get().LoadStaticMesh(path);
			if (mesh != nullptr) { return mesh; }
			Log::Write(LogLevel::Warning, "Editor", "Material preview uses the sphere because the mesh is not available: " + path);
		}

		const std::shared_ptr<const Model> model = AssetManager::Get().LoadModel(PreviewSpherePath);
		if (model == nullptr || model->meshes.empty())
		{
			Log::Write(LogLevel::Warning, "Editor", std::string("Material preview sphere is not available: ") + PreviewSpherePath);
			return nullptr;
		}
		return model->meshes[0];
	}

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

	/** GetToonShadeFields의 원소 주소를 목록 순서대로 담는다. 원본 목록이 프로그램 끝까지 살아 있어 주소가 유효하다. */
	const std::vector<const FieldInfo<ToonShadeParameters>*>& GetToonShadeFieldPointers()
	{
		static const std::vector<const FieldInfo<ToonShadeParameters>*> pointers = []
		{
			std::vector<const FieldInfo<ToonShadeParameters>*> result;
			for (const FieldInfo<ToonShadeParameters>& field : GetToonShadeFields()) { result.push_back(&field); }
			return result;
		}();
		return pointers;
	}
}

void MaterialEditorPanel::Initialize(Engine& engine)
{
	std::unique_ptr<AssetPreviewViewport> viewport = std::make_unique<AssetPreviewViewport>(L"Editor.MaterialPreview");
	previewViewport = viewport.get();
	previewScene.Initialize(engine, std::move(viewport));
}

void MaterialEditorPanel::Shutdown()
{
	previewScene.Shutdown();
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
	isModelValueEdited = false;
	shouldFocusWindow = true;
	ShowInPreview();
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
	isModelValueEdited = false;
	ShowInPreview();
}

void MaterialEditorPanel::Draw()
{
	// 창이 닫혔거나 접혔거나 가려지면 이번 프레임에 미리보기를 그리지 않는다.
	previewViewport->ResetFrameState();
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
	ImGui::SetNextWindowSize(ImVec2{ 820.0f * dpi, 420.0f * dpi }, ImGuiCond_FirstUseEver);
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

	DrawAssetPreviewPane(previewScene, *previewViewport);
	ImGui::BeginChild("Properties");

	// 버튼에는 지금 보이는 메시를 보인다. "없음"을 고르면 기본 구로 돌아간다.
	ImGui::TextUnformatted("미리보기 메시");
	ImGui::SameLine();
	AssetReference shownMesh(previewMesh != nullptr ? previewMesh->GetStaticMesh() : std::shared_ptr<const StaticMesh>());
	ImGui::PushID("PreviewMesh");
	if (PickAsset(shownMesh))
	{
		previewMeshPath = shownMesh.GetAsset() != nullptr ? shownMesh.GetAsset()->GetPath() : std::string();
		ShowInPreview();
	}
	ImGui::PopID();
	ImGui::Separator();

	// 칸 이름, 지금 텍스처, 재질 파일 항목이다.
	struct TextureSlot
	{
		const char* label;
		const Texture2D* current;
		std::optional<std::string> MaterialFileDefinition::* path;
	};
	const MaterialParameters& parameters = material->parameters;
	const bool isFur = parameters.shadingModel == MaterialShadingModel::Fur;
	const bool isToon = parameters.shadingModel == MaterialShadingModel::Toon;
	// 모델이 쓰는 칸만 보인다. 모든 모델이 색상, 노멀, ORM 텍스처를 쓰고, Fur만 발광 대신 털 마스크를 쓴다.
	std::vector<TextureSlot> slots = {
		{ "색상", parameters.baseColorTexture.get(), &MaterialFileDefinition::baseColorTexturePath },
		{ "노멀", parameters.normalTexture.get(), &MaterialFileDefinition::normalTexturePath },
		{ "ORM", parameters.ormTexture.get(), &MaterialFileDefinition::ormTexturePath }
	};
	if (isFur)
	{
		slots.push_back({ "털 마스크", parameters.furMaskTexture.get(), &MaterialFileDefinition::furMaskTexturePath });
	}
	else
	{
		slots.push_back({ "발광", parameters.emissiveTexture.get(), &MaterialFileDefinition::emissiveTexturePath });
	}
	if (!isModelValueEdited)
	{
		editedFur = parameters.fur;
		editedToon = parameters.toon;
	}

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
		if (ImGui::Combo("##ShadingModel", &modelIndex, "DefaultLit\0Fur\0Toon\0") && modelIndex != static_cast<int>(parameters.shadingModel))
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

	if (isFur || isToon) { ImGui::Separator(); }
	if (isFur)
	{
		EditFieldList("FurFields", GetFurMaterialFieldPointers(), editedFur, nullptr, [this](const FieldInfo<FurMaterialParameters>&) { isModelValueEdited = true; }, [](std::string_view) {});
	}
	// 툰 명암 값은 Toon 모델과, 털 조명이 Toon인 Fur 모델만 쓰므로 그때만 보인다.
	if (isToon || (isFur && editedFur.lightingStyle == FurLightingStyle::Toon))
	{
		EditFieldList("ToonFields", GetToonShadeFieldPointers(), editedToon, nullptr, [this](const FieldInfo<ToonShadeParameters>&) { isModelValueEdited = true; }, [](std::string_view) {});
	}
	ImGui::EndChild();
	ImGui::End();

	// 드래그 중에는 쓰지 않고, 입력 칸을 모두 놓은 뒤 한 번 쓴다.
	const bool shouldWriteModelValues = isModelValueEdited && !ImGui::IsAnyItemActive();
	if (!baseChosen && chosenSlot == nullptr && !chosenModel.has_value() && !shouldWriteModelValues) { return; }
	// 드래그 범위를 벗어나게 직접 입력한 값은 WriteMaterialFileDefinition이 쓰지 않으며, 다음 프레임에 재질 값으로 되돌아간다.
	if (shouldWriteModelValues) { isModelValueEdited = false; }

	// 실패 이유는 읽기, 쓰기, 다시 읽기 함수가 남긴다.
	std::filesystem::path absolutePath;
	MaterialFileDefinition definition;
	if (!Paths::GetAbsolutePath(material->GetPath(), absolutePath) || !ReadMaterialFileDefinition(absolutePath, definition)) { return; }
	if (baseChosen) { definition.basePath = chosenBase; }
	else if (chosenSlot != nullptr) { definition.*(chosenSlot->path) = chosenPath; }
	else if (chosenModel.has_value())
	{
		// DefaultLit은 항목을 쓰지 않는 기본값이다. 새 모델이 쓰는 털 값과 툰 값은 없으면 기본값으로 채우고, 쓰지 않는 항목은 지운다.
		const bool toFur = *chosenModel == MaterialShadingModel::Fur;
		const bool toToon = *chosenModel == MaterialShadingModel::Toon;
		definition.shadingModel = *chosenModel == MaterialShadingModel::DefaultLit ? std::nullopt : std::optional<MaterialShadingModel>(*chosenModel);
		if (toFur && !definition.fur.has_value()) { definition.fur = FurMaterialParameters{}; }
		if ((toFur || toToon) && !definition.toon.has_value()) { definition.toon = ToonShadeParameters{}; }
		RemoveValuesUnusedByShadingModel(definition);
	}
	else
	{
		// 모델 값 편집은 Fur와 Toon에서만 일어난다. 모델이 쓰지 않는 값을 쓰면 파일 검사에서 실패하므로 털 값은 Fur만 쓴다.
		if (isFur) { definition.fur = editedFur; }
		definition.toon = editedToon;
	}
	if (!WriteMaterialFileDefinition(absolutePath, definition)) { return; }
	if (baseChosen) { basePathCache.emplace(chosenBase); }
	// 같은 객체의 값이 바뀌므로 이 재질을 쥔 곳은 다시 지정하지 않아도 다음 프레임부터 새 텍스처로 그린다.
	AssetManager::Get().ReloadMaterialFile(material->GetPath());
}

void MaterialEditorPanel::ShowInPreview()
{
	// 리임포트로 캐시가 바뀐 뒤에도 새 메시를 받도록 부를 때마다 찾는다.
	std::shared_ptr<const StaticMesh> mesh = LoadPreviewMesh(previewMeshPath);
	// 처음 놓을 때와 메시가 바뀔 때만 위치와 카메라 거리를 맞춘다. 같은 메시로 다른 재질을 열면 사용자가 맞춘 거리를 유지한다.
	const bool isMeshChanged = previewMesh == nullptr || previewMesh->GetStaticMesh() != mesh;
	const AABB bounds = isMeshChanged && mesh != nullptr ? mesh->CalculateLocalBounds() : AABB{};
	// 슬롯이 여러 개인 메시도 모든 부분을 연 재질로 그린다. 목록을 통째로 바꾸므로 이전 메시의 슬롯 덮어쓰기가 남지 않는다.
	const std::size_t slotCount = mesh != nullptr ? mesh->GetMaterialSlotCount() : 1;
	std::vector<std::shared_ptr<const Material>> materials(slotCount, material);
	if (previewMesh != nullptr)
	{
		previewMesh->SetStaticMesh(std::move(mesh));
		// 잘못된 값이면 덮어쓰기가 풀리고 메시 자신의 재질로 그린다.
		if (!previewMesh->SetMaterials(std::move(materials)))
		{
			Log::Write(LogLevel::Warning, "Editor", "Material preview could not use the values of " + material->GetPath());
		}
	}
	else
	{
		World* world = previewScene.GetWorld();
		if (world == nullptr) { return; }
		previewScene.AddDefaultEnvironment();
		GameObject* previewObject = world->CreateGameObject("Preview Mesh", Transform{});
		if (previewObject == nullptr) { return; }

		// 값은 붙이기 전에 채운다(GameObject::AddComponent 계약).
		std::unique_ptr<StaticMeshComponent> component = std::make_unique<StaticMeshComponent>();
		component->SetStaticMesh(std::move(mesh));
		if (!component->SetMaterials(std::move(materials)))
		{
			Log::Write(LogLevel::Warning, "Editor", "Material preview could not use the values of " + material->GetPath());
		}
		previewMesh = component.get();
		previewObject->AddComponent(std::move(component));
	}

	if (!isMeshChanged) { return; }
	// 경계 상자 가운데가 원점에 오도록 객체를 옮긴다. 카메라는 늘 원점을 보므로 메시 가운데를 중심으로 돈다.
	TransformComponent* transform = previewMesh->GetGameObject()->GetComponent<TransformComponent>();
	transform->SetPosition(bounds.GetCenter() * -1.0f);
	previewViewport->FrameBounds(bounds);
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

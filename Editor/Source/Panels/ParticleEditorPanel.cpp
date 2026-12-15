#include "ParticleEditorPanel.h"

#include "AssetManager.h"
#include "AssetPreviewViewport.h"
#include "Component/ParticleSystemComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "EditorAssetPicker.h"
#include "FieldEditor.h"
#include "GameObject.h"
#include "Paths.h"
#include "Renderer/ParticleEffectFile.h"
#include "Renderer/ParticleSettingsFields.h"
#include "Renderer/RenderScene.h"
#include "SubViewportImage.h"
#include "World.h"

#include <imgui.h>

#include <cfloat>
#include <filesystem>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* WindowName = "Particle Editor";

	/** GetParticleSettingsFields의 원소 주소를 목록 순서대로 담는다. 원본 목록이 프로그램 끝까지 살아 있어 주소가 유효하다. */
	const std::vector<const FieldInfo<ParticleSettings>*>& GetParticleSettingsFieldPointers()
	{
		static const std::vector<const FieldInfo<ParticleSettings>*> pointers = []
		{
			std::vector<const FieldInfo<ParticleSettings>*> result;
			for (const FieldInfo<ParticleSettings>& field : GetParticleSettingsFields()) { result.push_back(&field); }
			return result;
		}();
		return pointers;
	}
}

void ParticleEditorPanel::Initialize(Engine& engine)
{
	std::unique_ptr<AssetPreviewViewport> viewport = std::make_unique<AssetPreviewViewport>(L"Editor.ParticlePreview");
	previewViewport = viewport.get();
	previewScene.Initialize(engine, std::move(viewport));
}

void ParticleEditorPanel::Shutdown()
{
	previewScene.Shutdown();
}

void ParticleEditorPanel::Update(float deltaSeconds)
{
	if (effect == nullptr) { return; }
	// 창이 가려진 동안 쌓여도 RenderScene이 한 번에 진행하는 시간을 막는다.
	if (World* world = previewScene.GetWorld()) { world->GetRenderScene().AdvanceParticleTime(deltaSeconds); }
}

void ParticleEditorPanel::Open(const std::string& relativePath)
{
	// 실패 이유는 LoadParticleEffect가 남긴다.
	std::shared_ptr<const ParticleEffect> opened = AssetManager::Get().LoadParticleEffect(relativePath);
	if (!IsAssetUsable(opened))
	{
		Log::Write(LogLevel::Error, "Editor", "Could not open particle effect: " + relativePath);
		return;
	}

	effect = std::move(opened);
	shouldFocusWindow = true;
	ShowInPreview();
}

void ParticleEditorPanel::ReopenAfterAssetReload()
{
	if (effect == nullptr) { return; }

	// 옛 객체를 놓기 전에 경로를 복사해 둔다. 실패 이유는 LoadParticleEffect가 남긴다.
	const std::string path = effect->GetPath();
	std::shared_ptr<const ParticleEffect> reloaded = AssetManager::Get().LoadParticleEffect(path);
	if (!IsAssetUsable(reloaded))
	{
		Log::Write(LogLevel::Warning, "Editor", "Closed the particle editor because the effect could not be reloaded: " + path);
		effect.reset();
		return;
	}
	effect = std::move(reloaded);
	ShowInPreview();
}

void ParticleEditorPanel::Draw()
{
	// 창이 닫혔거나 접혔거나 가려지면 이번 프레임에 미리보기를 그리지 않는다.
	previewViewport->ResetFrameState();
	if (effect == nullptr) { return; }

	if (shouldFocusWindow)
	{
		ImGui::SetNextWindowFocus();
		shouldFocusWindow = false;
	}

	// 제목에 파일을 보이되, ### 뒤의 이름으로 창 위치와 크기를 파일과 상관없이 기억한다.
	const std::string title = std::string(WindowName) + " - " + effect->GetPath() + "###ParticleEditor";
	// 처음 열 때 크기다. 배율 100% 기준 픽셀에 모니터 DPI 배율을 곱한다.
	const float dpi = ImGui::GetStyle().FontScaleDpi;
	ImGui::SetNextWindowSize(ImVec2{ 820.0f * dpi, 520.0f * dpi }, ImGuiCond_FirstUseEver);
	bool isOpen = true;
	const bool isVisible = ImGui::Begin(title.c_str(), &isOpen);
	if (!isOpen)
	{
		ImGui::End();
		effect.reset();
		return;
	}
	if (!isVisible)
	{
		ImGui::End();
		return;
	}

	DrawAssetPreviewPane(previewScene, *previewViewport);
	ImGui::BeginChild("Properties");

	ParticleSettings edited = effect->settings;
	bool changed = false;
	// Texture는 경로 문자열이 아니라 파일 선택기로 고르므로 속성 목록에 없고, Rendering 묶음 끝에 따로 그린다.
	const auto drawTextureRow = [&](std::string_view category)
	{
		if (category != "Rendering") { return; }
		ImGui::PushID("Texture");
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::TextUnformatted("Texture");
		ImGui::TableSetColumnIndex(1);
		ImGui::SetNextItemWidth(-FLT_MIN);
		std::optional<std::string> chosenTexture;
		if (PickTextureFile(effect->texture.get(), "없음 (둥근 점)", chosenTexture))
		{
			edited.texturePath = chosenTexture;
			changed = true;
		}
		ImGui::PopID();
	};
	// 효과는 컴포넌트가 아니므로 owner는 nullptr이다.
	EditFieldList("ParticleEffectFields", GetParticleSettingsFieldPointers(), edited, nullptr,
		[&changed](const FieldInfo<ParticleSettings>&) { changed = true; }, drawTextureRow);
	ImGui::EndChild();
	ImGui::End();
	if (!changed) { return; }

	// 범위를 벗어난 값(예: 직접 입력한 maxParticles 0)은 쓰지 않아 다음 프레임에 원래 값이 다시 보인다.
	if (FindInvalidParticleField(edited).has_value()) { return; }
	// 드래그하는 동안에도 매번 쓰고 다시 읽어 레벨의 효과가 바로 바뀌어 보이게 한다. 실패 이유는 쓰기, 다시 읽기 함수가 남긴다.
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(effect->GetPath(), absolutePath) || !WriteParticleEffectFile(absolutePath, edited)) { return; }
	// 같은 객체의 값이 바뀌므로 이 효과를 쥔 방출기는 다시 지정하지 않아도 다음 프레임부터 새 값으로 뿜는다.
	AssetManager::Get().ReloadParticleEffectFile(effect->GetPath());
}

void ParticleEditorPanel::ShowInPreview()
{
	if (previewEmitter != nullptr)
	{
		previewEmitter->SetEffect(effect);
		return;
	}

	World* world = previewScene.GetWorld();
	if (world == nullptr) { return; }
	previewScene.AddDefaultEnvironment();
	GameObject* emitterObject = world->CreateGameObject("Preview Emitter", Transform{});
	if (emitterObject == nullptr) { return; }

	// 값은 붙이기 전에 채운다(GameObject::AddComponent 계약).
	std::unique_ptr<ParticleSystemComponent> component = std::make_unique<ParticleSystemComponent>();
	component->SetEffect(effect);
	previewEmitter = component.get();
	emitterObject->AddComponent(std::move(component));
}

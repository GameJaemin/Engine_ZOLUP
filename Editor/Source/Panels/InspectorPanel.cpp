#include "InspectorPanel.h"

#include "Component/ColliderComponent.h"
#include "Component/Component.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/ParticleSystemComponent.h"
#include "Component/ReflectionCaptureComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "AssetManager.h"
#include "Core/Log.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "DataHub_Resource.h"
#include "EditorAssetPicker.h"
#include "EditorSelection.h"
#include "EnvironmentBake.h"
#include "GameObject.h"
#include "Paths.h"
#include "Physics/CollisionProfile.h"
#include "Renderer/Material.h"
#include "Renderer/MaterialFile.h"
#include "Renderer/ParticleEffectFile.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "Texture/TextureCube.h"
#include "World.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

namespace
{
	// if constexpr 마지막 분기에서 처리하지 않은 타입을 빌드 오류로 만들기 위한 항상 거짓인 값이다.
	template <typename>
	inline constexpr bool AlwaysFalse = false;

	/** camelCase 속성 이름을 화면 표시용으로 바꾼다. 첫 글자를 대문자로 하고 대문자 앞에 공백을 넣는다. 예: verticalFovDegrees -> Vertical Fov Degrees */
	std::string MakeDisplayName(std::string_view fieldName)
	{
		std::string displayName;
		displayName.reserve(fieldName.size() + 4);

		for (std::size_t index = 0; index < fieldName.size(); ++index)
		{
			const char character = fieldName[index];
			if (index == 0)
			{
				displayName.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(character))));
				continue;
			}
			if (std::isupper(static_cast<unsigned char>(character))) { displayName.push_back(' '); }
			displayName.push_back(character);
		}
		return displayName;
	}

	/** typeInfo나 그 부모에 Inspector에 보이는(Hidden이 아닌) 속성이 하나라도 있으면 true를 반환한다. */
	bool HasVisibleFields(const ComponentTypeInfo& typeInfo)
	{
		const ComponentTypeInfo* current = &typeInfo;
		while (current != nullptr)
		{
			for (const ComponentFieldInfo& field : current->fields)
			{
				if (field.display.visibility != ComponentFieldVisibility::Hidden) { return true; }
			}
			current = current->parent;
		}
		return false;
	}

	/** 값 하나를 종류에 맞는 입력 칸으로 그리고 바뀌면 true를 반환한다. 칸 폭은 부르는 쪽이 정한다. 목록은 다루지 않는다. */
	template <typename Value>
	bool EditValue(const ComponentFieldDisplay& display, const Component& component, Value& edited)
	{
		// 직접 입력한 값도 범위로 맞춘다. AlwaysClamp는 범위가 0~0인 칸도 0에 묶으므로(ClampZeroRange 포함) 쓰지 않는다.
		constexpr ImGuiSliderFlags dragFlags = ImGuiSliderFlags_ClampOnInput;

		if constexpr (std::is_same_v<Value, bool>)
		{
			return ImGui::Checkbox("##Value", &edited);
		}
		else if constexpr (std::is_same_v<Value, int>)
		{
			if (display.enumNames.empty())
			{
				return ImGui::InputInt("##Value", &edited);
			}

			// 값이 이름 목록 밖이면 숫자 그대로 보여 준다.
			bool changed = false;
			const int nameCount = static_cast<int>(display.enumNames.size());
			const std::string preview = (edited >= 0 && edited < nameCount) ? display.enumNames[edited] : std::to_string(edited);
			if (ImGui::BeginCombo("##Value", preview.c_str()))
			{
				for (int index = 0; index < nameCount; ++index)
				{
					const bool isSelected = index == edited;
					if (ImGui::Selectable(display.enumNames[index].c_str(), isSelected))
					{
						edited = index;
						changed = true;
					}
					if (isSelected) { ImGui::SetItemDefaultFocus(); }
				}
				ImGui::EndCombo();
			}
			return changed;
		}
		else if constexpr (std::is_same_v<Value, float>)
		{
			return ImGui::DragFloat("##Value", &edited, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
		}
		else if constexpr (std::is_same_v<Value, Vector2>)
		{
			float values[2] = { edited.x, edited.y };
			const bool changed = ImGui::DragFloat2("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
			edited = Vector2{ values[0], values[1] };
			return changed;
		}
		else if constexpr (std::is_same_v<Value, Vector3>)
		{
			float values[3] = { edited.x, edited.y, edited.z };
			const bool changed = display.isColor
				? ImGui::ColorEdit3("##Value", values, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR)
				: ImGui::DragFloat3("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
			edited = Vector3{ values[0], values[1], values[2] };
			return changed;
		}
		else if constexpr (std::is_same_v<Value, EulerAngles>)
		{
			float values[3] = { edited.pitch, edited.yaw, edited.roll };
			const bool changed = ImGui::DragFloat3("##Value", values, display.dragSpeed, display.minValue, display.maxValue, "%.3f", dragFlags);
			edited = EulerAngles{ values[0], values[1], values[2] };
			return changed;
		}
		else if constexpr (std::is_same_v<Value, Quaternion>)
		{
			// 쿼터니언은 저장용 숨김 속성으로 쓰고 편집은 오일러 각 속성으로 한다. 숨기지 않았을 때를 위해 값만 읽기 전용으로 보여 준다.
			ImGui::TextDisabled("%.4f, %.4f, %.4f, %.4f", edited.x, edited.y, edited.z, edited.w);
			return false;
		}
		else if constexpr (std::is_same_v<Value, Transform>)
		{
			// Transform 하나짜리 속성은 아직 없다. 생기면 위치, 회전, 크기 편집 칸으로 바꾼다.
			ImGui::TextDisabled("position %.1f, %.1f, %.1f", edited.position.x, edited.position.y, edited.position.z);
			return false;
		}
		else if constexpr (std::is_same_v<Value, AssetReference>)
		{
			return PickAsset(edited);
		}
		else if constexpr (std::is_same_v<Value, ComponentReference>)
		{
			// 가리키는 객체를 이 컴포넌트의 World에서 찾아 이름을 읽기 전용으로 보여 준다.
			const GameObject* owner = component.GetGameObject();
			const GameObject* target = (owner != nullptr && edited.objectID.IsValid()) ? owner->GetWorld().FindGameObject(edited.objectID) : nullptr;
			ImGui::TextDisabled("%s", target != nullptr ? target->GetName().c_str() : "None");
			return false;
		}
		else if constexpr (std::is_same_v<Value, std::string>)
		{
			// 경로를 반쯤 입력한 값이 setter로 가지 않게 Enter를 눌렀을 때만 적용한다.
			return ImGui::InputText("##Value", &edited, ImGuiInputTextFlags_EnterReturnsTrue);
		}
		else { static_assert(AlwaysFalse<Value>, "Unhandled ComponentFieldScalar type."); }
	}

	/**
	 * 목록을 접어서 개수를 보여 주고, 펼치면 원소마다 입력 칸을 그린다.
	 * canResize이고 원소 기본값이 있으면 원소 추가와 삭제 버튼도 그린다. 바뀌면 true를 반환한다.
	 */
	bool EditList(const ComponentFieldInfo& field, const Component& component, ComponentFieldList& list)
	{
		if (!ImGui::TreeNode("##List", "%zu elements", list.elements.size())) { return false; }

		const bool canResize = field.display.canResize && field.elementPrototype.has_value();
		bool changed = false;
		std::optional<std::size_t> removeIndex;

		for (std::size_t index = 0; index < list.elements.size(); ++index)
		{
			ImGui::PushID(static_cast<int>(index));
			ImGui::Text("[%zu]", index);
			ImGui::SameLine();

			// 삭제 버튼이 있으면 그 자리를 남긴다.
			ImGui::SetNextItemWidth(canResize ? -ImGui::GetFrameHeightWithSpacing() : -FLT_MIN);
			changed |= std::visit([&field, &component](auto& element) { return EditValue(field.display, component, element); }, list.elements[index]);

			if (canResize)
			{
				ImGui::SameLine();
				if (ImGui::SmallButton("-")) { removeIndex = index; }
			}
			ImGui::PopID();
		}

		// 반복 중에 지우면 다음 원소를 건너뛰므로 반복이 끝난 뒤 지운다.
		if (removeIndex.has_value())
		{
			list.elements.erase(list.elements.begin() + static_cast<std::ptrdiff_t>(*removeIndex));
			changed = true;
		}
		if (canResize && ImGui::SmallButton("+"))
		{
			list.elements.push_back(*field.elementPrototype);
			changed = true;
		}

		ImGui::TreePop();
		return changed;
	}

	/**
	 * field의 현재 값을 값 종류에 맞는 입력 칸으로 그리고, 바뀌면 set으로 쓴다. setter가 거부하면 다음 프레임에 원래 값이 보인다.
	 * 바뀐 값을 set이 받아들여 컴포넌트에 썼으면 true를 반환한다.
	 */
	bool EditField(const ComponentFieldInfo& field, Component& component)
	{
		const std::optional<ComponentFieldValue> value = field.get(component);
		if (!value.has_value())
		{
			// 다른 World나 등록되지 않은 객체의 컴포넌트를 가리키는 참조다. 빈 참조(None)와 구분해 보여 주고 편집하지 않는다.
			ImGui::TextDisabled("Invalid");
			return false;
		}

		return std::visit([&field, &component](const auto& current)
		{
			using Value = std::decay_t<decltype(current)>;
			Value edited = current;
			bool changed = false;

			if constexpr (std::is_same_v<Value, ComponentFieldList>)
			{
				changed = EditList(field, component, edited);
			}
			else
			{
				// 입력 칸을 값 열의 남은 폭만큼 넓힌다. 체크박스는 폭의 영향을 받지 않는다.
				ImGui::SetNextItemWidth(-FLT_MIN);
				changed = EditValue(field.display, component, edited);
			}

			if (!changed) { return false; }

			// setter가 거부하면 값이 그대로이므로 썼다고 보지 않는다.
			return field.set(component, ComponentFieldValue(edited));
		}, *value);
	}

	/** component가 SceneCapture2DComponent면 캡처 결과를 확인할 수 있게 렌더 타깃을 Inspector 폭에 맞춰 그린다. 타깃 생성 전이면 그리지 않는다. */
	void DrawCapturePreview(const Component& component)
	{
		const auto* capture = dynamic_cast<const SceneCapture2DComponent*>(&component);
		if (capture == nullptr) { return; }

		const TextureRenderTarget2D& target = capture->GetRenderTarget();
		const Hakko::DataHub::TexID textureID = target.FindTextureID();
		if (textureID == 0 || target.GetWidth() == 0) { return; }

		// 타깃의 가로세로 비율을 유지한다.
		const float width = ImGui::GetContentRegionAvail().x;
		const float height = width * static_cast<float>(target.GetHeight()) / static_cast<float>(target.GetWidth());
		ImGui::Image(static_cast<ImTextureID>(textureID), ImVec2(width, height));
	}

	// Base 칸 라벨에 쓸 base 경로다. 매 프레임 파일을 읽지 않으려고 마지막으로 본 재질 파일 하나만 기억한다.
	struct BasePathCache
	{
		std::string materialPath;
		std::optional<std::string> basePath;
	};
	BasePathCache basePathCache;

	/** 재질 파일의 base 경로를 반환한다. 기억한 재질과 다를 때만 파일을 읽고, 읽지 못하면(이유는 읽는 함수가 남김) base가 없는 것으로 기억한다. */
	const std::optional<std::string>& GetCachedBasePath(const std::string& materialPath)
	{
		if (basePathCache.materialPath != materialPath)
		{
			std::filesystem::path absolutePath;
			MaterialFileDefinition definition;
			if (Paths::GetAbsolutePath(materialPath, absolutePath)) { ReadMaterialFileDefinition(absolutePath, definition); }
			basePathCache = BasePathCache{ materialPath, definition.basePath };
		}
		return basePathCache.basePath;
	}

	/**
	 * component가 StaticMeshComponent이고 덮어쓴 재질이 재질 파일이면 Base 칸과 텍스처 네 칸을 그린다.
	 * 고르면 파일을 고쳐 같은 재질 객체에 다시 읽는다. 파일은 바로 저장되므로 World 수정으로 알리지 않는다.
	 */
	void DrawMaterialFileFields(Component& component)
	{
		auto* meshComponent = dynamic_cast<StaticMeshComponent*>(&component);
		if (meshComponent == nullptr) { return; }

		const std::shared_ptr<const Material> material = meshComponent->GetMaterial();
		if (!IsAssetUsable(material) || material->GetPath().empty() || Paths::SplitSubAssetPath(material->GetPath()).has_value())
		{
			// 좁은 Inspector에서도 문장이 잘리지 않게 칸 폭에서 줄을 바꾼다.
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextDisabled("텍스처를 바꾸려면 Content Browser에서 새 재질을 만들어 지정하세요.");
			ImGui::PopTextWrapPos();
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

		const std::optional<std::string>& currentBase = GetCachedBasePath(material->GetPath());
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
		if (!baseChosen && chosenSlot == nullptr) { return; }

		// 실패 이유는 읽기, 쓰기, 다시 읽기 함수가 남긴다.
		std::filesystem::path absolutePath;
		MaterialFileDefinition definition;
		if (!Paths::GetAbsolutePath(material->GetPath(), absolutePath) || !ReadMaterialFileDefinition(absolutePath, definition)) { return; }
		if (baseChosen) { definition.basePath = chosenBase; }
		else { definition.*(chosenSlot->path) = chosenPath; }
		if (!WriteMaterialFileDefinition(absolutePath, definition)) { return; }
		if (baseChosen) { basePathCache.basePath = chosenBase; }
		// 같은 객체의 값이 바뀌므로 이 재질을 쥔 곳은 다시 지정하지 않아도 다음 프레임부터 새 텍스처로 그린다.
		AssetManager::Get().ReloadMaterialFile(material->GetPath());
	}

	// 응답 드롭다운의 이름이다. CollisionResponse의 번호 순서와 같다.
	constexpr const char* CollisionResponseNames[] = { "Ignore", "Overlap", "Block" };

	/** 2열 표에 새 줄을 열고 이름 열에 label을 쓴 뒤, 값 열을 남은 폭으로 채울 준비를 한다. */
	void BeginFieldRow(const char* label)
	{
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::TextUnformatted(label);
		ImGui::TableSetColumnIndex(1);
		ImGui::SetNextItemWidth(-FLT_MIN);
	}

	/**
	 * component가 ParticleSystemComponent이고 에셋이 있으면 에셋 값을 그린다.
	 * 바꾸면 파일에 쓰고 같은 에셋 객체를 다시 읽는다. 파일은 바로 저장되므로 World 수정으로 알리지 않는다.
	 */
	void DrawParticleEffectFields(Component& component)
	{
		const auto* particleSystem = dynamic_cast<const ParticleSystemComponent*>(&component);
		if (particleSystem == nullptr) { return; }

		// 좁은 Inspector에서도 문장이 잘리지 않게 칸 폭에서 줄을 바꾼다.
		ImGui::PushTextWrapPos(0.0f);
		const std::shared_ptr<const ParticleEffect>& effect = particleSystem->GetEffect();
		if (!IsAssetUsable(effect))
		{
			ImGui::TextDisabled("Content Browser에서 새 파티클 효과를 만들어 effect에 지정하세요.");
			ImGui::PopTextWrapPos();
			return;
		}
		ImGui::TextDisabled("아래 값은 %s 파일에 바로 저장되며, 이 효과를 쓰는 모든 방출기에 적용됩니다.", effect->GetPath().c_str());
		ImGui::PopTextWrapPos();

		ParticleSettings edited = effect->settings;
		int shape = static_cast<int>(edited.shape);
		int blendMode = static_cast<int>(edited.blendMode);
		bool changed = false;
		// 표시 정보는 값을 컴포넌트에 두던 때의 필드 등록과 같다.
		const auto editRow = [&](const char* label, auto& value, const ComponentFieldDisplay& display)
		{
			ImGui::PushID(label);
			BeginFieldRow(label);
			changed |= EditValue(display, component, value);
			ImGui::PopID();
		};
		if (ImGui::BeginTable("ParticleEffectFields", 2, ImGuiTableFlags_SizingStretchProp))
		{
			editRow("Max Particles", edited.maxParticles, {});
			editRow("Shape", shape, { .enumNames = { "Cone", "Sphere", "Box" } });
			editRow("Cone Angle (deg)", edited.coneAngleDegrees, { .dragSpeed = 0.5f, .minValue = 0.0f, .maxValue = 180.0f });
			editRow("Shape Size (cm)", edited.shapeSize, { .dragSpeed = 1.0f });
			editRow("Speed Min (cm/s)", edited.speedMin, { .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Speed Max (cm/s)", edited.speedMax, { .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Life Min (s)", edited.lifeMin, { .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX });
			editRow("Life Max (s)", edited.lifeMax, { .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX });
			editRow("Acceleration (cm/s^2)", edited.acceleration, { .dragSpeed = 1.0f });
			editRow("Drag", edited.drag, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Size Min (cm)", edited.sizeMin, { .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Size Max (cm)", edited.sizeMax, { .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = FLT_MAX });
			// 수명이 끝날 때의 크기 배율이다. 1이면 그대로다.
			editRow("Size End", edited.sizeEnd, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Start Color", edited.startColor, { .isColor = true });
			editRow("End Color", edited.endColor, { .isColor = true });
			editRow("Brightness", edited.brightness, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX });
			editRow("Blend Mode", blendMode, { .enumNames = { "Additive", "Lit" } });

			ImGui::PushID("Texture");
			BeginFieldRow("Texture");
			std::optional<std::string> chosenTexture;
			if (PickTextureFile(effect->texture.get(), "없음 (둥근 점)", chosenTexture))
			{
				edited.texturePath = chosenTexture;
				changed = true;
			}
			ImGui::PopID();
			ImGui::EndTable();
		}
		if (!changed) { return; }
		edited.shape = static_cast<ParticleEmitShape>(shape);
		edited.blendMode = static_cast<ParticleBlendMode>(blendMode);

		// 범위를 벗어난 값(예: 직접 입력한 maxParticles 0)은 쓰지 않아 다음 프레임에 원래 값이 다시 보인다.
		if (FindInvalidParticleField(edited).has_value()) { return; }
		// 실패 이유는 쓰기, 다시 읽기 함수가 남긴다.
		std::filesystem::path absolutePath;
		if (!Paths::GetAbsolutePath(effect->GetPath(), absolutePath) || !WriteParticleEffectFile(absolutePath, edited)) { return; }
		// 같은 객체의 값이 바뀌므로 이 효과를 쥔 방출기는 다시 지정하지 않아도 다음 프레임부터 새 값으로 뿜는다.
		AssetManager::Get().ReloadParticleEffectFile(effect->GetPath());
	}

	/**
	 * component가 ColliderComponent면 프리셋, 채널, 채널별 응답을 드롭다운으로 그리고 편집을 적용한다.
	 * 프리셋을 쓰는 동안 채널과 응답은 잠긴다. 값을 하나라도 바꿨으면 true를 반환한다.
	 */
	bool EditCollisionSettings(Component& component)
	{
		auto* collider = dynamic_cast<ColliderComponent*>(&component);
		if (collider == nullptr) { return false; }

		// 표가 보이지 않아 그릴 필요가 없으면 false이며, 이때는 EndTable을 부르지 않는다.
		if (!ImGui::BeginTable("Collision", 2, ImGuiTableFlags_SizingStretchProp)) { return false; }

		// 속성 표와 열 비율을 맞춰 이름 열이 나란히 보이게 한다.
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);

		const CollisionProfile& profile = CollisionProfile::Get();
		const std::string customName(CustomCollisionPresetName);
		bool modified = false;

		BeginFieldRow("Collision Preset");
		const std::string presetName(collider->GetCollisionPresetName());
		if (ImGui::BeginCombo("##Preset", presetName.c_str()))
		{
			for (const CollisionPreset& preset : profile.GetPresets())
			{
				const bool isSelected = preset.name == presetName;
				if (ImGui::Selectable(preset.name.c_str(), isSelected) && !isSelected) { modified |= collider->SetCollisionPreset(preset.name); }
				if (isSelected) { ImGui::SetItemDefaultFocus(); }
			}

			const bool isCustom = presetName == customName;
			if (ImGui::Selectable(customName.c_str(), isCustom) && !isCustom)
			{
				// 값은 그대로 두고 이름만 Custom으로 바꿔 아래 칸을 푼다.
				std::vector<ChannelResponse> responses;
				for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
				{
					const CollisionChannel channel = static_cast<CollisionChannel>(index);
					if (profile.IsChannelDefined(channel)) { responses.push_back({ channel, collider->GetResponseToChannel(channel) }); }
				}
				collider->SetCustomCollision(collider->GetCollisionChannel(), responses);
				modified = true;
			}
			if (isCustom) { ImGui::SetItemDefaultFocus(); }
			ImGui::EndCombo();
		}

		// 위에서 프리셋을 바꿨을 수 있으므로 이름을 다시 읽는다.
		const bool locked = collider->GetCollisionPresetName() != CustomCollisionPresetName;
		if (locked) { ImGui::BeginDisabled(); }

		BeginFieldRow("Channel");
		const CollisionChannel currentChannel = collider->GetCollisionChannel();
		const std::string channelName(profile.GetChannelName(currentChannel));
		if (ImGui::BeginCombo("##Channel", channelName.c_str()))
		{
			for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
			{
				const CollisionChannel channel = static_cast<CollisionChannel>(index);
				if (!profile.IsChannelDefined(channel)) { continue; }

				const std::string name(profile.GetChannelName(channel));
				const bool isSelected = channel == currentChannel;
				if (ImGui::Selectable(name.c_str(), isSelected) && !isSelected) { modified |= collider->SetCollisionChannel(channel); }
				if (isSelected) { ImGui::SetItemDefaultFocus(); }
			}
			ImGui::EndCombo();
		}

		for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
		{
			const CollisionChannel channel = static_cast<CollisionChannel>(index);
			if (!profile.IsChannelDefined(channel)) { continue; }

			// 줄마다 드롭다운의 ID가 섞이지 않게 칸 번호로 구분한다.
			ImGui::PushID(static_cast<int>(index));
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::Indent();
			ImGui::TextUnformatted(std::string(profile.GetChannelName(channel)).c_str());
			ImGui::Unindent();
			ImGui::TableSetColumnIndex(1);
			ImGui::SetNextItemWidth(-FLT_MIN);

			const CollisionResponse current = collider->GetResponseToChannel(channel);
			if (ImGui::BeginCombo("##Response", CollisionResponseNames[static_cast<std::size_t>(current)]))
			{
				for (std::size_t responseIndex = 0; responseIndex < std::size(CollisionResponseNames); ++responseIndex)
				{
					const CollisionResponse response = static_cast<CollisionResponse>(responseIndex);
					const bool isSelected = response == current;
					if (ImGui::Selectable(CollisionResponseNames[responseIndex], isSelected) && !isSelected) { modified |= collider->SetResponseToChannel(channel, response); }
					if (isSelected) { ImGui::SetItemDefaultFocus(); }
				}
				ImGui::EndCombo();
			}
			ImGui::PopID();
		}

		if (locked) { ImGui::EndDisabled(); }
		ImGui::EndTable();
		return modified;
	}

	/** typeInfo의 속성(부모 속성 포함)을 이름과 값의 2열 표로 그리고 편집을 적용한다. 속성 하나라도 컴포넌트에 썼으면 true를 반환한다. */
	bool EditFieldTable(const ComponentTypeInfo& typeInfo, Component& component)
	{
		// 표가 보이지 않아 그릴 필요가 없으면 false이며, 이때는 EndTable을 부르지 않는다.
		if (!ImGui::BeginTable("Fields", 2, ImGuiTableFlags_SizingStretchProp)) { return false; }

		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);

		bool modified = false;
		ComponentTypeRegistry::ForEachField(typeInfo, [&component, &modified](const ComponentFieldInfo& field)
		{
			if (field.display.visibility == ComponentFieldVisibility::Hidden) { return; }

			// 행마다 입력 칸의 ID가 섞이지 않게 속성 이름으로 구분한다.
			ImGui::PushID(field.name.c_str());
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			const std::string displayName = field.display.displayName.empty() ? MakeDisplayName(field.name) : field.display.displayName;
			ImGui::TextUnformatted(displayName.c_str());
			ImGui::TableSetColumnIndex(1);

			// 읽기 전용이면 편집 칸을 흐리게 그리고 입력을 막는다.
			const bool readOnly = field.display.visibility == ComponentFieldVisibility::ReadOnly;
			if (readOnly) { ImGui::BeginDisabled(); }
			modified |= EditField(field, component);
			if (readOnly) { ImGui::EndDisabled(); }

			ImGui::PopID();
		});

		ImGui::EndTable();
		return modified;
	}

	/** candidate와 함께 붙일 수 없는 컴포넌트(ComponentTypeRegistry::AreTypesRelated)가 이미 있으면 true다. */
	bool HasRelatedComponent(const GameObject& gameObject, const ComponentTypeInfo& candidate)
	{
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			// 등록되지 않은 파생 타입은 등록 정보로 관계를 알 수 없어 isInstance로 먼저 본다.
			if (candidate.isInstance(*component)) { return true; }

			const ComponentTypeInfo* existing = ComponentTypeRegistry::Get().Find(*component);
			if (existing != nullptr && ComponentTypeRegistry::AreTypesRelated(*existing, candidate)) { return true; }
		}
		return false;
	}

	/** text에 pattern이 대소문자 구분 없이 들어 있으면 true다. pattern이 비면 항상 true다. ASCII 글자만 대소문자를 맞춘다. */
	bool ContainsIgnoreCase(std::string_view text, std::string_view pattern)
	{
		if (pattern.empty()) { return true; }

		const auto equalIgnoreCase = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
		return std::search(text.begin(), text.end(), pattern.begin(), pattern.end(), equalIgnoreCase) != text.end();
	}

	/** component의 저장되는 속성을 부모 속성부터 담는다. 다른 World를 가리키는 참조처럼 담을 수 없는 속성은 로그를 남기고 뺀다. */
	ComponentSnapshot CopyComponentFields(const ComponentTypeInfo& typeInfo, const Component& component)
	{
		ComponentSnapshot copied{ .typeName = typeInfo.name };
		ComponentTypeRegistry::ForEachField(typeInfo, [&](const ComponentFieldInfo& field)
		{
			if (field.isTransient) { return; }

			std::optional<ComponentFieldValue> value = field.get(component);
			if (!value.has_value())
			{
				Log::Write(LogLevel::Warning, "Editor", std::format("{}.{} could not be copied", typeInfo.name, field.name));
				return;
			}
			copied.fields.emplace_back(field.name, std::move(*value));
		});
		return copied;
	}

	// PasteComponentFields가 쓸 속성의 범위다. 컴포넌트 참조는 World의 객체에 붙은 컴포넌트에만 쓸 수 있어 나눠 쓴다.
	enum class PasteFields : unsigned char { All, NonReference, ReferenceOnly };

	/** copied의 값 중 which에 해당하는 것을 같은 타입인 component에 담긴 순서대로 쓴다. 거부된 속성은 로그를 남기고 건너뛴다. 하나라도 썼으면 true다. */
	bool PasteComponentFields(const ComponentTypeInfo& typeInfo, const ComponentSnapshot& copied, Component& component, PasteFields which)
	{
		bool anyWritten = false;
		for (const auto& [fieldName, value] : copied.fields)
		{
			const ComponentFieldInfo* field = ComponentTypeRegistry::FindField(typeInfo, fieldName);
			if (field != nullptr && which != PasteFields::All && ComponentTypeRegistry::IsReferenceField(*field) != (which == PasteFields::ReferenceOnly)) { continue; }
			if (field == nullptr || !field->set(component, value))
			{
				Log::Write(LogLevel::Warning, "Editor", std::format("{}.{} could not be pasted", typeInfo.name, fieldName));
				continue;
			}
			anyWritten = true;
		}
		return anyWritten;
	}
}

void InspectorPanel::Draw(EditorSelection& selection)
{
	// 창이 접히거나 선택이 없어 일찍 끝나도 지난 프레임의 결과가 남지 않게 맨 앞에서 비운다.
	didModifyWorld = false;

	if (!ImGui::Begin(WindowName))
	{
		ImGui::End();
		return;
	}

	GameObject* selected = selection.GetSelectedGameObject();
	if (selected == nullptr || selected->IsPendingDestroy())
	{
		ImGui::End();
		return;
	}

	ImGui::PushID(selected);

	// 체크박스는 이 객체 자신의 값만 바꾼다. 부모가 꺼져 있으면 체크해도 꺼진 상태로 남는다.
	bool isActive = selected->IsActiveSelf();
	if (ImGui::Checkbox("##활성", &isActive))
	{
		selected->SetActive(isActive);
		didModifyWorld = true;
	}
	ImGui::SetItemTooltip("활성");
	ImGui::SameLine();

	// 편집 결과를 매 프레임 이름에 반영하고, 입력 항목의 편집 상태는 객체별 ImGui ID로 구분한다.
	std::string name = selected->GetName();
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("이름");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::InputText("##이름", &name))
	{
		selected->SetName(name);
		didModifyWorld = true;
	}

	const GameObject* parent = selected->GetParent();
	ImGui::TextUnformatted("부모 오브젝트");
	ImGui::SameLine();
	ImGui::TextUnformatted(parent != nullptr ? parent->GetName().c_str() : "없음");

	ImGui::SeparatorText("Components");

	for (const std::unique_ptr<Component>& component : selected->GetComponents())
	{
		// 등록되지 않은 타입(게임이 등록하지 않은 컴포넌트)은 컴파일러가 정한 타입 이름으로 표시한다.
		const ComponentTypeInfo* typeInfo = ComponentTypeRegistry::Get().Find(*component);
		const char* typeName = typeInfo != nullptr ? typeInfo->name.c_str() : typeid(*component).name();
		// 같은 타입 컴포넌트가 둘이어도 머리글의 열림 상태가 섞이지 않게 컴포넌트 주소로 구분한다.
		ImGui::PushID(component.get());
		const bool isOpen = ImGui::CollapsingHeader(typeName, ImGuiTreeNodeFlags_DefaultOpen);
		// 우클릭 메뉴는 방금 그린 머리글에 붙으므로 머리글 바로 뒤에서 그린다.
		DrawComponentContextMenu(*selected, typeInfo, *component);
		if (isOpen)
		{
			if (typeInfo == nullptr) { ImGui::TextDisabled("Unregistered component type"); }
			else if (!HasVisibleFields(*typeInfo)) { ImGui::TextDisabled("표시할 속성이 없습니다."); }
			else { didModifyWorld |= EditFieldTable(*typeInfo, *component); }
			didModifyWorld |= EditCollisionSettings(*component);
			DrawCapturePreview(*component);
			DrawEnvironmentBake(*component);
			DrawMaterialFileFields(*component);
			DrawParticleEffectFields(*component);
		}
		ImGui::PopID();
	}

	// 팝업은 ID 스택으로 짝을 찾으므로 객체 ID 범위 안에서 그린다.
	DrawAddComponentMenu(*selected);

	ImGui::PopID();
	ImGui::End();
}

bool InspectorPanel::ApplyPendingComponentChange(World& world)
{
	// 꺼내면서 비워, 처리에 실패해도 다음 프레임에 같은 요청을 다시 처리하지 않는다.
	const std::optional<PendingComponentChange> change = std::exchange(pendingComponentChange, std::nullopt);
	if (!change.has_value()) { return false; }

	// 같은 프레임에 삭제 예정이 됐거나 World가 바뀌었으면 바꾸지 않는다.
	GameObject* target = world.FindGameObject(change->target);
	if (target == nullptr || target->IsPendingDestroy()) { return false; }

	if (change->kind == ComponentChangeKind::Add)
	{
		std::unique_ptr<Component> created = change->type->create();
		// 참조가 아닌 값은 붙이기 전에 써서, 붙일 때 호출되는 OnRegister와 BeginPlay가 완성된 값을 보게 한다.
		if (change->values.has_value()) { PasteComponentFields(*change->type, *change->values, *created, PasteFields::NonReference); }
		Component* added = target->AddComponent(std::move(created));
		if (added == nullptr)
		{
			Log::Write(LogLevel::Warning, "Editor", std::format("Could not add {} to {}", change->type->name, target->GetName()));
			return false;
		}
		// 참조는 대상 World에서 객체를 찾으므로 붙인 뒤에 쓴다.
		if (change->values.has_value()) { PasteComponentFields(*change->type, *change->values, *added, PasteFields::ReferenceOnly); }
		return true;
	}

	// 같은 타입은 객체당 하나이므로 실제 타입이 같은 첫 컴포넌트를 뗀다.
	const ComponentTypeRegistry& registry = ComponentTypeRegistry::Get();
	const auto& components = target->GetComponents();
	const auto found = std::find_if(components.begin(), components.end(), [&registry, &change](const std::unique_ptr<Component>& component) { return registry.Find(*component) == change->type; });
	if (found == components.end() || !target->RemoveComponent(found->get()))
	{
		Log::Write(LogLevel::Warning, "Editor", std::format("Could not remove {} from {}", change->type->name, target->GetName()));
		return false;
	}
	return true;
}

void InspectorPanel::DrawComponentContextMenu(const GameObject& selected, const ComponentTypeInfo* typeInfo, Component& component)
{
	if (!ImGui::BeginPopupContextItem("ComponentContext")) { return; }

	// 등록되지 않은 타입은 속성 정보가 없고, 내부용 타입은 다른 시스템이 상태를 관리한다.
	const bool canCopy = typeInfo != nullptr && !typeInfo->display.isInternal;
	if (ImGui::MenuItem("컴포넌트 복사", nullptr, false, canCopy))
	{
		copiedComponent = CopyComponentFields(*typeInfo, component);
	}
	// 정확히 같은 타입에만 붙인다. 부모나 자식 타입은 속성 목록이 달라 받지 않는다.
	const bool canPaste = canCopy && copiedComponent.has_value() && copiedComponent->typeName == typeInfo->name;
	if (ImGui::MenuItem("값 붙여넣기", nullptr, false, canPaste))
	{
		didModifyWorld |= PasteComponentFields(*typeInfo, *copiedComponent, component, PasteFields::All);
	}
	// 어느 머리글에서든 보인다. 함께 붙일 수 없는 타입(같은 타입, 부모나 자식 타입)이 이미 있으면 잠근다.
	const ComponentTypeInfo* copiedType = copiedComponent.has_value() ? ComponentTypeRegistry::Get().FindByName(copiedComponent->typeName) : nullptr;
	const bool canPasteAsNew = copiedType != nullptr && copiedType->create && !HasRelatedComponent(selected, *copiedType);
	if (ImGui::MenuItem("새 컴포넌트로 붙여넣기", nullptr, false, canPasteAsNew))
	{
		pendingComponentChange = PendingComponentChange{ ComponentChangeKind::Add, selected.GetObjectID(), copiedType, *copiedComponent };
	}
	ImGui::Separator();

	// 등록되지 않은 타입은 요청에 담을 타입 정보가 없고, Transform과 내부용 타입은 떼면 엔진 가정이나 저장이 깨진다.
	const bool canRemove = typeInfo != nullptr && !typeInfo->display.isInternal && dynamic_cast<const TransformComponent*>(&component) == nullptr;
	if (ImGui::MenuItem("컴포넌트 제거", nullptr, false, canRemove))
	{
		pendingComponentChange = PendingComponentChange{ ComponentChangeKind::Remove, selected.GetObjectID(), typeInfo };
	}
	ImGui::EndPopup();
}

void InspectorPanel::DrawAddComponentMenu(const GameObject& selected)
{
	constexpr const char* PopupName = "AddComponentPopup";
	// 버튼과 목록의 너비(px)다.
	constexpr float ButtonWidth = 200.0f;
	// 목록이 스크롤 없이 보여 주는 최대 줄 수다. 넘으면 목록 안에서 스크롤한다.
	constexpr int MaxVisibleRows = 12;

	ImGui::Separator();

	// 남는 가로 공간의 절반만큼 커서를 옮겨 버튼을 가운데에 둔다. 창이 버튼보다 좁으면 왼쪽에 붙인다.
	const float available = ImGui::GetContentRegionAvail().x;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (available - ButtonWidth) * 0.5f));
	// Prefab 인스턴스 안쪽 객체에 붙인 컴포넌트는 Level 저장에서 인스턴스 항목의 addedComponents로 남는다.
	if (ImGui::Button("컴포넌트 추가", ImVec2(ButtonWidth, 0.0f)))
	{
		addComponentFilter.clear();
		ImGui::OpenPopup(PopupName);
	}

	// 목록을 버튼 바로 아래에 버튼 너비로 펼친다. 가장 긴 목록이 화면 아래로 넘치고 위에는 들어가면 버튼 위로 펼친다.
	// 버튼 사각형을 매 프레임 다시 읽어, 창을 움직이거나 검색으로 목록 높이가 바뀌어도 목록이 버튼에 붙어 있게 한다.
	// 팝업이 닫혀 있으면 BeginPopup이 아래 설정을 버리므로 다른 창에 옮겨 가지 않는다.
	const ImVec2 buttonMin = ImGui::GetItemRectMin();
	const ImVec2 buttonMax = ImGui::GetItemRectMax();
	const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
	const float maxPopupHeight = ImGui::GetStyle().WindowPadding.y * 2.0f + ImGui::GetFrameHeightWithSpacing() + rowHeight * MaxVisibleRows;
	const ImGuiViewport* viewport = ImGui::GetWindowViewport();
	const bool opensUp = buttonMax.y + maxPopupHeight > viewport->WorkPos.y + viewport->WorkSize.y
		&& buttonMin.y - maxPopupHeight >= viewport->WorkPos.y;
	// 위로 펼칠 때는 목록의 아래쪽 가장자리(pivot y = 1)를 버튼 위쪽에 맞춘다. 높이 0은 내용에 맞추라는 뜻이다.
	ImGui::SetNextWindowPos(opensUp ? buttonMin : ImVec2(buttonMin.x, buttonMax.y), ImGuiCond_Always, ImVec2(0.0f, opensUp ? 1.0f : 0.0f));
	ImGui::SetNextWindowSize(ImVec2(buttonMax.x - buttonMin.x, 0.0f));
	if (!ImGui::BeginPopup(PopupName)) { return; }

	// 열린 첫 프레임에 검색 칸으로 입력을 보내 바로 타이핑할 수 있게 한다.
	if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); }
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##Filter", "검색", &addComponentFilter);

	// 보여 줄 타입을 먼저 모아 목록 높이를 정한다.
	std::vector<const ComponentTypeInfo*> types;
	ComponentTypeRegistry::Get().ForEachType([this, &types](const ComponentTypeInfo& type)
	{
		// 직접 만들 수 없는 기반 타입과 메뉴에서 숨긴 내부용 타입은 뺀다.
		// 저장되는 속성이 없는 타입은 붙이면 CaptureWorld가 실패해 저장과 Play 시작이 막히므로 뺀다.
		if (!type.create || type.display.isInternal || !ComponentTypeRegistry::HasSavedField(type)) { return; }
		if (!ContainsIgnoreCase(type.name, addComponentFilter)) { return; }
		types.push_back(&type);
	});

	if (types.empty())
	{
		ImGui::TextDisabled("검색 결과가 없습니다.");
	}
	else
	{
		// 목록만 스크롤 영역에 넣어 검색 칸은 스크롤해도 남게 한다. 테두리 없는 자식 창은 안쪽 여백이 없어 줄 높이의 합이 곧 높이다.
		const int visibleRows = std::min(static_cast<int>(types.size()), MaxVisibleRows);
		if (ImGui::BeginChild("Types", ImVec2(0.0f, rowHeight * static_cast<float>(visibleRows))))
		{
			for (const ComponentTypeInfo* type : types)
			{
				// 네 번째 인자가 false면 회색으로 보이고 누를 수 없다.
				// 자식 창(BeginChild) 안의 항목은 팝업을 자동으로 닫지 않으므로 직접 닫는다.
				if (ImGui::MenuItem(type->name.c_str(), nullptr, false, !HasRelatedComponent(selected, *type)))
				{
					pendingComponentChange = PendingComponentChange{ ComponentChangeKind::Add, selected.GetObjectID(), type };
					ImGui::CloseCurrentPopup();
				}
				// 회색으로 막힌 항목에도 뜬다. 설명 문자열에 %가 있어도 서식으로 읽지 않게 "%s"로 넘긴다.
				if (!type->display.description.empty()) { ImGui::SetItemTooltip("%s", type->display.description.c_str()); }
			}
		}
		// BeginChild는 반환값과 상관없이 EndChild로 닫는다.
		ImGui::EndChild();
	}
	ImGui::EndPopup();
}

void InspectorPanel::DrawEnvironmentBake(const Component& component)
{
	// 구운 환경을 쓰는 두 타입에서 원본 큐브를 꺼낸다. 다른 타입이거나 단색을 쓰는 SkyLight면 cubemap이 nullptr로 남는다.
	std::shared_ptr<const TextureCube> cubemap;
	if (const auto* skyLight = dynamic_cast<const SkyLightComponent*>(&component))
	{
		if (skyLight->GetSourceType() == SkyLightSourceType::Cubemap) { cubemap = skyLight->GetCubemap(); }
	}
	else if (const auto* reflectionCapture = dynamic_cast<const ReflectionCaptureComponent*>(&component)) { cubemap = reflectionCapture->GetCubemap(); }

	// 원본 큐브가 없거나 코드로 만든 큐브(경로 없음)면 구울 대상이 없다.
	if (!IsAssetUsable(cubemap) || cubemap->GetPath().empty()) { return; }
	const std::string& sourceAssetPath = cubemap->GetPath();

	// 수정 시각은 다시 확인할 신호로만 쓴다. 최신인지는 CheckBakedEnvironmentFile이 내용 해시로 판단한다.
	std::filesystem::file_time_type sourceWriteTime{};
	std::optional<std::filesystem::file_time_type> bakedWriteTime;
	std::filesystem::path sourcePath;
	if (Paths::GetAbsolutePath(sourceAssetPath, sourcePath))
	{
		std::error_code error;
		const std::filesystem::file_time_type writeTime = std::filesystem::last_write_time(sourcePath, error);
		if (!error) { sourceWriteTime = writeTime; }
		bakedWriteTime = GetBakedEnvironmentFileWriteTime(sourcePath);
	}

	// 확인은 원본 전체를 읽으므로 경로나 두 파일의 수정 시각이 달라졌을 때만 한다.
	if (bakedEnvironmentCheck.sourceAssetPath != sourceAssetPath || bakedEnvironmentCheck.sourceWriteTime != sourceWriteTime ||
		bakedEnvironmentCheck.bakedWriteTime != bakedWriteTime)
	{
		bakedEnvironmentCheck = { sourceAssetPath, sourceWriteTime, bakedWriteTime, CheckBakedEnvironmentFile(sourceAssetPath) };
	}

	const char* statusText = "IBL: 원본을 찾을 수 없음";
	if (bakedEnvironmentCheck.status.has_value())
	{
		switch (*bakedEnvironmentCheck.status)
		{
		case BakedEnvironmentFileStatus::Missing: statusText = "IBL: 베이크 필요"; break;
		case BakedEnvironmentFileStatus::Stale: statusText = "IBL: 다시 베이크 필요"; break;
		case BakedEnvironmentFileStatus::UpToDate: statusText = "IBL: 최신 상태"; break;
		}
	}
	ImGui::TextUnformatted(statusText);

	// 원본을 읽지 못하면 구울 수 없으므로 버튼을 잠근다.
	ImGui::SameLine();
	ImGui::BeginDisabled(!bakedEnvironmentCheck.status.has_value());
	if (ImGui::Button("베이크"))
	{
		// 끝날 때까지 에디터가 멈춘다. 성공과 실패 모두 다음 프레임에 상태를 다시 확인하게 기억을 비운다.
		BakeEnvironmentFile(sourceAssetPath);
		bakedEnvironmentCheck = {};
	}
	ImGui::EndDisabled();
}

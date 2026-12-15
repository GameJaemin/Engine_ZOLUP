#include "ViewportPanel.h"

#include "Camera/CameraViewInfo.h"
#include "Component/TransformComponent.h"
#include "ComponentVisualizer.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "DataHub_Resource.h"
#include "EditorAssetDragDrop.h"
#include "EditorGrid.h"
#include "EditorSelection.h"
#include "EditorViewport.h"
#include "EditorVisibility.h"
#include "GameObject.h"
#include "ObjectID.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "World.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{
	// 아이콘 배경 원의 반지름(배율 100% 기준 픽셀)이다. 클릭 판정도 같은 값을 쓴다. 쓸 때 IconScale()을 곱한다.
	constexpr float IconRadius = 11.0f;

	/** 아이콘 크기에 곱할 모니터 DPI 배율이다. ImGuiSystem::SetDpiScale이 정한 값이다. */
	float IconScale() { return ImGui::GetStyle().FontScaleDpi; }

	struct ObjectIcon
	{
		ObjectID objectID;
		// 아이콘 모양을 그리는 표시다. ComponentVisualizerRegistry가 소유하며 등록부가 살아 있는 동안 유효하다.
		const ComponentVisualizer* visualizer = nullptr;
		// 아이콘 중심의 ImGui 화면 좌표다.
		ImVec2 center;
	};

	/** 화면 안에 원점이 보이는 아이콘 객체를 World의 객체 순서대로 돌려준다. 이 순서가 그리는 순서다. world가 nullptr이면 빈 목록이다. 에디터에서 숨긴 객체와 꺼진 객체는 넣지 않는다. */
	std::vector<ObjectIcon> CollectObjectIcons(const World* world, const EditorVisibility& visibility, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		std::vector<ObjectIcon> icons;
		if (world == nullptr) { return icons; }

		const float imageWidth = imageMax.x - imageMin.x;
		const float imageHeight = imageMax.y - imageMin.y;
		if (imageWidth <= 0.0f || imageHeight <= 0.0f) { return icons; }

		Matrix4x4 projection;
		if (!cameraViewInfo.CalculateProjectionMatrix(imageWidth / imageHeight, projection)) { return icons; }
		const Matrix4x4 viewProjection = cameraViewInfo.CalculateViewMatrix() * projection;
		// 다른 객체의 컴포넌트가 아이콘을 둘 수도 있으므로(순찰 경로의 지점 등) World 전체에서 한 번 모은다.
		const std::unordered_map<const GameObject*, const ComponentVisualizer*> iconVisualizers = ComponentVisualizerRegistry::Get().CollectIcons(*world);

		for (const std::unique_ptr<GameObject>& object : world->GetGameObjects())
		{
			const GameObject& gameObject = *object;
			if (gameObject.IsPendingDestroy()) { continue; }
			if (visibility.IsHidden(gameObject) || !gameObject.IsActiveInHierarchy()) { continue; }
			const auto found = iconVisualizers.find(&gameObject);
			if (found == iconVisualizers.end()) { continue; }
			const ComponentVisualizer* visualizer = found->second;
			const TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
			if (transform == nullptr) { continue; }

			// 행 벡터 규약에서 마지막 행은 오브젝트 원점의 클립 좌표다.
			const Matrix4x4 clip = transform->GetWorldMatrix() * viewProjection;
			const float w = clip.m[3][3];
			if (!std::isfinite(w) || w <= 0.0f) { continue; }

			const float ndcX = clip.m[3][0] / w;
			const float ndcY = clip.m[3][1] / w;
			const float ndcZ = clip.m[3][2] / w;
			const bool isInside = ndcX >= -1.0f && ndcX <= 1.0f && ndcY >= -1.0f && ndcY <= 1.0f && ndcZ >= 0.0f && ndcZ <= 1.0f;
			if (!isInside) { continue; }

			const float x = imageMin.x + (ndcX + 1.0f) * 0.5f * imageWidth;
			const float y = imageMin.y + (1.0f - ndcY) * 0.5f * imageHeight;
			icons.push_back(ObjectIcon{ gameObject.GetObjectID(), visualizer, ImVec2{ x, y } });
		}
		return icons;
	}

	/** 아이콘을 받은 순서대로 그린다. 뒤의 것이 위에 그려진다. */
	void DrawObjectIcons(const std::vector<ObjectIcon>& icons, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		constexpr ImU32 IconBackground = IM_COL32(25, 30, 38, 230);
		constexpr ImU32 IconForeground = IM_COL32(244, 220, 144, 255);

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		const float scale = IconScale();
		drawList->PushClipRect(imageMin, imageMax, true);
		for (const ObjectIcon& icon : icons)
		{
			drawList->AddCircleFilled(icon.center, IconRadius * scale, IconBackground);
			icon.visualizer->drawIcon(*drawList, icon.center, IconForeground, scale);
		}
		drawList->PopClipRect();
	}

	/** point(ImGui 화면 좌표)가 아이콘 원 안이면 그 객체의 ID를 돌려준다. 겹치면 맨 위에 그려진 것이다. 없으면 nullopt다. */
	std::optional<ObjectID> FindIconAt(const std::vector<ObjectIcon>& icons, const ImVec2& point)
	{
		std::optional<ObjectID> found;
		const float radius = IconRadius * IconScale();
		for (const ObjectIcon& icon : icons)
		{
			const float dx = point.x - icon.center.x;
			const float dy = point.y - icon.center.y;
			// 뒤의 아이콘이 위에 그려지므로 마지막으로 맞은 것을 남긴다.
			if (dx * dx + dy * dy <= radius * radius) { found = icon.objectID; }
		}
		return found;
	}

	/** 아이콘 중심이 사각형(ImGui 화면 좌표, 경계 포함) 안인 객체의 ID를 그리는 순서대로 돌려준다. */
	std::vector<ObjectID> FindIconsInBox(const std::vector<ObjectIcon>& icons, const ImVec2& boxMin, const ImVec2& boxMax)
	{
		std::vector<ObjectID> found;
		for (const ObjectIcon& icon : icons)
		{
			const bool isInsideX = icon.center.x >= boxMin.x && icon.center.x <= boxMax.x;
			const bool isInsideY = icon.center.y >= boxMin.y && icon.center.y <= boxMax.y;
			if (isInsideX && isInsideY) { found.push_back(icon.objectID); }
		}
		return found;
	}

	/** ImGui 화면 좌표를 이미지 왼쪽 위가 (0, 0), 오른쪽 아래가 (1, 1)인 좌표로 바꾼다. */
	Vector2 ToImageUV(const ImVec2& point, const ImVec2& imageMin, const ImVec2& imageSize)
	{
		return Vector2{ (point.x - imageMin.x) / imageSize.x, (point.y - imageMin.y) / imageSize.y };
	}

	/** 끌고 있는 선택 사각형을 이미지 안으로 잘라 그린다. */
	void DrawSelectionBox(const ImVec2& boxMin, const ImVec2& boxMax, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		constexpr ImU32 BoxFill = IM_COL32(80, 140, 230, 40);
		constexpr ImU32 BoxBorder = IM_COL32(80, 140, 230, 220);

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->PushClipRect(imageMin, imageMax, true);
		drawList->AddRectFilled(boxMin, boxMax, BoxFill);
		drawList->AddRect(boxMin, boxMax, BoxBorder);
		drawList->PopClipRect();
	}

	Matrix4x4 CalculateParentWorldRotation(const GameObject& object)
	{
		Matrix4x4 parentWorldRotation;
		const GameObject* parent = object.GetParent();
		while (parent != nullptr)
		{
			const TransformComponent* parentTransform = parent->GetComponent<TransformComponent>();
			const Matrix4x4 parentLocalRotation = Matrix4x4::CreateFromQuaternion(parentTransform->GetTransform().rotation);
			parentWorldRotation = parentWorldRotation * parentLocalRotation;
			parent = parent->GetParent();
		}

		return parentWorldRotation;
	}

	float ApplyScaleRatio(float initialScale, float ratio)
	{
		// ImGuizmo의 행렬 계산에서 생긴 1배 주변 오차로 다른 축이 바뀌지 않게 한다.
		constexpr float UnitRatioTolerance = 1.0e-6f;
		return std::abs(ratio - 1.0f) <= UnitRatioTolerance ? initialScale : initialScale * ratio;
	}

	Vector3 GetWorldPosition(const TransformComponent& transform)
	{
		const Matrix4x4 worldMatrix = transform.GetWorldMatrix();
		return Vector3{ worldMatrix.m[3][0], worldMatrix.m[3][1], worldMatrix.m[3][2] };
	}

	/** 월드 위치를 부모 기준 위치로 바꿔 넣는다. Transform이 없거나 부모의 역행렬을 못 구하면 그대로 두고 false를 반환한다. */
	bool SetWorldPosition(GameObject& gameObject, const Vector3& worldPosition)
	{
		TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		if (transform == nullptr) { return false; }

		// 위치는 부모 기준으로 저장되므로 부모 월드 행렬의 역행렬로 바꾼다. 루트면 월드 위치가 곧 로컬 위치다.
		Vector3 localPosition = worldPosition;
		if (const GameObject* parent = gameObject.GetParent())
		{
			const TransformComponent* parentTransform = parent->GetComponent<TransformComponent>();
			if (parentTransform == nullptr) { return false; }

			Matrix4x4 inverseParentMatrix;
			if (!parentTransform->GetWorldMatrix().GetAffineInverse(inverseParentMatrix)) { return false; }
			localPosition = inverseParentMatrix.TransformPoint(worldPosition);
		}
		if (!std::isfinite(localPosition.x) || !std::isfinite(localPosition.y) || !std::isfinite(localPosition.z)) { return false; }

		transform->SetPosition(localPosition);
		return true;
	}

	/** 객체의 월드 위치를 worldDelta만큼 옮긴다. 실패 조건은 SetWorldPosition과 같다. */
	bool MoveByWorldDelta(GameObject& gameObject, const Vector3& worldDelta)
	{
		const TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		if (transform == nullptr) { return false; }

		return SetWorldPosition(gameObject, GetWorldPosition(*transform) + worldDelta);
	}

	/** 회전 행렬을 정규화한 쿼터니언으로 바꾼다. 길이가 0이거나 유한하지 않으면 nullopt다. */
	std::optional<Quaternion> ToNormalizedRotation(const Matrix4x4& rotationMatrix)
	{
		const Quaternion rotation = Quaternion::CreateFromRotationMatrix(rotationMatrix);
		const float lengthSquared = rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z + rotation.w * rotation.w;
		if (lengthSquared <= 0.0f || !std::isfinite(lengthSquared)) { return std::nullopt; }

		const float inverseLength = 1.0f / std::sqrt(lengthSquared);
		return Quaternion{ rotation.x * inverseLength, rotation.y * inverseLength, rotation.z * inverseLength, rotation.w * inverseLength };
	}

	/**
	 * 객체를 pivot을 중심으로 worldDeltaRotation만큼 공전시키고, 자기 회전에도 같은 회전을 더한다.
	 * worldDeltaRotation은 위치 이동이 없는 월드 기준 회전 행렬이다. 실패하면 위치와 회전 모두 그대로 두고 false를 반환한다.
	 */
	bool RotateAroundPivot(GameObject& gameObject, const Matrix4x4& worldDeltaRotation, const Vector3& pivot)
	{
		TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		if (transform == nullptr) { return false; }

		// 축별 크기나 반전이 섞이지 않도록 계층의 회전만 합성한다. 행 벡터 규칙이라 새 월드 회전 = 지금 월드 회전 * 변화량이다.
		const Matrix4x4 parentWorldRotation = CalculateParentWorldRotation(gameObject);
		Matrix4x4 inverseParentRotation;
		if (!parentWorldRotation.GetAffineInverse(inverseParentRotation)) { return false; }

		const Matrix4x4 localRotation = Matrix4x4::CreateFromQuaternion(transform->GetTransform().rotation);
		const std::optional<Quaternion> newLocalRotation = ToNormalizedRotation(localRotation * parentWorldRotation * worldDeltaRotation * inverseParentRotation);
		if (!newLocalRotation.has_value()) { return false; }

		// 피벗에 있는 객체(대표 객체)는 위치를 다시 쓰지 않는다. 역행렬 계산의 작은 오차가 프레임마다 쌓이지 않게 하기 위해서다.
		const Vector3 offset = GetWorldPosition(*transform) - pivot;
		if (offset.x != 0.0f || offset.y != 0.0f || offset.z != 0.0f)
		{
			if (!SetWorldPosition(gameObject, pivot + worldDeltaRotation.TransformPoint(offset))) { return false; }
		}

		Transform localTransform = transform->GetTransform();
		localTransform.rotation = *newLocalRotation;
		transform->SetTransform(localTransform);
		return true;
	}

	/** 위치 칸을 비운 행렬이다. 회전만 비교하거나 합성할 때 쓴다. */
	Matrix4x4 RemoveTranslation(Matrix4x4 matrix)
	{
		matrix.m[3][0] = 0.0f;
		matrix.m[3][1] = 0.0f;
		matrix.m[3][2] = 0.0f;
		return matrix;
	}

	// 고를 수 있는 스냅 간격이다. 이동은 월드 단위, 회전은 도, 크기는 드래그 시작 크기에 대한 배율이다.
	constexpr float MoveSnapSteps[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f };
	constexpr float RotateSnapSteps[] = { 5.0f, 10.0f, 15.0f, 30.0f, 45.0f, 90.0f };
	constexpr float ScaleSnapSteps[] = { 0.1f, 0.25f, 0.5f, 1.0f };

	// 뷰 종류 콤보에 나열하는 순서다.
	constexpr EditorViewType ViewTypes[] = { EditorViewType::Perspective, EditorViewType::Top, EditorViewType::Bottom,
		EditorViewType::Front, EditorViewType::Back, EditorViewType::Left, EditorViewType::Right };

	const char* GetViewTypeName(EditorViewType viewType)
	{
		switch (viewType)
		{
		case EditorViewType::Top: return "Top";
		case EditorViewType::Bottom: return "Bottom";
		case EditorViewType::Front: return "Front";
		case EditorViewType::Back: return "Back";
		case EditorViewType::Left: return "Left";
		case EditorViewType::Right: return "Right";
		case EditorViewType::Perspective: break;
		}
		return "Perspective";
	}

	// 뷰 모드 콤보에 나열하는 순서다.
	constexpr SceneViewMode ViewModes[] = { SceneViewMode::Lit, SceneViewMode::Unlit };

	const char* GetViewModeName(SceneViewMode viewMode)
	{
		switch (viewMode)
		{
		case SceneViewMode::Unlit: return "Unlit";
		case SceneViewMode::Lit: break;
		}
		return "Lit";
	}

	/** 앞 항목과 같은 줄에 라벨 없는 스냅 체크박스, 간격 입력칸, 프리셋 콤보를 그린다. id는 창 안에서 고유해야 한다. */
	void DrawSnapControl(const char* id, ViewportSnapSetting& setting, std::span<const float> steps)
	{
		ImGui::PushID(id);
		ImGui::SameLine();
		ImGui::Checkbox("##Enabled", &setting.isEnabled);
		ImGui::SetItemTooltip("Snap");

		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		// 입력 중의 0이나 빈 값이 스냅 간격이 되지 않도록, 입력을 끝냈을 때 0보다 큰 값만 받는다.
		float typedStep = setting.step;
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.0f);
		ImGui::InputFloat("##StepInput", &typedStep, 0.0f, 0.0f, "%g");
		if (ImGui::IsItemDeactivatedAfterEdit() && typedStep > 0.0f) { setting.step = typedStep; }

		ImGui::SameLine(0.0f, 0.0f);
		if (ImGui::BeginCombo("##StepPreset", nullptr, ImGuiComboFlags_NoPreview))
		{
			for (const float step : steps)
			{
				char text[16];
				std::snprintf(text, sizeof(text), "%g", step);
				if (ImGui::Selectable(text, step == setting.step)) { setting.step = step; }
			}
			ImGui::EndCombo();
		}
		ImGui::PopID();
	}

	// DrawTransformGizmo가 한 프레임 동안 한 일이다.
	struct TransformGizmoResult
	{
		// 기즈모를 그렸으면 true다. false면 호출자가 ImGuizmo 입력을 끄고, 클릭을 기즈모가 가져가지 않은 것으로 본다.
		bool wasDrawn = false;
		// 드래그로 선택 객체의 Transform을 바꿨으면 true다.
		bool didChangeTransform = false;
	};

	/** panelIndex는 기즈모 ID를 창마다 다르게 만든다. snapStep은 gizmoMode에 맞는 스냅 간격이다. nullopt면 스냅 없이 움직인다. */
	TransformGizmoResult DrawTransformGizmo(EditorSelection& selection, const EditorViewport& viewport, int panelIndex, ViewportGizmoMode gizmoMode, std::optional<float> snapStep, std::vector<ViewportScaleDragStart>& scaleDragStarts, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		GameObject* selected = selection.GetSelectedGameObject();
		if (selected == nullptr || selected->IsPendingDestroy()) { return {}; }

		TransformComponent* transform = selected->GetComponent<TransformComponent>();
		if (transform == nullptr) { return {}; }

		const float imageWidth = imageMax.x - imageMin.x;
		const float imageHeight = imageMax.y - imageMin.y;
		if (imageWidth <= 0.0f || imageHeight <= 0.0f) { return {}; }

		const CameraViewInfo cameraViewInfo = viewport.GetCameraViewInfo();
		Matrix4x4 projection;
		if (!cameraViewInfo.CalculateProjectionMatrix(imageWidth / imageHeight, projection)) { return {}; }

		const Matrix4x4 view = cameraViewInfo.CalculateViewMatrix();
		const Matrix4x4 worldMatrix = transform->GetWorldMatrix();
		const Vector3 worldPosition{ worldMatrix.m[3][0], worldMatrix.m[3][1], worldMatrix.m[3][2] };
		const Matrix4x4 worldTranslation = Matrix4x4::CreateTranslation(worldPosition);

		const bool isOrthographic = cameraViewInfo.projectionMode == CameraProjectionMode::Orthographic;
		// ImGuizmo 1.10은 원근 투영의 이 깊이에서 내부 클립 영역을 해제하지 않고 반환한다.
		const Matrix4x4 clipMatrix = worldTranslation * (view * projection);
		constexpr float ImGuizmoMinClipZ = 0.001f;
		if (!isOrthographic && clipMatrix.m[3][2] < ImGuizmoMinClipZ) { return {}; }

		const bool isMoveMode = gizmoMode == ViewportGizmoMode::Move;
		const bool isRotateMode = gizmoMode == ViewportGizmoMode::Rotate;
		const bool isScaleMode = gizmoMode == ViewportGizmoMode::Scale;

		ImGuizmo::OPERATION operation = ImGuizmo::TRANSLATE;
		if (isRotateMode)
		{
			operation = ImGuizmo::ROTATE_X | ImGuizmo::ROTATE_Y | ImGuizmo::ROTATE_Z;
		}
		else if (isScaleMode)
		{
			operation = ImGuizmo::SCALE;
		}

		const ImGuizmo::MODE coordinateMode = isScaleMode ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
		Matrix4x4 gizmoMatrix = worldTranslation;

		// 루트 객체는 부모 변환이 없으므로 변환을 되돌릴 때 단위 행렬을 쓴다.
		Matrix4x4 inverseParentMatrix;
		bool hasParentInverse = true;
		if (isMoveMode)
		{
			const GameObject* parent = selected->GetParent();
			if (parent != nullptr)
			{
				const TransformComponent* parentTransform = parent->GetComponent<TransformComponent>();
				hasParentInverse = parentTransform->GetWorldMatrix().GetAffineInverse(inverseParentMatrix);
			}
		}
		else
		{
			// 축별 크기나 반전이 섞이지 않도록 계층의 회전만 합성한다.
			const Matrix4x4 parentWorldRotation = CalculateParentWorldRotation(*selected);
			const Matrix4x4 localRotation = Matrix4x4::CreateFromQuaternion(transform->GetTransform().rotation);
			gizmoMatrix = localRotation * parentWorldRotation * worldTranslation;
			if (isRotateMode)
			{
				hasParentInverse = parentWorldRotation.GetAffineInverse(inverseParentMatrix);
			}
		}

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->PushClipRect(imageMin, imageMax, true);
		ImGuizmo::SetDrawlist(drawList);
		ImGuizmo::SetRect(imageMin.x, imageMin.y, imageWidth, imageHeight);
		ImGuizmo::SetOrthographic(isOrthographic);
		// 같은 객체의 기즈모를 여러 창에 그려도 ID가 겹치지 않게 창 번호를 먼저 넣는다.
		ImGuizmo::PushID(panelIndex);
		ImGuizmo::PushID(selected);
		// 지난 프레임에 이 기즈모를 끌고 있지 않았으면 이번이 드래그 시작 프레임이다.
		const bool isDragStartFrame = !ImGuizmo::IsUsing();
		if (ImGuizmo::IsUsingAny() && !ImGuizmo::IsUsing())
		{
			// 다른 객체에서 시작한 드래그가 새 선택으로 이어지지 않게 한다.
			ImGuizmo::Enable(false);
		}

		const bool canUseGizmo = hasParentInverse && !viewport.IsCameraControlActive() && ImGui::IsMousePosValid();
		ImGuizmo::Enable(canUseGizmo);

		if (isScaleMode && canUseGizmo && !ImGuizmo::IsUsing() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			// 조상이 선택된 객체는 조상을 따라 커지므로 넣지 않는다.
			scaleDragStarts.clear();
			for (GameObject* object : selection.GetSelectedGameObjects())
			{
				if (object->IsPendingDestroy() || selection.HasSelectedAncestor(*object)) { continue; }
				if (const TransformComponent* objectTransform = object->GetComponent<TransformComponent>())
				{
					scaleDragStarts.push_back({ object, objectTransform->GetScale() });
				}
			}
		}

		// ImGuizmo 스타일의 굵기와 크기는 배율 100% 기준 픽셀이라 그리는 동안만 DPI 배율을 곱하고 그린 뒤 복원한다.
		ImGuizmo::Style& style = ImGuizmo::GetStyle();
		const ImGuizmo::Style originalStyle = style;
		const float dpi = ImGui::GetStyle().FontScaleDpi;
		style.TranslationLineThickness *= dpi;
		style.TranslationLineArrowSize *= dpi;
		style.RotationLineThickness *= dpi;
		style.RotationOuterLineThickness *= dpi;
		style.ScaleLineThickness *= dpi;
		style.ScaleLineCircleSize *= dpi;
		style.HatchedAxisLineThickness *= dpi;
		style.CenterCircleSize *= dpi;
		if (isRotateMode)
		{
			const ImVec4 highlightColor(1.0f, 0.83f, 0.36f, 1.0f);
			style.Colors[ImGuizmo::DIRECTION_X] = ImVec4(1.0f, 0.38f, 0.43f, 1.0f);
			style.Colors[ImGuizmo::DIRECTION_Y] = ImVec4(0.45f, 0.86f, 0.45f, 1.0f);
			style.Colors[ImGuizmo::DIRECTION_Z] = ImVec4(0.40f, 0.66f, 1.0f, 1.0f);
			style.Colors[ImGuizmo::SELECTION] = highlightColor;
			style.Colors[ImGuizmo::ROTATION_USING_BORDER] = highlightColor;
			ImVec4& rotationFill = style.Colors[ImGuizmo::ROTATION_USING_FILL];
			rotationFill = ImVec4(highlightColor.x, highlightColor.y, highlightColor.z, rotationFill.w);
		}

		Matrix4x4 scaleDelta;
		float* deltaMatrix = isScaleMode ? &scaleDelta.m[0][0] : nullptr;
		// ImGuizmo는 이동에 축별 값 3개를, 회전과 크기에 첫 번째 값만 읽는다.
		const float snapValue = snapStep.value_or(0.0f);
		const float snapValues[3] = { snapValue, snapValue, snapValue };
		const float* snap = snapStep.has_value() ? snapValues : nullptr;
		// 회전 변화량을 구하려고 Manipulate가 바꾸기 전 값을 남긴다.
		const Matrix4x4 gizmoMatrixBefore = gizmoMatrix;
		const bool changed = ImGuizmo::Manipulate(&view.m[0][0], &projection.m[0][0], operation, coordinateMode, &gizmoMatrix.m[0][0], deltaMatrix, snap);
		// ImGuizmo 스타일은 전역이라 다음 프레임에 배율을 다시 곱하지 않도록, 그리고 회전 색이 Move에 남지 않도록 복원한다.
		style = originalStyle;

		if (!isMoveMode && ImGuizmo::IsUsing() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			// ImGuizmo 1.10은 창 밖의 회전 및 크기 드래그에서 버튼 해제를 건너뛸 수 있다.
			ImGuizmo::Enable(false);
		}
		ImGuizmo::PopID();
		ImGuizmo::PopID();
		drawList->PopClipRect();

		if (!canUseGizmo || !changed) { return { .wasDrawn = true }; }

		if (isScaleMode)
		{
			// 배율은 누적값이므로 직전 프레임의 크기 대신 드래그 시작값에 적용한다. 각 객체의 자기 로컬 축에 같은 배율을 곱한다.
			bool scaledAny = false;
			for (const ViewportScaleDragStart& start : scaleDragStarts)
			{
				// 선택에서 빠진 객체는 파괴되었을 수 있으므로 포인터를 따라가지 않는다. IsSelected는 주소만 비교한다.
				if (!selection.IsSelected(start.gameObject) || start.gameObject->IsPendingDestroy()) { continue; }
				TransformComponent* objectTransform = start.gameObject->GetComponent<TransformComponent>();
				if (objectTransform == nullptr) { continue; }

				const Vector3 newScale{
					ApplyScaleRatio(start.scale.x, scaleDelta.m[0][0]),
					ApplyScaleRatio(start.scale.y, scaleDelta.m[1][1]),
					ApplyScaleRatio(start.scale.z, scaleDelta.m[2][2]),
				};
				if (!std::isfinite(newScale.x) || !std::isfinite(newScale.y) || !std::isfinite(newScale.z)) { continue; }

				// ImGuizmo는 실제 배율 변화가 없어도 changed를 돌려줄 수 있다. 같은 값이면 쓰지 않아 편집으로 알리지 않는다.
				const Vector3 currentScale = objectTransform->GetScale();
				if (newScale.x == currentScale.x && newScale.y == currentScale.y && newScale.z == currentScale.z) { continue; }

				objectTransform->SetScale(newScale);
				scaledAny = true;
			}
			return { .wasDrawn = true, .didChangeTransform = scaledAny };
		}

		if (isMoveMode)
		{
			// 대표 객체가 이번 프레임에 움직인 월드 거리다.
			const Vector3 worldDelta = Vector3{ gizmoMatrix.m[3][0], gizmoMatrix.m[3][1], gizmoMatrix.m[3][2] } - worldPosition;
			if (!std::isfinite(worldDelta.x) || !std::isfinite(worldDelta.y) || !std::isfinite(worldDelta.z)) { return { .wasDrawn = true }; }
			// ImGuizmo는 실제 이동이 없어도 changed를 돌려줄 수 있다. 바뀐 것이 없으면 편집으로 알리지 않는다.
			if (worldDelta.x == 0.0f && worldDelta.y == 0.0f && worldDelta.z == 0.0f) { return { .wasDrawn = true }; }

			// 대표 객체를 포함해 조상이 선택되지 않은 객체를 모두 같은 거리만큼 옮긴다. 조상이 선택된 객체는 조상을 따라 움직인다.
			bool movedAny = false;
			for (GameObject* object : selection.GetSelectedGameObjects())
			{
				if (object->IsPendingDestroy() || selection.HasSelectedAncestor(*object)) { continue; }
				if (MoveByWorldDelta(*object, worldDelta)) { movedAny = true; }
			}
			return { .wasDrawn = true, .didChangeTransform = movedAny };
		}

		// ImGuizmo 1.10은 회전 드래그 시작 프레임에 기준각의 float 오차를 스냅과 함께 적용할 수 있다. 이 프레임은 마우스가 움직이기 전이므로 버린다.
		if (isDragStartFrame) { return { .wasDrawn = true }; }

		// ImGuizmo는 실제 회전이 없어도 changed를 돌려줄 수 있다. 바뀐 것이 없으면 편집으로 알리지 않는다.
		if (std::equal(&gizmoMatrix.m[0][0], &gizmoMatrix.m[0][0] + 16, &gizmoMatrixBefore.m[0][0])) { return { .wasDrawn = true }; }

		// 대표 객체의 월드 회전이 이번 프레임에 바뀐 양이다. 새 월드 회전 = 이전 월드 회전 * 변화량이므로 이전 회전의 역행렬을 앞에 곱한다.
		Matrix4x4 inverseOldWorldRotation;
		if (!RemoveTranslation(gizmoMatrixBefore).GetAffineInverse(inverseOldWorldRotation)) { return { .wasDrawn = true }; }
		const Matrix4x4 worldDeltaRotation = inverseOldWorldRotation * RemoveTranslation(gizmoMatrix);

		// 대표 객체를 포함해 조상이 선택되지 않은 객체를 모두 대표 객체 위치를 중심으로 돌린다. 조상이 선택된 객체는 조상을 따라 돈다.
		bool rotatedAny = false;
		for (GameObject* object : selection.GetSelectedGameObjects())
		{
			if (object->IsPendingDestroy() || selection.HasSelectedAncestor(*object)) { continue; }
			if (RotateAroundPivot(*object, worldDeltaRotation, worldPosition)) { rotatedAny = true; }
		}
		return { .wasDrawn = true, .didChangeTransform = rotatedAny };
	}
}

ViewportPanel::ViewportPanel(int inIndex)
	: windowName(inIndex == 0 ? std::string("Viewport") : "Viewport " + std::to_string(inIndex + 1))
	, index(inIndex)
{
}

std::optional<std::string> ViewportPanel::Draw(EditorViewport& viewport, ViewportGizmoSettings& gizmoSettings, bool* isOpen,
	EditorSelection& selection, const EditorVisibility& visibility, const World* world, bool isMaximized)
{
	wasImageCameraPressed = false;
	pickClick.reset();
	boxSelect.reset();
	didModifyWorld = false;
	wasMaximizeTogglePressed = false;

	if (!ImGui::Begin(windowName.c_str(), isOpen))
	{
		leftPressPosition.reset();
		ImGuizmo::Enable(false);
		ImGui::End();
		return std::nullopt;
	}

	// 새 뷰포트 창을 처음 붙일 칸으로 쓰이므로, 최대화 공간의 칸은 남기지 않는다.
	if (!isMaximized) { dockID = ImGui::GetWindowDockID(); }

	// Play World가 게임 입력을 받을지는 이 패널의 포커스로 정한다.
	viewport.SetPanelFocused(ImGui::IsWindowFocused());

	const bool isGizmoModeLocked = ImGuizmo::IsUsingAny() || viewport.IsCameraControlActive();
	// 모드 전환만 조작 중에 막는다. 각 모드 옆의 스냅 설정은 항상 바꿀 수 있다.
	const float modeGroupSpacing = ImGui::GetFontSize();
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Select", gizmoSettings.mode == ViewportGizmoMode::Select))
	{
		gizmoSettings.mode = ViewportGizmoMode::Select;
	}
	ImGui::EndDisabled();

	ImGui::SameLine(0.0f, modeGroupSpacing);
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Move", gizmoSettings.mode == ViewportGizmoMode::Move))
	{
		gizmoSettings.mode = ViewportGizmoMode::Move;
	}
	ImGui::EndDisabled();
	DrawSnapControl("MoveSnap", gizmoSettings.moveSnap, MoveSnapSteps);

	ImGui::SameLine(0.0f, modeGroupSpacing);
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Rotate", gizmoSettings.mode == ViewportGizmoMode::Rotate))
	{
		gizmoSettings.mode = ViewportGizmoMode::Rotate;
	}
	ImGui::EndDisabled();
	DrawSnapControl("RotateSnap", gizmoSettings.rotateSnap, RotateSnapSteps);

	ImGui::SameLine(0.0f, modeGroupSpacing);
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Scale", gizmoSettings.mode == ViewportGizmoMode::Scale))
	{
		gizmoSettings.mode = ViewportGizmoMode::Scale;
	}
	ImGui::EndDisabled();
	DrawSnapControl("ScaleSnap", gizmoSettings.scaleSnap, ScaleSnapSteps);

	ImGui::SameLine(0.0f, modeGroupSpacing);
	// 기즈모 모드와 스냅 묶음, 카메라 설정(뷰 종류, 속도) 묶음을 세로선으로 나눈다.
	ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
	ImGui::SameLine(0.0f, modeGroupSpacing);
	// 뷰 종류다. Show처럼 버튼 + 팝업이며 버튼 글자는 현재 종류다. ### 뒤는 ID라서 글자가 바뀌어도 같은 버튼이다.
	// 카메라를 조작하는 도중에는 시점이 갑자기 바뀌지 않게 버튼과 팝업 항목을 함께 막는다.
	ImGui::BeginDisabled(viewport.IsCameraControlActive());
	const EditorViewType currentViewType = viewport.GetViewType();
	char viewTypeLabel[32];
	std::snprintf(viewTypeLabel, sizeof(viewTypeLabel), "%s###ViewType", GetViewTypeName(currentViewType));
	if (ImGui::Button(viewTypeLabel)) { ImGui::OpenPopup("ViewTypes"); }
	if (ImGui::BeginPopup("ViewTypes"))
	{
		// 하나만 고르는 값이라 라디오 버튼이며, 고르면 닫는다.
		for (const EditorViewType viewType : ViewTypes)
		{
			if (ImGui::RadioButton(GetViewTypeName(viewType), viewType == currentViewType))
			{
				viewport.SetViewType(viewType);
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::EndPopup();
	}
	ImGui::EndDisabled();

	// 키 이동 속도(cm/초)다. 직교 뷰는 키로 이동하지 않으므로 막는다. ### 뒤는 ID라서 숫자가 바뀌어도 같은 버튼이다.
	ImGui::SameLine();
	EditorCameraController& cameraController = viewport.GetCameraController();
	ImGui::BeginDisabled(viewport.GetCameraViewInfo().projectionMode == CameraProjectionMode::Orthographic);
	char speedLabel[48];
	std::snprintf(speedLabel, sizeof(speedLabel), "Speed %.0f###CameraSpeed", cameraController.GetMoveSpeed());
	if (ImGui::Button(speedLabel)) { ImGui::OpenPopup("CameraSpeed"); }
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("CameraSpeed"))
	{
		// 범위가 넓어 로그 눈금을 써야 느린 속도도 세밀하게 고를 수 있다.
		float moveSpeed = cameraController.GetMoveSpeed();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
		if (ImGui::SliderFloat("##SpeedSlider", &moveSpeed, EditorCameraController::MinMoveSpeed, EditorCameraController::MaxMoveSpeed, "%.0f", ImGuiSliderFlags_Logarithmic))
		{
			cameraController.SetMoveSpeed(moveSpeed);
		}

		// 직접 입력이다. 범위 밖 값은 SetMoveSpeed가 끝값으로 자른다.
		// 입력 중에도 바로 반영해야 팝업 밖을 눌러 닫았을 때 친 값이 사라지지 않는다.
		ImGui::SameLine();
		float typedSpeed = cameraController.GetMoveSpeed();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.0f);
		if (ImGui::InputFloat("cm/s", &typedSpeed, 0.0f, 0.0f, "%.0f"))
		{
			cameraController.SetMoveSpeed(typedSpeed);
		}
		ImGui::EndPopup();
	}

	// Maximize, 뷰 모드, Show를 한 묶음으로 툴바 오른쪽 끝에 붙인다. 창이 좁아 앞 항목과 겹치면 Speed 바로 뒤에 둔다.
	// 뷰 모드와 Show는 둘 다 보여 주는 방식을 정하므로 나란히 둔다.
	// ### 뒤는 ID라서 글자가 Restore로 바뀌어도 같은 버튼이다.
	ImGui::SameLine(0.0f, modeGroupSpacing);
	const char* maximizeLabel = isMaximized ? "Restore###Maximize" : "Maximize###Maximize";
	const ImGuiStyle& style = ImGui::GetStyle();
	const float maximizeButtonWidth = ImGui::CalcTextSize(maximizeLabel, nullptr, true).x + style.FramePadding.x * 2.0f;
	// 뷰 모드도 Show처럼 버튼 + 팝업이며 버튼 글자는 현재 모드다.
	const SceneViewMode currentViewMode = viewport.GetViewMode();
	char viewModeLabel[32];
	std::snprintf(viewModeLabel, sizeof(viewModeLabel), "%s###ViewMode", GetViewModeName(currentViewMode));
	const float viewModeButtonWidth = ImGui::CalcTextSize(viewModeLabel, nullptr, true).x + style.FramePadding.x * 2.0f;
	const float showButtonWidth = ImGui::CalcTextSize("Show").x + style.FramePadding.x * 2.0f;
	const float rightAlignOffset = ImGui::GetContentRegionAvail().x
		- (maximizeButtonWidth + style.ItemSpacing.x + viewModeButtonWidth + style.ItemSpacing.x + showButtonWidth);
	if (rightAlignOffset > 0.0f) { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + rightAlignOffset); }
	if (ImGui::Button(maximizeLabel)) { wasMaximizeTogglePressed = true; }
	ImGui::SameLine();
	if (ImGui::Button(viewModeLabel)) { ImGui::OpenPopup("ViewModes"); }
	if (ImGui::BeginPopup("ViewModes"))
	{
		// 하나만 고르는 값이라 라디오 버튼이며, 고르면 닫는다.
		for (const SceneViewMode viewMode : ViewModes)
		{
			if (ImGui::RadioButton(GetViewModeName(viewMode), viewMode == currentViewMode))
			{
				viewport.SetViewMode(viewMode);
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Show")) { ImGui::OpenPopup("ShowFlags"); }
	if (ImGui::BeginPopup("ShowFlags"))
	{
		// Checkbox는 눌러도 팝업을 닫지 않아 여러 항목을 한 번에 바꿀 수 있다.
		EditorShowFlags& showFlags = viewport.GetShowFlags();
		// Editor와 Debug View는 뷰포트가 가진 칸이고, 그 사이 묶음은 선 표시 등록부가 정한다.
		ImGui::SeparatorText("Editor");
		ImGui::Checkbox("Transform", &showFlags.transformGizmo);
		ImGui::Checkbox("Selection Outline", &showFlags.selectionOutline);
		ImGui::Checkbox("Grid", &showFlags.grid);
		ImGui::Checkbox("Icons", &showFlags.icons);
		for (const VisualizerShowGroup& group : ComponentVisualizerRegistry::Get().GetShowGroups())
		{
			ImGui::SeparatorText(group.category.c_str());
			for (const std::string& name : group.showNames)
			{
				// 체크박스는 bool이 필요해서, 집합에 없으면 켜진 것으로 바꿔 넘긴 뒤 바뀐 값을 집합에 되돌린다.
				bool isShown = !showFlags.hiddenVisualizers.contains(name);
				if (ImGui::Checkbox(name.c_str(), &isShown))
				{
					if (isShown) { showFlags.hiddenVisualizers.erase(name); }
					else { showFlags.hiddenVisualizers.insert(name); }
				}
			}
		}
		ImGui::SeparatorText("Debug View");
		ImGui::Checkbox("Fur Mask", &showFlags.furMask);
		ImGui::EndPopup();
	}

	const ViewportGizmoMode gizmoMode = gizmoSettings.mode;
	const ViewportSnapSetting& currentSnap = gizmoMode == ViewportGizmoMode::Move ? gizmoSettings.moveSnap : (gizmoMode == ViewportGizmoMode::Rotate ? gizmoSettings.rotateSnap : gizmoSettings.scaleSnap);
	// Ctrl을 누르는 동안은 현재 모드의 토글과 반대로 동작한다.
	const bool useSnap = currentSnap.isEnabled != ImGui::GetIO().KeyCtrl;
	const std::optional<float> snapStep = useSnap ? std::optional<float>(currentSnap.step) : std::nullopt;

	std::optional<std::string> droppedPrefabPath;
	TransformGizmoResult gizmoResult;
	bool isImageHovered = false;
	bool isImageDrawn = false;
	const ImVec2 availableSize = ImGui::GetContentRegionAvail();

	// 정수 픽셀로 바꿨을 때 너비와 높이가 모두 1 이상인 경우만 준비한다.
	if (availableSize.x >= 1.0f && availableSize.y >= 1.0f)
	{
		const std::uint32_t width = static_cast<std::uint32_t>(availableSize.x);
		const std::uint32_t height = static_cast<std::uint32_t>(availableSize.y);

		if (!viewport.PrepareRenderTarget(width, height))
		{
			ImGui::TextUnformatted("Could not prepare the viewport render target.");
		}
		else
		{
			const Hakko::DataHub::TexID textureID = viewport.GetRenderTarget()->FindTextureID();

			if (textureID != 0)
			{
				const ImVec2 imageSize{ static_cast<float>(width), static_cast<float>(height) };
				ImGui::Image(static_cast<ImTextureID>(textureID), imageSize);
				isImageHovered = ImGui::IsItemHovered();
				const ImVec2 imageMin = ImGui::GetItemRectMin();
				const ImVec2 imageMax = ImGui::GetItemRectMax();
				// Play World의 게임 입력은 이미지 기준 좌표를 받으므로 이미지 위치를 뷰포트에 알린다.
				viewport.SetImageOrigin(Vector2{ imageMin.x, imageMin.y });
				const bool imageLeftClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
				const bool hasDragPayload = ImGui::GetDragDropPayload() != nullptr;

				// 오른쪽 버튼(회전)과 휠 버튼(평행 이동)이 카메라 조작을 시작한다.
				for (const ImGuiMouseButton button : { ImGuiMouseButton_Right, ImGuiMouseButton_Middle })
				{
					if (!ImGui::IsItemClicked(button)) { continue; }

					// 클릭 뒤 같은 프레임에 이미지 안으로 이동한 경우를 거른다.
					const ImVec2 clickPosition = ImGui::GetIO().MouseClickedPos[button];
					const bool isInsideX = clickPosition.x >= imageMin.x && clickPosition.x < imageMax.x;
					const bool isInsideY = clickPosition.y >= imageMin.y && clickPosition.y < imageMax.y;
					wasImageCameraPressed = wasImageCameraPressed || (isInsideX && isInsideY);
				}

				if (ImGui::BeginDragDropTarget())
				{
					const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(PrefabDragPayloadType);
					if (payload != nullptr && payload->IsDelivery() && payload->DataSize > 0)
					{
						droppedPrefabPath.emplace(static_cast<const char*>(payload->Data), static_cast<std::size_t>(payload->DataSize));
					}
					ImGui::EndDragDropTarget();
				}

				const EditorShowFlags& showFlags = viewport.GetShowFlags();
				// 아이콘, 선, 기즈모와 클릭 선택은 에디터 카메라 기준이라 게임 카메라 화면에서는 모두 건너뛴다.
				const bool showsEditorOverlay = !viewport.IsShowingGameCamera();
				if (showFlags.grid && showsEditorOverlay) { DrawFloorGrid(viewport.GetCameraViewInfo(), imageMin, imageMax); }
				// world가 nullptr이면 아이콘을 모으지 않으므로 클릭과 사각형 판정에서도 함께 빠진다.
				const std::vector<ObjectIcon> icons = CollectObjectIcons(showFlags.icons && showsEditorOverlay ? world : nullptr, visibility, viewport.GetCameraViewInfo(), imageMin, imageMax);
				DrawObjectIcons(icons, imageMin, imageMax);
				if (world != nullptr && showsEditorOverlay)
				{
					ComponentVisualizerRegistry::Get().DrawLines(*world, selection, visibility, viewport.GetCameraViewInfo(), imageMin, imageMax, showFlags.hiddenVisualizers);
				}
				if (showFlags.transformGizmo && showsEditorOverlay && gizmoMode != ViewportGizmoMode::Select) { gizmoResult = DrawTransformGizmo(selection, viewport, index, gizmoMode, snapStep, scaleDragStarts, imageMin, imageMax); }
				didModifyWorld = gizmoResult.didChangeTransform;
				const bool gizmoClaimsClick = ImGuizmo::IsUsingAny() || (gizmoResult.wasDrawn && ImGuizmo::IsOver());
				const bool canPick = showsEditorOverlay && !isGizmoModeLocked && !gizmoClaimsClick && !hasDragPayload;
				isImageDrawn = true;

				// 누른 순간에는 클릭인지 끌기인지 알 수 없으므로 위치만 기억하고 놓을 때 판단한다.
				const ImGuiIO& io = ImGui::GetIO();
				if (imageLeftClicked && canPick)
				{
					const ImVec2 clickPosition = io.MouseClickedPos[ImGuiMouseButton_Left];
					const bool isInsideX = clickPosition.x >= imageMin.x && clickPosition.x < imageMax.x;
					const bool isInsideY = clickPosition.y >= imageMin.y && clickPosition.y < imageMax.y;
					if (isInsideX && isInsideY)
					{
						leftPressPosition = Vector2{ clickPosition.x, clickPosition.y };
						didDragPastThreshold = false;
					}
				}

				if (leftPressPosition.has_value())
				{
					if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) { didDragPastThreshold = true; }

					// 사각형은 이미지 안으로 자른다. 마우스가 앱 창 밖이면 MousePos가 매우 작은 값이어도 잘린다.
					const ImVec2 pressPosition{ leftPressPosition->x, leftPressPosition->y };
					const ImVec2 currentPosition{ std::clamp(io.MousePos.x, imageMin.x, imageMax.x), std::clamp(io.MousePos.y, imageMin.y, imageMax.y) };
					const ImVec2 boxMin{ std::min(pressPosition.x, currentPosition.x), std::min(pressPosition.y, currentPosition.y) };
					const ImVec2 boxMax{ std::max(pressPosition.x, currentPosition.x), std::max(pressPosition.y, currentPosition.y) };
					if (didDragPastThreshold) { DrawSelectionBox(boxMin, boxMax, imageMin, imageMax); }

					if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
					{
						const float aspectRatio = imageSize.x / imageSize.y;
						if (!didDragPastThreshold)
						{
							pickClick = ViewportPickClick{
								.imageUV = ToImageUV(pressPosition, imageMin, imageSize),
								.aspectRatio = aspectRatio,
								.iconObjectID = FindIconAt(icons, pressPosition),
								.isToggle = io.KeyCtrl,
							};
						}
						else
						{
							boxSelect = ViewportBoxSelect{
								.minUV = ToImageUV(boxMin, imageMin, imageSize),
								.maxUV = ToImageUV(boxMax, imageMin, imageSize),
								.aspectRatio = aspectRatio,
								.iconObjectIDs = FindIconsInBox(icons, boxMin, boxMax),
								.mode = io.KeyCtrl ? ViewportBoxSelectMode::Remove : (io.KeyShift ? ViewportBoxSelectMode::Add : ViewportBoxSelectMode::Replace),
							};
						}
						leftPressPosition.reset();
					}
				}
			}
		}
	}

	// 이미지가 없는 프레임에는 놓기를 판단할 수 없으므로 누름을 버린다.
	if (!isImageDrawn) { leftPressPosition.reset(); }

	if (!gizmoResult.wasDrawn)
	{
		ImGuizmo::Enable(false);
	}
	wasImageCameraPressed = wasImageCameraPressed && !ImGuizmo::IsUsingAny();
	// 기즈모를 끄는 중에는 카메라가 움직이면 끌던 기준이 달라지므로 휠을 받지 않는다.
	viewport.SetImageHovered(isImageHovered && !ImGuizmo::IsUsingAny());

	ImGui::End();
	return droppedPrefabPath;
}

#include "ViewportPanel.h"

#include "Camera/CameraViewInfo.h"
#include "Component/AudioComponent.h"
#include "Component/AudioListenerComponent.h"
#include "Component/CameraComponent.h"
#include "Component/LightComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "DataHub_Resource.h"
#include "EditorAssetDragDrop.h"
#include "EditorSelection.h"
#include "EditorViewport.h"
#include "GameObject.h"
#include "LightGizmo.h"
#include "ObjectID.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "World.h"

#include <imgui.h>
#include <ImGuizmo.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace
{
	enum class ViewportIconKind
	{
		Camera,
		Light,
		AudioListener,
		Audio,
	};

	// 아이콘을 가진 컴포넌트가 없으면 nullopt다. 컴포넌트가 여러 개면 위에서부터 처음 찾은 종류를 쓴다.
	std::optional<ViewportIconKind> FindIconKind(const GameObject& gameObject)
	{
		if (gameObject.GetComponent<CameraComponent>() != nullptr) { return ViewportIconKind::Camera; }
		if (gameObject.GetComponent<LightComponent>() != nullptr) { return ViewportIconKind::Light; }
		if (gameObject.GetComponent<AudioListenerComponent>() != nullptr) { return ViewportIconKind::AudioListener; }
		if (gameObject.GetComponent<AudioComponent>() != nullptr) { return ViewportIconKind::Audio; }
		return std::nullopt;
	}

	// (x, y)는 아이콘 중심의 ImGui 화면 좌표이며 y는 아래로 갈수록 커진다.
	void DrawIconShape(ImDrawList& drawList, ViewportIconKind kind, float x, float y, ImU32 color)
	{
		switch (kind)
		{
		case ViewportIconKind::Camera:
			drawList.AddRectFilled(ImVec2{ x - 7.0f, y - 4.0f }, ImVec2{ x + 2.0f, y + 4.0f }, color, 1.0f);
			drawList.AddQuadFilled(ImVec2{ x + 2.0f, y - 2.0f }, ImVec2{ x + 7.0f, y - 4.0f }, ImVec2{ x + 7.0f, y + 4.0f }, ImVec2{ x + 2.0f, y + 2.0f }, color);
			break;
		case ViewportIconKind::Light:
			// 해 모양: 가운데 원과 상하좌우 빛줄기
			drawList.AddCircleFilled(ImVec2{ x, y }, 3.5f, color);
			drawList.AddLine(ImVec2{ x, y - 8.0f }, ImVec2{ x, y - 5.5f }, color, 1.5f);
			drawList.AddLine(ImVec2{ x, y + 5.5f }, ImVec2{ x, y + 8.0f }, color, 1.5f);
			drawList.AddLine(ImVec2{ x - 8.0f, y }, ImVec2{ x - 5.5f, y }, color, 1.5f);
			drawList.AddLine(ImVec2{ x + 5.5f, y }, ImVec2{ x + 8.0f, y }, color, 1.5f);
			break;
		case ViewportIconKind::AudioListener:
			// 헤드폰 모양: 머리띠 반원과 양쪽 귀덮개. pi부터 2 * pi까지가 화면 위쪽 반원이다.
			drawList.PathArcTo(ImVec2{ x, y + 1.0f }, 6.0f, std::numbers::pi_v<float>, 2.0f * std::numbers::pi_v<float>);
			drawList.PathStroke(color, 0, 1.5f);
			drawList.AddRectFilled(ImVec2{ x - 7.5f, y }, ImVec2{ x - 4.0f, y + 6.0f }, color, 1.0f);
			drawList.AddRectFilled(ImVec2{ x + 4.0f, y }, ImVec2{ x + 7.5f, y + 6.0f }, color, 1.0f);
			break;
		case ViewportIconKind::Audio:
			// 스피커 모양
			drawList.AddRectFilled(ImVec2{ x - 6.0f, y - 3.0f }, ImVec2{ x - 2.0f, y + 3.0f }, color);
			drawList.AddQuadFilled(ImVec2{ x - 2.0f, y - 3.0f }, ImVec2{ x + 4.0f, y - 7.0f }, ImVec2{ x + 4.0f, y + 7.0f }, ImVec2{ x - 2.0f, y + 3.0f }, color);
			break;
		}
	}

	// 아이콘 배경 원의 반지름(픽셀)이다. 클릭 판정도 같은 값을 쓴다.
	constexpr float IconRadius = 11.0f;

	struct ObjectIcon
	{
		ObjectID objectID;
		ViewportIconKind kind;
		// 아이콘 중심의 ImGui 화면 좌표다.
		ImVec2 center;
	};

	/** 화면 안에 원점이 보이는 아이콘 객체를 World의 객체 순서대로 돌려준다. 이 순서가 그리는 순서다. world가 nullptr이면 빈 목록이다. */
	std::vector<ObjectIcon> CollectObjectIcons(const World* world, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		std::vector<ObjectIcon> icons;
		if (world == nullptr) { return icons; }

		const float imageWidth = imageMax.x - imageMin.x;
		const float imageHeight = imageMax.y - imageMin.y;
		if (imageWidth <= 0.0f || imageHeight <= 0.0f) { return icons; }

		Matrix4x4 projection;
		if (!cameraViewInfo.CalculateProjectionMatrix(imageWidth / imageHeight, projection)) { return icons; }
		const Matrix4x4 viewProjection = cameraViewInfo.CalculateViewMatrix() * projection;

		for (const std::unique_ptr<GameObject>& object : world->GetGameObjects())
		{
			const GameObject& gameObject = *object;
			if (gameObject.IsPendingDestroy()) { continue; }
			const std::optional<ViewportIconKind> kind = FindIconKind(gameObject);
			if (!kind.has_value()) { continue; }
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
			icons.push_back(ObjectIcon{ gameObject.GetObjectID(), *kind, ImVec2{ x, y } });
		}
		return icons;
	}

	/** 아이콘을 받은 순서대로 그린다. 뒤의 것이 위에 그려진다. */
	void DrawObjectIcons(const std::vector<ObjectIcon>& icons, const ImVec2& imageMin, const ImVec2& imageMax)
	{
		constexpr ImU32 IconBackground = IM_COL32(25, 30, 38, 230);
		constexpr ImU32 IconForeground = IM_COL32(244, 220, 144, 255);

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->PushClipRect(imageMin, imageMax, true);
		for (const ObjectIcon& icon : icons)
		{
			drawList->AddCircleFilled(icon.center, IconRadius, IconBackground);
			DrawIconShape(*drawList, icon.kind, icon.center.x, icon.center.y, IconForeground);
		}
		drawList->PopClipRect();
	}

	/** point(ImGui 화면 좌표)가 아이콘 원 안이면 그 객체의 ID를 돌려준다. 겹치면 맨 위에 그려진 것이다. 없으면 nullopt다. */
	std::optional<ObjectID> FindIconAt(const std::vector<ObjectIcon>& icons, const ImVec2& point)
	{
		std::optional<ObjectID> found;
		for (const ObjectIcon& icon : icons)
		{
			const float dx = point.x - icon.center.x;
			const float dy = point.y - icon.center.y;
			// 뒤의 아이콘이 위에 그려지므로 마지막으로 맞은 것을 남긴다.
			if (dx * dx + dy * dy <= IconRadius * IconRadius) { found = icon.objectID; }
		}
		return found;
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

	// 고를 수 있는 스냅 간격이다. 이동은 월드 단위, 회전은 도, 크기는 드래그 시작 크기에 대한 배율이다.
	constexpr float MoveSnapSteps[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f };
	constexpr float RotateSnapSteps[] = { 5.0f, 10.0f, 15.0f, 30.0f, 45.0f, 90.0f };
	constexpr float ScaleSnapSteps[] = { 0.1f, 0.25f, 0.5f, 1.0f };

	/** 앞 항목과 같은 줄에 라벨 없는 스냅 체크박스와 간격 콤보를 그린다. id는 창 안에서 고유해야 한다. */
	void DrawSnapControl(const char* id, ViewportSnapSetting& setting, std::span<const float> steps)
	{
		ImGui::PushID(id);
		ImGui::SameLine();
		ImGui::Checkbox("##Enabled", &setting.isEnabled);
		ImGui::SetItemTooltip("Snap");

		ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
		char preview[16];
		std::snprintf(preview, sizeof(preview), "%g", setting.step);
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.0f);
		if (ImGui::BeginCombo("##Step", preview))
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

	/** snapStep은 gizmoMode에 맞는 스냅 간격이다. nullopt면 스냅 없이 움직인다. */
	TransformGizmoResult DrawTransformGizmo(EditorSelection& selection, const EditorViewport& viewport, ViewportGizmoMode gizmoMode, std::optional<float> snapStep, Vector3& scaleAtDragStart, const ImVec2& imageMin, const ImVec2& imageMax)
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
		ImGuizmo::PushID(selected);
		if (ImGuizmo::IsUsingAny() && !ImGuizmo::IsUsing())
		{
			// 다른 객체에서 시작한 드래그가 새 선택으로 이어지지 않게 한다.
			ImGuizmo::Enable(false);
		}

		const bool canUseGizmo = hasParentInverse && !viewport.IsCameraControlActive() && ImGui::IsMousePosValid();
		ImGuizmo::Enable(canUseGizmo);

		if (isScaleMode && canUseGizmo && !ImGuizmo::IsUsing() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			scaleAtDragStart = transform->GetScale();
		}

		std::optional<ImGuizmo::Style> originalStyle;
		if (isRotateMode)
		{
			ImGuizmo::Style& style = ImGuizmo::GetStyle();
			originalStyle = style;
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
		const bool changed = ImGuizmo::Manipulate(&view.m[0][0], &projection.m[0][0], operation, coordinateMode, &gizmoMatrix.m[0][0], deltaMatrix, snap);
		if (originalStyle.has_value())
		{
			// ImGuizmo 스타일은 Move와 공유하므로 회전 링을 그린 뒤 복원한다.
			ImGuizmo::GetStyle() = *originalStyle;
		}

		if (!isMoveMode && ImGuizmo::IsUsing() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			// ImGuizmo 1.10은 창 밖의 회전 및 크기 드래그에서 버튼 해제를 건너뛸 수 있다.
			ImGuizmo::Enable(false);
		}
		ImGuizmo::PopID();
		drawList->PopClipRect();

		if (!canUseGizmo || !changed) { return { .wasDrawn = true }; }

		if (isScaleMode)
		{
			// 배율은 누적값이므로 직전 프레임의 크기 대신 드래그 시작값에 적용한다.
			const float x = ApplyScaleRatio(scaleAtDragStart.x, scaleDelta.m[0][0]);
			const float y = ApplyScaleRatio(scaleAtDragStart.y, scaleDelta.m[1][1]);
			const float z = ApplyScaleRatio(scaleAtDragStart.z, scaleDelta.m[2][2]);
			if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) { return { .wasDrawn = true }; }

			transform->SetScale(Vector3{ x, y, z });
			return { .wasDrawn = true, .didChangeTransform = true };
		}

		const Matrix4x4 localMatrix = gizmoMatrix * inverseParentMatrix;
		if (isMoveMode)
		{
			const Vector3 localPosition{ localMatrix.m[3][0], localMatrix.m[3][1], localMatrix.m[3][2] };
			if (!std::isfinite(localPosition.x) || !std::isfinite(localPosition.y) || !std::isfinite(localPosition.z)) { return { .wasDrawn = true }; }

			transform->SetPosition(localPosition);
			return { .wasDrawn = true, .didChangeTransform = true };
		}

		const Quaternion rotation = Quaternion::CreateFromRotationMatrix(localMatrix);
		const float lengthSquared = rotation.x * rotation.x + rotation.y * rotation.y + rotation.z * rotation.z + rotation.w * rotation.w;
		if (lengthSquared <= 0.0f || !std::isfinite(lengthSquared)) { return { .wasDrawn = true }; }

		const float inverseLength = 1.0f / std::sqrt(lengthSquared);
		Transform localTransform = transform->GetTransform();
		localTransform.rotation = Quaternion{ rotation.x * inverseLength, rotation.y * inverseLength, rotation.z * inverseLength, rotation.w * inverseLength };
		transform->SetTransform(localTransform);
		return { .wasDrawn = true, .didChangeTransform = true };
	}
}

std::optional<std::string> ViewportPanel::Draw(EditorViewport& viewport, EditorSelection& selection, const World* world)
{
	wasImageRightClicked = false;
	pickClick.reset();
	didModifyWorld = false;

	if (!ImGui::Begin(WindowName))
	{
		ImGuizmo::Enable(false);
		ImGui::End();
		return std::nullopt;
	}

	// Play World가 게임 입력을 받을지는 이 패널의 포커스로 정한다.
	viewport.SetPanelFocused(ImGui::IsWindowFocused());

	const bool isGizmoModeLocked = ImGuizmo::IsUsingAny() || viewport.IsCameraControlActive();
	// 모드 전환만 조작 중에 막는다. 각 모드 옆의 스냅 설정은 항상 바꿀 수 있다.
	const float modeGroupSpacing = ImGui::GetFontSize();
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Move", gizmoMode == ViewportGizmoMode::Move))
	{
		gizmoMode = ViewportGizmoMode::Move;
	}
	ImGui::EndDisabled();
	DrawSnapControl("MoveSnap", moveSnap, MoveSnapSteps);

	ImGui::SameLine(0.0f, modeGroupSpacing);
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Rotate", gizmoMode == ViewportGizmoMode::Rotate))
	{
		gizmoMode = ViewportGizmoMode::Rotate;
	}
	ImGui::EndDisabled();
	DrawSnapControl("RotateSnap", rotateSnap, RotateSnapSteps);

	ImGui::SameLine(0.0f, modeGroupSpacing);
	ImGui::BeginDisabled(isGizmoModeLocked);
	if (ImGui::RadioButton("Scale", gizmoMode == ViewportGizmoMode::Scale))
	{
		gizmoMode = ViewportGizmoMode::Scale;
	}
	ImGui::EndDisabled();
	DrawSnapControl("ScaleSnap", scaleSnap, ScaleSnapSteps);

	const ViewportSnapSetting& currentSnap = gizmoMode == ViewportGizmoMode::Move ? moveSnap : (gizmoMode == ViewportGizmoMode::Rotate ? rotateSnap : scaleSnap);
	// Ctrl을 누르는 동안은 현재 모드의 토글과 반대로 동작한다.
	const bool useSnap = currentSnap.isEnabled != ImGui::GetIO().KeyCtrl;
	const std::optional<float> snapStep = useSnap ? std::optional<float>(currentSnap.step) : std::nullopt;

	std::optional<std::string> droppedPrefabPath;
	TransformGizmoResult gizmoResult;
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
				const ImVec2 imageMin = ImGui::GetItemRectMin();
				const ImVec2 imageMax = ImGui::GetItemRectMax();
				const bool imageLeftClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
				const bool hasDragPayload = ImGui::GetDragDropPayload() != nullptr;

				if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				{
					// 클릭 뒤 같은 프레임에 이미지 안으로 이동한 경우를 거른다.
					const ImVec2 clickPosition = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Right];
					const bool isInsideX = clickPosition.x >= imageMin.x && clickPosition.x < imageMax.x;
					const bool isInsideY = clickPosition.y >= imageMin.y && clickPosition.y < imageMax.y;
					wasImageRightClicked = isInsideX && isInsideY;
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

				const std::vector<ObjectIcon> icons = CollectObjectIcons(world, viewport.GetCameraViewInfo(), imageMin, imageMax);
				DrawObjectIcons(icons, imageMin, imageMax);
				DrawSelectedLightGizmo(selection, viewport.GetCameraViewInfo(), imageMin, imageMax);
				gizmoResult = DrawTransformGizmo(selection, viewport, gizmoMode, snapStep, scaleAtDragStart, imageMin, imageMax);
				didModifyWorld = gizmoResult.didChangeTransform;
				const bool gizmoClaimsClick = ImGuizmo::IsUsingAny() || (gizmoResult.wasDrawn && ImGuizmo::IsOver());
				const bool canPick = !isGizmoModeLocked && !gizmoClaimsClick && !hasDragPayload;
				if (imageLeftClicked && canPick)
				{
					const ImVec2 clickPosition = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left];
					const bool isInsideX = clickPosition.x >= imageMin.x && clickPosition.x < imageMax.x;
					const bool isInsideY = clickPosition.y >= imageMin.y && clickPosition.y < imageMax.y;
					if (isInsideX && isInsideY)
					{
						const Vector2 imageUV{ (clickPosition.x - imageMin.x) / imageSize.x, (clickPosition.y - imageMin.y) / imageSize.y };
						pickClick = ViewportPickClick{
							.imageUV = imageUV,
							.aspectRatio = imageSize.x / imageSize.y,
							.iconObjectID = FindIconAt(icons, clickPosition),
						};
					}
				}
			}
		}
	}

	if (!gizmoResult.wasDrawn)
	{
		ImGuizmo::Enable(false);
	}
	wasImageRightClicked = wasImageRightClicked && !ImGuizmo::IsUsingAny();

	ImGui::End();
	return droppedPrefabPath;
}

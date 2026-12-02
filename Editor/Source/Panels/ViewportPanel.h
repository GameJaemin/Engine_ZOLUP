#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "ObjectID.h"

#include <optional>
#include <string>

class EditorSelection;
class EditorViewport;
class World;

enum class ViewportGizmoMode
{
	Move,
	Rotate,
	Scale,
};

// 기즈모 한 모드의 스냅 설정이다. step은 드래그 시작 값에서의 변화량에 적용한다.
struct ViewportSnapSetting
{
	bool isEnabled = false;
	float step = 0.0f;
};

struct ViewportPickClick
{
	// 장면 이미지의 왼쪽 위를 (0, 0)으로 하는 0 이상 1 미만의 클릭 좌표다.
	Vector2 imageUV;
	float aspectRatio;
	// 클릭한 자리에 아이콘이 있으면 그 객체다. 메시 선택보다 우선한다.
	std::optional<ObjectID> iconObjectID;
};

class ViewportPanel
{
public:
	ViewportPanel() = default;
	ViewportPanel(const ViewportPanel&) = delete;
	ViewportPanel& operator=(const ViewportPanel&) = delete;
	ViewportPanel(ViewportPanel&&) = delete;
	ViewportPanel& operator=(ViewportPanel&&) = delete;

public:
	/**
	 * DataHub와 ImGui가 준비된 상태에서 ImGuizmo::BeginFrame 이후, ImGui::Render 전에 호출한다.
	 * 같은 프레임에 viewport.ResetRenderRequestState()를 먼저 호출한다.
	 * 생성 및 크기 변경 요청은 같은 프레임의 Sketch에서 소비해야 한다.
	 * world가 있으면 Camera, Light, AudioListener 또는 Audio 컴포넌트를 가진 객체의 월드 원점에 아이콘을 표시한다. nullptr이면 아이콘을 생략한다.
	 * 선택된 객체의 원점에 Move와 Rotate는 월드 축, Scale은 로컬 축 기즈모를 표시한다.
	 * Move와 Rotate의 드래그 결과는 각각 부모 기준 위치와 회전으로 저장한다.
	 * Scale 드래그는 시작 시 로컬 크기에 축별 배율을 곱해 저장한다.
	 * 스냅을 켠 모드는 드래그 시작 값에서의 변화량을 간격 단위로 끊는다. Ctrl을 누르는 동안은 현재 모드의 토글과 반대로 동작한다.
	 * 카메라 조작 중이거나 현재 모드에 필요한 부모 역행렬을 구할 수 없으면 기즈모 입력을 비활성화한다.
	 * 이미지에서 프리팹 드롭이 확정되면 저장소 기준 UTF-8 상대 경로를 반환한다.
	 */
	[[nodiscard]] std::optional<std::string> Draw(EditorViewport& viewport, EditorSelection& selection, const World* world);

	/** 바로 앞 Draw에서 장면 이미지 위의 우클릭 시작을 감지했고 기즈모를 조작 중이 아니면 true다. */
	bool WasImageRightClicked() const { return wasImageRightClicked; }

	/** 바로 앞 Draw의 좌클릭 결과다. 기즈모, 카메라 또는 드롭 입력에 사용한 클릭은 비워 둔다. */
	std::optional<ViewportPickClick> GetPickClick() const { return pickClick; }

	/** 바로 앞 Draw에서 기즈모로 선택 객체의 Transform을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

public:
	// 기본 도킹 배치와 창 생성에서 같은 이름을 사용한다.
	static constexpr const char* WindowName = "Viewport";

private:
	ViewportGizmoMode gizmoMode = ViewportGizmoMode::Move;
	ViewportSnapSetting moveSnap{ .step = 0.5f }; // 월드 단위
	ViewportSnapSetting rotateSnap{ .step = 15.0f }; // 도
	ViewportSnapSetting scaleSnap{ .step = 0.1f }; // 드래그 시작 크기에 대한 배율
	// 현재 Scale 드래그의 기준값이다. 다음 드래그를 시작할 때 다시 읽는다.
	Vector3 scaleAtDragStart{ 1.0f, 1.0f, 1.0f };
	bool wasImageRightClicked = false;
	std::optional<ViewportPickClick> pickClick;
	// Draw 시작에서 비우고 기즈모가 Transform을 바꾸면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
};

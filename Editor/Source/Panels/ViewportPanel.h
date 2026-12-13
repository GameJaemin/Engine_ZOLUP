#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "ObjectID.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

class EditorSelection;
class EditorViewport;
class EditorVisibility;
class GameObject;
class World;

enum class ViewportGizmoMode
{
	Select, // 기즈모를 숨기고 클릭 선택만 한다.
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

// 모든 뷰포트 창이 함께 쓰는 기즈모 모드와 스냅 설정이다.
struct ViewportGizmoSettings
{
	ViewportGizmoMode mode = ViewportGizmoMode::Move;
	ViewportSnapSetting moveSnap{ .step = 0.5f }; // 월드 단위
	ViewportSnapSetting rotateSnap{ .step = 15.0f }; // 도
	ViewportSnapSetting scaleSnap{ .step = 0.1f }; // 드래그 시작 크기에 대한 배율
};

struct ViewportPickClick
{
	// 장면 이미지의 왼쪽 위를 (0, 0)으로 하는 0 이상 1 미만의 클릭 좌표다.
	Vector2 imageUV;
	float aspectRatio;
	// 클릭한 자리에 아이콘이 있으면 그 객체다. 메시 선택보다 우선한다.
	std::optional<ObjectID> iconObjectID;
	// 클릭할 때 Ctrl을 누르고 있었으면 true다. 선택을 바꾸지 않고 추가하거나 뺀다.
	bool isToggle = false;
};

// 끌기를 놓을 때 누른 키로 정한다. Ctrl이 Shift보다 먼저다(Unreal 직교 뷰 박스 선택과 같다).
enum class ViewportBoxSelectMode
{
	Replace, // 키 없음: 선택을 상자 안의 객체로 바꾼다.
	Add,     // Shift: 선택에 없는 것만 끝에 더한다. 마지막에 더한 객체가 대표 객체다.
	Remove,  // Ctrl: 선택에 있는 것만 뺀다.
};

// 장면 이미지 위에서 끌어 그린 사각형이다. 놓은 프레임에만 남는다.
struct ViewportBoxSelect
{
	// 장면 이미지의 왼쪽 위를 (0, 0)으로 하는 사각형의 두 모서리다. 각 성분은 minUV가 maxUV보다 작거나 같다.
	Vector2 minUV;
	Vector2 maxUV;
	float aspectRatio;
	// 아이콘 중심이 사각형 안에 있는 객체다. 메시가 없는 조명, 카메라 같은 객체도 고를 수 있게 한다.
	std::vector<ObjectID> iconObjectIDs;
	ViewportBoxSelectMode mode = ViewportBoxSelectMode::Replace;
};

// 크기 드래그를 시작할 때 조작 대상 객체의 크기다. 배율은 이 값에 곱하는 누적값이라 드래그 동안 유지한다.
struct ViewportScaleDragStart
{
	// 비소유다. 사용하기 전에 아직 선택에 있는지 확인한다.
	GameObject* gameObject = nullptr;
	Vector3 scale;
};

class ViewportPanel
{
public:
	/** index는 0부터인 창 번호다. 0번 창은 "Viewport", 나머지는 "Viewport 2"부터 이름이 붙는다. */
	explicit ViewportPanel(int inIndex);
	ViewportPanel(const ViewportPanel&) = delete;
	ViewportPanel& operator=(const ViewportPanel&) = delete;
	ViewportPanel(ViewportPanel&&) = delete;
	ViewportPanel& operator=(ViewportPanel&&) = delete;

public:
	/**
	 * DataHub와 ImGui가 준비된 상태에서 ImGuizmo::BeginFrame 이후, ImGui::Render 전에 호출한다.
	 * 같은 프레임에 viewport.ResetRenderRequestState()를 먼저 호출한다.
	 * 생성 및 크기 변경 요청은 같은 프레임의 Sketch에서 소비해야 한다.
	 * world가 있으면 ComponentVisualizerRegistry에 등록된 아이콘을 객체의 월드 원점에, 선 표시를 그 위에 그린다. nullptr이면 둘 다 생략한다.
	 * 대표 선택 객체의 원점에 Move와 Rotate는 월드 축, Scale은 로컬 축 기즈모를 표시한다.
	 * viewport의 표시 설정(EditorShowFlags)에서 끈 종류는 그리지 않으며, 툴바의 Show 팝업이 이 설정을 바꾼다.
	 * 드래그 결과는 선택된 조상이 없는 선택 객체 모두에 적용하고, 조상이 선택된 객체는 조상을 따라간다.
	 * Move는 같은 월드 거리만큼 옮기고, Rotate는 대표 객체 원점을 중심으로 공전시키며 같은 만큼 회전한다. 결과는 부모 기준 위치와 회전으로 저장한다.
	 * Scale은 각 객체의 드래그 시작 로컬 크기에 같은 축별 배율을 곱하며 위치는 바꾸지 않는다.
	 * 스냅을 켠 모드는 드래그 시작 값에서의 변화량을 간격 단위로 끊는다. Ctrl을 누르는 동안은 현재 모드의 토글과 반대로 동작한다.
	 * 카메라 조작 중이거나 현재 모드에 필요한 부모 역행렬을 구할 수 없으면 기즈모 입력을 비활성화한다.
	 * 이미지에서 프리팹 드롭이 확정되면 저장소 기준 UTF-8 상대 경로를 반환한다.
	 * 이미지의 왼쪽 버튼은 놓을 때 판단한다. 끌기 기준을 넘지 않았으면 클릭(GetPickClick), 넘었으면 사각형(GetBoxSelect)을 남긴다.
	 * visibility에서 숨긴 객체는 아이콘을 그리지 않으며 아이콘 클릭과 사각형 판정에도 넣지 않는다.
	 * gizmoSettings는 모든 뷰포트 창이 함께 쓰며 이 창의 모드와 스냅 버튼이 바꾼다.
	 * isOpen이 nullptr면 닫기 버튼이 없다. 있으면 닫기 버튼을 누른 프레임에 false가 된다.
	 * isMaximized가 true면 최대화 버튼을 복원 버튼으로 그리고, 최대화 공간의 칸을 GetDockID에 남기지 않는다.
	 */
	[[nodiscard]] std::optional<std::string> Draw(EditorViewport& viewport, ViewportGizmoSettings& gizmoSettings, bool* isOpen,
		EditorSelection& selection, const EditorVisibility& visibility, const World* world, bool isMaximized);

	/** 바로 앞 Draw에서 장면 이미지 위의 오른쪽 버튼 또는 휠 버튼 누름을 감지했고 기즈모를 조작 중이 아니면 true다. */
	bool WasImageCameraPressed() const { return wasImageCameraPressed; }

	/** 바로 앞 Draw의 좌클릭 결과다. 기즈모, 카메라 또는 드롭 입력에 사용한 클릭은 비워 둔다. */
	std::optional<ViewportPickClick> GetPickClick() const { return pickClick; }

	/** 바로 앞 Draw에서 끌기를 놓았으면 그 사각형이다. 없으면 std::nullopt다. */
	const std::optional<ViewportBoxSelect>& GetBoxSelect() const { return boxSelect; }

	/** 바로 앞 Draw에서 기즈모로 선택 객체의 Transform을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

	/** 바로 앞 Draw에서 최대화 또는 복원 버튼을 눌렀으면 true다. */
	bool WasMaximizeTogglePressed() const { return wasMaximizeTogglePressed; }

	/** 기본 도킹 배치와 창 생성에서 같은 이름을 사용한다. 이 패널보다 오래 쓰지 않는다. */
	const char* GetWindowName() const { return windowName.c_str(); }

	/** 창이 마지막으로 그려질 때 붙어 있던 도킹 칸이다. 떠 있는 창이거나 아직 그린 적이 없으면 0이다. */
	ImGuiID GetDockID() const { return dockID; }

private:
	std::string windowName;
	ImGuiID dockID = 0;
	// 0부터인 창 번호다. 기즈모 ID에 섞어 같은 객체의 기즈모를 여러 창에 그려도 겹치지 않게 한다.
	int index = 0;
	// 현재 Scale 드래그의 객체별 기준값이다. 다음 드래그를 시작할 때 다시 채운다.
	std::vector<ViewportScaleDragStart> scaleDragStarts;
	bool wasImageCameraPressed = false;
	std::optional<ViewportPickClick> pickClick;
	std::optional<ViewportBoxSelect> boxSelect;
	// 고를 수 있는 자리에서 왼쪽 버튼을 누른 ImGui 화면 좌표다. 놓거나 이미지가 그려지지 않으면 비운다.
	std::optional<Vector2> leftPressPosition;
	// 누른 뒤 ImGui 끌기 기준 거리를 한 번이라도 넘었으면 true다. 놓을 때 클릭과 끌기를 가른다.
	bool didDragPastThreshold = false;
	// Draw 시작에서 비우고 기즈모가 Transform을 바꾸면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
	// Draw 시작에서 비우고 최대화 또는 복원 버튼을 누르면 true로 둔다.
	bool wasMaximizeTogglePressed = false;
};

#pragma once

#include "Core/Math/AABB.h"
#include "Core/Math/Vector2.h"
#include "EditorCamera.h"
#include "EditorCameraController.h"
#include "Renderer/SceneRenderRequest.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "Viewport.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>

class EditorSelection;
class EditorVisibility;
class InputState;

/** 장면 패널이 보여 주는 시점 종류다. Perspective 외에는 직교 투영으로 월드 축을 따라 본다. */
enum class EditorViewType : unsigned char
{
	Perspective,
	// -Y 방향을 내려다본다. 화면 위쪽이 +Z다.
	Top,
	// +Y 방향을 올려다본다.
	Bottom,
	// -Z 방향을 본다. +Z를 향한 면이 보인다.
	Front,
	// +Z 방향을 본다.
	Back,
	// -X 방향(왼쪽)을 바라본다. Unreal의 Left 뷰와 같은 기준이다.
	Left,
	// +X 방향(오른쪽)을 바라본다. Unreal의 Right 뷰와 같은 기준이다.
	Right
};

/** Play 중 이 창이 맡는 역할이다. EditorApplication이 매 프레임 알린다. */
enum class EditorViewportPlayRole : unsigned char
{
	// Play 중이 아니다.
	Editing,
	// Play 시작 때 고른 창이다. 활성 카메라가 있으면 그 카메라로 그리고, 게임 입력과 소리를 맡는다.
	GameView,
	// Play 중의 나머지 창이다. 에디터 카메라로 보기만 하고 게임 입력과 소리는 주지 않는다.
	EditorView
};

/** 뷰포트 하나에서 에디터 표시를 종류별로 켜고 끈다. 파일에 저장하지 않으며 에디터를 다시 켜면 모두 켜진다. */
struct EditorShowFlags
{
	// Camera, Light, Audio 아이콘이다. 끄면 아이콘 클릭과 사각형 선택에서도 빠진다.
	bool icons = true;
	// 꺼 둔 선 표시의 ComponentVisualizer::showName이다. 비어 있으면 모두 보인다. 나중에 등록된 표시는 처음부터 보인다.
	std::set<std::string> hiddenVisualizers;
	// 끄면 기즈모로 Transform을 바꿀 수 없고 이미지 클릭은 모두 선택에 쓴다.
	bool transformGizmo = true;
	bool selectionOutline = true;
	// 월드 Y=0 바닥의 1m 격자다. 물체 위로 비쳐 보인다.
	bool grid = true;
};

/** 에디터의 장면 패널에 World를 에디터 카메라로 보여 주는 뷰포트다. Play 중 GameView 역할이면 게임 카메라로 보여 준다. */
class EditorViewport final : public Viewport
{
public:
	/**
	 * 자기 렌더 타깃을 출력 대상으로 지정한다. inSelection과 inVisibility는 이 뷰포트보다 오래 살아야 한다.
	 * index는 0부터인 창 번호이며 렌더 타깃 등록 이름을 창마다 다르게 만든다.
	 */
	EditorViewport(const EditorSelection& inSelection, const EditorVisibility& inVisibility, int index);

	/**
	 * 패널이 이번 프레임에 렌더 타깃을 준비했을 때만 채운다. GameView 역할이고 World에 활성 카메라가 있으면 그 카메라로만 채운다.
	 * 아니면 에디터 카메라, 선택 외곽선(showFlags.selectionOutline이 켜졌을 때) 및 에디터 숨김 객체로 채운다.
	 */
	bool BuildSceneView(SceneView& view) override;

	/** EditorView 역할이 아니고 에디터 카메라를 조작하는 중이 아닐 때, 장면 패널이 포커스를 가졌으면 준다. 마우스를 누른 프레임은 포커스 대신 이미지 위에서 눌렀는지로 판단한다. */
	bool BuildGameInput(const InputState& windowInput, InputState& gameInput) override;

	/**
	 * GameView는 포커스와 상관없이 청취자 컴포넌트나 활성 카메라로, 둘 다 없으면 에디터 카메라로 듣는다.
	 * EditorView는 주지 않는다. Editing은 패널에 포커스가 있을 때만 에디터 카메라로 듣는다.
	 */
	bool BuildAudioListener(AudioListenerPose& pose) override;

	/** 에디터 카메라를 조작하는 중이면 Captured를 준다. 그 밖에는 GameView 역할이고 패널이 포커스를 가졌을 때만 World의 요청을 준다. */
	bool BuildCursorMode(CursorMode& mode) override;

	/** Play 중 EditorView 역할이면 false라 게임 UI는 게임 창에만 나온다. */
	bool ShouldDrawWidgets() const override { return playRole != EditorViewportPlayRole::EditorView; }

	void SetPlayRole(EditorViewportPlayRole role) { playRole = role; }
	/** 마지막 BuildSceneView가 World의 활성 카메라로 채웠으면 true다. 이때 패널은 에디터 표시와 조작을 건너뛴다. */
	bool IsShowingGameCamera() const { return isShowingGameCamera; }

private:
	// 선택 외곽선을 그릴 때 읽는다. 비소유다.
	const EditorSelection& selection;
	// 이 뷰포트에서 그리지 않을 객체를 고를 때 읽는다. 비소유다.
	const EditorVisibility& visibility;
	EditorViewportPlayRole playRole = EditorViewportPlayRole::Editing;
	// BuildSceneView가 렌더 단계에서 정하므로 다음 프레임의 입력과 패널이 읽는다.
	bool isShowingGameCamera = false;

public:
	/** 입력과 카메라를 갱신하고, 이번 갱신에서 조작이 끝났으면 true를 반환한다. deltaTime은 초 단위다. */
	bool UpdateCamera(const InputState& input, float deltaTime);
	/** UpdateCamera 이후 같은 프레임에 이미지 위에서 오른쪽 버튼 또는 휠 버튼을 눌렀는지 전달한다. 조작이 시작되면 true를 반환한다. */
	bool TryBeginCameraControl(bool wasImageCameraPressed);
	/** 조작 상태를 초기화하고, 조작 중이었다면 true를 반환한다. */
	bool StopCameraControl() noexcept;
	/** 장면 이미지에서 오른쪽 버튼 또는 휠 버튼으로 시작한 카메라 조작이 계속되고 있으면 true다. */
	bool IsCameraControlActive() const { return isViewportCameraActive; }
	/** 장면 렌더 요청에 쓰는 카메라 시점의 복사본을 반환한다. */
	CameraViewInfo GetCameraViewInfo() const { return camera.GetCameraViewInfo(); }
	/**
	 * 현재 회전을 유지한 채 월드 기준 bounds가 화면에 들어오는 위치로 카메라를 옮기기 시작한다.
	 * 실제 이동은 이후의 UpdateCamera가 진행한다. 직교 투영의 세로 범위는 바로 바꾼다.
	 */
	void FocusOn(const AABB& bounds);
	/**
	 * 직교 뷰로 바꾸면 보던 중심을 유지한 채 정해진 방향을 보고, Perspective로 돌아오면
	 * 원근일 때 마지막 위치와 회전을 되살린다. 진행 중인 FocusOn 이동은 취소한다.
	 */
	void SetViewType(EditorViewType newViewType);
	EditorViewType GetViewType() const { return viewType; }
	/** 이 뷰포트의 표시 설정이다. 패널이 바꾸고, 패널과 BuildSceneView가 읽는다. */
	EditorShowFlags& GetShowFlags() { return showFlags; }
	const EditorShowFlags& GetShowFlags() const { return showFlags; }
	/** 이 뷰포트의 카메라 조작 설정이다. 패널이 이동 속도를 읽고 바꾼다. */
	EditorCameraController& GetCameraController() { return cameraController; }

private:
	struct FocusTransition
	{
		Vector3 startPosition;
		Vector3 targetPosition;
		// FocusOn을 부른 뒤 지난 시간(초)이다.
		float elapsedSeconds = 0.0f;
	};

	/** 진행 중인 FocusOn 이동을 deltaTime(초)만큼 진행한다. 카메라 조작 중이면 이동을 취소한다. */
	void UpdateFocusTransition(float deltaTime);

	EditorCamera camera;
	EditorCameraController cameraController;
	// FocusOn이 시작한 이동이다. 도착하거나 카메라 조작을 시작하면 비운다.
	std::optional<FocusTransition> focusTransition;

	EditorViewType viewType = EditorViewType::Perspective;
	// 원근에서 직교로 바꾸기 직전의 위치와 회전이다. viewType이 Perspective가 아닐 때만 의미가 있다.
	Vector3 savedPerspectivePosition;
	Quaternion savedPerspectiveRotation;

	EditorShowFlags showFlags;

	// 이번 입력 갱신에서 받은 오른쪽 버튼 또는 휠 버튼 누름을 같은 프레임의 이미지 클릭과 대조한다.
	bool hasViewportCameraPress = false;
	// 장면 이미지 위에서 두 버튼 중 하나를 누른 뒤 둘 다 뗄 때까지 카메라 입력을 허용한다.
	bool isViewportCameraActive = false;

public:
	/** 패널을 그리기 전에 호출해 패널이 프레임마다 알려 주는 값(렌더 타깃 준비 여부, 포커스, 이미지 hover)을 초기화한다. */
	void ResetPanelFrameState();
	/** 패널이 그릴 때마다 포커스를 가졌는지 알린다. */
	void SetPanelFocused(bool focused) { isPanelFocused = focused; }
	/** 패널이 이번 프레임에 그릴 때 포커스를 가졌으면 true다. ResetPanelFrameState가 비운다. */
	bool IsPanelFocused() const { return isPanelFocused; }
	/** 패널이 그릴 때마다 마우스가 장면 이미지 위에 있어 휠을 받을 수 있는지 알린다. */
	void SetImageHovered(bool hovered) { isImageHovered = hovered; }
	/** 패널이 그릴 때마다 장면 이미지 왼쪽 위의 창 클라이언트 좌표를 알린다. */
	void SetImageOrigin(const Vector2& origin) { imageOrigin = origin; }
	/** DataHub 초기화 후 양수인 픽셀 크기로 호출한다. true는 준비 요청 접수를 뜻한다. */
	bool PrepareRenderTarget(std::uint32_t width, std::uint32_t height);
	/** DataHub 종료 전에 호출한다. 해제 요청이 실패하면 타깃 상태를 유지한다. */
	bool ShutdownRenderTarget();

private:
	// 렌더 타깃 등록 이름이다. 창 번호를 붙여 창끼리 겹치지 않게 한다.
	std::wstring renderTargetName;

	// 기반 Viewport의 출력 대상으로 지정한 렌더 타깃이다.
	TextureRenderTarget2D renderTarget;
	bool shouldRenderScene = false;
	// 장면 패널이 지난번에 그려질 때 포커스를 갖고 있었으면 true다.
	bool isPanelFocused = false;
	// 장면 패널이 지난번에 그려질 때 마우스가 장면 이미지 위에 있었으면 true다.
	bool isImageHovered = false;
	// 장면 이미지 왼쪽 위의 창 클라이언트 픽셀 좌표다. 게임 입력의 마우스 위치를 이미지 기준으로 옮길 때 쓴다.
	Vector2 imageOrigin;
};

#pragma once

#include "EditorSelection.h"
#include "EditorViewport.h"
#include "EditorVisibility.h"
#include "EditorWorldSession.h"
#include "IApplication.h"
#include "Panels/ContentBrowserPanel.h"
#include "Panels/HierarchyPanel.h"
#include "Panels/InspectorPanel.h"
#include "Panels/ViewportPanel.h"
#include "Renderer/SceneRenderRequest.h"
#include "UnsavedChangesDialog.h"

#include <memory>
#include <optional>
#include <string>

class Engine;
class GameObject;

class EditorApplication final : public IApplication
{
public:
	// 패널 UI가 에디터의 핵심 기능이므로 GUI 준비를 요구한다.
	bool UsesGui() const noexcept override { return true; }

	bool OnInitialize(Engine& inEngine) override;
	void OnCloseRequested(Engine& inEngine) override;
	void OnUpdate(const InputState& input, float deltaTime) override;
	void OnGui() override;
	void OnShutdown() noexcept override;

private:
	// 저장 확인 창의 답을 기다리는 작업의 종류다.
	enum class PendingActionType : unsigned char { OpenLevel, Exit };

	struct PendingAction
	{
		PendingActionType type;
		// 열려던 맵의 콘텐츠 기준 경로다. OpenLevel일 때만 쓴다.
		std::string levelPath;
	};

	void ProcessLevelOpenRequest();

	/** action을 보류하고 저장 확인 창을 연다. 답은 ProcessUnsavedChangesChoice가 처리한다. */
	void AskToSaveBefore(PendingAction action);

	/** 저장 확인 창의 답을 꺼내 보류한 작업을 이어 가거나 취소한다. */
	void ProcessUnsavedChangesChoice();

	/** 저장 확인이 끝난 action을 실행한다. */
	void ContinuePendingAction(const PendingAction& action);

	/** Hierarchy의 Prefab 만들기 요청을 세션에 전달하고, 성공하면 콘텐츠 브라우저를 새로고침한다. */
	void ProcessCreatePrefabRequest();

	// 툴바 버튼이 남기는 요청이다. Paused에서 Play 버튼은 Resume을 남긴다.
	enum class EditorPlayRequest : unsigned char { Play, Pause, Resume, Stop };

	/** OnGui에서 Play, Pause, Stop 버튼을 그리고 누른 버튼의 요청만 남긴다. */
	void DrawPlayToolbar();

	/** OnUpdate 시작에서 남은 요청을 세션에 전달하고 비운다. */
	void ProcessPlayRequest();

	/** 편집 중이고 연 맵이 있으면 true다. File > Save 항목과 Ctrl+S가 같은 조건을 쓴다. */
	bool CanSave() const;

	/** OnGui 맨 앞에서 창 맨 위의 메뉴 막대(File > Save, Edit > Undo, Redo)를 그리고, 고른 항목이나 단축키의 요청만 남긴다. */
	void DrawMainMenuBar();

	/** File > Save나 Ctrl+S가 남긴 저장 요청을 처리하고 결과를 로그로 알린다. */
	void ProcessSaveRequest();

	/** Edit > Undo나 Ctrl+Z가 남긴 요청으로 Edit World를 한 칸 앞 상태로 되돌리고, 실패하면 로그로 알린다. */
	void ProcessUndoRequest();

	/** Edit > Redo나 Ctrl+Y가 남긴 요청으로 Undo로 되돌린 Edit World를 한 칸 뒤 상태로 다시 옮기고, 실패하면 로그로 알린다. */
	void ProcessRedoRequest();

	/** 연 맵을 저장하고 결과를 로그로 알린다. 저장했으면 true다. File > Save, Ctrl+S와 저장 확인 창의 Save가 함께 쓴다. */
	bool SaveCurrentLevel();

	/** 콘텐츠 기준 경로의 맵을 열고, 실패하면 로그로 알린다. 저장하지 않은 변경은 확인하지 않는다. */
	void OpenRequestedLevel(const std::string& relativePath);

	/** gameObject와 자손의 메시 범위로 에디터 뷰포트의 카메라를 옮긴다. 메시가 없으면 월드 위치 주변의 기본 크기를 쓴다. */
	void FocusViewportOnGameObject(const GameObject& gameObject);

private:
	// OnInitialize에서 빌리고 OnShutdown에서 비운다. 소유하지 않는다.
	Engine* engine = nullptr;

	// OnInitialize에서 엔진의 칸을 받아 만들고 OnShutdown에서 파괴한다. 그 사이에는 항상 유효하다.
	std::unique_ptr<EditorWorldSession> worldSession;
	EditorSelection selection;
	// Hierarchy 눈 버튼으로 숨긴 객체다. 에디터 뷰포트가 읽으며 맵을 열면 비운다.
	EditorVisibility visibility;
	// OnInitialize에서 만들어 엔진에 넘긴다. 엔진이 소유하며 OnShutdown에서 포인터를 비운다.
	EditorViewport* editorViewport = nullptr;
	HierarchyPanel hierarchyPanel;
	InspectorPanel inspectorPanel;
	// 콘텐츠 파일 선택은 GameObject 전용 EditorSelection과 별도로 관리한다.
	ContentBrowserPanel contentBrowserPanel;
	ViewportPanel viewportPanel;

	// ImGui가 이 문자열을 빌려 쓰며, OnShutdown 뒤 Context를 파괴할 때도 사용한다.
	std::string layoutIniPath;

	// 다음 OnUpdate에서 처리할 요청이다. 패널이 World를 순회하는 중에 World를 바꾸지 않도록 미룬다.
	std::optional<EditorPlayRequest> playRequest;
	bool saveRequested = false;
	bool undoRequested = false;
	bool redoRequested = false;

	UnsavedChangesDialog unsavedChangesDialog;
	// 저장 확인 창의 답을 기다리는 작업이다. 답을 처리하면 비운다.
	std::optional<PendingAction> pendingAction;
};

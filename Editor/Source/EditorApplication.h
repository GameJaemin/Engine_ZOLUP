#pragma once

#include "EditorExtensionRegistry.h"
#include "EditorSelection.h"
#include "EditorViewport.h"
#include "EditorLayout.h"
#include "EditorVisibility.h"
#include "EditorWorldSession.h"
#include "IApplication.h"
#include "Panels/ContentBrowserPanel.h"
#include "Panels/HierarchyPanel.h"
#include "Panels/InspectorPanel.h"
#include "Panels/MaterialEditorPanel.h"
#include "Panels/ParticleEditorPanel.h"
#include "Panels/SequencePanel.h"
#include "Panels/StatsPanel.h"
#include "Panels/ViewportPanel.h"
#include "Panels/WidgetDesignerPanel.h"
#include "Renderer/SceneRenderRequest.h"
#include "UnsavedChangesDialog.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Engine;
class GameObject;

class EditorApplication final : public IApplication
{
public:
	/** registerExtensions는 OnInitialize에서 기본 표시를 등록한 뒤 한 번 부른다. 비어 있으면 확장 없이 시작한다. */
	explicit EditorApplication(EditorExtensionRegistration registerExtensions = nullptr);

	// 패널 UI가 에디터의 핵심 기능이므로 GUI 준비를 요구한다.
	bool UsesGui() const noexcept override { return true; }

	bool OnInitialize(Engine& inEngine) override;
	void OnCloseRequested(Engine& inEngine) override;
	void OnUpdate(const InputState& input, float deltaTime) override;
	void OnGui() override;
	void OnShutdown() noexcept override;

private:
	// 저장 확인을 거쳐 실행하는 작업의 종류다.
	enum class PendingActionType : unsigned char { OpenLevel, Exit, OpenWidget, CloseWidget };

	// 저장 여부를 물을 대상이다.
	enum class SaveTarget : unsigned char { Level, Widget };

	struct PendingAction
	{
		PendingActionType type;
		// OpenLevel이면 맵, OpenWidget이면 UI 파일의 콘텐츠 기준 경로다. 다른 종류는 비어 있다.
		std::string path;
		// 아직 묻지 않은 대상이다. 앞에서부터 묻고, 비면 작업을 실행한다.
		std::vector<SaveTarget> remainingTargets;
	};

	void ProcessLevelOpenRequest();

	/** 콘텐츠 브라우저에서 더블클릭한 UI 파일을 위젯 디자이너로 연다. 바뀐 내용이 있으면 먼저 묻는다. */
	void ProcessWidgetOpenRequest();

	/** 콘텐츠 브라우저에서 더블클릭한 재질 파일을 재질 편집 창으로 연다. 고친 값은 바로 저장되므로 묻지 않는다. */
	void ProcessMaterialOpenRequest();

	/** 콘텐츠 브라우저에서 더블클릭한 파티클 효과 파일을 파티클 편집 창으로 연다. 고친 값은 바로 저장되므로 묻지 않는다. */
	void ProcessParticleEffectOpenRequest();

	/** 위젯 디자이너의 저장 버튼이나 Ctrl+S가 남긴 요청으로 UI 파일을 저장한다. */
	void ProcessWidgetSaveRequest();

	/** 바뀐 내용이 있는 위젯 디자이너의 X 버튼 요청에 저장 여부를 물은 뒤 닫는다. */
	void ProcessWidgetCloseRequest();

	/** type에 필요한 대상 중 바뀐 것만 골라 차례로 저장 여부를 묻는다. 물을 것이 없으면 바로 실행한다. 기다리던 작업은 버린다. */
	void StartAction(PendingActionType type, std::string path = {});

	/** pendingAction의 첫 대상을 확인 창으로 묻는다. 답은 ProcessUnsavedChangesChoice가 처리한다. */
	void AskNextTarget();

	/** 저장 확인 창의 답을 꺼내 다음 대상을 묻거나, 보류한 작업을 실행하거나 취소한다. */
	void ProcessUnsavedChangesChoice();

	/** 저장 확인이 끝난 action을 실행한다. */
	void ContinuePendingAction(const PendingAction& action);

	/** Hierarchy의 Prefab 만들기 요청을 세션에 전달하고, 성공하면 콘텐츠 브라우저를 새로고침한다. */
	void ProcessCreatePrefabRequest();

	/** Hierarchy나 Inspector의 프리팹에 적용 요청을 세션에 전달하고, 성공하면 ReleaseOldAssetObjects를 부른다. 결과는 로그로 알린다. */
	void ProcessApplyPrefabRequest();

	/** 콘텐츠 브라우저의 Reimport 요청을 세션에 전달하고, 성공하면 ReleaseOldAssetObjects를 부른다. 결과는 로그로 알린다. */
	void ProcessReimportRequest();

	/**
	 * 리임포트나 프리팹 적용이 에셋 캐시를 새 객체로 바꾼 뒤 부른다. 옛 에셋 객체를 쥔 에디터 쪽 기록
	 * (Inspector의 컴포넌트 복사본, 재질 편집 창, 파티클 편집 창)을 정리한다. 캐시를 새 객체로 바꾸는 기능을 더하면 여기서 부른다.
	 */
	void ReleaseOldAssetObjects();

	// 툴바 버튼이 남기는 요청이다. Paused에서 Play 버튼은 Resume을 남긴다.
	enum class EditorPlayRequest : unsigned char { Play, Pause, Resume, Stop };

	/** 메뉴 막대 바로 아래 고정 줄에 Play, Pause, Stop 버튼을 그리고 누른 버튼의 요청만 남긴다. 도킹 공간보다 먼저 부른다. */
	void DrawPlayToolbar();

	/** OnUpdate 시작에서 남은 요청을 세션에 전달하고 비운다. */
	void ProcessPlayRequest();

	/** 편집 중이고 연 맵이 있으면 true다. File > Save 항목과 Ctrl+S가 같은 조건을 쓴다. */
	bool CanSave() const;

	/** OnGui 맨 앞에서 창 맨 위의 메뉴 막대(File > Save, Edit > Undo, Redo, 도구 > 텍스처 캐시 빌드, 창 > 뷰포트 창 열고 닫기, 패널 최대화)를 그리고, 고른 항목이나 단축키의 요청만 남긴다. 창 열고 닫기는 바로 바꾼다. */
	void DrawMainMenuBar();

	/** File > Save나 Ctrl+S가 남긴 저장 요청을 처리하고 결과를 로그로 알린다. */
	void ProcessSaveRequest();

	/** 도구 > 텍스처 캐시 빌드 요청으로 지금까지 불러온 재질 텍스처의 캐시를 만들고 결과를 로그로 알린다. 끝날 때까지 에디터가 멈춘다. */
	void ProcessTextureCacheBuildRequest();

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

	/** 어느 창이든 에디터 카메라를 조작하는 중이면 true다. */
	bool IsAnyViewportCameraActive() const;

	/** index 칸의 창이 이번 프레임에 닫혔을 때 카메라 조작을 끝내고, 활성 창이었으면 0번 창으로 돌린다. */
	void HandleViewportClosed(int index);

	// 에디터 뷰포트 창의 최대 개수다. 렌더 레이어 8칸 중 나머지는 SceneCapture가 쓴다.
	static constexpr int MaxViewportCount = 4;

	// 뷰포트 창 하나다. 0번 칸은 항상 열려 있고, 나머지는 "창" 메뉴로 열고 닫는다.
	struct ViewportSlot
	{
		// OnInitialize에서 만들어 엔진에 넘긴다. 엔진이 소유하며 OnShutdown에서 비운다.
		EditorViewport* viewport = nullptr;
		// 이동 금지 타입이라 unique_ptr로 둔다. OnInitialize에서 만든다.
		std::unique_ptr<ViewportPanel> panel;
		bool isOpen = false;
	};

private:
	// OnInitialize에서 빌리고 OnShutdown에서 비운다. 소유하지 않는다.
	Engine* engine = nullptr;

	// 생성자에서 받아 OnInitialize에서 한 번 부른다.
	EditorExtensionRegistration registerExtensions = nullptr;

	// 컴포넌트 표시와 편집 중 패널의 등록부다. 패널보다 먼저 만들어지고 늦게 파괴되도록 앞에 둔다.
	EditorExtensionRegistry extensions;

	// 에디터 전체의 편집 이력이다. 등록된 문서보다 늦게 파괴되도록 worldSession보다 앞에 둔다.
	EditorUndoRedo undoRedo;
	// OnInitialize에서 엔진의 칸을 받아 만들고 OnShutdown에서 파괴한다. 그 사이에는 항상 유효하다.
	std::unique_ptr<EditorWorldSession> worldSession;
	EditorSelection selection;
	// Hierarchy 눈 버튼으로 숨긴 객체다. 에디터 뷰포트가 읽으며 맵을 열면 비운다.
	EditorVisibility visibility;
	std::array<ViewportSlot, MaxViewportCount> viewportSlots;
	// 마지막으로 포커스한 창 번호다. F 포커스가 이 창의 카메라를 옮긴다. 열린 창만 가리킨다.
	int activeViewportIndex = 0;
	// Play를 시작할 때의 activeViewportIndex다. Play 중 이 창이 게임 카메라로 그리고 게임 입력과 소리를 맡는다.
	int playViewportIndex = 0;
	// Play를 시작한 직후 true다. 다음 그리기에서 게임 창에 포커스를 주고 비운다.
	bool shouldFocusPlayViewport = false;
	HierarchyPanel hierarchyPanel;
	InspectorPanel inspectorPanel;
	// 콘텐츠 파일 선택은 GameObject 전용 EditorSelection과 별도로 관리한다.
	ContentBrowserPanel contentBrowserPanel;
	StatsPanel statsPanel;
	// "창" 메뉴와 창의 X 버튼이 바꾼다. 저장하지 않아 에디터를 켜면 닫혀 있다.
	bool isStatsOpen = false;
	SequencePanel sequencePanel;
	// "창" 메뉴와 창의 X 버튼이 바꾼다. 저장하지 않아 에디터를 켜면 닫혀 있다.
	bool isSequenceOpen = false;
	// 미리보기 칸과 뷰포트는 엔진이 소유하고 이 패널이 빌려 쓴다.
	WidgetDesignerPanel widgetDesignerPanel;
	MaterialEditorPanel materialEditorPanel;
	ParticleEditorPanel particleEditorPanel;
	// 모든 뷰포트 창이 함께 쓰는 기즈모 모드와 스냅 설정이다.
	ViewportGizmoSettings gizmoSettings;

	// 도킹 배치를 맡는다. ImGui가 Context를 파괴할 때도 배치 파일 경로를 읽으므로 이 앱과 수명이 같아야 한다.
	EditorLayout layout;

	// 다음 OnUpdate에서 처리할 요청이다. 패널이 World를 순회하는 중에 World를 바꾸지 않도록 미룬다.
	std::optional<EditorPlayRequest> playRequest;
	bool saveRequested = false;
	bool textureCacheBuildRequested = false;
	bool undoRequested = false;
	bool redoRequested = false;

	UnsavedChangesDialog unsavedChangesDialog;
	// 저장 확인 창의 답을 기다리는 작업이다. 답을 처리하면 비운다.
	std::optional<PendingAction> pendingAction;
};

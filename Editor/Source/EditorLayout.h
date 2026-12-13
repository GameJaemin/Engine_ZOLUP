#pragma once

#include <imgui.h>

#include <optional>
#include <string>

/** 에디터 창의 도킹 배치를 맡는다. 패널은 그리지 않고, 패널 창이 놓일 칸과 최대화 상태만 정한다. */
class EditorLayout
{
public:
	/** ImGui Context를 만든 뒤 첫 프레임 전에 부른다. 도킹을 켜고 배치 파일 경로를 ImGui에 넘긴다. */
	void Initialize();

	/** OnGui에서 메뉴 막대와 Play 툴바 다음, 패널보다 먼저 매 프레임 부른다. 저장된 배치가 없으면 centerWindowName 창을 가운데에 둔 기본 배치를 만든다. */
	void DrawDockSpace(const char* centerWindowName);

	/** windowName 창의 최대화를 요청한다. 최대화 중이면 이름과 관계없이 복원한다. 다음 DrawDockSpace에서 처리하며, 평소 도킹 공간에 붙어 있지 않은 창은 무시한다. */
	void RequestToggleMaximize(const char* windowName);

	/** 마지막으로 초점을 받은 도킹 패널 창의 이름이다. 없으면 nullptr다. 단축키와 메뉴가 최대화 대상으로 쓴다. */
	const char* GetLastFocusedPanelName() const;

	bool IsMaximized(const char* windowName) const;
	bool IsAnyMaximized() const { return maximizeState != MaximizeState::None; }

private:
	// WaitingPlaceholder: 이번 프레임에는 평소 배치를 그대로 두고 자리표시 창만 원래 칸에 넣는다. 창은 다음 프레임에 옮긴다.
	enum class MaximizeState : unsigned char { None, WaitingPlaceholder, Maximized };

	void TrackFocusedPanel();
	void ApplyMaximizeRequest();
	void BeginMaximize(const std::string& windowName);
	void EndMaximize();

	// ImGui가 빌려 쓰며 Context를 파괴할 때도 읽는다. 경로를 정하지 못하면 비어 있고, 그때는 ImGui 기본값을 쓴다.
	std::string iniPath;

	// DrawDockSpace가 매 프레임 같은 ID 범위에서 구한다.
	ImGuiID dockSpaceID = 0;
	ImGuiID maximizeDockSpaceID = 0;
	MaximizeState maximizeState = MaximizeState::None;
	std::string maximizedWindowName;
	// 최대화 전에 창이 붙어 있던 칸이다. 자리표시 창이 이 칸을 지키고, 복원할 때 창이 돌아온다.
	ImGuiID originalDockID = 0;
	// 최대화하는 동안 비워 둔 ImGui 배치 파일 이름이다. 복원할 때 되돌린다.
	const char* iniFilenameBeforeMaximize = nullptr;
	// 다음 DrawDockSpace에서 처리할 최대화 요청이다.
	std::optional<std::string> pendingToggleName;
	std::string lastFocusedPanelName;
};

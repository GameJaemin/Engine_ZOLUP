#include "EditorLayout.h"

#include "Core/Log.h"
#include "Panels/ContentBrowserPanel.h"
#include "Panels/HierarchyPanel.h"
#include "Panels/InspectorPanel.h"
#include "Paths.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace
{
	// 최대화하는 동안 원래 칸을 지키는 빈 창이다. 숨긴 도킹 공간 안에 있어 보이지 않는다.
	constexpr const char* MaximizePlaceholderWindowName = "##MaximizePlaceholder";

	std::string ResolveLayoutIniPath()
	{
		std::filesystem::path iniPath;
		if (!Paths::GetAbsolutePath("Saved/Editor/imgui.ini", iniPath))
		{
			Log::Write(LogLevel::Warning, "Editor", "Could not resolve the editor layout path");
			return {};
		}

		std::error_code error;
		std::filesystem::create_directories(iniPath.parent_path(), error);
		if (error)
		{
			Log::Write(LogLevel::Warning, "Editor", "Could not create the editor layout directory: " + error.message());
			return {};
		}

		const std::u8string utf8Path = iniPath.u8string();
		return std::string(utf8Path.begin(), utf8Path.end());
	}

	/**
	 * 도킹 공간을 오른쪽 Inspector, 아래 Content Browser, 왼쪽 Hierarchy와 가운데 Viewport로 나눈다.
	 * 비율은 viewport 작업 영역 기준이다. viewportWindowName은 가운데에 둘 장면 창의 이름이다.
	 */
	void BuildDefaultDockLayout(ImGuiID dockSpaceID, const ImGuiViewport& viewport, const char* viewportWindowName)
	{
		ImGui::DockBuilderAddNode(dockSpaceID, ImGuiDockNodeFlags_DockSpace);
		// 나누기 전에 크기를 정해야 나눈 비율이 정확하다.
		ImGui::DockBuilderSetNodeSize(dockSpaceID, viewport.WorkSize);

		// 나눌 때마다 centerID는 남은 칸으로 바뀌고, 마지막에 남은 칸에 Viewport를 배치한다.
		ImGuiID centerID = dockSpaceID;
		const ImGuiID rightID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Right, 0.25f, nullptr, &centerID);
		const ImGuiID bottomID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Down, 0.3f, nullptr, &centerID);
		// 남은 폭은 전체의 75%이므로 전체의 20%가 되도록 0.2 / 0.75를 사용한다.
		const ImGuiID leftID = ImGui::DockBuilderSplitNode(centerID, ImGuiDir_Left, 0.2f / 0.75f, nullptr, &centerID);

		ImGui::DockBuilderDockWindow(InspectorPanel::WindowName, rightID);
		ImGui::DockBuilderDockWindow(ContentBrowserPanel::WindowName, bottomID);
		ImGui::DockBuilderDockWindow(HierarchyPanel::WindowName, leftID);
		ImGui::DockBuilderDockWindow(viewportWindowName, centerID);
		ImGui::DockBuilderFinish(dockSpaceID);
	}
}

void EditorLayout::Initialize()
{
	// 패널을 탭과 칸으로 붙일 수 있게 한다. 렌더러가 창 밖 출력을 지원하지 않아 멀티 뷰포트는 켜지 않는다.
	ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;

	iniPath = ResolveLayoutIniPath();
	if (!iniPath.empty()) { ImGui::GetIO().IniFilename = iniPath.c_str(); }
}

void EditorLayout::DrawDockSpace(const char* centerWindowName)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	// 저장된 배치의 도킹 공간 ID와 같아야 하므로 이름과 부르는 위치를 바꾸지 않는다.
	dockSpaceID = ImGui::GetID("EditorDockSpace");
	maximizeDockSpaceID = ImGui::GetID("EditorMaximizeDockSpace");

	// ImGui가 첫 프레임을 시작할 때 ini를 읽는다. 복원된 도킹 노드가 없을 때만 기본 배치를 만든다.
	if (ImGui::DockBuilderGetNode(dockSpaceID) == nullptr)
	{
		BuildDefaultDockLayout(dockSpaceID, *viewport, centerWindowName);
	}

	TrackFocusedPanel();
	ApplyMaximizeRequest();

	if (maximizeState != MaximizeState::Maximized)
	{
		// 엔진 창 전체를 패널을 붙일 수 있는 도킹 공간으로 만든다.
		// 가운데 도킹 창이 없을 때는 뒤의 화면이 보이고 입력도 통과하게 한다.
		ImGui::DockSpaceOverViewport(dockSpaceID, viewport, ImGuiDockNodeFlags_PassthruCentralNode);
	}
	else
	{
		// 평소 배치는 화면에서 숨기되 도킹은 유지한다. DockSpaceOverViewport를 두 번 부르면 같은 창이 되므로 DockSpace를 직접 부른다.
		ImGui::DockSpace(dockSpaceID, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
		// 최대화한 창 하나만 받는다. 다른 창이 칸을 나누거나 탭을 끌어내지 못하게 막는다.
		ImGui::DockSpaceOverViewport(maximizeDockSpaceID, viewport, ImGuiDockNodeFlags_NoDockingSplit | ImGuiDockNodeFlags_NoUndocking);
	}

	if (maximizeState == MaximizeState::None) { return; }

	// Begin하는 순간 원래 칸에 들어가, 최대화한 창이 떠나도 칸이 지워지지 않게 지킨다.
	ImGui::SetNextWindowDockID(originalDockID, ImGuiCond_Always);
	ImGui::Begin(MaximizePlaceholderWindowName, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
	ImGui::End();

	if (maximizeState == MaximizeState::WaitingPlaceholder)
	{
		maximizeState = MaximizeState::Maximized;
		return;
	}

	// DockBuilderDockWindow는 호출 즉시 창을 원래 칸에서 뺀다. 자리표시 창이 이미 칸에 있으므로 칸은 남는다.
	const ImGuiWindow* target = ImGui::FindWindowByName(maximizedWindowName.c_str());
	if (target != nullptr && target->DockId == originalDockID)
	{
		ImGui::DockBuilderDockWindow(maximizedWindowName.c_str(), maximizeDockSpaceID);
	}
}

void EditorLayout::RequestToggleMaximize(const char* windowName)
{
	pendingToggleName = windowName != nullptr ? windowName : "";
}

const char* EditorLayout::GetLastFocusedPanelName() const
{
	return lastFocusedPanelName.empty() ? nullptr : lastFocusedPanelName.c_str();
}

bool EditorLayout::IsMaximized(const char* windowName) const
{
	return maximizeState != MaximizeState::None && windowName != nullptr && maximizedWindowName == windowName;
}

void EditorLayout::TrackFocusedPanel()
{
	// 메뉴나 팝업, 떠 있는 창에 초점이 있으면 앞서 기억한 패널을 유지한다.
	const ImGuiWindow* focused = ImGui::GetCurrentContext()->NavWindow;
	if (focused == nullptr) { return; }
	// RootWindow는 도킹 칸을 넘지 않으므로 패널 창 자체다.
	const ImGuiWindow* panel = focused->RootWindow;
	if (panel == nullptr || panel->DockNode == nullptr) { return; }
	const ImGuiID rootID = ImGui::DockNodeGetRootNode(panel->DockNode)->ID;
	if (rootID == dockSpaceID || rootID == maximizeDockSpaceID) { lastFocusedPanelName = panel->Name; }
}

void EditorLayout::ApplyMaximizeRequest()
{
	// 최대화한 창이 지난 프레임에 그려지지 않았으면(닫힘) 빈 화면이 남지 않게 복원한다.
	if (maximizeState == MaximizeState::Maximized)
	{
		const ImGuiWindow* target = ImGui::FindWindowByName(maximizedWindowName.c_str());
		if (target == nullptr || target->LastFrameActive < ImGui::GetFrameCount() - 1) { EndMaximize(); }
	}

	if (!pendingToggleName.has_value()) { return; }
	const std::string windowName = std::move(*pendingToggleName);
	pendingToggleName.reset();

	if (maximizeState != MaximizeState::None) { EndMaximize(); }
	else { BeginMaximize(windowName); }
}

void EditorLayout::BeginMaximize(const std::string& windowName)
{
	// 떠 있는 창은 크기를 이미 자유롭게 바꿀 수 있으므로 평소 도킹 공간에 붙은 창만 최대화한다.
	ImGuiWindow* window = ImGui::FindWindowByName(windowName.c_str());
	if (window == nullptr || window->DockNode == nullptr || ImGui::DockNodeGetRootNode(window->DockNode)->ID != dockSpaceID) { return; }

	// 최대화한 배치는 저장하지 않는다. 그 전에 아직 저장하지 않은 평소 배치를 먼저 저장한다.
	ImGuiIO& io = ImGui::GetIO();
	if (io.IniFilename != nullptr) { ImGui::SaveIniSettingsToDisk(io.IniFilename); }
	iniFilenameBeforeMaximize = io.IniFilename;
	io.IniFilename = nullptr;

	maximizedWindowName = windowName;
	originalDockID = window->DockId;
	maximizeState = MaximizeState::WaitingPlaceholder;
}

void EditorLayout::EndMaximize()
{
	// 원래 칸에는 자리표시 창이 남아 있으므로 바로 되돌려도 칸이 살아 있다. 자리표시 창은 다음 프레임에 칸에서 빠진다.
	ImGui::DockBuilderDockWindow(maximizedWindowName.c_str(), originalDockID);
	// 배치 파일에 빈 최대화 칸이 남지 않게 지운다.
	ImGui::DockBuilderRemoveNode(maximizeDockSpaceID);
	ImGui::GetIO().IniFilename = iniFilenameBeforeMaximize;

	maximizeState = MaximizeState::None;
	maximizedWindowName.clear();
	originalDockID = 0;
	iniFilenameBeforeMaximize = nullptr;
}

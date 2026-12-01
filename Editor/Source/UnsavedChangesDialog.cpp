#include "UnsavedChangesDialog.h"

#include <imgui.h>

#include <utility>

namespace
{
	// 팝업 ID다. Open 요청과 그리기가 같은 Draw 안에서 이 이름을 쓴다.
	constexpr const char* PopupName = "Unsaved Changes";
}

void UnsavedChangesDialog::Open(std::string newLevelName, bool newCanSave)
{
	levelName = std::move(newLevelName);
	canSave = newCanSave;
	// 이전 질문에 대한 답이므로 새 질문에 쓰지 않는다.
	choice.reset();
	shouldOpen = true;
}

void UnsavedChangesDialog::Draw()
{
	if (std::exchange(shouldOpen, false)) { ImGui::OpenPopup(PopupName); }

	// 처음 뜰 때 화면 가운데에 둔다. 창 크기는 내용에 맞춘다.
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(PopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { return; }

	ImGui::Text("%s has unsaved changes.", levelName.c_str());
	ImGui::TextUnformatted("Save before continuing?");
	// 파일 없이 시작한 맵은 저장할 곳이 없어 이유를 보여 주고 Save를 막는다.
	if (!canSave) { ImGui::TextDisabled("This map was not opened from a file, so it cannot be saved."); }

	ImGui::BeginDisabled(!canSave);
	if (ImGui::Button("Save")) { choice = UnsavedChangesChoice::Save; }
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Don't Save")) { choice = UnsavedChangesChoice::DontSave; }
	ImGui::SameLine();
	if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) { choice = UnsavedChangesChoice::Cancel; }

	// 답을 고른 프레임에 닫는다. 처리는 호출자가 다음 OnUpdate에서 한다.
	if (choice.has_value()) { ImGui::CloseCurrentPopup(); }
	ImGui::EndPopup();
}

std::optional<UnsavedChangesChoice> UnsavedChangesDialog::TakeChoice()
{
	return std::exchange(choice, std::nullopt);
}

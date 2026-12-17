#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "ContentSceneState.h"

#include "HeartComponent.h"
#include "HearingComponent.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "PoseAnimatorComponent.h"
#include "StitchBrainComponent.h"
#include "RearCameraComponent.h"
#include "CaughtCameraComponent.h"
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"

#include "AssetManager.h"
#include "Camera/CameraViewInfo.h"
#include "Component/CameraComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Core/Math/Vector3.h"

#include <imgui.h>
#include <imgui_stdlib.h>
#include <Windows.h>

#include <algorithm>
#include <cstdio>
#include <functional>

void BabyDollApplication::DrawPanelContents()
{
	if (ImGui::CollapsingHeader("플레이 안내"))
	{
		ImGui::Checkbox("잠긴 곳 피드백", &lockedFeedback);
		ImGui::Checkbox("목표 문구 표시", &scenarioShowObjective);
		ImGui::Checkbox("길 안내 표시", &navGuideEnabled);
		// 맵 폴더 단위로 켜고 끈다. 적용은 UpdateDevContentFolders가 한다.
		ImGui::Checkbox("안내 조명 (V2)", &guideLightsEnabled);
		ImGui::Checkbox("사용설명서 이미지 읽기 (V2)", &readImageManualEnabled);
		// 새 게임을 다시 하지 않고 초반 조작 안내를 시험한다(맵 수치 tutorialDelay 뒤에 뜬다).
		if (ImGui::Button("초반 조작 안내 다시 띄우기")) { StartTutorialGuide(); }
	}

	if (ImGui::CollapsingHeader("진행과 이동"))
	{
		if (devCheckpointsDirty) { RefreshDevCheckpoints(); }
		// 펼친 목록에서 고르면 다음 Update에서 그 지점으로 복구한다(devCheckpointRequest).
		ImGui::BeginDisabled(devCheckpoints.empty());
		if (ImGui::BeginCombo("세이브 포인트", devCheckpoints.empty() ? "지난 체크포인트 없음" : "골라서 복구"))
		{
			for (const DevCheckpointSlot& slot : devCheckpoints)
			{
				if (ImGui::Selectable(slot.label.c_str())) { devCheckpointRequest = slot.path; }
			}
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();

		// 선택한 지점의 위치로 이동하고 현재 챕터 진행 상태는 유지한다.
		ImGui::BeginDisabled(!levelScenario || OnlineActive());
		if (ImGui::BeginCombo("위치 이동", "배치 지점 고르기"))
		{
			ImGui::Checkbox("전체 마커 보기", &showAllDevTeleportMarkers);
			const bool splitFloors = SplitFloorsByHeight();
			const auto drawMarkers = [&](bool basement)
			{
				for (const auto& [id, item] : levelScenario->authored)
				{
					if (splitFloors && (item->transform.position.y < -100.0f) != basement) { continue; }
					const bool hasDisplayName = !item->devTeleportLabel.empty();
					if (!hasDisplayName && !showAllDevTeleportMarkers) { continue; }

					const char* kind = item->kind == ContentKind::PlayerStart ? "시작"
						: item->kind == ContentKind::Checkpoint ? "체크포인트"
						: item->role == "marker" ? "마커" : nullptr;
					if (!kind) { continue; }
					const std::string label = hasDisplayName
						? item->devTeleportLabel : std::string(kind) + "  " + id;
					const std::string selectableLabel = label + "###" + id;
					if (ImGui::Selectable(selectableLabel.c_str()))
					{
						devTeleportRequest = id;
						devCheckpointTeleportError = nullptr;
					}
					ImGui::SetItemTooltip("%s", id.c_str());
				}
			};
			if (splitFloors)
			{
				ImGui::SeparatorText("1F");
				drawMarkers(false);
				ImGui::SeparatorText("B1F");
				drawMarkers(true);
			}
			else
			{
				ImGui::Separator();
				drawMarkers(false);
			}
			ImGui::SeparatorText("저장된 체크포인트");
			if (devCheckpoints.empty()) { ImGui::TextDisabled("저장된 체크포인트 없음"); }
			for (const DevCheckpointSlot& slot : devCheckpoints)
			{
				const std::string label = slot.label + "###" + slot.path;
				if (ImGui::Selectable(label.c_str())) { devCheckpointTeleportRequest = slot.path; }
			}
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();
		if (devCheckpointTeleportError) { ImGui::TextWrapped("%s", devCheckpointTeleportError); }
		if (ImGui::Button("처음 상태로 초기화")) { resetRequested = true; }
	}

	if (ImGui::CollapsingHeader("입력과 카메라"))
	{
		if (ImGui::Checkbox("자유 이동 (WASD / Shift)", &freeMove)) { player->SetMode(PlayerMode::Moving); occupiedTable = -1; }
		ImGui::SliderFloat("마우스 감도", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
		ImGui::SliderFloat("카메라 따라가기", &config.cameraFollow, 5.0f, 30.0f, "%.0f");
		ImGui::SliderFloat("시점 반응", &config.cameraLookResponse, 12.0f, 70.0f, "%.0f");
		ImGui::SliderFloat("모델 방향 보정", &visualYawOffset, -180.0f, 180.0f, "%.0f");
	}

	if (ImGui::CollapsingHeader("게임플레이 테스트"))
	{
		ImGui::Checkbox("AI 켜기", &aiEnabled);
		ImGui::Checkbox("잡혀도 무시", &godMode);
		if (progress.stage != EscapeStage::Cleared && ImGui::Button("점프 스케어 미리 보기", ImVec2(-1.0f, 28.0f))) { previewCaughtRequested = true; }
		if (stitchCharacter.IsCustom()) { ImGui::TextUnformatted("Stitch는 맵에 지정한 캐릭터 모델을 씁니다."); }
		else { ImGui::Checkbox("복셀 Stitch / 가져온 Scissorman", &useVoxelStitch); }
		if (ImGui::Button("물리 소품 다시 떨어뜨리기")) { dropPropsRequested = true; }
	}

	if (ImGui::CollapsingHeader("소리와 화면"))
	{
		ImGui::Checkbox("소리 값 표시", &showSoundValues);
		ImGui::Checkbox("CCTV 미리 보기", &previewRear);
		ImGui::SliderFloat("CCTV 채도", &config.rearSaturation, 0.0f, 1.0f, "%.2f");
		ImGui::Checkbox("근접 조명", &lightsEnabled);
	}

	DrawScenarioState();
}

void BabyDollApplication::DrawScenarioState()
{
	// 접어 두면 아무것도 돌지 않는다. levelScenario가 없는 맵은 건너뛴다.
	if (!levelScenario || !ImGui::CollapsingHeader("대본 상태")) { return; }
	const LevelScenario& s = *levelScenario;
	ImGui::Text("%d장 %d단계  시간 %.1f초  순찰 %s", s.chapter, s.stage, s.time, s.patrolRoute.empty() ? "-" : s.patrolRoute.c_str());
	ImGui::TextWrapped("목표: %s", s.objective.c_str());

	ImGui::SeparatorText("실행 중인 대본");
	if (s.runs.empty()) { ImGui::TextDisabled("없음"); }
	for (const LevelDesign::Run& run : s.runs)
	{
		// next는 아직 실행하지 않은 줄이다. wait가 남아 있으면 그 시간 뒤에 실행한다.
		const char* next = run.next < run.lines.size() ? run.lines[run.next].c_str() : "(끝)";
		ImGui::BulletText("%s  %zu/%zu  대기 %.1f초", run.source.c_str(), run.next, run.lines.size(), run.wait);
		ImGui::Indent();
		ImGui::TextWrapped("다음: %s", next);
		ImGui::Unindent();
	}

	ImGui::SetNextItemWidth(-1.0f);
	ImGui::InputTextWithHint("##ScenarioFilter", "플래그, 트리거 이름 검색", &devScenarioFilter);
	const auto matches = [&](const std::string& name) { return devScenarioFilter.empty() || name.find(devScenarioFilter) != std::string::npos; };
	const ImU32 offColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);

	ImGui::SeparatorText("플래그 (누르면 켜고 끔, 꺼짐은 회색)");
	// 한 번도 바뀐 적 없는 플래그는 목록에 없으므로 검색어 이름으로 켠다. '|'는 대본 칸 구분자라 받지 않는다.
	if (!devScenarioFilter.empty() && !s.flags.contains(devScenarioFilter) && devScenarioFilter.find('|') == std::string::npos)
	{
		const std::string label = "\"" + devScenarioFilter + "\" 켜기";
		if (ImGui::Button(label.c_str())) { devScenarioRequests.push_back("flag|" + devScenarioFilter + "|1"); }
	}
	// 목록이 길어도 창이 늘어나지 않게 고정 높이 스크롤 칸에 넣는다.
	if (ImGui::BeginChild("##ScenarioFlags", ImVec2(0.0f, 180.0f), ImGuiChildFlags_Borders))
	{
		for (const auto& [name, on] : s.flags)
		{
			if (!matches(name)) { continue; }
			// 값은 바로 바꾸지 않고 대본 줄로 요청한다. 체크 표시는 다음 Update 뒤 실제 값을 따라간다.
			bool checked = on;
			if (!on) { ImGui::PushStyleColor(ImGuiCol_Text, offColor); }
			if (ImGui::Checkbox(name.c_str(), &checked)) { devScenarioRequests.push_back("flag|" + name + (checked ? "|1" : "|0")); }
			if (!on) { ImGui::PopStyleColor(); }
		}
	}
	ImGui::EndChild();

	ImGui::SeparatorText("발동한 트리거");
	if (ImGui::BeginChild("##ScenarioFired", ImVec2(0.0f, 120.0f), ImGuiChildFlags_Borders))
	{
		for (const std::string& name : s.fired)
		{
			if (matches(name)) { ImGui::TextUnformatted(name.c_str()); }
		}
	}
	ImGui::EndChild();

	ImGui::SeparatorText("지금 안에 있는 볼륨");
	if (s.inside.empty()) { ImGui::TextDisabled("없음"); }
	for (const std::string& name : s.inside)
	{
		if (matches(name)) { ImGui::BulletText("%s", name.c_str()); }
	}
}

void BabyDollApplication::UpdateScenarioWidgets()
{
	if (!world || !player || !brain) { return; }
	if (!StartScreenOpen() && !paused) { DrawScenario(); }
}

void BabyDollApplication::DrawDeveloperGui()
{
	if (!world || !player || !brain || !showDebug) { return; }
	if (showSoundValues) { DrawSoundDebug(); }
	ImGui::SetNextWindowSize(ImVec2(420.0f, 320.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("개발자 도구"))
	{
		// Framerate는 ImGui가 최근 프레임 평균으로 내는 값이다.
		const ImGuiIO& io = ImGui::GetIO();
		ImGui::Text("프레임 %.2f ms (%.0f FPS)", io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f, io.Framerate);
		if (ImGui::BeginChild("##DeveloperSections"))
		{
			DrawPanelContents();
		}
		ImGui::EndChild();
	}
	ImGui::End();
}

void BabyDollApplication::ToggleDeveloperTools()
{
	showDebug = !showDebug;
	if (showDebug)
	{
		// 맵을 고쳐 지문 폴더가 바뀌었을 수 있으므로 열 때마다 세이브 포인트 목록을 다시 읽는다.
		devCheckpointsDirty = true;
		capturedBeforeDeveloperTools = captured;
		if (captured) { SetCaptured(false); }
		return;
	}
	// 연 사이에 일시정지하거나 메뉴를 열었으면 잡지 않는다. 이미 게임 화면을 클릭해 잡았으면 CanCaptureOnClick이 false다.
	if (capturedBeforeDeveloperTools && !paused && CanCaptureOnClick()) { SetCaptured(true); }
}

bool BabyDollApplication::CanCaptureOnClick() const
{
	if (!world || !player || captured) { return false; }
	// 시작 화면, Esc 메뉴, 읽기 화면은 마우스로 위젯을 누르므로 잡지 않는다.
	if (levelScenario && (StartScreenOpen() || scenarioEscMenu || !levelScenario->readID.empty())) { return false; }
	// 엔딩 화면(To Be Continued)의 다시 하기 / 타이틀로도 마우스로 누른다.
	if (progress.stage == EscapeStage::Cleared) { return false; }
	return true;
}

void BabyDollApplication::DrawSoundDebug()
{
	// Tab 개발자 도구: v5 4.5 / 8.2 소리 값. 바닥 고리 반경은 괴물이 듣는 두 연속 반경 중 큰 값과 같다.
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float speed = traversal->IsActive() ? traversal->GetSpeed() : player->GetSpeed();
	const float heartRadius = heart->GetSoundRadius();
	// UTF-8 한글은 한 글자가 3바이트라 줄 버퍼를 넉넉히 둔다.
	char lines[8][160];
	std::snprintf(lines[0], sizeof(lines[0]), "속도 %.0f cm/s (최대 %.0f, 달리기 %.0f, 전력 질주 %.0f)", speed, config.maxSpeed, config.walkToRunSpeed, config.runToSprintSpeed);
	std::snprintf(lines[1], sizeof(lines[1]), "심장 %.1f BPM (들림 %.0f, 최대 %.0f)", heart->GetBPM(), config.heartAudible, config.heartMaximum);
	std::snprintf(lines[2], sizeof(lines[2]), "발소리 반경 %.0f cm (%.0f-%.0f)", footRadius, config.footRadiusMinimum, config.footRadiusMaximum);
	std::snprintf(lines[3], sizeof(lines[3]), "심장 반경 %.0f cm (%.0f-%.0f)", heartRadius, config.heartRadiusMinimum, config.heartRadiusMaximum);
	std::snprintf(lines[4], sizeof(lines[4]), "고리 반경 %.0f cm = max(발소리, 심장)", soundRadius);
	std::snprintf(lines[5], sizeof(lines[5]), "실수 소리 %.0f cm (한 번 나는 소리, 고리 아님)", config.wrongSoundRadius);
	std::snprintf(lines[6], sizeof(lines[6]), "Stitch %s  %.1f m", PrototypeMath::StateName(brain->GetState()), PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) / 100.0f);
	std::snprintf(lines[7], sizeof(lines[7]), "애니메이션 %s", playerAnimator ? std::string(playerAnimator->GetClipName()).c_str() : "-");
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	const ImVec2 at{ viewport->WorkPos.x + 16, viewport->WorkPos.y + viewport->WorkSize.y * .35f };
	// 글꼴과 화면 배율에 따라 크기가 달라지므로 실제 글자 크기로 배경 상자를 잡는다.
	const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
	float width = 0.0f;
	for (const char* line : lines) { width = std::max(width, ImGui::CalcTextSize(line).x); }
	draw->AddRectFilled({ at.x - 6, at.y - 6 }, { at.x + width + 6, at.y + 8 * lineHeight + 4 }, IM_COL32(0, 0, 0, 170), 6);
	for (int i = 0; i < 8; ++i) { draw->AddText({ at.x, at.y + i * lineHeight }, i == 4 ? IM_COL32(120, 230, 240, 255) : IM_COL32(230, 230, 230, 255), lines[i]); }
}

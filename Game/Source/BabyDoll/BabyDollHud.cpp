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
#include <Windows.h>

#include <algorithm>
#include <cstdio>
#include <functional>

void BabyDollApplication::DrawPanelContents()
{
	// Framerate는 ImGui가 최근 프레임 평균으로 내는 값이라 숫자가 프레임마다 떨리지 않는다.
	const ImGuiIO& io = ImGui::GetIO();
	ImGui::Text("프레임 %.2f ms (%.0f FPS)", io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f, io.Framerate);
	ImGui::SeparatorText("플레이 모드");
	ImGui::Checkbox("잠긴 곳 피드백", &lockedFeedback);
	ImGui::Checkbox("목표 문구 표시", &scenarioShowObjective);
	ImGui::Checkbox("힌트", &scenarioHints);
	ImGui::SeparatorText("시험 도구");
	if (progress.stage != EscapeStage::Cleared && ImGui::Button("점프 스케어 미리 보기", ImVec2(-1.0f, 28.0f))) { previewCaughtRequested = true; }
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
	ImGui::SeparatorText("입력과 카메라");
	if (ImGui::Checkbox("자유 이동 (WASD / Shift)", &freeMove)) { player->SetMode(PlayerMode::Moving); occupiedTable = -1; }
	ImGui::SliderFloat("마우스 감도", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
	ImGui::SliderFloat("카메라 따라가기", &config.cameraFollow, 5.0f, 30.0f, "%.0f");
	ImGui::SliderFloat("시점 반응", &config.cameraLookResponse, 12.0f, 70.0f, "%.0f");
	ImGui::SliderFloat("모델 방향 보정", &visualYawOffset, -180.0f, 180.0f, "%.0f");
	ImGui::SeparatorText("시험 옵션");
	ImGui::Checkbox("AI 켜기", &aiEnabled);
	ImGui::Checkbox("잡혀도 무시", &godMode);
	// 새 게임을 다시 하지 않고 초반 조작 안내를 시험한다(맵 수치 tutorialDelay 뒤에 뜬다).
	if (ImGui::Button("초반 조작 안내 다시 띄우기")) { StartTutorialGuide(); }
	ImGui::Checkbox("CCTV 미리 보기", &previewRear);
	ImGui::SliderFloat("CCTV 채도", &config.rearSaturation, 0.0f, 1.0f, "%.2f");
	ImGui::Checkbox("근접 조명", &lightsEnabled);
	if (stitchCharacter.IsCustom()) { ImGui::TextUnformatted("Stitch는 맵에 지정한 캐릭터 모델을 씁니다."); }
	else { ImGui::Checkbox("복셀 Stitch / 가져온 Scissorman", &useVoxelStitch); }
	if (ImGui::Button("물리 소품 다시 떨어뜨리기")) { dropPropsRequested = true; }
	if (ImGui::Button("처음 상태로 초기화")) { resetRequested = true; }
}

void BabyDollApplication::UpdateScenarioWidgets()
{
	if (!world || !player || !brain) { return; }
	if (!StartScreenOpen() && !paused) { DrawScenario(); }
}

void BabyDollApplication::DrawDeveloperGui()
{
	if (!world || !player || !brain || !showDebug) { return; }
	DrawSoundDebug();
	ImGui::Begin("개발자 도구");
	DrawPanelContents();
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

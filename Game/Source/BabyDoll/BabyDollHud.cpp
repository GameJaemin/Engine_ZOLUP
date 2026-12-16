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
	if (progress.stage == EscapeStage::Cleared)
	{
		ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.7f, 1.0f), "탈출 성공");
		ImGui::Text("시간  %02d:%02d", static_cast<int>(clearTime) / 60, static_cast<int>(clearTime) % 60);
		ImGui::Text("잡힌 횟수  %d", deaths);
		ImGui::TextWrapped("챕터 출구에 도착했다.");
		if (ImGui::Button("다시 하기", ImVec2(-1.0f, 36.0f))) { ResetRun(); inspect = paused = false; SetCaptured(true); }
		return;
	}
	ImGui::TextWrapped("표시된 경로를 따라 챕터 출구로 가세요.");
	ImGui::Separator();
	if (inspect)
	{
		ImGui::TextWrapped("가져온 괴물 모델을 살펴본 뒤 게임 시험으로 들어갑니다. Esc를 누르면 마우스가 풀립니다.");
		if (ImGui::Button("모델 둘러보기", ImVec2(-1.0f, 32.0f))) { SetCaptured(true); }
		if (ImGui::BeginCombo("애니메이션", monsterModel->animations[inspectClip]->GetName().c_str()))
		{
			for (std::size_t index = 0; index < monsterModel->animations.size(); ++index)
			{
				const std::string& name = monsterModel->animations[index]->GetName();
				if (ImGui::Selectable(name.c_str(), inspectClip == static_cast<int>(index))) { inspectClip = static_cast<int>(index); animator->Play(name); }
			}
			ImGui::EndCombo();
		}
	}
	ImGui::SeparatorText("플레이 모드");
	ImGui::Checkbox("잠긴 곳 피드백", &lockedFeedback);
	ImGui::Checkbox("목표 문구 표시", &scenarioShowObjective);
	ImGui::Checkbox("힌트", &scenarioHints);
	// levelScenario는 초기화 때 항상 만들어진다(InitializeScenario).
	ImGui::TextWrapped("걷기는 WASD가 아니라 두 발 키를 번갈아 누릅니다. 마우스는 시점만 돌립니다. 첫 장면은 9초 동안 이어집니다.");
	ImGui::TextWrapped("첫 출구: 창고 오른쪽 벽 안쪽 구석 근처에 이미 열려 있는 커튼입니다. 협동은 S / 마침표, 혼자 하기는 S / D를 번갈아 누르세요.");
	const bool wasSolo = soloControls;
	if (ImGui::RadioButton("혼자 하기 (S / D)", soloControls)) { soloControls = true; }
	if (ImGui::RadioButton("협동 (S / 마침표)", !soloControls)) { soloControls = false; }
	if (wasSolo != soloControls)
	{
		freeMove = false;
		pending = {};
	}
	if (ImGui::Button(inspect || gameTime == 0.0f ? "탈출 시작" : "계속하기", ImVec2(-1.0f, 36.0f)))
	{
		if (inspect) { ResetRun(); }
		inspect = paused = false;
		SetCaptured(true);
	}
	if (gameTime > 0.0f && ImGui::Button("입구에서 다시 시작", ImVec2(-1.0f, 28.0f))) { ResetRun(); inspect = paused = false; SetCaptured(true); }
	if (!ImGui::CollapsingHeader("시험 도구")) { return; }
	if (progress.stage != EscapeStage::Cleared && ImGui::Button("점프 스케어 미리 보기", ImVec2(-1.0f, 28.0f))) { previewCaughtRequested = true; }
	if (!inspect && ImGui::Button("모델 미리 보기", ImVec2(-1.0f, 28.0f)))
	{
		inspect = paused = true;
		SetCaptured(false);
		orbit->Reset(brain->GetPosition() + Vector3{ 0.0f, 155.0f, 0.0f }, brain->GetYaw() + 180.0f, config);
		animator->Play(monsterModel->animations[inspectClip]->GetName());
	}
	ImGui::SeparatorText("입력과 카메라");
	if (ImGui::Checkbox("자유 이동 (WASD / Shift)", &freeMove)) { player->SetMode(PlayerMode::Moving); occupiedTable = -1; }
	ImGui::SliderFloat("마우스 감도", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
	ImGui::SliderFloat("카메라 따라가기", &config.cameraFollow, 5.0f, 30.0f, "%.0f");
	ImGui::SliderFloat("시점 반응", &config.cameraLookResponse, 12.0f, 70.0f, "%.0f");
	ImGui::SliderFloat("모델 방향 보정", &visualYawOffset, -180.0f, 180.0f, "%.0f");
	ImGui::SeparatorText("시험 옵션");
	ImGui::Checkbox("AI 켜기", &aiEnabled);
	ImGui::Checkbox("잡혀도 무시", &godMode);
	ImGui::Checkbox("옛 미니게임 화면", &legacyMinigameUi);
	ImGui::Checkbox("옛 메뉴 화면", &legacyMenuUi);
	ImGui::Checkbox("옛 HUD 화면", &legacyHudUi);
	ImGui::Checkbox("옛 지도 화면", &legacyMapUi);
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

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
#include "ProximityLightComponent.h"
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

#include <cstdio>
#include <functional>

void BabyDollApplication::DrawPanelContents()
{


	if (grayboxReview)
	{
		if (ImGui::Button("Return to gameplay view")) { grayboxReview = false; }
		return;
	}
	if (progress.stage == EscapeStage::Cleared)
	{
		ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.7f, 1.0f), "YOU ESCAPED");
		ImGui::Text("Time  %02d:%02d", static_cast<int>(clearTime) / 60, static_cast<int>(clearTime) % 60);
		ImGui::Text("Caught  %d time(s)", deaths);
		ImGui::TextWrapped("You reached the chapter exit.");
		if (ImGui::Button("Play again", ImVec2(-1.0f, 36.0f))) { ResetRun(); inspect = paused = false; SetCaptured(true); }

		return;
	}
	ImGui::TextWrapped("Follow the marked route to the chapter exit.");
	ImGui::Separator();
	if (inspect)
	{
		ImGui::TextWrapped("Inspect the imported monster, then enter the gameplay test. Escape releases the mouse.");
		if (ImGui::Button("Orbit model", ImVec2(-1.0f, 32.0f))) { SetCaptured(true); }
		if (ImGui::BeginCombo("Animation", monsterModel->animations[inspectClip]->GetName().c_str()))
		{
			for (std::size_t index = 0; index < monsterModel->animations.size(); ++index)
			{
				const std::string& name = monsterModel->animations[index]->GetName();
				if (ImGui::Selectable(name.c_str(), inspectClip == static_cast<int>(index))) { inspectClip = static_cast<int>(index); animator->Play(name); }
			}
			ImGui::EndCombo();
		}
	}
	ImGui::SeparatorText("Play mode");
	ImGui::Checkbox("잠긴 곳 피드백", &lockedFeedback);
	ImGui::Checkbox("목표 문구 표시", &scenarioShowObjective);
	ImGui::Checkbox("힌트", &scenarioHints);
	if(levelScenario){ImGui::TextWrapped("Walking uses alternating foot presses, not WASD. Mouse only turns the view. The first shot lasts 9 seconds.");ImGui::TextWrapped("First exit: the already-open curtain in the right-hand wall of storage, near the back corner. Tap S / period in co-op, or S / D in single player.");}
	const bool wasSolo = soloControls;
	if (ImGui::RadioButton("Single player (S / D)", soloControls)) { soloControls = true; }
	if (ImGui::RadioButton("Co-op (S / period)", !soloControls)) { soloControls = false; }
	if (ImGui::RadioButton("Online co-op (2 PCs, LAN / hotspot)", false)) { onlineMode = true; paused = true; }
	if (wasSolo != soloControls)
	{
		freeMove = false;
		pending = {};
	}
	if (ImGui::Button(inspect || gameTime == 0.0f ? "Begin escape" : "Continue", ImVec2(-1.0f, 36.0f)))
	{
		if (inspect) { ResetRun(); }
		grayboxReview=false;
		inspect = paused = false;
		SetCaptured(true);
	}
	if (gameTime > 0.0f && ImGui::Button("Restart from entrance", ImVec2(-1.0f, 28.0f))) { ResetRun(); inspect = paused = false; SetCaptured(true); }
	if (ImGui::CollapsingHeader("Controls guide"))
	{
		ImGui::TextWrapped(soloControls ? "Alternate S and D. Right click to interact; hold to hide or hang." :
			"P1: S for the left foot, T to interact. P2: period for the right foot, mouse to look. Hold T to hide or hang.");
		ImGui::TextWrapped(levelScenario?"ROUTE: storage curtain > reception pamphlet > toilets > exhibit cabinets > staff card > basement stairs. Turn the mouse toward the route and alternate the two foot keys.":"GRAYBOX WALKTHROUGH: arrival > exhibition loop > key gallery > locked gate > upper gallery. Slow steps stay quiet; tables and the low passage offer escape routes.");
		ImGui::TextWrapped("Listen for footsteps and low growls to locate the creature. Turn the view to judge its direction.");
		ImGui::TextWrapped("Use the noise ring, threat cue, lights and rear CCTV to read danger. Space makes a loud distraction.");
	}
	if (ImGui::CollapsingHeader("Settings / Quit"))
	{
		ImGui::SliderFloat("Mouse sensitivity", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
		ImGui::TextDisabled("Use the editor Stop button to return to editing.");
	}
	if (!ImGui::CollapsingHeader("Developer tools")) {  return; }
	if (ImGui::Button("Layout overview (for review)", ImVec2(-1.0f, 28.0f)))
	{
		grayboxReview = true;
		paused = true;
		inspect = false;
		SetCaptured(false);
	}
	if (progress.stage != EscapeStage::Cleared && ImGui::Button("Preview jumpscare", ImVec2(-1.0f, 28.0f))) { previewCaughtRequested = true; }
	if (!inspect && ImGui::Button("Model preview", ImVec2(-1.0f, 28.0f)))
	{
		inspect = paused = true;
		SetCaptured(false);
		orbit->Reset(brain->GetPosition() + Vector3{ 0.0f, 155.0f, 0.0f }, brain->GetYaw() + 180.0f, config);
		animator->Play(monsterModel->animations[inspectClip]->GetName());
	}
	ImGui::SeparatorText("Input and camera");
	if (ImGui::Checkbox("Free movement (WASD / Shift)", &freeMove)) { player->SetMode(PlayerMode::Moving); occupiedTable = -1; }
	ImGui::SliderFloat("Sensitivity", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
	ImGui::SliderFloat("Camera follow", &config.cameraFollow, 5.0f, 30.0f, "%.0f");
	ImGui::SliderFloat("Look response", &config.cameraLookResponse, 12.0f, 70.0f, "%.0f");
	ImGui::SliderFloat("Model facing", &visualYawOffset, -180.0f, 180.0f, "%.0f");
	ImGui::SeparatorText("Test options");
	ImGui::Checkbox("AI enabled", &aiEnabled);
	ImGui::Checkbox("Ignore capture (debug)", &godMode);
	ImGui::Checkbox("Diagnostics", &showDebug);
	ImGui::Checkbox("Preview CCTV (debug)", &previewRear);
	ImGui::SliderFloat("CCTV saturation", &config.rearSaturation, 0.0f, 1.0f, "%.2f");
	ImGui::Checkbox("Proximity lamps", &lightsEnabled);
	if (stitchCharacter.IsCustom()) { ImGui::TextUnformatted("Stitch uses the authored character model."); }
	else { ImGui::Checkbox("Voxel Stitches / imported Scissorman", &useVoxelStitch); }
	if(ImGui::TreeNode("Feature test positions"))
	{
		if(ImGui::Button("Ladder bottom")) {TeleportForTest({1700.0f,0.0f,400.0f});}
		if(ImGui::Button("Ladder top")) {TeleportForTest({1700.0f,640.0f,550.0f});}
		if(ImGui::Button("Crawl entrance")) {TeleportForTest({-650.0f,0.0f,1100.0f});}
		if(ImGui::Button("Crawl far entrance")) {TeleportForTest({250.0f,0.0f,1100.0f});}
		if(ImGui::Button("Hanging bar")) {TeleportForTest({250.0f,0.0f,-1250.0f});}
		if(ImGui::Button("Stair approach")) {TeleportForTest({1500.0f,0.0f,-1100.0f});}
		if(ImGui::Button("Upper room")) {TeleportForTest({1500.0f,640.0f,700.0f});}
		ImGui::TreePop();
	}
	if (ImGui::Button("Drop physics props again")) { dropPropsRequested = true; }
	if (ImGui::Button("Reset test room")) { resetRequested = true; }
	ImGui::Separator();
	ImGui::TextWrapped("Movement and stairs use the game ground adapter. Audio playback is deferred. Layout and checkpoint events are prototype test placements.");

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

void BabyDollApplication::DrawDiagnosticsContents()
{
		ImGui::Text("PlayerMove  %.1f cm/s | momentum %.2f", player->GetSpeed(), player->GetMomentum());
		ImGui::Text("Heart  %.2f BPM | radius %.0f cm", heart->GetBPM(), heart->GetSoundRadius());
		ImGui::Text("Hearing  foot %.0f | final %.0f cm", footRadius, soundRadius);
		ImGui::Text("StitchBrain  %s | %.2f s", PrototypeMath::StateName(brain->GetState()), brain->GetStateTime());
		ImGui::Text("Action %d | path nodes %zu", static_cast<int>(brain->GetAction()), brain->GetPath().size());
		if (playerAnimator) { ImGui::Text("Player clip: %s", std::string(playerAnimator->GetClipName()).c_str()); }
		if (stitchCharacter.IsCustom()) { ImGui::Text("Stitch clip: %s", std::string(animator->GetClipName()).c_str()); }
		ImGui::Text("OrbitCamera  FOV %.1f", orbit->GetFov());
		ImGui::Text("RearView  %s | hold %.2f", rearView->IsVisible() ? "active" : "off", rearView->GetRemaining());
		int darkCount = 0;
		for (ProximityLightComponent* lamp : lamps) { if (lamp->IsDark()) { ++darkCount; } }
		ImGui::Text("Lamps  %d/%zu dark | physics props %zu", darkCount, lamps.size(), physicsProps.GetCount());
		ImGui::Text("Jolt  %s", physicsHealthy ? "ready" : "FAILED - paused");
		ImGui::Text("Table A %d / %s", tables[0]->GetRemainingUses(), tables[0]->IsBroken() ? "broken" : "intact");
		ImGui::Text("Table B %d / %s", tables[1]->GetRemainingUses(), tables[1]->IsBroken() ? "broken" : "intact");
		ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
}

void BabyDollApplication::DrawSoundDebug()
{
	// Tab (Diagnostics): v5 4.5 / 8.2 sound values. The ring radius on the floor
	// is exactly the larger of the two continuous radii the creature hears.
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float speed = traversal->IsActive() ? traversal->GetSpeed() : player->GetSpeed();
	const float heartRadius = heart->GetSoundRadius();
	char lines[8][96];
	std::snprintf(lines[0], sizeof(lines[0]), "speed %.0f cm/s (max %.0f, run %.0f, sprint %.0f)", speed, config.maxSpeed, config.walkToRunSpeed, config.runToSprintSpeed);
	std::snprintf(lines[1], sizeof(lines[1]), "heart %.1f BPM (audible %.0f, max %.0f)", heart->GetBPM(), config.heartAudible, config.heartMaximum);
	std::snprintf(lines[2], sizeof(lines[2]), "foot radius  %.0f cm (%.0f-%.0f)", footRadius, config.footRadiusMinimum, config.footRadiusMaximum);
	std::snprintf(lines[3], sizeof(lines[3]), "heart radius %.0f cm (%.0f-%.0f)", heartRadius, config.heartRadiusMinimum, config.heartRadiusMaximum);
	std::snprintf(lines[4], sizeof(lines[4]), "ring radius  %.0f cm = max(foot, heart)", soundRadius);
	std::snprintf(lines[5], sizeof(lines[5]), "mistake %.0f cm (event, not the ring)", config.wrongSoundRadius);
	std::snprintf(lines[6], sizeof(lines[6]), "stitch %s  %.1f m", PrototypeMath::StateName(brain->GetState()), PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) / 100.0f);
	std::snprintf(lines[7], sizeof(lines[7]), "anim %s", playerAnimator ? std::string(playerAnimator->GetClipName()).c_str() : "-");
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	const ImVec2 at{ viewport->WorkPos.x + 16, viewport->WorkPos.y + viewport->WorkSize.y * .35f };
	draw->AddRectFilled({ at.x - 6, at.y - 6 }, { at.x + 360, at.y + 8 * 17 + 4 }, IM_COL32(0, 0, 0, 170), 6);
	for (int i = 0; i < 8; ++i) { draw->AddText({ at.x, at.y + i * 17.0f }, i == 4 ? IM_COL32(120, 230, 240, 255) : IM_COL32(230, 230, 230, 255), lines[i]); }
}

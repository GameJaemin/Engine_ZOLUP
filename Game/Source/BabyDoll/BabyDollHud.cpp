#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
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

namespace
{
	constexpr ImU32 Pink = IM_COL32(247, 139, 174, 255);
	constexpr ImU32 Cyan = IM_COL32(105, 219, 224, 255);
	constexpr ImU32 Muted = IM_COL32(157, 167, 185, 255);
	constexpr float FootCueHalfWidth = 25.0f;
	constexpr ImGuiWindowFlags OverlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

	void DrawFootCue(ImDrawList& draw, const ImVec2& center, bool left, bool next, const char* key)
	{
		const ImU32 accent = left ? Cyan : Pink; // v5 3.1: left foot P1 blue, right foot P2 pink
		const ImU32 mark = next ? accent : IM_COL32(146, 153, 165, 155);
		const ImVec2 minimum(center.x - FootCueHalfWidth, center.y - 34.0f);
		const ImVec2 maximum(center.x + FootCueHalfWidth, center.y + 34.0f);
		draw.AddRectFilled(minimum, maximum, IM_COL32(13, 16, 22, next ? 230 : 158), 10.0f);
		draw.AddRect(minimum, maximum, next ? accent : IM_COL32(130, 138, 151, 85), 10.0f, 0, next ? 2.0f : 1.0f);

		const float side = left ? 1.0f : -1.0f;
		draw.AddEllipseFilled(ImVec2(center.x - side * 2.0f, center.y - 9.0f), ImVec2(8.0f, 12.0f), mark, side * 0.18f);
		draw.AddEllipseFilled(ImVec2(center.x + side * 1.0f, center.y + 2.0f), ImVec2(5.0f, 7.0f), mark);
		draw.AddCircleFilled(ImVec2(center.x + side * 6.0f, center.y - 23.0f), 3.7f, mark);
		draw.AddCircleFilled(ImVec2(center.x - side * 1.0f, center.y - 25.0f), 2.9f, mark);
		draw.AddCircleFilled(ImVec2(center.x - side * 7.0f, center.y - 23.0f), 2.4f, mark);
		draw.AddCircleFilled(ImVec2(center.x - side * 11.0f, center.y - 19.0f), 1.9f, mark);

		const float fontSize = ImGui::GetFontSize() * 1.3f;
		ImFont* font = ImGui::GetFont();
		const float width = font->CalcTextSizeA(fontSize, 100.0f, 0.0f, key).x;
		draw.AddText(font, fontSize, ImVec2(center.x - width * 0.5f, center.y + 13.0f), mark, key);
	}
}

const ImGuiViewport* BabyDollApplication::HudViewport() const
{
	if (nativeUiRect[2] <= 0) { return ImGui::GetMainViewport(); }
	static ImGuiViewport viewport;
	viewport = *ImGui::GetMainViewport();
	viewport.Pos = viewport.WorkPos = {nativeUiRect[0], nativeUiRect[1]};
	viewport.Size = viewport.WorkSize = {nativeUiRect[2], nativeUiRect[3]};
	return &viewport;
}

void BabyDollApplication::DrawHud()
{
	const ImGuiViewport* viewport = HudViewport();
	const ImVec2 origin = viewport->WorkPos;
	const ImVec2 size = viewport->WorkSize;
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	DrawMistakeEdges();
	if (player->GetMode() == PlayerMode::Caught && !inspect)
	{
		const ImVec2 end(origin.x + size.x, origin.y + size.y);
		const int edgeAlpha = static_cast<int>(95.0f * (1.0f - CaughtCameraComponent::GetFade(caughtTime, config)));
		draw->AddRect(origin, end, IM_COL32(70, 0, 4, edgeAlpha), 0.0f, 0, 30.0f);
		draw->AddRectFilled(origin, end, IM_COL32(0, 0, 0, static_cast<int>(255.0f * CaughtCameraComponent::GetFade(caughtTime, config))));
		if (paused)
		{
			const char* message = "PAUSED - Esc to resume";
			const ImVec2 textSize = ImGui::CalcTextSize(message);
			draw->AddText(ImVec2(origin.x + (size.x - textSize.x) * 0.5f, origin.y + size.y - 50.0f), IM_COL32(235, 235, 235, 255), message);
		}
		return;
	}
	draw->AddText(ImVec2(origin.x + 28.0f, origin.y + 22.0f), Pink, "B A B Y D O L L");
	const bool independent = contentScene && contentScene->document.independent;
	constexpr const char* mapName = "Map_Prototype";
	draw->AddText(ImVec2(origin.x + 28.0f, origin.y + 43.0f), Muted,
		independent ? mapName : grayboxReview ? "LAYOUT REVIEW / 200cm GRID / SIMULATION PAUSED" : v4 ? (config.FloorAt(player->GetPosition().y) ? "1F / EXHIBITION" : "B1F / BASEMENT") : GrayboxLayout::Zone(player->GetPosition()));
	if(grayboxReview) {return;}
	if (!inspect && showDebug && !v4)
	{
		draw->AddText(ImVec2(origin.x + 28.0f, origin.y + 68.0f), Cyan, independent ? "Reach the marked chapter exit" : progress.Objective());
		const Vector3 goal = independent ? exitGoalTransform.position : !progress.HasKey() ? layout.keyPosition : progress.IsDoorOpen() ? EscapeLayout::ElevatorPosition : layout.doorPosition;
		const Vector3 delta = goal - player->GetPosition();
		const float angle = std::remainder(std::atan2(delta.x, delta.z) * 57.2957795f - orbit->GetYaw(), 360.0f);
		char guide[160];
		std::snprintf(guide, sizeof(guide), "%s  |  %.1f m  |  %s", independent ? "CHAPTER EXIT" : !progress.HasKey() ? "BRASS KEY" : progress.IsDoorOpen() ? "ELEVATOR" : "EXIT GATE", PrototypeMath::Length(delta) / 100.0f,
			std::abs(angle) < 20.0f ? "AHEAD" : std::abs(angle) > 150.0f ? "BEHIND" : angle > 0.0f ? "RIGHT" : "LEFT");
		draw->AddText(ImVec2(origin.x + 28.0f, origin.y + 88.0f), Muted, guide);
		if (soundPulseTime > 0.0f) { draw->AddText(ImVec2(origin.x + 28.0f, origin.y + 113.0f), Pink, "LOUD NOISE - the creature may have heard you"); }
	}
	if ((size.x < 900 || size.y < 500))
	{
		char status[160];
		const char* modeName = player->GetMode() == PlayerMode::Hidden || traversal->IsHidden() ? "HIDDEN" : player->GetMode() == PlayerMode::Ladder ? "CLIMBING" : player->GetMode() == PlayerMode::Fallen ? "STUMBLED" : "EXPOSED";
		std::snprintf(status, sizeof(status), "%.0f BPM | %s", heart->GetBPM(), modeName);
		draw->AddText({origin.x + 12, origin.y + 64}, Pink, status);
		if (v4)
		{
			for (int x = 1; x < 100; ++x)
			{
				const auto sample = [&](int index) { const float t = std::fmod(gameTime * heart->GetBPM() / 60 - index / 100.0f + 10, 1.0f); return -12 * std::exp(-std::pow((t - .42f) / .025f, 2.0f)) + 6 * std::exp(-std::pow((t - .48f) / .035f, 2.0f)); };
				draw->AddLine({origin.x + 11 + x, origin.y + 92 + sample(x - 1)}, {origin.x + 12 + x, origin.y + 92 + sample(x)}, IM_COL32(240, 55, 70, 255), 1.3f);
			}
		}
		const int last = traversal->IsActive() ? traversal->GetLastFoot() : player->GetLastFoot();
		const char* next = last == 0 ? (soloControls ? "D" : ".") : "S";
		std::snprintf(status, sizeof(status), "Next foot: %s | %s use | Esc menu", next, soloControls ? "Right click" : "T");
		draw->AddText({origin.x + 12, origin.y + size.y - 22}, Muted, status);
		if (player->GetMode() == PlayerMode::Hanging)
		{
			std::snprintf(status, sizeof(status), "Grip %.1f s", traversal->GetStamina());
			draw->AddText({origin.x + 12, origin.y + 84}, Cyan, status);
		}
		if (showDebug)
		{
			std::snprintf(status, sizeof(status), "%s | %.1f m", PrototypeMath::StateName(brain->GetState()), PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) / 100);
			draw->AddText({origin.x + 12, origin.y + 104}, Cyan, status);
		}
	}
	else
	{
	if(showDebug||inspect)
	{
	ImGui::SetNextWindowPos(ImVec2(origin.x + size.x - 28.0f, origin.y + 22.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
	ImGui::SetNextWindowBgAlpha(0.82f);
	ImGui::Begin("AI status", nullptr, OverlayFlags);
	const ImVec4 stateColor = brain->GetState() == StitchState::Chase ? ImVec4(1.0f, 0.35f, 0.38f, 1.0f) : brain->GetState() == StitchState::Suspicious ? ImVec4(1.0f, 0.75f, 0.35f, 1.0f) : ImVec4(0.45f, 0.85f, 0.75f, 1.0f);
	ImGui::TextColored(stateColor, "%s", inspect ? "MODEL PREVIEW" : PrototypeMath::StateName(brain->GetState()));
	ImGui::TextDisabled("%s", animator->GetClipName().data());
	if (!inspect) { ImGui::Text("Distance  %.1f m", PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) / 100.0f); }
	ImGui::End();
	}
	if (inspect) { return; }
	ImGui::SetNextWindowPos(ImVec2(origin.x + 28.0f, origin.y + size.y - 28.0f), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.88f);
	ImGui::Begin("Vitals", nullptr, OverlayFlags);
	ImGui::TextColored(ImVec4(0.97f, 0.45f, 0.55f, 1.0f), "%.0f BPM", heart->GetBPM());
	const ImVec2 graph = ImGui::GetCursorScreenPos();
	ImDrawList* windowDraw = ImGui::GetWindowDrawList();
	for (int index = 1; index < 150; ++index)
	{
		const std::function<float(int)> value = [&](int point)
		{
			const float phase = std::fmod(gameTime * heart->GetBPM() / 60.0f - static_cast<float>(point) / 150.0f + 10.0f, 1.0f);
			return -20.0f * std::exp(-std::pow((phase - 0.42f) / 0.025f, 2.0f)) + 9.0f * std::exp(-std::pow((phase - 0.48f) / 0.035f, 2.0f));
		};
		windowDraw->AddLine(ImVec2(graph.x + index - 1.0f, graph.y + 24.0f + value(index - 1)), ImVec2(graph.x + index, graph.y + 24.0f + value(index)), Pink, 1.5f);
	}
	ImGui::Dummy(ImVec2(150.0f, 46.0f));
	ImGui::TextDisabled("%s", player->GetMode() == PlayerMode::Hidden || traversal->IsHidden() ? "HIDDEN" : player->GetMode() == PlayerMode::Ladder ? "CLIMBING" : player->GetMode() == PlayerMode::Fallen ? "STUMBLED" : player->GetMode() == PlayerMode::Caught ? "CAUGHT" : "EXPOSED");
	ImGui::End();
	const PlayerMode mode = player->GetMode();
	const bool traversalSteps = mode == PlayerMode::Ladder || mode == PlayerMode::Crawling;
	const bool showFootCues = captured && !paused && progress.stage != EscapeStage::Cleared
		&& (traversalSteps || (mode == PlayerMode::Moving && !freeMove));
	const int lastFoot = traversalSteps ? traversal->GetLastFoot() : player->GetLastFoot();
	const float centerX = origin.x + size.x * 0.5f;
	const float bottom = origin.y + size.y - 28.0f;
	ImGui::SetNextWindowPos(ImVec2(centerX, bottom), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowBgAlpha(0.8f);
	ImGui::Begin("Controls", nullptr, OverlayFlags | ImGuiWindowFlags_NoInputs);
	if (player->IsStumbling()) { ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.55f, 1.0f), "Stumble - alternate feet"); }
	else if (freeMove && !traversalSteps) { ImGui::TextUnformatted("W A S D   Move    Shift   Run"); }
	ImGui::TextDisabled(soloControls ? "Mouse  Look    Right click  Use / Hide / Leave" : "Mouse  Look    T  Use / Hide / Leave");
	ImGui::TextDisabled("Esc  Pause    Tab  Diagnostics");
	if (showFootCues)
	{
		const ImVec2 panelPosition = ImGui::GetWindowPos();
		const ImVec2 panelSize = ImGui::GetWindowSize();
		const float cueY = panelPosition.y + panelSize.y * 0.5f;
		constexpr float EdgeToCueCenter = 8.0f + FootCueHalfWidth;
		DrawFootCue(*draw, ImVec2(panelPosition.x - EdgeToCueCenter, cueY), true, lastFoot != 0, "S");
		DrawFootCue(*draw, ImVec2(panelPosition.x + panelSize.x + EdgeToCueCenter, cueY), false, lastFoot != 1, soloControls ? "D" : ".");
	}
	ImGui::End();
	if(player->GetMode()==PlayerMode::Hanging)
	{
		ImGui::SetNextWindowPos(ImVec2(origin.x+size.x*0.5f,origin.y+size.y-150.0f),ImGuiCond_Always,ImVec2(0.5f,1.0f));
		ImGui::Begin("Grip",nullptr,OverlayFlags);
		ImGui::ProgressBar(traversal->GetStamina()/config.hangDuration,ImVec2(180.0f,14.0f),"Grip"); ImGui::End();
	}
	}
	if (captured)
	{
		const ImVec2 center(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
		const auto crosshairTarget = SelectInteraction();
		if (v4 && crosshairTarget.kind != InteractionKind::None) { draw->AddCircle(center, 6, Cyan, 12, 1.5f); }
		else { draw->AddCircleFilled(center, 2.0f, IM_COL32(235, 240, 245, 180)); }
		const auto selected = crosshairTarget;
		const int target = selected.kind == InteractionKind::Table ? selected.index : -1;
		const int objective = selected.kind == InteractionKind::Gate ? selected.index : selected.kind == InteractionKind::BrassKey ? 1 : 0;
		const int contentTarget = selected.kind == InteractionKind::Authored ? selected.index : -1;
		const int link = selected.kind == InteractionKind::Traversal ? selected.index : -1;
		if(traversal->IsActive()||link>=0)
		{
			const auto* active=traversal->GetLink();
			const auto kind=active?active->kind:traversal->links[link].kind;
			const char* action=kind==TraversalKind::Bar?(active?"Release to drop":"Hold to hang"):kind==TraversalKind::Ladder?"Ladder - alternate feet":active?"Crawl to the exit":"Enter crawl passage";
			const char* keys=kind==TraversalKind::Crawl&&active?(soloControls?"S / D":"S / ."):(soloControls?"Right click":"T");
			char prompt[160]; std::snprintf(prompt,sizeof(prompt),"[ %s ]  %s",keys,action);
			draw->AddText(ImVec2(center.x-120.0f,(std::min)(center.y + 55.0f, origin.y + size.y - 48.0f)),Cyan,prompt);
		}
		if (v4 && selected.kind == InteractionKind::None && inventory->Get(1) > 0)
		{
			draw->AddText({center.x - 80, center.y + 34}, Cyan, soloControls ? "[ Right click ] Put down" : "[ T ] Put down");
		}
		if(contentTarget>=0)
		{
			const auto& binding = contentScene->gameplay[contentTarget];
			const bool locked = binding.door && binding.door->state.locked && !inventory->Contains(binding.door->keyID);
			const char* action = locked ? "Locked: " : binding.item.behavior == ContentBehavior::EvacuationMap ? "Read " :
				binding.item.behavior == ContentBehavior::Key || binding.item.behavior == ContentBehavior::Lure ? "Take " : "Use ";
			const std::string prompt = std::string("[ ") + (soloControls ? "Right click" : "T") + " ] " + action + binding.item.name;
			draw->AddText(ImVec2(center.x - 120, (std::min)(center.y + 80.0f, origin.y + size.y - 48.0f)), locked ? Muted : Cyan, prompt.c_str());
		}
		if (target >= 0 || objective || player->GetMode() == PlayerMode::Hidden)
		{
			const bool locked = objective == 3 && !inventory->Contains(exitDoor->keyID);
			const char* action = player->GetMode() == PlayerMode::Hidden ? "Release to exit (hold a move key to pick the side)" : objective == 1 ? "Take brass key" : locked ? "Locked gate" : objective == 4 ? "Close gate" : objective ? "Open gate" : "Hold to hide";
			char prompt[128];
			std::snprintf(prompt, sizeof(prompt), "[ %s ]  %s", soloControls ? "Right click" : "T", action);
			const char* text = prompt;
			const ImVec2 textSize = ImGui::CalcTextSize(text);
			draw->AddText(ImVec2(center.x - textSize.x * 0.5f, center.y + 34.0f), locked ? Muted : Cyan, text);
		}
		if (selected.kind == InteractionKind::SilverKey)
		{
			draw->AddText({center.x - 90, center.y + 34}, Cyan, soloControls ? "[ Right click ] Take silver key" : "[ T ] Take silver key");
		}
		if (selected.kind == InteractionKind::None && player->GetMode() == PlayerMode::Moving && contentScene
			&& std::any_of(contentScene->gameplay.begin(), contentScene->gameplay.end(), [&](const auto& binding)
				{ return binding.item.behavior == ContentBehavior::Lure && binding.acquired && inventory->Holds(binding.item.keyID); }))
		{
			draw->AddText({center.x - 85, center.y + 34}, Cyan, soloControls ? "[ Right click ] Release lure" : "[ T ] Release lure");
		}
		DrawHidingExits();
	}
	if (toastTime > 0.0f)
	{
		const ImVec2 textSize = ImGui::CalcTextSize(toast.c_str());
		draw->AddText(ImVec2(origin.x + (size.x - textSize.x) * 0.5f, origin.y + 145.0f), Cyan, toast.c_str());
	}
}

void BabyDollApplication::DrawHidingExits()
{
	const auto* viewport=HudViewport();
	const ImVec2 origin=viewport->WorkPos,size=viewport->WorkSize;
	auto* draw=ImGui::GetForegroundDrawList();
		if (player->GetMode() == PlayerMode::Hidden && occupiedTable >= 0)
		{
			CameraViewInfo view;
			Matrix4x4 projection;
			if (camera->GetCameraViewInfo(view) && size.y > 0 && view.CalculateProjectionMatrix(size.x / size.y, projection))
			{
				const auto matrix = view.CalculateViewMatrix() * projection;
				const auto project = [&](const Vector3& p) -> std::optional<ImVec2>
				{
					const float x = p.x * matrix.m[0][0] + p.y * matrix.m[1][0] + p.z * matrix.m[2][0] + matrix.m[3][0];
					const float y = p.x * matrix.m[0][1] + p.y * matrix.m[1][1] + p.z * matrix.m[2][1] + matrix.m[3][1];
					const float w = p.x * matrix.m[0][3] + p.y * matrix.m[1][3] + p.z * matrix.m[2][3] + matrix.m[3][3];
					if (w <= 0.01f) { return std::nullopt; }
					return ImVec2(origin.x + (x / w + 1) * size.x * 0.5f, origin.y + (1 - y / w) * size.y * 0.5f);
				};
				const auto* table = tables[occupiedTable];
				Vector3 chosenExit;
				const bool hasExit=table->FindExit(orbit->GetYaw(),{},space,chosenExit,false,config.playerRadius,config.playerHeight);
				for (const auto& exit : hasExit ? std::vector<Vector3>{chosenExit} : std::vector<Vector3>{})
				{
					const auto a = project(Vector3::Lerp(table->center, exit, 0.73f) + Vector3{0, 3, 0});
					const auto b = project(exit + Vector3{0, 3, 0});
					if (!a || !b) { continue; }
					const float dx = b->x - a->x, dy = b->y - a->y;
					draw->AddLine(*a, *b, Cyan, 2.5f);
					draw->AddTriangleFilled(*b, {b->x - 0.35f * dx - 0.25f * dy, b->y - 0.35f * dy + 0.25f * dx},
						{b->x - 0.35f * dx + 0.25f * dy, b->y - 0.35f * dy - 0.25f * dx}, Cyan);
				}
			}
		}
}

void BabyDollApplication::DrawPanelContents()
{
	if (levelScenario && !inspect && !scenarioDeveloper) { DrawScenarioMenu(); return; }
	if (levelScenario && ImGui::Button("Back to play guide", {-1, 32})) { scenarioDeveloper = false; return; }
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
		ImGui::TextWrapped(contentScene->document.independent ? "You reached the chapter exit." : "You reached the hidden elevator and escaped the exhibition.");
		if (ImGui::Button("Play again", ImVec2(-1.0f, 36.0f))) { ResetRun(); inspect = paused = false; SetCaptured(true); }

		return;
	}
	ImGui::TextWrapped(contentScene->document.independent ? "Follow the marked route to the chapter exit." :
		"One body. Two players. Explore the exhibition and reach the hidden elevator upstairs.");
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
	if (v4) { DrawV4Settings(); }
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
		if(!v4 && ImGui::Button("Ladder bottom")) {TeleportForTest({1700.0f,0.0f,400.0f});}
		if(!v4 && ImGui::Button("Ladder top")) {TeleportForTest({1700.0f,640.0f,550.0f});}
		if(ImGui::Button("Crawl entrance")) {TeleportForTest({-650.0f,0.0f,1100.0f});}
		if(ImGui::Button("Crawl far entrance")) {TeleportForTest({250.0f,0.0f,1100.0f});}
		if(!v4 && ImGui::Button("Hanging bar")) {TeleportForTest({250.0f,0.0f,-1250.0f});}
		if(ImGui::Button("Stair approach")) {TeleportForTest({1500.0f,0.0f,-1100.0f});}
		if(!v4 && ImGui::Button("Upper room")) {TeleportForTest({1500.0f,640.0f,700.0f});}
		ImGui::TreePop();
	}
	if (ImGui::Button("Drop physics props again")) { dropPropsRequested = true; }
	if (ImGui::Button("Reset test room")) { resetRequested = true; }
	ImGui::Separator();
	ImGui::TextWrapped("Movement and stairs use the game ground adapter. Audio playback is deferred. Layout and checkpoint events are prototype test placements.");

}

void BabyDollApplication::OnGui()
{
	if (!world || !player || !brain) { return; }
	if(levelScenario){
		if (nativeUiRect[2] <= 0 && (paused || scenarioEscMenu) && !captured && levelScenario->readID.empty()) {
			// v5 4.11: the game keeps running behind the Esc menu, so its HUD stays visible.
			if (scenarioEscMenu && !paused) { DrawScenario(); DrawHidingExits(); DrawRearView(); }
			const auto *vp=HudViewport();
			if (StartScreenOpen())
			{
				// v5 4.14: menu on the left, the seated doll on the right.
				ImGui::SetNextWindowPos({vp->WorkPos.x + 32.f, vp->GetCenter().y}, ImGuiCond_Always, {0.f,.5f});
				ImGui::SetNextWindowSize({(std::min)(560.f,vp->WorkSize.x*.45f), (std::min)(650.f,vp->WorkSize.y-24)},ImGuiCond_Always);
			}
			else
			{
				ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5f,.5f});
				ImGui::SetNextWindowSize({(std::min)(720.f,vp->WorkSize.x-24), (std::min)(650.f,vp->WorkSize.y-24)},ImGuiCond_Always);
			}
			ImGui::Begin("BABYDOLL###PlayGuide",nullptr,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings);
			DrawScenarioMenu(); ImGui::End(); return;
		}
		DrawScenario();DrawHidingExits();DrawRearView();DrawMistakeEdges();if(showDebug){DrawSoundDebug();}return;
	}
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 12.0f;
	style.FrameRounding = 6.0f;
	style.WindowPadding = ImVec2(16.0f, 14.0f);
	style.ItemSpacing = ImVec2(8.0f, 10.0f);
	style.Colors[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.045f, 0.065f, 0.95f);
	style.Colors[ImGuiCol_Button] = ImVec4(0.18f, 0.34f, 0.38f, 1.0f);
	style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.25f, 0.47f, 0.49f, 1.0f);
	if (evacuationMapOpen)
	{
		const Vector3 playerPosition = player->GetPosition();
		const int floorIndex = config.FloorAt(playerPosition.y);
		const float floor = config.floorHeights[floorIndex];
		const bool upper = v4 ? floor < -1.0f : floor > 1.0f;
		const ImGuiViewport* viewport = HudViewport();
		ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::Begin(upper ? (v4 ? "B1F Evacuation map" : "2F Evacuation map") : "1F Evacuation map", nullptr, OverlayFlags);
		ImGui::Text("%s | %s or Esc to close", paused ? "Paused" : "Live map", soloControls ? "Right click" : "T");
		const ImVec2 start = ImGui::GetCursorScreenPos();
		const ImVec2 dimensions{(std::min)(620.0f, viewport->WorkSize.x - 40), (std::min)(480.0f, viewport->WorkSize.y - 110)};
		const Vector3 low = upper && !v4 ? Vector3{1000, 0, 240} : Vector3{-2200, 0, -1800};
		const Vector3 high = upper && !v4 ? Vector3{2100, 0, 1750} : Vector3{2200, 0, 1800};
		const auto point = [&](const Vector3& p) { return ImVec2(start.x + dimensions.x * (p.x - low.x) / (high.x - low.x),
			start.y + dimensions.y * (high.z - p.z) / (high.z - low.z)); };
		auto* foreground = ImGui::GetWindowDrawList();
		const ImVec2 finish{start.x + dimensions.x, start.y + dimensions.y};
		foreground->PushClipRect(start, finish, true);
		foreground->AddRectFilled(start, finish, IM_COL32(21, 38, 45, 255));
		for (const auto& obstacle : space.obstacles)
		{
			if (!obstacle.enabled || obstacle.groundOnly || obstacle.minimum.y > floor + 120 || obstacle.maximum.y < floor + 20) { continue; }
			const ImVec2 a = point({obstacle.minimum.x, 0, obstacle.maximum.z}), b = point({obstacle.maximum.x, 0, obstacle.minimum.z});
			foreground->AddRectFilled(a, b, IM_COL32(110, 138, 146, 255));
		}
		if (upper) { foreground->AddText(point({1260,0,1450}), Cyan, v4 ? "Basement / elevator" : "Upper gallery"); }
		else
		{
			foreground->AddText(point({-1960,0,1400}), Cyan, "Key gallery");
			foreground->AddText(point({-600,0,550}), Cyan, "Exhibition hall");
			foreground->AddText(point({-500,0,-1150}), Cyan, "Arrival");
			foreground->AddText(point({1000,0,900}), Cyan, "Service access");
		}
		const ImVec2 location = point(playerPosition);
		foreground->AddCircleFilled(location, 6, Pink);
		foreground->PopClipRect();
		ImGui::Dummy(dimensions);
		ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Pink), "You are here");
		ImGui::End();
		return;
	}
	DrawHud();
	DrawOnlineOverlay();
	if (player->GetMode() == PlayerMode::Caught && !inspect) { return; }
	DrawRearView();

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

void BabyDollApplication::DrawMistakeEdges()
{
	// v5 4.8: a same-foot mistake reddens the edge on that player's half only:
	// P1 (S, left foot) the left half, P2 (., right foot) the right half.
	const ImGuiViewport* viewport = HudViewport();
	const ImVec2 origin = viewport->WorkPos, size = viewport->WorkSize;
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	for (int foot = 0; foot < 2; ++foot)
	{
		const int alpha = static_cast<int>(160.0f * footErrorTime[foot] / 0.32f);
		if (alpha <= 0) { continue; }
		const ImU32 red = IM_COL32(190, 18, 37, alpha), clear = IM_COL32(190, 18, 37, 0);
		const float left = origin.x + (foot == 0 ? 0.0f : size.x * 0.5f);
		draw->AddRectFilledMultiColor({left, origin.y}, {left + size.x * 0.5f, origin.y + size.y},
			foot == 0 ? red : clear, foot == 0 ? clear : red, foot == 0 ? clear : red, foot == 0 ? red : clear);
	}
}

void BabyDollApplication::DrawSoundDebug()
{
	// Tab (Diagnostics): v5 4.5 / 8.2 sound values. The ring radius on the floor
	// is exactly the larger of the two continuous radii the creature hears.
	const ImGuiViewport* viewport = HudViewport();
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

void BabyDollApplication::DrawRearView()
{
	// v5 5.3: top-right CCTV panel. Red frame, horizontal scanlines, 'REAR CAM'
	// and a red REC mark top-left, '그것과의 거리 00.0m' bottom-right, 512 x 288
	// (16:9) capture with saturation 0.35 and grain 0.8 (GameRules rear*).
	// Drawn on the foreground list so menus, modal panels and small game panels
	// never hide or clip it.
	if (inspect || !rearView->IsVisible()) { return; }
	SceneCapture2DComponent* capture = rearView->GetCapture();
	const ImGuiViewport* viewport = HudViewport();
	const bool compact = viewport->WorkSize.x < 900 || viewport->WorkSize.y < 500;
	const float width = compact ? (std::min)(220.0f, (std::min)(viewport->WorkSize.x * .32f, (viewport->WorkSize.y - 100) * 16 / 9))
		: (std::min)(384.0f, viewport->WorkSize.x * 0.32f);
	const float height = width * config.rearHeight / config.rearWidth;
	const float margin = compact ? 10.0f : 28.0f;
	const ImVec2 start{ viewport->WorkPos.x + viewport->WorkSize.x - width - margin, viewport->WorkPos.y + (compact ? 32.0f : 118.0f) };
	const ImVec2 end{ start.x + width, start.y + height };
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	const Hakko::DataHub::TexID texture = capture ? capture->GetRenderTarget().FindTextureID() : 0;
	draw->AddRectFilled(start, end, IM_COL32(4, 4, 6, 255));
	if (texture != 0) { draw->AddImage(static_cast<ImTextureID>(texture), start, end); }
	else { draw->AddText({ start.x + width * .5f - 36, start.y + height * .5f - 7 }, IM_COL32(200, 200, 200, 200), "NO SIGNAL"); }
	for (float y = 0.0f; y < height; y += 4.0f) { draw->AddLine({ start.x, start.y + y }, { end.x, start.y + y }, IM_COL32(0, 0, 0, 48), 1.0f); }
	for (unsigned index = 0; index < 320; ++index)
	{
		const unsigned seed = index * 1664525u + static_cast<unsigned>(gameTime * 24.0f) * 1013904223u;
		const float x = static_cast<float>(seed % 4096u) / 4096.0f * width;
		const float y = static_cast<float>((seed * 22695477u + 1u) % 4096u) / 4096.0f * height;
		draw->AddRectFilled({ start.x + x, start.y + y }, { start.x + x + 1.5f, start.y + y + 1.5f }, IM_COL32(230, 230, 230, static_cast<int>(22.0f * config.rearGrain)));
	}
	draw->AddRect({ start.x - 2, start.y - 2 }, { end.x + 2, end.y + 2 }, IM_COL32(191, 38, 51, 255), 3.0f, 0, 2.0f);
	const ImU32 red = IM_COL32(255, 77, 89, 255);
	draw->AddText({ start.x + 8, start.y + 6 }, IM_COL32(235, 235, 235, 230), "REAR CAM");
	if (std::fmod(gameTime, 1.0f) < 0.6f) { draw->AddCircleFilled({ start.x + 82, start.y + 13 }, 4.5f, red); }
	draw->AddText({ start.x + 90, start.y + 6 }, red, "REC");
	char distance[64];
	std::snprintf(distance, sizeof(distance), "그것과의 거리 %04.1fm", PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) / 100.0f);
	const ImVec2 size = ImGui::CalcTextSize(distance);
	draw->AddText({ end.x - size.x - 8, end.y - size.y - 6 }, IM_COL32(235, 235, 235, 235), distance);
}

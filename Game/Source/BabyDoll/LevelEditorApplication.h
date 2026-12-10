#pragma once
#include "EditorApplication.h"
#include "InteractionVolumeVisualizer.h"
#include "LevelEditorPlayComponent.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "GamePlayWindow.h"
#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "PatrolRouteAuthoring.h"
#include "PlayerStartWalk.h"
#include "SoundAuthoring.h"
#include <string>
#include <utility>

// Game-side composition of the stock editor and its original Play toolbar.
class LevelEditorApplication final : public IApplication
{
  public:
	explicit LevelEditorApplication(const BabyDollOnlineLaunch& launch = {}, bool fullscreen = true) : startFullscreen(fullscreen)
	{
		if (launch.host || launch.join) { PrototypeMap::onlineLaunch = launch; }
	}
	bool UsesGui() const noexcept override { return editor.UsesGui(); }
	bool OnInitialize(Engine &engine) override
	{
		LevelEditorPlay::host = &engine;
		PrototypeMap::host = &engine;
		if (!editor.OnInitialize(engine)) { return false; }
		if (!RegisterInteractionVolumeVisualizer(ComponentVisualizerRegistry::Get())) { return false; }
		if (startFullscreen) display.Enter();
		if (!capturePumpTarget.Initialize(L"MapPrototype.CapturePump", 1, 1)) { return false; }
		auto viewport = std::make_unique<PrototypeMapViewport>();
		capturePump = viewport.get();
		capturePump->SetRenderTarget(&capturePumpTarget);
		engine.AddViewport(std::move(viewport));
		return true;
	}
	void OnUpdate(const InputState &input, float dt) override
	{
		// The game asked for the next floor map (1F stairs -> B1F): swap the Play
		// World before anything updates it. Stop still returns to the edited map.
		if (!pendingLevel.empty())
		{
			if (capturePump) { capturePump->ClearCaptures(); }
			continuedRun = editor.ReplacePlayLevel(std::exchange(pendingLevel, {}));
			arrival = continuedRun ? std::exchange(pendingArrival, {}) : std::string{};
		}
		if (LevelEditorPlay::active)
		{
			LevelEditorPlay::active->RouteEditorInput(input);
		}
		if (PlayerStartWalk::active)
		{
			PlayerStartWalk::active->RouteEditorInput(input);
		}
		// Sound range rings exist only while the frame is drawn (see SoundAuthoring).
		SoundAuthoring::HideRings();
		editor.OnUpdate(input, dt);
		// A map with only a Player Start walks in Play without the BabyDoll Game.
		PlayerStartWalk::StartAll();
		TriggerAuthoring::RefreshAll();
		if (!PrototypeMap::active) { HidingAuthoring::RefreshAll(); PatrolRouteAuthoring::RefreshMarkers(); }
		// Toolbar requests may have destroyed the previous Play World.
		if (PrototypeMap::active)
		{
			if (!PrototypeMap::active->IsReady())
			{
				PrototypeMap::active->continueRun = std::exchange(continuedRun, false);
				PrototypeMap::active->arrivalID = std::exchange(arrival, {});
			}
			PrototypeMap::active->PrepareForEditorPlay();
			PrototypeMap::active->RouteInput(input);
		}
	}
	void OnGui() override
	{
		if (startFullscreen && !displayInitialized) { displayInitialized = display.Enter(); }
		if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) { display.Toggle(); startFullscreen=false; displayInitialized=true; }
		SoundAuthoring::HideRings();
		editor.OnGui();
		TriggerAuthoring::DrawPanel();
		HidingAuthoring::DrawPanel();
		if (PrototypeMap::active)
		{
			PrototypeMap::active->Advance();
			if (auto request = PrototypeMap::active->TakeRequestedLevel(); !request.level.empty())
			{
				pendingLevel = std::move(request.level);
				pendingArrival = std::move(request.arrival);
			}
			PrototypeMap::active->DrawPanel();
			if(capturePump)capturePump->PreparePresentation();
		}
		if (PlayerStartWalk::active)
		{
			PlayerStartWalk::active->DrawPanel();
		}
		if (LevelEditorPlay::active)
		{
			LevelEditorPlay::active->DrawPanel();
		}
		else
		{
			for (auto *level : LevelEditorPlay::loaded)
			{
				if (level->GetHtmlYToNegativeZ() && !level->HasBegunPlay())
				{
					level->DrawEditorTopPreview();
					break;
				}
			}
		}
		// After the editor UI (undo and saves run before this): icons and this frame's rings.
		if (!PrototypeMap::active) { SoundAuthoring::RefreshAll(); }
	}
	void OnCloseRequested(Engine &engine) override { editor.OnCloseRequested(engine); }
	void OnShutdown() noexcept override
	{
		SoundAuthoring::HideRings();
		display.Restore();
		if (capturePump) { capturePump->ClearCaptures(); capturePump->SetRenderTarget(nullptr); }
		editor.OnShutdown();
		capturePumpTarget.Shutdown();
		capturePump = nullptr;
		LevelEditorPlay::host = nullptr;
		PrototypeMap::host = nullptr;
		PrototypeMap::onlineLaunch.reset();
	}

  private:
	GamePlayWindow display;
	bool startFullscreen=true, displayInitialized=false;
	EditorApplication editor;
	TextureRenderTarget2D capturePumpTarget;
	PrototypeMapViewport* capturePump = nullptr;
	std::string pendingLevel; // next map asked by the game in Play (level step)
	std::string pendingArrival, arrival; // designID to arrive at in that map
	bool continuedRun = false; // the Play World was loaded by a floor change
};

#pragma once
#include "EditorApplication.h"
#include "InteractionVolumeVisualizer.h"
#include "PrototypeMapComponent.h"
#include "TriggerAuthoring.h"
#include "HidingAuthoring.h"
#include "PatrolRouteAuthoring.h"
#include "SoundAuthoring.h"
#include <string>
#include <utility>

// Stock editor plus BabyDoll's authoring tools at the frame points they need
// (temporary; see GameEngineBoundaryDecisions).
class LevelEditorApplication final : public IApplication
{
  public:
	explicit LevelEditorApplication(const BabyDollOnlineLaunch& launch = {})
	{
		if (launch.host || launch.join) { PrototypeMap::onlineLaunch = launch; }
	}
	bool UsesGui() const noexcept override { return editor.UsesGui(); }
	bool OnInitialize(Engine &engine) override
	{
		if (!editor.OnInitialize(engine)) { return false; }
		return RegisterInteractionVolumeVisualizer(ComponentVisualizerRegistry::Get());
	}
	void OnUpdate(const InputState &input, float dt) override
	{
		// Sound range rings exist only while the frame is drawn (see SoundAuthoring).
		SoundAuthoring::HideRings();
		editor.OnUpdate(input, dt);
		TriggerAuthoring::RefreshAll();
		if (editor.GetPlayState() == EditorPlayState::Editing) { HidingAuthoring::RefreshAll(); PatrolRouteAuthoring::RefreshMarkers(); }
	}
	void OnGui() override
	{
		SoundAuthoring::HideRings();
		editor.OnGui();
		// Authoring panels and this frame's sound rings only while editing; the engine
		// draws the Play runner's developer tools (World::SubscribeGui).
		if (editor.GetPlayState() == EditorPlayState::Editing)
		{
			TriggerAuthoring::DrawPanel();
			HidingAuthoring::DrawPanel();
			// After the editor UI (undo and saves run before this): icons and this frame's rings.
			SoundAuthoring::RefreshAll();
		}
	}
	void OnCloseRequested(Engine &engine) override { editor.OnCloseRequested(engine); }
	void OnShutdown() noexcept override
	{
		SoundAuthoring::HideRings();
		editor.OnShutdown();
		PrototypeMap::onlineLaunch.reset();
	}

  private:
	EditorApplication editor;
};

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
		editor.OnUpdate(input, dt);
		if (editor.GetPlayState() == EditorPlayState::Editing) { HidingAuthoring::RefreshAll(); PatrolRouteAuthoring::RefreshMarkers(); }
	}
	void OnGui() override
	{
		editor.OnGui();
		// Authoring panels and missing sound icons only while editing; the engine
		// draws the Play runner's developer tools (World::SubscribeGui).
		if (editor.GetPlayState() == EditorPlayState::Editing)
		{
			TriggerAuthoring::DrawPanel();
			HidingAuthoring::DrawPanel();
			// After the editor UI (undo and saves run before this).
			SoundAuthoring::AddMissingIcons();
		}
	}
	void OnCloseRequested(Engine &engine) override { editor.OnCloseRequested(engine); }
	void OnShutdown() noexcept override
	{
		editor.OnShutdown();
		PrototypeMap::onlineLaunch.reset();
	}

  private:
	EditorApplication editor;
};

#pragma once

#include "Component/ComponentTypeRegistry.h"
#include "Component/SceneCapture2DComponent.h"
#include "ContentSceneState.h"
#include "BabyDollOnline.h"
#include "Input/InputState.h"
#include <memory>

class BabyDollApplication;
class Engine;
class PrototypeMapComponent;

namespace PrototypeMap
{
inline Engine *host = nullptr;
inline PrototypeMapComponent *active = nullptr;
inline std::optional<BabyDollOnlineLaunch> onlineLaunch;
} // namespace PrototypeMap

// Normal, serialized editor component. TransformComponent owns the placement pose.
class PrototypePlacementComponent final : public Component
{
  public:
	ContentItem item;
};

// Authoring fill light lives in the saved map; only its Play clone is disabled.
class PrototypeEditorPreviewComponent final : public Component
{
public:
	bool disableInPlay = true;
	void BeginPlay() override;
};

// The stock editor owns the Play World and its lifetime. This game component owns
// only the shared BabyDoll simulation and a standard SceneCapture2D output.
class PrototypeMapComponent final : public SceneCapture2DComponent
{
  public:
	PrototypeMapComponent();
	~PrototypeMapComponent() override;
	void BeginPlay() override;
	void EndPlay() override;
	void Tick(float dt) override;
	void Prepare();
	void Advance();
	void RouteInput(const InputState &input);
	void DrawPanel();
	int assistMode = 0;
	float assistDeathCount = 5, assistIgnoreCount = 10, assistWrongSoundScale = .25f;
	bool mapViewPause = true;
	bool fullscreenPlay = true; // View preference, never serialized into the level.
	bool resetPlayLayout = true;
	int GetRulesVersion() const { return rulesVersion; }
	void SetRulesVersion(int value) { rulesVersion = value; }
	bool GetSoloControls() const { return soloControls; }
	void SetSoloControls(bool value) { soloControls = value; }
	bool IsReady() const { return ready; }
	BabyDollApplication *GetSession() { return session.get(); }

  private:
	std::unique_ptr<BabyDollApplication> session;
	InputState input;
	int rulesVersion = 4;
	bool soloControls = false;
	bool ready = false, attempted = false, focused = false;
	bool showControls = true, wasCaptured = false;
	bool networkEditorSuspended = false;
	int lastTickFrame = -1;
	float pendingDelta = 0;
};

bool RegisterPrototypeMapComponents(ComponentTypeRegistry &registry);

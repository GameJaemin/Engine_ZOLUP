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
class World;
std::optional<float> FindMapRule(const World& world,std::string_view key);

namespace PrototypeMap
{
inline Engine *host = nullptr;
inline PrototypeMapComponent *active = nullptr;
inline std::optional<BabyDollOnlineLaunch> onlineLaunch;
} // namespace PrototypeMap

// Normal, serialized editor component. TransformComponent owns the placement pose.
class PrototypePlacementComponent : public Component
{
  public:
	ContentItem item;
	bool useStructuredSteps = false;
	std::string identityOwner;
	ObjectID ownerRoomObject,monitoredShutterObject;
	// Door: the key (a Pickup) that opens it. Play gives the pair a key number
	// of its own, so every door-and-key set can be placed many times.
	ObjectID requiredKeyObject;
	const PrototypePlacementComponent* LinkedContent(ObjectID id) const;
	std::string DesignID() const;
	virtual ContentItem Export() const;
	bool SetActions(std::string value);
protected:
	// Placed only as a content component, or as LegacyPlacementComponent (saved
	// as "PrototypePlacementComponent") in older maps.
	PrototypePlacementComponent() = default;
};
// Every field in the Inspector. Saved as "PrototypePlacementComponent".
class LegacyPlacementComponent final : public PrototypePlacementComponent {};

// Authoring fill light lives in the saved map; only its Play clone is disabled.
class PrototypeEditorPreviewComponent final : public Component
{
public:
	bool disableInPlay = true;
	void BeginPlay() override;
};

// The stock editor owns the Play World and its lifetime. This game component owns
// only the shared BabyDoll simulation and a standard SceneCapture2D output.
class GameKeyboardInput;
class PrototypeMapComponent : public SceneCapture2DComponent
{
  public:
	PrototypeMapComponent();
	~PrototypeMapComponent() override;
	void BeginPlay() override;
	void EndPlay() override;
	void Tick(float dt) override;
	void Prepare();
	void PrepareForEditorPlay();
	void Advance();
	void RouteInput(const InputState &input, bool physicalKeyboard = true);
	void DrawPanel();
	int assistMode = 0;
	float assistDeathCount = 5, assistIgnoreCount = 10, assistWrongSoundScale = .25f;
	bool mapViewPause = true;
	bool fullscreenPlay = true; // View preference, never serialized into the level.
	bool standaloneGame = false; // Game launcher starts at the title; editor/test flow stays independent.
	bool resetPlayLayout = true;
	int GetRulesVersion() const { return rulesVersion; }
	void SetRulesVersion(int value) { rulesVersion = value; }
	bool GetSoloControls() const { return soloControls; }
	void SetSoloControls(bool value) { soloControls = value; }
	bool IsReady() const { return ready; }
	BabyDollApplication *GetSession() { return session.get(); }

  private:
	std::unique_ptr<BabyDollApplication> session;
	std::unique_ptr<GameKeyboardInput> keyboard;
	InputState input;
	int rulesVersion = 4;
	bool soloControls = false;
	bool ready = false, attempted = false, focused = false;
	bool startAtTitle = false;
	bool showControls = true, wasCaptured = false;
	bool networkEditorSuspended = false;
	std::string startupError;
	int lastTickFrame = -1;
	float pendingDelta = 0;
};

bool RegisterPrototypeMapComponents(ComponentTypeRegistry &registry);

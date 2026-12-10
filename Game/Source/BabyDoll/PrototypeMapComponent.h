#pragma once

#include "Reflection/TypeRegistry.h"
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
	// Story floor maps (saved). A map with nextLevel ends chapter 1 by loading
	// that map; startChapter 2 starts the B1F story on this map; firstLevel is
	// where New Game goes from a later floor in the game launcher.
	std::string nextLevel, firstLevel;
	int startChapter = 1;
	// Set by the host before Prepare when this map was loaded by a floor change:
	// skip the title and start playing at once.
	bool continueRun = false;
	std::string arrivalID; // with continueRun: designID to arrive at (empty: the map's start)
	// A level change the session asked for (project-relative map path and
	// arrival designID), taken by the host. Empty level: none.
	struct LevelRequest { std::string level, arrival; };
	LevelRequest TakeRequestedLevel();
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

bool RegisterPrototypeMapComponents(TypeRegistry<Component> &registry);

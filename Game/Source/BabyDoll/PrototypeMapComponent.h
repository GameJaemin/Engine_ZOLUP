#pragma once

#include "Reflection/TypeRegistry.h"
#include "Component/Component.h"
#include "ContentSceneState.h"
#include "BabyDollOnline.h"
#include <memory>
#include <string>

class BabyDollApplication;
class PrototypeMapComponent;
class World;
std::optional<float> FindMapRule(const World& world,std::string_view key);

namespace PrototypeMap
{
inline std::optional<BabyDollOnlineLaunch> onlineLaunch;
// The map runner placed in world (the first one; a map has one), or nullptr.
PrototypeMapComponent *Find(World &world);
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

// The host (editor or game launcher) owns the Play World and its lifetime. This
// component owns the BabyDoll session and runs it in the World's PostPhysics
// Tick with the World's input; the session camera is the World's active camera.
class PrototypeMapComponent : public Component
{
  public:
	PrototypeMapComponent();
	~PrototypeMapComponent() override;
	void BeginPlay() override;
	void EndPlay() override;
	/** The first Tick creates the session; later Ticks update it with World::GetInput. */
	void Tick(float dt) override;
	// Story floor maps (saved). A map with nextLevel ends chapter 1 by loading
	// that map; startChapter 2 starts the B1F story on this map; firstLevel is
	// where New Game goes from a later floor in the game launcher.
	std::string nextLevel, firstLevel;
	int startChapter = 1;
	int GetRulesVersion() const { return rulesVersion; }
	void SetRulesVersion(int value) { rulesVersion = value; }
	bool GetSoloControls() const { return soloControls; }
	void SetSoloControls(bool value) { soloControls = value; }
	bool IsReady() const { return ready; }
	BabyDollApplication *GetSession() { return session.get(); }

  private:
	void Prepare();
	std::unique_ptr<BabyDollApplication> session;
	int rulesVersion = 5;
	bool soloControls = false;
	bool ready = false, attempted = false;
	bool startAtTitle = false;
	std::string startupError;
	// World::SubscribeGui from BeginPlay to EndPlay: draws DrawGui each GUI frame.
	std::uint64_t guiSubscription = 0;
	/** Startup error window and the Tab developer tools (ImGui). */
	void DrawGui();
};

bool RegisterPrototypeMapComponents(TypeRegistry<Component> &registry);

#pragma once
#include "PrototypeMapComponent.h"
#include "Component/StaticMeshComponent.h"
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace ContentAuthoring {
struct Rule {
  const char *key;
  const char *label;
  float value, minimum = .001f, maximum = 10000;
};
const std::vector<Rule> &Rules();
inline bool Positive(float v, float maximum = 10000) {
  return std::isfinite(v) && v > 0 && v <= maximum;
}
std::string Self(std::string text, const std::string &id);
} // namespace ContentAuthoring

class GameRulesComponent final : public Component {
public:
  std::map<std::string, float> values;
  GameRulesComponent();
};
class ContentMapComponent final : public PrototypeMapComponent {
public:
  ContentMapComponent();
};

// These are typed views of the same existing placement/runtime adapter. There
// is one source of saved data, no parallel gameplay component state to sync.
class HidingContentComponent final : public PrototypePlacementComponent {
public:
  HidingContentComponent();
  void OnRegister() override;
};
class DoorContentComponent : public PrototypePlacementComponent {
public:
  DoorContentComponent();
};
class ShutterContentComponent final : public DoorContentComponent {
public:
  ShutterContentComponent();
};
class PickupContentComponent final : public PrototypePlacementComponent {
public:
  PickupContentComponent();
};
class PassageContentComponent final : public PrototypePlacementComponent {
public:
  PassageContentComponent();
};
class LureContentComponent final : public PrototypePlacementComponent {
public:
  LureContentComponent();
};
class GeneratorPuzzleComponent final : public PrototypePlacementComponent {
public:
  GeneratorPuzzleComponent();
};
class WiringPuzzleComponent final : public PrototypePlacementComponent {
public:
  WiringPuzzleComponent();
};
class TriggerContentComponent final : public PrototypePlacementComponent {
public:
  TriggerContentComponent();
  void OnRegister() override;
};
class SwitchContentComponent final : public PrototypePlacementComponent {
public:
  SwitchContentComponent();
};
class ReadableContentComponent final : public PrototypePlacementComponent {
public:
  ReadableContentComponent();
};
class PlayerStartContentComponent;
namespace PlayerStartRegistry {
// Every registered Player Start (edit and Play worlds). Walk mode looks here.
inline std::vector<PlayerStartContentComponent *> all;
} // namespace PlayerStartRegistry
class PlayerStartContentComponent final : public PrototypePlacementComponent {
public:
  PlayerStartContentComponent();
  ~PlayerStartContentComponent() override;
  void OnRegister() override;
  bool walkAttempted = false; // Play copy only: walk mode tried once
};
class EnemyStartContentComponent final : public PrototypePlacementComponent {
public:
  EnemyStartContentComponent();
};
class PatrolContentComponent final : public PrototypePlacementComponent {
public:
  PatrolContentComponent();
};
class GlassContentComponent final : public PrototypePlacementComponent {
public:
  GlassContentComponent();
};
class BreakableContentComponent final : public PrototypePlacementComponent {
public:
  BreakableContentComponent();
};
class NoisePropContentComponent final : public PrototypePlacementComponent {
public:
  NoisePropContentComponent();
};
class SecurityPanelContentComponent final : public PrototypePlacementComponent {
public:
  SecurityPanelContentComponent();
};
class ConveyorContentComponent final : public PrototypePlacementComponent {
public:
  ConveyorContentComponent();
};
class AreaContentComponent final : public PrototypePlacementComponent {
public:
  AreaContentComponent();
};
class GroundContentComponent final : public PrototypePlacementComponent {
public:
  GroundContentComponent();
};
// Blocking volume: walls, pillars, large props. The box (halfExtents around
// collisionOffset) blocks player and Stitch; child meshes are only the look,
// so art can be swapped or removed without changing collision.
class CollisionContentComponent final : public PrototypePlacementComponent {
public:
  CollisionContentComponent();
};
// Named point other content refers to (camera shot target, move/noise point).
class MarkerContentComponent final : public PrototypePlacementComponent {
public:
  MarkerContentComponent();
};
// Title screen shot: while the title is open the game camera sits at this
// object and looks along its +Z. Meshes below it are an editor-only gizmo
// (cleared in Play). Without one, the title camera frames the player.
class TitleCameraContentComponent final : public PrototypePlacementComponent {
public:
  TitleCameraContentComponent();
  void BeginPlay() override;
};
class CheckpointContentComponent final : public PrototypePlacementComponent {
public:
  CheckpointContentComponent();
};
class SoundEmitterContentComponent final : public PrototypePlacementComponent {
public:
  SoundEmitterContentComponent();
  ~SoundEmitterContentComponent() override;
  void OnRegister() override;
};

class TriggerActionComponent final : public Component {
public:
  // No array of opaque structs: a normal child component provides native
  // dropdowns, typed fields, duplication, reparenting and standard history.
  int order = 0, action = 0;
  bool enabled = true;
  std::string target, text;
  ObjectID targetObject;
  const PrototypePlacementComponent *TargetReference() const;
  void SetTargetReference(const PrototypePlacementComponent *p);
  float value = 1, extra = 0;
  static const std::vector<std::string> &Names();
  std::string Line() const;
};

// Editor-only translucent box that shows a wall/floor's collision volume after
// its art is removed (background replacement). Hidden as soon as Play begins.
class CollisionPreviewComponent final : public StaticMeshComponent {
public:
  void BeginPlay() override {
    StaticMeshComponent::BeginPlay();
    SetStaticMesh(nullptr);
  }
};

namespace ContentAuthoring {
// True when the subtree is only looks (meshes, skins, animation, prefab art):
// no gameplay data such as anchors, steps, sound rows, lights or sub-features.
bool IsArtOnly(const GameObject &node);
// Editor action: replace this object's art with a glTF / prefab, in the Edit
// World (visible and saved). Gameplay data, collision box and children that
// carry gameplay components are kept; only art-only children are replaced.
bool ReplaceArt(PrototypePlacementComponent &p, std::string path);
// The prefab instance root this object belongs to (itself or an ancestor).
GameObject *InstanceRootOf(GameObject *o);
// Puts the prefab's art back on one instance: every StaticMesh takes the
// prefab's mesh and material, and art-only objects also its local transform.
// The values then equal the prefab's, so saving keeps no art override and a
// later art change in the prefab reaches this instance. Gameplay values and
// the instance's own placement stay. Returns the number of values changed,
// or -1 when root is not an instance or the prefab cannot be read.
int ArtFromPrefab(GameObject &root);
// Editor actions on a content component: art from the prefab for this
// instance, or for every instance of the same prefab in this world.
bool ArtFromPrefabAction(PrototypePlacementComponent &p, bool run, bool everyInstance);
// Editor action for replacing the whole background: walls (Collision) and
// floors (Ground) lose their art and get an editor-only box showing exactly
// what blocks / supports the player. Gameplay is unchanged; place the new
// environment art, then align the boxes to it. Run again to refresh boxes.
int SceneryArtToCollisionPreview(World &world);
bool FitVisualBounds(PrototypePlacementComponent &p, bool fit);
std::vector<const TriggerActionComponent *>
Steps(const GameObject *root);
std::string Compile(const PrototypePlacementComponent &p);
std::unique_ptr<TriggerActionComponent> Parse(const std::string &line);
bool AddStep(PrototypePlacementComponent &p, bool create);
// Content component types. Registered right after the placement base and
// before its fields, so each type can show the fields it uses.
bool RegisterViews(TypeRegistry<Component> &r);
bool Register(TypeRegistry<Component> &r);
} // namespace ContentAuthoring

#pragma once
#include "AssetManager.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "ContentAuthoring.h"
#include "Engine.h"
#include "GameRig.h"
#include "HidingAuthoring.h"
#include "PatrolRouteAuthoring.h"
#include "IApplication.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "PrototypeMapComponent.h"
#include "Scene/LevelFile.h"
#include "Scene/LevelLoader.h"
#include "Scene/SceneSnapshot.h"
#include "World.h"
#include "WorldContext.h"
#include <cstdio>
#include <filesystem>
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <typeindex>
#include <typeinfo>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

// --prefabize-1f: turns the 1F interactive objects of Map_Prototype, which were
// imported as inline copies, into prefab instances. Repeated objects (doors,
// hiding tables, passages, lures) become instances of the one kit prefab of
// their kind; the per-object values (lock, key, design ID, size, art mesh,
// hiding anchors) are kept as instance overrides. One-of-a-kind interactive
// props (pamphlet, staff card, lever, radio, curtain, one-way partition) get a
// prefab of their own made from the object. The map looks and plays the same;
// the result is checked against the original before it is written.
//
// --prefabize-b1f does the same for every B1 object (below y = -500) that is
// not an instance yet: kit kinds become kit instances (Floor, Marker and
// Trigger are one-level kits whose root holds the content), and every other
// kind gets a prefab under Prefabs/Level_B1F made from its first object; the
// rest of that kind become its instances. Every B1 root must find a prefab.
//
// --prefabize-rest finishes both floors: every root that is still not an
// instance (1F walls, floors, rooms, triggers, markers, lights, signs, the
// starts, the patrol routes, the player and Stitch) becomes one. Walls use
// Kit/Wall, furniture-sized blocks Kit/Block; the player uses
// Characters/Player and Stitch gets Characters/Stitch. Map-wide objects the
// game finds by role (session camera, game rules, ambient and Stitch lights,
// camera rig, hearing/sound/trigger probes, editor preview light) stay plain:
// they are settings of this map, not things placed in it.
struct PrefabizeLevel final : IApplication {
  static constexpr const char *Map = "Game/Content/Maps/Map_Prototype.level.json";
  static constexpr const char *Kit = "Game/Content/Prefabs/Kit/";
  static constexpr const char *B1 = "Game/Content/Prefabs/Level_B1F/";
  static constexpr const char *F1 = "Game/Content/Prefabs/Level_1F/";
  static constexpr const char *Characters = "Game/Content/Prefabs/Characters/";
  enum class Mode { FirstFloor, Basement, Rest };
  explicit PrefabizeLevel(Mode mode = Mode::FirstFloor);
  bool UsesGui() const noexcept override { return true; } // content components touch ImGui on register

  static void Check(bool ok, const std::string &text);

  struct Job {
    GameObject *object = nullptr;
    std::string prefab;   // kit prefab path, or the new prefab's path
    bool ownPrefab = false; // make the prefab from this object
    GameObject *root = nullptr;
    GameObject *piece = nullptr;
    std::vector<std::pair<GameObject *, GameObject *>> children; // inline -> instance
    std::vector<GameObject *> unused;                            // instance children with no inline match
    std::vector<GameObject *> adopted; // inline root children moved under the instance root (extra patrol points)
    bool actor = false; // not a placement (player, Stitch, patrol route): matched part by part, by name
  };

  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override {}
  void OnShutdown() noexcept override { engine = nullptr; PrototypeMap::host = nullptr; }

private:
  Engine *engine = nullptr;
  Mode mode = Mode::FirstFloor;
  bool basement = false;
  const char *Label() const { return mode == Mode::Rest ? "1F+B1" : "B1"; }
  std::vector<Job> SelectJobs(::World &world) const { return mode == Mode::Rest ? SelectRest(world) : SelectBasement(world); }

  bool RunBasement(Engine &e);

  // Which prefab a B1 root becomes. Empty: no rule (the run stops).
  static std::pair<std::string, bool> Classify(GameObject *o);

  // B1 roots that are not instances yet. Every one must have a rule.
  static std::vector<Job> SelectBasement(::World &world);

  // --prefabize-rest: every root that is not an instance yet, on both floors,
  // except the map-wide objects (see the note at the top).
  static std::vector<Job> SelectRest(::World &world);

  // Settings of this map the game finds by role: not placed content.
  static bool MapWide(GameObject *o);

  static std::pair<std::string, bool> ClassifyRest(GameObject *o);

  // Mesh, light, camera and rig of every object, by world place: a converted
  // map must have exactly the same set.
  static std::multiset<std::string> Visuals(::World &world);

  // Root entries of a saved map: name, is an instance.
  static std::vector<std::pair<std::string, bool>> converted_roots(const std::filesystem::path &path);

  // Pairs the parts of an actor with the parts of its prefab instance, by name
  // and components. Below the root they must match exactly (game code finds
  // parts by name); root children that do not match are moved under the
  // instance root as they are (patrol points), and prefab ones are removed.
  static void PairParts(GameObject *from, GameObject *to, Job &job, bool top);

  // Saves the prefab for one kind from job.object. With children (art),
  // a floor-level root holds the piece, as in the kits; without, the object
  // is the prefab root itself (lights, rooms, art-only pieces). An actor is
  // its own root.
  void MakeOwnPrefab(::World &world, Job &job);

  // Puts the inline object's components on the instance object in the
  // prefab's component order (overrides are matched by type). The instance
  // keeps its own transform unless takeTransform, and its instance marker.
  // With dropMissing, prefab components the inline object lacks are taken off
  // the instance (saved as removed components), e.g. the player prefab's
  // third-person camera on a map that drives its own camera.
  static void Merge(GameObjectSnapshot &to, const GameObjectSnapshot &from, bool takeTransform, bool dropMissing = false);
  // An edit-time world the engine does not tick (no BeginPlay).
  ::World &NewWorld();

  static std::size_t CountInstances(const std::filesystem::path &path);
  static Transform WorldPose(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldTransform(); }

  // 1F objects a designer interacts with. B1 sits below y = -500.
  static std::vector<Job> Select(::World &world);

  // Which instance child stands for an inline child: hiding anchors by kind,
  // the art mesh by being the one plain mesh child.
  static std::string Role(GameObject *o);

  // Moves root so that piece (its child) ends up at pose.position. Translation
  // does not change rotation, so one step is exact.
  static void LandOn(GameObject *root, GameObject *piece, const Transform &pose);

  void Place(::World &world, Job &job);

  static GameObjectSnapshot *Find(SceneSnapshot &s, ObjectID id);
  static void Descendants(SceneSnapshot &s, ObjectID id, std::unordered_set<ObjectID> &out);

  void Rewrite(SceneSnapshot &s, std::vector<Job> &jobs);

  // Opens both maps and checks every converted object is where it was, with
  // the same values, children and art.
  void Verify(const std::filesystem::path &original, const std::filesystem::path &converted, std::size_t count);
};

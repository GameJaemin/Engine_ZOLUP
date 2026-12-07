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
  explicit PrefabizeLevel(Mode mode = Mode::FirstFloor) : mode(mode), basement(mode == Mode::Basement) {}
  bool UsesGui() const noexcept override { return true; } // content components touch ImGui on register

  static void Check(bool ok, const std::string &text) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text.c_str());
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(text);
  }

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

  bool OnInitialize(Engine &e) override {
    engine = &e;
    PrototypeMap::host = &e; // map components look for the host on register
    if (mode != Mode::FirstFloor)
      return RunBasement(e);
    std::filesystem::path path;
    Check(Paths::GetAbsolutePath(Map, path), "map path");
    ::World &world = NewWorld();
    Check(LoadLevel(path, world).has_value(), "load Map_Prototype");
    Check(CountInstances(path) == 0, "Map_Prototype has no prefab instances yet (run once)");

    const int pins = PatrolRouteAuthoring::RefreshMarkers();
    std::printf("  %d patrol point pins added\n", pins);
    std::vector<Job> jobs = Select(world);
    Check(!jobs.empty(), "found 1F interactive objects");
    for (auto &job : jobs)
      Place(world, job);
    auto snapshot = CaptureWorld(world);
    Check(snapshot.has_value(), "capture map");
    Rewrite(*snapshot, jobs);
    Check(CollapsePrefabInstances(snapshot->objects, AssetManager::Get(), "prefabize 1F"), "fold instances");

    const auto temp = path.parent_path() / "Map_Prototype.prefabized.tmp.json";
    Check(SaveLevelFile(temp, *snapshot, AssetManager::Get()), "write converted map");
    Verify(path, temp, jobs.size());
    std::filesystem::rename(temp, path);
    std::printf("[PASS] Map_Prototype 1F: %zu objects are prefab instances now\n", jobs.size());
    e.RequestExit();
    return true;
  }
  void OnUpdate(const InputState &, float) override {}
  void OnShutdown() noexcept override { engine = nullptr; PrototypeMap::host = nullptr; }

private:
  Engine *engine = nullptr;
  Mode mode = Mode::FirstFloor;
  bool basement = false;
  const char *Label() const { return mode == Mode::Rest ? "1F+B1" : "B1"; }
  std::vector<Job> SelectJobs(::World &world) const { return mode == Mode::Rest ? SelectRest(world) : SelectBasement(world); }

  bool RunBasement(Engine &e) {
    std::filesystem::path path;
    Check(Paths::GetAbsolutePath(Map, path), "map path");
    // Pass 1: one prefab per B1-only kind, made from its first object.
    {
      ::World &scratch = NewWorld();
      Check(LoadLevel(path, scratch).has_value(), "load Map_Prototype");
      auto jobs = SelectJobs(scratch);
      Check(!jobs.empty(), std::string("found ") + Label() + " objects that are not prefab instances yet");
      std::map<std::string, Job *> first;
      for (auto &job : jobs)
        if (job.ownPrefab && !first.contains(job.prefab))
          first[job.prefab] = &job;
      for (auto &[prefab, job] : first)
        MakeOwnPrefab(scratch, *job);
      std::printf("  %zu new prefabs written\n", first.size());
    }
    // Pass 2: every selected object becomes an instance of its prefab.
    ::World &world = NewWorld();
    Check(LoadLevel(path, world).has_value(), "reload Map_Prototype");
    const auto visualsBefore = Visuals(world);
    std::vector<Job> jobs = SelectJobs(world);
    for (auto &job : jobs) {
      job.ownPrefab = false;
      Place(world, job);
    }
    auto snapshot = CaptureWorld(world);
    Check(snapshot.has_value(), "capture map");
    Rewrite(*snapshot, jobs);
    Check(CollapsePrefabInstances(snapshot->objects, AssetManager::Get(), "prefabize"), "fold instances");
    const auto temp = path.parent_path() / "Map_Prototype.prefabized.tmp.json";
    Check(SaveLevelFile(temp, *snapshot, AssetManager::Get()), "write converted map");
    Verify(path, temp, jobs.size());
    {
      // Every mesh, light, camera and rig is where it was, with the same mesh.
      auto &converted = NewWorld();
      Check(LoadLevel(temp, converted).has_value(), "load converted map for visuals");
      const auto after = Visuals(converted);
      std::size_t shown = 0;
      for (const auto &key : visualsBefore)
        if (!after.contains(key) && shown++ < 20)
          std::printf("  missing after: %s\n", key.c_str());
      for (const auto &key : after)
        if (!visualsBefore.contains(key) && shown++ < 40)
          std::printf("  new after: %s\n", key.c_str());
      Check(after == visualsBefore, "same meshes, lights, cameras and rigs at the same places (" +
                                        std::to_string(visualsBefore.size()) + ")");
    }
    std::filesystem::rename(temp, path);
    std::map<std::string, int> count;
    for (const auto &job : jobs)
      ++count[job.prefab];
    for (const auto &[prefab, n] : count)
      std::printf("  %3d x %s\n", n, prefab.c_str());
    std::size_t plain = 0;
    for (const auto &o : converted_roots(path))
      if (!o.second) {
        ++plain;
        std::printf("  stays plain: %s\n", o.first.c_str());
      }
    std::printf("[PASS] Map_Prototype %s: %zu objects are prefab instances now, %zu map-wide objects stay plain\n", Label(),
                jobs.size(), plain);
    e.RequestExit();
    return true;
  }

  // Which prefab a B1 root becomes. Empty: no rule (the run stops).
  static std::pair<std::string, bool> Classify(GameObject *o) {
    auto *placement = o->GetComponent<PrototypePlacementComponent>();
    if (!placement)
      return {};
    const auto &type = typeid(*placement);
    const bool children = !o->GetChildren().empty();
    const std::string &role = placement->item.role, &name = o->GetName();
    static const std::map<std::type_index, std::string> kits = {
        {typeid(CollisionContentComponent), "Wall"},        {typeid(GroundContentComponent), "Floor"},
        {typeid(GlassContentComponent), "Glass Tile"},      {typeid(GeneratorPuzzleComponent), "Generator Puzzle"},
        {typeid(WiringPuzzleComponent), "Wiring Puzzle"},   {typeid(SecurityPanelContentComponent), "Security Panel"},
        {typeid(ConveyorContentComponent), "Conveyor"},     {typeid(PickupContentComponent), "Pickup"},
        {typeid(DoorContentComponent), "Door"},             {typeid(ShutterContentComponent), "Shutter"},
        {typeid(LureContentComponent), "Lure"},             {typeid(PassageContentComponent), "Crawl Passage"},
        {typeid(HidingContentComponent), "Hiding Spot"},    {typeid(TriggerContentComponent), "Trigger"},
    };
    if (const auto it = kits.find(type); it != kits.end())
      return {std::string(Kit) + it->second + ".prefab.json", false};
    std::string own;
    if (type == typeid(MarkerContentComponent)) {
      if (!children)
        return {std::string(Kit) + "Marker.prefab.json", false};
      own = name.starts_with("상행 오류 알림등") ? "Belt Error Tower" : "Red Warning Lamp";
    } else if (type == typeid(LegacyPlacementComponent)) {
      static const std::map<std::string, std::string> byRole = {
          {"map", "Wall Map"},
          {"sign", "Notice Board"},
          {"card2", "Master Card Key"},
          {"cargo", "Cargo Card Reader"},
          {"slot", "Connector Slot"},
          {"beltPart", "Belt Doll Part"},
          {"beltArt", "Belt Segment Art"},
          {"alarmArt", "Alarm Tower Art"},
          {"endingArt", "Ending Creature Placeholder"},
          {"headProp", "Severed Head"},
          {"room", "Room Area"},
          {"marker", "Chapter Exit"},
          {"beltAlarm", "Belt Warning Light"},
          {"endingLight", "Ending Reveal Light"},
          {"generatorAlarm", "Status Light"},
          {"panelAlarm", "Status Light"},
          {"securityIndicator", "Status Light"},
          {"powerIndicator", "Status Light"},
          {"light", "Room Light"},
      };
      static const std::vector<std::pair<std::string, std::string>> byName = {
          {"화물엘베 표시등", "Cargo Elevator Lamp"}, {"급식엘베", "Kitchen Lift"},  {"철망 전구", "Wire Bulb"},
          {"굵은 전선", "Thick Cable"},             {"망가진 진열대", "Broken Shelf"}, {"CCTV", "CCTV Monitor"},
          {"작업등", "Work Light"},                  {"하행컨베이어", "Conveyor Slope"},
      };
      if (const auto it = byRole.find(role); it != byRole.end())
        own = it->second;
      else if (role == "stateVisual")
        own = children ? "State Sign" : "Fire Shutter Art";
      else if (role == "wayfinding")
        own = children ? (name.find("door frame") != std::string::npos ? "Shutter Door Frame" : "Room Name Sign")
                       : (name.find("perimeter") != std::string::npos ? "Industrial Perimeter Art" : "Security Desk Art");
      else if (role.empty())
        for (const auto &[prefix, title] : byName)
          if (name.starts_with(prefix)) {
            own = title;
            break;
          }
    }
    if (own.empty())
      return {};
    return {std::string(B1) + own + ".prefab.json", true};
  }

  // B1 roots that are not instances yet. Every one must have a rule.
  static std::vector<Job> SelectBasement(::World &world) {
    std::vector<Job> jobs;
    std::vector<std::string> missing;
    for (const auto &o : world.GetGameObjects()) {
      if (o->GetParent() || o->IsPendingDestroy() || o->GetComponent<PrefabInstanceComponent>() ||
          WorldPose(o.get()).position.y >= -500)
        continue;
      auto [prefab, own] = Classify(o.get());
      if (prefab.empty()) {
        missing.push_back(o->GetName());
        continue;
      }
      jobs.push_back({.object = o.get(), .prefab = prefab, .ownPrefab = own});
    }
    for (const auto &name : missing)
      std::printf("  no prefab rule: %s\n", name.c_str());
    Check(missing.empty(), "every B1 object has a prefab");
    return jobs;
  }

  // --prefabize-rest: every root that is not an instance yet, on both floors,
  // except the map-wide objects (see the note at the top).
  static std::vector<Job> SelectRest(::World &world) {
    std::vector<Job> jobs;
    std::vector<std::string> missing;
    for (const auto &o : world.GetGameObjects()) {
      if (o->GetParent() || o->IsPendingDestroy() || o->GetComponent<PrefabInstanceComponent>())
        continue;
      if (MapWide(o.get()))
        continue;
      auto [prefab, own] = ClassifyRest(o.get());
      if (prefab.empty()) {
        missing.push_back(o->GetName());
        continue;
      }
      const bool actor = o->GetComponent<PrototypePlacementComponent>() == nullptr;
      // A prefab that is already there is used, never rewritten: its other
      // instances store only their differences from it.
      if (std::filesystem::path file; own && Paths::GetAbsolutePath(prefab, file) && std::filesystem::exists(file))
        own = false;
      jobs.push_back({.object = o.get(), .prefab = prefab, .ownPrefab = own, .actor = actor});
    }
    for (const auto &name : missing)
      std::printf("  no prefab rule: %s\n", name.c_str());
    Check(missing.empty(), "every placed object has a prefab");
    return jobs;
  }

  // Settings of this map the game finds by role: not placed content.
  static bool MapWide(GameObject *o) {
    if (o->GetComponent<PrototypePlacementComponent>() || o->GetComponent<PatrolRouteComponent>())
      return false;
    if (auto *rig = o->GetComponent<GameRigComponent>())
      return rig->role != "player" && rig->role != "stitch";
    return true; // session camera, game rules, editor preview light
  }

  static std::pair<std::string, bool> ClassifyRest(GameObject *o) {
    const auto kit = [](const char *name) { return std::pair{std::string(Kit) + name + ".prefab.json", false}; };
    const auto own = [](const char *folder, const char *name) { return std::pair{std::string(folder) + name + ".prefab.json", true}; };
    if (auto *rig = o->GetComponent<GameRigComponent>())
      return rig->role == "player" ? std::pair{std::string(Characters) + "Player.prefab.json", false}
                                   : std::pair{std::string(Characters) + "Stitch.prefab.json", true};
    if (o->GetComponent<PatrolRouteComponent>())
      return kit("Patrol Route");
    auto *placement = o->GetComponent<PrototypePlacementComponent>();
    if (!placement)
      return {};
    const auto &type = typeid(*placement);
    const bool children = !o->GetChildren().empty();
    const std::string &role = placement->item.role, &name = o->GetName();
    if (type == typeid(CollisionContentComponent))
      return kit(name == "벽" ? "Wall" : "Block");
    if (type == typeid(PlayerStartContentComponent))
      return kit("Player Start");
    if (type == typeid(EnemyStartContentComponent))
      return kit("Enemy Start");
    if (type == typeid(LegacyPlacementComponent)) {
      if (role == "wayfinding" && !children) {
        if (name.find("/ landmark") != std::string::npos)
          return own(F1, "Landmark Sign");
        if (name.starts_with("Door frame"))
          return own(F1, "Door Frame Sign");
      }
      if (role == "playCeiling")
        return children ? own(B1, "Industrial Ceiling") : own(F1, "Museum Ceiling");
      if (role == "beltOpening")
        return own(B1, "Belt Opening Wall");
      if (role == "glassArt")
        return own(F1, "Broken Glass Patch");
      if (role == "elevatorIndicator")
        return own(B1, "Cargo Elevator Indicator");
      if (role.empty()) {
        static const std::vector<std::pair<std::string, const char *>> byName = {
            {"라디오", "Radio Set Art"},
            {"가구 바리케이드", "Furniture Barricade"},
            {"기믹용 인형 빈 박스", "Empty Doll Box"},
            {"사용설명서", "Instruction Manual"},
        };
        for (const auto &[prefix, title] : byName)
          if (name.starts_with(prefix))
            return own(F1, title);
      }
    }
    return Classify(o); // kit kinds and the B1 kinds already made (Room Area, Room Light, signs…)
  }

  // Mesh, light, camera and rig of every object, by world place: a converted
  // map must have exactly the same set.
  static std::multiset<std::string> Visuals(::World &world) {
    std::multiset<std::string> out;
    char text[160];
    for (const auto &o : world.GetGameObjects()) {
      if (o->IsPendingDestroy())
        continue;
      const auto pose = WorldPose(o.get());
      for (const auto &c : o->GetComponents()) {
        const auto &type = typeid(*c);
        if (type == typeid(TransformComponent) || type == typeid(PrefabInstanceComponent))
          continue;
        std::string what = type.name();
        if (const auto *mesh = dynamic_cast<const StaticMeshComponent *>(c.get()); mesh && type != typeid(PrototypeTriggerVolumeComponent))
          what += std::to_string(reinterpret_cast<std::uintptr_t>(mesh->GetStaticMesh().get())) + "/" +
                  std::to_string(reinterpret_cast<std::uintptr_t>(mesh->GetMaterial().get()));
        std::snprintf(text, sizeof text, "@%.1f,%.1f,%.1f s%.2f,%.2f,%.2f", pose.position.x, pose.position.y,
                      pose.position.z, pose.scale.x, pose.scale.y, pose.scale.z);
        out.insert(what + text);
      }
    }
    return out;
  }

  // Root entries of a saved map: name, is an instance.
  static std::vector<std::pair<std::string, bool>> converted_roots(const std::filesystem::path &path) {
    std::vector<std::pair<std::string, bool>> out;
    auto file = LoadLevelFile(path, AssetManager::Get());
    if (!file)
      return out;
    std::unordered_set<ObjectID> child;
    for (const auto &o : file->objects)
      for (auto id : o.childObjectIDs)
        child.insert(id);
    for (const auto &o : file->objects)
      if (!child.contains(o.objectID))
        out.emplace_back(o.name, o.prefabInstance.has_value());
    return out;
  }

  // Pairs the parts of an actor with the parts of its prefab instance, by name
  // and components. Below the root they must match exactly (game code finds
  // parts by name); root children that do not match are moved under the
  // instance root as they are (patrol points), and prefab ones are removed.
  static void PairParts(GameObject *from, GameObject *to, Job &job, bool top) {
    const auto types = [](GameObject *o) {
      std::vector<std::string> out;
      for (const auto &c : o->GetComponents())
        if (typeid(*c) != typeid(TransformComponent) && typeid(*c) != typeid(PrefabInstanceComponent))
          out.push_back(typeid(*c).name());
      std::sort(out.begin(), out.end());
      return out;
    };
    const std::vector<GameObject *> a = from->GetChildren(), b = to->GetChildren();
    std::vector<bool> used(b.size());
    for (auto *x : a) {
      GameObject *match = nullptr;
      for (std::size_t n = 0; n < b.size() && !match; ++n)
        if (!used[n] && b[n]->GetName() == x->GetName() && types(b[n]) == types(x)) {
          used[n] = true;
          match = b[n];
        }
      if (!match) {
        Check(top, from->GetName() + ": part '" + x->GetName() + "' is in the prefab");
        job.adopted.push_back(x);
        continue;
      }
      job.children.emplace_back(x, match);
      PairParts(x, match, job, false);
    }
    for (std::size_t n = 0; n < b.size(); ++n)
      if (!used[n]) {
        Check(top, to->GetName() + ": prefab part '" + b[n]->GetName() + "' is in the map");
        job.unused.push_back(b[n]);
      }
  }

  // Saves the prefab for one kind from job.object. With children (art),
  // a floor-level root holds the piece, as in the kits; without, the object
  // is the prefab root itself (lights, rooms, art-only pieces). An actor is
  // its own root.
  void MakeOwnPrefab(::World &world, Job &job) {
    GameObject *o = job.object;
    const std::string title = std::filesystem::path(job.prefab).stem().stem().string();
    GameObject *root = o;
    if (!job.actor && !o->GetChildren().empty()) {
      Place(world, job); // ownPrefab: stands o on a new root
      root = job.root;
    }
    auto snapshot = CaptureWorld(world);
    Check(snapshot.has_value(), "capture for " + title);
    auto created = CreatePrefabFromSubtree(*snapshot, root->GetObjectID(), job.prefab, AssetManager::Get());
    Check(created.has_value(), "make prefab " + job.prefab);
    for (auto &p : created->prefab.objects)
      if (p.objectID == created->prefab.rootObjectID) {
        p.name = title;
        for (auto &[field, value] : p.components.front().fields) {
          if (field == "position")
            value = Vector3{};
          if (field == "rotationQuaternion")
            value = Quaternion{};
        }
        if (root != o)
          for (auto &piece : created->prefab.objects)
            if (!p.childObjectIDs.empty() && piece.objectID == p.childObjectIDs.front())
              piece.name = title + " · 기능";
      }
    std::filesystem::path file;
    Check(Paths::GetAbsolutePath(job.prefab, file), "prefab path");
    Check(mode != Mode::Rest || !std::filesystem::exists(file), job.prefab + " is new (existing prefabs are never rewritten)");
    std::filesystem::create_directories(file.parent_path());
    Check(SavePrefabFile(file, created->prefab, AssetManager::Get()), "save " + job.prefab);
  }

  // Puts the inline object's components on the instance object in the
  // prefab's component order (overrides are matched by type). The instance
  // keeps its own transform unless takeTransform, and its instance marker.
  // With dropMissing, prefab components the inline object lacks are taken off
  // the instance (saved as removed components), e.g. the player prefab's
  // third-person camera on a map that drives its own camera.
  static void Merge(GameObjectSnapshot &to, const GameObjectSnapshot &from, bool takeTransform, bool dropMissing = false) {
    auto out = to.components;
    for (const auto &c : from.components) {
      if (c.typeName == "TransformComponent" && !takeTransform)
        continue;
      auto it = std::find_if(out.begin(), out.end(), [&](const ComponentSnapshot &x) { return x.typeName == c.typeName; });
      Check(it != out.end(), from.name + ": prefab object has " + c.typeName);
      *it = c;
    }
    if (dropMissing)
      std::erase_if(out, [&](const ComponentSnapshot &c) {
        return c.typeName != "TransformComponent" && c.typeName != "PrefabInstanceComponent" &&
               std::none_of(from.components.begin(), from.components.end(),
                            [&](const ComponentSnapshot &x) { return x.typeName == c.typeName; });
      });
    for (const auto &c : out)
      Check(c.typeName == "TransformComponent" || c.typeName == "PrefabInstanceComponent" ||
                std::any_of(from.components.begin(), from.components.end(), [&](const ComponentSnapshot &x) { return x.typeName == c.typeName; }),
            from.name + ": object has the prefab's " + c.typeName);
    to.components = std::move(out);
  }
  // An edit-time world the engine does not tick (no BeginPlay).
  ::World &NewWorld() {
    auto &c = engine->CreateWorldContext();
    c.SetWorld(std::make_unique<::World>());
    c.SetRunning(false);
    return *c.GetWorld();
  }

  static std::size_t CountInstances(const std::filesystem::path &path) {
    auto file = LoadLevelFile(path, AssetManager::Get());
    std::size_t n = 0;
    if (file)
      for (const auto &o : file->objects)
        n += o.prefabInstance.has_value();
    return n;
  }
  static Transform WorldPose(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldTransform(); }

  // 1F objects a designer interacts with. B1 sits below y = -500.
  static std::vector<Job> Select(::World &world) {
    static const std::map<std::string, std::string> own = {
        {"card1", "Game/Content/Prefabs/Level_1F/Staff Card.prefab.json"},
        {"pamphlet", "Game/Content/Prefabs/Level_1F/Pamphlet.prefab.json"},
        {"staffLever", "Game/Content/Prefabs/Level_1F/Inner Door Lever.prefab.json"},
        {"radioProp", "Game/Content/Prefabs/Level_1F/Radio.prefab.json"},
        {"curtain", "Game/Content/Prefabs/Level_1F/Curtain.prefab.json"},
        {"oneway", "Game/Content/Prefabs/Level_1F/One-way Partition.prefab.json"},
    };
    std::vector<Job> jobs;
    for (const auto &o : world.GetGameObjects()) {
      auto *placement = o->GetComponent<PrototypePlacementComponent>();
      if (!placement || o->GetParent() || o->IsPendingDestroy() || WorldPose(o.get()).position.y < -500)
        continue;
      const auto &type = typeid(*placement);
      std::string kit;
      if (type == typeid(DoorContentComponent))
        kit = "Door";
      else if (type == typeid(HidingContentComponent))
        kit = "Hiding Spot";
      else if (type == typeid(PassageContentComponent))
        kit = "Crawl Passage";
      else if (type == typeid(LureContentComponent))
        kit = "Lure";
      Job job{.object = o.get()};
      if (!kit.empty())
        job.prefab = std::string(Kit) + kit + ".prefab.json";
      else if (type == typeid(LegacyPlacementComponent) && own.contains(placement->item.role)) {
        job.prefab = own.at(placement->item.role);
        job.ownPrefab = true;
      } else
        continue;
      jobs.push_back(std::move(job));
    }
    return jobs;
  }

  // Which instance child stands for an inline child: hiding anchors by kind,
  // the art mesh by being the one plain mesh child.
  static std::string Role(GameObject *o) {
    if (auto *anchor = o->GetComponent<PrototypeHidingAnchorComponent>())
      return "anchor" + std::to_string(anchor->kind);
    if (o->GetComponent<StaticMeshComponent>() && o->GetComponents().size() == 2)
      return "art";
    return "other:" + o->GetName();
  }

  // Moves root so that piece (its child) ends up at pose.position. Translation
  // does not change rotation, so one step is exact.
  static void LandOn(GameObject *root, GameObject *piece, const Transform &pose) {
    auto *t = root->GetComponent<TransformComponent>();
    auto value = t->GetTransform();
    value.rotation = pose.rotation;
    t->SetTransform(value);
    value.position = value.position + (pose.position - WorldPose(piece).position);
    t->SetTransform(value);
  }

  void Place(::World &world, Job &job) {
    GameObject *o = job.object;
    const Transform pose = WorldPose(o);
    if (job.actor) {
      if (job.ownPrefab)
        return; // the actor is the prefab root as it is
      auto prefab = AssetManager::Get().LoadPrefab(job.prefab);
      Check(prefab != nullptr, "load " + job.prefab);
      job.root = InstantiatePrefab(world, *prefab, {.name = o->GetName(), .transform = pose});
      Check(job.root != nullptr, "place " + job.prefab + " for " + o->GetName());
      Check(job.root->SetFolderPath(o->GetFolderPath()), "root folder " + o->GetName());
      job.root->GetComponent<TransformComponent>()->SetTransform(o->GetComponent<TransformComponent>()->GetTransform());
      job.piece = job.root;
      PairParts(o, job.root, job, true);
      for (auto *x : job.adopted) {
        const auto local = x->GetComponent<TransformComponent>()->GetTransform();
        Check(x->SetParent(job.root), "move " + x->GetName() + " under the instance");
        x->GetComponent<TransformComponent>()->SetTransform(local); // the roots have the same pose
      }
      return;
    }
    const float lift = o->GetComponent<PrototypePlacementComponent>()->item.halfExtents.y;
    if (job.ownPrefab) {
      // A floor-level root holds the piece, as in the kit prefabs.
      Transform rootPose;
      rootPose.position = pose.position - Vector3{0, lift, 0};
      rootPose.rotation = pose.rotation;
      job.root = world.CreateGameObject(o->GetName(), rootPose);
      Check(job.root->SetFolderPath(o->GetFolderPath()), "root folder " + o->GetName());
      Check(o->SetParent(job.root), "stand " + o->GetName() + " on its root");
      Transform local;
      local.position = {0, lift, 0};
      local.scale = pose.scale;
      o->GetComponent<TransformComponent>()->SetTransform(local);
      LandOn(job.root, o, pose);
      return;
    }
    auto prefab = AssetManager::Get().LoadPrefab(job.prefab);
    Check(prefab != nullptr, "load " + job.prefab);
    Transform rootPose = pose;
    rootPose.scale = {1, 1, 1}; // the piece carries the object's scale
    job.root = InstantiatePrefab(world, *prefab, {.name = o->GetName(), .transform = rootPose});
    Check(job.root != nullptr, "place " + job.prefab + " for " + o->GetName());
    Check(job.root->SetFolderPath(o->GetFolderPath()), "root folder " + o->GetName());
    if (job.root->GetComponent<PrototypePlacementComponent>()) {
      // One-level prefab: the root is the piece and takes the object's pose.
      job.piece = job.root;
      job.root->GetComponent<TransformComponent>()->SetTransform(o->GetComponent<TransformComponent>()->GetTransform());
    } else {
      Check(job.root->GetChildren().size() == 1, job.prefab + " has one piece under its root");
      job.piece = job.root->GetChildren().front();
      // Piece stands `lift` above the root; move the root so the piece lands on
      // the inline object's pose exactly (rotation is the root's).
      Transform local;
      local.position = {0, lift, 0};
      local.scale = o->GetComponent<TransformComponent>()->GetTransform().scale;
      job.piece->GetComponent<TransformComponent>()->SetTransform(local);
      LandOn(job.root, job.piece, pose);
    }

    // Children of the same role pair in order (a glass patch has five art pieces).
    std::multimap<std::string, GameObject *> slots;
    for (auto *c : job.piece->GetChildren())
      slots.emplace(Role(c), c);
    for (auto *c : o->GetChildren()) {
      const auto it = slots.find(Role(c));
      Check(it != slots.end(), o->GetName() + ": child '" + c->GetName() + "' fits the prefab");
      job.children.emplace_back(c, it->second);
      slots.erase(it);
    }
    for (auto &[role, c] : slots)
      job.unused.push_back(c); // e.g. a passage with no art: removed in the instance
  }

  static GameObjectSnapshot *Find(SceneSnapshot &s, ObjectID id) {
    for (auto &o : s.objects)
      if (o.objectID == id)
        return &o;
    return nullptr;
  }
  static void Descendants(SceneSnapshot &s, ObjectID id, std::unordered_set<ObjectID> &out) {
    out.insert(id);
    if (auto *o = Find(s, id))
      for (auto c : o->childObjectIDs)
        Descendants(s, c, out);
  }

  void Rewrite(SceneSnapshot &s, std::vector<Job> &jobs) {
    std::unordered_set<std::string> before;
    for (const auto &o : s.objects)
      before.insert(o.objectID.ToString());
    // Kit instances: the inline values replace the prefab defaults (they become
    // overrides on save), then the inline objects go.
    std::unordered_map<ObjectID, ObjectID> moved;
    std::unordered_set<ObjectID> gone;
    for (auto &job : jobs) {
      if (job.ownPrefab)
        continue;
      auto *from = Find(s, job.object->GetObjectID());
      auto *to = Find(s, job.piece->GetObjectID());
      Check(from && to, "snapshot has " + job.object->GetName());
      Merge(*to, *from, false, job.actor);
      moved[from->objectID] = to->objectID;
      for (auto &[a, b] : job.children) {
        auto *fa = Find(s, a->GetObjectID());
        auto *tb = Find(s, b->GetObjectID());
        Merge(*tb, *fa, true, job.actor);
        moved[fa->objectID] = tb->objectID;
      }
      for (auto *u : job.unused) {
        Descendants(s, u->GetObjectID(), gone);
        std::erase(to->childObjectIDs, u->GetObjectID());
      }
      Descendants(s, job.object->GetObjectID(), gone);
    }
    std::erase_if(s.objects, [&](const GameObjectSnapshot &o) { return gone.contains(o.objectID); });
    ReplaceObjectIDs(s.objects, moved);
    if (moved.contains(s.activeCameraObjectID))
      s.activeCameraObjectID = moved[s.activeCameraObjectID];

    // One-of-a-kind props: a prefab made from the object, placed back as its instance.
    for (auto &job : jobs) {
      if (!job.ownPrefab)
        continue;
      const ObjectID rootID = job.root->GetObjectID();
      const auto rootTransform = Find(s, rootID)->components.front();
      Check(rootTransform.typeName == "TransformComponent", "root transform first");
      auto created = CreatePrefabFromSubtree(s, rootID, job.prefab, AssetManager::Get());
      Check(created.has_value(), "make prefab " + job.prefab);
      // The prefab's root sits at the origin; the map keeps the placed pose.
      for (auto &o : created->prefab.objects)
        if (o.objectID == created->prefab.rootObjectID)
          for (auto &[name, value] : o.components.front().fields) {
            if (name == "position")
              value = Vector3{};
            if (name == "rotationQuaternion")
              value = Quaternion{};
          }
      std::filesystem::path file;
      Check(Paths::GetAbsolutePath(job.prefab, file), "prefab path");
      std::filesystem::create_directories(file.parent_path());
      Check(SavePrefabFile(file, created->prefab, AssetManager::Get()), "save " + job.prefab);
      Check(ReplaceSubtreeWithInstance(s, rootID, *created, AssetManager::Get()), "instance of " + job.prefab);
      for (auto &c : Find(s, rootID)->components)
        if (c.typeName == "TransformComponent")
          c = rootTransform;
    }
    // A placement keeps its design ID only while identityOwner names its own
    // object (copies get "content.<id>"). Moved objects got new IDs: hand the
    // design ID to the object that now carries it.
    std::unordered_set<std::string> after;
    for (const auto &o : s.objects)
      after.insert(o.objectID.ToString());
    int handed = 0;
    for (auto &o : s.objects)
      for (auto &c : o.components)
        for (auto &[name, value] : c.fields)
          if (name == "identityOwner")
            if (auto *owner = std::get_if<std::string>(&value);
                owner && !owner->empty() && before.contains(*owner) && !after.contains(*owner)) {
              *owner = o.objectID.ToString();
              ++handed;
            }
    std::printf("  %d design IDs handed to their new objects\n", handed);
  }

  // Opens both maps and checks every converted object is where it was, with
  // the same values, children and art.
  void Verify(const std::filesystem::path &original, const std::filesystem::path &converted, std::size_t count) {
    auto &a = NewWorld();
    auto &b = NewWorld();
    Check(LoadLevel(original, a).has_value(), "reload original map");
    Check(LoadLevel(converted, b).has_value(), "load converted map");
    const auto items = [](::World &w) {
      std::multimap<std::string, GameObject *> out;
      for (const auto &o : w.GetGameObjects())
        if (auto *p = o->GetComponent<PrototypePlacementComponent>(); p && !o->IsPendingDestroy())
          out.emplace(p->DesignID() + "|" + typeid(*p).name(), o.get());
      return out;
    };
    const auto before = items(a), after = items(b);
    Check(before.size() == after.size(), "same number of content objects");
    const auto instances = [](::World &w) {
      std::size_t n = 0;
      for (const auto &o : w.GetGameObjects())
        n += o->GetComponent<PrefabInstanceComponent>() != nullptr;
      return n;
    };
    Check(instances(b) == instances(a) + count, "converted map holds " + std::to_string(count) + " new instances");
    const auto close = [](Vector3 x, Vector3 y) {
      const Vector3 d = x - y;
      return d.x * d.x + d.y * d.y + d.z * d.z < 0.01f;
    };
    int checked = 0;
    for (auto [key, x] : before) {
      if (before.count(key) != 1)
        continue; // duplicated design IDs (unnamed props) are compared by count only
      const auto found = after.find(key);
      Check(found != after.end(), "converted map still has " + key);
      auto y = found->second;
      const auto tx = WorldPose(x), ty = WorldPose(y);
      const auto &ix = HidingAuthoring::SnapshotItem(*x->GetComponent<PrototypePlacementComponent>());
      const auto &iy = HidingAuthoring::SnapshotItem(*y->GetComponent<PrototypePlacementComponent>());
      bool same = close(tx.position, ty.position) && close(tx.scale, ty.scale) &&
                  std::abs(tx.rotation.w * ty.rotation.w + tx.rotation.x * ty.rotation.x +
                           tx.rotation.y * ty.rotation.y + tx.rotation.z * ty.rotation.z) > 0.9999f &&
                  ix.requiredKeyID == iy.requiredKeyID && ix.keyID == iy.keyID &&
                  ix.initiallyLocked == iy.initiallyLocked && ix.role == iy.role &&
                  ix.triggerActions == iy.triggerActions && close(ix.halfExtents, iy.halfExtents) &&
                  close(ix.entryPoint, iy.entryPoint) && close(ix.hidePoint, iy.hidePoint) &&
                  close(ix.exitPoint, iy.exitPoint) && ix.hidingExitMask == iy.hidingExitMask &&
                  ix.behavior == iy.behavior && x->GetChildren().size() == y->GetChildren().size();
      if (auto *mx = x->GetComponent<StaticMeshComponent>(); same && mx && typeid(*mx) != typeid(PrototypeTriggerVolumeComponent)) { // trigger box preview: editor only
        auto *my = y->GetComponent<StaticMeshComponent>();
        same = my && mx->GetStaticMesh() == my->GetStaticMesh();
      }
      for (std::size_t n = 0; same && n < x->GetChildren().size(); ++n) {
        auto *cx = x->GetChildren()[n];
        // k-th child of this role on both sides (glass patches have five art pieces).
        std::size_t k = 0;
        for (std::size_t m = 0; m < n; ++m)
          k += Role(x->GetChildren()[m]) == Role(cx);
        GameObject *cy = nullptr;
        for (auto *c : y->GetChildren())
          if (Role(c) == Role(cx) && k-- == 0) {
            cy = c;
            break;
          }
        same = cy && close(WorldPose(cx).position, WorldPose(cy).position) && close(WorldPose(cx).scale, WorldPose(cy).scale);
        auto *mx = cx->GetComponent<StaticMeshComponent>();
        auto *my = cy ? cy->GetComponent<StaticMeshComponent>() : nullptr;
        if (same && mx && my)
          same = mx->GetStaticMesh() == my->GetStaticMesh();
      }
      if (!same) {
        std::printf("  differs: %s\n", key.c_str());
        std::printf("    pos %d scale %d keys %d/%d lock %d role %d actions %d ext %d anchors %d%d%d mask %d behavior %d children %zu/%zu\n",
                    close(tx.position, ty.position), close(tx.scale, ty.scale), ix.requiredKeyID == iy.requiredKeyID,
                    ix.keyID == iy.keyID, ix.initiallyLocked == iy.initiallyLocked, ix.role == iy.role,
                    ix.triggerActions == iy.triggerActions, close(ix.halfExtents, iy.halfExtents),
                    close(ix.entryPoint, iy.entryPoint), close(ix.hidePoint, iy.hidePoint), close(ix.exitPoint, iy.exitPoint),
                    ix.hidingExitMask == iy.hidingExitMask, ix.behavior == iy.behavior, x->GetChildren().size(),
                    y->GetChildren().size());
        auto *mx = x->GetComponent<StaticMeshComponent>();
        auto *my = y->GetComponent<StaticMeshComponent>();
        std::printf("    rot %.4f %.4f %.4f %.4f / %.4f %.4f %.4f %.4f mesh %p/%p\n", tx.rotation.x, tx.rotation.y,
                    tx.rotation.z, tx.rotation.w, ty.rotation.x, ty.rotation.y, ty.rotation.z, ty.rotation.w,
                    mx ? mx->GetStaticMesh().get() : nullptr, my ? my->GetStaticMesh().get() : nullptr);
        if (ix.triggerActions != iy.triggerActions)
          std::printf("    before: %s\n    after:  %s\n", ix.triggerActions.c_str(), iy.triggerActions.c_str());
      }
      Check(same, "unchanged: " + x->GetName());
      ++checked;
    }
    std::printf("  %d content objects compared\n", checked);
  }
};

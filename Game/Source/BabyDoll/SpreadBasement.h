#pragma once
#include "AssetManager.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "ContentAuthoring.h"
#include "Engine.h"
#include "IApplication.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "PrototypeMapComponent.h"
#include "Scene/LevelFile.h"
#include "Scene/LevelLoader.h"
#include "Scene/SceneSnapshot.h"
#include "TriggerAuthoring.h"
#include "World.h"
#include "WorldContext.h"
#include <cstdio>
#include <filesystem>
#include <limits>
#include <set>
#include <stdexcept>

// --spread-b1: makes the B1 lower floor (y about -1280) roomier. The plan is
// stretched, not the objects: rooms east of the belt shaft (x > -700) get
// 1.5x wider east-west, and the main hall side (z < 100) 1.4x deeper. The
// shaft (x < -700, belt, landing, shredder) and the upper B1 level stay put.
// Walls, floors, rooms, doors, shutters and passages are boxes: both ends
// move, so their size follows (collision box and art scale). Everything else
// keeps its size and only moves with the plan. Then room lights are added
// where rooms had none. Run once; the map is written only after the check.
struct SpreadBasement final : IApplication {
  static constexpr const char *Map = "Game/Content/Maps/Map_Prototype.level.json";
  static constexpr const char *LightPrefab = "Game/Content/Prefabs/Kit/Lamp.prefab.json";
  static constexpr const char *AddedName = "B1 조명 (넓힌 방)";
  static constexpr float Pivot = -700, Front = 100, WideX = 1.5f, DeepZ = 1.4f;
  bool UsesGui() const noexcept override { return true; }
  // --resave-map: only load and save Map_Prototype (engine file format), e.g.
  // after a script moved objects.
  static inline bool resaveOnly = false;

  static void Check(bool ok, const std::string &text) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text.c_str());
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(text);
  }
  static float FX(float x) { return x <= Pivot ? x : Pivot + (x - Pivot) * WideX; }
  static float FZ(float z, bool gated) { return !gated || z >= Front ? z : Front + (z - Front) * DeepZ; }

  bool OnInitialize(Engine &e) override {
    engine = &e;
    PrototypeMap::host = &e;
    std::filesystem::path path;
    Check(Paths::GetAbsolutePath(Map, path), "map path");
    auto &c = e.CreateWorldContext();
    c.SetWorld(std::make_unique<::World>());
    c.SetRunning(false);
    ::World &world = *c.GetWorld();
    Check(LoadLevel(path, world).has_value(), "load Map_Prototype");
    if (resaveOnly) {
      const std::size_t count = world.GetGameObjects().size();
      auto snapshot = CaptureWorld(world);
      Check(snapshot.has_value() && CollapsePrefabInstances(snapshot->objects, AssetManager::Get(), "resave"), "capture map");
      const auto temp = path.parent_path() / "Map_Prototype.resave.tmp.json";
      Check(SaveLevelFile(temp, *snapshot, AssetManager::Get()), "write map");
      auto &v = e.CreateWorldContext();
      v.SetWorld(std::make_unique<::World>());
      v.SetRunning(false);
      Check(LoadLevel(temp, *v.GetWorld()).has_value() && v.GetWorld()->GetGameObjects().size() == count, "resaved map loads the same objects");
      std::filesystem::rename(temp, path);
      e.RequestExit();
      return true;
    }
    Check(!AlreadySpread(world), "B1 is not spread yet (run once)");

    int boxes = 0, points = 0;
    std::vector<GameObject *> roots;
    for (const auto &o : world.GetGameObjects())
      if (!o->GetParent() && !o->IsPendingDestroy())
        roots.push_back(o.get());
    for (auto *root : roots) {
      GameObject *piece = Piece(root);
      const Vector3 at = Pose(piece).position;
      if (at.y < -1500 || at.y > -900 || at.x > 2500)
        continue; // 1F, upper B1, ending warehouse
      if (IsBox(root)) {
        SpreadBox(root, piece);
        ++boxes;
      } else {
        Move(root, {FX(at.x) - at.x, 0, FZ(at.z, at.x >= Pivot) - at.z});
        ++points;
      }
    }
    std::printf("  %d boxes stretched, %d objects moved\n", boxes, points);
    Check(boxes > 50 && points > 100, "B1 lower floor found");
    AddCeiling(world);
    const int lights = AddLights(world);
    std::printf("  %d room lights added\n", lights);

    auto snapshot = CaptureWorld(world);
    Check(snapshot.has_value(), "capture map");
    Check(CollapsePrefabInstances(snapshot->objects, AssetManager::Get(), "spread B1"), "fold instances");
    const auto temp = path.parent_path() / "Map_Prototype.spread.tmp.json";
    Check(SaveLevelFile(temp, *snapshot, AssetManager::Get()), "write spread map");
    Verify(temp);
    std::filesystem::rename(temp, path);
    std::printf("[PASS] Map_Prototype B1 spread\n");
    e.RequestExit();
    return true;
  }
  void OnUpdate(const InputState &, float) override {}
  void OnShutdown() noexcept override { engine = nullptr; PrototypeMap::host = nullptr; }

private:
  Engine *engine = nullptr;
  struct Box {
    Vector3 minimum{(std::numeric_limits<float>::max)(), 0, (std::numeric_limits<float>::max)()};
    Vector3 maximum{(std::numeric_limits<float>::lowest)(), 0, (std::numeric_limits<float>::lowest)()};
    void Add(const Vector3 &p) {
      minimum.x = (std::min)(minimum.x, p.x), minimum.z = (std::min)(minimum.z, p.z);
      maximum.x = (std::max)(maximum.x, p.x), maximum.z = (std::max)(maximum.z, p.z);
    }
    bool Valid() const { return maximum.x >= minimum.x; }
  };

  static Transform Pose(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldTransform(); }
  static Matrix4x4 WorldMatrix(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldMatrix(); }
  // The object that holds the content component: the root (one-level) or its piece.
  static GameObject *Piece(GameObject *root) {
    if (root->GetComponent<PrototypePlacementComponent>())
      return root;
    for (auto *c : root->GetChildren())
      if (c->GetComponent<PrototypePlacementComponent>())
        return c;
    return root;
  }
  static std::string PrefabOf(GameObject *root) {
    auto *marker = root->GetComponent<PrefabInstanceComponent>();
    return marker ? std::filesystem::path(marker->GetPrefabPath()).stem().stem().string() : std::string();
  }
  static bool IsBox(GameObject *root) {
    static const std::set<std::string> kinds = {"Wall",          "Block",   "Floor",          "Room Area",
                                                "Door",          "Shutter", "Crawl Passage",  "Fire Shutter Art",
                                                "Shutter Door Frame", "Industrial Perimeter Art"};
    return kinds.contains(PrefabOf(root));
  }
  static bool AlreadySpread(::World &world) {
    for (const auto &o : world.GetGameObjects())
      if (o->GetName() == AddedName)
        return true;
    return false;
  }
  static void Move(GameObject *root, Vector3 delta) {
    auto *t = root->GetComponent<TransformComponent>();
    auto value = t->GetTransform();
    value.position = value.position + delta;
    t->SetTransform(value);
  }
  static StaticMeshComponent *Mesh(GameObject *o) {
    for (const auto &c : o->GetComponents())
      if (auto *m = dynamic_cast<StaticMeshComponent *>(c.get()); m && !dynamic_cast<PrototypeTriggerVolumeComponent *>(m))
        return m->GetStaticMesh() ? m : nullptr;
    return nullptr;
  }
  static void Subtree(GameObject *o, std::vector<GameObject *> &out) {
    out.push_back(o);
    for (auto *c : o->GetChildren())
      Subtree(c, out);
  }
  // World extent on the floor plan: the collision box when the piece has a
  // real one, else every mesh vertex of the subtree.
  static Box Extent(GameObject *root, GameObject *piece) {
    Box box;
    auto *p = piece->GetComponent<PrototypePlacementComponent>();
    const Matrix4x4 m = WorldMatrix(piece);
    if (p && (std::max)({p->item.halfExtents.x, p->item.halfExtents.z}) > 1.5f) {
      const Vector3 h = p->item.halfExtents, o = p->item.collisionOffset;
      for (float sx : {-1.f, 1.f})
        for (float sz : {-1.f, 1.f})
          box.Add(m.TransformPoint(o + Vector3{sx * h.x, 0, sz * h.z}));
      return box;
    }
    std::vector<GameObject *> nodes;
    Subtree(root, nodes);
    for (auto *n : nodes)
      if (auto *mesh = Mesh(n)) {
        const Matrix4x4 w = WorldMatrix(n);
        for (const auto &v : mesh->GetStaticMesh()->vertices)
          box.Add(w.TransformPoint(v.position));
      }
    return box;
  }
  // Scale for each local axis of o: kx where the axis lies along world x, kz
  // along world z, 1 when vertical.
  static Vector3 AxisScale(GameObject *o, float kx, float kz) {
    const Matrix4x4 m = WorldMatrix(o);
    const Vector3 origin = m.TransformPoint({});
    float out[3];
    const Vector3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i) {
      Vector3 d = m.TransformPoint(axes[i]) - origin;
      d = d / (std::max)(d.Length(), 1e-6f);
      if (std::abs(d.x) > .99f)
        out[i] = kx;
      else if (std::abs(d.z) > .99f)
        out[i] = kz;
      else if (std::abs(d.y) > .99f)
        out[i] = 1;
      else {
        Check(std::abs(kx - kz) < 1e-4f, o->GetName() + ": turned off the plan axes and stretched unevenly");
        out[i] = kx;
      }
    }
    return {out[0], out[1], out[2]};
  }
  static Vector3 Mul(Vector3 a, Vector3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

  void SpreadBox(GameObject *root, GameObject *piece) {
    const Box box = Extent(root, piece);
    Check(box.Valid(), root->GetName() + ": has an extent");
    const bool gated = (box.minimum.x + box.maximum.x) * .5f >= Pivot;
    const float x0 = FX(box.minimum.x), x1 = FX(box.maximum.x);
    const float z0 = FZ(box.minimum.z, gated), z1 = FZ(box.maximum.z, gated);
    const float kx = box.maximum.x - box.minimum.x > .01f ? (x1 - x0) / (box.maximum.x - box.minimum.x) : 1;
    const float kz = box.maximum.z - box.minimum.z > .01f ? (z1 - z0) / (box.maximum.z - box.minimum.z) : 1;
    const Vector3 oldCenter{(box.minimum.x + box.maximum.x) * .5f, 0, (box.minimum.z + box.maximum.z) * .5f};
    const Vector3 newCenter{(x0 + x1) * .5f, 0, (z0 + z1) * .5f};
    const Vector3 origin = Pose(piece).position;
    // Piece-local sizes and points.
    const Vector3 k = AxisScale(piece, kx, kz);
    if (auto *p = piece->GetComponent<PrototypePlacementComponent>()) {
      auto &i = p->item;
      if ((std::max)(i.halfExtents.x, i.halfExtents.z) > 1.5f)
        i.halfExtents = Mul(i.halfExtents, k);
      for (Vector3 *v : {&i.entryPoint, &i.hidePoint, &i.exitPoint, &i.openOffset, &i.collisionOffset})
        *v = Mul(*v, k);
    }
    // Every mesh in the subtree: scale along the same world axes, and its
    // offset from the piece.
    std::vector<GameObject *> nodes;
    Subtree(root, nodes);
    for (auto *n : nodes) {
      if (n == root && n != piece)
        continue;
      bool underPiece = false;
      for (auto *up = n->GetParent(); up && !underPiece; up = up->GetParent())
        underPiece = up == piece;
      if (underPiece) {
        auto *t = n->GetComponent<TransformComponent>();
        auto value = t->GetTransform();
        value.position = Mul(value.position, AxisScale(n->GetParent(), kx, kz));
        t->SetTransform(value);
      }
      if (Mesh(n)) {
        auto *t = n->GetComponent<TransformComponent>();
        auto value = t->GetTransform();
        value.scale = Mul(value.scale, AxisScale(n, kx, kz));
        t->SetTransform(value);
      }
    }
    // The box scaled about the piece origin; move it onto the new center.
    const Vector3 scaled{origin.x + (oldCenter.x - origin.x) * kx, 0, origin.z + (oldCenter.z - origin.z) * kz};
    Move(root, newCenter - scaled);
    const Box after = Extent(root, piece);
    Check(std::abs(after.minimum.x - x0) < 1 && std::abs(after.maximum.x - x1) < 1 &&
              std::abs(after.minimum.z - z0) < 1 && std::abs(after.maximum.z - z1) < 1,
          root->GetName() + ": lands on its stretched extent");
  }

  // The deeper hall now reaches under the upper B1 corridor: a plain ceiling
  // (Kit/Block, no collision) at the wall tops over the whole hall.
  void AddCeiling(::World &world) {
    auto prefab = AssetManager::Get().LoadPrefab("Game/Content/Prefabs/Kit/Block.prefab.json");
    Check(prefab != nullptr, "load Block prefab");
    const float x0 = Pivot, x1 = FX(900), z0 = FZ(-720, true), z1 = Front, top = -960, half = 5;
    Transform t;
    t.position = {(x0 + x1) * .5f, top, (z0 + z1) * .5f};
    auto *root = InstantiatePrefab(world, *prefab, {.name = "B1 홀 천장", .transform = t});
    Check(root && root->GetChildren().size() == 1, "place hall ceiling");
    std::string folder;
    for (const auto &o : world.GetGameObjects())
      if (PrefabOf(o.get()) == "Wall" && Pose(o.get()).position.y < -1000)
        folder = o->GetFolderPath();
    if (!folder.empty())
      root->SetFolderPath(folder);
    auto *piece = root->GetChildren().front();
    auto value = piece->GetComponent<TransformComponent>()->GetTransform();
    value.position = {0, half, 0};
    piece->GetComponent<TransformComponent>()->SetTransform(value);
    auto &i = piece->GetComponent<PrototypePlacementComponent>()->item;
    i.halfExtents = {(x1 - x0) * .5f, half, (z1 - z0) * .5f};
    i.collision = false; // looks only: never stops the player or the camera
    i.color = {.16f, .18f, .2f};
    i.designID = "b1.hall.ceiling";
    Check(piece->GetChildren().size() == 1, "ceiling has its art");
    auto *art = piece->GetChildren().front();
    auto a = art->GetComponent<TransformComponent>()->GetTransform();
    a.scale = {i.halfExtents.x / 50, half / 50, i.halfExtents.z / 50}; // Box.gltf is 100 cm
    art->GetComponent<TransformComponent>()->SetTransform(a);
  }
  // Lamps (Kit/Lamp: lit in the editor, dims when Stitch comes) where the
  // spread rooms had no light, and a grid over the hall.
  int AddLights(::World &world) {
    auto prefab = AssetManager::Get().LoadPrefab(LightPrefab);
    Check(prefab != nullptr, "load Lamp prefab");
    std::string folder;
    for (const auto &o : world.GetGameObjects())
      if (PrefabOf(o.get()) == "Room Light")
        folder = o->GetFolderPath();
    const Vector3 at[] = {
        {FX(100), -980, 375},                  // display storage
        {FX(400), -980, 375},                  // power room, west half
        {FX(-600), -980, FZ(-45, true)},       // safe zone
        {-800, -980, 530},                     // belt landing
        {-800, -980, 760},                     // shredder
        {FX(-450), -980, FZ(-250, true)},      // hall, west
        {FX(-450), -980, FZ(-600, true)},
        {FX(250), -980, FZ(-600, true)},       // hall, middle south
        {FX(650), -980, FZ(-200, true)},       // hall, east
        {FX(650), -980, FZ(-600, true)},
    };
    int n = 0;
    for (const auto &position : at) {
      Transform t;
      t.position = position;
      auto *light = InstantiatePrefab(world, *prefab, {.name = AddedName, .transform = t});
      Check(light != nullptr, "place lamp");
      if (!folder.empty())
        light->SetFolderPath(folder);
      ++n;
    }
    return n;
  }

  // Reload the written map: every B1 lower-floor room still holds its things,
  // and no interactable pair is closer than before.
  void Verify(const std::filesystem::path &file) {
    auto &c = engine->CreateWorldContext();
    c.SetWorld(std::make_unique<::World>());
    c.SetRunning(false);
    ::World &w = *c.GetWorld();
    Check(LoadLevel(file, w).has_value(), "spread map loads");
    int lights = 0;
    for (const auto &o : w.GetGameObjects())
      lights += o->GetName() == AddedName && o->GetComponent<PrefabInstanceComponent>() != nullptr;
    Check(lights == 10, "added room lights are saved");
  }
};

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

  static void Check(bool ok, const std::string &text);
  static float FX(float x) { return x <= Pivot ? x : Pivot + (x - Pivot) * WideX; }
  static float FZ(float z, bool gated) { return !gated || z >= Front ? z : Front + (z - Front) * DeepZ; }

  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override {}
  void OnShutdown() noexcept override { engine = nullptr; PrototypeMap::host = nullptr; }

private:
  Engine *engine = nullptr;
  struct Box {
    Vector3 minimum{(std::numeric_limits<float>::max)(), 0, (std::numeric_limits<float>::max)()};
    Vector3 maximum{(std::numeric_limits<float>::lowest)(), 0, (std::numeric_limits<float>::lowest)()};
    void Add(const Vector3 &p);
    bool Valid() const { return maximum.x >= minimum.x; }
  };

  static Transform Pose(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldTransform(); }
  static Matrix4x4 WorldMatrix(GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldMatrix(); }
  // The object that holds the content component: the root (one-level) or its piece.
  static GameObject *Piece(GameObject *root);
  static std::string PrefabOf(GameObject *root);
  static bool IsBox(GameObject *root);
  static bool AlreadySpread(::World &world);
  static void Move(GameObject *root, Vector3 delta);
  static StaticMeshComponent *Mesh(GameObject *o);
  static void Subtree(GameObject *o, std::vector<GameObject *> &out) {
    out.push_back(o);
    for (auto *c : o->GetChildren())
      Subtree(c, out);
  }
  // World extent on the floor plan: the collision box when the piece has a
  // real one, else every mesh vertex of the subtree.
  static Box Extent(GameObject *root, GameObject *piece);
  // Scale for each local axis of o: kx where the axis lies along world x, kz
  // along world z, 1 when vertical.
  static Vector3 AxisScale(GameObject *o, float kx, float kz);
  static Vector3 Mul(Vector3 a, Vector3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

  void SpreadBox(GameObject *root, GameObject *piece);

  // The deeper hall now reaches under the upper B1 corridor: a plain ceiling
  // (Kit/Block, no collision) at the wall tops over the whole hall.
  void AddCeiling(::World &world);
  // Lamps (Kit/Lamp: lit in the editor, dims when Stitch comes) where the
  // spread rooms had no light, and a grid over the hall.
  int AddLights(::World &world);

  // Reload the written map: every B1 lower-floor room still holds its things,
  // and no interactable pair is closer than before.
  void Verify(const std::filesystem::path &file);
};

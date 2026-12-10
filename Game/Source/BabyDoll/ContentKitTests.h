#pragma once
#include "AssetManager.h"
#include "Component/CameraComponent.h"
#include "BabyDollApplication.h"
#include "OrbitCameraComponent.h"
#include "ScenarioOverlapTriggers.h"
#include "ContentAuthoring.h"
#include "ContentSceneState.h"
#include "EditorSelection.h"
#include "EditorViewport.h"
#include "EditorVisibility.h"
#include "EditorWorldSession.h"
#include "GameRig.h"
#include "ObjectSoundAuthoring.h"
#include "ThirdPersonCameraAuthoring.h"
#include "Paths.h"
#include "PatrolRouteAuthoring.h"
#include "Prefab/Prefab.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "Scene/SceneSnapshot.h"
#include "Scene/SnapshotJson.h"
#include "WorldContext.h"
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <tuple>
#include <stdexcept>
#include <unordered_set>

// The reusable content kit: prefabs under Game/Content/Prefabs/Kit.
//  --export-content-prefabs  writes the kit from Map_Prototype (actors, features).
//  --component-map-test      builds a new map only from kit prefabs and content
//                            components, plays it, and checks that only the
//                            configured character visual/anchor is generated
//                            and the placed features work.
struct ContentKitTests final : IApplication {
  static constexpr const char *Folder = "Game/Content/Prefabs/Kit/";
  // --play-map-test=<map>: open any map instead of Map_Overview and walk.
  static inline std::string playMap;
  // --hide-camera-test: enter Map_Overview's hiding spot and capture the camera.
  static inline bool hideCamera = false;
  // --view-at=x,y,z,yaw[;...]: with --play-map-test, stand the player at each
  // point facing yaw and save the game view as Intermediate/PlayMapView_<n>.rgba.
  static inline std::vector<std::array<float, 4>> views;
  static inline bool viewPower = false; // --view-power: B1 views with facility power on
  std::size_t view = 0;
  // The first view waits out the map intro (about 9 s), then each view
  // teleports on frame 0 and reads back on frame 20.
  void StandAtView() { captureFrame = view == 0 ? -620 : 0; }
  // --crawl-capture=<passage>,<0|1>: with --play-map-test, crawl that passage
  // (1 = from its far mouth) the way a player does (stand at the mouth, press
  // T) and save the game view every 8 frames, from the approach until 150
  // frames after standing up, as Intermediate/Crawl_<n>.rgba.
  static inline int crawlCapture = -1;
  static inline bool crawlReverse = false;
  int crawlFrame = 0, crawlShots = 0, crawlAfter = 0, crawlPending = 0;
  bool crawlBegan = false;
  void CrawlCapture();
  void TeleportToView();
  // --export-kit-variants: write only the variant / set prefabs (built from the
  // kit prefabs) into the editor's prefab folder.
  static inline bool variantsOnly = false;
  static constexpr const char *VariantFolder = "Game/Content/Prefabs/Common/";
  // The player character sits in the editor's shared prefab folder.
  static constexpr const char *PlayerPrefab = "Game/Content/Prefabs/Characters/Player.prefab.json";
  explicit ContentKitTests(bool exportMode, bool overviewMode = false);
  bool UsesGui() const noexcept override { return true; }

  static void Check(bool ok, const char *text);

  bool OnInitialize(Engine &e) override;
  // --overview-map-test: Play Map_Overview and walk forward with foot steps.
  void WalkOverview();
  // --play-map-test: crawl every placed passage from both mouths and check the player stands up on the far side.
  void CrawlEveryPassage();
  // Reads back the runner's game view and saves it to Intermediate/PlayMapView.rgba.
  void CaptureView();

  // ---------------------------------------------------------------- export
  void SavePrefab(World &world, GameObject &root, const std::string &name, std::string relative = {});
  // Moves a placed object to the origin (the Edit World is never saved here).
  static void AtOrigin(GameObject &root);
  template <typename T> GameObject *First(World &world) {
    for (const auto &o : world.GetGameObjects())
      if (o->GetComponent<T>() && !o->GetParent())
        return o.get();
    return nullptr;
  }
  GameObject *Child(World &world, GameObject *parent, const std::string &name, Vector3 position = {});
  GameObject *Box(World &world, GameObject *parent, const std::string &name, Vector3 scale);
  void Export();

  // ------------------------------------------------------------- variants
  // Variants and sets nest the kit prefabs and change only values, so a fix in
  // a kit prefab reaches every variant. Written to the editor's prefab folder.
  static PrototypePlacementComponent &Feature(GameObject *root);
  // Reshapes the kit hiding spot: box, anchors, exits, and its art to match.
  static void ShapeHiding(GameObject *root, Vector3 half, float reach, int exitMask, bool entrySideOnly);
  // Resizes a kit piece: its box, its art by the same ratio, and its height
  // above the root (half height: stands on the floor; a floor stays at 0).
  static PrototypePlacementComponent &Resize(GameObject *root, Vector3 half);
  // Height Play stands a kit piece above its floor-level root.
  static float LiftOf(const ContentItem &i);
  static void Turn(GameObject *o, float yaw);
  struct Variant {
    const char *folder, *file;
  };
  static const std::vector<Variant> Variants;
  static std::string VariantPath(const Variant &v) {
    return std::string(VariantFolder) + v.folder + "/" + v.file + ".prefab.json";
  }
  void ExportVariants();

  // ------------------------------------------------------------- new map
  static GameObject *Place(World &world, const std::string &prefab, const std::string &name, Vector3 position);
  // The first object under root (or root) that carries a content component.
  static GameObject *Piece(GameObject *root);
  static GameObject *Named(World &world, const std::string &name);
  // True when the type's Inspector shows the field (saved or as its view).
  static bool Shown(const char *type, const std::string &field);
  // Each content component shows only its own fields; files keep the names.
  static void CheckInspectorViews();
  template <typename T> static GameObject *PieceOf(GameObject *root) {
    if (!root)
      return nullptr;
    if (root->GetComponent<T>())
      return root;
    for (auto *child : root->GetChildren())
      if (auto *found = PieceOf<T>(child))
        return found;
    return nullptr;
  }
  // Where each variant (Variants index) is dropped in the kit map. The
  // door-and-key set (index 1) is dropped twice separately.
  static const std::vector<std::pair<std::size_t, Vector3>> VariantSpots;
  static const std::vector<std::string> Drops;
  // Phase 2 kit pieces, in a column at x 1700 (the checkpoint is placed apart).
  static const std::vector<std::string> Drops2;
  static constexpr Vector3 CheckpointSpot{1700, 0, -600};
  // Phase 3 kit pieces. The sound kits are floor-level points.
  static const std::vector<std::pair<std::string, Vector3>> Drops3;
  void BuildMap();

  void OnUpdate(const InputState &, float) override;

  // Like the editor: advance the Play session after the World update, in the GUI pass.
  void OnGui() override;
  // Release Play, the session and the pump target while the renderer is alive.
  void OnShutdown() noexcept override;

  bool exporting = false, overview = false, done = false;
  int captureFrame = -1000; // -1000: no capture running
  int frame = 0;
  Vector3 startPosition{0, 0, -500}, triggerPosition{500, 0, -500};
  ObjectID doorObject;
  std::vector<ObjectID> dropPieces, drop2Pieces;
  ObjectID checkpointPiece;
  std::map<std::size_t, std::vector<ObjectID>> variantAll; // Variants index -> all its content pieces
  std::map<std::string, ObjectID> drop3Pieces;
  std::vector<std::array<ObjectID, 3>> roomSets; // room, shutter, panel
  std::map<std::size_t, ObjectID> variantPieces; // Variants index -> its first content piece
  ObjectID switchPiece;                          // the switch in the door-switch set
  std::vector<std::pair<ObjectID, ObjectID>> setPieces; // door, key
  std::filesystem::path mapPath;
  std::unordered_set<ObjectID> authored;
  Engine *engine = nullptr;
  WorldContext *edit = nullptr;
  WorldContext *play = nullptr;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> editor;
  EditorSelection selection;
  EditorVisibility visibility;
  TextureRenderTarget2D pumpTarget;
};

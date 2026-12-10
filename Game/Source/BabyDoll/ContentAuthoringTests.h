#pragma once
#include "ContentAuthoring.h"
#include "ObjectSoundAuthoring.h"
#include "PatrolRouteAuthoring.h"
#include "StoryIDs.h"
#include "Scene/SnapshotJson.h"
#include "TriggerAuthoringTests.h"

struct ContentAuthoringTests final : IApplication {
  TriggerAuthoringTests fixture;
  int frame = 0, genericChecks = 0;
  bool starting = false, genericPhase = false, genericReady = false,
       genericGuiDrawn = false;
  std::string switchID, cloneSwitchID, cloneDoorID, cloneListenerID;
  ObjectID switchObject, settingsObject, selectedStep;
  static void Check(bool ok, const char *text) {
    LevelScenarioTests::Check(ok, text);
  }
  World &Edit() { return *fixture.edit->GetWorld(); }
  static const FieldInfo<Component> &Field(const Component &c, const char *name);
  static GameRulesComponent *Settings(World &w);
  static GameObject *Find(World &w, const std::string &id);
  template <class T>
  T *Add(const char *name, Vector3 position, const std::string &id = {}) {
    Transform t;
    t.position = position;
    auto *object = Edit().CreateGameObject(name, t);
    auto c = std::make_unique<T>();
    auto *p = c.get();
    p->item.designID = id;
    object->AddComponent(std::move(c));
    return p;
  }
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  void OpenGenericMap();
  // Inspector action "art from prefab": an instance whose art mesh and art
  // transform were changed takes the prefab's again; "every instance" reaches
  // the others of that prefab; gameplay values stay.
  static void CheckArtFromPrefab(World &w);
  // Placed sound rows: the radio's Loop rows are collected from the map, and an
  // object's own event row replaces the shared JSON rule only for that object.
  static void CheckObjectSounds(BabyDollApplication &a);
  // Space/Enter during a locked cutscene ends it in one tick with the same
  // story result: later steps run, Stitch walks to the move goal, no noise.
  static void CheckCutsceneSkip(BabyDollApplication &a);
  // The placed B1 route returns its child points in order with its own wait.
  static void CheckPatrolRoute(BabyDollApplication &a);
  static void CheckInteractionBoxes(BabyDollApplication &a);
  // The prompt's target (usable / grey preview) is outlined through its placed
  // function object's art mesh; no prompt means no outline.
  static void CheckInteractionHighlight(BabyDollApplication &a);
  static void CheckCrawlInteractions(BabyDollApplication &a);
  static void CheckPushOutRootMotion(BabyDollApplication &a);
  static void CheckWidgetMenus(BabyDollApplication &a);
  static void CheckPlayerSettingsIO();
  static void CheckTableExitRecovery(BabyDollApplication &a);
  // Map overrides must name fields their prefab stores (else a save drops them).
  static void CheckPrefabOverrideFields();
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};

#pragma once
#include "LevelScenarioGuideTests.h"
#include "Panels/InspectorPanel.h"
#include "SelectionHighlight.h"
#include "TriggerAuthoring.h"
#include <fstream>

struct TriggerAuthoringTests final : IApplication {
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  std::unique_ptr<EditorWorldSession> session;
  InspectorPanel inspector;
  TextureRenderTarget2D target;
  ObjectID selected;
  int frame = 0;
  bool starting = false, finished = false;
  struct View final : Viewport {
    EditorSelection *selection = nullptr;
    bool BuildSceneView(SceneView &v) override {
      auto *o = selection->GetSelectedGameObject();
      if (!o)
        return false;
      auto p = o->GetComponent<TransformComponent>()->GetWorldPosition();
      v.camera.position = p + Vector3{550, 700, -850};
      auto d = p - v.camera.position;
      v.camera.rotation = Quaternion::CreateFromEulerAngles(
          {std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
           std::atan2(d.x, d.z) * 57.2957795f, 0});
      v.camera.verticalFovDegrees = 55;
      v.camera.nearClipDistance = 5;
      v.camera.farClipDistance = 10000;
      for (const auto &obj : o->GetWorld().GetGameObjects())
        if (obj.get() != o)
          v.hiddenGameObjects.insert(obj.get());
      AppendSelectionHighlight(*selection, v.debugDraws);
      return true;
    }
  };
  static void Check(bool value, const char *text) {
    LevelScenarioTests::Check(value, text);
  }
  static PrototypeTriggerVolumeComponent *Find(World &w, const char *id) {
    for (const auto &o : w.GetGameObjects())
      if (auto *p = o->GetComponent<PrototypePlacementComponent>();
          p && p->item.designID == id)
        return o->GetComponent<PrototypeTriggerVolumeComponent>();
    return nullptr;
  }
  static const ComponentFieldInfo &Field(const char *name) {
    PrototypeTriggerVolumeComponent prototype;
    const auto *t = ComponentTypeRegistry::Get().Find(prototype);
    for (const auto &f : t->fields)
      if (f.name == name)
        return f;
    throw std::runtime_error("missing authoring field");
  }
  static void CheckRuntimeOverlaps(BabyDollApplication &a) {
    auto &s = *a.levelScenario;
    auto item = std::find_if(a.contentScene->document.items.begin(),
                            a.contentScene->document.items.end(),
                            [](const auto &i) { return i.designID == "TRG01_02"; });
    const auto original = *item;
    s.cut = s.ride = 0;
    s.runs.clear();
    s.inside.clear();
    s.fired.clear();
    s.flags["power"] = false;
    const Vector3 center = item->transform.position;
    const Vector3 outside = center + Vector3{2000, 0, 0};
    const auto tick = [&](Vector3 p) {
      a.player->Teleport(p);
      a.scenarioOverlaps->MovePlayer(p);
      Check(a.world->GetPhysicsScene().Update(1.f / 60), "engine sensor physics step");
      PrototypeCommand command;
      a.StepScenario(command, 1.f / 120);
    };
    tick(outside);
    tick(center);
    Check(a.scenarioOverlaps->Contains(item->designID) && s.inside.contains(item->designID),
          "real BeginOverlap reaches edited trigger volume");
    Check(!s.fired.contains(item->designID), "entry condition still rejects missing power");
    s.flags["power"] = true;
    tick(center);
    Check(!s.fired.contains(item->designID), "condition changes while inside do not synthesize entry");
    tick(outside);
    Check(!a.scenarioOverlaps->Contains(item->designID) && !s.inside.contains(item->designID),
          "real EndOverlap releases trigger entry state");
    tick(center);
    tick(center);
    Check(s.Flag("authoring.test") && s.fired.contains(item->designID),
          "overlap entry executes unchanged authored condition and action lines");
    s.flags["authoring.test"] = false;
    tick(outside); tick(center); tick(center);
    Check(!s.Flag("authoring.test"), "one-shot script does not repeat after reentry");
    item->triggerOnce = false;
    tick(outside); tick(center); tick(center);
    Check(s.Flag("authoring.test"), "repeatable script executes on reentry");
    s.flags["authoring.test"] = false;
    tick(center);
    Check(!s.Flag("authoring.test"), "persistent overlap never repeats every tick");
    tick(outside);
    s.cut = 1;
    tick(center);
    Check(!s.inside.contains(item->designID), "cutscene defers overlap consumption");
    s.cut = 0;
    tick(center); tick(center);
    Check(s.Flag("authoring.test"), "overlap present at cutscene end is consumed once");
    auto target = std::find_if(a.contentScene->document.items.begin(),
                              a.contentScene->document.items.end(),
                              [](const auto &i) { return i.designID == "pamphlet"; });
    const auto originalTarget = *target;
    item->triggerTarget = target->designID;
    target->triggerCondition = "target.ready";
    target->triggerActions = "flag|overlap.target|1";
    target->triggerOnce = true;
    tick(outside); tick(center); tick(center);
    Check(!s.Flag("overlap.target"), "target script condition also gates overlap actions");
    s.flags["target.ready"] = true;
    tick(outside); tick(center); tick(center);
    Check(s.Flag("overlap.target") && s.fired.contains(target->designID),
          "entry dispatches only its designated script and records target one-shot state");
    s.flags["overlap.target"] = false;
    tick(outside); tick(center); tick(center);
    Check(!s.Flag("overlap.target"), "target script retains its own one-shot restriction");
    *target = originalTarget;
    item->triggerTarget.clear();
    s.flags["authoring.test"] = false;
    tick(outside);
    s.chapter = 2;
    tick(center); tick(center);
    Check(!s.Flag("authoring.test"), "chapter filter still excludes first-floor trigger");
    *item = original;
  }
  static void CheckSensorGeometry(World &world) {
    ContentDocument document;
    ContentItem item;
    item.designID = "overlap.geometry.a";
    item.triggerEvent = "enter";
    item.halfExtents = {100, 40, 30};
    item.transform.position = {20000, 20000, 20000};
    item.transform.rotation = Quaternion::CreateFromEulerAngles({0, 90, 0});
    item.transform.scale = {2, 1, -1};
    document.items.push_back(item);
    item.designID = "overlap.geometry.b";
    document.items.push_back(item);
    const auto sample = [&](ScenarioOverlapTriggers &overlaps, Vector3 p) {
      overlaps.MovePlayer(p);
      Check(world.GetPhysicsScene().Update(1.f / 60), "real geometry physics step");
    };
    {
      ScenarioOverlapTriggers overlaps(world);
      Check(overlaps.Initialize(document, item.transform.position + Vector3{1000, 0, 0}),
            "create runtime sensors from rotated and scaled authored transforms");
      sample(overlaps, item.transform.position + Vector3{0, 0, 180});
      Check(overlaps.Contains(document.items[0].designID) && overlaps.Contains(item.designID),
            "overlapping rotated volumes independently report BeginOverlap");
      sample(overlaps, item.transform.position + Vector3{60, 0, 0});
      Check(!overlaps.Contains(item.designID), "rotated narrow axis rejects outside player origin");
      sample(overlaps, item.transform.position + Vector3{0, 60, 0});
      Check(!overlaps.Contains(item.designID), "authored vertical extent remains authoritative");
    }
    ScenarioOverlapTriggers restarted(world);
    Check(restarted.Initialize(document, item.transform.position), "recreate overlap session safely");
    sample(restarted, item.transform.position);
    Check(restarted.Contains(item.designID), "new session gets fresh contacts after sensor teardown");
  }
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override {
    engine = &e;
    PrototypeMap::host = &e;
    edit = &e.CreateWorldContext();
    play = &e.CreateWorldContext();
    session = std::make_unique<EditorWorldSession>(*edit, *play);
    std::filesystem::path source, temp;
    Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json",
                           source);
    Paths::GetAbsolutePath("Intermediate/TriggerAuthoring_Test.level.json",
                           temp);
    std::filesystem::copy_file(
        source, temp, std::filesystem::copy_options::overwrite_existing);
    Check(session->OpenLevel(temp, selection),
          "open disposable copy of actual Map_Prototype");
    if (auto *font = ImGui::GetIO().Fonts->AddFontFromFileTTF(
            "C:/Windows/Fonts/malgun.ttf"))
      ImGui::GetIO().FontDefault = font;
    TriggerAuthoring::show = true;
    TriggerAuthoring::showEvents = false;
    TriggerAuthoring::floorFilter = 0;
    TriggerAuthoring::RefreshAll();
    auto *c = Find(*edit->GetWorld(), "TRG01_02");
    Check(c && c->GetStaticMesh(),
          "enter trigger has root-owned selectable 3D frame");
    selected = c->GetGameObject()->GetObjectID();
    selection.Select(c->GetGameObject());
    Check(target.Initialize(L"BabyDoll.TriggerAuthoring.Test", 900, 650),
          "authoring render target");
    auto view = std::make_unique<View>();
    view->selection = &selection;
    view->SetWorldContext(edit);
    view->SetRenderTarget(&target);
    e.AddViewport(std::move(view));
    return true;
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    TriggerAuthoring::RefreshAll();
    if (starting) {
      if (!play->GetWorld()->HasBegunPlay())
        return;
      for (auto *c : TriggerAuthoring::volumes)
        if (&c->GetGameObject()->GetWorld() == play->GetWorld())
          Check(!c->GetStaticMesh(),
                "Play clone never renders authoring frame");
      Check(PrototypeMap::active != nullptr, "native Play component begins");
      PrototypeMap::active->Prepare();
      Check(PrototypeMap::active->IsReady(),
            "game session initializes with authoring components present");
      auto &a = *PrototypeMap::active->GetSession();
      auto *item = a.levelScenario->Find("TRG01_02");
      Check(item && std::abs(item->halfExtents.x * item->transform.scale.x -
                             180) < .01f,
            "edited full size reaches actual gameplay half extents");
      Check(item->triggerCondition == "power,!chasing" &&
                item->triggerActions ==
                    "say|editor test\nflag|authoring.test|1",
            "edited condition/action lines reach actual gameplay data");
      Check(a.ScenarioContains(*item, item->transform.position) &&
                !a.ScenarioContains(*item, item->transform.position +
                                               Vector3{181, 0, 0}),
            "game trigger containment uses the edited visual boundary");
      Check(!a.ScenarioCondition(item->triggerCondition),
            "edited condition rejects missing power in Play");
      a.levelScenario->flags["power"] = true;
      Check(a.ScenarioCondition(item->triggerCondition),
            "edited condition accepts power when not chasing");
      CheckSensorGeometry(*a.world);
      CheckRuntimeOverlaps(a);
      session->StopPlay(selection);
      TriggerAuthoring::RefreshAll();
      Check(Find(*edit->GetWorld(), "TRG01_02")->GetStaticMesh() != nullptr,
            "Stop restores edit frame without runtime flag leakage");
      Check(!session->HasUnsavedChanges(),
            "Play and preview changes never dirty saved edit map");
      finished = true;
      engine->RequestExit();
      return;
    }
    if (frame == 2) {
      auto *c = Find(*edit->GetWorld(), "TRG01_02");
      auto original = c->Size();
      auto pos = c->Position();
      DebugDrawList highlight;
      AppendSelectionHighlight(selection, highlight);
      Check(std::any_of(highlight.meshOutlines.begin(),
                        highlight.meshOutlines.end(),
                        [&](auto &m) { return m.component == c; }),
            "stock editor selection highlight includes root trigger frame");
      auto mesh = c->GetStaticMesh();
      Check(Field("fullSizeCm").set(*c, Vector3{360, 240, 420}),
            "Inspector full-size alias edits canonical trigger half extents");
      Check(!Field("fullSizeCm").set(*c, Vector3{0, 240, 420}) &&
                std::abs(c->Size().x - 360) < .01f,
            "invalid size is rejected without altering the trigger");
      Check(c->GetStaticMesh() == mesh &&
                std::abs(c->GetGameObject()
                             ->GetComponent<TransformComponent>()
                             ->GetScale()
                             .x -
                         3.6f) < .01f,
            "shared frame follows Inspector size without generating unsavable "
            "assets");
      Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
      for (auto v : c->GetStaticMesh()->vertices) {
        v.position = c->GetGameObject()
                         ->GetComponent<TransformComponent>()
                         ->GetWorldMatrix()
                         .TransformPoint(v.position) -
                     c->GetGameObject()
                         ->GetComponent<TransformComponent>()
                         ->GetWorldPosition();
        lo = {(std::min)(lo.x, v.position.x), (std::min)(lo.y, v.position.y),
              (std::min)(lo.z, v.position.z)};
        hi = {(std::max)(hi.x, v.position.x), (std::max)(hi.y, v.position.y),
              (std::max)(hi.z, v.position.z)};
      }
      Check((hi - Vector3{180, 120, 210}).Length() < .01f &&
                (lo + Vector3{180, 120, 210}).Length() < .01f,
            "visible frame bounds exactly match all three trigger extents");
      Check(Field("centerCm").set(*c, pos + Vector3{30, 0, 20}),
            "Inspector position alias edits Transform");
      ComponentFieldList conditions;
      conditions.elements = {std::string("power"), std::string("!chasing")};
      ComponentFieldList actions;
      actions.elements = {std::string("say|editor test"),
                          std::string("flag|authoring.test|1")};
      ComponentFieldList blank;
      blank.elements = {std::string("power"), std::string("")};
      Check(Field("conditionLines").set(*c, blank) &&
                std::get<ComponentFieldList>(*Field("conditionLines").get(*c))
                        .elements.size() == 2,
            "condition list preserves new empty row for native plus-button "
            "editing");
      Check(
          Field("actionLines").set(*c, blank) &&
              std::get<ComponentFieldList>(*Field("actionLines").get(*c))
                      .elements.size() == 2,
          "action list preserves new empty row for native plus-button editing");
      Check(Field("conditionLines").set(*c, conditions) &&
                Field("actionLines").set(*c, actions),
            "editable condition/action lists update canonical DSL");
      Check(c->Conditions().size() == 2 && c->Actions().size() == 2,
            "selected trigger provides decoded conditions and ordered actions");
      session->NotifyWorldModified(*edit->GetWorld());
      session->RecordUndoState();
      Check(session->HasUnsavedChanges(),
            "authoring edits participate in stock dirty tracking");
      Check(session->Undo(selection),
            "stock Undo accepts trigger authoring edits");
      TriggerAuthoring::RefreshAll();
      c = Find(*edit->GetWorld(), "TRG01_02");
      Check((c->Size() - original).Length() < .01f &&
                (c->Position() - pos).Length() < .01f,
            "Undo restores trigger shape and pose");
      Check(session->Redo(selection),
            "stock Redo accepts trigger authoring edits");
      TriggerAuthoring::RefreshAll();
      c = Find(*edit->GetWorld(), "TRG01_02");
      Check(std::abs(c->Size().x - 360) < .01f, "Redo restores new frame size");
      auto capture = CaptureWorld(*edit->GetWorld());
      Check(capture.has_value(),
            "generated preview meshes never prevent native snapshots");
      for (auto &o : capture->objects)
        for (auto &component : o.components)
          if (component.typeName == "PrototypeTriggerVolumeComponent")
            Check(component.fields.size() == 3,
                  "snapshot saves file-backed preview assets and setting, "
                  "never transient editing aliases");
      Check(session->SaveLevel(), "native Save writes edited test map");
      auto path = session->GetLevelPath();
      Check(session->OpenLevel(path, selection),
            "native reload reads edited trigger map");
      TriggerAuthoring::RefreshAll();
      c = Find(*edit->GetWorld(), "TRG01_02");
      selection.Select(c->GetGameObject());
      Check(std::abs(c->Size().x - 360) < .01f && c->GetStaticMesh() != nullptr,
            "reload restores saved size and regenerates frame");
      auto *event = Find(*edit->GetWorld(), "TRG01_04");
      Check(!event->GetStaticMesh() &&
                event->RegionNote().find("발동 범위") != std::string::npos,
            "event triggers are distinguished from actual spatial volumes");
      TriggerAuthoring::floorFilter = 2;
      TriggerAuthoring::RefreshAll();
      Check(!c->GetStaticMesh() &&
                Find(*edit->GetWorld(), "TRG02_01")->GetStaticMesh() == nullptr,
            "floor filter hides 1F frames and preserves event filtering");
      TriggerAuthoring::floorFilter = 0;
      TriggerAuthoring::showEvents = true;
      TriggerAuthoring::RefreshAll();
      Check(event->GetStaticMesh() != nullptr,
            "event marker preview can be enabled explicitly");
      TriggerAuthoring::showEvents = false;
      TriggerAuthoring::RefreshAll();
    }
    if (frame == 8) {
      Hakko::DataHub::RTB_ReadbackTexture r{};
      r.texId = target.FindTextureID();
      Hakko::DataHub::SendRTB(r);
    }
    if (frame > 8)
      for (auto &r : Hakko::DataHub::ReadbackResultList)
        if (r.texId == target.FindTextureID() &&
            r.rawData.size() == 900 * 650 * 4) {
          std::filesystem::path path;
          Paths::GetAbsolutePath("Intermediate/TriggerAuthoring_Frame.rgba",
                                 path);
          std::ofstream out(path, std::ios::binary);
          out.write(reinterpret_cast<const char *>(r.rawData.data()),
                    r.rawData.size());
          out.close();
          Check(session->StartPlay(selection),
                "native Play clones edited trigger map");
          starting = true;
          return;
        }
    if (frame > 200)
      throw std::runtime_error("trigger authoring readback timeout");
  }
  void OnGui() override {
    if (starting)
      return;
    ImGui::SetNextWindowPos({0, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({650, 720}, ImGuiCond_Always);
    inspector.Draw(selection);
    ImGui::SetNextWindowPos({660, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({610, 710}, ImGuiCond_Always);
    TriggerAuthoring::DrawPanel();
    if (frame == 5) {
      ImGui::Begin("BabyDoll 트리거 표시 (F7)");
      LevelScenarioGuideTests::Dump("TriggerAuthoring_Info",
                                    {ImGui::GetWindowDrawList()});
      ImGui::End();
      Check(TriggerAuthoring::inspected &&
                TriggerAuthoring::inspectedFrame == ImGui::GetFrameCount(),
            "stock Inspector selection supplies current trigger detail view");
    }
  }
  void OnShutdown() noexcept override {
    if (session) {
      session->StopPlay(selection);
      session.reset();
    }
    selection.SetWorld(nullptr);
    target.Shutdown();
    PrototypeMap::active = nullptr;
    PrototypeMap::host = nullptr;
  }
};

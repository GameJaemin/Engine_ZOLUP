#pragma once
#include "HidingAuthoring.h"
#include "TriggerAuthoringTests.h"

struct HidingAuthoringTests final : IApplication {
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  std::unique_ptr<EditorWorldSession> session;
  InspectorPanel inspector;
  TextureRenderTarget2D target;
  int frame = 0;
  bool starting = false, finished = false;
  Vector3 savedEntry, savedHide, savedExit;
  static void Check(bool ok, const char *text) {
    LevelScenarioTests::Check(ok, text);
  }
  static GameObject *Find(World &w) {
    for (auto &o : w.GetGameObjects())
      if (auto *p = o->GetComponent<PrototypePlacementComponent>();
          p && p->item.designID == "L1:lv7ns26lrwbqc")
        return o.get();
    throw std::runtime_error("missing actual staff dining table");
  }
  static const ComponentFieldInfo &Field(const Component &c, const char *name) {
    // Typed content components (e.g. HidingContentComponent) inherit the
    // placement fields, so look the field up through the parent chain.
    if (auto *t = ComponentTypeRegistry::Get().Find(c))
      if (auto *f = ComponentTypeRegistry::FindField(*t, name))
        return *f;
    throw std::runtime_error(std::string("missing hiding authoring field: ") + name);
  }
  struct View final : Viewport {
    EditorSelection *selection = nullptr;
    bool BuildSceneView(SceneView &v) override {
      auto *selected = selection->GetSelectedGameObject();
      if (!selected)
        return false;
      auto *root = selected->GetComponent<PrototypeHidingAnchorComponent>()
                       ? selected->GetParent()
                       : selected;
      auto p = root->GetComponent<TransformComponent>()->GetWorldPosition();
      v.camera.position = p + Vector3{250, 330, -440};
      auto d = p - v.camera.position;
      v.camera.rotation = Quaternion::CreateFromEulerAngles(
          {std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
           std::atan2(d.x, d.z) * 57.2957795f, 0});
      v.camera.verticalFovDegrees = 55;
      v.camera.nearClipDistance = 5;
      v.camera.farClipDistance = 10000;
      for (const auto &o : root->GetWorld().GetGameObjects()) {
        auto *n = o.get();
        while (n && n != root)
          n = n->GetParent();
        if (n != root)
          v.hiddenGameObjects.insert(o.get());
      }
      AppendSelectionHighlight(*selection, v.debugDraws);
      return true;
    }
  };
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
    Paths::GetAbsolutePath("Intermediate/HidingAuthoring_Test.level.json",
                           temp);
    std::filesystem::copy_file(
        source, temp, std::filesystem::copy_options::overwrite_existing);
    Check(session->OpenLevel(temp, selection),
          "open disposable Map_Prototype hiding authoring copy");
    if (auto *f = ImGui::GetIO().Fonts->AddFontFromFileTTF(
            "C:/Windows/Fonts/malgun.ttf"))
      ImGui::GetIO().FontDefault = f;
    HidingAuthoring::show = true;
    HidingAuthoring::floorFilter = 0;
    HidingAuthoring::RefreshAll();
    auto *root = Find(*edit->GetWorld());
    selection.Select(root);
    Check(root->GetComponent<PrototypeHidingAuthoringComponent>()->Ready(),
          "staff table has all three selectable anchor children");
    Check(target.Initialize(L"BabyDoll.HidingAuthoring.Test", 900, 650),
          "hiding authoring native render target");
    auto view = std::make_unique<View>();
    view->selection = &selection;
    view->SetWorldContext(edit);
    view->SetRenderTarget(&target);
    e.AddViewport(std::move(view));
    return true;
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    HidingAuthoring::RefreshAll();
    if (starting) {
      if (!play->GetWorld()->HasBegunPlay())
        return;
      for (auto *a : HidingAuthoring::anchors)
        if (&a->GetGameObject()->GetWorld() == play->GetWorld())
          Check(!a->GetStaticMesh(),
                "Play clone hides editor position markers");
      Check(PrototypeMap::active != nullptr,
            "native Play session starts with hiding markers");
      PrototypeMap::active->Prepare();
      Check(PrototypeMap::active->IsReady(),
            "native game initializes with edited hiding points");
      auto &game = *PrototypeMap::active->GetSession();
      auto *binding = game.ScenarioBinding("L1:lv7ns26lrwbqc");
      Check(binding && binding->table >= 0,
            "edited staff table enters actual runtime binding");
      auto &i = binding->item;
      auto *table = game.tables[binding->table];
      auto matrix = i.transform.ToMatrix();
      Check((i.entryPoint - savedEntry).Length() < .01f &&
                (i.hidePoint - savedHide).Length() < .01f &&
                (i.exitPoint - savedExit).Length() < .01f,
            "saved gizmo and Inspector points reach actual gameplay data");
      Check((table->center - matrix.TransformPoint(savedHide)).Length() <
                    .01f &&
                (table->interactionPosition - matrix.TransformPoint(savedEntry))
                        .Length() < .01f &&
                (table->authoredExit - matrix.TransformPoint(savedExit))
                        .Length() < .01f,
            "runtime hide entry and exit use the same transformed positions as "
            "markers");
      auto *root = Find(*edit->GetWorld());
      auto *report = HidingAuthoring::GetReport(root);
      auto exits = table->AvailableExits(game.space, game.config.playerRadius,
                                         game.config.playerHeight,
                                         &table->interactionPosition);
      Check(report && report->exits.size() == exits.size(),
            "editor shares actual game exit solver");
      for (size_t n = 0; n < exits.size(); ++n)
        Check((exits[n] - report->exits[n]).Length() < .01f,
              "editor safe landing matches runtime coordinates");
      // Resolve intro first, then use the real hiding input release and
      // animation.
      for (int n = 0; n < 1120; ++n)
        game.Simulate({}, 1.f / 120);
      game.player->Teleport(table->interactionPosition);
      game.Interact(binding->table);
      Check(game.player->GetMode() == PlayerMode::Hidden,
            "edited hiding position accepts actual game entry");
      for (int n = 0; n < 180; ++n)
        game.Simulate({}, 1.f / 120);
      Check(game.player->GetMode() == PlayerMode::Moving &&
                game.space.IsFree(game.player->GetPosition(),
                                  game.config.playerRadius,
                                  game.config.playerHeight),
            "edited hide exit returns player to clear standing movement");
      session->StopPlay(selection);
      HidingAuthoring::RefreshAll();
      root = Find(*edit->GetWorld());
      Check(HidingAuthoring::Anchor(root, 0)->GetStaticMesh() != nullptr,
            "Stop restores edit markers");
      Check(!session->HasUnsavedChanges(),
            "preview diagnosis and Play do not dirty saved edit map");
      finished = true;
      engine->RequestExit();
      return;
    }
    if (frame == 2) {
      auto *root = Find(*edit->GetWorld());
      auto *p = root->GetComponent<PrototypePlacementComponent>();
      auto *c = root->GetComponent<PrototypeHidingAuthoringComponent>();
      // Every hiding spot has exactly the three editable markers.
      Check(HidingAuthoring::owners.size() == 15 &&
                std::all_of(HidingAuthoring::owners.begin(),
                            HidingAuthoring::owners.end(),
                            [](auto *o) {
                              for (int k = 0; k < 3; ++k)
                                if (!HidingAuthoring::Anchor(o->GetGameObject(), k))
                                  return false;
                              return true;
                            }) &&
                HidingAuthoring::anchors.size() == 45,
            "all authored hiding props on both floors have position markers");
      auto *a = HidingAuthoring::Anchor(root, 0);
      auto original = a->Position();
      auto originalHide = HidingAuthoring::Point(*p, 1);
      // Same Transform mutation as native gizmo. Read and snapshot BEFORE the
      // next refresh: this guards save/undo races and independent duplicate
      // data.
      auto moved = original + Vector3{12, 0, 0};
      a->GetGameObject()->GetComponent<TransformComponent>()->SetPosition(
          moved);
      Check((HidingAuthoring::Point(*p, 0) - moved).Length() < .01f,
            "gizmo edits canonical entry immediately without refresh");
      Check((std::get<Vector3>(*Field(*p, "entryPoint").get(*p)) - moved)
                    .Length() < .01f,
            "serialized placement field reads current marker transform");
      Check(Field(*c, "hideCm").set(*c, originalHide + Vector3{8, 0, 0}),
            "root Inspector edits hiding point");
      Check((HidingAuthoring::Anchor(root, 1)->Position() - originalHide -
             Vector3{8, 0, 0})
                    .Length() < .01f,
            "root alias moves selectable hiding marker immediately");
      Check(!Field(*a, "positionCm").set(*a, Vector3{NAN, 0, 0}),
            "invalid anchor edit rejected");
      DebugDrawList debug;
      selection.Select(a->GetGameObject());
      AppendSelectionHighlight(selection, debug);
      Check(std::any_of(debug.meshOutlines.begin(), debug.meshOutlines.end(),
                        [&](const auto &v) { return v.component == a; }),
            "native selection outline highlights clicked hiding marker");
      session->NotifyWorldModified(*edit->GetWorld());
      session->RecordUndoState();
      Check(session->HasUnsavedChanges() && session->Undo(selection),
            "native Undo captures anchor and placement edits");
      root = Find(*edit->GetWorld());
      p = root->GetComponent<PrototypePlacementComponent>();
      Check((HidingAuthoring::Point(*p, 0) - original).Length() < .01f &&
                (HidingAuthoring::Point(*p, 1) - originalHide).Length() < .01f,
            "Undo restores all anchor coordinates");
      Check(session->Redo(selection), "native Redo restores hiding edit");
      root = Find(*edit->GetWorld());
      p = root->GetComponent<PrototypePlacementComponent>();
      Check((HidingAuthoring::Point(*p, 0) - moved).Length() < .01f,
            "Redo restores gizmo point without stale placement overwrite");
      auto *transform = root->GetComponent<TransformComponent>();
      auto pose = transform->GetTransform();
      transform->SetScale({1.2f, 1, 1.4f});
      transform->SetRotation({0, 37, 0});
      for (int k = 0; k < 3; ++k)
        Check((HidingAuthoring::Anchor(root, k)
                   ->GetGameObject()
                   ->GetComponent<TransformComponent>()
                   ->GetWorldPosition() -
               transform->GetWorldMatrix().TransformPoint(
                   HidingAuthoring::Point(*p, k)))
                      .Length() < .02f,
              "parent scale and rotation keep marker attached in local "
              "coordinates");
      transform->SetTransform(pose);
      // A real new collision placement invalidates the shared authoring cache.
      auto exit = transform->GetWorldMatrix().TransformPoint(
          HidingAuthoring::Point(*p, 2));
      Transform blockPose;
      blockPose.position = exit + Vector3{0, 70, 0};
      auto *blocker =
          edit->GetWorld()->CreateGameObject("test movable blocker", blockPose);
      auto placement = std::make_unique<LegacyPlacementComponent>();
      placement->item.kind = ContentKind::Box;
      placement->item.collision = true;
      placement->item.halfExtents = {22, 70, 22};
      auto *block = placement.get();
      blocker->AddComponent(std::move(placement));
      HidingAuthoring::RefreshAll();
      auto *r = HidingAuthoring::GetReport(root);
      Check(r && !r->literalExitClear && !r->exits.empty(),
            "obstructed specified point distinguishes alternative safe exits");
      Check(HidingAuthoring::Anchor(root, 2)->GetMaterial() ==
                AssetManager::Get().LoadMaterial(
                    "Game/Content/BabyDoll/HidingAuthoring/"
                    "Alternative.material.json"),
            "alternative exit has amber 3D marker");
      block->item.halfExtents = {300, 180, 300};
      HidingAuthoring::RefreshAll();
      r = HidingAuthoring::GetReport(root);
      Check(r && r->exits.empty() && !r->canEnter,
            "live geometry resize marks all exit routes blocked");
      Check(HidingAuthoring::Anchor(root, 2)->GetMaterial() ==
                AssetManager::Get().LoadMaterial(
                    "Game/Content/BabyDoll/HidingAuthoring/"
                    "Blocked.material.json"),
            "fully blocked exit has red 3D marker");
      block->item.collision = false;
      HidingAuthoring::RefreshAll();
      r = HidingAuthoring::GetReport(root);
      Check(r && r->canEnter && r->literalExitClear,
            "removing blocker restores clear diagnosis without reopening map");
      {
        // Direction checkboxes live on the entry and exit markers. Each one is
        // a mask bit; the marker gets an arrow per turned-on direction.
        const auto material = [](const char *name) {
          return AssetManager::Get().LoadMaterial(
              std::string("Game/Content/BabyDoll/HidingAuthoring/") + name +
              ".material.json");
        };
        const char *names[] = {"directionFront", "directionRight",
                               "directionBack", "directionLeft"};
        const int exitMask = p->item.hidingExitMask;
        const int entryMask = p->item.hidingEntryMask;
        const bool sideOnly = p->item.hidingEntrySideOnly;
        auto *entryMarker = HidingAuthoring::Anchor(root, 0);
        auto *hideMarker = HidingAuthoring::Anchor(root, 1);
        auto *exitMarker = HidingAuthoring::Anchor(root, 2);
        Check(!Field(*hideMarker, "directionRight").set(*hideMarker, true),
              "the hiding point marker has no directions");
        for (auto *marker : {entryMarker, exitMarker}) {
          const bool entry = marker == entryMarker;
          for (int d = 0; d < 4; ++d)
            Check(Field(*marker, names[d]).set(*marker, true),
                  "turn every direction on from the marker");
          const auto all = marker->GetStaticMesh();
          Check(HidingAuthoring::MarkerMask(p->item, marker->kind) == 15 &&
                    (!entry || !p->item.hidingEntrySideOnly) && all &&
                    all->GetPath() == std::string("Game/Content/BabyDoll/HidingAuthoring/Directions/") +
                                          (entry ? "Entry" : "Exit") + "_15.gltf|#0",
                entry ? "entry marker edits the entry mask, saved as its file mesh"
                      : "exit marker edits the exit mask, saved as its file mesh");
          for (int d = 0; d < 4; ++d) {
            Check(Field(*marker, names[d]).set(*marker, false) &&
                      !(HidingAuthoring::MarkerMask(p->item, marker->kind) & (1 << d)),
                  (std::string(entry ? "entry " : "exit ") + names[d] + " turns off").c_str());
            r = HidingAuthoring::GetReport(root);
            const auto &rows = entry ? r->entries : r->directions;
            Check(!rows[d].allowed && marker->GetStaticMesh() != all &&
                      marker->GetStaticMesh()->vertices.size() < all->vertices.size(),
                  "turning a direction off removes its arrow at once");
            Check(Field(*marker, names[d]).set(*marker, true) &&
                      marker->GetStaticMesh() == all,
                  "turning it back on brings the arrow back");
          }
          {
            // The marker faces away from the hiding point, so "front" reads
            // right in the viewport whatever way the spot is turned.
            const auto m = marker->GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix();
            Vector3 facing = m.TransformPoint({0, 0, 1}) - m.TransformPoint({});
            const auto hide = root->GetComponent<TransformComponent>()->GetWorldMatrix().TransformPoint(
                HidingAuthoring::Point(*p, 1));
            Vector3 out = m.TransformPoint({}) - hide;
            facing.y = out.y = 0;
            Check(facing.Length() > 0 && out.Length() > 0 &&
                      facing.Dot(out) / (facing.Length() * out.Length()) > .999f,
                  "marker arrows point away from the hiding point");
          }
          for (int d = 0; d < 4; ++d)
            Check(Field(*marker, names[d]).set(*marker, false), "all off");
          Check(marker->GetMaterial() == material("Disabled"),
                "a marker with every direction off turns gray");
        }
        p->item.hidingExitMask = exitMask;
        p->item.hidingEntryMask = entryMask;
        p->item.hidingEntrySideOnly = sideOnly;
        HidingAuthoring::RefreshAll();
        {
          // Runtime rule: a player is only offered the spot from an
          // allowed side (quadrants around the entry point axis).
          HideTableComponent t;
          t.center = {0, 0, 0};
          t.interactionPosition = {0, 0, -100};
          t.entryMask = 1;
          Check(t.AllowsEntryFrom({0, 0, -200}) &&
                    !t.AllowsEntryFrom({0, 0, 200}) &&
                    !t.AllowsEntryFrom({200, 0, 0}),
                "entry point side only: front yes, back/side no");
          t.entryMask = 1 | 4;
          Check(t.AllowsEntryFrom({0, 0, 200}) && !t.AllowsEntryFrom({-200, 0, 0}),
                "front and back on: back yes, side no");
          t.entryMask = 2;
          Check(t.AllowsEntryFrom({-200, 0, 0}) && !t.AllowsEntryFrom({200, 0, 0}),
                "right of the entry point (looking from it) is its own direction");
        }
      }
      HidingAuthoring::floorFilter = 2;
      HidingAuthoring::RefreshAll();
      Check(!HidingAuthoring::Anchor(root, 0)->GetStaticMesh(),
            "basement filter hides ground-floor anchors");
      HidingAuthoring::floorFilter = 0;
      HidingAuthoring::RefreshAll();
      savedEntry = HidingAuthoring::Point(*p, 0);
      savedHide = HidingAuthoring::Point(*p, 1);
      savedExit = HidingAuthoring::Point(*p, 2);
      session->NotifyWorldModified(*edit->GetWorld());
      session->RecordUndoState();
      auto capture = CaptureWorld(*edit->GetWorld());
      Check(capture.has_value(),
            "file-backed marker assets permit native scene capture");
      for (const auto &object : capture->objects)
        for (const auto &component : object.components) {
          if (component.typeName == "PrototypeHidingAnchorComponent")
            Check(component.fields.size() == 3,
                  "saved marker contains role and file-backed assets without "
                  "transient aliases");
          if (component.typeName == "PrototypeHidingAuthoringComponent")
            Check(component.fields.size() == 1,
                  "saved owner contains only preview preference");
        }
      Check(session->SaveLevel(),
            "save edited anchors with canonical placement fields");
      auto path = session->GetLevelPath();
      Check(session->OpenLevel(path, selection), "reload edited hiding map");
      HidingAuthoring::RefreshAll();
      root = Find(*edit->GetWorld());
      p = root->GetComponent<PrototypePlacementComponent>();
      selection.Select(root);
      Check((HidingAuthoring::Point(*p, 0) - savedEntry).Length() < .01f &&
                (HidingAuthoring::Point(*p, 1) - savedHide).Length() < .01f,
            "save/reload preserves actual edited anchor coordinates");
      // A fresh arbitrary object can acquire the same editor component. Marker
      // creation is an explicit Inspector setter so native history owns it.
      Transform t;
      t.position = {1240, 45, -40};
      t.rotation = Quaternion::CreateFromEulerAngles({0, 25, 0});
      t.scale = {1.2f, 1, 1.4f};
      auto *fresh =
          edit->GetWorld()->CreateGameObject("arbitrary hiding model", t);
      const auto freshID = fresh->GetObjectID();
      auto cp = std::make_unique<LegacyPlacementComponent>();
      cp->item.behavior = ContentBehavior::Hiding;
      fresh->AddComponent(std::move(cp));
      auto help = std::make_unique<PrototypeHidingAuthoringComponent>();
      auto *h = help.get();
      fresh->AddComponent(std::move(help));
      session->NotifyWorldModified(*edit->GetWorld());
      session->RecordUndoState();
      Check(
          Field(*h, "createMarkers").set(*h, true) && h->Ready(),
          "new arbitrary hiding object can create all three editable handles");
      Check(!h->CreateMarkers(true) && fresh->GetChildren().size() == HidingAuthoring::AnchorKinds,
            "marker creation is idempotent");
      session->NotifyWorldModified(*edit->GetWorld());
      session->RecordUndoState();
      Check(session->Undo(selection), "native Undo accepts marker creation");
      fresh = edit->GetWorld()->FindGameObject(freshID);
      Check(fresh &&
                !fresh->GetComponent<PrototypeHidingAuthoringComponent>()
                     ->Ready() &&
                fresh->GetChildren().empty(),
            "Undo removes newly created anchor objects");
      Check(session->Redo(selection), "native Redo accepts marker creation");
      fresh = edit->GetWorld()->FindGameObject(freshID);
      Check(
          fresh &&
              fresh->GetComponent<PrototypeHidingAuthoringComponent>()->Ready(),
          "Redo recreates all three anchor objects");
      for (int k = 0; k < 3; ++k)
        Check((HidingAuthoring::Anchor(fresh, k)
                   ->GetGameObject()
                   ->GetComponent<TransformComponent>()
                   ->GetWorldPosition() -
               fresh->GetComponent<TransformComponent>()
                   ->GetWorldMatrix()
                   .TransformPoint(HidingAuthoring::RawPoint(
                       fresh->GetComponent<PrototypePlacementComponent>()->item,
                       k)))
                      .Length() < .02f,
              "new markers respect transformed arbitrary parent");
      Check(session->Undo(selection) && session->Undo(selection),
            "remove disposable authoring fixture through native history");
      Check(!edit->GetWorld()->FindGameObject(freshID),
            "fixture removed before Play validation");
      HidingAuthoring::RefreshAll();
      selection.Select(Find(*edit->GetWorld()));
    }
    if (frame == 5 || frame == 6) {
      for (const auto &o : edit->GetWorld()->GetGameObjects())
        if (o->GetName() == "test movable blocker")
          o->GetComponent<PrototypePlacementComponent>()->item.collision =
              frame == 5;
      HidingAuthoring::RefreshAll();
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
          Paths::GetAbsolutePath("Intermediate/HidingAuthoring_Frame.rgba",
                                 path);
          std::ofstream f(path, std::ios::binary);
          f.write(reinterpret_cast<const char *>(r.rawData.data()),
                  r.rawData.size());
          f.close();
          Check(session->StartPlay(selection),
                "native Play clones edited hiding map");
          starting = true;
          return;
        }
    if (frame > 200)
      throw std::runtime_error("hiding preview readback timeout");
  }
  void OnGui() override {
    if (starting)
      return;
    ImGui::SetNextWindowPos({0, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({620, 750}, ImGuiCond_Always);
    inspector.Draw(selection);
    ImGui::SetNextWindowPos({630, 0}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({620, 740}, ImGuiCond_Always);
    HidingAuthoring::DrawPanel();
    if (frame == 4 || frame == 5) {
      ImGui::Begin("BabyDoll 은신 편집 (F8)");
      LevelScenarioGuideTests::Dump(frame == 4 ? "HidingAuthoring_Info"
                                               : "HidingAuthoring_Blocked",
                                    {ImGui::GetWindowDrawList()});
      ImGui::End();
      Check(HidingAuthoring::SelectedRoot() != nullptr,
            "stock Inspector selection supplies current hiding detail panel");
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

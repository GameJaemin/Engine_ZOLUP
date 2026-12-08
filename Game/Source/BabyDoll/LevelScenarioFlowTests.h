#pragma once
#include "LevelScenarioTests.h"
#include "ScenarioPerformance.h"
#include "ContentAuthoring.h"
#include "GameRig.h"
#include "Prefab/Prefab.h"

// A normal-command traversal of the native editor Play clone. No test
// teleports, inventory grants, disabled collision, god mode, or direct quest
// state writes. This cannot replace manual Windows input/focus verification.
struct LevelScenarioFlowTests final : IApplication {
  struct Action {
    std::string kind, id;
    float seconds = 0;
  };
  LevelScenarioTests fixture;
  std::vector<Action> actions{{"wait", "intro", 9.3f},
                              {"move", "TRG01_02"},
                              {"move", "hall.route"},
                              {"move", "pamphlet"},
                              {"use", "pamphlet"},
                              {"wait", "read pamphlet", 1},
                              {"close", "pamphlet"},
                              {"flag", "radio.attack", 35},
                              {"move", "toilet.m"},
                              {"use", "toilet.m"},
                              {"wait", "door opening", .7f},
                              {"point", "male toilet"},
                              {"use", "toilet.m"},
                              {"move", "L1:hnqevqhjodvz4"},
                              {"crawl", "L1:hnqevqhjodvz4"},
                              {"move", "L1:lv4mvn4a4wfhy"},
                              {"hide", "L1:lv4mvn4a4wfhy", 35},
                              {"flag", "broken:break.table", 35},
                              {"point", "exhibit south aisle"},
                              {"point", "exhibit east"},
                              {"move", "TRG01_09"},
                              {"move", "L1:e7l2ooiqoed2e"},
                              {"crawl", "L1:e7l2ooiqoed2e"},
                              {"move", "staff.lever"},
                              {"use", "staff.lever"},
                              {"move", "L1:lvab69m64p2g1"},
                              {"use", "L1:lvab69m64p2g1"},
                              {"move", "L1:lv6spsc3lkr2a"},
                              {"use", "L1:lv6spsc3lkr2a"},
                              {"move", "stairs.door"},
                              {"use", "stairs.door"},
                              {"move", "TRG01_12"},
                              {"chapter", "B1F", 10},
                              {"move", "belt.top"},
                              {"use", "belt.top"},
                              {"wait", "belt down", 9},
                              {"drop", "carried chick"},
                              {"move", "L2:connector"},
                              {"use", "L2:connector"},
                              {"move", "connector.slot"},
                              {"use", "connector.slot"},
                              {"flag", "power", 2},
                              {"move", "L2:cardkey"},
                              {"use", "L2:cardkey"},
                              {"move", "L2:4ekb8zeopjwyt"},
                              {"patrolAhead", "400,1000,-550"},
                              {"crawl", "L2:4ekb8zeopjwyt"},
                              {"point", "power entrance"},
                              {"move", "L2:cfjzi4gnmr9t4"},
                              {"crawl", "L2:cfjzi4gnmr9t4"},
                              {"move", "L2:radio_shelf"},
                              {"use", "L2:radio_shelf"},
                              {"move", "L2:j0gc3o2vmr954"},
                              {"crawl", "L2:j0gc3o2vmr954"},
                              {"baitIfNeeded", "doll.shutter"},
                              {"move", "L2:datzrwb2mqkru"},
                              {"crawl", "L2:datzrwb2mqkru"},
                              {"point", "doll room bait"},
                              {"drop", "radio bait"},
                              {"move", "L2:datzrwb2mqkru"},
                              {"crawl", "L2:datzrwb2mqkru"},
                              {"move", "shutter.panel"},
                              {"use", "shutter.panel"},
                              {"confine", "doll.shutter", 40},
                              {"close", "shutter.panel"},
                              {"move", "generator"},
                              {"use", "generator"},
                              {"generate", "generator", 25},
                              {"flag", "elevator.power", 10},
                              {"wait", "power cutscene", 8},
                              {"move", "belt.panel"},
                              {"use", "belt.panel"},
                              {"wiring", "belt.panel", 8},
                              {"flag", "belt.up", 2},
                              {"move", "belt.bottom"},
                              {"use", "belt.bottom"},
                              {"wait", "belt up", 10},
                              {"move", "cargo.reader"},
                              {"use", "cargo.reader"},
                              {"clear", "ending", 25}};
  bool firstFloorOnly = false, witnessedHide = false;
  // Art independence: before Play, every feature gets new art through the
  // Inspector's replaceArt action, and the whole background (walls, floors,
  // decor meshes) is removed and replaced by one new environment model. The
  // full story must still play through: function never depends on art.
  static void ReplaceAllArt(World &world) {
    const std::string art = "Game/Content/BabyDoll/Geometry/Ring.gltf";
    std::vector<GameObject *> roots;
    for (const auto &o : world.GetGameObjects())
      if (!o->GetParent() && !o->GetComponent<GameRigComponent>())
        roots.push_back(o.get());
    // Background: the map component's button (walls/floors -> collision boxes).
    int background = ContentAuthoring::SceneryArtToCollisionPreview(world);
    LevelScenarioTests::Check(background > 100, "background button turns wall/floor art into collision boxes");
    int features = 0;
    for (auto *root : roots) {
      std::vector<GameObject *> nodes{root};
      for (std::size_t n = 0; n < nodes.size(); ++n)
        for (auto *child : nodes[n]->GetChildren())
          nodes.push_back(child);
      for (auto *node : nodes) {
        if (node->IsPendingDestroy())
          continue;
        auto *p = node->GetComponent<PrototypePlacementComponent>();
        const bool scenery = !p || dynamic_cast<CollisionContentComponent *>(p) || dynamic_cast<GroundContentComponent *>(p);
        if (!scenery) {
          bool hasArt = false;
          for (auto *child : node->GetChildren())
            hasArt = hasArt || (!child->IsPendingDestroy() && ContentAuthoring::IsArtOnly(*child));
          if (hasArt) {
            LevelScenarioTests::Check(ContentAuthoring::ReplaceArt(*p, art), "replace feature art");
            ++features;
          }
          continue;
        }
        if (auto *mesh = node->GetComponent<StaticMeshComponent>(); mesh && !p &&
            !dynamic_cast<CollisionPreviewComponent *>(mesh)) {
          mesh->SetStaticMesh(nullptr); // loose decor art removed too
          ++background;
        }
      }
    }
    const auto model = AssetManager::Get().LoadPrefab(art);
    Transform big;
    big.scale = {40, 1, 40};
    LevelScenarioTests::Check(model && InstantiatePrefab(world, *model, {.name = std::string("New environment"), .transform = big}),
          "place a new environment model");
    std::printf("[INFO] replaced art on %d features, removed %d background meshes\n", features, background);
  }
  explicit LevelScenarioFlowTests(bool firstOnly = false, bool artSwap = false)
      : firstFloorOnly(firstOnly) {
    if (artSwap)
      fixture.beforePlay = ReplaceAllArt;
    auto b1 = std::find_if(actions.begin(), actions.end(), [](const auto &a) {
      return a.kind == "move" && a.id == "belt.top";
    });
    actions.insert(b1, {{"move", "cargo.reader"}, {"use", "cargo.reader"}});
    auto connector =
        std::find_if(actions.begin(), actions.end(), [](const auto &a) {
          return a.kind == "move" && a.id == "L2:connector";
        });
    actions.insert(connector, {{"move", "L2:datzrwb2mqkru"},
                               {"crawl", "L2:datzrwb2mqkru"},
                               {"move", "shutter.panel"},
                               {"use", "shutter.panel"},
                               {"wait", "read security lesson", 1},
                               {"secure", "L2:k32b7y9emqtde"},
                               {"close", "shutter.panel"},
                               {"move", "L2:j0gc3o2vmr954"},
                               {"crawl", "L2:j0gc3o2vmr954"},
                               {"move", "L2:cfjzi4gnmr9t4"},
                               {"crawl", "L2:cfjzi4gnmr9t4"}});
    auto card = std::find_if(actions.begin(),actions.end(),[](const auto &a){return a.kind=="move" && a.id=="L2:cardkey";});
    actions.insert(card,{{"move","L2:cfjzi4gnmr9t4"},{"crawl","L2:cfjzi4gnmr9t4"},
                         {"move","L2:j0gc3o2vmr954"},{"crawl","L2:j0gc3o2vmr954"},
                         {"monsterAway","-350,-150",900},
                         {"move","L2:datzrwb2mqkru"},{"crawl","L2:datzrwb2mqkru"},
                         {"move","L2:4ekb8zeopjwyt"},{"crawl","L2:4ekb8zeopjwyt"}});
    const auto insertBefore=[&](const char *kind,const char *id,std::initializer_list<Action> steps){auto at=std::find_if(actions.begin(),actions.end(),[&](const auto &a){return a.kind==kind&&a.id==id;});actions.insert(at,steps);};
    insertBefore("move","generator",{{"move","L2:j0gc3o2vmr954"},{"crawl","L2:j0gc3o2vmr954"},{"move","L2:cfjzi4gnmr9t4"},{"crawl","L2:cfjzi4gnmr9t4"}});
    insertBefore("move","belt.panel",{{"move","L2:cfjzi4gnmr9t4"},{"crawl","L2:cfjzi4gnmr9t4"},{"move","L2:j0gc3o2vmr954"},{"crawl","L2:j0gc3o2vmr954"}});
    insertBefore("move","belt.bottom",{{"move","L2:datzrwb2mqkru"},{"crawl","L2:datzrwb2mqkru"}});
    // Follow the document's tutorial before making the first glass noise.
    auto at = std::find_if(actions.begin(), actions.end(), [](const auto &a) {
      return a.kind == "move" && a.id == "L1:lv4mvn4a4wfhy";
    });
    actions.insert(at, {{"point", "tutorial entry"},
                        {"hide", "L1:lv4qmw2wxfogo", 2},
                        {"move", "TRG01_08"}});
    at = std::find_if(actions.begin(), actions.end(), [](const auto &a) {
      return a.kind == "move" && a.id == "stairs.door";
    });
    actions.insert(at, {{"point", "staff room bait"},
                        {"drop", "staff chick"},
                        {"point", "shop wait spot"},
                        {"staffInside", "staff.room", 30},
                        {"point", "staff door outside"},
                        {"trapStaff", "staff.door", 30},
                        {"flag", "staff.trapped", 2}});
    auto landing =
        std::find_if(actions.begin(), actions.end(), [](const auto &a) {
          return a.kind == "wait" && a.id == "belt down";
        });
    // The 1F chick is consumed by its actual trap; use a B1F-authored lure
    // here.
    actions.insert(landing + 1, {{"move", "L2:spodsacrn2qv6"},
                                 {"use", "L2:spodsacrn2qv6"},
                                 {"drop", "warehouse chick"},
                                 {"wait", "warehouse lure diversion", 3}});
    std::erase_if(actions, [](const auto &a) {
      return a.kind == "drop" && a.id == "carried chick";
    });
    auto stairs =
        std::find_if(actions.begin(), actions.end(), [](const auto &a) {
          return a.kind == "move" && a.id == "stairs.door";
        });
    actions.insert(stairs, {{"move", "stairs.approach"}});
    if (firstFloorOnly) {
      auto end =
          std::find_if(actions.begin(), actions.end(),
                       [](const auto &a) { return a.kind == "chapter"; });
      actions.erase(end + 1, actions.end());
    }
  }
  std::size_t index = 0, waypoint = 0;
  float elapsed = 0, total = 0, footClock = 0, settle = 0, maxWalkTilt = 0;
  bool dollWakeCleared = false;
  int walkTiltSamples = 0;
  std::vector<Vector3> path;
  Vector3 goal;
  bool entered = false, pressed = false;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override {
    ScenarioPerformance::enabled = true;
    return fixture.OnInitialize(e);
  }
  void Fail(BabyDollApplication &a, const std::string &reason) {
    auto p = a.player->GetPosition();
    std::fprintf(stderr,
                 "AI path %zu, enabled %d script %d lures %zu state %d "
                 "destination %.1f %.1f %.1f\n",
                 a.brain->GetPath().size(), int(a.aiEnabled),
                 int(a.levelScenario->scriptMonster),
                 a.levelScenario->lures.size(), int(a.brain->GetState()),
                 a.brain->GetDestination().x, a.brain->GetDestination().y,
                 a.brain->GetDestination().z);
    for (std::size_t n = 0; n < a.space.obstacles.size(); ++n) {
      auto &o = a.space.obstacles[n];
      auto dx = p.x - std::clamp(p.x, o.minimum.x, o.maximum.x),
           dz = p.z - std::clamp(p.z, o.minimum.z, o.maximum.z);
      if (o.enabled && p.y < o.maximum.y &&
          p.y + a.config.playerHeight > o.minimum.y &&
          dx * dx + dz * dz < a.config.playerRadius * a.config.playerRadius)
        std::fprintf(stderr,
                     "FAIL overlap %zu min %.1f %.1f %.1f max %.1f %.1f %.1f\n",
                     n, o.minimum.x, o.minimum.y, o.minimum.z, o.maximum.x,
                     o.maximum.y, o.maximum.z);
    }
    const auto mp=a.brain->GetPosition();
    for(std::size_t n=0;n<a.space.obstacles.size();++n){
      auto &o=a.space.obstacles[n];auto q=mp+Vector3{0,0,5};
      float dx=q.x-std::clamp(q.x,o.minimum.x,o.maximum.x),dz=q.z-std::clamp(q.z,o.minimum.z,o.maximum.z);
      if(o.enabled&&!o.groundOnly && q.y<o.maximum.y && q.y+296>o.minimum.y && dx*dx+dz*dz<28*28)
        std::fprintf(stderr,"Monster blocker %zu: %.1f %.1f %.1f -> %.1f %.1f %.1f passHeight %.1f\n",n,o.minimum.x,o.minimum.y,o.minimum.z,o.maximum.x,o.maximum.y,o.maximum.z,o.passHeight);
    }
    const auto monster = a.brain->GetPosition();
    std::fprintf(stderr,
                 "FAIL context time %.2f elapsed %.2f monster %.1f %.1f %.1f "
                 "dist %.1f action %d catch %.1f mode %d hidden %d\n",
                 total, elapsed, monster.x, monster.y, monster.z,
                 PrototypeMath::Distance(monster, p), int(a.brain->GetAction()),
                 a.config.catchDistance, int(a.player->GetMode()),
                 int(witnessedHide));
    auto target = a.SelectInteraction();
    std::string chosen =
        target.kind == BabyDollApplication::InteractionKind::Authored
            ? a.contentScene->gameplay[target.index].item.designID
            : std::to_string(int(target.kind));
    std::fprintf(stderr,
                 "FLOW FAIL %zu %s %s: %s | p=(%.1f %.1f %.1f) chosen=%s "
                 "stage=%d deaths=%d\n",
                 index, actions[index].kind.c_str(), actions[index].id.c_str(),
                 reason.c_str(), p.x, p.y, p.z, chosen.c_str(),
                 a.levelScenario->stage, a.deaths);
    std::fprintf(stderr,
                 "Flow route diagnostic: goal %.1f %.1f %.1f, waypoint "
                 "%zu/%zu, speed %.1f, settle %.2f\n",
                 goal.x, goal.y, goal.z, waypoint, path.size(),
                 a.player->GetSpeed(), settle);
    if (auto *b = a.ScenarioBinding(actions[index].id)) {
      const auto target =
          b->item.transform.ToMatrix().TransformPoint(b->item.entryPoint);
      const auto origin = p + Vector3{0, 105, 0};
      const auto ray = target - origin;
      const float length = ray.Length();
      auto matrix = a.camera->GetGameObject()
                        ->GetComponent<TransformComponent>()
                        ->GetWorldMatrix();
      const auto eye = matrix.TransformPoint({});
      const auto forward = matrix.TransformPoint({0, 0, 1}) - eye;
      std::fprintf(
          stderr,
          "Interaction geometry: target %.1f %.1f %.1f range %.1f eye %.1f "
          "%.1f %.1f yaw %.1f camera %.1f %.1f %.1f LOS %.1f/%.1f own %zu\n",
          target.x, target.y, target.z, b->item.interactionRadius, eye.x, eye.y,
          eye.z, a.orbit->GetYaw(), forward.x, forward.y, forward.z,
          a.space.CameraDistance(origin, ray / length, length, 0, b->obstacle),
          length, b->obstacle);
      for (std::size_t n = 0; n < a.space.obstacles.size(); ++n) {
        if (n == b->obstacle)
          continue;
        GameplaySpace one;
        one.obstacles.push_back(a.space.obstacles[n]);
        if (one.CameraDistance(origin, ray / length, length, 0) < length - 8) {
          const auto &o = a.space.obstacles[n];
          std::fprintf(stderr,
                       "Interaction blocker %zu: %.1f %.1f %.1f -> %.1f %.1f "
                       "%.1f ground %d\n",
                       n, o.minimum.x, o.minimum.y, o.minimum.z, o.maximum.x,
                       o.maximum.y, o.maximum.z, int(o.groundOnly));
        }
      }
    }
    for (std::size_t i=0;i<a.traversal->links.size();++i) {
      const auto &l=a.traversal->links[i];
      if (PrototypeMath::Distance(p,l.end)>150 && PrototypeMath::Distance(p,l.start)>150) continue;
      std::fprintf(stderr,"Crawl diagnostic %zu canBegin %d end %.1f %.1f %.1f\n",i,int(a.traversal->CanBegin(int(i),*a.player,a.config,&a.space)),l.end.x,l.end.y,l.end.z);
      auto q=PrototypeMath::Distance(p,l.start)<PrototypeMath::Distance(p,l.end)?l.start:l.end; q.y+=60;
      auto m=a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix();auto eye=m.TransformPoint({});auto forward=m.TransformPoint({0,0,1})-eye;
      auto score=InteractionAssist::Score(a.space,p,forward,q,100,45,{},eye);
      auto ray=q-(p+Vector3{0,105,0});float len=ray.Length();
      std::fprintf(stderr," actual target %.1f %.1f %.1f score %.2f LOS %.1f/%.1f\n",q.x,q.y,q.z,score.value_or(-9),a.space.CameraDistance(p+Vector3{0,105,0},ray/len,len,0),len);
      for(float t : {0.f,.14f,.25f,.75f,.86f,1.f}) {
        auto q=Vector3::Lerp(l.start,l.end,t);
        std::fprintf(stderr," candidate %.2f free %d sweep %d\n",t,int(a.space.IsFree(q,a.config.playerRadius,75)),int(a.space.CanTraverse(p,q,a.config.playerRadius,75)));
      }
    }
    for (auto &b : a.contentScene->gameplay)
      if (b.door && !b.door->IsPassable() &&
          std::abs(b.item.transform.position.y - p.y) < 250)
        std::fprintf(stderr, "Closed door %s locked=%d at %.1f %.1f\n",
                     b.item.designID.c_str(), int(b.door->state.locked),
                     b.item.transform.position.x, b.item.transform.position.z);
    throw std::runtime_error("normal input flow blocked: " + actions[index].id);
  }
  void Next(BabyDollApplication &a) {
    const auto p = a.player->GetPosition();
    const auto m = a.brain->GetPosition();
    std::printf("FLOW PASS %zu %s %s | t=%.1f p=(%.1f %.1f %.1f) stage=%d monster=(%.0f %.0f %.0f) state=%d\n",
                index, actions[index].kind.c_str(), actions[index].id.c_str(),
                total, p.x, p.y, p.z, a.levelScenario->stage, m.x, m.y, m.z, int(a.brain->GetState()));
    std::fflush(stdout);
    if (index == 0 || actions[index].kind == "chapter" ||
        actions[index].kind == "clear") {
      std::size_t active = 0, total = 0;
      for (auto &[id, entry] : a.scenarioVisualCache) {
        total += entry.meshes.size();
        if (entry.visible)
          active += entry.meshes.size();
      }
      std::printf(
          "PRESENTATION phase %d source meshes %zu active / %zu cached\n",
          a.levelScenario->chapter, active, total);
    }
    ++index;
    elapsed = settle = 0;
    entered = pressed = witnessedHide = false;
    path.clear();
    waypoint = 0;
  }
  void Look(BabyDollApplication &a, const Vector3 &target) {
    for (int n = 0; n < 2; ++n) {
      a.Present(1.f / 120);
      const auto eye = a.camera->GetGameObject()
                           ->GetComponent<TransformComponent>()
                           ->GetPosition();
      const auto d = target - eye;
      a.orbit->ApplyRemoteLook(
          std::atan2(d.x, d.z) * 57.2957795f,
          std::clamp(std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
                     -45.f, 65.f));
    }
  }
  void Tick(BabyDollApplication &a) {
    if (index >= actions.size())
      return;
    ScenarioPerformance::phase =
        a.levelScenario->chapter * 100 + a.levelScenario->stage;
    constexpr float dt = 1.f / 120;
    if (!a.world->GetPhysicsScene().Update(dt))
      Fail(a, "engine overlap physics tick failed");
    elapsed += dt;
    total += dt;
    footClock += dt;
    if (a.deaths)
      Fail(a, "caught during normal traversal");
    auto &action = actions[index];
    auto &s = *a.levelScenario;
    // Measure the animated player doll while it walks (catches a tilted base pose).
    if (a.doll && action.kind == "move" && action.id == "TRG01_02" && s.cut <= 0 && a.player->GetMode() == PlayerMode::Moving &&
        a.player->GetSpeed() > 60) {
      // This test drives a paused session (doll animation time stays 0), so
      // clear the 1 s wake-up pose once; what remains is base pose + gait.
      if (!dollWakeCleared) {
        a.doll->Reset(a.player->GetPosition(), false);
        dollWakeCleared = true;
      } else { // sample from the next presented frame on
      const auto r = a.doll->GetGameObject()->GetComponent<TransformComponent>()->GetTransform().rotation.ToEulerAngles();
      maxWalkTilt = (std::max)(maxWalkTilt, (std::max)(std::abs(r.pitch), std::abs(r.roll)));
      ++walkTiltSamples;
      }
    }
    PrototypeCommand command;
    const auto *item = s.Find(action.id);
    if (!entered) {
      entered = true;
      std::printf("FLOW BEGIN %zu %s %s\n", index, action.kind.c_str(),
                  action.id.c_str());
      std::fflush(stdout);
    }
    bool complete = false;
    if (action.kind == "baitIfNeeded") {
      // The first authored chick may already have lured it inside. Follow the
      // visible security-map state instead of needlessly entering its room.
      if (a.ScenarioCondition("monsterInside:doll.room")) {
        auto next=std::find_if(actions.begin()+index,actions.end(),[](const auto &x){return x.kind=="move" && x.id=="shutter.panel";});
        std::printf("FLOW BRANCH warehouse already occupied after real chick lure\n");
        index=std::size_t(next-actions.begin());
        elapsed=settle=0;entered=pressed=witnessedHide=false;path.clear();waypoint=0;return;
      }
      complete=true;
    } else if (action.kind == "wait")
      complete = elapsed >= action.seconds;
    else if (action.kind == "patrolAhead") {
      // Leave the card room while Stitch walks the hall's south leg east
      // (xmin < x < xmax, z < zmax) and cross north-east behind it.
      float x0 = 0, x1 = 0, z1 = 0;
      sscanf_s(action.id.c_str(), "%f,%f,%f", &x0, &x1, &z1);
      const auto m = a.brain->GetPosition();
      complete = a.brain->GetState() == StitchState::Patrol && m.x > x0 && m.x < x1 && m.z < z1;
      if (elapsed > 150)
        Fail(a, "Stitch never patrolled the B1 hall south leg");
    }
    else if (action.kind == "monsterAway") {
      // The widened B1 hall is patrolled and Stitch hears walking feet. Like a
      // player peeking out, wait until it patrols away from the crossing.
      float x = 0, z = 0;
      sscanf_s(action.id.c_str(), "%f,%f", &x, &z);
      const auto m = a.brain->GetPosition();
      complete = a.brain->GetState() == StitchState::Patrol &&
                 PrototypeMath::Distance(Vector3{m.x, 0, m.z}, Vector3{x, 0, z}) > action.seconds;
      if (elapsed > 150)
        Fail(a, "Stitch never patrolled away from the B1 hall crossing");
    }
    else if (action.kind == "flag")
      complete = s.Flag(action.id);
    else if (action.kind == "chapter")
      complete = s.chapter == 2;
    else if (action.kind == "drop") {
      if (!a.inventory->Get(1))
        complete = true;
      else if (!pressed) {
        for (int n = 0; n < 12; ++n) {
          a.orbit->ApplyRemoteLook(action.id == "staff chick" ? 90.f : n * 30.f,
                                   65);
          a.Present(1);
          if (a.SelectInteraction().kind ==
              BabyDollApplication::InteractionKind::None) {
            command.interact = true;
            pressed = true;
            break;
          }
        }
      }
      if (elapsed > 3)
        Fail(a, "no clear view for normal item placement");
    } else if (action.kind == "staffInside") {
      complete = a.ScenarioCondition("monsterInside:staff.room") &&
                 a.brain->GetPosition().x >
                     s.Find("staff.door")->transform.position.x + 130;
      if (elapsed > action.seconds)
        Fail(a, "chick did not bring Stitch fully into staff room");
    } else if (action.kind == "trapStaff") {
      if (s.Flag("staff.trapped"))
        complete = true;
      else if (a.ScenarioCondition("monsterInside:staff.room") &&
               a.brain->GetPosition().x >
                   s.Find("staff.door")->transform.position.x + 65 &&
               !pressed) {
        Look(a, item->transform.ToMatrix().TransformPoint(item->entryPoint));
        const auto selected = a.SelectInteraction();
        if (selected.kind == BabyDollApplication::InteractionKind::Authored &&
            a.contentScene->gameplay[selected.index].item.designID ==
                action.id) {
          command.interact = true;
          pressed = true;
        }
      }
      if (elapsed > action.seconds)
        Fail(a, "chick did not lure creature into the staff room / outside "
                "close failed");
    } else if (action.kind == "secure") {
      complete = a.ScenarioCondition("shutterClosed:"+action.id);
      if (!complete && !pressed && s.readID=="shutter.panel") {
        s.intents.push_back("shutter|"+action.id); pressed=true;
      }
      if (elapsed>2) Fail(a,"security tutorial could not lower control shutter");
    } else if (action.kind == "confine") {
      if (int(elapsed)!=int(elapsed-dt)) {
        auto p=a.brain->GetPosition();auto *b=a.ScenarioBinding("L2:radio_shelf");
        std::printf("LURE %.1f monster %.1f %.1f bait %.1f %.1f remaining %.1f path %zu\n",elapsed,p.x,p.z,b->lurePosition.x,b->lurePosition.z,b->lureRemaining,a.brain->GetPath().size());
      }
      if (s.Flag("confined"))
        complete = true;
      else if (a.ScenarioCondition("monsterInside:doll.room") && !pressed) {
        s.intents.push_back("shutter|" + action.id);
        pressed = true;
      }
      if (elapsed > action.seconds)
        Fail(a, "lure did not bring creature inside warehouse");
    } else if (action.kind == "generate") {
      auto &m = s.mini;
      s.cursor = {m.ballX, m.ballY};
      if (s.Flag("elevator.power"))
        complete = true;
      else if (footClock > .2f && m.mode == "generator" &&
               std::abs((m.marker > 1 ? 2 - m.marker : m.marker) - m.target) <
                   .02f) {
        command.interact = true;
        footClock = 0;
      }
      if (elapsed > action.seconds)
        Fail(a, "generator could not be completed");
    } else if (action.kind == "wiring") {
      auto &m = s.mini;
      if (s.Flag("belt.up"))
        complete = true;
      else if (footClock > .2f && m.mode == "convpanel") {
        command.feet.push_back(m.running ? m.colors[m.permutation[m.index]]
                                         : 0);
        footClock = 0;
      }
      if (elapsed > action.seconds)
        Fail(a, "wiring could not be completed");
    } else if (action.kind == "clear") {
      complete = a.progress.stage == EscapeStage::Cleared;
      if (elapsed > action.seconds)
        Fail(a, "ending did not finish");
    } else if (action.kind == "close") {
      if (s.readID.empty())
        complete = true;
      else if (!pressed) {
        if (s.mini.mode == "secpanel" || s.mini.mode == "generator" ||
            s.mini.mode == "convpanel")
          s.intents.push_back("close");
        else
          command.interact = true;
        pressed = true;
      }
      if (elapsed > 4)
        Fail(a, "close input did not dismiss the interaction");
    } else if (action.kind == "hide") {
      auto *binding = a.ScenarioBinding(action.id);
      if (!binding || binding->table < 0)
        Fail(a, "missing hiding table");
      auto *table = a.tables[binding->table];
      Look(a, table->entrySideOnly
                  ? table->interactionPosition + Vector3{0, 60, 0}
                  : table->center + Vector3{0, 80, 0});
      command.interactHeld = true;
      if (!pressed && elapsed > .6f && s.cut <= 0) {
        auto selected = a.SelectInteraction();
        if (selected.kind == BabyDollApplication::InteractionKind::Table &&
            selected.index == binding->table) {
          command.interact = true;
          pressed = true;
        }
      }
      if (a.player->GetMode() == PlayerMode::Hidden)
        witnessedHide = true;
      auto exits = table->AvailableExits(a.space, a.config.playerRadius, a.config.playerHeight);
      auto best =
          std::max_element(exits.begin(), exits.end(), [&](auto x, auto y) {
            return PrototypeMath::Distance(x, a.brain->GetPosition()) <
                   PrototypeMath::Distance(y, a.brain->GetPosition());
          });
      if (pressed && witnessedHide && elapsed >= action.seconds && s.cut <= 0 &&
          (action.id != "L1:lv4mvn4a4wfhy" || s.chapter != 1 ||
           a.brain->GetPosition().x < -220) &&
          best != exits.end() &&
          PrototypeMath::Distance(*best, a.brain->GetPosition()) > 220) {
        auto d = *best - table->center;
        a.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, 12);
        command.interactHeld = false;
        complete = a.player->GetMode() == PlayerMode::Moving;
      }
      if (elapsed > 90)
        Fail(a, "hiding / safe exit did not finish");
    } else if (action.kind == "move" || action.kind == "point") {
      if (item && item->behavior != ContentBehavior::None &&
          item->behavior != ContentBehavior::Passage &&
          PrototypeMath::Distance(a.player->GetPosition(),
                                  item->transform.position) <
              item->interactionRadius * .8f) {
        a.Simulate({}, dt);
        a.Present(dt);
        a.PresentScenarioCamera();
        if (a.player->GetSpeed() < 8)
          Next(a);
        return;
      }
      if (path.empty()) {
        if (action.kind == "point")
          goal = action.id == "tutorial entry"        ? Vector3{-390, 0, 500}
                 : action.id == "exhibit south aisle" ? Vector3{-30, 0, 430}
                 : action.id == "exhibit east"        ? Vector3{350, 0, 435}
                 : action.id == "staff room bait"     ? Vector3{970, 0, -40}
                 : action.id == "shop wait spot"      ? Vector3{590, 0, -170}
                 : action.id == "staff door outside"  ? Vector3{790, 0, -35}
                 : action.id == "power entrance"      ? Vector3{1400, -1280, 180} // B1 widened by SpreadBasement (FX)
                 : action.id == "doll room bait"  ? s.Find("doll.bait")->transform.position
                 : action.id == "main hall west"  ? Vector3{-400, 0, -100}
                 : action.id == "main hall east"  ? Vector3{100, 0, -150}
                                                  : Vector3{-525, 0, 400};
        else {
          if (!item)
            Fail(a, "missing design ID");
          goal = item->transform.position;
          if (item->behavior == ContentBehavior::Passage) {
            auto m = item->transform.ToMatrix();
            auto start = m.TransformPoint(item->entryPoint),
                 end = m.TransformPoint(item->exitPoint);
            goal = PrototypeMath::Distance(a.player->GetPosition(), start) <
                           PrototypeMath::Distance(a.player->GetPosition(), end)
                       ? start
                       : end;
          }
          goal.y = a.player->GetPosition().y;
        }
        if (action.kind == "point" && s.chapter == 1) {
          goal.x *= s.Tune("spaceScale1", 1.f);
          goal.z *= s.Tune("spaceScale1", 1.f);
        }
        GameplaySpace planning = a.space;
        for (auto &b : a.contentScene->gameplay)
          if (b.door && !b.door->state.locked &&
              b.obstacle < planning.obstacles.size() &&
              !(b.item.role == "shutter" && s.shutters[b.item.designID].closed))
            planning.obstacles[b.obstacle].enabled = false;
        path = planning.FindPath(a.player->GetPosition(), goal,
                                 a.config.playerRadius, a.config.playerHeight);
        if (path.empty())
          Fail(a, "no reachable path with current doors and collision");
        if ((path.back() - goal).Length() >
            (item ? item->interactionRadius : 30) + 10)
          Fail(a, "path ends outside interaction range");
        goal = path.back();
      }
      const auto p = a.player->GetPosition();
      if (action.kind == "point" && PrototypeMath::Distance(p, goal) < 35) {
        Next(a);
        return;
      }
      if (item && item->behavior == ContentBehavior::Passage &&
          PrototypeMath::Distance(p, goal) < 30) {
        Next(a);
        return;
      }
      while (waypoint + 1 < path.size() &&
             PrototypeMath::Distance(p, path[waypoint]) < 15)
        ++waypoint;
      Vector3 destination = path[waypoint];
      for (std::size_t i = waypoint + 1; i < path.size(); ++i)
        if (a.space.CanTraverse(p, path[i], a.config.playerRadius,
                                a.config.playerHeight)) {
          destination = path[i];
          waypoint = i;
        }
      Vector3 delta = destination - p;
      a.orbit->ApplyRemoteLook(std::atan2(delta.x, delta.z) * 57.2957795f, 12);
      if (PrototypeMath::Distance(p, goal) < 24)
        settle += dt;
      else
        settle = 0;
      if (settle == 0 && footClock >= .18f && s.cut <= 0) {
        command.feet.push_back(a.player->GetLastFoot() == 0 ? 1 : 0);
        footClock = 0;
      }
      if (settle > .9f && a.player->GetSpeed() < 8)
        complete = true;
      const float steering = a.orbit->GetYaw();
      if (!a.space.CanTraverse(p, destination, a.config.playerRadius,
                               a.config.playerHeight))
        for (auto &b : a.contentScene->gameplay) {
          if (!b.door || b.door->state.targetOpen || b.door->state.locked ||
              (b.item.role == "shutter" && s.shutters[b.item.designID].closed))
            continue;
          if (PrototypeMath::Distance(p, b.item.transform.position) <
                  b.item.interactionRadius * .8f &&
              std::abs(p.y - b.item.transform.position.y) < 200) {
            Look(a,
                 b.item.transform.ToMatrix().TransformPoint(b.item.entryPoint));
            auto selected = a.SelectInteraction();
            if (selected.kind ==
                    BabyDollApplication::InteractionKind::Authored &&
                a.contentScene->gameplay[selected.index].item.designID ==
                    b.item.designID) {
              command.interact = true;
              command.feet.clear();
              break;
            }
            a.orbit->ApplyRemoteLook(steering, 12);
          }
        }
      if (elapsed > 45)
        Fail(a, "movement timeout");
    } else if (action.kind == "use" || action.kind == "crawl") {
      if (!item)
        Fail(a, "missing design ID");
      auto focus = item->transform.ToMatrix().TransformPoint(item->entryPoint);
      if (action.kind == "crawl") {
        auto end = item->transform.ToMatrix().TransformPoint(item->exitPoint);
        if (PrototypeMath::Distance(a.player->GetPosition(), end) <
            PrototypeMath::Distance(a.player->GetPosition(), focus))
          focus = end;
        focus.y += 60;
      }
      Look(a, focus);
      if (action.kind == "crawl" && a.traversal->IsActive()) {
        if (footClock >= .35f) {
          command.feet.push_back(a.traversal->GetLastFoot() == 0 ? 1 : 0);
          footClock = 0;
        }
      } else if (pressed)
        complete = true;
      else if (elapsed > (action.kind == "crawl" ? .01f : .6f) && s.cut <= 0) {
        const auto selected = a.SelectInteraction();
        bool match =
            action.kind == "crawl"
                ? selected.kind ==
                      BabyDollApplication::InteractionKind::Traversal
                : selected.kind ==
                          BabyDollApplication::InteractionKind::Authored &&
                      a.contentScene->gameplay[selected.index].item.designID ==
                          action.id;
        if (match) {
          command.interact = true;
          pressed = true;
        }
      }
      if (elapsed > 8)
        Fail(a, "T cannot select / complete the intended interaction");
    }
    if ((action.kind == "flag" || action.kind == "chapter") &&
        elapsed > action.seconds)
      Fail(a, "expected event never completed");
    a.Simulate(command, dt);
    if (action.kind == "move" && action.id == "TRG01_12" && s.chapter == 2)
      complete = true;
    if (action.kind == "crawl" && command.interact && !a.traversal->IsActive())
      Fail(a, "selected cabinet rejected traversal entry");
    a.Present(dt);
    a.PresentScenarioCamera();
    if (complete)
      Next(a);
  }
  void OnUpdate(const InputState &, float) override {
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("flow Play initialization failed");
    auto &a = *c->GetSession();
    a.paused = true;
    for (int i = 0; i < 12 && index < actions.size(); ++i)
      Tick(a);
    if (index == actions.size()) {
      LevelScenarioTests::Check(
          a.levelScenario->chapter == 2 &&
              a.levelScenario->Flag("staff.trapped") &&
              !a.levelScenario->Flag("card1") &&
              (firstFloorOnly || a.progress.stage == EscapeStage::Cleared),
          "document flow: tutorial, glass breach, actual chick trap, card "
          "consumed, B1F reached");
      for (const char *id : {"TRG01_01", "TRG01_02", "TRG01_03", "TRG01_04",
                             "TRG01_05", "TRG01_07", "TRG01_08", "TRG01_09",
                             "TRG01_10", "TRG01_11", "TRG01_12", "TRG01_13"})
        LevelScenarioTests::Check(a.levelScenario->fired.contains(id), id);
      LevelScenarioTests::Check(
          !a.levelScenario->Flag("movement.failed"),
          "authored creature sequences reached their targets");
      std::printf("walking doll max tilt %.1f deg over %d frames\n", maxWalkTilt, walkTiltSamples);
      // The voxel teddy tilts procedurally; an authored character (Characters.json) is posed by its clips.
      if (a.doll) LevelScenarioTests::Check(walkTiltSamples > 30 && maxWalkTilt < 25,"walking player doll stays upright (no baked tilt)");
      else std::printf("authored player character: voxel doll tilt check skipped\n");
      ScenarioPerformance::Print();
      fixture.editor->StopPlay(fixture.selection);
      fixture.engine->RequestExit();
      ++index;
    }
  }
  void OnGui() override {
    fixture.OnGui();
    if (auto *c = PrototypeMap::active; c && c->IsReady())
      c->GetSession()->DrawScenario();
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};

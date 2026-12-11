#include "HeldItemInteractionTests.h"
#include "Engine.h"
#include "LevelScenarioTests.h"
#include "InteractionOverlaps.h"
#include "PlayerUi.h"
#include "PoseAnimatorComponent.h"
#include <algorithm>
#include <stdexcept>
namespace {
void Check(bool ok, const char *text) { LevelScenarioTests::Check(ok,text); }
}
struct HeldItemInteractionTests::Impl {
  LevelScenarioTests fixture;
  bool done = false;
};
HeldItemInteractionTests::HeldItemInteractionTests() : impl(std::make_unique<Impl>()) {}
HeldItemInteractionTests::~HeldItemInteractionTests() = default;
bool HeldItemInteractionTests::OnInitialize(Engine &engine) {
  impl->fixture.mapPath = "Game/Content/Maps/L_1F_Exhibition.level.json";
  return impl->fixture.OnInitialize(engine);
}
void HeldItemInteractionTests::OnUpdate(const InputState &, float) {
  if (impl->done) return;
  auto *map = PrototypeMap::active;
  if (!map) return;
  map->Prepare();
  Check(map->IsReady(),"held-item fixture starts actual 1F");
  auto &app = *map->GetSession();
  app.HandleWidgetMenu({},0);
  CheckItems(app);
  impl->done = true;
  impl->fixture.engine->RequestExit();
}
void HeldItemInteractionTests::OnShutdown() noexcept { impl->fixture.OnShutdown(); }
void HeldItemInteractionTests::CheckItems(BabyDollApplication &a) {
  const auto original = a.contentScene->gameplay;
  auto find = [&](bool radio) {
    auto it = std::find_if(original.begin(),original.end(),[&](const auto &b) {
      return b.item.behavior==ContentBehavior::Lure && (b.item.role=="radio")==radio;
    });
    Check(it!=original.end(),radio?"1F radio exists":"1F duck exists");
    return *it;
  };
  const auto duck = find(false);
  // Current 1F reception radio is story scenery, not a pickup. Exercise the
  // carryable radio rules using that real root without changing the map asset.
  ContentGameplayBinding radio;
  if (auto it = std::find_if(original.begin(),original.end(),[](const auto &b) {
        return b.item.behavior==ContentBehavior::Lure && b.item.role=="radio";
      }); it != original.end()) radio=*it;
  else {
    auto item=std::find_if(a.contentScene->document.items.begin(),a.contentScene->document.items.end(),
      [](const auto &i) { return i.designID=="radio.target"; });
    Check(item!=a.contentScene->document.items.end(),"actual 1F reception radio exists for carryable-radio fixture");
    radio.item=*item;
    radio.item.transform=ContentWorldTransform(*a.contentScene,*item);
    radio.root=a.contentScene->runtimeRoots.at(item->id);
    radio.item.behavior=ContentBehavior::Lure; radio.item.role="radio"; radio.item.keyID=65534;
  }
  auto sensors = std::move(a.interactionOverlaps);
  a.aiEnabled = false;
  a.paused = a.inspect = false;
  a.levelScenario->cut = 0;
  a.levelScenario->runs.clear();
  a.levelScenario->lures.clear();
  // Reproduce the reported bug using the real floor, authored table and roots.
  auto table = std::find_if(original.begin(),original.end(),[&](const auto &b) {
    if (b.table<0 || a.tables[b.table]->IsBroken()) return false;
    for (const auto &entry : a.tables[b.table]->EntryCandidates(a.space,a.config.playerRadius,a.config.playerHeight))
      if (entry.allowed && entry.safe && a.tables[b.table]->CanEnter(entry.position,a.space,a.config.playerRadius,a.config.playerHeight)) return true;
    return false;
  });
  Check(table!=original.end(),"actual 1F has an enterable hiding table");
  auto *hiding = a.tables[table->table];
  Vector3 entry;
  for (const auto &v : hiding->EntryCandidates(a.space,a.config.playerRadius,a.config.playerHeight))
    if (v.allowed && v.safe && hiding->CanEnter(v.position,a.space,a.config.playerRadius,a.config.playerHeight)) { entry=v.position; break; }
  for (const auto &sample : {radio,duck}) {
    a.contentScene->gameplay = {sample};
    auto &held = a.contentScene->gameplay[0];
    held.acquired = true; held.lureRemaining = 0; held.destroyed = false;
    a.inventory->Restore({0,held.item.keyID});
    a.player->SetMode(PlayerMode::Moving); a.player->Teleport(entry);
    a.StepContentGameplay(0);
    auto *root = a.world->FindGameObject(held.root);
    Check(root && root->GetParent()==a.GetPlayerHandAnchor(1),"bait is attached to hand before hiding");
    a.Interact(table->table);
    Check(a.player->GetMode()==PlayerMode::Hidden && a.inventory->Get(1)==0,
          "hiding puts down the held bait before entering");
    auto ground = a.space.GroundHeight(held.item.transform.position,entry.y);
    Check(!held.acquired && held.lureRemaining==0 && root->GetParent()==nullptr && ground &&
      std::abs(held.item.transform.position.y-*ground-20)<.1f &&
      (root->GetComponent<TransformComponent>()->GetWorldPosition()-held.item.transform.position).Length()<.1f,
      "radio/duck stays detached and visible at a supported world floor point");
    const auto side = entry-hiding->center;
    Check((held.item.transform.position-hiding->center).Dot(side)>0,
          "table drop remains on the approached side");
    const auto at = root->GetComponent<TransformComponent>()->GetWorldPosition();
    a.player->Teleport(entry+Vector3{100,0,0}); a.StepContentGameplay(0);
    Check((root->GetComponent<TransformComponent>()->GetWorldPosition()-at).Length()<.1f,
          "dropped bait does not move with the player");
    auto saved = a.CaptureContentGameplay(); a.RestoreContentGameplay(saved);
    Check(root->GetParent()==nullptr && (root->GetComponent<TransformComponent>()->GetWorldPosition()-at).Length()<.1f,
          "checkpoint item state restores the floor position without a hand parent");
    a.player->SetMode(PlayerMode::Moving); a.occupiedTable=-1; hiding->Leave();
  }
  // Controlled geometry for exchanges, blocked floors and device selection.
  a.tables.clear(); a.deletedTables.clear();
  a.traversal->Reset(); a.traversal->links.clear(); a.doorEnabled=false;
  a.space={}; a.space.halfWidth=a.space.halfDepth=1000;
  const auto configure = [](ContentGameplayBinding &b, Vector3 position, int key) {
    b.item.transform={}; b.item.transform.position=position;
    b.item.halfExtents={12,10,12}; b.item.collisionOffset={}; b.item.entryPoint={};
    b.item.interactionBoxCenter={}; b.item.interactionBoxHalf={120,160,120};
    b.item.interactionRadius=150; b.item.enabled=true; b.item.keyID=key;
    b.acquired=false; b.destroyed=false; b.lureRemaining=0;
    b.item.activationCondition.clear(); b.item.unlockCondition.clear();
  };
  const auto prepare = [&] {
    a.contentScene->gameplay={radio,duck};
    configure(a.contentScene->gameplay[0],{0,20,0},7001);
    configure(a.contentScene->gameplay[1],{0,20,70},7002);
    auto &held=a.contentScene->gameplay[0]; held.acquired=true;
    a.inventory->Restore({101,7001});
    a.player->SetMode(PlayerMode::Moving); a.player->Teleport({});
    a.playerActionRemaining=a.playerActionLockRemaining=0;
    a.interactionLatch={}; a.doorCooldownRemaining=0;
    a.levelScenario->readID.clear(); a.levelScenario->mini={};
    a.levelScenario->lures.clear(); a.levelScenario->runs.clear(); a.levelScenario->cut=0;
    a.StepContentGameplay(0);
    auto *camera=a.camera->GetGameObject()->GetComponent<TransformComponent>();
    camera->SetPosition({0,100,-200}); camera->SetRotation({15,0,0});
  };
  prepare();
  auto selected=a.SelectInteraction();
  Check(selected.kind==BabyDollApplication::InteractionKind::Authored && selected.index==1,
        "a second pickup can be selected while bait is in hand");
  const auto targetPosition=a.contentScene->gameplay[1].item.transform.position;
  a.UseHand(1);
  Check(a.inventory->Holds(7002) && a.inventory->GetCard()==101 &&
        a.contentScene->gameplay[1].acquired && !a.contentScene->gameplay[0].acquired &&
        (a.contentScene->gameplay[0].item.transform.position-targetPosition).Length()<.1f,
        "exchange takes B and leaves A at B's position without consuming the card");
  Check(a.contentScene->gameplay[0].lureRemaining==0 &&
        a.world->FindGameObject(a.contentScene->gameplay[0].root)->GetParent()==nullptr,
        "exchanged bait remains visible and inactive in the world");
  // Elevated B: preserve its support surface, rather than placing A inside it.
  prepare(); a.contentScene->gameplay[1].item.transform.position={0,90,70};
  a.space.obstacles={{{-80,0,20},{80,80,120}}};
  Check(a.SwapHeldItem(a.contentScene->gameplay[1]) &&
        std::abs(a.contentScene->gameplay[0].item.transform.position.y-90)<.1f,
        "exchange on a table preserves B's support surface");
  a.space.obstacles.clear();
  prepare(); a.contentScene->gameplay[1].item.transform.position={0,20,a.config.playerRadius};
  const auto occupied=a.contentScene->gameplay[1].item.transform.position;
  Check(a.DropScenarioItem(false) &&
    PrototypeMath::Distance(a.contentScene->gameplay[0].item.transform.position,occupied)>=29,
    "an occupied drop point searches neighbouring floor without stacking items");
  prepare(); a.space.baseGroundEnabled=false;
  Check(!a.DropScenarioItem(false) && a.inventory->Holds(7001) && a.contentScene->gameplay[0].acquired,
        "no supporting floor preserves the held item");
  a.space.baseGroundEnabled=true;
  prepare(); a.space.obstacles={{{-1000,-10,-1000},{1000,300,1000}}};
  Check(!a.DropScenarioItem(false) && a.inventory->Holds(7001),
        "a fully blocked drop does not destroy or consume the item");
  a.space.obstacles.clear();
  prepare(); a.contentScene->gameplay[1].acquired=true; a.contentScene->gameplay[1].lureRemaining=5;
  Check(!a.SwapHeldItem(a.contentScene->gameplay[1]) && a.inventory->Holds(7001),
        "an active lure cannot be exchanged or picked up");
  // Use the production selection + UseHand route for each device type.
  auto doorIt=std::find_if(original.begin(),original.end(),[](const auto &b) { return b.door!=nullptr; });
  Check(doorIt!=original.end(),"door fixture exists");
  for (const std::string role : {"door","generator","convpanel"}) {
    prepare();
    auto &target=a.contentScene->gameplay[1];
    if (role=="door") {
      target=*doorIt; configure(target,{0,60,70},7003);
      target.door->Restore({false,false,0});
      target.item.behavior=ContentBehavior::Door; target.item.role="test.door";
      target.item.openedBy.clear(); target.item.designID="test.carry.door";
      target.obstacle=static_cast<std::size_t>(-1);
    } else {
      target.item.behavior=ContentBehavior::Mechanism; target.item.role=role;
      target.item.reusableDevice=true; target.item.completionFlag.clear();
      target.item.designID="test.carry."+role; target.door=nullptr;
    }
    a.playerActionKind="carryIdle";
    selected=a.SelectInteraction();
    Check(selected.kind==BabyDollApplication::InteractionKind::Authored && selected.index==1,
          "held bait allows device selection");
    a.UseHand(1); a.StepContentGameplay(0);
    Check(a.inventory->Holds(7001) && a.contentScene->gameplay[0].acquired &&
      a.playerActionKind=="carryIdle" && a.playerActionRemaining==0 &&
      a.world->FindGameObject(a.contentScene->gameplay[0].root)->GetParent()==a.GetPlayerHandAnchor(1),
      "door/generator/controller use preserves item and carrying animation");
    Check(role=="door" ? target.door->state.targetOpen : a.levelScenario->mini.mode==role,
          "device actually opens or starts while carrying bait");
  }
  std::printf("[PASS] all held-item interaction regression checks completed\n");
}

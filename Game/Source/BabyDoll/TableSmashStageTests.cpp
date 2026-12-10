#include "LevelScenarioTests.h"
#include "BabyDollApplication.h"
#include "HideTableComponent.h"
#include "HideTableStages.h"
#include "HidingAuthoring.h"
#include "LevelScenario.h"
#include "StitchBrainComponent.h"
#include "Component/StaticMeshComponent.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

void LevelScenarioTests::CheckTableSmashStages(BabyDollApplication &a, const std::string &tableID) {
  auto *binding = a.ScenarioBinding(tableID);
  if (!binding || binding->table < 0) {
    Check(false, "smash stage table is bound");
    return;
  }
  auto *prop = a.tables[binding->table];
  auto *root = a.world->FindGameObject(binding->root);
  GameObject *damagedSlot = nullptr, *debrisSlot = nullptr, *intact = nullptr;
  for (auto *child : root ? root->GetChildren() : std::vector<GameObject *>{}) {
    if (const auto *slot = child->GetComponent<HideTableStageComponent>())
      (slot->stage == 0 ? damagedSlot : debrisSlot) = child;
    else if (const auto *mesh = child->GetComponent<StaticMeshComponent>();
             mesh && !child->GetComponent<PrototypeHidingAnchorComponent>() && mesh->GetStaticMesh())
      intact = child;
  }
  Check(damagedSlot && debrisSlot && intact,
        "placed hiding spot carries damaged and debris art slots beside its table art");
  if (!damagedSlot || !debrisSlot || !intact)
    return;
  const auto lifetime = prop->Capture();
  const auto before = a.brain->Capture();
  const bool ai = a.aiEnabled;

  // Real smash: hide in a spent table while chasing Stitch stands at it.
  prop->Restore({0, false, false});
  const auto exits = prop->AvailableExits(a.space, a.config.playerRadius, a.config.playerHeight);
  if (exits.empty()) {
    Check(false, "smash stage table has a standing exit");
    return;
  }
  a.player->Teleport(exits.front());
  a.Interact(binding->table);
  Check(a.player->GetMode() == PlayerMode::Hidden && a.occupiedTable == binding->table,
        "player hides in the spent table for the smash");
  // A spent table occupied as breakable, as after a second hide in a chase.
  prop->Enter(true, exits.front());
  // The scenario runs Stitch's AI only while it is shown and not scripted.
  const bool placed = a.monsterPlaced, visible = a.levelScenario->visible;
  a.levelScenario->visible = true;
  a.levelScenario->scriptMonster = false;
  a.aiEnabled = true;
  auto attack = before;
  attack.action = StitchAction::Smashing;
  attack.actionTime = 0;
  attack.movement.Reset(prop->center, 0);
  a.brain->Restore(attack);
  const float step = 1.f / 120;
  float struck = -1, broke = -1;
  int stageAfterStrike = -1;
  for (int i = 1; i <= 480 && broke < 0; ++i) {
    a.Simulate({}, step);
    if (struck >= 0 && stageAfterStrike < 0)
      stageAfterStrike = binding->tableStage;
    if (struck < 0 && prop->IsDamaged())
      struck = i * step;
    if (prop->IsBroken())
      broke = i * step;
  }
  std::printf("  smash strikes at %.3fs and %.3fs (config %.2f / %.2f)\n", struck, broke,
              a.config.smashStrikeTime, a.config.smashTime);
  Check(struck > 0 && std::abs(struck - a.config.smashStrikeTime) < .05f && broke > struck &&
            std::abs(broke - a.config.smashTime) < .05f,
        "smash lands its first strike at smashStrikeTime and breaks the table at smashTime");
  Check(stageAfterStrike == 1, "the first strike shows the damaged stage before the table breaks");
  a.Simulate({}, step); // presentation follows on the next content step
  Check(binding->tableStage == 2, "the second strike shows the debris stage");

  // Art swap: empty slots keep the table art; filled slots replace it.
  const auto show = [&](HideTableSnapshot s) {
    prop->Restore(s);
    a.StepContentGameplay(0);
  };
  binding->tableStage = -1;
  show({0, false, true});
  Check(intact->IsActiveSelf() && !damagedSlot->IsActiveSelf() && !binding->tableStageArt,
        "an empty damaged slot keeps the table art as a stand-in");
  const auto mesh = intact->GetComponent<StaticMeshComponent>()->GetStaticMesh();
  auto *damagedArt = static_cast<StaticMeshComponent *>(damagedSlot->AddComponent(std::make_unique<StaticMeshComponent>()));
  auto *debrisArt = static_cast<StaticMeshComponent *>(debrisSlot->AddComponent(std::make_unique<StaticMeshComponent>()));
  damagedArt->SetStaticMesh(mesh);
  binding->tableStage = 0;
  show({0, false, true});
  Check(!intact->IsActiveSelf() && damagedSlot->IsActiveSelf() && !debrisSlot->IsActiveSelf() && binding->tableStageArt,
        "damaged art replaces the table after the first strike");
  show({0, true, true});
  Check(intact->IsActiveSelf() && !damagedSlot->IsActiveSelf() && !binding->tableStageArt,
        "an empty debris slot falls back to the table art stand-in");
  debrisArt->SetStaticMesh(mesh);
  binding->tableStage = 1;
  show({0, true, true});
  Check(!intact->IsActiveSelf() && !damagedSlot->IsActiveSelf() && debrisSlot->IsActiveSelf() && binding->tableStageArt,
        "debris art replaces the table once it breaks");
  binding->tableStage = -1;
  show(lifetime);
  Check(intact->IsActiveSelf() && !damagedSlot->IsActiveSelf() && !debrisSlot->IsActiveSelf(),
        "restoring an intact table brings its art back and hides both slots");
  damagedSlot->RemoveComponent(damagedArt);
  debrisSlot->RemoveComponent(debrisArt);

  a.brain->Restore(before);
  a.aiEnabled = ai;
  a.monsterPlaced = placed;
  a.levelScenario->visible = visible;
}

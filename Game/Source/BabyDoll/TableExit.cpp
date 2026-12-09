#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "HideTableComponent.h"
#include "PlayerMoveComponent.h"
#include "PoseAnimatorComponent.h"
#include "TableExitRecovery.h"
#include <algorithm>
#include <vector>

bool BabyDollApplication::AdvanceTableExit(float deltaTime) {
  exitTime += deltaTime;
  const float alpha =
      std::clamp(exitTime / (std::max)(exitDuration, .001f), 0.f, 1.f);
  float travel = alpha * alpha * (3.f - 2.f * alpha);
  if (exitPushOut && playerAnimator)
    if (const auto motion = playerAnimator->RootMotionProgress(
            playerCharacter.Clip("hideExit"), alpha))
      travel = *motion;
  const auto next = Vector3::Lerp(exitStart, exitDestination, travel);
  if (!exitPushOut ||
      space.CanTraverse(player->GetPosition(), next, config.playerRadius, 75.f))
    player->Teleport(next);
  if (alpha < 1.f)
    return true;

  std::vector<Vector3> candidates{exitDestination, exitStart,
                                  hideEntryPosition};
  if (occupiedTable >= 0 && occupiedTable < int(tables.size()) &&
      tables[occupiedTable]) {
    const auto exits = tables[occupiedTable]->AvailableExits(
        space, config.playerRadius, config.playerHeight, &hideEntryPosition);
    candidates.insert(candidates.end(), exits.begin(), exits.end());
  }
  const auto landing =
      SafeTableExitLanding(space, player->GetPosition(), candidates,
                           config.playerRadius, config.playerHeight);
  if (!landing)
    return false; // Caller uses the existing caught/checkpoint recovery.
  player->Teleport(*landing);
  if (levelScenario && occupiedTable >= 0)
    for (const auto &binding : contentScene->gameplay)
      if (binding.table == occupiedTable) {
        ScenarioEvent("exit", binding.item.designID);
        break;
      }
  player->SetMode(PlayerMode::Moving);
  occupiedTable = -1;
  return true;
}

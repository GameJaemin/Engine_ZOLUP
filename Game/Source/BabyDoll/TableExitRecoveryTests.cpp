#include "ContentAuthoringTests.h"
#include "PlayerMoveComponent.h"
#include "TableExitRecovery.h"
#include <array>
#include <functional>

void ContentAuthoringTests::CheckTableExitRecovery(BabyDollApplication &a) {
  GameplaySpace clear;
  std::array<Vector3, 2> exits{{{70, 0, 0}, {-70, 0, 0}}};
  auto landing = SafeTableExitLanding(clear, {}, exits, 10, 120);
  Check(landing && landing->Length() < .01f,
        "table exit may finish at its current safe standing point");
  auto blocked = clear;
  blocked.obstacles.push_back({{-20, 80, -20}, {20, 200, 20}});
  landing = SafeTableExitLanding(blocked, {}, exits, 10, 120);
  Check(landing && landing->x > 0 && blocked.IsFree(*landing, 10, 120),
        "a new low ceiling triggers a reachable standing landing search");
  blocked.obstacles.push_back({{25, 0, -100}, {35, 200, 100}});
  landing = SafeTableExitLanding(blocked, {}, exits, 10, 120);
  Check(landing && landing->x < 0 && blocked.CanTraverse({}, *landing, 10, 75),
        "table exit recovers to the other reachable side without crossing a "
        "new wall");
  blocked.obstacles.push_back({{-11, 0, -11}, {11, 200, 11}});
  Check(!SafeTableExitLanding(blocked, {}, exits, 10, 120),
        "fully obstructed exit rejects a standing transition and requests "
        "recovery");
  clear.baseGroundEnabled = false;
  Check(!SafeTableExitLanding(clear, {}, exits, 10, 120),
        "exit recovery never chooses unsupported air");
  clear.groundPatches.push_back({{-200, 0, -200}, {200, 0, 200}, 640, 640, 0});
  std::array<Vector3, 1> upper{{{70, 640, 0}}};
  Check(!SafeTableExitLanding(clear, {}, upper, 10, 120),
        "exit recovery never jumps to a different floor");

  const auto position = a.player->GetPosition();
  const auto mode = a.player->GetMode();
  auto space = a.space;
  const auto start = a.exitStart, destination = a.exitDestination,
             entry = a.hideEntryPosition;
  const auto time = a.exitTime, duration = a.exitDuration;
  const bool forced = a.exitPushOut;
  const int occupied = a.occupiedTable;
  struct Restore {
    std::function<void()> f;
    ~Restore() { f(); }
  } restore{[&] {
    a.player->Teleport(position);
    a.player->SetMode(mode);
    a.space = std::move(space);
    a.exitStart = start;
    a.exitDestination = destination;
    a.hideEntryPosition = entry;
    a.exitTime = time;
    a.exitDuration = duration;
    a.exitPushOut = forced;
    a.occupiedTable = occupied;
  }};
  a.space = {};
  const float r = a.config.playerRadius;
  a.space.obstacles.push_back({{-r - 5, 80, -r - 5}, {r + 5, 200, r + 5}});
  a.space.obstacles.push_back({{r + 6, 0, -200}, {r + 16, 200, 200}});
  a.exitStart = a.hideEntryPosition = {-120, 0, 0};
  a.exitDestination = {120, 0, 0};
  a.exitDuration = 1;
  a.exitTime = 0;
  a.exitPushOut = true;
  a.occupiedTable = -1;
  a.player->Teleport({});
  a.player->SetMode(PlayerMode::Exiting);
  Check(a.AdvanceTableExit(1) && a.player->GetMode() == PlayerMode::Moving &&
            a.player->GetPosition().x < 0 &&
            a.space.IsFree(a.player->GetPosition(), r, a.config.playerHeight),
        "actual push-out completion uses a safe recovered standing position");
  a.space.obstacles.push_back({{-r - 1, 0, -r - 1}, {r + 1, 200, r + 1}});
  a.exitTime = 0;
  a.player->Teleport({});
  a.player->SetMode(PlayerMode::Exiting);
  Check(!a.AdvanceTableExit(1) && a.player->GetMode() != PlayerMode::Moving,
        "actual push-out completion never marks a trapped body as standing");
}

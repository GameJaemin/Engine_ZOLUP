#pragma once
#include "LevelScenarioTests.h"

// --hide-smash-review: on the real 1F map, the doll hides in the main hall
// table (L1:hallhidewest) while Stitch chases; he comes, smashes the spent
// table and the doll rolls out. Saves the game camera at four moments as
// Intermediate/HideSmash_<n>.rgba (1280 x 720): hidden, mid-smash, mid-roll,
// after the roll.
// --hide-table-review (tables = true): an exhibit room table (tutorial) and
// the hall table, each seen from outside and from hiding in it
// (Intermediate/HideTable_<n>.rgba).
struct HideSmashReviewTests final : IApplication {
  LevelScenarioTests fixture;
  explicit HideSmashReviewTests(bool tableViews = false) : tables(tableViews) {}
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override { fixture.OnShutdown(); }

private:
  void UpdateTables(BabyDollApplication &a);
  bool tables = false, outside = false;
  int settle = 0;
  Transform outsidePose;
  bool started = false, requested = false;
  int table = -1, shot = 0, waitFrames = 0;
  float time = 0, smashStart = -1, brokeAt = -1;
};

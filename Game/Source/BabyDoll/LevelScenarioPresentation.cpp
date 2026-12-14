#include "LevelScenarioPresentation.h"

auto ScenarioPresentation::FirstFloorGoal(const LevelScenario &s, bool inPassage, bool hasItem,
                           bool doorOpen, bool creatureInside) -> Goal {
  if (s.chapter != 1)
    return {!s.Flag("power")            ? "connector.slot"
            : !s.Flag("elevator.power") ? "generator"
            : !s.Flag("card2")          ? "L2:cardkey"
            : !s.Flag("belt.up")        ? "belt.panel"
                                        : "cargo.reader",
            11, 5};
  if (!s.fired.contains("TRG01_02"))
    return {"L1:ul10we2moal6m", 0, 0};
  // L_1F: the hall map stand starts TRG01_04 (the pamphlet is decoration).
  // Older combined maps without it still use the pamphlet.
  if (!s.fired.contains("TRG01_04"))
    return {s.Find("L1:map_stand") ? "L1:map_stand" : "pamphlet", 1, 4};
  if (!s.Flag("toilet.visited"))
    return {"toilet.m", 2, 0};
  if (s.stage <= 7) {
    if (doorOpen && s.stage == 6)
      return {"toilet.m", 2, 0};
    return {inPassage ? "L1:lv4qmw2wxfogo" : "L1:hnqevqhjodvz4",
            inPassage ? 4 : 3, inPassage ? 2 : 1};
  }
  if (s.stage == 8)
    return {"L1:lv4qmw2wxfogo", 4, 2};
  if (!s.Flag("glass.breached"))
    return {"TRG01_08", 18, 8};
  if (!s.Flag("broken:break.table"))
    return {"L1:lv4mvn4a4wfhy", 4, 2};
  if (!s.fired.contains("TRG01_09"))
    return {"TRG01_09", 5, 9};
  // The inner card reader needs the temporary staff card first.
  if (!s.Flag("staff.opened") && s.stage < 13)
    return {"L1:e7l2ooiqoed2e", 6, 1};
  if (!s.Flag("card1") && !s.Flag("stairs.unlocked"))
    return {"L1:lvab69m64p2g1", 6, 4};
  if (!s.Flag("staff.opened"))
    return {"staff.lever", 6, 0};
  if (!s.fired.contains("TRG01_10"))
    return {hasItem ? "staff.room" : "L1:lv6spsc3lkr2a", hasItem ? 8 : 7, 3};
  if (!s.Flag("staff.trapped"))
    return {"staff.door", 9, 0};
  return {s.Flag("stairs.unlocked") ? "TRG01_12" : "stairs.door", 10, 5};
}

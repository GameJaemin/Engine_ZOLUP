#pragma once
#include "ContentScene.h"
#include <string>
#include <string_view>
#include <vector>

// Design IDs the 1F/B1F story code looks up by name (LevelScenario*). A placed
// object carrying one of these IDs must not be renamed or deleted. Play checks
// the map against this list and names every missing ID in the editor log, so a
// broken reference is reported at once instead of failing silently mid-story.
// Reusable maps (ContentMapComponent, generic mode) do not need any of them.
namespace StoryIDs {
inline const std::vector<std::string_view> &Required() {
  static const std::vector<std::string_view> ids = {"L1:e7l2ooiqoed2e", "L1:hnqevqhjodvz4", "L1:io8wadezodu9y", "L1:lv4qmw2wxfogo", "L1:lv6spsc3lkr2a", "L1:lv7ns26lrwbqc", "L1:lvab69m64p2g1", "L1:nkdmkvfuzi481", "L1:ul10we2moal6m", "L2:0vjzctb9mrbl8", "L2:4ekb8zeopjwyt", "L2:cardkey", "L2:connector", "L2:datzrwb2mqkru", "L2:eve67czrnqrla", "L2:j0gc3o2vmr954", "L2:k32b7y9emqtde", "L2:radio_shelf", "TRG01_02", "TRG01_04", "TRG01_05", "TRG01_08", "TRG01_09", "TRG01_10", "TRG01_12", "b1.hall", "b1.landing", "b1.start", "b1.top", "barricade.approach", "belt.bottom", "belt.finish", "belt.panel", "belt.start", "belt.top", "cargo.reader", "connector.slot", "control.room", "doll.bait", "doll.room", "doll.shutter", "generator", "monster.1", "monster.2", "pamphlet", "player.start", "radio.target", "shutter.panel", "staff.door", "staff.lever", "staff.room", "stairs.approach", "stairs.door", "toilet.f", "toilet.m", };
  return ids;
}
// IDs used only on B1F (chapter 2). The rest belong to 1F (chapter 1).
inline bool Basement(std::string_view id) {
  for (std::string_view prefix : {"L2:", "b1.", "belt.", "doll."})
    if (id.starts_with(prefix)) return true;
  for (std::string_view name : {"cargo.reader", "connector.slot", "control.room", "generator", "monster.2", "shutter.panel"})
    if (id == name) return true;
  return false;
}
// A floor map (L_1F_Exhibition, L_B1F_Factory) checks only its own floor's IDs.
inline std::vector<std::string> Missing(const ContentDocument &document, bool firstFloor = true, bool basement = true) {
  std::vector<std::string> out;
  for (auto id : Required()) {
    if (!(Basement(id) ? basement : firstFloor)) continue;
    bool found = false;
    for (const auto &item : document.items)
      if (item.designID == id) { found = true; break; }
    if (!found)
      out.emplace_back(id);
  }
  return out;
}
} // namespace StoryIDs

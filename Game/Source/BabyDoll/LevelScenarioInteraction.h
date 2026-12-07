#pragma once
#include "LevelScenario.h"

// Read-only guidance shared by selection and the temporary ImGui prompt.
namespace ScenarioInteraction {
enum class Status {
  Optional,
  Ready,
  NeedPower,
  NeedCard,
  NeedTrap,
  NeedGenerator,
  NeedReverse,
  Done,
  NeedCondition
};
inline Status Evaluate(const LevelScenario &s, const std::string &role) {
  const bool power = s.Flag("power"), card = s.Flag("card2"),
             trap = s.Flag("confined"), generator = s.Flag("elevator.power"),
             reverse = s.Flag("belt.up");
  if (role == "connector" || role == "slot")
    return power ? Status::Done : Status::Ready;
  if (role == "card2")
    return card ? Status::Done : power ? Status::Ready : Status::Optional;
  if (role == "generator")
    return generator ? Status::Done
           : !power  ? Status::NeedPower
                     : Status::Ready; // confining first is advised, not required
  if (role == "convpanel")
    return reverse      ? Status::Done
           : !power     ? Status::NeedPower
           : !card      ? Status::NeedCard
           : !generator ? Status::NeedGenerator
                        : Status::Ready;
  if (role == "cargo")
    return !power       ? Status::NeedPower
           : !card      ? Status::NeedCard
           : !generator ? Status::NeedGenerator
           : !reverse   ? Status::NeedReverse
                        : Status::Ready;
  if (role == "beltUp")
    return reverse ? Status::Ready : Status::NeedReverse;
  if (role == "secpanel")
    return card && !trap ? Status::Ready : Status::Optional; // lesson is optional
  if (role == "radio" || role == "doll")
    return power && card && !trap ? Status::Ready : Status::Optional;
  return Status::Optional;
}
inline Status Evaluate(const LevelScenario& s,const ContentItem& item,bool requirementsMet) {
  if(!item.reusableDevice)return Evaluate(s,item.role);
  if(!item.completionFlag.empty()&&s.Flag(item.completionFlag))return Status::Done;
  return requirementsMet?Status::Ready:Status::NeedCondition;
}
} // namespace ScenarioInteraction

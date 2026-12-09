#include "GameKeyBindings.h"
#include "InteractionPromptUi.h"
#include <initializer_list>
bool GameKeyBindings::Allowed(Key key) {
  return key > Key::Unknown && key < Key::Count && key != Key::Escape &&
         key != Key::Enter && key != Key::Tab && key != Key::Space;
}
bool GameKeyBindings::Valid() const {
  for (auto key : values)
    if (!Allowed(key))
      return false;
  const auto unique = [&](std::initializer_list<Action> actions) {
    for (auto a : actions)
      for (auto b : actions)
        if (a != b && values[a] == values[b])
          return false;
    return true;
  };
  // Reuse across different profiles (S = foot / back) is intentional.
  return unique({LeftFoot, CoopRightFoot, CoopUse}) &&
         unique({LeftFoot, SoloRightFoot, SoloUse}) &&
         unique({Forward, Back, Left, Right, Sprint, SoloUse}) &&
         unique({Forward, Back, Left, Right, Sprint, CoopUse});
}
bool GameKeyBindings::Assign(Action action, Key key) {
  if (action < LeftFoot || action >= Count || !Allowed(key))
    return false;
  auto next = *this;
  next.values[action] = key;
  if (!next.Valid())
    return false;
  *this = next;
  return true;
}
const char *GameKeyBindings::ActionName(int action) {
  constexpr const char *names[] = {"왼발 / 퍼즐 파랑",   "협동 오른발 / 분홍",
                                   "솔로 오른발 / 분홍", "협동 상호작용",
                                   "솔로 상호작용",      "앞으로 이동",
                                   "뒤로 이동",          "왼쪽 이동",
                                   "오른쪽 이동",        "달리기"};
  return action >= 0 && action < Count ? names[action] : "기본 키로 초기화";
}
std::string GameKeyBindings::Name(Key key) {
  return InteractionPromptUi::KeyLabel(key);
}
std::string GameKeyBindings::Feet(bool solo) const {
  return Name(values[LeftFoot]) + " / " + Name(RightFoot(solo));
}
std::string GameKeyBindings::Movement() const {
  const std::string move =
      values[Forward] == Key::W && values[Back] == Key::S &&
              values[Left] == Key::A && values[Right] == Key::D
          ? "WASD 이동"
          : "앞 " + Name(values[Forward]) + " · 뒤 " + Name(values[Back]) +
                " · 왼 " + Name(values[Left]) + " · 오른 " +
                Name(values[Right]);
  return move + " · " + Name(values[Sprint]) + " 달리기";
}

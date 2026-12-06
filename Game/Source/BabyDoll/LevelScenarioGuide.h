#pragma once
#include "InteractionAssist.h"
#include "LevelScenarioPresentation.h"
#include "PlayGuideLabels.h"

// Replaceable ImGui presentation. No quest flags, rewards, teleports or saves.
namespace ScenarioGuide {
inline constexpr wchar_t AtlasName[] = L"BabyDoll.Readable.PlayGuide";
inline float Scale(int row, float width) {
  return (std::min)(.65f, width / PlayGuideText::Widths[row]);
}
inline float Height(int row, float width) { return 64 * Scale(row, width); }
inline void Label(ImDrawList *d, int row, ImVec2 p, float width) {
  if (auto id = ScenarioPresentation::LoadLabels(
          AtlasName,
          "Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.png")) {
    const float x = (row % 2) * .5f, y = (row / 2) / PlayGuideText::AtlasRows;
    const float used = PlayGuideText::Widths[row], scale = Scale(row, width);
    d->AddImage(static_cast<ImTextureID>(id), p,
                {p.x + used * scale, p.y + 64 * scale}, {x, y},
                {x + used / 2048, y + 1.f / PlayGuideText::AtlasRows});
  }
}
inline void Row(int row) {
  const float width = (std::min)(720.f, ImGui::GetContentRegionAvail().x);
  Label(ImGui::GetWindowDrawList(), row, ImGui::GetCursorScreenPos(), width);
  ImGui::Dummy({width, Height(row, width) + 4});
}
inline void ShortLabel(ImDrawList *d, int row, ImVec2 p, float width) {
  if (auto id = ScenarioPresentation::LoadLabels(
          AtlasName,
          "Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.png")) {
    const float x = (row % 2) * .5f, y = (row / 2) / PlayGuideText::AtlasRows;
    const float used = PlayGuideText::Widths[row], scale = Scale(row, width);
    d->AddImage(static_cast<ImTextureID>(id), p,
                {p.x + used * scale, p.y + 32 * scale}, {x, y},
                {x + used / 2048, y + 32 / (64 * PlayGuideText::AtlasRows)});
  }
}
inline int RoomLabel(const std::string &name) {
  using namespace PlayGuideText;
  return name.find("인형창고") != std::string::npos   ? RoomDolls
         : name.find("동력") != std::string::npos     ? RoomPower
         : name.find("제어실") != std::string::npos   ? RoomControl
         : name.find("진열대") != std::string::npos   ? RoomDisplay
         : name.find("경비실") != std::string::npos   ? RoomSecurity
         : name.find("메인") != std::string::npos     ? RoomHall
         : name.find("안전") != std::string::npos     ? RoomSafe
         : name.find("화물") != std::string::npos     ? RoomCargo
         : name.find("복도") != std::string::npos     ? RoomUpper
         : name.find("컨베이어") != std::string::npos ? RoomBelt
                                                      : -1;
}
inline bool Button(int row, bool selected = false, float requestedWidth = 0,
                   bool compact = false) {
  ImGui::PushID(row);
  const float width =
      (std::min)(720.f, requestedWidth > 0 ? requestedWidth
                                           : ImGui::GetContentRegionAvail().x);
  auto p = ImGui::GetCursorScreenPos();
  const float height = (compact ? 32.f : 64.f) * Scale(row, width - 16) + 16;
  bool clicked = ImGui::InvisibleButton("##guide", {width, height});
  auto *d = ImGui::GetWindowDrawList();
  d->AddRectFilled(p, {p.x + width, p.y + height},
                   ImGui::IsItemHovered() ? IM_COL32(47, 96, 108, 255)
                                          : IM_COL32(25, 52, 64, 255),
                   7);
  if (selected || ImGui::IsItemFocused())
    d->AddRect(p, {p.x + width, p.y + height}, IM_COL32(247, 202, 94, 255), 7.f,
               2.f, ImDrawFlags_None);
  if (compact)
    ShortLabel(d, row, {p.x + 8, p.y + 8}, width - 16);
  else
    Label(d, row, {p.x + 8, p.y + 8}, width - 16);
  ImGui::PopID();
  return clicked;
}
inline int UseGuide(const std::string &role) {
  using namespace PlayGuideText;
  return role == "radio"                          ? UseRadio
         : role == "doll"                         ? UseToy
         : role == "connector"                    ? UseConnector
         : role == "slot"                         ? UseSocket
         : role == "secpanel"                     ? UseSecurity
         : role == "generator"                    ? UseGenerator
         : role == "convpanel"                    ? UseBeltPanel
         : role == "map"                          ? UseMap
         : role == "cargo"                        ? UseCargo
         : role == "card2"                        ? UseCard
         : role == "beltDown" || role == "beltUp" ? UseBelt
                                                  : -1;
}
inline std::pair<Vector3, Vector3> VisualBounds(const ContentItem &i) {
  if (!i.visualAsset.empty())
    return {{}, i.halfExtents};
  const auto &r = i.role;
  if (r == "generator")
    return {{0, 90, 0}, {75, 100, 145}};
  if (r == "secpanel" || r == "convpanel")
    return {{0, 37, 0}, {i.halfExtents.x, 45, i.halfExtents.z + 8}};
  if (r == "connector")
    return {{0, 50, 0}, {35, 15, 20}};
  if (r == "slot")
    return {{0, 65, 0}, {55, 45, 25}};
  if (r == "radio")
    return {{0, 38, 0}, {35, 42, 25}};
  if (r == "doll")
    return {{0, 20, 0}, {30, 35, 25}};
  if (r == "map" || r == "sign")
    return {{0, 75, 0}, {(std::min)(i.halfExtents.x, 80.f), 35, 8}};
  if (r == "card2")
    return {{0, 52.5f, 0}, {22, 5, 14}};
  return {{}, i.halfExtents};
}
inline ImVec2 WirePoint(ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, float t) {
  const float q = 1 - t;
  return {q * q * q * a.x + 3 * q * q * t * b.x + 3 * q * t * t * c.x +
              t * t * t * d.x,
          q * q * q * a.y + 3 * q * q * t * b.y + 3 * q * t * t * c.y +
              t * t * t * d.y};
}
inline bool HitWire(ImVec2 point, ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d,
                    float radius) {
  auto prev = a;
  for (int n = 1; n <= 32; ++n) {
    const auto next = WirePoint(a, b, c, d, n / 32.f);
    const float dx = next.x - prev.x, dy = next.y - prev.y;
    const float t =
        std::clamp(((point.x - prev.x) * dx + (point.y - prev.y) * dy) /
                       (std::max)(dx * dx + dy * dy, .001f),
                   0.f, 1.f);
    if (std::hypot(point.x - prev.x - t * dx, point.y - prev.y - t * dy) <=
        radius)
      return true;
    prev = next;
  }
  return false;
}
inline int Hint(const ScenarioPresentation::Goal &g) {
  using namespace PlayGuideText;
  if (g.caption != 11) {
    constexpr int hints[] = {Curtain, Pamphlet, Toilet, Cabinet, Table, Lounge,
                             Staff,   Chick,    Bait,   Trap,    Stairs};
    return g.caption == 18 ? Glass : hints[std::clamp(g.caption, 0, 10)];
  }
  if (g.id == "belt.top")
    return BeltDown;
  if (g.id == "b1.landing")
    return Boarded;
  if (g.id == "cargo.reader" && g.icon == 0)
    return CargoOffline;
  if (g.id == "L2:datzrwb2mqkru")
    return EscapeWarehouse;
  if (g.id == "L2:j0gc3o2vmr954" || g.id == "L2:cfjzi4gnmr9t4" || g.id == "L2:4ekb8zeopjwyt")
    return B1Passage;
  if (g.id == "L2:connector")
    return Connector;
  if (g.id == "connector.slot")
    return Slot;
  if (g.id == "L2:cardkey")
    return MasterCard;
  if (g.id == "L2:radio_shelf" || g.id == "doll.room")
    return Radio;
  if (g.id == "shutter.panel")
    return g.icon == 7 ? SecurityLesson : Shutter;
  if (g.id == "generator")
    return Generator;
  if (g.id == "belt.panel")
    return BeltPanel;
  if (g.id == "belt.bottom")
    return BeltUp;
  return g.icon == 3 || g.icon == 6 ? Radio : Cargo;
}
inline std::array<bool, 6> Milestones(const LevelScenario &s) {
  if (s.chapter == 1)
    return {s.fired.contains("TRG01_02"),
            s.fired.contains("TRG01_04"),
            s.Flag("toilet.visited"),
            s.Flag("broken:break.table"),
            s.Flag("staff.opened") &&
                (s.Flag("card1") || s.Flag("stairs.unlocked")),
            s.Flag("staff.trapped")};
  return {s.Flag("power"),          s.Flag("card2"),   s.Flag("confined"),
          s.Flag("elevator.power"), s.Flag("belt.up"), s.Flag("ending")};
}
inline void Progress(ImDrawList *d, ImVec2 p, float width,
                     const LevelScenario &s) {
  const auto done = Milestones(s);
  for (int n = 0; n < 6; ++n) {
    const float w = (width - 20) / 6;
    ImVec2 at{p.x + n * (w + 4), p.y};
    d->AddRectFilled(
        at, {at.x + w, at.y + 4},
        done[n] ? IM_COL32(103, 213, 207, 255) : IM_COL32(64, 83, 91, 255), 2);
  }
}
} // namespace ScenarioGuide

ScenarioPresentation::Goal BabyDollApplication::CurrentScenarioGoal() {
  auto &s = *levelScenario;
  auto *nearest = ScenarioBinding("toilet.m");
  if (auto *f = ScenarioBinding("toilet.f");
      f && nearest &&
      PrototypeMath::Distance(player->GetPosition(),
                              f->item.transform.position) <
          PrototypeMath::Distance(player->GetPosition(),
                                  nearest->item.transform.position))
    nearest = f;
  auto goal = ScenarioPresentation::FirstFloorGoal(
      s, traversal->IsActive(), inventory->Get(1) != 0,
      nearest && nearest->door->state.targetOpen,
      ScenarioCondition("monsterInside:staff.room"));
  if (goal.id == "toilet.m" && nearest)
    goal.id = nearest->item.designID;
  if (goal.id == "stairs.door" && !s.Flag("stairs.unlocked") &&
      s.Find("stairs.approach"))
    if (auto *door = ScenarioBinding("stairs.door")) {
      const auto target =
          door->item.transform.ToMatrix().TransformPoint(door->item.entryPoint);
      if (!InteractionAssist::Score(
              space, player->GetPosition(), target - player->GetPosition(),
              target, door->item.interactionRadius, 70, door->obstacle))
        goal.id = "stairs.approach";
    }
  if (s.chapter == 1 && s.stage >= 6 && s.stage <= 7 &&
      !(s.stage == 6 && nearest && nearest->door->state.targetOpen)) {
    const auto p = player->GetPosition();
    if (p.x > s.Find("L1:hnqevqhjodvz4")->transform.position.x &&
        !traversal->IsActive())
      goal = {"L1:lv4qmw2wxfogo", 4, 2};
    else if (p.x < s.Find("L1:io8wadezodu9y")->transform.position.x)
      goal = {"L1:io8wadezodu9y", 3, 1};
    else
      goal = {"L1:hnqevqhjodvz4", 3, 1};
  }
  if (s.chapter == 2) {
    std::string held;
    for (auto &b : contentScene->gameplay)
      if (b.acquired && inventory->Contains(b.item.keyID)) {
        held = b.item.role;
        break;
      }
    const bool lower =
        std::abs(player->GetPosition().y -
                 s.Find("b1.landing")->transform.position.y) < 150;
    if (!s.Flag("power")) {
      goal = {!lower ? (s.Flag("cargo.inspected") ? "belt.top" : "cargo.reader")
              : held == "connector" ? "connector.slot"
                                    : "L2:connector",
              11, !lower ? (s.Flag("cargo.inspected") ? 5 : 0) : 7};
      if (lower && held != "connector" && !s.Flag("control.visited"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
      else if (lower && held != "connector" && (!s.Flag("security.learned") || !s.Flag("control.secured")))
        goal = {"shutter.panel", 11, 7};
      else if (lower && held != "connector") {
        if (ScenarioCondition("playerInside:control.room"))
          goal = {"L2:j0gc3o2vmr954", 11, 1};
        else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"))
          goal = {"L2:cfjzi4gnmr9t4", 11, 1};
      }
    } else if (!s.Flag("card2")) {
      goal = {"L2:cardkey", 11, 4};
      // Reach security through the player-only route, avoiding the main hall.
      if (ScenarioCondition("playerInside:L2:t3sukbjam4jvb"))
        goal = {"L2:cfjzi4gnmr9t4",11,1};
      else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj"))
        goal = {"L2:j0gc3o2vmr954",11,1};
      else if (ScenarioCondition("playerInside:control.room"))
        goal = {"L2:datzrwb2mqkru",11,1};
      else if (ScenarioCondition("playerInside:doll.room"))
        goal = {"L2:4ekb8zeopjwyt",11,1};
    } else if (!s.Flag("confined")) {
      bool baitInside = false;
      if (const auto *room = s.Find("doll.room"))
        for (const auto &lure : s.lures)
          if (auto *b = ScenarioBinding(lure.id);
              b && b->lureRemaining > 0 &&
              ScenarioContains(*room, b->lurePosition))
            baitInside = true;
      goal = {baitInside || ScenarioCondition("monsterInside:doll.room")
                  ? "shutter.panel"
              : held == "radio" || held == "doll" ? "doll.room"
                                                  : "L2:radio_shelf",
              11, 6};
      if (!baitInside && !ScenarioCondition("monsterInside:doll.room")) {
        const bool carryingBait = held == "radio" || held == "doll";
        if (ScenarioCondition("playerInside:control.room"))
          goal = {carryingBait ? "L2:datzrwb2mqkru" : "L2:j0gc3o2vmr954",11,1};
        else if (ScenarioCondition("playerInside:doll.room") && !carryingBait)
          goal = {"L2:datzrwb2mqkru",11,1};
        else if (ScenarioCondition("playerInside:L2:4mdwkhn7m0wov"))
          goal = {"L2:4ekb8zeopjwyt",11,1};
        else if (ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj") && carryingBait)
          goal = {"L2:j0gc3o2vmr954",11,1};
        else if (ScenarioCondition("playerInside:L2:t3sukbjam4jvb"))
          goal = {"L2:cfjzi4gnmr9t4",11,1};
      }
      if (baitInside && ScenarioCondition("playerInside:doll.room"))
        goal = {"L2:datzrwb2mqkru", 11, 1};
    } else if (!s.Flag("elevator.power"))
      goal = {"generator", 11, 7};
    else if (!s.Flag("belt.up"))
      goal = {"belt.panel", 11, 7};
    else
      goal = {lower ? "belt.bottom" : "cargo.reader", 11, 5};
    if (goal.id == "shutter.panel" && s.Flag("power") && !ScenarioCondition("playerInside:control.room"))
      goal = {ScenarioCondition("playerInside:L2:v4qyzpk4m9jnj") ? "L2:j0gc3o2vmr954" : "L2:cfjzi4gnmr9t4",11,1};
    if (s.ride > 0)
      goal = {s.ride == 1 ? "b1.landing" : "cargo.reader", 11, 5};
    if (goal.id == "L2:radio_shelf") {
      auto *preferred = ScenarioBinding(goal.id);
      if (!preferred || preferred->acquired || preferred->destroyed) {
        float closest = 1e9f;
        for (const auto &b : contentScene->gameplay)
          if (!b.acquired && !b.destroyed && b.item.enabled &&
              b.item.designID.starts_with("L2:") &&
              (b.item.role == "radio" || b.item.role == "doll")) {
            const float d = PrototypeMath::Distance(player->GetPosition(),
                                                    b.item.transform.position);
            if (d < closest) {
              closest = d;
              goal = {b.item.designID, 11, b.item.role == "radio" ? 6 : 3};
            }
          }
      }
    }
  }
  return goal;
}

void BabyDollApplication::ResumeScenarioGuide() {
  scenarioDeveloper = false;
  pending = {};
  accumulator = 0;
  inspect = paused = grayboxReview = false;
  SetCaptured(!levelScenario || levelScenario->readID.empty());
}

void BabyDollApplication::DrawScenarioGuideControls() {
  using namespace PlayGuideText;
  ScenarioGuide::Row(Walk);
  // A repeating visual example makes the unusual alternating controls legible
  // before the player has to interpret the in-game foot pads.
  {
    const auto p = ImGui::GetCursorScreenPos();
    auto *d = ImGui::GetWindowDrawList();
    const float step = (std::min)(82.f, ImGui::GetContentRegionAvail().x / 4);
    const int beat = int(ImGui::GetTime() * 2) % 4;
    ImGui::Dummy({step * 4, 35});
    for (int n = 0; n < 4; ++n) {
      const float x = p.x + 14 + n * step;
      const auto color =
          n % 2 ? IM_COL32(103, 213, 207, 255) : IM_COL32(244, 123, 166, 255);
      if (n == beat)
        d->AddRectFilled({x - 12, p.y - 2}, {x + 37, p.y + 30},
                         IM_COL32(41, 73, 83, 255), 6);
      d->AddEllipseFilled({x, p.y + 14}, {5, 9}, color);
      d->AddCircleFilled({x + 3, p.y + 2}, 3, color);
      d->AddText({x + 14, p.y + 7}, color,
                 n % 2 ? (soloControls ? "D" : ".") : "S");
      if (n < 3)
        d->AddText({x + 43, p.y + 7}, IM_COL32(160, 182, 184, 255), ">");
    }
  }
  ScenarioGuide::Row(Look);
  ScenarioGuide::Row(soloControls && !OnlineActive() ? UseSolo : UseCoop);
  ScenarioGuide::Row(soloControls && !OnlineActive() ? HideSolo : HideCoop);
  if (ScenarioGuide::Button(Controls))
    scenarioMoreControls = !scenarioMoreControls;
  if (!scenarioMoreControls)
    return;
  const float width = (std::min)(720.f, ImGui::GetContentRegionAvail().x);
  auto p = ImGui::GetCursorScreenPos();
  auto *d = ImGui::GetWindowDrawList();
  ImGui::InvisibleButton("##practiceFeet", {width, 42});
  for (int foot = 0; foot < 2; ++foot) {
    auto x = p.x + foot * 85;
    bool next = foot != scenarioPracticeLast;
    d->AddRectFilled(
        {x, p.y}, {x + 70, p.y + 34},
        next ? IM_COL32(46, 111, 117, 255) : IM_COL32(30, 45, 58, 255), 6);
    d->AddText({x + 28, p.y + 9}, IM_COL32_WHITE,
               foot == 0      ? "S"
               : soloControls ? "D"
                              : ".");
  }
  for (int n = 0; n < 6; ++n)
    d->AddCircleFilled({p.x + 200 + n * 20, p.y + 17}, 6,
                       n < scenarioPracticeSteps ? IM_COL32(103, 213, 207, 255)
                                                 : IM_COL32(64, 83, 91, 255));
  ScenarioGuide::Row(scenarioPracticeError        ? PracticeError
                     : scenarioPracticeSteps >= 6 ? PracticeDone
                                                  : Practice);
  ScenarioGuide::Row(Legend);
}

void BabyDollApplication::DrawScenarioMenu() {
  using namespace PlayGuideText;
  auto &s = *levelScenario;
  const bool fresh = s.time < .1f;
  // The normal local menu owns its pause. Online uses its existing host/guest
  // panel.
  if (!OnlineActive())
    paused = true;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 9});
  ScenarioGuide::Row(progress.stage == EscapeStage::Cleared ? Clear
                     : fresh                                ? Welcome
                                                            : Paused);
  if (progress.stage == EscapeStage::Cleared) {
    ImGui::Text("%02d:%02d  |  Caught: %d", int(clearTime) / 60,
                int(clearTime) % 60, deaths);
    if (ScenarioGuide::Button(Restart)) {
      ResetRun();
      ResumeScenarioGuide();
    }
    ImGui::PopStyleVar();
    return;
  }
  if (!fresh && ScenarioGuide::Button(Continue, true))
    ResumeScenarioGuide();
  if (!OnlineActive()) {
    const bool wasSolo = soloControls;
    if (ScenarioGuide::Button(Solo, soloControls))
      soloControls = true;
    if (ScenarioGuide::Button(Coop, !soloControls))
      soloControls = false;
    if (wasSolo != soloControls) {
      freeMove = false;
      pending = {};
      scenarioPracticeLast = -1;
      scenarioPracticeSteps = 0;
      scenarioPracticeError = false;
    }
  }
  if (fresh) {
    DrawScenarioGuideControls();
    if (ScenarioGuide::Button(Start, true))
      ResumeScenarioGuide();
  }
  ImGui::Separator();
  auto g = CurrentScenarioGoal();
  ScenarioGuide::Row(ScenarioGuide::Hint(g));
  ImGui::Text("%s", s.chapter == 1 ? "1F" : "B1F");
  ScenarioGuide::Progress(
      ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(),
      (std::min)(720.f, ImGui::GetContentRegionAvail().x), s);
  ImGui::Dummy({0, 10});
  if (ScenarioGuide::Button(scenarioHints ? HintOn : HintOff))
    scenarioHints = !scenarioHints;
  if (!fresh)
    DrawScenarioGuideControls();
  ScenarioGuide::Row(Help);
  if (ScenarioGuide::Button(Settings))
    scenarioDeveloper = true;
  ImGui::PopStyleVar();
}

void BabyDollApplication::DrawScenarioGuide(int hint, bool single) {
  using namespace PlayGuideText;
  auto &s = *levelScenario;
  const auto *vp = HudViewport();
  auto p = vp->WorkPos;
  auto size = vp->WorkSize;
  auto *d = ImGui::GetForegroundDrawList();
  d->PushClipRect(p, {p.x + size.x, p.y + size.y}, true);
  const float width = (std::min)(520.f, size.x - 28);
  const auto g = CurrentScenarioGoal();
  const std::string signature =
      std::to_string(s.chapter) + ":" + g.id + ":" + std::to_string(hint);
  if (signature != scenarioGuideGoal || s.time < scenarioGuideChanged) {
    const bool first = scenarioGuideGoal.empty();
    scenarioGuideGoal = signature;
    scenarioGuideChanged = first ? -100.f : s.time;
    scenarioLastMoved = s.time;
    scenarioGuidePosition = player->GetPosition();
  }
  if (PrototypeMath::Distance(scenarioGuidePosition, player->GetPosition()) >
          40 ||
      s.time < scenarioLastMoved) {
    scenarioLastMoved = s.time;
    scenarioGuidePosition = player->GetPosition();
  }
  auto card = [&](int row, ImVec2 at, float w, ImU32 accent) {
    const float h = ScenarioGuide::Height(row, w - 18) + 14;
    d->AddRectFilled(at, {at.x + w, at.y + h}, IM_COL32(15, 32, 39, 235), 7);
    d->AddRectFilled(at, {at.x + 3, at.y + h}, accent, 2);
    ScenarioGuide::Label(d, row, {at.x + 9, at.y + 6}, w - 18);
  };
  const auto teal = IM_COL32(103, 213, 207, 255),
             gold = IM_COL32(247, 202, 94, 255);
  ScenarioGuide::Progress(d, {p.x + 22, p.y + 94},
                          (std::min)(380.f, size.x - 44), s);
  if (s.chapter == 2 && size.x >= 950 && size.y >= 600 && s.readID.empty() &&
      s.cut <= 0) {
    const int labels[] = {PowerShort, CardShort, ElevatorShort, BeltShort};
    const bool ready[] = {s.Flag("power"), s.Flag("card2"),
                          s.Flag("elevator.power"), s.Flag("belt.up")};
    ImVec2 a{p.x + 14, p.y + 225};
    d->AddRectFilled(a, {a.x + 224, a.y + 128}, IM_COL32(15, 32, 39, 225), 8);
    for (int n = 0; n < 4; ++n) {
      const auto col = ready[n] ? teal : IM_COL32(95, 116, 124, 255);
      const ImVec2 q{a.x + 18, a.y + 18 + n * 29.f};
      d->AddCircle(q, 7, col, 16, 2);
      if (ready[n])
        d->AddCircleFilled(q, 4, col);
      ScenarioGuide::ShortLabel(d, labels[n], {q.x + 16, q.y - 8}, 175);
    }
  }
  // Keep the detailed help out of the walking/interacting area; H dismisses it.
  if (size.y >= 400 && s.readID.empty() && s.cut <= 0 && !s.ride) {
    if (scenarioHints)
      card(hint, {p.x + 14, p.y + 108}, width, gold);
    if (s.time - scenarioGuideChanged < 3)
      card(NewGoal,
           {p.x + 14,
            p.y + (scenarioHints
                       ? 108.f + ScenarioGuide::Height(hint, width - 18) + 22
                       : 108.f)},
           (std::min)(360.f, width), teal);
  }
  int status = -1;
  if (s.cut > 0 || (s.moving && s.moveID == "radio.target"))
    status = Wait;
  else if (s.ride)
    status = s.ride == 2 ? BeltWarning : Boarded;
  else if (player->GetMode() == PlayerMode::Hidden)
    status = Release;
  else if (traversal->IsActive())
    status = Crawl;
  else if (player->IsStumbling())
    status = Stumble;
  else if (brain->GetState() == StitchState::Chase && s.visible)
    status = Danger;
  else if (s.time - scenarioLastMoved > 20 && !paused)
    status = Still;
  if (status >= 0 && s.readID.empty())
    card(status, {p.x + (size.x - width) * .5f, p.y + size.y - 232}, width,
         gold);
  if (s.ride == 2)
    for (int n = 0; n < 5; ++n)
      d->AddCircleFilled(
          {p.x + size.x * .5f + (n - 2) * 28.f, p.y + size.y - 166}, 8,
          n < s.alarmCount ? IM_COL32(245, 87, 84, 255)
                           : IM_COL32(55, 76, 84, 255));
  // Persistent keys remain visible even when optional detailed hints are off.
  if (size.y >= 350 && s.readID.empty()) {
    card(Help, {p.x + 14, p.y + size.y - 110}, (std::min)(290.f, size.x - 28),
         teal);
    if (size.x >= 700)
      card(single ? UseSolo : UseCoop, {p.x + size.x - 320, p.y + size.y - 110},
           306, teal);
  }
  d->PopClipRect();
}

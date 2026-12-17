#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "HudStyle.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <imgui.h>
void BabyDollApplication::UpdateWidgetModals(const InputState &input,
                                             float elapsed) {
  if (!playerUi || !levelScenario)
    return;
  auto &h = playerUi->modal;
  auto &s = *levelScenario;
  auto &m = s.mini;
  using namespace BabyDollHudStyle;
  h.root.Attach(GetWidgetWorld());
  h.root.Fade(0);
  // 발전기와 컨베이어 제어판은 위젯 파일 화면(WidgetLogic/Minigame)이 그린다.
  UpdateMinigameScreens(input, elapsed);
  if (!s.readID.empty() && (m.mode == "generator" || m.mode == "convpanel"))
    return;
  // 안내판·팸플릿 지도도 위젯 파일 화면이 있으면 그것을 띄운다(보안 패널은 옛 화면).
  if (UpdateMapScreen(input))
    return;
  // 그림 경로가 적힌 안내문은 그림 화면이 띄운다(WidgetLogic/Map/ReadImageView).
  if (UpdateReadImageScreen())
    return;
  if (s.readID.empty()) {
    h.floor = -1;
    return;
  }
  const auto *item = s.Find(s.readID);
  if (!item)
    return;
  const bool map =
      m.mode == "map" || m.mode == "pamphlet" || m.mode == "secpanel";
  const std::string use = GameKeyBindings::Name(inputAdapter.Use(soloControls));
  h.root.Set(h.panel, map ? Vector2{24, 24} : Vector2{360, 170},
             map ? Vector2{1872, 1032} : Vector2{1200, 740}, .96f, {.015f, .015f, .018f});
  h.root.Set(h.title,
             m.mode == "secpanel" ? "보안 패널"
             : m.mode == "sign"   ? "안내문"
                                  : "안내 지도",
             map ? Vector2{72, 56} : Vector2{408, 210});
  h.root.Set(h.hint,
             m.mode == "secpanel"
                 ? use + " 셔터 조작 · ← → 층 선택 · Esc 닫기"
                 : "← → 층 선택 · " + use + " 또는 Esc 닫기",
             {960, 970}, {}, {.5f, 1}, 1, Common);
  if (map) {
    std::vector<const ContentItem *> rooms;
    int current = config.FloorAt(player->GetPosition().y);
    if (h.floor < 0)
      h.floor = current;
    for (const auto &e : input.GetFrameEvents())
      if (e.type == KeyEventType::Pressed) {
        if (e.key == Key::Left)
          h.floor = (std::max)(0, h.floor - 1);
        if (e.key == Key::Right)
          h.floor =
              (std::min)(int(config.floorHeights.size()) - 1, h.floor + 1);
        if (m.mode == "secpanel" &&
            (e.key == inputAdapter.Use(soloControls) || e.key == Key::Enter)) {
          std::string id = item->monitoredShutter.empty()
                               ? (!s.Flag("control.secured") && !s.Flag("power")
                                      ? "L2:k32b7y9emqtde"
                                      : "doll.shutter")
                               : item->monitoredShutter;
          if (s.shutters.contains(id))
            s.intents.push_back("shutter|" + id);
        }
      }
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (const auto &[id, r] : s.authored)
      if (r->role == "room" &&
          config.FloorAt(r->transform.position.y) == h.floor) {
        rooms.push_back(r);
        minX = (std::min)(minX, r->transform.position.x - r->halfExtents.x);
        maxX = (std::max)(maxX, r->transform.position.x + r->halfExtents.x);
        minZ = (std::min)(minZ, r->transform.position.z - r->halfExtents.z);
        maxZ = (std::max)(maxZ, r->transform.position.z + r->halfExtents.z);
      }
    if (maxX > minX && maxZ > minZ) {
      const float scale = (std::min)(1600 / (maxX - minX), 700 / (maxZ - minZ));
      const Vector2 origin{960 - (maxX - minX) * scale * .5f,
                           515 - (maxZ - minZ) * scale * .5f};
      auto project = [&](Vector3 p) {
        return Vector2{origin.x + (p.x - minX) * scale,
                       origin.y + (maxZ - p.z) * scale};
      };
      std::sort(rooms.begin(), rooms.end(), [](auto *a, auto *b) {
        return a->halfExtents.x * a->halfExtents.z >
               b->halfExtents.x * b->halfExtents.z;
      });
      for (size_t n = 0; n < rooms.size() && n < h.boxes.size(); ++n) {
        auto *r = rooms[n];
        auto pos = project(r->transform.position +
                           Vector3{-r->halfExtents.x, 0, r->halfExtents.z});
        Vector2 size{r->halfExtents.x * 2 * scale,
                     r->halfExtents.z * 2 * scale};
        h.root.Set(h.boxes[n], "", pos, size, {}, .8f,
                   {.08f + float(n % 2) * .03f, .11f, .12f});
        // QA 1F-01: room names carry editor notes after a dash ("제어실-방향 전환").
        std::string label = r->name;
        if (const auto dash = label.find('-'); dash != std::string::npos && dash > 0)
          label.resize(dash);
        h.root.Set(h.labels[n],
                   BabyDoll::HudRoot::Wrap(*h.labels[n].view, label,
                                           (std::max)(size.x - 16, 50.f), 2),
                   {pos.x + 8, pos.y + 8}, {}, {}, 1, White);
      }
      if (current == h.floor) {
        auto p = project(player->GetPosition());
        h.root.Set(h.marker, "", {p.x - 5, p.y - 5}, {10, 10}, {}, 1, P1);
        h.root.Set(h.status, "현재 위치", {p.x + 12, p.y - 8}, {}, {}, 1, P1);
      }
    }
    if (m.mode == "secpanel") {
      std::string id = item->monitoredShutter.empty()
                           ? (!s.Flag("control.secured") && !s.Flag("power")
                                  ? "L2:k32b7y9emqtde"
                                  : "doll.shutter")
                           : item->monitoredShutter;
      auto it = s.shutters.find(id);
      if (it != s.shutters.end())
        h.root.Set(h.body,
                   it->second.broken   ? "셔터가 부서졌다"
                   : it->second.closed ? "셔터가 내려가 있다 · T 올리기"
                                       : "셔터가 올라가 있다 · T 내리기",
                   {960, 900}, {}, {.5f, 1});
    }
  } else {
    auto text =
        item->triggerActions.empty() ? std::string("내용이 지워져 읽을 수 없다") // QA 1F-01: never the editor name
                                     : item->triggerActions;
    h.root.Set(h.body, BabyDoll::HudRoot::Wrap(*h.body.view, text, 1040, 12),
               {408, 320});
  }
}

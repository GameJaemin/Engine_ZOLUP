#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "HudStyle.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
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
             map ? Vector2{1872, 1032} : Vector2{1200, 740}, .96f,
             {.015f, .015f, .018f});
  h.root.Set(h.title,
             m.mode == "generator"   ? "발전기"
             : m.mode == "convpanel" ? "배선 패널"
             : m.mode == "secpanel"  ? "보안 패널"
             : m.mode == "sign"      ? "안내문"
                                     : "안내 지도",
             {map ? 72.f : 408.f, map ? 56.f : 210.f});
  h.root.Set(h.hint,
             m.mode == "generator" ? "마우스로 공을 따라가기 · " + use +
                                         " 타이밍 맞추기 · Esc 닫기"
             : m.mode == "convpanel"
                 ? "선을 따라 색 확인 · " +
                       GameKeyBindings::Name(
                           inputAdapter.keys[GameKeyBindings::LeftFoot]) +
                       " 파랑 / " +
                       GameKeyBindings::Name(
                           inputAdapter.keys.RightFoot(soloControls)) +
                       " 분홍 · Esc 닫기"
             : m.mode == "secpanel"
                 ? use + " 셔터 조작 · ← → 층 선택 · Esc 닫기"
                 : "← → 층 선택 · " + use + " 또는 Esc 닫기",
             {960, 970}, {}, {.5f, 1}, 1, Common);
  const auto *vp = HudViewport();
  if (auto p = input.GetMousePosition()) {
    const float scale =
        (std::min)(vp->WorkSize.x / 1920.f, vp->WorkSize.y / 1080.f);
    if (scale > 0) {
      float x = (p->x - vp->WorkPos.x) / scale,
            y = (p->y - vp->WorkPos.y) / scale;
      s.cursor = {std::clamp((x - 460) / 1000, 0.f, 1.f),
                  std::clamp((y - 350) / 340, 0.f, 1.f)};
    }
  }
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
        h.root.Set(h.labels[n],
                   BabyDoll::HudRoot::Wrap(*h.labels[n].view, r->name,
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
  } else if (m.mode == "generator") {
    char text[120];
    std::snprintf(text, sizeof(text), "충전 %d / %d · 추적 %.0f%%", m.successes,
                  item->puzzleCount, m.track * 100);
    h.root.Set(h.status, text, {408, 280});
    h.root.Set(h.tracking, "", {460, 350}, {1000, 340}, {}, 1,
               {.035f, .045f, .05f});
    h.root.Set(h.ball, "", {460 + m.ballX * 1000 - 8, 350 + m.ballY * 340 - 8},
               {16, 16}, {}, 1, P1);
    h.root.Set(h.marker, "",
               {460 + s.cursor.x * 1000 - 6, 350 + s.cursor.y * 340 - 6},
               {12, 12}, {}, 1, White);
    const float phase = m.marker > 1 ? 2 - m.marker : m.marker,
                w = item->puzzleWindow + m.track * item->puzzleWindowBonus;
    h.root.Set(h.target, "", {460 + (m.target - w * .5f) * 1000, 760},
               {w * 1000, 24}, {}, 1, Common);
    h.root.Set(h.boxes[0], "", {460 + phase * 1000, 752}, {3, 40}, {}, 1,
               White);
    h.root.Set(h.body, "움직이는 공을 따라가면 성공 범위가 넓어진다",
               {408, 830});
  } else if (m.mode == "convpanel") {
    char text[120];
    std::snprintf(text, sizeof(text),
                  "배선 %d / %d · 남은 시간 %.1f초 · 실수 %d / %d",
                  (std::min)(m.index + 1, item->puzzleCount), item->puzzleCount,
                  m.running ? m.time : item->mechanismSeconds, m.misses,
                  item->puzzleMistakes);
    h.root.Set(h.status, text, {408, 280});
    if (!m.running) {
      h.root.Set(h.body,
                 soloControls ? "S 또는 D 키로 시작한다"
                              : "S 또는 . 키로 시작한다",
                 {408, 330});
      return;
    }
    const int first = (m.index / 5) * 5;
    size_t dot = 0;
    for (int row = first;
         row < (std::min)(first + 5, int(m.permutation.size())); ++row) {
      const int source = m.permutation[row];
      const float ay = 380 + (source % 5) * 70.f,
                  by = 380 + (row - first) * 70.f;
      Vector3 c = m.colors[source] ? P2 : P1;
      h.root.Set(h.labels[row - first],
                 std::string(m.colors[source] ? "분홍" : "파랑") + "   " +
                     std::to_string(source + 1),
                 {410, ay - 12}, {}, {}, 1, c);
      h.root.Set(h.labels[8 + row - first],
                 std::to_string(row + 1) + (row == m.index ? "  ◀" : ""),
                 {1420, by - 12});
      for (int k = 0; k < 80 && dot < h.points.size(); ++k) {
        float t = k / 79.f, u = 1 - t,
              x = u * u * u * 510 + 3 * u * u * t * 800 + 3 * u * t * t * 1100 +
                  t * t * t * 1390,
              y = u * u * u * ay + 3 * u * u * t * ay + 3 * u * t * t * by +
                  t * t * t * by;
        h.root.Set(h.points[dot++], "", {x, y}, {3, 3}, {}, 1,
                   row == m.index ? White : Gray);
      }
    }
  } else {
    auto text =
        item->triggerActions.empty() ? item->name : item->triggerActions;
    h.root.Set(h.body, BabyDoll::HudRoot::Wrap(*h.body.view, text, 1040, 12),
               {408, 320});
  }
}

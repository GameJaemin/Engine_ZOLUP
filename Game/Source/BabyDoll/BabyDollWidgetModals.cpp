#include "BabyDollApplication.h"
#include "ContentSceneState.h"
#include "HudStyle.h"
#include "MinigameDifficulty.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
namespace {
// 발전기 점 추적 칸 (1080p 아트보드). 마우스 좌표 변환과 그리기가 함께 쓴다.
constexpr float GenBoxX = 380, GenBoxY = 268, GenBox = 400;
#define BABYDOLL_UI "Game/Content/BabyDoll/UI/"
constexpr const char *GenDot = BABYDOLL_UI "generator_dot.png",
                     *GenGlow = BABYDOLL_UI "ui_glow.png",
                     *GenRing = BABYDOLL_UI "ui_ring.png",
                     *GenPointer = BABYDOLL_UI "ui_triangle.png",
                     *GenMetal = BABYDOLL_UI "ui_metal.png",
                     *GenScrew = BABYDOLL_UI "ui_screw.png",
                     *GenHazard = BABYDOLL_UI "ui_hazard.png",
                     *GenBeacon = BABYDOLL_UI "ui_beacon.png",
                     *GenScan = BABYDOLL_UI "ui_scanlines.png",
                     *GenVignette = BABYDOLL_UI "ui_crt_vignette.png";
#undef BABYDOLL_UI
} // namespace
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
  // 위젯 파일로 만든 미니게임 화면이 있으면 그것을 띄우고 아래 옛 화면은 건너뛴다.
  if (UpdateMinigameScreens(input, elapsed))
    return;
  // 안내판·팸플릿 지도도 위젯 파일 화면이 있으면 그것을 띄운다(보안 패널은 옛 화면).
  if (UpdateMapScreen(input))
    return;
  if (s.readID.empty()) {
    h.floor = -1;
    h.shownCharge = -1;
    return;
  }
  const auto *item = s.Find(s.readID);
  if (!item)
    return;
  // 설정 '미니게임 난이도'를 반영한 성공 수·판정 폭·컨베이어 시간(규칙과 같은 함수).
  const auto tuning = LevelDesign::TuneMiniGame(*item, playerUi && playerUi->easyMinigame);
  const bool map =
      m.mode == "map" || m.mode == "pamphlet" || m.mode == "secpanel";
  const std::string use = GameKeyBindings::Name(inputAdapter.Use(soloControls));
  // 발전기·컨베이어 제어판은 UI 기획 '미니게임 화면 ①·②'의 1320×800 패널 (1080p).
  const bool generator = m.mode == "generator",
             wide = generator || m.mode == "convpanel";
  if (!wide) // 발전기·컨베이어 제어판은 아래에서 철판 조작판을 그린다.
  h.root.Set(h.panel,
             map         ? Vector2{24, 24}
             : wide      ? Vector2{300, 140}
                         : Vector2{360, 170},
             map         ? Vector2{1872, 1032}
             : wide      ? Vector2{1320, 800}
                         : Vector2{1200, 740},
             .96f, {.015f, .015f, .018f});
  h.root.Set(h.title,
             m.mode == "generator"   ? "동력 발전기"
             : m.mode == "convpanel" ? "컨베이어 제어판"
             : m.mode == "secpanel"  ? "보안 패널"
             : m.mode == "sign"      ? "안내문"
                                     : "안내 지도",
             map         ? Vector2{72, 56}
             : wide      ? Vector2{348, 164}
                         : Vector2{408, 210});
  if (!wide)
  h.root.Set(h.hint,
             m.mode == "secpanel"
                 ? use + " 셔터 조작 · ← → 층 선택 · Esc 닫기"
                 : "← → 층 선택 · " + use + " 또는 Esc 닫기",
             {960, 970}, {}, {.5f, 1}, 1, Common);
  if (auto p = input.GetMousePosition()) {
    const Vector2 canvas = h.root.ToCanvas({float(p->x), float(p->y)});
    // 발전기 점 추적 칸(아래 GeneratorBox) 안의 0~1 좌표.
    s.cursor = {std::clamp((canvas.x - GenBoxX) / GenBox, 0.f, 1.f),
                std::clamp((canvas.y - GenBoxY) / GenBox, 0.f, 1.f)};
  }
  // 발전기·컨베이어 제어판: 공장 기계 조작판 (철판·경고 줄무늬·나사).
  // 엔진은 색을 선형으로 받아 밝게 그리므로 어두운 색은 낮은 값으로 둔다.
  const Vector3 Steel{.045f, .046f, .05f}, Recess{.006f, .006f, .007f},
      Print{.80f, .77f, .68f}, Stamp{.42f, .41f, .38f}, Amber{1, .62f, .20f},
      Screen{.030f, .012f, .002f}, Needle{1, .36f, .12f}, Cell{.012f, .014f, .012f},
      Lamp{1, .14f, .10f}, Lit{.07f, .50f, .14f};
  char text[64];
  size_t label = 0, over = 0, box = 0;
  const auto put = [&](const std::string &value, Vector2 at, Vector2 align,
                       Vector3 color) {
    if (label < h.labels.size())
      h.root.Set(h.labels[label++], value, at, {}, align, 1, color);
  };
  // boxes: 철판보다 위, 화면·게이지보다 아래 (테두리·홈).
  const auto under = [&](Vector2 at, Vector2 size, Vector3 color, float alpha) {
    if (box < h.boxes.size())
      h.root.Set(h.boxes[box++], "", at, size, {}, alpha, color);
  };
  // overlays: 화면·게이지 위 (격자·눈금).
  const auto onTop = [&](Vector2 at, Vector2 size, Vector3 color, float alpha) {
    if (over < h.overlays.size())
      h.root.Set(h.overlays[over++], "", at, size, {}, alpha, color);
  };
  // 램프(둥근 불): overlays에 그린다.
  const auto lamp = [&](Vector2 at, float size, Vector3 color) {
    if (over < h.overlays.size())
      h.root.Set(h.overlays[over++], GenDot, at, {size, size}, {}, 1, color);
  };

  // 조작판: 철판, 모서리 음영, 위 경고 줄무늬, 네 귀퉁이 나사.
  if (wide) {
    constexpr float PlateX = 300, PlateY = 140, PlateW = 1320, PlateH = 800;
    h.root.Set(h.plate, GenMetal, {PlateX, PlateY}, {PlateW, PlateH}, {}, 1, Steel);
    under({PlateX, PlateY + PlateH - 4}, {PlateW, 4}, {}, .7f);
    under({PlateX + PlateW - 4, PlateY}, {4, PlateH}, {}, .7f);
    under({PlateX, PlateY}, {2, PlateH}, White, .10f);
    h.root.Set(h.hazard, GenHazard, {PlateX, PlateY}, {PlateW, 16});
    for (int n = 0; n < 4; ++n)
      h.root.Set(h.screws[n], GenScrew,
                 {n & 1 ? PlateX + PlateW - 36 : PlateX + 16,
                  n & 2 ? PlateY + PlateH - 36 : PlateY + 30},
                 {20, 20}, {}, 1, {.35f, .35f, .36f});
    h.root.Set(h.title, generator ? "동력 발전기" : "컨베이어 제어판", {356, 176}, {}, {}, 1,
               Print);
    h.root.Set(h.closeHint, "닫기 [" + use + "] [Esc]", {1572, 900}, {}, {1, 0}, 1, Stamp);
  }
  h.clock += elapsed;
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
    // UI 기획 '미니게임 화면 ① 발전기'와 V04 '동력 발전기 미니게임 UI'를 공장
    // 기계의 조작판처럼 그린다 (패널 300,140 / 1320×800): 왼쪽 호박색 CRT 화면의
    // 점을 P2가 마우스로 따라가고, 오른쪽 배터리(5칸, n / 5)가 판정 성공마다
    // 한 칸 차며, 아래 눈금판의 바늘이 초록 칸에 올 때 P1이 발 버튼을 누른다.
    // 오른쪽 위는 미니게임 중 도는 이머전시 경고등.
    h.chargeFlash = (std::max)(0.f, h.chargeFlash - elapsed);
    if (h.shownCharge >= 0 && m.successes > h.shownCharge)
      h.chargeFlash = .35f;
    h.shownCharge = m.successes;
    // 이머전시 경고등: 램프가 깜빡이고, 빛줄기 폭이 돌아가는 것처럼 바뀐다.
    constexpr float LampX = 1522, LampY = 196;
    const float pulse = .5f + .5f * std::sin(h.clock * 9),
                sweep = std::abs(std::cos(h.clock * 5));
    h.root.Set(h.beaconBeam, GenGlow, {LampX - 40 - 150 * sweep, LampY - 50},
               {80 + 300 * sweep, 100}, {}, .15f + .45f * sweep, Lamp);
    h.root.Set(h.beacon, GenBeacon, {LampX - 32, LampY - 40}, {64, 64}, {}, 1,
               Lamp * (.55f + .45f * pulse));
    h.root.Set(h.noiseText, "소리 큼", {LampX, 236}, {}, {.5f, 0}, 1, {.95f, .30f, .22f});

    // CRT 화면: 움푹한 베젤, 호박색 화면과 격자, 점, 줄무늬·가장자리 어둠, 커서.
    under({GenBoxX - 20, GenBoxY - 20}, {GenBox + 40, GenBox + 40}, Recess, 1);
    under({GenBoxX - 2, GenBoxY - 2}, {GenBox + 4, GenBox + 4}, White, .07f);
    h.root.Set(h.tracking, "", {GenBoxX, GenBoxY}, {GenBox, GenBox}, {}, 1, Screen);
    for (int k = 1; k < 8; ++k) {
      onTop({GenBoxX + k * 50.f, GenBoxY}, {1, GenBox}, Amber, .07f);
      onTop({GenBoxX, GenBoxY + k * 50.f}, {GenBox, 1}, Amber, .07f);
    }
    const bool onDot = std::hypot(s.cursor.x - m.ballX, s.cursor.y - m.ballY) <
                       item->puzzleTrackRadius;
    constexpr float Dot = 44;
    const Vector3 phosphor = onDot ? Vector3{1, .93f, .78f} : Amber;
    const Vector2 ballAt{GenBoxX + m.ballX * GenBox, GenBoxY + m.ballY * GenBox};
    h.root.Set(h.ballGlow, GenGlow, {ballAt.x - 50, ballAt.y - 50}, {100, 100}, {},
               onDot ? .6f : .35f, Amber);
    h.root.Set(h.ball, GenDot, {ballAt.x - Dot * .5f, ballAt.y - Dot * .5f}, {Dot, Dot},
               {}, 1, phosphor);
    h.root.Set(h.scanlines, GenScan, {GenBoxX, GenBoxY}, {GenBox, GenBox});
    h.root.Set(h.vignette, GenVignette, {GenBoxX, GenBoxY}, {GenBox, GenBox});
    const Vector2 cursorAt{GenBoxX + s.cursor.x * GenBox, GenBoxY + s.cursor.y * GenBox};
    h.root.Set(h.marker, GenRing, {cursorAt.x - 16, cursorAt.y - 16}, {32, 32}, {}, 1, P2);
    h.root.Set(h.cursorDot, "", {cursorAt.x - 2, cursorAt.y - 2}, {4, 4}, {}, 1, P2);
    // 추적 눈금: 화면 오른쪽 홈에 아래에서 위로 찬다.
    constexpr float MeterX = 812;
    h.root.Set(h.meterTrack, "", {MeterX, GenBoxY}, {12, GenBox}, {}, 1, Recess);
    if (m.track > 0)
      h.root.Set(h.meterFill, "", {MeterX, GenBoxY + GenBox * (1 - m.track)},
                 {12, GenBox * m.track}, {}, 1, P2);
    std::snprintf(text, sizeof(text), "점 위에 커서 유지 · 추적 %d%%",
                  int(m.track * 100 + .5f));
    h.root.Set(h.trackCaption, text, {GenBoxX + GenBox * .5f, GenBoxY + GenBox + 30}, {},
               {.5f, 0}, 1, Stamp);
    h.root.Set(h.mouseIcon, MouseLookImage(), {GenBoxX - 20, GenBoxY + GenBox + 24},
               {32, 32}, {}, 1, Stamp);

    // 배터리: 어두운 몸통, 칸, + 단자. 판정 성공마다 한 칸.
    const int need = std::clamp(tuning.generatorCount, 1, 12);
    const int charged = std::clamp(m.successes, 0, need);
    constexpr float BatX = 900, BatY = 384, BatW = 560, BatH = 140, CellGap = 8;
    const float cellW = (BatW - 24 - CellGap * (need - 1)) / float(need);
    put("발전", {BatX, BatY - 32}, {}, Stamp);
    under({BatX, BatY}, {BatW, BatH}, Recess, 1);
    under({BatX, BatY}, {BatW, 2}, White, .08f);
    under({BatX + BatW, BatY + 40}, {18, BatH - 80}, {.20f, .20f, .21f}, 1);
    for (int n = 0; n < need; ++n)
      under({BatX + 12 + n * (cellW + CellGap), BatY + 12}, {cellW, BatH - 24},
            n < charged ? Lit : Cell, 1);
    if (h.chargeFlash > 0 && charged > 0)
      h.root.Set(h.cellFlash, "", {BatX + 12 + (charged - 1) * (cellW + CellGap), BatY + 12},
                 {cellW, BatH - 24}, {}, h.chargeFlash / .35f * .8f, White);
    std::snprintf(text, sizeof(text), "%d / %d", charged, need);
    h.root.Set(h.percent, text, {BatX + BatW + 18, BatY + BatH + 14}, {}, {1, 0}, 1, Print);

    // 눈금판: 홈 안의 눈금, 초록 칸, 바늘. 바늘이 칸 안이면 칸이 밝아진다.
    constexpr float GaugeX = 470, GaugeY = 772, GaugeW = 1070, GaugeH = 40;
    const std::string foot = KeyImage(inputAdapter.keys[GameKeyBindings::LeftFoot]);
    if (!foot.empty())
      h.root.Set(h.footKey, foot, {380, 764}, {56, 56});
    under({GaugeX - 10, GaugeY - 10}, {GaugeW + 20, GaugeH + 20}, Recess, 1);
    h.root.Set(h.gauge, "", {GaugeX, GaugeY}, {GaugeW, GaugeH}, {}, 1, Cell);
    const float phase = m.marker > 1 ? 2 - m.marker : m.marker,
                w = std::clamp(tuning.window + m.track * tuning.windowBonus, 0.f, 1.f);
    const float zoneLeft = std::clamp(m.target - w * .5f, 0.f, 1.f),
                zoneRight = std::clamp(m.target + w * .5f, 0.f, 1.f);
    const bool inside = phase >= zoneLeft && phase <= zoneRight;
    h.root.Set(h.target, "", {GaugeX + zoneLeft * GaugeW, GaugeY},
               {(zoneRight - zoneLeft) * GaugeW, GaugeH}, {}, inside ? 1.f : .6f, Lit);
    h.root.Set(h.zoneEdgeL, "", {GaugeX + zoneLeft * GaugeW, GaugeY}, {2, GaugeH}, {},
               inside ? 1.f : .5f, White);
    h.root.Set(h.zoneEdgeR, "", {GaugeX + zoneRight * GaugeW - 2, GaugeY}, {2, GaugeH}, {},
               inside ? 1.f : .5f, White);
    for (int k = 1; k < 20; ++k) {
      const bool major = k % 5 == 0;
      onTop({GaugeX + GaugeW * k / 20.f - 1, GaugeY + GaugeH - (major ? 14 : 7)},
            {2, major ? 14.f : 7.f}, Print, .35f);
    }
    const float needleX = GaugeX + phase * GaugeW;
    h.root.Set(h.needleLine, "", {needleX - 2, GaugeY - 8}, {4, GaugeH + 16}, {}, 1, Needle);
    h.root.Set(h.needleTop, GenPointer, {needleX - 10, GaugeY - 22}, {20, 14}, {}, 1, Needle);
    h.root.Set(h.gaugeCaption, "바늘이 초록 칸에 들어오면 발 버튼",
               {GaugeX + GaugeW * .5f, GaugeY + GaugeH + 24}, {}, {.5f, 0}, 1, Stamp);
  } else if (m.mode == "convpanel") {
    // UI 기획 '미니게임 화면 ② 컨베이어 제어판' (패널 300,140 / 1320×800):
    // 왼쪽 자르는 판의 노란 자를 곳(80×20)에서 같은 색 전선이 꼬여 오른쪽 끝 불
    // (지름 32)로 간다. 위에서부터 차례로, 지금 자를 곳의 전선을 따라가 끝 불이
    // 파랑이면 P1이 왼발, 핑크면 P2가 오른발을 누른다. 오른쪽 위는 남은 시간,
    // 아래 오른쪽은 실수할 때마다 하나씩 켜지는 경고등.
    const Vector3 Yellow{.93f, .72f, .16f}, Wire{.74f, .72f, .78f},
        Dim{.12f, .115f, .13f}, Blue{.08f, .32f, 1}, Pink{1, .16f, .42f},
        Off{.03f, .028f, .03f};
    const int count = (std::min)(int(m.permutation.size()), 12);
    const float seconds = (std::max)(.001f, tuning.conveyorSeconds),
                left = m.running ? (std::max)(0.f, m.time) : seconds;
    // 남은 시간: 홈에 박힌 숫자 창과 막대.
    under({1400, 160}, {172, 56}, Recess, 1);
    std::snprintf(text, sizeof(text), "%04.1f", left);
    h.root.Set(h.percent, text, {1556, 173}, {}, {1, 0}, 1, Yellow);
    under({348, 244}, {1224, 12}, Recess, 1);
    if (left > 0)
      h.root.Set(h.barFill, "", {350, 246}, {1220 * left / seconds, 8}, {}, 1, Yellow);
    // 자르는 판과 끝 불 줄. 줄 간격은 전선 수에 맞춘다.
    constexpr float BoardX = 380, BoardW = 200, Top = 330, Bottom = 650,
                    LightX = 1180, LightW = 72, LightH = 40, Dot = 32;
    const float gap = count > 1 ? (Bottom - Top) / float(count - 1) : 0;
    const auto rowY = [&](int row) { return count > 1 ? Top + row * gap : (Top + Bottom) * .5f; };
    put("자르는 판", {BoardX, 262}, {}, Stamp);
    put("끝 불", {LightX - 8, 262}, {}, Stamp);
    under({BoardX, Top - 34}, {BoardW, Bottom - Top + 68}, Recess, 1);
    under({BoardX, Top - 34}, {BoardW, 2}, White, .08f);
    under({LightX - 8, Top - 34}, {LightW + 16, Bottom - Top + 68}, Recess, 1);
    size_t dot = 0;
    for (int row = 0; row < count; ++row) {
      const int light = m.permutation[row];
      const float ay = rowY(row), by = rowY(light);
      const bool cut = m.running && row < m.index;
      // 전선: 판 안과 끝 불 앞은 곧게, 그 사이는 곧은 대각선 하나로 꼬인다.
      // 곧은 선은 교차점을 지나도 방향이 그대로라 눈으로 끝 불까지 따라갈 수
      // 있다. 점(4px)을 4px 안팎 간격으로 촘촘히 찍어 끊기지 않은 선으로 보인다.
      const float x0 = BoardX + 16, x1 = BoardX + BoardW + 40, x2 = LightX - 40,
                  x3 = LightX;
      const float lengths[3] = {x1 - x0, std::hypot(x2 - x1, by - ay), x3 - x2};
      const float total = lengths[0] + lengths[1] + lengths[2];
      const float cutX = BoardX + BoardW * .5f;
      // 전선 하나는 약 900px. 전선 수가 많으면 점 간격을 넓혀 모두 그린다.
      const float step = (std::max)(3.f, count * 900.f / float(h.points.size()));
      for (float d = 0; d <= total && dot < h.points.size(); d += step) {
        float x, y;
        if (d < lengths[0]) {
          x = x0 + d;
          y = ay;
        } else if (d < lengths[0] + lengths[1]) {
          const float u = (d - lengths[0]) / lengths[1];
          x = x1 + (x2 - x1) * u;
          y = ay + (by - ay) * u;
        } else {
          x = x2 + (d - lengths[0] - lengths[1]);
          y = by;
        }
        if (cut && std::abs(x - cutX) < 46 && y == ay)
          continue; // 잘린 자리
        h.root.Set(h.points[dot++], "", {x - 2, y - 2}, {4, 4}, {}, 1, cut ? Dim : Wire);
      }
      // 끝 불: 소켓 위의 램프. 자를 곳: 지금 차례는 흰 테두리, 자른 곳은 어둡게.
      onTop({LightX + (LightW - Dot) * .5f - 4, by - Dot * .5f - 4}, {Dot + 8, Dot + 8},
            {.02f, .02f, .022f}, 1);
      lamp({LightX + (LightW - Dot) * .5f, by - Dot * .5f}, Dot,
           m.colors[light] ? Pink : Blue);
      const bool current = m.running && row == m.index;
      const float cx = BoardX + (BoardW - 80) * .5f;
      if (current)
        onTop({cx - 5, ay - 15}, {90, 30}, White, 1);
      onTop({cx, ay - 10}, {80, 20}, cut ? Dim : Yellow, 1);
    }
    // 아래: 누를 사람 안내와 실수 경고등.
    const std::string leftKey = KeyImage(inputAdapter.keys[GameKeyBindings::LeftFoot]),
                      rightKey = KeyImage(inputAdapter.keys.RightFoot(soloControls));
    if (!leftKey.empty())
      h.root.Set(h.footKey, leftKey, {380, 744}, {56, 56});
    put("파랑이면 P1", {448, 760}, {}, P1);
    if (!rightKey.empty())
      h.root.Set(h.footKey2, rightKey, {640, 744}, {56, 56});
    put("핑크면 P2", {708, 760}, {}, P2);
    const int limit = (std::min)(item->puzzleMistakes, 9);
    const float lampsX = 1572 - limit * 40.f - 8;
    put("실수", {lampsX - 16, 760}, {1, 0}, Stamp);
    under({lampsX, 746}, {limit * 40.f + 8, 52}, Recess, 1);
    for (int n = 0; n < limit; ++n)
      lamp({lampsX + 10 + n * 40.f, 758}, 28, n < m.misses ? Lamp : Off);
  } else {
    auto text =
        item->triggerActions.empty() ? item->name : item->triggerActions;
    h.root.Set(h.body, BabyDoll::HudRoot::Wrap(*h.body.view, text, 1040, 12),
               {408, 320});
  }
}

#include "GeneratorView.h"
#include "../../LevelScenario.h"
#include "Core/Log.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/Geometry.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cmath>
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define GENERATOR_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Minigame/Generator/"
constexpr const char *WidgetPath = GENERATOR_DIR "WBP_Generator.widget.json";
constexpr const char
    *CellOnPath = GENERATOR_DIR "Textures/Integrated_Cell_On.png",
    *CellOffPath = GENERATOR_DIR "Textures/Integrated_Cell_Off.png",
    // 아트 시안: 점을 따라가는 중(Tracking)은 넓은 칸, 놓친 때(Lost)는 좁은 칸.
    *WindowWidePath = GENERATOR_DIR "Textures/TimingWindow_Wide.png",
    *WindowNarrowPath = GENERATOR_DIR "Textures/TimingWindow_Narrow.png";
#undef GENERATOR_DIR
// 판정 키 그림(KeyLabel_S)이 그리는 글자. 다른 키면 글자 칸으로 보인다.
constexpr const char *LegendKey = "S";

// 칸의 가운데를 (x, y)에 둔다. 크기는 위젯 파일 값 그대로다.
void PlaceCenter(CanvasPanelSlot &slot, const Margin &art, float x, float y) {
  slot.SetOffsets({x - art.right * .5f, y - art.bottom * .5f, art.right, art.bottom});
}
} // namespace

GeneratorView::GeneratorView() : screen(WidgetPath) {}
GeneratorView::~GeneratorView() = default;

bool GeneratorView::Find(Placed &placed, const char *name) {
  placed.view = screen.Find<ImageWidget>(name);
  placed.slot = placed.view ? dynamic_cast<CanvasPanelSlot *>(placed.view->GetSlot()) : nullptr;
  if (placed.slot)
    placed.art = placed.slot->GetOffsets();
  return placed.slot != nullptr;
}

bool GeneratorView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  // 빠진 칸을 한 번에 모두 로그로 보이도록 끝까지 찾는다.
  bool found = Find(target, "Target");
  found = Find(lockRing, "LockRing") && found;
  found = Find(cursor, "Cursor") && found;
  found = Find(window, "TimingWindow") && found;
  found = Find(needle, "TimingNeedle") && found;
  grid = screen.Find<ImageWidget>("TrackingGrid");
  const auto *track = screen.Find<ImageWidget>("TimingTrack");
  const auto *gridSlot = grid ? dynamic_cast<const CanvasPanelSlot *>(grid->GetSlot()) : nullptr;
  const auto *trackSlot = track ? dynamic_cast<const CanvasPanelSlot *>(track->GetSlot()) : nullptr;
  if (gridSlot)
    gridRect = gridSlot->GetOffsets();
  if (trackSlot)
    trackRect = trackSlot->GetOffsets();
  found = found && gridSlot && trackSlot;
  for (int i = 0; i < Cells; ++i) {
    cells[i] = screen.Find<ImageWidget>("Cell" + std::to_string(i + 1));
    found = found && cells[i];
  }
  progress = screen.Find<TextBlock>("ProgressCount");
  completed = screen.Find<ImageWidget>("Completed");
  keyLegend = screen.Find<ImageWidget>("TimingKey_Legend");
  keyText = screen.Find<TextBlock>("TimingKey_Text");
  found = found && progress && completed && keyLegend && keyText;
  if (!found) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Generator widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  cellOn = LoadSprite(CellOnPath);
  cellOff = LoadSprite(CellOffPath);
  windowWide = LoadSprite(WindowWidePath);
  windowNarrow = LoadSprite(WindowNarrowPath);
  // 빈 스프라이트는 흰 사각형으로 그려지므로, 그림이 하나라도 없으면 옛 화면을 쓴다.
  if (!cellOn || !cellOff || !windowWide || !windowNarrow) {
    Log::Write(LogLevel::Error, "BabyDoll", "Generator textures could not be loaded");
    bindFailed = true;
    return false;
  }
  bound = true;
  return true;
}

bool GeneratorView::Show(World *world, const GeneratorFrame &f) {
  if (!f.mini || !Bind()) {
    Hide();
    return false;
  }
  screen.Show(world);
  const auto &m = *f.mini;

  // 추적 칸: 점(Target)이 공 자리에 있고, 커서가 점 위면 잠금 고리를 띄운다.
  // 규칙과 같은 거리로 본다(StepScenario의 tracking).
  const bool onDot = std::hypot(f.cursor.x - m.ballX, f.cursor.y - m.ballY) < f.trackRadius;
  const float ballX = gridRect.left + m.ballX * gridRect.right,
              ballY = gridRect.top + m.ballY * gridRect.bottom;
  PlaceCenter(*target.slot, target.art, ballX, ballY);
  PlaceCenter(*lockRing.slot, lockRing.art, ballX, ballY);
  lockRing.view->SetAlpha(onDot ? 1.f : 0.f);
  // 커서 그림은 화살표 끝(왼쪽 위)을 커서 자리에 둔다.
  cursor.slot->SetOffsets({gridRect.left + f.cursor.x * gridRect.right,
                           gridRect.top + f.cursor.y * gridRect.bottom, cursor.art.right,
                           cursor.art.bottom});
  cursor.view->SetAlpha(f.drawCursor && !onDot ? 1.f : 0.f);
  completed->SetAlpha(0);

  // 배터리: 판정 성공마다 한 칸. 필요 수가 칸 수보다 적으면 남는 칸은 숨긴다.
  const int required = std::clamp(f.required, 1, 99);
  const int charged = std::clamp(m.successes, 0, required);
  for (int i = 0; i < Cells; ++i) {
    cells[i]->SetSprite(i < charged ? cellOn : cellOff);
    cells[i]->SetAlpha(i < required ? 1.f : 0.f);
  }
  progress->SetText(std::to_string(charged) + " / " + std::to_string(required));

  // 타이밍: 바늘은 0→1→0으로 오가고, 초록 칸 폭은 추적한 만큼 넓다
  // (LevelDesign::MiniGame::Press와 같은 식).
  const float phase = m.marker > 1 ? 2 - m.marker : m.marker;
  PlaceCenter(*needle.slot, needle.art, trackRect.left + phase * trackRect.right,
              needle.art.top + needle.art.bottom * .5f);
  const float width = std::clamp(f.windowBase + m.track * f.windowBonus, 0.f, 1.f);
  const float zoneLeft = std::clamp(m.target - width * .5f, 0.f, 1.f),
              zoneRight = std::clamp(m.target + width * .5f, 0.f, 1.f);
  window.slot->SetOffsets({trackRect.left + zoneLeft * trackRect.right, window.art.top,
                           (zoneRight - zoneLeft) * trackRect.right, window.art.bottom});
  window.view->SetSprite(onDot ? windowWide : windowNarrow);

  // 판정 키: 아트 그림은 S뿐이라 다른 키로 바꿨으면 글자로 보인다.
  const bool legend = f.pressKey == LegendKey;
  keyLegend->SetAlpha(legend ? 1.f : 0.f);
  if (!legend)
    keyText->SetText(f.pressKey);
  keyText->SetAlpha(legend ? 0.f : 1.f);
  return true;
}

void GeneratorView::Hide() { screen.Hide(); }

std::optional<Vector2> GeneratorView::TrackingPoint(const Vector2 &absolute) const {
  if (!bound || !screen.Shown())
    return std::nullopt;
  const Geometry &geometry = grid->GetCachedGeometry();
  const Vector2 size = geometry.GetLocalSize();
  if (size.x <= 0 || size.y <= 0)
    return std::nullopt;
  const Vector2 local = geometry.AbsoluteToLocal(absolute);
  return Vector2{std::clamp(local.x / size.x, 0.f, 1.f), std::clamp(local.y / size.y, 0.f, 1.f)};
}
} // namespace BabyDoll::WidgetLogic

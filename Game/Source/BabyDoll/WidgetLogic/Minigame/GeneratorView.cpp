#include "GeneratorView.h"
#include "../../LevelScenario.h"
#include "Core/Log.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/Geometry.h"
#include "UI/ImageWidget.h"
#include <algorithm>
#include <cmath>
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define GENERATOR_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Minigame/Generator/"
constexpr const char *WidgetPath = GENERATOR_DIR "WBP_Generator.widget.json";
constexpr const char
    *CellOnPath = GENERATOR_DIR "Textures/Integrated_Cell_Green.png",
    *CellOffPath = GENERATOR_DIR "Textures/Integrated_Cell_Off.png",
    // 아트 시안: 점을 따라가는 중(Tracking)은 넓은 칸, 놓친 때(Lost)는 좁은 칸.
    *WindowWidePath = GENERATOR_DIR "Textures/TimingWindow_Blue_Wide.png",
    *WindowNarrowPath = GENERATOR_DIR "Textures/TimingWindow_Blue_Narrow.png",
    *SirenOffPath = GENERATOR_DIR "Textures/Siren_Off.png",
    // 비상등 회전 시트(6×4, 아트 Siren.json).
    *SirenAtlasPath = GENERATOR_DIR "Textures/Siren/Siren_6x4.spriteatlas.json";
#undef GENERATOR_DIR
// 아트 Siren.json: 24칸을 초당 24칸, 한 바퀴 1초.
constexpr float SirenFramesPerSecond = 24;
// 키 이름이 93.6 판에서 이 폭을 넘으면 이 크기까지 줄인다(컨베이어 80 판의 64와 같은 비율).
constexpr float MaxGlyphWidth = 75, MinGlyphSize = 16;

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
  for (int i = 0; i < Cells; ++i)
    found = Find(cells[i], ("Cell" + std::to_string(i + 1)).c_str()) && found;
  completed = screen.Find<ImageWidget>("Completed");
  siren = screen.Find<ImageWidget>("WarningLamp");
  found = key.Bind(screen, "TimingKey_Key") && found;
  found = cancel.Bind(screen) && found;
  found = found && completed && siren;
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
  sirenOff = LoadSprite(SirenOffPath);
  sirenStill = siren->GetSprite();
  // 시트를 못 읽으면 위젯 파일의 켜진 그림을 그대로 둔다(돌지 않을 뿐).
  sirenFlipbook.Load(SirenAtlasPath, SirenFramesPerSecond);
  // 빈 스프라이트는 흰 사각형으로 그려지므로, 그림이 하나라도 없으면 옛 화면을 쓴다.
  if (!cellOn || !cellOff || !windowWide || !windowNarrow || !sirenOff || !sirenStill) {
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
  clock += f.elapsed;

  // 추적 칸: 점(Target)이 공 자리에 있다. 커서가 점 위인지는 규칙과 같은
  // 거리로 본다(StepScenario의 tracking). 새 아트에는 잠금 고리가 없다.
  const bool onDot = std::hypot(f.cursor.x - m.ballX, f.cursor.y - m.ballY) < f.trackRadius;
  const float ballX = gridRect.left + m.ballX * gridRect.right,
              ballY = gridRect.top + m.ballY * gridRect.bottom;
  PlaceCenter(*target.slot, target.art, ballX, ballY);
  // 커서 그림은 화살표 끝(왼쪽 위)을 커서 자리에 둔다.
  cursor.slot->SetOffsets({gridRect.left + f.cursor.x * gridRect.right,
                           gridRect.top + f.cursor.y * gridRect.bottom, cursor.art.right,
                           cursor.art.bottom});
  cursor.view->SetAlpha(f.drawCursor && !onDot ? 1.f : 0.f);
  // 성공한 뒤 창이 닫히기 전 잠깐(규칙의 result) 초록 완료 그림을 보인다(QA UI-01).
  completed->SetAlpha(m.result == 1 ? 1.f : 0.f);

  // 배터리: 판정 성공마다 한 칸. 필요 수가 칸 수보다 적으면 남는 칸은 숨기고,
  // 보이는 칸을 넓혀 틀을 채운다(아트는 5칸 배치뿐이라 정한 모양, SOURCE.md).
  const int required = std::clamp(f.required, 1, 99);
  const int charged = std::clamp(m.successes, 0, required);
  LayOutCells((std::min)(required, Cells));
  for (int i = 0; i < Cells; ++i) {
    cells[i].view->SetSprite(i < charged ? cellOn : cellOff);
    cells[i].view->SetAlpha(i < required ? 1.f : 0.f);
  }

  // 비상등: 발전이 끝나기 전에는 돌고, 끝나면 꺼진 그림(아트: 완료 화면은 소등).
  sirenOn = charged < required;
  const auto sirenFrame = sirenFlipbook.At(clock);
  siren->SetSprite(!sirenOn ? sirenOff : sirenFrame ? sirenFrame : sirenStill);

  // 타이밍: 바늘은 0→1→0으로 오가고, 파란 칸 폭은 추적한 만큼 넓다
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

  // 판정 키: 키 이름에 맞는 칸(영문, 마침표, 한글, 마우스 그림)만 보인다.
  key.Set(f.pressKey, MaxGlyphWidth, MinGlyphSize);
  key.SetAlpha(1);
  cancel.Update(f.mouse, f.mouseDown);
  return true;
}

void GeneratorView::LayOutCells(int count) {
  if (count == laidOutCells)
    return;
  laidOutCells = count;
  // 5칸이면 위젯 파일 자리 그대로다.
  if (count >= Cells) {
    for (auto &cell : cells)
      cell.slot->SetOffsets(cell.art);
    return;
  }
  // 첫 칸 왼쪽부터 끝 칸 오른쪽까지를 count칸으로 나눈다. 칸 사이 틈은 1·2번 칸 사이 그대로.
  const Margin &first = cells[0].art, &last = cells[Cells - 1].art;
  const float left = first.left, span = last.left + last.right - left;
  const float gap = (std::max)(0.f, cells[1].art.left - (first.left + first.right));
  const float width = (span - gap * float(count - 1)) / float(count);
  for (int i = 0; i < Cells; ++i)
    cells[i].slot->SetOffsets({left + float(i) * (width + gap), first.top, width, first.bottom});
}

void GeneratorView::Hide() {
  screen.Hide();
  sirenOn = false;
}

bool GeneratorView::CloseAt(const Vector2 &absolute) const {
  return bound && screen.Shown() && cancel.At(absolute);
}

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

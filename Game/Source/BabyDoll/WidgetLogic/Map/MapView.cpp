#include "MapView.h"
#include "../../BabyDollApplication.h"
#include "../../ContentScene.h"
#include "../../GameKeyBindings.h"
#include "../../LevelScenario.h"
#include "../Common/WidgetScreen.h"
#include "../Hud/KeyGlyph.h"
#include "Core/Log.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "MapPlan.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <utility>
namespace BabyDoll::WidgetLogic {
namespace {
// 닫기 판의 키 글자(키 판 48px). 키 이름이 넓으면 이 폭에 맞게 글자를 줄인다.
constexpr float CloseKeyMaxWidth = 40, CloseKeyMinSize = 10;

CanvasPanelSlot *SlotOf(Widget *widget) {
  return widget ? dynamic_cast<CanvasPanelSlot *>(widget->GetSlot()) : nullptr;
}
} // namespace

struct MapView::FloorScreen {
  explicit FloorScreen(std::string widgetPath) : path(widgetPath), screen(std::move(widgetPath)) {}
  bool Bind();
  std::string path;
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  // 현재 위치 묶음(CurrentLocation)과 그 안의 핀·위치판·글자.
  CanvasPanelSlot *location = nullptr, *plateSlot = nullptr, *labelSlot = nullptr;
  ImageWidget *pin = nullptr, *plate = nullptr;
  TextBlock *label = nullptr;
  // 위젯 파일 값: 핀 끝(묶음 안 좌표, 핀 그림 아래 가운데), 위치판·글자 왼쪽, 평면도 폭.
  Vector2 tip;
  float plateLeft = 0, labelLeft = 0, planWidth = 0;
  KeyGlyph closeKey;
  Widget *close = nullptr;
  // 층 탭(Tab_<층 id>). 층 번호 순서이고, 위젯에 없는 탭은 nullptr.
  std::vector<Widget *> tabs;
};

bool MapView::FloorScreen::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  location = SlotOf(screen.Find<Widget>("CurrentLocation"));
  pin = screen.Find<ImageWidget>("Pin");
  plate = screen.Find<ImageWidget>("PinLabelPlate");
  label = screen.Find<TextBlock>("PinLabel");
  plateSlot = SlotOf(plate);
  labelSlot = SlotOf(label);
  const auto *pinSlot = SlotOf(pin);
  const auto *planSlot = SlotOf(screen.Find<Widget>("PlanAndLabels"));
  close = screen.Find<Widget>("CloseMap");
  const bool keyFound = closeKey.Bind(screen, "CloseT");
  if (!location || !pinSlot || !plateSlot || !labelSlot || !planSlot || !keyFound) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", "Map widget is missing named elements: " + path);
    bindFailed = true;
    return false;
  }
  const auto &p = pinSlot->GetOffsets();
  tip = {p.left + p.right * .5f, p.top + p.bottom};
  plateLeft = plateSlot->GetOffsets().left;
  labelLeft = labelSlot->GetOffsets().left;
  planWidth = planSlot->GetOffsets().right;
  bound = true;
  return true;
}

MapView::MapView() = default;
MapView::~MapView() = default;

bool MapView::Show(World *world, const MapPlan &plan, const std::string &closeKey) {
  // 층 목록은 데이터를 읽은 뒤 바뀌지 않는다. 처음 띄울 때 층마다 화면을 만든다.
  if (floors.empty())
    for (const auto &f : plan.Floors()) {
      floors.push_back(std::make_unique<FloorScreen>(f.widget));
      floorIDs.push_back(f.id);
    }
  const auto *object = plan.Opened();
  const int shown = object && plan.Floor() < int(floors.size()) ? plan.Floor() : -1;
  for (int i = 0; i < int(floors.size()); ++i)
    if (i != shown)
      floors[i]->screen.Hide();
  if (shown < 0 || !floors[shown]->Bind()) {
    Hide();
    return false;
  }
  auto &f = *floors[shown];
  if (f.tabs.empty())
    for (const auto &id : floorIDs)
      f.tabs.push_back(f.screen.Find<Widget>("Tab_" + id));
  shownFloor = shown;
  f.screen.Show(world);

  // 현재 위치: 핀 끝이 데이터의 핀 자리에 오게 묶음을 옮긴다. 다른 층을 볼 때는 숨긴다.
  const bool pinShown = plan.PinShown();
  if (pinShown) {
    auto at = f.location->GetOffsets();
    at.left = object->pin.x - f.tip.x;
    at.top = object->pin.y - f.tip.y;
    f.location->SetOffsets(at);
    // 위치판이 평면도 오른쪽 밖으로 나가면 핀 끝을 축으로 뒤집어 왼쪽에 둔다(아트에 없어 정한 규칙).
    const float plateWidth = f.plateSlot->GetOffsets().right;
    const bool flip = at.left + f.plateLeft + plateWidth > f.planWidth;
    const float shift = flip ? 2 * f.tip.x - plateWidth - 2 * f.plateLeft : 0;
    auto plateAt = f.plateSlot->GetOffsets();
    plateAt.left = f.plateLeft + shift;
    f.plateSlot->SetOffsets(plateAt);
    auto labelAt = f.labelSlot->GetOffsets();
    labelAt.left = f.labelLeft + shift;
    f.labelSlot->SetOffsets(labelAt);
  }
  const float pinAlpha = pinShown ? 1.f : 0.f;
  f.pin->SetAlpha(pinAlpha);
  f.plate->SetAlpha(pinAlpha);
  f.label->SetAlpha(pinAlpha);

  f.closeKey.Set(closeKey, CloseKeyMaxWidth, CloseKeyMinSize);
  f.closeKey.SetAlpha(1);
  return true;
}

void MapView::Hide() {
  shownFloor = -1;
  for (auto &f : floors)
    f->screen.Hide();
}

int MapView::TabAt(const Vector2 &absolute) const {
  if (shownFloor < 0 || shownFloor >= int(floors.size()) || !floors[shownFloor]->screen.Shown())
    return -1;
  const auto &tabs = floors[shownFloor]->tabs;
  for (int i = 0; i < int(tabs.size()); ++i)
    if (tabs[i] && Contains(*tabs[i], absolute))
      return i;
  return -1;
}

bool MapView::CloseAt(const Vector2 &absolute) const {
  if (shownFloor < 0 || shownFloor >= int(floors.size()))
    return false;
  const auto &f = *floors[shownFloor];
  return f.screen.Shown() && f.close && Contains(*f.close, absolute);
}
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 안내판·팸플릿을 열면 새 지도 화면을 띄운다. 게임 규칙은 바꾸지 않는다.
// 층 이동과 닫기 클릭을 판정한다. 닫기 처리는 게임 입력 경로에서 한다.
bool BabyDollApplication::UpdateMapScreen(const InputState &input) {
  auto &s = *levelScenario;
  const auto *item = s.readID.empty() ? nullptr : s.Find(s.readID);
  // 보안 패널(secpanel)은 셔터 조작이 붙어 있어 옛 화면을 그대로 쓴다.
  const bool map = item && (s.mini.mode == "map" || s.mini.mode == "pamphlet");
  if (!map) {
    mapPlan.Close();
    mapView.Hide();
    return false;
  }
  // 데이터(MapPlans.json)에 맞지 않는 물체면 옛 화면(UpdateWidgetModals)을 그린다.
  const Vector3 &at = item->transform.position;
  if (!mapPlan.Open(s.readID, at.x, at.z)) {
    mapView.Hide();
    return false;
  }
  for (const auto &e : input.GetFrameEvents()) {
    if (e.type == KeyEventType::Pressed && (e.key == Key::Left || e.key == Key::Right))
      mapPlan.Step(e.key == Key::Left ? -1 : 1);
    if (e.type != KeyEventType::Pressed || e.key != Key::MouseLeft)
      continue;
    const auto p = input.GetMousePosition();
    if (!p)
      continue;
    const Vector2 cursor{float(p->x), float(p->y)};
    if (mapView.CloseAt(cursor)) {
      mapClick = MapClick::Close;
      break;
    }
    if (const int tab = mapView.TabAt(cursor); tab >= 0) {
      mapPlan.Select(tab);
      mapClick = MapClick::FloorTab;
    }
  }
  return mapView.Show(GetWidgetWorld(), mapPlan,
                      GameKeyBindings::Name(inputAdapter.Use(soloControls)));
}

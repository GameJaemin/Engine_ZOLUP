#include "CancelButton.h"
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector3.h"
#include "UI/ImageWidget.h"
#include "UI/Widget.h"
namespace BabyDoll::WidgetLogic {
namespace {
// 아트 버튼 색(WBP_MG_Cancel의 normalColor, pressedColor). 마우스를 올렸을 때 색은
// 아트 값(1.3)보다 크게 4로 했다. 엔진은 sRGB 그림을 선형 색에서 곱하므로 어두운 판은
// 많이 곱해야 차이가 난다(판 몸통 sRGB 23,33,46 → 1.3: 27,38,52, 4: 52,70,93).
const Vector3 NormalColor{1, 1, 1}, HoveredColor{4, 4, 4}, PressedColor{.68f, .68f, .68f};
} // namespace

bool CancelButton::Bind(WidgetScreen &screen) {
  panel = screen.Find<Widget>("Close");
  plate = screen.Find<ImageWidget>("Close_Plate");
  return panel && plate;
}

void CancelButton::Update(const std::optional<Vector2> &mouse, bool mouseDown) {
  const bool over = mouse && At(*mouse);
  plate->SetColor(!over ? NormalColor : mouseDown ? PressedColor : HoveredColor);
}

bool CancelButton::At(const Vector2 &absolute) const {
  return panel && Contains(*panel, absolute);
}
} // namespace BabyDoll::WidgetLogic

#pragma once
#include "Core/Math/Vector2.h"
#include <optional>
class ImageWidget;
class Widget;
namespace BabyDoll::WidgetLogic {
class WidgetScreen;
// 미니게임 오른쪽 아래 취소 버튼(아트 Minigames_Art_20261216/Shared/WBP_MG_Cancel).
// 위젯 파일에는 패널 Close와 바탕 그림 Close_Plate를 둔다. 엔진 Button은 비활성이어도
// 마우스 왼쪽 클릭을 가져가므로 패널 + 그림으로 두고, 누른 자리는 부른 쪽이 At으로
// 판정한다(메뉴 "Esc 닫기"와 같다).
class CancelButton {
public:
  // 칸 두 개를 찾는다. 하나라도 없으면 false(없는 이름은 FindWidget이 경고로 남긴다).
  bool Bind(WidgetScreen &screen);
  // 마우스가 위에 있으면 밝게, 누르고 있으면 어둡게 한다(아트 버튼 색).
  // mouse는 뷰포트 픽셀 위치다. Bind 뒤에 부른다.
  void Update(const std::optional<Vector2> &mouse, bool mouseDown);
  // absolute(뷰포트 픽셀)가 지난 배치의 버튼 칸 안이면 true. 배치 전이면 false.
  bool At(const Vector2 &absolute) const;

private:
  Widget *panel = nullptr;
  ImageWidget *plate = nullptr;
};
} // namespace BabyDoll::WidgetLogic

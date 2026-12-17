#include "CreditsView.h"
#include "Core/Math/Margin.h"
#include "UI/CanvasPanel.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cmath>
#include <memory>
namespace BabyDoll::WidgetLogic {
namespace {
// 흐르는 속도(위젯 단위/초). 메뉴 줄을 고르는 동안 눈을 끌지 않도록 느리게 둔다.
constexpr float Speed = 60.f;
// 이름 줄이 띠보다 길 때 끝 글자와 다음 바퀴 첫 글자 사이 빈칸(위젯 단위).
constexpr float Gap = 80.f;
} // namespace

CreditsView::CreditsView() : screen("Game/Content/BabyDoll/UI/WidgetLogic/Menu/WBP_Credits.widget.json") {}
CreditsView::~CreditsView() = default;

bool CreditsView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  band = screen.Find<CanvasPanel>("Credits_Band");
  text = screen.Find<TextBlock>("Credits_Text");
  if (band && text && textPlace.Bind(text)) {
    // 복사본은 text와 같은 글자, 모양, 배치 규칙으로 만든다. 위치만 Show가 바꾼다.
    auto copy = std::make_unique<TextBlock>();
    copy->SetText(text->GetText());
    copy->SetFont(text->GetFont());
    copy->SetFontSize(text->GetFontSize());
    copy->SetColor(text->GetColor());
    wrap = copy.get();
    wrapSlot = band->AddChildToCanvas(std::move(copy));
    if (wrapSlot) {
      wrapSlot->SetAnchors(textPlace.slot->GetAnchors());
      wrapSlot->SetAlignment(textPlace.slot->GetAlignment());
      wrapSlot->SetSizeToContent(textPlace.slot->IsSizeToContent());
      wrapSlot->SetOffsets(textPlace.art);
    }
  }
  bound = band && text && textPlace.slot && wrapSlot;
  bindFailed = !bound;
  return bound;
}

bool CreditsView::Show(World *world, float fade, float elapsed) {
  if (!Bind())
    return false;
  if (screen.Show(world))
    travelled = 0;
  screen.ResetAlpha(fade);
  // 띠 폭은 지난 배치 결과다. 처음 띄운 프레임은 아직 배치 전이라 0이므로 글자를 숨긴다.
  const float bandWidth = band->GetCachedGeometry().GetLocalSize().x;
  if (bandWidth <= 0) {
    text->SetAlpha(0);
    wrap->SetAlpha(0);
    return true;
  }
  // 한 바퀴 길이. 이름 줄이 띠보다 짧으면 띠 폭이라 왼쪽 끝에서 가려진 부분이 바로 오른쪽
  // 끝에서 보이고, 길면 글자가 겹치지 않도록 글자 폭 + Gap이다.
  const float textWidth = TextWidth(*text);
  const float period = (std::max)(bandWidth, textWidth + Gap);
  const float start = (bandWidth - textWidth) * .5f;
  travelled = std::fmod(travelled + Speed * elapsed, period);
  // x를 (-period, 0] 안에 두면 text와 x + period의 복사본 둘로 띠 전체를 덮는다.
  float x = std::fmod(start - travelled, period);
  if (x > 0)
    x -= period;
  Margin offsets = textPlace.art;
  offsets.left = x;
  textPlace.slot->SetOffsets(offsets);
  offsets.left = x + period;
  wrapSlot->SetOffsets(offsets);
  // 복사본은 ResetAlpha가 모르는 칸이라 text 알파를 그대로 따른다.
  wrap->SetAlpha(text->GetAlpha());
  return true;
}

void CreditsView::Hide() { screen.Hide(); }
} // namespace BabyDoll::WidgetLogic

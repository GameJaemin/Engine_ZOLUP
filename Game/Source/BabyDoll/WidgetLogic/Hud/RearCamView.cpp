#include "RearCamView.h"
#include "../../BabyDollApplication.h"
#include "../../RearCameraComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "Core/Log.h"
#include "UI/ImageWidget.h"
#include <algorithm>
#include <cmath>
namespace BabyDoll::WidgetLogic {
namespace {
constexpr const char *WidgetPath = "Game/Content/BabyDoll/UI/WidgetLogic/Hud/WBP_RearCam.widget.json";
} // namespace

RearCamView::RearCamView() : screen(WidgetPath) {}
RearCamView::~RearCamView() = default;

bool RearCamView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  video = screen.Find<ImageWidget>("Video");
  dot = screen.Find<ImageWidget>("RecDot");
  if (!video || !dot) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Rear camera widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  dotAlpha = dot->GetAlpha();
  bound = true;
  return true;
}

bool RearCamView::Show(World *world, const RearCamFrame &frame) {
  justShown = false;
  if (!Bind()) {
    Hide();
    return false;
  }
  const float fade = std::clamp(frame.fade, 0.f, 1.f);
  if (fade <= 0) {
    Clear();
    return true;
  }
  justShown = screen.Show(world);
  // 테두리·바탕·덮개·REC 판·글자는 위젯 파일 알파 × fade.
  screen.ResetAlpha(fade);
  // 영상 칸에는 그림이 없어서, 영상이 없을 때 알파를 남기면 흰 사각형이 된다.
  const bool live = frame.video && frame.target;
  video->SetRenderTarget(live ? frame.target : nullptr);
  video->SetAlpha(live ? fade : 0.f);
  const bool on = std::fmod((std::max)(frame.clock, 0.f), DotPeriod) < DotOn;
  dot->SetAlpha(on ? dotAlpha * fade : 0.f);
  return true;
}

void RearCamView::Clear() {
  if (!screen.Shown())
    return;
  screen.ResetAlpha(0);
  // 영상 칸은 파일 알파가 0이라 ResetAlpha로 0이 된다. 들고 있던 영상만 놓는다.
  if (video)
    video->SetRenderTarget(nullptr);
}

void RearCamView::Hide() { screen.Hide(); }
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 후방 카메라 상태에서 이번 프레임 값을 채운다. 켜고 끄는 조건은 바꾸지 않는다.
bool BabyDollApplication::UpdateRearCamScreen(float fade) {
  using namespace BabyDoll::WidgetLogic;
  // 개발자 도구의 '옛 HUD 화면'을 켜면 새 화면을 숨기고 옛 화면을 그린다.
  if (legacyHudUi || !rearView) {
    rearCamScreen.Clear();
    return false;
  }
  RearCamFrame f;
  f.fade = rearView->IsVisible() ? fade : 0.f;
  auto *capture = rearView->GetCapture();
  f.target = capture ? capture->GetRenderTarget() : nullptr;
  f.video = capture && !paused;
  f.clock = gameTime;
  const bool drawn = rearCamScreen.Show(GetWidgetWorld(), f);
  if (rearCamScreen.JustShown())
    RaiseLayersOverHud();
  return drawn;
}

#pragma once
#include "../Common/WidgetScreen.h"
#include <memory>
class ImageWidget;
class TextureRenderTarget2D;
class World;
namespace BabyDoll::WidgetLogic {
// 이번 프레임에 후방 CCTV에 보일 값. 켜고 끄는 조건(추격 + 유지 시간, 설정
// "후방 카메라")과 영상은 RearCameraComponent가 정하고 여기서는 읽기만 한다.
struct RearCamFrame {
  // HUD 전체 페이드 × CCTV가 켜져 있는지(0~1). 0이면 모두 숨긴다.
  float fade = 0;
  // 찍은 영상. 없거나 video가 false면 영상 칸을 숨기고 검은 바탕이 보인다
  // (일시정지 중에는 영상이 멈추므로 숨긴다. 옛 화면과 같다).
  std::shared_ptr<const TextureRenderTarget2D> target;
  bool video = false;
  // 녹화 점 깜빡임에 쓰는 시간(초).
  float clock = 0;
};

// 후방 CCTV 위젯(WBP_RearCam)에 영상과 녹화 점을 옮긴다. 칸 이름과 원본은
// 위젯 폴더의 SOURCE.md에 있다.
//
// 발 차례 버튼과 같이 한 번 붙이면 내리지 않고 알파로만 숨긴다(위젯 층에
// 순서 지정이 없어 나중에 여는 메뉴·미니게임 창 아래에 남게 한다).
class RearCamView {
public:
  RearCamView();
  ~RearCamView();
  RearCamView(const RearCamView &) = delete;
  RearCamView &operator=(const RearCamView &) = delete;

  // frame 값으로 화면을 맞춘다. 이 화면이 맡았으면 true이고, 위젯 파일을
  // 못 읽었으면 false다(부른 쪽이 옛 화면을 그린다).
  bool Show(World *world, const RearCamFrame &frame);
  // 지난 Show에서 새로 붙였으면 true. 부른 쪽이 위에 있어야 할 층을 다시 올린다.
  bool JustShown() const { return justShown; }
  // 붙여 둔 채로 모든 칸을 투명하게 한다.
  void Clear();
  // 화면을 내린다. 붙인 World가 살아 있을 때 부른다.
  void Hide();

  // 녹화 점이 1초에 켜져 있는 시간(초). 옛 화면 "● 녹화" 깜빡임과 같다.
  static constexpr float DotPeriod = 1, DotOn = .6f;

private:
  bool Bind();
  WidgetScreen screen;
  bool bound = false, bindFailed = false, justShown = false;
  ImageWidget *video = nullptr, *dot = nullptr;
  // 위젯 파일에 적힌 녹화 점 알파.
  float dotAlpha = 1;
};
} // namespace BabyDoll::WidgetLogic

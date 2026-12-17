#pragma once
#include "../Common/WidgetScreen.h"
#include <memory>
#include <string>
#include <unordered_map>
class CanvasPanelSlot;
class ImageWidget;
class Sprite;
class TextBlock;
class World;
namespace BabyDoll::WidgetLogic {
// 그림 안내문. 안내문(role "sign") 물체의 글 칸(triggerActions)에 글 대신
// .png 경로가 적혀 있으면 그 그림을 화면 가운데에 띄운다(WBP_ReadImage).
// 열고 닫기(상호작용 키·Esc), 일시정지, 종이 소리, readClose 이벤트는 글 안내문과 같다.
// 그림은 위젯 파일의 Image 칸 크기 안에 비율을 지켜 맞춘다.
class ReadImageView {
public:
  ReadImageView();
  ~ReadImageView();
  ReadImageView(const ReadImageView &) = delete;
  ReadImageView &operator=(const ReadImageView &) = delete;

  // text가 그림 경로(.png로 끝남)인지.
  static bool IsImagePath(const std::string &text);
  // imagePath 그림을 world 위에 띄운다. closeKey는 닫기 안내에 쓸 상호작용 키 이름.
  // 위젯이나 그림을 못 읽으면 false이며 아무것도 띄우지 않는다(이유는 로그).
  bool Show(World *world, const std::string &imagePath, const std::string &closeKey);
  // 화면을 내린다. 붙인 World가 살아 있을 때 부른다.
  void Hide();

private:
  bool Bind();
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  ImageWidget *image = nullptr;
  CanvasPanelSlot *imageSlot = nullptr;
  TextBlock *hint = nullptr;
  // 위젯 파일의 Image 칸(가운데 기준 위치와 최대 크기).
  Margin box;
  // 읽은 그림. 못 읽은 경로도 nullptr로 적어 두어 매 프레임 다시 읽지 않는다.
  std::unordered_map<std::string, std::shared_ptr<const Sprite>> sprites;
  std::string shownPath;
};
} // namespace BabyDoll::WidgetLogic

#include "ReadImageView.h"
#include "../../BabyDollApplication.h"
#include "../../ContentScene.h"
#include "../../GameKeyBindings.h"
#include "../../LevelScenario.h"
#include "Core/Log.h"
#include "Core/Math/Vector2.h"
#include "Texture/Sprite.h"
#include "Texture/Texture2D.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <algorithm>
#include <cctype>
namespace BabyDoll::WidgetLogic {
namespace {
constexpr const char *WidgetPath = "Game/Content/BabyDoll/UI/WidgetLogic/Map/WBP_ReadImage.widget.json";
} // namespace

ReadImageView::ReadImageView() : screen(WidgetPath) {}
ReadImageView::~ReadImageView() = default;

bool ReadImageView::IsImagePath(const std::string &text) {
  if (text.size() < 5)
    return false;
  std::string ext = text.substr(text.size() - 4);
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext == ".png";
}

bool ReadImageView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  image = screen.Find<ImageWidget>("Image");
  hint = screen.Find<TextBlock>("CloseHint");
  imageSlot = image ? dynamic_cast<CanvasPanelSlot *>(image->GetSlot()) : nullptr;
  if (!image || !hint || !imageSlot) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Read image widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  box = imageSlot->GetOffsets();
  bound = true;
  return true;
}

bool ReadImageView::Show(World *world, const std::string &imagePath, const std::string &closeKey) {
  if (!Bind()) {
    Hide();
    return false;
  }
  auto found = sprites.find(imagePath);
  if (found == sprites.end())
    found = sprites.emplace(imagePath, LoadSprite(imagePath)).first;
  const auto &sprite = found->second;
  if (!sprite || !sprite->GetTexture()) {
    Hide();
    return false;
  }
  if (imagePath != shownPath) {
    image->SetSprite(sprite);
    // 그림 비율을 지키며 Image 칸 안에 맞춘다. 칸은 가운데 기준이라 위치는 그대로다.
    const auto &texture = *sprite->GetTexture();
    const float w = float(texture.GetWidth()) * sprite->GetUvSize().x;
    const float h = float(texture.GetHeight()) * sprite->GetUvSize().y;
    const float scale = w > 0 && h > 0 ? (std::min)(box.right / w, box.bottom / h) : 1.f;
    Margin at = box;
    at.right = w * scale;
    at.bottom = h * scale;
    imageSlot->SetOffsets(at);
    image->SetImageSize(Vector2{at.right, at.bottom});
    shownPath = imagePath;
  }
  hint->SetText(closeKey + " 또는 Esc 닫기");
  screen.Show(world);
  return true;
}

void ReadImageView::Hide() { screen.Hide(); }
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 그림 경로가 적힌 안내문을 열면 그림 화면을 띄운다. 게임 규칙은 바꾸지 않는다.
// 글이 적힌 안내문은 false를 돌려 옛 화면(UpdateWidgetModals)이 그대로 그린다.
bool BabyDollApplication::UpdateReadImageScreen() {
  using BabyDoll::WidgetLogic::ReadImageView;
  auto &s = *levelScenario;
  const auto *item = s.readID.empty() ? nullptr : s.Find(s.readID);
  if (!item || s.mini.mode != "sign" || !ReadImageView::IsImagePath(item->triggerActions)) {
    readImageView.Hide();
    return false;
  }
  return readImageView.Show(GetWidgetWorld(), item->triggerActions,
                            GameKeyBindings::Name(inputAdapter.Use(soloControls)));
}

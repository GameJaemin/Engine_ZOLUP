#include "WidgetScreen.h"
#include "AssetManager.h"
#include "Core/Log.h"
#include "Texture/SpriteAtlas.h"
#include "UI/Geometry.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include "UI/WidgetLayer.h"
#include "World.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace BabyDoll::WidgetLogic {
namespace {
// 위젯 파일에 적힌 알파를 그림·글자 칸마다 받아 둔다.
void CollectAlpha(Widget &widget, std::vector<std::pair<ImageWidget *, float>> &images,
                  std::vector<std::pair<TextBlock *, float>> &texts) {
  if (auto *image = dynamic_cast<ImageWidget *>(&widget))
    images.emplace_back(image, image->GetAlpha());
  else if (auto *text = dynamic_cast<TextBlock *>(&widget))
    texts.emplace_back(text, text->GetAlpha());
  for (std::size_t i = 0; i < widget.GetChildCount(); ++i)
    CollectAlpha(widget.GetChildAt(i), images, texts);
}
} // namespace

WidgetScreen::WidgetScreen(std::string p) : path(std::move(p)) {}
WidgetScreen::~WidgetScreen() = default;

bool WidgetScreen::Load() {
  if (root)
    return true;
  if (failed)
    return false;
  failed = true;
  // 실패 이유는 AssetManager와 InstantiateWidgetTree가 남긴다.
  const auto tree = AssetManager::Get().LoadWidgetTree(path);
  if (!tree)
    return false;
  detached = InstantiateWidgetTree(*tree);
  if (!detached) {
    Log::Write(LogLevel::Error, "BabyDoll", "Widget screen could not be built: " + path);
    return false;
  }
  root = detached.get();
  CollectAlpha(*root, imageAlpha, textAlpha);
  failed = false;
  return true;
}

bool WidgetScreen::Show(World *w) {
  if (world != w)
    Hide();
  if (!w || !Load() || !detached)
    return false;
  w->GetWidgetLayer().AddRootWidget(std::move(detached));
  world = w;
  return true;
}

void WidgetScreen::ResetAlpha(float fade) {
  for (const auto &[image, alpha] : imageAlpha)
    image->SetAlpha(alpha * fade);
  for (const auto &[text, alpha] : textAlpha)
    text->SetAlpha(alpha * fade);
}

std::optional<Vector2> LocalPoint(const Widget &widget, const Vector2 &absolute,
                                  const Vector2 &margin) {
  const Geometry &geometry = widget.GetCachedGeometry();
  const Vector2 size = geometry.GetLocalSize();
  if (size.x <= 0 || size.y <= 0)
    return std::nullopt;
  const Vector2 local = geometry.AbsoluteToLocal(absolute);
  if (local.x < -margin.x || local.y < -margin.y || local.x > size.x + margin.x ||
      local.y > size.y + margin.y)
    return std::nullopt;
  return local;
}

float TextWidth(TextBlock &text) {
  // 배율 1로 재면 위젯 단위 폭이다. 다음 배치 때 화면 배율로 다시 잰다.
  text.Prepass(1.f);
  return text.GetDesiredSize().x;
}

bool PlateSet::Load(std::initializer_list<std::pair<float, const char *>> list) {
  plates.clear();
  bool ok = true;
  for (const auto &[width, path] : list) {
    auto sprite = LoadSprite(path);
    ok = ok && sprite != nullptr;
    plates.push_back({width, std::move(sprite)});
  }
  std::ranges::sort(plates, {}, &Plate::width);
  return ok && !plates.empty();
}

const PlateSet::Plate &PlateSet::Pick(float needed) const {
  for (const auto &plate : plates)
    if (plate.width >= needed)
      return plate;
  return plates.back();
}

void WidgetScreen::Hide() {
  if (world && root) {
    detached = world->GetWidgetLayer().RemoveRootWidget(*root);
    world = nullptr;
  }
}

std::shared_ptr<const Sprite> LoadSprite(std::string_view path) {
  return AssetManager::Get().LoadSprite(path);
}

bool Flipbook::Load(std::string_view atlasPath, float framesPerSecond) {
  frames.clear();
  fps = framesPerSecond > 0 ? framesPerSecond : 1;
  // 실패 이유는 AssetManager가 남긴다.
  const auto atlas = AssetManager::Get().LoadSpriteAtlas(atlasPath);
  if (!atlas)
    return false;
  frames = atlas->sprites;
  return !frames.empty();
}

std::shared_ptr<const Sprite> Flipbook::At(float seconds) const {
  if (frames.empty())
    return nullptr;
  const auto frame = static_cast<long long>(std::floor((std::max)(0.f, seconds) * fps));
  return frames[static_cast<std::size_t>(frame % static_cast<long long>(frames.size()))];
}
} // namespace BabyDoll::WidgetLogic

#include "HudRoot.h"
#include "AssetManager.h"
#include "HudStyle.h"
#include "Texture/Texture2D.h"
#include "UI/UIScale.h"
#include "UI/CanvasPanel.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/WidgetLayer.h"
#include "World.h"
#include <algorithm>
namespace BabyDoll {
HudRoot::HudRoot(Layout l) : layout(l) {
  auto p = std::make_unique<CanvasPanel>();
  root = p.get();
  detached = std::move(p);
}
HudRoot::~HudRoot() = default;
void HudRoot::Attach(World *w) {
  if (world != w)
    Detach();
  if (w && detached) {
    w->GetWidgetLayer().AddRootWidget(std::move(detached));
    world = w;
  }
}
Vector2 HudRoot::CanvasSize() const {
  const Vector2 size = root->GetCachedGeometry().GetLocalSize();
  return size.x > 0 && size.y > 0 ? size : UIDesignSize;
}
Vector2 HudRoot::ToCanvas(const Vector2 &absolute) const {
  Vector2 p = root->GetCachedGeometry().AbsoluteToLocal(absolute);
  if (layout == Layout::Artboard) {
    const Vector2 canvas = CanvasSize();
    p.x -= (canvas.x - UIDesignSize.x) * .5f;
    p.y -= (canvas.y - UIDesignSize.y) * .5f;
  }
  return p;
}
void HudRoot::Place(CanvasPanelSlot &slot, Vector2 pos, Vector2 size,
                    Vector2 anchor) const {
  if (layout == Layout::Artboard) {
    // 아트보드 안의 앵커 점을 화면 가운데 기준 거리로 바꾼다.
    pos.x += (anchor.x - .5f) * UIDesignSize.x;
    pos.y += (anchor.y - .5f) * UIDesignSize.y;
    anchor = {.5f, .5f};
  }
  slot.SetAnchors({anchor, anchor});
  slot.SetOffsets({pos.x, pos.y, size.x, size.y});
}
void HudRoot::Detach() {
  if (world) {
    detached = world->GetWidgetLayer().RemoveRootWidget(*root);
    world = nullptr;
  }
}
HudRoot::Text HudRoot::AddText(float size, bool title) {
  auto v = std::make_unique<TextBlock>();
  v->SetFont(AssetManager::Get().LoadFont(
      title ? BabyDollHudStyle::TitleFont() : BabyDollHudStyle::BodyFont()));
  v->SetFontSize(size);
  v->SetAlpha(0);
  Text t{v.get(), root->AddChildToCanvas(std::move(v))};
  t.slot->SetSizeToContent(true);
  texts.push_back(t.view);
  return t;
}
HudRoot::Image HudRoot::AddImage() {
  auto v = std::make_unique<ImageWidget>();
  v->SetAlpha(0);
  Image t{v.get(), root->AddChildToCanvas(std::move(v)), {}};
  images.push_back(t.view);
  return t;
}
HudRoot::Panel HudRoot::AddPanel() {
  Panel p;
  for (auto &s : p.slices)
    s = AddImage();
  return p;
}
void HudRoot::Set(Text &t, const std::string &v, Vector2 pos, Vector2 anchor,
                  Vector2 align, float a, Vector3 c) {
  t.view->SetText(v);
  t.view->SetColor(c);
  t.view->SetAlpha(a);
  t.view->Prepass(1);
  t.slot->SetAlignment(align);
  Place(*t.slot, pos, {}, anchor);
}
void HudRoot::Set(Image &t, const std::string &path, Vector2 pos, Vector2 size,
                  Vector2 anchor, float a, Vector3 c) {
  if (t.path != path) {
    t.path = path;
    t.view->SetTexture(path.empty() ? nullptr
                                    : AssetManager::Get().LoadTexture2D(
                                          path, TextureFormat::RGBA8SRGB));
  }
  t.view->SetColor(c);
  t.view->SetAlpha(a);
  t.slot->SetAlignment({});
  Place(*t.slot, pos, size, anchor);
}
void HudRoot::SetStretch(Image &t, const std::string &path, Vector2 minimum,
                         Vector2 maximum, float a, Vector3 c) {
  Set(t, path, {}, {}, {}, a, c);
  t.slot->SetAnchors({minimum, maximum});
  t.slot->SetOffsets({0, 0, 0, 0});
}
void HudRoot::SetRenderTarget(Image &t,
                              std::shared_ptr<const TextureRenderTarget2D> target,
                              Vector2 pos, Vector2 size, Vector2 anchor,
                              float a) {
  t.path.clear();
  t.view->SetRenderTarget(std::move(target));
  t.view->SetColor({1, 1, 1});
  t.view->SetAlpha(a);
  Place(*t.slot, pos, size, anchor);
}
void HudRoot::Set(Panel &p, Vector2 pos, Vector2 size, float a, Vector3 c,
                  Vector2 anchor) {
  const float edge = 12;
  float x[4]{pos.x, pos.x + edge, pos.x + size.x - edge, pos.x + size.x};
  float y[4]{pos.y, pos.y + edge, pos.y + size.y - edge, pos.y + size.y};
  for (int r = 0; r < 3; ++r)
    for (int k = 0; k < 3; ++k)
      Set(p.slices[r * 3 + k], BabyDollHudStyle::PanelImage(r, k), {x[k], y[r]},
          {x[k + 1] - x[k], y[r + 1] - y[r]}, anchor, a, c);
}
void HudRoot::Fade(float a) {
  for (auto *v : texts)
    v->SetAlpha(v->GetAlpha() * a);
  for (auto *v : images)
    v->SetAlpha(v->GetAlpha() * a);
}
std::string HudRoot::Typed(const std::string &v, float time, float speed) {
  if (time < 0)
    return {};
  const size_t count = size_t(time * speed);
  size_t n = 0, i = 0;
  for (; i < v.size(); ++i)
    if ((static_cast<unsigned char>(v[i]) & 0xc0) != 0x80 && n++ == count)
      break;
  return v.substr(0, i);
}
std::string HudRoot::Wrap(TextBlock &m, const std::string &v, float width,
                          int maxLines) {
  std::vector<std::string> lines;
  std::string line;
  for (size_t i = 0; i < v.size();) {
    size_t end = i + 1;
    unsigned char ch = v[i];
    if (ch >= 0x80) {
      while (end < v.size() &&
             (static_cast<unsigned char>(v[end]) & 0xc0) == 0x80)
        ++end;
    } else if (ch != ' ' && ch != '\n') {
      while (end < v.size() && static_cast<unsigned char>(v[end]) < 0x80 &&
             v[end] != ' ' && v[end] != '\n')
        ++end;
    }
    auto token = v.substr(i, end - i);
    i = end;
    if (token == "\n") {
      lines.push_back(line);
      line.clear();
      continue;
    }
    m.SetText(line + token);
    m.Prepass(1);
    if (!line.empty() && m.GetDesiredSize().x > width) {
      lines.push_back(line);
      line.clear();
      if (token == " ")
        continue;
    }
    line += token;
  }
  lines.push_back(line);
  size_t first = maxLines > 0 && lines.size() > size_t(maxLines)
                     ? lines.size() - maxLines
                     : 0;
  std::string out;
  for (size_t i = first; i < lines.size(); ++i) {
    if (i > first)
      out += '\n';
    out += lines[i];
  }
  return out;
}
} // namespace BabyDoll

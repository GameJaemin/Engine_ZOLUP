#include "RadioSubtitleHud.h"
#include "HudStyle.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <vector>
namespace BabyDoll {
namespace {
// 견본의 외곽선 12겹 자리(RadioStroke 2 기준 px). 2px 둘레에서 모서리를 뺀 모양이다.
constexpr Vector2 StrokeOffsets[RadioSubtitleHud::StrokeCount] = {
    {-2, -1}, {-2, 0}, {-2, 1}, {-1, -2}, {-1, 2}, {0, -2},
    {0, 2},   {1, -2}, {1, 2},  {2, -1},  {2, 0},  {2, 1}};

bool IsLead(unsigned char c) { return (c & 0xc0) != 0x80; }

size_t CountChars(const std::string &v) {
  size_t n = 0;
  for (unsigned char c : v)
    n += IsLead(c);
  return n;
}

// 앞에서 count 글자만 남긴다(UTF-8 글자 단위).
std::string Prefix(const std::string &v, size_t count) {
  size_t n = 0, i = 0;
  for (; i < v.size(); ++i)
    if (IsLead(static_cast<unsigned char>(v[i])) && n++ == count)
      break;
  return v.substr(0, i);
}

struct Row {
  std::string text;
  // 이 줄 뒤에서 줄바꿈으로 빠진 글자(띄어쓰기나 '\n') 수. 타이핑 글자 수를 맞출 때 쓴다.
  size_t dropped = 0;
};

// 띄어쓰기 단위로 나눈다. 낱말 하나가 폭보다 길면 그 줄만 넘친다(라디오 대사는 짧다).
std::vector<Row> WrapWords(TextBlock &measure, const std::string &value,
                           float width) {
  std::vector<Row> rows;
  std::string line, word;
  auto fits = [&](const std::string &v) {
    measure.SetText(v);
    measure.Prepass(1);
    return measure.GetDesiredSize().x <= width;
  };
  auto putWord = [&] {
    if (word.empty())
      return;
    if (line.empty())
      line = word;
    else if (fits(line + ' ' + word))
      line += ' ' + word;
    else {
      rows.push_back({line, 1});
      line = word;
    }
    word.clear();
  };
  for (char c : value) {
    if (c == ' ') {
      putWord();
    } else if (c == '\n') {
      putWord();
      rows.push_back({line, 1});
      line.clear();
    } else
      word += c;
  }
  putWord();
  rows.push_back({line, 0});
  return rows;
}
} // namespace

void RadioSubtitleHud::Build(HudRoot &root) {
  // 외곽선을 모두 먼저 만들어 어느 줄 글자도 다른 줄 외곽선에 덮이지 않게 한다.
  for (auto &line : lines)
    for (auto &stroke : line.strokes)
      stroke = root.AddText(BabyDollHudStyle::RadioNearSize);
  for (auto &line : lines)
    line.text = root.AddText(BabyDollHudStyle::RadioNearSize);
}

float RadioSubtitleHud::FontSize(float distance) {
  using namespace BabyDollHudStyle;
  const float t = std::clamp((distance - RadioNear) / (RadioFar - RadioNear), 0.f, 1.f);
  return RadioNearSize + (RadioFarSize - RadioNearSize) * t;
}

void RadioSubtitleHud::Draw(HudRoot &root, const std::string &text, size_t shown,
                            Vector2 bottom, float distance, int maxLines) {
  using namespace BabyDollHudStyle;
  // 대사 전체를 기준 크기에서 나눈다(첫 줄 글자 칸으로 잰다).
  TextBlock &measure = *lines[0].text.view;
  measure.SetFontSize(RadioNearSize);
  const std::vector<Row> rows = WrapWords(measure, text, RadioWrapWidth);
  // 타이핑된 글자를 줄마다 나눠 담는다.
  std::vector<std::string> visible;
  size_t left = shown;
  for (const Row &row : rows) {
    if (left == 0)
      break;
    const size_t chars = CountChars(row.text);
    visible.push_back(Prefix(row.text, (std::min)(left, chars)));
    left -= (std::min)(left, chars + row.dropped);
  }
  if (visible.empty())
    return;
  const size_t keep = size_t(std::clamp(maxLines, 1, MaxLines));
  if (visible.size() > keep)
    visible.erase(visible.begin(), visible.end() - keep);
  const float size = FontSize(distance), spacing = size * RadioLineSpacing,
              stroke = RadioStroke / 2;
  const int count = int(visible.size());
  for (int i = 0; i < count; ++i) {
    Line &line = lines[i];
    const Vector2 at{bottom.x, bottom.y - (count - 1 - i) * spacing};
    for (int k = 0; k < StrokeCount; ++k) {
      line.strokes[k].view->SetFontSize(size);
      root.Set(line.strokes[k], visible[i],
               {at.x + StrokeOffsets[k].x * stroke, at.y + StrokeOffsets[k].y * stroke},
               {}, {.5f, 1}, 1, RadioStrokeColor);
    }
    line.text.view->SetFontSize(size);
    root.Set(line.text, visible[i], at, {}, {.5f, 1}, 1, RadioTextColor);
  }
}
} // namespace BabyDoll

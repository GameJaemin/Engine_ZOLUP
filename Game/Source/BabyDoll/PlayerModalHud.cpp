#include "PlayerModalHud.h"
PlayerModalHud::PlayerModalHud() {
  panel = root.AddPanel();
  for (auto &b : boxes)
    b = root.AddImage();
  // 뒤에 만든 위젯이 위에 그려진다: 방 칸 -> 현재 위치 점 -> 글자.
  marker = root.AddImage();
  title = root.AddText(40);
  body = root.AddText();
  status = root.AddText(20);
  hint = root.AddText(20);
  for (auto &l : labels)
    l = root.AddText(20);
}

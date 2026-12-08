#include "PlayerModalHud.h"
PlayerModalHud::PlayerModalHud() {
  panel = root.AddPanel();
  for (auto &b : boxes)
    b = root.AddImage();
  for (auto &p : points)
    p = root.AddImage();
  marker = root.AddImage();
  ball = root.AddImage();
  target = root.AddImage();
  tracking = root.AddImage();
  title = root.AddText(40);
  body = root.AddText();
  status = root.AddText(20);
  hint = root.AddText(20);
  for (auto &l : labels)
    l = root.AddText(20);
}

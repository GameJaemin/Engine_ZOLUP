#include "PlayerGameHud.h"
PlayerGameHud::PlayerGameHud() : bodyHeart(root) {
  hideShade = root.AddImage();
  for (auto &v : errors)
    v = root.AddImage();
  card = root.AddPanel();
  cardIcon = root.AddImage();
  heartMonitor.Build(root);
  held = root.AddText(20);
  subtitle = root.AddText();
  radioSubtitle.Build(root);
  navGuide.Build(root);
  respawn = root.AddText(40);
  objective = root.AddText(20);
  exitArrow = root.AddText(40);
  toast = root.AddText(20);
  movement = root.AddText(20);
  cardText = root.AddText(20);
  for (auto &v : crosshair)
    v = root.AddImage();
}

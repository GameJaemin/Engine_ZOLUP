#include "PlayerGameHud.h"
PlayerGameHud::PlayerGameHud() : bodyHeart(root) {
  hideShade = root.AddImage();
  for (auto &v : errors)
    v = root.AddImage();
  rear = root.AddPanel();
  rearVideo = root.AddImage();
  card = root.AddPanel();
  cardIcon = root.AddImage();
  bpm = root.AddText(56);
  bpmLabel = root.AddText(20);
  held = root.AddText(20);
  subtitle = root.AddText();
  radio = root.AddText();
  respawn = root.AddText(40);
  objective = root.AddText(20);
  rearTitle = root.AddText(20);
  rearDistance = root.AddText(20);
  exitArrow = root.AddText(40);
  toast = root.AddText(20);
  movement = root.AddText(20);
  cardText = root.AddText(20);
  for (auto &v : feet)
    v = root.AddImage();
  for (auto &v : footLabels)
    v = root.AddText(18);
  for (auto &v : ecg)
    v = root.AddImage();
  for (auto &v : crosshair)
    v = root.AddImage();
}

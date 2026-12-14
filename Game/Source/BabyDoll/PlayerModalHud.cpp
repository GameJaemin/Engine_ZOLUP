#include "PlayerModalHud.h"
PlayerModalHud::PlayerModalHud() {
  panel = root.AddPanel();
  plate = root.AddImage();
  for (auto &b : boxes)
    b = root.AddImage();
  for (auto &p : points)
    p = root.AddImage();
  // 뒤에 만든 이미지가 위에 그려진다: 칸·게이지 → 초록 칸·바늘 → 점 → 커서.
  boxFrame = root.AddImage();
  tracking = root.AddImage();
  barTrack = root.AddImage();
  barFill = root.AddImage();
  noiseTag = root.AddImage();
  gauge = root.AddImage();
  target = root.AddImage();
  needle = root.AddImage();
  footKey = root.AddImage();
  footKey2 = root.AddImage();
  for (auto &o : overlays)
    o = root.AddImage();
  for (auto *i : {&hazard, &beaconBeam, &beacon, &mouseIcon, &meterTrack, &meterFill,
                  &zoneEdgeL, &zoneEdgeR, &needleLine, &needleTop, &cellFlash, &ballGlow})
    *i = root.AddImage();
  for (auto &screw : screws)
    screw = root.AddImage();
  ball = root.AddImage();
  scanlines = root.AddImage();
  vignette = root.AddImage();
  marker = root.AddImage();
  cursorDot = root.AddImage();
  title = root.AddText(40);
  body = root.AddText();
  status = root.AddText(20);
  hint = root.AddText(20);
  percent = root.AddText(24);
  closeHint = root.AddText(18);
  noiseText = root.AddText(18);
  trackCaption = root.AddText(18);
  gaugeCaption = root.AddText(18);
  for (auto &l : labels)
    l = root.AddText(20);
}

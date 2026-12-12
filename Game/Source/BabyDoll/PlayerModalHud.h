#pragma once
#include "HudRoot.h"
#include <array>
struct PlayerModalHud {
  PlayerModalHud();
  // 지도·패널 모달은 1920×1080 한 장으로 짰으므로 화면 가운데 아트보드에 놓는다.
  BabyDoll::HudRoot root{BabyDoll::HudRoot::Layout::Artboard};
  BabyDoll::HudRoot::Panel panel;
  // 발전기 조작판 철판 (모든 발전기 요소 아래).
  BabyDoll::HudRoot::Image plate;
  BabyDoll::HudRoot::Text title, body, status, hint;
  std::array<BabyDoll::HudRoot::Text, 64> labels;
  std::array<BabyDoll::HudRoot::Image, 64> boxes;
  std::array<BabyDoll::HudRoot::Image, 1200> points;
  BabyDoll::HudRoot::Image marker, ball, target, tracking;
  // 발전기 미니게임(UI 기획 '미니게임 화면 ① 발전기'): 그리는 순서대로 선언한다.
  BabyDoll::HudRoot::Image boxFrame, barTrack, barFill, gauge, needle, noiseTag,
      footKey, footKey2;
  // 전선 위에 그리는 것(컨베이어 제어판의 자를 곳·끝 불·실수 칸).
  std::array<BabyDoll::HudRoot::Image, 64> overlays;
  // 발전기 조작판 꾸밈 (overlays 위). 화면 줄무늬·가장자리는 점 위, 커서 아래.
  BabyDoll::HudRoot::Image hazard, beaconBeam, beacon, mouseIcon, meterTrack,
      meterFill, zoneEdgeL, zoneEdgeR, needleLine, needleTop, cellFlash, ballGlow,
      scanlines, vignette, cursorDot;
  std::array<BabyDoll::HudRoot::Image, 4> screws;
  BabyDoll::HudRoot::Text percent, closeHint, noiseText, trackCaption,
      gaugeCaption;
  int floor = -1;
  // 발전기 연출용 시계와, 발전 칸이 찬 순간을 잠깐 빛내는 상태.
  float clock = 0, chargeFlash = 0;
  int shownCharge = -1;
};

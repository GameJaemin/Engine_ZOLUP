#pragma once

#include "Core/Math/Vector2.h"
#include "Input/Key.h"

#include <memory>
#include <optional>
#include <string>

class CanvasPanel;
class CanvasPanelSlot;
class Font;
class ImageWidget;
class TextBlock;
class Widget;
class World;

/** 이번 프레임에 보여 줄 상호작용 안내다. 키는 PrototypeInputAdapter의 실제
 * 바인딩을 넣는다. */
struct InteractionPromptState {
  // 상호작용 키를 누르는 사람. 혼자 하기는 Solo, 한 PC 협동은 P1(T, P1 키)이다.
  // 아트 Interaction_PlayerColors_20261215의 P1·P2 배지(Prompt_PlayerBadge)에 쓸 값이며
  // 아직 화면에는 그리지 않는다. P2는 지금 규칙에서 쓰이지 않는다.
  enum class Actor { Solo, P1, P2 };
  Actor actor = Actor::Solo;
  bool interact = false;
  bool useItem = false;
  Key interactKey = Key::Unknown;
  Key useItemKey = Key::Unknown;
  // v5 4.8: 고정 행동 이름(들기, 문 열기 …). 비어 있으면 "상호작용"이다.
  std::string interactAction;
  std::string useItemAction;
  // UI 기획서 v2 14장의 세 단계다.
  // - interactPreview: 사용 범위 밖, 표시 반경(4 m) 안. 대상 위 작은 흰 점만.
  //   키·글자를 띄우지 않아 "누르면 될 것 같은" 오해를 막는다.
  // - interactActive: 사용 범위 안. 흰 키 + 행동 이름. T가 동작한다.
  // - 둘 다 false: 사용 범위 안이지만 잠김. 키 없이 회색 사유만.
  bool interactPreview = false;
  bool interactActive = true;
  // 대상의 HUD 좌표(1920×1080). 있으면 안내를 대상 오른쪽에 붙이고, 없으면
  // (화면 밖, 숨기 등) 화면 아래 가운데에 띄운다. 흰 점은 이 값이 있을 때만.
  std::optional<Vector2> interactAnchor;
  // B안: 사각 상자 안의 키 + 행동 이름. 기본은 A안(상자 없음, 글자 그림자).
  bool boxStyle = false;
  // 활성이 될 때 잠깐 커졌다 돌아오는 배율(InteractPopTime)이다.
  float interactScale = 1.0f;
  float shakeOffset = 0.0f;
  // 시간이 걸리는 동작(화물 카드 읽기)의 진행도. 키 둘레가 차오른다.
  float holdProgress = 0.0f;
  // UI 기획서 v2 15·17장 Press/Hold B안. hold = 누르고 있어야 하는 대상(숨기):
  // 키 둘레에 원형 테두리 + 작은 글씨 줄(interactSubAction, "누르고 있기").
  // holding = 지금 누르고 있는 중: 점 하나가 테두리를 따라 끝없이 돈다
  // (차오르는 게이지 아님). holdTime은 그 점의 위상(초)이다.
  bool hold = false;
  bool holding = false;
  float holdTime = 0.0f;
  std::string interactSubAction;
  // 게임 진행 중이라 안내를 띄울 수 있는 프레임이면 true다. 누른 모양(Press)은 이때만 그린다.
  bool gameplay = false;
  // 개발자 도구 '옛 HUD 화면': Kenney 키 그림과 옛 글자색으로 그리고 누른 모양은 없다.
  bool legacyLook = false;
  // 지금 게임 시각(초, 일시정지 동안 멈춘다). 누른 모양의 시간을 잰다.
  float time = 0.0f;
  // 누른 모양을 붙잡아 보이는 초(맵 수치 interactPressSeconds). 그 시간 동안 pressGrow만큼
  // 커졌다 돌아온다(interactPressGrow, UI 기획서 v2 15장 "누르면 0.1초 커졌다 돌아오고 바로 실행").
  float pressSeconds = 0.1f;
  float pressGrow = 0.18f;
};

/**
 * 엔진 위젯(WidgetLayer/CanvasPanel/TextBlock)으로 상호작용 안내를 그린다.
 * 대상이 화면에 보이면 대상 옆, 아니면 화면 아래 가운데다. 위젯은 World의 WidgetLayer가 소유하고, 엔진이 그 World를
 * 보여 주는 뷰포트마다 배치·그린다. World가 사라지기 전에 Detach를 호출해야
 * 한다. 메인 스레드에서 사용한다.
 */
class InteractionPromptUi {
public:
  InteractionPromptUi();
  ~InteractionPromptUi();

  InteractionPromptUi(const InteractionPromptUi &) = delete;
  InteractionPromptUi &operator=(const InteractionPromptUi &) = delete;

  /** world의 위젯 층에 안내를 맞춘다. 보일 줄이 없으면 층에서 뺀다. world가
   * nullptr이면 아무것도 하지 않는다. */
  void Update(World *world, const InteractionPromptState &state);

  /** 상호작용 키로 한 행동이 실제로 실행된 순간 부른다(잠김·대기로 무시된 누름은 부르지 않는다).
   * 바로 전 Update에서 그린 안내 한 줄을 pressSeconds 동안 눌린 키캡으로 붙잡아 그린다.
   * 행동이 안내를 곧바로 바꾸거나(문 열기 → 문 닫기, 들기 → 내려놓기) 지워도(통로) 누른 안내가
   * 제자리에 보인다. 잠김·숨기 안내, 옛 모양에는 없다. */
  void Press(float now);
  // 안내를 놓는 화면 캔버스 크기(HudRoot::CanvasSize). interactAnchor 투영에 쓴다.
  Vector2 CanvasSize() const;

  /** 붙인 World의 위젯 층에서 안내를 뺀다. 그 World가 아직 살아 있을 때
   * 호출한다. */
  void Detach();

  /** 안내 문구에 쓰는 키 이름이다. 예: Key::T -> "T". */
  static std::string KeyLabel(Key key);

  /** 안내 한 줄 문구다. 예: (T, "문 열기") -> "[ T ] 문 열기". */
  static std::string LineText(Key key, const std::string &action);

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};

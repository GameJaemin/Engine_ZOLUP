#include "ConveyorView.h"
#include "../../LevelScenario.h"
#include "ConveyorPuzzle.h"
#include "Core/Log.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>
namespace BabyDoll::WidgetLogic {
namespace {
#define CONVEYOR_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Minigame/Conveyor/"
constexpr const char *WidgetPath = CONVEYOR_DIR "WBP_Conveyor.widget.json";
// 배선 그림. 번호는 ConveyorPuzzle의 프리셋 번호와 같다.
constexpr const char *WirePaths[] = {
    CONVEYOR_DIR "Textures/Wires/T_CV_Wiring01.png",
    CONVEYOR_DIR "Textures/Wires/T_CV_Wiring02.png",
    CONVEYOR_DIR "Textures/Wires/T_CV_Wiring03.png",
    CONVEYOR_DIR "Textures/Wires/T_CV_Wiring04.png",
    CONVEYOR_DIR "Textures/Wires/T_CV_Wiring05.png"};
constexpr const char
    *InputIdlePath = CONVEYOR_DIR "Textures/Left/T_CV_L_Blank_Idle.png",
    *InputCorrectPath = CONVEYOR_DIR "Textures/Left/T_CV_L_Blank_Correct.png",
    *InputWrongPath = CONVEYOR_DIR "Textures/Left/T_CV_L_Blank_Wrong.png",
    *LampBluePath = CONVEYOR_DIR "Textures/Right/T_CV_LED_Blue.png",
    *LampPinkPath = CONVEYOR_DIR "Textures/Right/T_CV_LED_Pink.png",
    *OutputBluePath = CONVEYOR_DIR "Textures/Right/T_CV_R_Blue_Blank.png",
    *OutputPinkPath = CONVEYOR_DIR "Textures/Right/T_CV_R_Pink_Blank.png";
// 경고등 왼쪽·가운데·오른쪽의 회전 시트(4×4).
constexpr const char *AlarmAtlasPaths[] = {
    CONVEYOR_DIR "Textures/Alarm/T_CV_Alarm_01_Left_4x4.spriteatlas.json",
    CONVEYOR_DIR "Textures/Alarm/T_CV_Alarm_02_Center_4x4.spriteatlas.json",
    CONVEYOR_DIR "Textures/Alarm/T_CV_Alarm_03_Right_4x4.spriteatlas.json"};
#undef CONVEYOR_DIR
// 원본 WarningLights.json: 16칸을 초당 14칸으로 되풀이한다.
constexpr float AlarmFramesPerSecond = 14;
// 원본 README: 눌린 판(Correct·Wrong)의 글자 중심은 기본보다 약 4px 아래.
constexpr float PressedNumberDrop = 4;
// 틀렸을 때 지금 차례 판이 Wrong 그림으로 보이는 시간(초).
constexpr float WrongFlashSeconds = .45f;

std::string Numbered(const char *prefix, int number, const char *suffix = "") {
  return prefix + std::to_string(number) + suffix;
}

// 위젯 문구의 {key}를 키 이름으로 바꾼다. {key}가 없으면 문구 그대로다.
std::string WithKey(std::string format, const std::string &key) {
  constexpr std::string_view Token = "{key}";
  if (const auto at = format.find(Token); at != std::string::npos)
    format.replace(at, Token.size(), key);
  return format;
}
} // namespace

ConveyorView::ConveyorView() : screen(WidgetPath) {}
ConveyorView::~ConveyorView() = default;

bool ConveyorView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  wires = screen.Find<ImageWidget>("Wires");
  timer = screen.Find<TextBlock>("Timer");
  bool found = wires && timer;
  legendBlue = screen.Find<TextBlock>("LegendP1");
  legendPink = screen.Find<TextBlock>("LegendP2");
  if (legendBlue)
    legendBlueFormat = legendBlue->GetText();
  if (legendPink)
    legendPinkFormat = legendPink->GetText();
  for (int i = 0; i < Rows; ++i) {
    auto &r = rows[i];
    const int n = i + 1;
    r.inputPlate = screen.Find<ImageWidget>(Numbered("Input", n, "_Plate"));
    r.number = screen.Find<TextBlock>(Numbered("Input", n, "_Number"));
    r.lamp = screen.Find<ImageWidget>(Numbered("Lamp", n));
    r.outputPlate = screen.Find<ImageWidget>(Numbered("Output", n, "_Plate"));
    r.key = screen.Find<TextBlock>(Numbered("Output", n, "_Key"));
    r.keyDot = screen.Find<TextBlock>(Numbered("Output", n, "_KeyDot"));
    r.numberSlot = r.number ? dynamic_cast<CanvasPanelSlot *>(r.number->GetSlot()) : nullptr;
    if (r.numberSlot)
      r.numberTop = r.numberSlot->GetOffsets().top;
    found = found && r.inputPlate && r.numberSlot && r.lamp && r.outputPlate &&
            r.key && r.keyDot;
  }
  for (int i = 0; i < Alarms; ++i) {
    alarms[i] = screen.Find<ImageWidget>(Numbered("Alarm", i + 1));
    found = found && alarms[i];
    // 시트를 못 읽으면 위젯에 있는 낱장 그림을 그대로 켠다.
    alarmFlipbooks[i].Load(AlarmAtlasPaths[i], AlarmFramesPerSecond);
  }
  if (!found) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Conveyor widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  for (int i = 0; i < Rows; ++i)
    wireSprites[i] = LoadSprite(WirePaths[i]);
  inputIdle = LoadSprite(InputIdlePath);
  inputCorrect = LoadSprite(InputCorrectPath);
  inputWrong = LoadSprite(InputWrongPath);
  lampBlue = LoadSprite(LampBluePath);
  lampPink = LoadSprite(LampPinkPath);
  outputBlue = LoadSprite(OutputBluePath);
  outputPink = LoadSprite(OutputPinkPath);
  // 빈 스프라이트는 흰 사각형으로 그려지므로, 그림이 하나라도 없으면 옛 화면을
  // 쓴다. 없는 파일 이름은 AssetManager가 남겼다.
  bool loaded = inputIdle && inputCorrect && inputWrong && lampBlue &&
                lampPink && outputBlue && outputPink;
  for (const auto &sprite : wireSprites)
    loaded = loaded && sprite;
  if (!loaded) {
    Log::Write(LogLevel::Error, "BabyDoll", "Conveyor textures could not be loaded");
    bindFailed = true;
    return false;
  }
  bound = true;
  return true;
}

bool ConveyorView::Show(World *world, const ConveyorFrame &f) {
  if (!f.mini || !Bind()) {
    Hide();
    return false;
  }
  screen.Show(world);
  const auto &m = *f.mini;
  clock += f.elapsed;
  // 실수 수가 늘거나 경보가 막 울리면 지금 차례 판을 잠깐 Wrong으로 보인다.
  // 경보가 울리면 규칙이 실수 수를 0으로 되돌리므로 경보도 따로 본다.
  if (m.source != shownSource) {
    shownSource = m.source;
    wrongUntil = -1;
  } else if (m.misses > shownMisses || (f.alarm && !shownAlarm)) {
    wrongUntil = clock + WrongFlashSeconds;
  }
  shownMisses = m.misses;
  shownAlarm = f.alarm;
  const bool wrongFlash = clock < wrongUntil;

  const int count = (std::min)({int(m.permutation.size()), int(m.colors.size()), Rows});
  // 프리셋이 아닌 배선(전선 수가 5가 아닌 판)은 맞는 그림이 없어 배선을 숨긴다.
  // 빈 스프라이트를 넣으면 흰 사각형이 되므로 알파로 끈다.
  const int preset = FindConveyorPreset(m.permutation);
  if (preset >= 0)
    wires->SetSprite(wireSprites[preset]);
  wires->SetAlpha(preset >= 0 ? 1.f : 0.f);

  char text[16];
  std::snprintf(text, sizeof(text), "%04.1f", (std::max)(0.f, f.secondsLeft));
  timer->SetText(text);
  if (legendBlue)
    legendBlue->SetText(WithKey(legendBlueFormat, f.blueKey));
  if (legendPink)
    legendPink->SetText(WithKey(legendPinkFormat, f.pinkKey));

  for (int i = 0; i < Rows; ++i) {
    auto &r = rows[i];
    const bool shown = i < count;
    const float alpha = shown ? 1.f : 0.f;
    // 왼쪽 i번 판: 이미 자른 것은 Correct, 지금 차례에서 틀렸으면 Wrong.
    const bool done = m.running && i < m.index;
    const bool wrong = !done && m.running && i == m.index && wrongFlash;
    r.inputPlate->SetSprite(done ? inputCorrect : wrong ? inputWrong : inputIdle);
    r.inputPlate->SetAlpha(alpha);
    r.number->SetAlpha(alpha);
    auto offsets = r.numberSlot->GetOffsets();
    offsets.top = r.numberTop + (done || wrong ? PressedNumberDrop : 0);
    r.numberSlot->SetOffsets(offsets);
    // 오른쪽 i번 줄: 불 색과 그 색을 누를 사람의 키.
    const bool pink = shown && m.colors[i] != 0;
    r.lamp->SetSprite(pink ? lampPink : lampBlue);
    r.lamp->SetAlpha(alpha);
    r.outputPlate->SetSprite(pink ? outputPink : outputBlue);
    r.outputPlate->SetAlpha(alpha);
    const std::string &key = pink ? f.pinkKey : f.blueKey;
    const bool dot = key == ".";
    if (!dot)
      r.key->SetText(key);
    r.key->SetAlpha(shown && !dot ? 1.f : 0.f);
    r.keyDot->SetAlpha(shown && dot ? 1.f : 0.f);
  }

  // 경고등: 실수 수만큼 왼쪽부터 켠다. 경보 중에는 셋 다. 켜진 등은 돈다.
  const int lit = f.alarm ? Alarms : std::clamp(m.misses, 0, Alarms);
  for (int i = 0; i < Alarms; ++i) {
    const bool on = i < lit;
    if (on)
      if (auto frame = alarmFlipbooks[i].At(clock))
        alarms[i]->SetSprite(frame);
    alarms[i]->SetAlpha(on ? 1.f : 0.f);
  }
  return true;
}

void ConveyorView::Hide() {
  screen.Hide();
  shownSource.clear();
  wrongUntil = -1;
}
} // namespace BabyDoll::WidgetLogic

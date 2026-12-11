#include "TriggerAuthoring.h"

auto TriggerAuthoring::ValidSize(Vector3 v) -> bool {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
         v.x > 0 && v.y > 0 && v.z > 0;
}

auto TriggerAuthoring::Lines(const std::string &text, char separator) -> std::vector<std::string> {
  auto v = LevelDesign::Split(text, separator);
  std::erase_if(v, [](const auto &s) { return s.empty(); });
  return v;
}

auto TriggerAuthoring::EditLines(const std::string &text,
                                          char delimiter) -> std::vector<std::string> {
  auto out = LevelDesign::Split(text, delimiter);
  if (text.empty() || text.back() == delimiter)
    out.emplace_back();
  return out;
}

auto TriggerAuthoring::Join(const std::vector<std::string> &lines, char delimiter) -> std::string {
  std::string out;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i)
      out += delimiter;
    out += lines[i];
  }
  return out;
}

auto TriggerAuthoring::EventName(const std::string &event) -> std::string {
  if(event=="interact")return "상호작용할 때";
  if(event=="pickup")return "아이템을 습득할 때";
  if(event=="hide")return "은신에 들어갈 때";
  if(event=="exit")return "은신에서 나올 때";
  if(event=="open")return "문 열기를 시작할 때";
  if (event == "enter")
    return "영역에 들어올 때";
  if (event == "start")
    return "챕터가 시작될 때";
  if (event == "readClose")
    return "문서/지도를 닫았을 때";
  if (event == "close")
    return "문을 닫았을 때";
  if (event == "signal")
    return "게임 신호를 받았을 때";
  return "사용자 정의 이벤트: " + event;
}

auto TriggerAuthoring::FlagName(const std::string &flag) -> std::string {
  static const std::map<std::string, std::string> names = {
      {"power", "시설 전원 복구"},
      {"card2", "마스터 카드 습득"},
      {"confined", "크리처 감금 완료"},
      {"elevator.power", "승강기 전원 복구"},
      {"belt.up", "벨트 상행 전환"},
      {"monster.active", "크리처 등장"},
      {"chasing", "추격 중"},
      {"glass.breached", "유리 구간 돌파"},
      {"stairs.unlocked", "계단 문 잠금 해제"},
      {"radio.attack", "라디오 공격 연출"},
      {"ending", "엔딩 진행"}};
  auto it = names.find(flag);
  return it == names.end() ? flag : it->second + " (" + flag + ")";
}

PrototypeTriggerVolumeComponent::~PrototypeTriggerVolumeComponent() {
    std::erase(TriggerAuthoring::volumes, this);
    if (TriggerAuthoring::inspected == this)
      TriggerAuthoring::inspected = nullptr;
  }

auto PrototypeTriggerVolumeComponent::Item() -> ContentItem * {
    auto *p = GetGameObject()
                  ? GetGameObject()->GetComponent<PrototypePlacementComponent>()
                  : nullptr;
    return p ? &p->item : nullptr;
  }

auto PrototypeTriggerVolumeComponent::Item() const -> const ContentItem * {
    auto *p = GetGameObject()
                  ? GetGameObject()->GetComponent<PrototypePlacementComponent>()
                  : nullptr;
    if(!p)return nullptr;
    resolvedItem=p->Export();return &resolvedItem;
  }

auto PrototypeTriggerVolumeComponent::Editable() const -> bool {
    return GetGameObject() && !GetGameObject()->GetWorld().HasBegunPlay() &&
           Item();
  }

auto PrototypeTriggerVolumeComponent::Size() const -> Vector3 {
    if (!Item())
      return {};
    auto scale =
        GetGameObject()->GetComponent<TransformComponent>()->GetScale();
    return {2 * Item()->halfExtents.x * std::abs(scale.x),
            2 * Item()->halfExtents.y * std::abs(scale.y),
            2 * Item()->halfExtents.z * std::abs(scale.z)};
  }

auto PrototypeTriggerVolumeComponent::SetSize(Vector3 full) -> bool {
    if (!Editable() || !TriggerAuthoring::ValidSize(full))
      return false;
    Item()->halfExtents = {50, 50, 50};
    GetGameObject()->GetComponent<TransformComponent>()->SetScale(full / 100.f);
    Refresh();
    return true;
  }

auto PrototypeTriggerVolumeComponent::SetPosition(Vector3 p) -> bool {
    if (!Editable())
      return false;
    GetGameObject()->GetComponent<TransformComponent>()->SetPosition(p);
    return true;
  }

auto PrototypeTriggerVolumeComponent::NameFor(const std::string &id) const -> std::string {
    for (const auto &o : GetGameObject()->GetWorld().GetGameObjects())
      if (auto *p = o->GetComponent<PrototypePlacementComponent>();
          p && p->DesignID() == id)
        return o->GetName() + " [" + id + "]";
    static const std::map<std::string, std::string> signals = {
        {"toilets", "여/남 화장실 문 닫기"},
        {"power", "커넥터 연결 완료 신호"},
        {"doll", "소리 인형 사용 신호"},
        {"radio", "라디오 사용 신호"},
        {"lure1", "1층 유인 도구 사용 신호"},
        {"confined", "인형창고 감금 완료 신호"},
        {"generator.done", "발전기 완료 신호"},
        {"belt.done", "벨트 방향 전환 완료 신호"},
        {"belt.alarm", "배선 실패 경보 신호"},
        {"belt.warning", "상행 벨트 경보 신호"},
        {"belt.monster", "크리처 벨트 탑승 신호"},
        {"cargo", "화물승강기 카드 사용 신호"},
        {"arrival", "엔딩 창고 도착 신호"}};
    auto special = signals.find(id);
    return special == signals.end() ? id : special->second + " [" + id + "]";
  }

auto PrototypeTriggerVolumeComponent::Summary() const -> std::string {
    const auto *i = Item();
    if (!i)
      return "PrototypePlacementComponent가 필요합니다.";
    return TriggerAuthoring::EventName(i->triggerEvent) +
           (i->triggerTarget.empty()
                ? ""
                : " / 대상: " + NameFor(i->triggerTarget)) +
           (i->triggerOnce ? " / 1회 실행" : " / 반복 실행");
  }

auto PrototypeTriggerVolumeComponent::InspectSummary() const -> std::string {
    if (ImGui::GetCurrentContext()) {
      TriggerAuthoring::inspected = this;
      TriggerAuthoring::inspectedFrame = ImGui::GetFrameCount();
    }
    return Summary();
  }

auto PrototypeTriggerVolumeComponent::ActionPreview() const -> std::string {
    std::vector<std::string> brief;
    for (auto line : Actions()) {
      auto end = line.find("  [");
      brief.push_back(line.substr(0, end));
    }
    return TriggerAuthoring::Join(brief, ';');
  }

auto PrototypeTriggerVolumeComponent::RegionNote() const -> std::string {
    return Item() && Item()->triggerEvent == "enter"
               ? "이 상자의 중심/크기가 실제 진입 판정입니다. 전체 크기 또는 "
                 "Transform 배율로 크기를 편집합니다."
               : "이벤트형 트리거: 위치와 크기는 발동 범위로 사용하지 "
                 "않습니다.";
  }

auto PrototypeTriggerVolumeComponent::Conditions() const -> std::vector<std::string> {
    std::vector<std::string> out;
    if (!Item())
      return out;
    for (auto token : TriggerAuthoring::Lines(Item()->triggerCondition, ',')) {
      bool no = token[0] == '!';
      if (no)
        token.erase(0, 1);
      std::string text;
      if (token.starts_with("monsterInside:"))
        text = "크리처가 " + NameFor(token.substr(14)) + " 안에 있음";
      else if (token.starts_with("playerInside:"))
        text = "플레이어가 " + NameFor(token.substr(13)) + " 안에 있음";
      else if (token.starts_with("shutterClosed:"))
        text = NameFor(token.substr(14)) + " 셔터가 닫힘";
      else
        text = TriggerAuthoring::FlagName(token);
      out.push_back((no ? "아님: " : "필요: ") + text);
    }
    if (out.empty())
      out.push_back("추가 조건 없음 (위 발동 이벤트는 충족해야 함)");
    return out;
  }

auto PrototypeTriggerVolumeComponent::Actions() const -> std::vector<std::string> {
    static const std::map<std::string, std::string> names = {
        {"stage", "진행 단계 변경"},
        {"flag", "상태 값 설정"},
        {"shot", "카메라 연출"},
        {"checkpoint", "체크포인트 저장"},
        {"spawn", "크리처 등장"},
        {"move", "크리처 이동"},
        {"attack", "대상 공격"},
        {"break", "오브젝트 파괴"},
        {"objective", "목표 안내 변경"},
        {"say", "자막 표시"},
        {"radiosay", "라디오 자막 (라디오 위 타이핑)"},
        {"lightsout", "주변 전등 파괴 (다시 켜지지 않음)"},
        {"darken", "맵 전체 소등"},
        {"noise", "소음 발생"},
        {"heart", "심박 상태 변경"},
        {"roar", "포효"},
        {"patrol", "순찰 경로 변경"},
        {"smashloop", "그 자리에서 계속 내려치기 (0이면 멈춤)"},
        {"chapter", "층/챕터 전환"},
        {"level", "다른 맵으로 이동 (레벨 전환)"},
        {"clear", "게임 클리어"},
        {"wait", "대기"}};
    std::vector<std::string> out;
    if (!Item())
      return out;
    int index = 0;
    for (const auto &line :
         TriggerAuthoring::Lines(Item()->triggerActions, '\n')) {
      auto parts = LevelDesign::Split(line);
      auto it = names.find(parts[0]);
      std::string description =
          it == names.end() ? "사용자 정의 동작" : it->second;
      if (parts.size() > 1) {
        if (parts[0] == "flag")
          description +=
              ": " + TriggerAuthoring::FlagName(parts[1]) +
              (parts.size() > 2 && parts[2] == "0" ? " 끄기" : " 켜기");
        else if (parts[0] == "shot" || parts[0] == "spawn" ||
                 parts[0] == "move" || parts[0] == "attack" ||
                 parts[0] == "break")
          description += " → " + NameFor(parts[1]);
        else if (parts[0] == "patrol") {
          for (auto id : TriggerAuthoring::Lines(parts[1], ','))
            description += " → " + NameFor(id);
        } else
          description += ": " + parts[1];
        if (parts[0] == "shot" && parts.size() > 2)
          description += " / " + parts[2] + "초";
      }
      out.push_back(std::to_string(++index) + ". " + description + "  [" +
                    line + "]");
    }
    if (out.empty())
      out.push_back("실행 동작 없음 (이벤트 연결/추가 편집 여부 확인)");
    return out;
  }

auto PrototypeTriggerVolumeComponent::Refresh() -> void {
    auto *i = Item();
    if (!i || !TriggerAuthoring::ValidSize(i->halfExtents) ||
        i->role != "trigger" || HasBegunPlay() ||
        GetGameObject()->GetWorld().HasBegunPlay() || !previewEnabled ||
        !TriggerAuthoring::show ||
        (!TriggerAuthoring::showEvents && i->triggerEvent != "enter")) {
      SetStaticMesh(nullptr);
      return;
    }
    float y = GetGameObject()
                  ->GetComponent<TransformComponent>()
                  ->GetWorldPosition()
                  .y;
    if ((TriggerAuthoring::floorFilter == 1 && y < -100) ||
        (TriggerAuthoring::floorFilter == 2 && y >= -100)) {
      SetStaticMesh(nullptr);
      return;
    }
    const char *style = !i->enabled                  ? "Disabled"
                        : i->triggerEvent == "enter" ? "Area"
                                                     : "Event";
    SetStaticMesh(AssetManager::Get().LoadStaticMesh(
        "Game/Content/BabyDoll/TriggerAuthoring/Frame.gltf|#0"));
    (void)SetMaterial(0, AssetManager::Get().LoadMaterial(
        std::string("Game/Content/BabyDoll/TriggerAuthoring/") + style +
        ".material.json"));
  }

auto TriggerAuthoring::DrawPanel() -> void {
  if (PrototypeMap::active)
    return;
  bool found = false;
  for (auto *c : volumes)
    if (c->Editable()) {
      found = true;
      break;
    }
  if (!found)
    return;
  if (ImGui::IsKeyPressed(ImGuiKey_F7, false))
    panelOpen = !panelOpen;
  if (!panelOpen)
    return;
  ImGui::SetNextWindowSize({440, 540}, ImGuiCond_FirstUseEver);
  if (ImGui::Begin("BabyDoll 트리거 표시 (F7)", &panelOpen)) {
    ImGui::Checkbox("트리거 프레임 표시", &show);
    ImGui::SameLine();
    ImGui::Checkbox("이벤트형도 표시", &showEvents);
    ImGui::Combo("층 필터", &floorFilter, "모든 층\0지상 1층\0지하 1층\0");
    ImGui::TextWrapped("초록: 진입 영역 / 주황: 이벤트형 / 회색: 비활성");
      ImGui::TextWrapped("파랑: 상호작용 박스 (Inspector에서 중심·반크기 편집, 모두 0이면 자동)");
    ImGui::TextWrapped("프레임을 클릭하거나 Hierarchy에서 TRG를 선택하세요. "
                       "F로 확대하고 Transform으로 이동하세요.");
    ImGui::TextWrapped("Inspector의 전체 크기(cm)는 실제 판정 크기입니다. "
                       "Ctrl+Z/Y 되돌리기, Ctrl+S 저장.");
    if (inspected && inspectedFrame == ImGui::GetFrameCount() &&
        inspected->Editable()) {
      ImGui::Separator();
      ImGui::TextWrapped("선택: %s", inspected->Item()->designID.c_str());
      ImGui::TextWrapped("%s", inspected->Summary().c_str());
      ImGui::TextWrapped("%s", inspected->RegionNote().c_str());
      ImGui::SeparatorText("발동 조건 · 모두 충족");
      for (const auto &line : inspected->Conditions())
        ImGui::TextWrapped("%s", line.c_str());
      ImGui::SeparatorText("실행 동작 · 위에서 순서대로");
      for (const auto &line : inspected->Actions())
        ImGui::TextWrapped("%s", line.c_str());
    } else {
      ImGui::Separator();
      ImGui::TextWrapped(
          "트리거를 선택하면 이곳에 조건과 동작의 전체 설명이 표시됩니다.");
    }
  }
  ImGui::End();
  RefreshAll();
}

auto TriggerAuthoring::Register(TypeRegistry<Component> &r) -> bool {
  using C = PrototypeTriggerVolumeComponent;
  if (!r.Register<C, StaticMeshComponent>(
          "PrototypeTriggerVolumeComponent",
          {.isInternal = true,
           .description =
               "게임 소유 편집 전용 트리거 프레임과 조건/동작 안내"}))
    return false;
  bool ok = r.AddField<C>(
      "previewEnabled", [](const C &c) { return c.previewEnabled; },
      [](C &c, bool v) {
        c.previewEnabled = v;
        c.Refresh();
      },
      {.displayName = "이 트리거 프레임 표시"});
  const auto read = FieldVisibility::ReadOnly;
  ok = r.AddField<C>(
           "triggerIdentity",
           [](const C &c) {
             return c.Item() ? c.Item()->designID : std::string{};
           },
           [](C &, std::string) {},
           {.displayName = "트리거 ID", .visibility = read}, true) &&
       ok;
  ok = r.AddField<C>(
           "regionNote", &C::RegionNote, [](C &, std::string) {},
           {.displayName = "영역 판정 안내", .visibility = read}, true) &&
       ok;
  ok = r.AddField<C>("centerCm", &C::Position, &C::SetPosition,
                     {.displayName = "중심 위치 (로컬 cm)", .dragSpeed = 1},
                     true) &&
       ok;
  ok = r.AddField<C>("fullSizeCm", &C::Size, &C::SetSize,
                     {.displayName = "전체 크기 (부모 기준 cm)",
                      .dragSpeed = 1,
                      .minValue = .1f,
                      .maxValue = 20000},
                     true) &&
       ok;
  ok = r.AddField<C>(
           "eventSummary", &C::InspectSummary, [](C &, std::string) {},
           {.displayName = "발동 시점 / 대상 / 횟수", .visibility = read},
           true) &&
       ok;
  ok = r.AddField<C>(
           "triggerEnabled",
           [](const C &c) { return c.Item() && c.Item()->enabled; },
           [](C &c, bool v) {
             if (!c.Editable())
               return false;
             c.Item()->enabled = v;
             c.Refresh();
             return true;
           },
           {.displayName = "트리거 활성화"}, true) &&
       ok;
  ok = r.AddField<C>(
           "onceOnly",
           [](const C &c) { return c.Item() && c.Item()->triggerOnce; },
           [](C &c, bool v) {
             if (!c.Editable())
               return false;
             c.Item()->triggerOnce = v;
             return true;
           },
           {.displayName = "한 번만 실행"}, true) &&
       ok;
  ok = r.AddField<C>(
           "conditionSummary", &C::ConditionPreview, [](C &, std::string) {},
           {.displayName = "모든 발동 조건 (AND)", .visibility = read}, true) &&
       ok;
  ok = r.AddField<C>(
           "actionSummary", &C::ActionPreview, [](C &, std::string) {},
           {.displayName = "실행 순서와 원문", .visibility = read}, true) &&
       ok;
  ok = r.AddField<C>(
           "eventCode",
           [](const C &c) {
             return c.Item() ? c.Item()->triggerEvent : std::string{};
           },
           [](C &c, std::string v) {
             if (!c.Editable() || v.empty())
               return false;
             c.Item()->triggerEvent = v;
             c.Refresh();
             return true;
           },
           {.displayName = "발동 이벤트 코드"}, true) &&
       ok;
  ok = r.AddField<C>(
           "targetCode",
           [](const C &c) {
             return c.Item() ? c.Item()->triggerTarget : std::string{};
           },
           [](C &c, std::string v) {
             if (!c.Editable())
               return false;
             c.Item()->triggerTarget = v;
             return true;
           },
           {.displayName = "대상/연결 ID"}, true) &&
       ok;
  ok = r.AddField<C>(
           "conditionLines",
           [](const C &c) {
             return c.Item() ? EditLines(c.Item()->triggerCondition, ',')
                             : std::vector<std::string>{};
           },
           [](C &c, std::vector<std::string> v) {
             if (!c.Editable())
               return false;
             c.Item()->triggerCondition = Join(v, ',');
             return true;
           },
           {.displayName = "조건 코드 편집 (한 줄에 하나)", .canResize = true},
           true) &&
       ok;
  ok = r.AddField<C>(
           "actionLines",
           [](const C &c) {
             return c.Item() ? EditLines(c.Item()->triggerActions, '\n')
                             : std::vector<std::string>{};
           },
           [](C &c, std::vector<std::string> v) {
             if (!c.Editable())
               return false;
             return c.GetGameObject()->GetComponent<PrototypePlacementComponent>()->SetActions(Join(v,'\n'));
           },
           {.displayName = "실행 코드 편집 (위에서 순서대로)",
            .canResize = true},
           true) &&
       ok;
  return ok;
}

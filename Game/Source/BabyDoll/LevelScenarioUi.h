// Temporary ImGui view. Simulation consumes queued intents; replace this view
// when engine UI arrives.
void BabyDollApplication::DrawScenario() {
  auto &s = *levelScenario;
  // LV01_01: HUD appears at seven seconds; input unlocks at nine.
  if (s.chapter == 1 && s.stage == 1 && s.cut > 2)
    return;
  const bool single = soloControls && !OnlineActive();
  const char *useKey = single ? "Right click" : "T";
  auto *vp = HudViewport();
  const auto corner = vp->WorkPos;
  ImGui::SetNextWindowPos({corner.x + 12, corner.y + 12}, ImGuiCond_Always);
  ImGui::SetNextWindowSize({std::min(600.f, vp->WorkSize.x - 24), 0},
                           ImGuiCond_Always);
  ImGui::Begin("BabyDoll level", nullptr,
               ImGuiWindowFlags_NoDecoration |
                   ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings);
  ImGui::Text("%s | LV%02d_%02d", s.chapter == 1 ? "1F Exhibition" : "B1F",
              s.chapter, s.stage);
  ImGui::TextWrapped("%s", s.objective.c_str());
  ImGui::TextWrapped("%s", s.subtitle.c_str());
  ImGui::Text("Heart %.0f BPM | Walk: alternate %s | %s interact | Mouse: turn",
              heart->GetBPM(),
              soloControls && !OnlineActive() ? "S / D" : "S / .",
              soloControls && !OnlineActive() ? "Right click" : "T");
  ImGui::TextUnformatted(
      "Tap the two feet in turn. WASD / holding a key does not walk.");
  ImGui::Text("Next foot: %s | Card: %s | Held: %s",
              player->GetLastFoot() == 0
                  ? (soloControls && !OnlineActive() ? "D" : ". (period)")
                  : "S",
              s.Flag("card2")   ? "MASTER"
              : s.Flag("card1") ? "STAFF"
                                : "none",
              inventory->Get(1) ? "item" : "empty");
  if (s.assist)
    ImGui::TextColored(
        {1, .9f, .2f, 1},
        "Chick assistance active after 5 deaths in this section");
  if (s.alarmCount)
    ImGui::TextColored({1, .25f, .2f, 1}, "Belt warning lights: %d / 5",
                       s.alarmCount);
  if (!s.knockID.empty())
    ImGui::Text("Door knocks: %d / %d", s.knockCount,
                int(s.Tune("knockCount", 10)));
  if (s.cut > 0)
    ImGui::TextColored({1, .8f, .2f, 1}, "Cutscene | %.1f s", s.cut);
  if (s.cut <= 0 && s.moving && s.moveID == "radio.target")
    ImGui::TextUnformatted("Cutscene: Stitch is approaching the radio...");
  if (player->GetMode() == PlayerMode::Caught)
    ImGui::TextColored({1, .2f, .2f, 1},
                       "Caught - restoring the last safe checkpoint");
  if (progress.stage == EscapeStage::Cleared)
    ImGui::TextColored({1, .7f, .7f, 1},
                       "The warehouse lights reveal countless creatures. END");
  if (s.readID.empty() && s.cut <= 0) {
    auto target = SelectInteraction();
    if (target.kind == InteractionKind::Authored && target.index >= 0) {
      const auto &i = contentScene->gameplay[target.index].item;
      const auto &b = contentScene->gameplay[target.index];
      ImGui::Text("[%s] %s%s", useKey,
                  b.door ? (b.door->state.targetOpen ? "Close: " : "Open: ")
                         : "",
                  i.name.c_str());
    } else if (target.kind == InteractionKind::Traversal)
      ImGui::Text("%s: enter cabinet / player-only passage", useKey);
    else if (target.kind == InteractionKind::Table)
      ImGui::Text("Hold %s: hide | release: leave toward view", useKey);
    else if (inventory->Get(1))
      ImGui::Text("%s: place / activate held item", useKey);
  }
  ImGui::End();
  if (s.chapter == 1 && !s.fired.contains("TRG01_02") && s.readID.empty()) {
    ImGui::SetNextWindowPos(
        {corner.x + vp->WorkSize.x * .5f, corner.y + vp->WorkSize.y - 16},
        ImGuiCond_Always, {.5f, 1});
    ImGui::SetNextWindowSize({std::min(570.f, vp->WorkSize.x - 24), 0},
                             ImGuiCond_Always);
    ImGui::Begin(
        "Starting movement guide", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
            ImGuiWindowFlags_NoFocusOnAppearing);
    if (s.cut > 0)
      ImGui::Text("Intro: %.1f s left. Walking starts after this shot.", s.cut);
    else {
      ImGui::TextColored({1, .9f, .5f, 1},
                         "Walk: tap S, then %s, then S, repeatedly.",
                         soloControls && !OnlineActive() ? "D" : ".");
      ImGui::TextWrapped(
          "Exit storage through the OPEN CURTAIN on the right-hand wall, near "
          "the back corner. It is already open; no interact key is needed.");
      if (auto *exit = s.Find("L1:ul10we2moal6m")) {
        const auto d = exit->transform.position + Vector3{75, 0, 0} -
                       player->GetPosition();
        const float bearing = std::remainder(
            std::atan2(d.x, d.z) * 57.2957795f - orbit->GetYaw(), 360.f);
        ImGui::Text("Curtain: %.0f cm | %s %.0f degrees", std::hypot(d.x, d.z),
                    std::abs(bearing) < 12 ? "Ahead; adjust"
                    : bearing > 0          ? "Turn mouse right"
                                           : "Turn mouse left",
                    std::abs(bearing));
      }
    }
    ImGui::End();
  }
  if (s.readID.empty()) {
    auto center = vp->GetCenter();
    ImGui::GetForegroundDrawList()->AddCircleFilled(center, 3, IM_COL32_WHITE);
    return;
  }
  auto *item = s.Find(s.readID);
  if (!item)
    return;
  auto &M = s.mini;
  ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5f, .5f});
  ImGui::SetNextWindowSize({std::min(680.f, vp->WorkSize.x - 24),
                            std::min(530.f, vp->WorkSize.y - 24)},
                           ImGuiCond_Always);
  ImGui::Begin("BabyDoll interaction", nullptr,
               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
  ImGui::TextUnformatted(item->name.c_str());
  const auto map = [&](bool security) {
    const ImVec2 origin = ImGui::GetCursorScreenPos(),
                 size = {std::max(100.f, ImGui::GetContentRegionAvail().x),
                         300};
    ImGui::InvisibleButton("floor plan", size);
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y},
                        IM_COL32(18, 35, 34, 255));
    const int floor =
        security ? config.FloorAt(s.Find("b1.landing")->transform.position.y)
                 : config.FloorAt(player->GetPosition().y);
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (auto &[id, i] : s.authored)
      if (i->role == "room" &&
          config.FloorAt(i->transform.position.y) == floor) {
        minX = std::min(minX, i->transform.position.x - i->halfExtents.x);
        maxX = std::max(maxX, i->transform.position.x + i->halfExtents.x);
        minZ = std::min(minZ, i->transform.position.z - i->halfExtents.z);
        maxZ = std::max(maxZ, i->transform.position.z + i->halfExtents.z);
      }
    if (minX >= maxX)
      return;
    auto P = [&](Vector3 p) {
      return ImVec2(
          origin.x + 10 + (p.x - minX) / (maxX - minX) * (size.x - 20),
          origin.y + 10 + (maxZ - p.z) / (maxZ - minZ) * (size.y - 20));
    };
    for (auto &[id, i] : s.authored)
      if (i->role == "room" &&
          config.FloorAt(i->transform.position.y) == floor) {
        auto a = P(i->transform.position +
                   Vector3{-i->halfExtents.x, 0, i->halfExtents.z}),
             b = P(i->transform.position +
                   Vector3{i->halfExtents.x, 0, -i->halfExtents.z});
        draw->AddRect(a, b, IM_COL32(80, 170, 120, 255));
        draw->AddText(a, IM_COL32(180, 220, 190, 255), i->name.c_str());
      }
    for (auto &[id, sh] : s.shutters) {
      auto *i = s.Find(id);
      if (!i)
        continue;
      auto p = P(i->transform.position);
      draw->AddCircleFilled(p, 9,
                            sh.broken   ? IM_COL32(100, 100, 100, 255)
                            : sh.closed ? IM_COL32(240, 70, 70, 255)
                                        : IM_COL32(80, 220, 120, 255));
      if (security && ImGui::IsItemHovered() &&
          std::hypot(ImGui::GetIO().MousePos.x - p.x,
                     ImGui::GetIO().MousePos.y - p.y) < 16) {
        ImGui::SetTooltip("%s", i->name.c_str());
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
            ImGui::IsKeyPressed(ImGuiKey_T))
          s.intents.push_back("shutter|" + id);
      }
    }
    if (!security && M.mode == "pamphlet")
      for (auto id : {"toilet.f", "toilet.m"})
        if (auto *door = s.Find(id)) {
          auto p = P(door->transform.position);
          draw->AddCircle(p, 16, IM_COL32(255, 60, 60, 255), 24, 2);
          draw->AddText({p.x + 12, p.y - 20}, IM_COL32(255, 60, 60, 255), "*");
        }
    draw->AddCircleFilled(P(player->GetPosition()), 5,
                          IM_COL32(80, 150, 255, 255));
  };
  if (M.mode == "pamphlet" || M.mode == "sign") {
    ImGui::TextWrapped("%s", item->triggerActions.c_str());
    if (M.mode == "pamphlet") {
      map(false);
      ImGui::TextColored({1, .3f, .3f, 1},
                         "Toilets: circled and starred. RUN AWAY!");
    }
  } else if (M.mode == "map" || M.mode == "secpanel") {
    map(M.mode == "secpanel");
    if (M.mode == "secpanel")
      ImGui::TextUnformatted("Point at a door and click / T to toggle its fire "
                             "shutter. Red: closed.");
  } else if (M.mode == "generator") {
    ImGui::Text("A: time %s on green | B: track the ball | %d / 5", useKey,
                M.successes);
    ImGui::ProgressBar(M.successes / 5.f, {-1, 22});
    ImVec2 p = ImGui::GetCursorScreenPos(), size = {300, 170};
    ImGui::InvisibleButton("tracking", size);
    auto *d = ImGui::GetWindowDrawList();
    d->AddRect(p, {p.x + size.x, p.y + size.y}, IM_COL32(140, 180, 210, 255));
    d->AddCircleFilled({p.x + M.ballX * size.x, p.y + M.ballY * size.y}, 15,
                       IM_COL32(70, 160, 250, 255));
    auto mouse = ImGui::GetIO().MousePos;
    if (!OnlineActive() || OnlineGuest())
      s.cursor = {std::clamp((mouse.x - p.x) / size.x, 0.f, 1.f),
                  std::clamp((mouse.y - p.y) / size.y, 0.f, 1.f)};
    ImGui::Text("Tracking: %.0f%%", M.track * 100);
    p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    float w = .08f + .14f * M.track;
    float marker = M.marker > 1 ? 2 - M.marker : M.marker;
    ImGui::Dummy({width, 28});
    d->AddRectFilled(p, {p.x + width, p.y + 22}, IM_COL32(30, 40, 55, 255));
    d->AddRectFilled({p.x + (M.target - w / 2) * width, p.y},
                     {p.x + (M.target + w / 2) * width, p.y + 22},
                     IM_COL32(40, 180, 80, 255));
    d->AddLine({p.x + marker * width, p.y - 3},
               {p.x + marker * width, p.y + 25}, IM_COL32_WHITE, 3);
    if (ImGui::Button("A: timing input"))
      s.intents.push_back("press");
    ImGui::TextColored({1, .3f, .2f, 1}, "The generator alarm is live. Stitch "
                                         "can break shutters. Esc interrupts.");
  } else if (M.mode == "convpanel") {
    ImGui::Text("10 seconds | Mistakes %d / 3 | Slot %d / 5", M.misses,
                std::min(M.index + 1, 5));
    if (!M.running)
      ImGui::Text("S or %s to start. Signals and wiring are hidden until then.",
                  single ? "D" : ".");
    else {
      ImGui::Text("Remaining %.1f", M.time);
      auto p = ImGui::GetCursorScreenPos();
      auto *d = ImGui::GetWindowDrawList();
      float width = ImGui::GetContentRegionAvail().x;
      ImGui::InvisibleButton("wiring", {width, 240});
      auto mouse = ImGui::GetIO().MousePos;
      for (int k = 0; k < 5; ++k) {
        ImVec2 a = {p.x + 25, p.y + 25 + M.permutation[k] * 43.f},
               b = {p.x + width - 25, p.y + 25 + k * 43.f};
        auto color = M.colors[M.permutation[k]] ? IM_COL32(245, 100, 165, 255)
                                                : IM_COL32(70, 150, 250, 255);
        d->AddCircleFilled(a, 9, color);
        d->AddCircle(b, 11, k < M.index ? color : IM_COL32_WHITE, 0, 2);
        d->AddText({b.x - 6, b.y - 7}, IM_COL32_WHITE,
                   std::to_string(k + 1).c_str());
        bool hover = mouse.x > a.x && mouse.x < b.x &&
                     std::abs(mouse.y - (a.y + (b.y - a.y) * (mouse.x - a.x) /
                                                   (b.x - a.x))) < 12;
        d->AddBezierCubic(
            a, {p.x + width * .33f, a.y}, {p.x + width * .66f, b.y}, b,
            hover ? color : IM_COL32(120, 125, 135, 255), hover ? 4.f : 1.f);
      }
    }
    if (ImGui::Button("S: blue (A)"))
      s.intents.push_back("color|B");
    ImGui::SameLine();
    if (ImGui::Button(single ? "D: pink (B)" : ".: pink (B)"))
      s.intents.push_back("color|P");
  }
  if (ImGui::Button("Close / Esc"))
    s.intents.push_back("close");
  ImGui::End();
}

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "BabyDollApplication.h"
#include "GameRig.h"
#include "ObjectSoundAuthoring.h"
#include "ScenarioPerformance.h"
#include "BabyDollV4.h"
#include "BabyDollOnline.h"
#include "ContentSceneState.h"
#include "ScenarioOverlapTriggers.h"
#include "CheckpointWriter.h"

#include "HeartComponent.h"
#include "HearingComponent.h"
#include "OrbitCameraComponent.h"
#include "ThirdPersonCameraAuthoring.h"
#include "PlayerMoveComponent.h"
#include "PoseAnimatorComponent.h"
#include "StitchBrainComponent.h"
#include "RearCameraComponent.h"
#include "ProximityLightComponent.h"
#include "CaughtCameraComponent.h"
#include "VoxelDollComponent.h"
#include "TraversalComponent.h"
#include "HandInventoryComponent.h"
#include "ObjectSoundComponent.h"
#include "StitchVisualComponent.h"

#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/BoxColliderComponent.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/SkinComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Mesh/StaticMesh.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Renderer/Material.h"
#include "Renderer/RenderScene.h"
#include "Texture/Texture2D.h"
#include "World.h"

#include <imgui.h>
#include <rapidjson/document.h>

#include <cstdio>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <limits>

#include "LevelScenarioGuide.h"

namespace {
// Inventory image for a held item. The path is a repository-relative png set in
// the item's Inspector; a path that failed once is not retried every frame.
Hakko::DataHub::TexID InventoryIconTexture(const std::string &path,
                                           std::set<std::string> &missing) {
  if (path.empty() || missing.contains(path))
    return {};
  if (path.find("..") != std::string::npos ||
      path.find_first_of("\\:") != std::string::npos) {
    missing.insert(path);
    return {};
  }
  const std::wstring name = L"BabyDoll.Inventory." + std::wstring(path.begin(), path.end());
  const auto id = ScenarioPresentation::LoadLabels(name.c_str(), path.c_str());
  if (!id) {
    missing.insert(path);
    Log::Write(LogLevel::Warning, "BabyDoll", "Inventory image could not be loaded: " + path);
  }
  return id;
}
} // namespace
// v5 4.8 / 8.6: radio speech is typed above the radio (or the radio in hand),
// RadioTypeSpeed characters per second, at most RadioTextMaxLines lines (the
// oldest lines scroll away). Screen-space text always faces the player. When
// the radio is off screen the line falls back to the bottom subtitle spot.
void BabyDollApplication::DrawRadioSubtitle(ImDrawList *draw, ImVec2 corner,
                                            ImVec2 size) {
  auto &s = *levelScenario;
  if (s.radioSay.empty() || !s.readID.empty() ||
      s.Flag("broken:" + s.radioSayID))
    return;
  const float speed = (std::max)(s.Tune("radioTypeSpeed", 15), 1.f);
  const int maxLines = (std::max)(int(s.Tune("radioTextMaxLines", 3)), 1);
  const float elapsed = s.time - s.radioSaySince;
  // UTF-8 code points typed so far.
  const auto &text = s.radioSay;
  std::size_t total = 0, end = 0;
  for (std::size_t i = 0; i < text.size(); ++i)
    total += (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80;
  const std::size_t typed = (std::min)(total, std::size_t(elapsed * speed));
  if (elapsed < 0 || elapsed > total / speed + 4.f)
    return;
  for (std::size_t n = 0; end < text.size(); ++end)
    if ((static_cast<unsigned char>(text[end]) & 0xC0) != 0x80 && n++ == typed)
      break;
  ImFont *korean = ImGui::GetFont();
  if (!korean->IsGlyphInFont(0xD55C))
    for (ImFont *f : ImGui::GetIO().Fonts->Fonts)
      if (f->IsGlyphInFont(0xD55C)) {
        korean = f;
        break;
      }
  const float fontSize = 22, wrap = 380;
  // Wrap the typed part into lines; keep the newest maxLines.
  std::vector<std::pair<const char *, const char *>> lines;
  const char *cursor = text.c_str(), *stop = text.c_str() + end;
  while (cursor < stop) {
    const char *next =
        korean->CalcWordWrapPosition(fontSize, cursor, stop, wrap);
    if (next <= cursor)
      next = cursor + 1;
    lines.push_back({cursor, next});
    cursor = next;
    while (cursor < stop && *cursor == ' ')
      ++cursor;
  }
  if (lines.empty())
    return;
  if (int(lines.size()) > maxLines)
    lines.erase(lines.begin(), lines.end() - maxLines);
  Vector3 source{};
  bool found = false;
  if (auto *b = ScenarioBinding(s.radioSayID); b && b->acquired) {
    source = player->GetPosition() + Vector3{0, 150, 0};
    found = true;
  } else if (const auto *item = s.Find(s.radioSayID)) {
    source = item->transform.position + Vector3{0, 60, 0};
    found = true;
  }
  ImVec2 anchor{corner.x + size.x * .5f, corner.y + size.y - 330};
  CameraViewInfo view;
  Matrix4x4 projection;
  if (found && camera->GetCameraViewInfo(view) &&
      view.CalculateProjectionMatrix(size.x / size.y, projection)) {
    const auto m = view.CalculateViewMatrix() * projection;
    const float w = source.x * m.m[0][3] + source.y * m.m[1][3] +
                    source.z * m.m[2][3] + m.m[3][3];
    if (w > .01f) {
      const float x = (source.x * m.m[0][0] + source.y * m.m[1][0] +
                       source.z * m.m[2][0] + m.m[3][0]) / w,
                  y = (source.x * m.m[0][1] + source.y * m.m[1][1] +
                       source.z * m.m[2][1] + m.m[3][1]) / w;
      if (std::abs(x) < .95f && std::abs(y) < .95f)
        anchor = {corner.x + (x + 1) * size.x * .5f,
                  corner.y + (1 - y) * size.y * .5f};
    }
  }
  const float lineHeight = fontSize + 4;
  float width = 0;
  for (auto [from, to] : lines)
    width = (std::max)(width, korean->CalcTextSizeA(fontSize, FLT_MAX, 0, from, to).x);
  const float height = lineHeight * lines.size();
  const ImVec2 lo{anchor.x - width * .5f - 14, anchor.y - height - 16};
  draw->AddRectFilled(lo, {anchor.x + width * .5f + 14, anchor.y - 4},
                      IM_COL32(6, 12, 16, 190), 8);
  for (std::size_t n = 0; n < lines.size(); ++n) {
    const ImVec2 p{anchor.x - width * .5f, lo.y + 6 + n * lineHeight};
    draw->AddText(korean, fontSize, {p.x + 1.f, p.y + 1.f}, IM_COL32(0, 0, 0, 220),
                  lines[n].first, lines[n].second);
    draw->AddText(korean, fontSize, p, IM_COL32(214, 240, 236, 255),
                  lines[n].first, lines[n].second);
  }
}
// Temporary ImGui view. Simulation consumes queued intents; replace this view
// when engine UI arrives.
void BabyDollApplication::DrawScenario() {
  ScenarioPerformance::Scope profile("HUD");
  auto &s = *levelScenario;
  const bool single = soloControls && !OnlineActive();
  const char *useKey = single ? "RMB" : "T";
  bool assistedTarget = false;
  auto *vp = HudViewport();
  const auto corner = vp->WorkPos;
  const ImVec2 size = vp->WorkSize;
  auto *draw = ImGui::GetForegroundDrawList();
  draw->PushClipRect(corner, {corner.x + size.x, corner.y + size.y}, true);
  const auto gold = IM_COL32(247, 202, 94, 255),
             teal = IM_COL32(103, 213, 207, 255),
             bg = IM_COL32(15, 32, 39, 230);
  auto goal = CurrentScenarioGoal();
  const auto *destination = s.Find(goal.id);
  // A compact objective card: localized image captions + the same icon as the
  // nearby world marker, rather than a console of internal flags and prose.
  const float cardW = (std::min)(s.chapter == 2 ? 500.f : 400.f, size.x - 28.f);
  draw->AddRectFilled(
      {corner.x + 14, corner.y + 14},
      {corner.x + 14 + cardW, corner.y + (s.chapter == 2 ? 138.f : 102.f)}, bg,
      12);
  ScenarioPresentation::Icon(
      draw, {corner.x + 47, corner.y + (s.chapter == 2 ? 83.f : 54.f)},
      goal.icon, 22, gold);
  if (genericContentMode||s.Flag("ui.customObjective"))
    draw->AddText(ImGui::GetFont(),20,{corner.x+78,corner.y+25},IM_COL32_WHITE,s.objective.c_str(),nullptr,cardW-88);
  else if (s.chapter == 1)
    ScenarioPresentation::Caption(
        draw, goal.caption, {corner.x + 78, corner.y + 25}, {cardW - 80, 60});
  else {
    ScenarioGuide::Band(draw, ScenarioGuide::Objective(s),
                        {corner.x + 30, corner.y + 24}, cardW - 32, true);
    int next = ScenarioGuide::NextAction(s, goal, player->GetPosition());
    if (next < 0)
      next = ScenarioGuide::Hint(goal);
    ScenarioGuide::Band(draw, next, {corner.x + 78, corner.y + 62}, cardW - 84,
                        true);
    if (scenarioHints)
      ScenarioGuide::Band(draw, next, {corner.x + 30, corner.y + 101},
                          cardW - 32, false);
  }
  if(s.chapter==2&&s.stage<19&&s.cut<=0&&s.readID.empty()) {
    auto it=s.shutters.find("doll.shutter");
    if(it!=s.shutters.end()&&s.Flag("confined")&&(it->second.broken||!it->second.closed||s.alarmTime>0)) {
      ImVec2 p{corner.x+14,corner.y+232}; // below the LV02 stage panel
      draw->AddRectFilled(p,{p.x+cardW,p.y+35},IM_COL32(95,35,29,240),6);
      ScenarioGuide::Band(draw,it->second.broken||!it->second.closed?PlayGuideText::TrapReleased:PlayGuideText::TrapBashing,{p.x+8,p.y+4},cardW-16,true,.65f);
    }
  }
  // World-space target pins and a compass for destinations behind the camera.
  // Only the nearby, unobstructed portion of the real walking route is shown.
  if (s.chapter == 2 && destination && s.cut <= 0 && s.readID.empty() &&
      !s.ride && !traversal->IsActive()) {
    CameraViewInfo cv;
    Matrix4x4 projection;
    if (camera->GetCameraViewInfo(cv) &&
        cv.CalculateProjectionMatrix(size.x / size.y, projection)) {
      auto matrix = cv.CalculateViewMatrix() * projection;
      auto eye = camera->GetGameObject()
                     ->GetComponent<TransformComponent>()
                     ->GetWorldPosition();
      const auto &route = ScenarioGuide::Route(
          this, s, space, player->GetPosition(), *destination, config);
      float interval = 0, total = 0;
      int count = 0;
      for (std::size_t n = 1; n < route.size() && count < 10 && total < 500;
           ++n) {
        float distance = (route[n] - route[n - 1]).Length();
        interval += distance;
        total += distance;
        if (interval < 45)
          continue;
        interval = 0;
        auto q = route[n] + Vector3{0, 8, 0}, ray = q - eye;
        float length = ray.Length();
        if (length > 1 &&
            space.CameraDistance(eye, ray / length, length, 0) < length - 12)
          continue;
        const float w = q.x * matrix.m[0][3] + q.y * matrix.m[1][3] +
                        q.z * matrix.m[2][3] + matrix.m[3][3];
        if (w <= .01f)
          continue;
        const float x = q.x * matrix.m[0][0] + q.y * matrix.m[1][0] +
                        q.z * matrix.m[2][0] + matrix.m[3][0];
        const float y = q.x * matrix.m[0][1] + q.y * matrix.m[1][1] +
                        q.z * matrix.m[2][1] + matrix.m[3][1];
        ImVec2 p{corner.x + (x / w + 1) * size.x * .5f,
                 corner.y + (1 - y / w) * size.y * .5f};
        draw->AddCircleFilled(p, 4, teal, 12);
        draw->AddCircle(p, 7, IM_COL32(15, 32, 39, 230), 12, 2);
        ++count;
      }
    }
  }
  CameraViewInfo view;
  Matrix4x4 projection;
  if (s.cut <= 0 && destination && camera->GetCameraViewInfo(view) &&
      view.CalculateProjectionMatrix(size.x / size.y, projection)) {
    auto m = view.CalculateViewMatrix() * projection;
    auto target = destination->transform.position;
    target.y = player->GetPosition().y + 150;
    float x = target.x * m.m[0][0] + target.y * m.m[1][0] +
              target.z * m.m[2][0] + m.m[3][0],
          y = target.x * m.m[0][1] + target.y * m.m[1][1] +
              target.z * m.m[2][1] + m.m[3][1],
          w = target.x * m.m[0][3] + target.y * m.m[1][3] +
              target.z * m.m[2][3] + m.m[3][3];
    ImVec2 p{corner.x + size.x * .5f, corner.y + 126};
    bool onScreen = false;
    if (w > .01f) {
      ImVec2 q{corner.x + (x / w + 1) * size.x * .5f,
               corner.y + (1 - y / w) * size.y * .5f};
      if (q.x > corner.x + 38 && q.x < corner.x + size.x - 38 &&
          q.y > corner.y + 115 && q.y < corner.y + size.y - 150) {
        p = q;
        onScreen = true;
      }
    }
    if (!onScreen) {
      auto delta = destination->transform.position - player->GetPosition();
      float bearing = std::remainder(
          std::atan2(delta.x, delta.z) * 57.2957795f - orbit->GetYaw(), 360.f);
      p.x += std::clamp(bearing / 90.f, -1.f, 1.f) * (size.x * .32f);
      draw->AddTriangleFilled({p.x, p.y - 12}, {p.x - 8, p.y + 1},
                              {p.x + 8, p.y + 1}, gold);
    }
    draw->AddCircleFilled(p, 25, bg);
    draw->AddCircle(p, 25, gold, 24, 2);
    ScenarioPresentation::Icon(draw, p, goal.icon, 17, gold);
    char range[32];
    std::snprintf(range, sizeof(range), "%.1fm",
                  PrototypeMath::Distance(player->GetPosition(),
                                          destination->transform.position) /
                      100);
    draw->AddText({p.x - 15, p.y + 28}, gold, range);
  }
  // Two feet pulse in alternating colors, with actual keys on the pads.
  if (s.cut <= 0 && s.ride <= 0) {
    const float center = corner.x + size.x * .5f,
                bottom = corner.y + size.y - 28;
    for (int foot = 0; foot < 2; ++foot) {
      // v5 4.8: the lit pad is the foot that may step next. At start/restart
      // that is the one random first foot; afterwards it alternates.
      const int nextFoot = traversal->IsActive() ? 1 - traversal->GetLastFoot()
                                                 : player->GetNextFoot();
      const bool next = nextFoot < 0 || nextFoot > 1 || nextFoot == foot;
      const bool pressed = foot == 0 ? leftFootDown : rightFootDown;
      ImVec2 p{center + (foot ? 42.f : -42.f), bottom};
      auto accent = foot ? IM_COL32(244, 123, 166, 255) : teal; // v5: S blue, . pink
      draw->AddRectFilled({p.x - 29, p.y - 49}, {p.x + 29, p.y + 9},
                          pressed ? IM_COL32(52, 88, 96, 250) : bg, 10);
      draw->AddRect({p.x - 29, p.y - 49}, {p.x + 29, p.y + 9},
                    next ? accent : IM_COL32(94, 110, 115, 180), 10, 0,
                    next ? 2.5f : 1.f);
      draw->AddEllipseFilled({p.x, p.y - 29}, {7, 12}, accent);
      draw->AddCircleFilled({p.x + 6, p.y - 42}, 3, accent);
      draw->AddText({p.x - 4, p.y - 9}, accent,
                    foot ? (single ? "D" : ".") : "S");
    }
    // BPM is secondary to the visual heart/fill; no giant status text panel.
    ImVec2 hp{corner.x + 40, corner.y + size.y - 46};
    auto red = IM_COL32(235, 100, 119, 255);
    draw->AddCircleFilled({hp.x - 6, hp.y - 4}, 8, red);
    draw->AddCircleFilled({hp.x + 6, hp.y - 4}, 8, red);
    draw->AddTriangleFilled({hp.x - 13, hp.y - 1}, {hp.x + 13, hp.y - 1},
                            {hp.x, hp.y + 15}, red);
    draw->AddRectFilled({hp.x + 23, hp.y - 5}, {hp.x + 122, hp.y + 5}, bg, 4);
    draw->AddRectFilled(
        {hp.x + 23, hp.y - 5},
        {hp.x + 23 + 99 * std::clamp((heart->GetBPM() - 60) / 100, 0.f, 1.f),
         hp.y + 5},
        red, 4);
    int heldIcon = 3;
    const ContentItem *heldItem = nullptr;
    for (auto &b : contentScene->gameplay)
      if (b.acquired && inventory->Holds(b.item.keyID)) {
        heldIcon = b.item.role == "radio"       ? 6
                   : b.item.role == "connector" ? 7
                                                : 3;
        heldItem = &b.item;
        break;
      }
    // Inventory slot (bottom right): the held item's image from its Inspector
    // field (inventoryIcon), or the built-in icon when none is set.
    {
      const float slot = 88;
      const ImVec2 lo{corner.x + size.x - slot - 24, corner.y + size.y - slot - 24},
          hi{lo.x + slot, lo.y + slot};
      const bool holding = inventory->Get(1) != 0;
      draw->AddRectFilled(lo, hi, bg, 12);
      draw->AddRect(lo, hi, holding ? gold : IM_COL32(94, 110, 115, 180), 12, 0,
                    holding ? 2.f : 1.f);
      if (holding) {
        const auto texture = heldItem ? InventoryIconTexture(heldItem->inventoryIcon,
                                                             missingInventoryIcons)
                                      : Hakko::DataHub::TexID{};
        if (texture)
          draw->AddImage(static_cast<ImTextureID>(texture), {lo.x + 10, lo.y + 10},
                         {hi.x - 10, hi.y - 10});
        else
          ScenarioPresentation::Icon(draw, {(lo.x + hi.x) * .5f, (lo.y + hi.y) * .5f},
                                     heldIcon, 26, gold);
      }
      // v5 4.7: card key slot, apart from the hand (left of it). Card 1/2 are
      // scenario flags; generic content keys that open a door use the slot.
      const ContentItem *cardItem = nullptr;
      for (auto &b : contentScene->gameplay)
        if (((b.item.role == "card1" || b.item.role == "card2") && b.acquired &&
             s.Flag(b.item.role)) ||
            (inventory->GetCard() && b.acquired && b.item.keyID == inventory->GetCard()))
          cardItem = &b.item;
      const bool hasCard = cardItem || s.Flag("card1") || s.Flag("card2") || inventory->GetCard();
      const float card = 60;
      const ImVec2 clo{lo.x - card - 12, hi.y - card}, chi{lo.x - 12, hi.y};
      draw->AddRectFilled(clo, chi, bg, 10);
      draw->AddRect(clo, chi, hasCard ? gold : IM_COL32(94, 110, 115, 180), 10, 0,
                    hasCard ? 2.f : 1.f);
      if (hasCard) {
        const auto texture = cardItem ? InventoryIconTexture(cardItem->inventoryIcon,
                                                             missingInventoryIcons)
                                      : Hakko::DataHub::TexID{};
        if (texture)
          draw->AddImage(static_cast<ImTextureID>(texture), {clo.x + 7, clo.y + 7},
                         {chi.x - 7, chi.y - 7});
        else
          ScenarioPresentation::Icon(draw, {(clo.x + chi.x) * .5f, (clo.y + chi.y) * .5f},
                                     4, 18, gold);
      }
    }
    auto selected = SelectInteraction();
    assistedTarget = selected.kind != InteractionKind::None;
    int caption = -1, icon = 0, useGuide = -1, doorRoom = -1;
    auto deviceStatus = ScenarioInteraction::Status::Optional;
    if (selected.kind == InteractionKind::Authored) {
      auto &b = contentScene->gameplay[selected.index];
      if (s.chapter == 2 && b.door)
        doorRoom = ScenarioGuide::RoomLabel(b.item.name);
      caption = b.door ? (b.door->state.targetOpen ? 13 : 12) : 14;
      icon = b.door                   ? 0
             : b.item.role == "doll"  ? 3
             : b.item.role == "radio" ? 6
             : b.item.role == "connector" || b.item.role == "generator" ||
                     b.item.role == "slot" || b.item.role == "secpanel" ||
                     b.item.role == "convpanel"
                 ? 7
             : b.item.role == "cargo" || b.item.role == "beltUp" ||
                     b.item.role == "beltDown"
                 ? 5
                 : 4;
      if (s.chapter == 2) {
        useGuide = ScenarioGuide::UseGuide(b.item.role);
        deviceStatus = ScenarioInteraction::Evaluate(s, b.item,ScenarioCondition(b.item.activationCondition));
        if (int requirement = ScenarioGuide::Requirement(deviceStatus);
            requirement >= 0)
          useGuide = requirement;
        if (inventory->Get(1) && b.item.role != "card2" &&
            (b.item.behavior == ContentBehavior::Key ||
             b.item.behavior == ContentBehavior::Lure))
          useGuide = PlayGuideText::HandsFull;
      }
    } else if (selected.kind == InteractionKind::Traversal) {
      caption = 15;
      icon = 1;
    } else if (selected.kind == InteractionKind::Table) {
      caption = 16;
      icon = 2;
    } else if (inventory->Get(1)) {
      caption = 17;
      icon = heldIcon;
    }
    if (player->GetMode() == PlayerMode::Hidden) {
      caption = 16;
      icon = 2;
    }
    if (selected.kind == InteractionKind::Authored) {
      auto &b = contentScene->gameplay[selected.index];
      const bool permitted =
          (b.item.role == "stairsDoor" &&
           (s.Flag("card1") || s.Flag("stairs.unlocked"))) ||
          (b.item.role == "staffDoor" && s.Flag("staff.opened")) ||
          (b.item.role == "cargo" && s.Flag("card2") &&
           s.Flag("elevator.power") && s.Flag("belt.up")) ||
          (b.door && inventory->Contains(b.door->keyID));
      if (b.door && b.door->state.locked && !permitted)
        caption = -2;
      if (b.item.role == "shutter" && s.shutters[b.item.designID].closed &&
          !s.shutters[b.item.designID].broken)
        caption = -3;
    }
    const auto selectionColor =
        s.chapter == 2 && deviceStatus != ScenarioInteraction::Status::Ready
            ? IM_COL32(146, 181, 186, 255)
            : gold;
    const ContentItem *highlight = nullptr;
    // No world outline while a puzzle/reading panel is open (it sits over it).
    if (!s.readID.empty() || !s.mini.mode.empty())
      ;
    else if (selected.kind == InteractionKind::Authored)
      highlight = &contentScene->gameplay[selected.index].item;
    else if (selected.kind == InteractionKind::Table)
      for (auto &b : contentScene->gameplay)
        if (b.table == selected.index) {
          highlight = &b.item;
          break;
        }
    CameraViewInfo hv;
    Matrix4x4 highlightProjection;
    if (highlight && camera->GetCameraViewInfo(hv) &&
        hv.CalculateProjectionMatrix(size.x / size.y, highlightProjection)) {
      const auto bounds = s.chapter == 2
                              ? ScenarioGuide::VisualBounds(*highlight)
                              : std::pair{Vector3{}, highlight->halfExtents};
      const auto matrix = hv.CalculateViewMatrix() * highlightProjection;
      std::array<ImVec2, 8> pts;
      std::array<bool, 8> valid;
      for (int n = 0; n < 8; ++n) {
        auto q = highlight->transform.ToMatrix().TransformPoint(
            bounds.first + Vector3{(n & 1 ? 1.f : -1.f) * bounds.second.x,
                                   (n & 2 ? 1.f : -1.f) * bounds.second.y,
                                   (n & 4 ? 1.f : -1.f) * bounds.second.z});
        float w = q.x * matrix.m[0][3] + q.y * matrix.m[1][3] +
                  q.z * matrix.m[2][3] + matrix.m[3][3];
        valid[n] = w > .01f;
        float x = q.x * matrix.m[0][0] + q.y * matrix.m[1][0] +
                  q.z * matrix.m[2][0] + matrix.m[3][0],
              y = q.x * matrix.m[0][1] + q.y * matrix.m[1][1] +
                  q.z * matrix.m[2][1] + matrix.m[3][1];
        pts[n] = {corner.x + (x / (std::max)(w, .01f) + 1) * size.x * .5f,
                  corner.y + (1 - y / (std::max)(w, .01f)) * size.y * .5f};
      }
      for (int n = 0; n < 8; ++n)
        for (int axis : {1, 2, 4})
          if (!(n & axis) && valid[n] && valid[n | axis])
            draw->AddLine(pts[n], pts[n | axis], selectionColor, 1.5f);
    }
    if (caption != -1 && s.readID.empty()) {
      const float promptWidth = (std::min)(500.f, size.x - 28);
      ImVec2 p{center - promptWidth * .5f, corner.y + size.y - 163};
      draw->AddRectFilled(p, {p.x + promptWidth, p.y + 68}, bg, 12);
      draw->AddRect({p.x + 12, p.y + 18}, {p.x + 53, p.y + 50}, gold, 5.f, 2.f,
                    ImDrawFlags_None);
      draw->AddText({p.x + 22, p.y + 25}, gold, useKey);
      // v5 4.8: a timed action (the cargo card read) fills a ring around the key.
      if (s.cargoRead > 0) {
        const float t = std::clamp(s.cargoRead / (std::max)(s.Tune("cargoReadSeconds", 1), .01f), 0.f, 1.f);
        const ImVec2 c{p.x + 32.5f, p.y + 34};
        draw->PathArcTo(c, 27, -1.5707963f, -1.5707963f + 6.2831853f, 40);
        draw->PathStroke(IM_COL32(60, 85, 88, 255), 0, 3.f);
        draw->PathArcTo(c, 27, -1.5707963f, -1.5707963f + 6.2831853f * t, 40);
        draw->PathStroke(gold, 0, 3.f);
      }
      ScenarioPresentation::Icon(draw, {p.x + 80, p.y + 34}, icon, 18, gold);
      if (doorRoom >= 0 && caption != -2) {
        ScenarioGuide::Band(draw, doorRoom, {p.x + 105, p.y + 7}, 205, true);
        if (caption == -3)
          ScenarioGuide::Band(draw, PlayGuideText::ShutterRemote,
                              {p.x + 105, p.y + 36}, promptWidth - 112, false);
        else if (auto id = ScenarioPresentation::Labels()) {
          const float x = (caption % 2) * .5f, y = (caption / 2) * 96.f / 1024;
          draw->AddImage(static_cast<ImTextureID>(id),
                         {p.x + promptWidth - 90, p.y + 7},
                         {p.x + promptWidth - 26, p.y + 39}, {x, y},
                         {x + 80.f / 1024, y + 40.f / 1024});
        }
      } else if (caption == -3)
        ScenarioGuide::Label(draw, PlayGuideText::ShutterRemote,
                             {p.x + 105, p.y + 10}, promptWidth - 112);
      else if (caption == -2 || player->GetMode() == PlayerMode::Hidden)
        ScenarioGuide::Label(draw,
                             caption == -2 ? PlayGuideText::Locked
                                           : PlayGuideText::Release,
                             {p.x + 105, p.y + 15}, promptWidth - 112);
      else if (caption == 17)
        ScenarioGuide::Label(draw,
                             heldIcon == 7 ? PlayGuideText::ConnectorHeld
                                           : PlayGuideText::DropHint,
                             {p.x + 105, p.y + 10}, promptWidth - 112);
      else if (useGuide >= 0) {
        ScenarioGuide::Band(draw, useGuide, {p.x + 105, p.y + 7},
                            promptWidth - 112, true);
        ScenarioGuide::Band(draw, useGuide, {p.x + 105, p.y + 36},
                            promptWidth - 112, false);
        const auto accent = deviceStatus == ScenarioInteraction::Status::Ready
                                ? gold
                                : IM_COL32(150, 174, 182, 255);
        draw->AddRect(p, {p.x + promptWidth, p.y + 68}, accent, 12, 0, 1.5f);
      } else
        ScenarioPresentation::Caption(draw, caption, {p.x + 105, p.y + 6},
                                      {promptWidth - 112, 54});
    }
  }
  if (!s.knockID.empty()) {
    // Above the inventory slot in the bottom-right corner: one pip per knock
    // the door can take (v5 5.1.3: normal 2, reinforced/keycard 10).
    if (const auto *kb = ScenarioBinding(s.knockID); kb && kb->door) {
      ImVec2 p{corner.x + size.x - 204, corner.y + size.y - 140};
      ScenarioPresentation::Icon(draw, {p.x - 20, p.y}, 0, 18, gold);
      for (int n = 0; n < ScenarioDoorBreakKnocks(*kb->door); ++n)
        draw->AddCircleFilled({p.x + n * 17, p.y}, 5,
                              n < kb->door->state.knocks
                                  ? gold
                                  : IM_COL32(60, 85, 88, 255));
    }
  }
  // Trigger subtitles (say / shot / move caption, device messages). Korean text
  // uses the host ImGui font (editor: Noto Sans CJK KR) or another already
  // loaded font with Hangul; no font is added mid-frame. Timing is UI-only.
  static std::string scenarioSubtitleText;
  static float scenarioSubtitleSince = -100;
  if (s.subtitle != scenarioSubtitleText) {
    scenarioSubtitleText = s.subtitle;
    scenarioSubtitleSince = s.time;
  }
  if (!s.subtitle.empty() && s.readID.empty() &&
      (s.cut > 0 || s.time - scenarioSubtitleSince < 4.f)) {
    ImFont *korean = ImGui::GetFont();
    if (!korean->IsGlyphInFont(0xD55C)) // '한'
      for (ImFont *f : ImGui::GetIO().Fonts->Fonts)
        if (f->IsGlyphInFont(0xD55C)) {
          korean = f;
          break;
        }
    const float fontSize = 26, wrap = (std::min)(820.f, size.x - 80.f);
    const ImVec2 text = korean->CalcTextSizeA(fontSize, FLT_MAX, wrap,
                                              s.subtitle.c_str());
    const ImVec2 p{corner.x + (size.x - text.x) * .5f,
                   corner.y + size.y - 296 - text.y};
    draw->AddRectFilled({p.x - 22, p.y - 12}, {p.x + text.x + 22, p.y + text.y + 12},
                        IM_COL32(6, 12, 16, 200), 10);
    draw->AddText(korean, fontSize, {p.x + 1.5f, p.y + 1.5f},
                  IM_COL32(0, 0, 0, 220), s.subtitle.c_str(), nullptr, wrap);
    draw->AddText(korean, fontSize, p, IM_COL32_WHITE, s.subtitle.c_str(),
                  nullptr, wrap);
  }
  DrawRadioSubtitle(draw, corner, size);
  if (respawnWaiting) {
    // v5 4.14: sitting at the checkpoint until any key.
    const char *line = "아무 키나 눌러 일어나기";
    ImFont *font = ImGui::GetFont();
    for (ImFont *f : ImGui::GetIO().Fonts->Fonts)
      if (f->IsGlyphInFont(0xD55C)) {
        font = f;
        break;
      }
    const float fs = 30;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0, line);
    const ImVec2 at{corner.x + (size.x - ts.x) * .5f, corner.y + size.y * .62f};
    const float pulse = .55f + .45f * std::sin(s.time * 3.f + float(ImGui::GetTime()) * 3.f);
    draw->AddRectFilled({at.x - 24, at.y - 12}, {at.x + ts.x + 24, at.y + ts.y + 12},
                        IM_COL32(6, 12, 16, 200), 10);
    draw->AddText(font, fs, at, IM_COL32(255, 255, 255, int(155 + 100 * pulse)), line);
  }
  draw->PopClipRect();
  DrawScenarioGuide(ScenarioGuide::Hint(goal), single);
  if (s.readID.empty()) {
    auto center = vp->GetCenter();
    if (assistedTarget)
      ImGui::GetForegroundDrawList()->AddCircle(
          center, 9, IM_COL32(247, 202, 94, 255), 20, 1.5f);
    ImGui::GetForegroundDrawList()->AddCircle(center, 4, IM_COL32_WHITE, 16, 1.5f); // v5 4.8: small circle
    return;
  }
  auto *item = s.Find(s.readID);
  if (!item)
    return;
  auto &M = s.mini;
  ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5f, .5f});
  ImGui::SetNextWindowSize({std::min(760.f, vp->WorkSize.x - 24),
                            std::min(650.f, vp->WorkSize.y - 24)},
                           ImGuiCond_Always);
  bool modalOpen = true;
  ImGui::Begin("BABYDOLL###BabyDoll interaction", &modalOpen,
               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
  if (!modalOpen)
    s.intents.push_back("close");
  if(s.chapter==2&&(M.mode=="generator"||M.mode=="convpanel")) {
    const auto watched=item->reusableDevice?item->monitoredShutter:std::string("doll.shutter");
    auto it=s.shutters.find(watched);
    if(it!=s.shutters.end()&&(item->reusableDevice||s.Flag("confined"))) {
      const auto& sh=it->second;
      ScenarioGuide::Step(sh.broken||!sh.closed?PlayGuideText::TrapReleased:s.alarmTime>0&&sh.bash>0?PlayGuideText::TrapBashing:PlayGuideText::TrapWarning);
      if(sh.closed&&!sh.broken) {
        char time[40];
        if(s.alarmTime>0)std::snprintf(time,sizeof(time),"%.0f s",s.ShutterSecondsLeft(sh,s.Flag("alarm.generator"),watched));
        else std::snprintf(time,sizeof(time),"%.0f%%",(std::max)(0.f,1.f-sh.bash/s.Tune("shutterBreakSeconds",3.2f))*100);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram,sh.bash>0?ImVec4{1,.35f,.2f,1}:ImVec4{.3f,.8f,.6f,1});
        ImGui::ProgressBar((std::max)(0.f,1.f-sh.bash/s.Tune("shutterBreakSeconds",3.2f)),{-1,16},time);
        ImGui::PopStyleColor();
      }
    }
  }
  if (M.mode == "pamphlet") {
    ScenarioGuide::Row(PlayGuideText::RoomMap);
  } else if (M.mode == "generator")
    ScenarioGuide::Row(PlayGuideText::Generator);
  else if (M.mode == "convpanel")
    ScenarioGuide::Row(PlayGuideText::BeltPanel);
  else if (M.mode == "secpanel")
    ScenarioGuide::Row(PlayGuideText::Security);
  int mapFloorOverride = -1;
  const auto map = [&](bool security) {
    const ImVec2 origin = ImGui::GetCursorScreenPos(),
                 size = {std::max(100.f, ImGui::GetContentRegionAvail().x),
                         s.chapter == 2 && M.mode == "map" ? 270.f : 300.f};
    ImGui::InvisibleButton("floor plan", size);
    auto *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y},
                        IM_COL32(18, 35, 34, 255));
    const int floor =
        mapFloorOverride >= 0 ? mapFloorOverride
        : security ? config.FloorAt(item->transform.position.y)
                   : config.FloorAt(player->GetPosition().y);
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    std::vector<const ContentItem *> rooms;
    for (auto &[id, i] : s.authored)
      if (i->role == "room" && config.FloorAt(i->transform.position.y) == floor)
        rooms.push_back(i);
    std::sort(rooms.begin(), rooms.end(), [](auto *a, auto *b) {
      return a->halfExtents.x * a->halfExtents.z >
             b->halfExtents.x * b->halfExtents.z;
    });
    for (auto *i : rooms)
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
    for (auto *i : rooms) {
      auto a = P(i->transform.position +
                 Vector3{-i->halfExtents.x, 0, i->halfExtents.z}),
           b = P(i->transform.position +
                 Vector3{i->halfExtents.x, 0, -i->halfExtents.z});
      if (s.chapter == 2) {
        const auto label = ScenarioGuide::RoomLabel(i->name);
        const ImU32 tone =
            label == PlayGuideText::RoomDolls      ? IM_COL32(90, 75, 50, 255)
            : label == PlayGuideText::RoomControl  ? IM_COL32(35, 77, 86, 255)
            : label == PlayGuideText::RoomPower    ? IM_COL32(81, 83, 44, 255)
            : label == PlayGuideText::RoomDisplay  ? IM_COL32(83, 55, 47, 255)
            : label == PlayGuideText::RoomSecurity ? IM_COL32(44, 60, 94, 255)
                                                   : IM_COL32(35, 50, 55, 255);
        draw->AddRectFilled(a, b, tone);
      }
      draw->AddRect(a, b, IM_COL32(80, 170, 120, 255));
      if (s.chapter == 1)
        ScenarioPresentation::RoomCaption(draw, i->name, a);
      else if (const int label = ScenarioGuide::RoomLabel(i->name); label >= 0)
        ScenarioGuide::ShortLabel(
            draw, label,
            label == PlayGuideText::RoomHall
                ? ImVec2{(a.x + b.x) * .5f - 35, (a.y + b.y) * .5f - 10}
                : ImVec2{a.x + 3, a.y + 3},
            (std::max)(30.f, b.x - a.x - 6));
    }
    for (auto &[id, i] : s.authored)
      if (i->role == "passage" &&
          config.FloorAt(i->transform.position.y) == floor) {
        auto p = P(i->transform.position);
        draw->AddRectFilled({p.x - 5, p.y - 5}, {p.x + 5, p.y + 5},
                            IM_COL32(103, 213, 207, 255), 2);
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
      if (security && id == (!s.Flag("control.secured") && !s.Flag("power")
                                 ? "L2:k32b7y9emqtde"
                                 : "doll.shutter"))
        draw->AddCircle(p, 14, IM_COL32(247, 202, 94, 255), 24, 2);
      if (security && ImGui::IsItemHovered() &&
          std::hypot(ImGui::GetIO().MousePos.x - p.x,
                     ImGui::GetIO().MousePos.y - p.y) < 22) {
        ImGui::BeginTooltip();
        ScenarioGuide::Label(ImGui::GetWindowDrawList(),
                             sh.broken ? PlayGuideText::ShutterBroken
                             : ScenarioCondition("monsterInside:doll.room") &&
                                     id == "doll.shutter"
                                 ? PlayGuideText::WarehouseReady
                                 : PlayGuideText::Security,
                             ImGui::GetCursorScreenPos(), 480);
        ImGui::Dummy({480, 48});
        ImGui::EndTooltip();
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
    if (config.FloorAt(player->GetPosition().y) == floor)
      draw->AddCircleFilled(P(player->GetPosition()), 5,
                            IM_COL32(80, 150, 255, 255));
    if (const auto *target = s.Find(CurrentScenarioGoal().id);
        target && config.FloorAt(target->transform.position.y) == floor)
      draw->AddCircle(P(target->transform.position), 9,
                      IM_COL32(247, 202, 94, 255), 16, 2);
  };
  if (M.mode == "pamphlet" || M.mode == "sign") {
    if (M.mode != "pamphlet") {
      if (s.chapter == 2)
        ScenarioGuide::Row(
            item->triggerActions.find("연결") != std::string::npos ||
                    item->triggerActions.find("커넥터") != std::string::npos
                ? PlayGuideText::Slot
            : item->triggerActions.find("소음") != std::string::npos
                ? PlayGuideText::Live
                : PlayGuideText::SecurityLesson);
      else
        ImGui::TextWrapped("%s", item->triggerActions.c_str());
    }
    if (M.mode == "pamphlet") {
      map(false);
      ScenarioGuide::Row(PlayGuideText::Toilet);
    }
  } else if (M.mode == "secpanel" && !item->monitoredShutter.empty()) {
    // A placed panel controls the shutter it is linked to (감시 셔터). The
    // story panel names no shutter and keeps its lesson / warehouse steps.
    const auto &id = item->monitoredShutter;
    if (const auto it = s.shutters.find(id); it != s.shutters.end()) {
      const auto &sh = it->second;
      ImGui::TextWrapped("%s", sh.broken   ? "셔터가 부서져서 움직이지 않는다."
                               : sh.closed ? "셔터가 내려가 있다."
                                           : "셔터가 올라가 있다.");
      if (const auto *shutter = s.Find(id); shutter && !shutter->ownerRoom.empty())
        ImGui::TextWrapped("%s", ScenarioCondition("monsterInside:" + shutter->ownerRoom)
                                     ? "방 안에 스티치가 있다. 셔터를 내리면 가둘 수 있다."
                                     : "방 안에 스티치가 없다.");
      if (!sh.broken && ImGui::Button(sh.closed ? "셔터 올리기" : "셔터 내리기", {-1, 48}))
        s.intents.push_back("shutter|" + id);
    }
  } else if (M.mode == "map" || M.mode == "secpanel") {
    if (s.chapter == 2 && M.mode == "map") {
      ScenarioGuide::Row(PlayGuideText::B1Map);
      const auto id = ImGui::GetID("B1MapLayer");
      int layer = ImGui::GetStateStorage()->GetInt(
          id, config.FloorAt(player->GetPosition().y) ==
                      config.FloorAt(s.Find("b1.start")->transform.position.y)
                  ? 1
                  : 0);
      const float w = (ImGui::GetContentRegionAvail().x - 8) * .5f;
      if (ScenarioGuide::Button(PlayGuideText::MapUpper, layer == 1, w, true))
        layer = 1;
      ImGui::SameLine(0, 8);
      if (ScenarioGuide::Button(PlayGuideText::MapLower, layer == 0, w, true))
        layer = 0;
      ImGui::GetStateStorage()->SetInt(id, layer);
      mapFloorOverride = config.FloorAt(
          s.Find(layer ? "b1.start" : "b1.landing")->transform.position.y);
    }
    map(M.mode == "secpanel");
    if (M.mode == "secpanel") {
      const bool lesson = !s.Flag("control.secured") && !s.Flag("power");
      const std::string id = lesson ? "L2:k32b7y9emqtde" : "doll.shutter";
      const auto &sh = s.shutters.at(id);
      const bool ready = lesson || ScenarioCondition("monsterInside:doll.room");
      if (!sh.closed && !sh.broken && ready) {
        if (ScenarioGuide::Button(lesson ? PlayGuideText::CloseControl
                                         : PlayGuideText::CloseWarehouse,
                                  true))
          s.intents.push_back("shutter|" + id);
      }
      ScenarioGuide::Row(sh.closed && !sh.broken ? PlayGuideText::DeviceDone
                         : !s.Flag("control.secured") && !s.Flag("power")
                             ? PlayGuideText::SecurityLesson
                         : ScenarioCondition("monsterInside:doll.room")
                             ? PlayGuideText::WarehouseReady
                             : PlayGuideText::WarehouseEmpty);
      ScenarioGuide::Row(PlayGuideText::Live);
    } else if (s.chapter == 2)
      ScenarioGuide::Row(PlayGuideText::Live);
  } else if (M.mode == "generator") {
    ScenarioGuide::Row(PlayGuideText::GeneratorControls);
    auto battery = ImGui::GetCursorScreenPos();
    const float batteryW = ImGui::GetContentRegionAvail().x;
    ImGui::Dummy({batteryW, 26});
    for (int n = 0; n < item->puzzleCount; ++n) {
      const float w = (batteryW - 5*(item->puzzleCount-1)) / item->puzzleCount;
      ImVec2 a{battery.x + n * (w + 5), battery.y};
      ImGui::GetWindowDrawList()->AddRectFilled(
          a, {a.x + w, a.y + 22},
          n < M.successes ? IM_COL32(78, 205, 151, 255)
                          : IM_COL32(43, 61, 69, 255),
          4);
    }
    ScenarioGuide::Step(PlayGuideText::GeneratorTrack);
    ImVec2 p = ImGui::GetCursorScreenPos(),
           size = {ImGui::GetContentRegionAvail().x, 140};
    ImGui::InvisibleButton("tracking", size);
    auto *d = ImGui::GetWindowDrawList();
    d->AddRect(p, {p.x + size.x, p.y + size.y}, IM_COL32(140, 180, 210, 255));
    d->AddCircleFilled({p.x + M.ballX * size.x, p.y + M.ballY * size.y}, 15,
                       IM_COL32(70, 160, 250, 255));
    auto mouse = ImGui::GetIO().MousePos;
    if (!OnlineActive() || OnlineGuest())
      s.cursor = {std::clamp((mouse.x - p.x) / size.x, 0.f, 1.f),
                  std::clamp((mouse.y - p.y) / size.y, 0.f, 1.f)};
    const bool tracking=std::hypot(s.cursor.x-M.ballX,s.cursor.y-M.ballY)<item->puzzleTrackRadius;
    d->AddCircle({p.x+M.ballX*size.x,p.y+M.ballY*size.y},22,tracking?IM_COL32(80,240,155,255):IM_COL32(255,215,100,255),32,2);
    ImGui::ProgressBar(M.track,{-1,12},"");
    ScenarioGuide::Step(single?PlayGuideText::GeneratorTimingSolo:PlayGuideText::GeneratorTimingCoop);
    p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    float w = item->puzzleWindow + item->puzzleWindowBonus * M.track;
    float marker = M.marker > 1 ? 2 - M.marker : M.marker;
    ImGui::Dummy({width, 28});
    d->AddRectFilled(p, {p.x + width, p.y + 22}, IM_COL32(30, 40, 55, 255));
    d->AddRectFilled({p.x + (M.target - w / 2) * width, p.y},
                     {p.x + (M.target + w / 2) * width, p.y + 22},
                     IM_COL32(40, 180, 80, 255));
    d->AddLine({p.x + marker * width, p.y - 3},
               {p.x + marker * width, p.y + 25}, IM_COL32_WHITE, 3);
    const bool ready=std::abs(marker-M.target)<=w*.5f;
    if (ScenarioGuide::Button(ready?PlayGuideText::TimingReady:PlayGuideText::Timing,ready))
      s.intents.push_back("press");
    ScenarioGuide::Row(PlayGuideText::Live);
  } else if (M.mode == "convpanel") {
    ScenarioGuide::Row(PlayGuideText::Wiring);
    ImGui::Text("%d / %d  |  %.1f s  |  %d / %d", std::min(M.index+1,item->puzzleCount),item->puzzleCount,M.running?M.time:item->mechanismSeconds,M.misses,item->puzzleMistakes);
    auto errors = ImGui::GetCursorScreenPos();
    for (int n = 0; n < item->puzzleMistakes; ++n)
      ImGui::GetWindowDrawList()->AddCircleFilled(
          {errors.x + ImGui::GetContentRegionAvail().x - item->puzzleMistakes*18.f + n * 18.f,
           errors.y - 17},
          6,
          n < M.misses ? IM_COL32(244, 88, 88, 255)
                       : IM_COL32(67, 85, 93, 255));
    if (!M.running)
    {
      ScenarioGuide::Row(M.misses ? PlayGuideText::WireRetry
                                  : PlayGuideText::WireStart);
      ScenarioGuide::Row(PlayGuideText::WireRules);
    }
    else {
      ImGui::ProgressBar(M.time / item->mechanismSeconds, {-1, 8}, "");
      ScenarioGuide::Step(PlayGuideText::WireTrace);
      const bool scrollWires=item->puzzleCount>5;
      if(scrollWires)ImGui::BeginChild("##wireScroll",{0,190},ImGuiChildFlags_Borders);
      auto p = ImGui::GetCursorScreenPos();
      auto *d = ImGui::GetWindowDrawList();
      float width = ImGui::GetContentRegionAvail().x;
      ImGui::InvisibleButton("wiring", {width, (std::max)(180.f,item->puzzleCount*32.f+20)});
      auto mouse = ImGui::GetIO().MousePos;
      for (int k = 0; k < item->puzzleCount; ++k) {
        ImVec2 a = {p.x + 25, p.y + 25 + M.permutation[k] * 32.f},
               b = {p.x + width - 25, p.y + 25 + k * 32.f};
        auto color = M.colors[M.permutation[k]] ? IM_COL32(245, 100, 165, 255)
                                                : IM_COL32(70, 150, 250, 255);
        d->AddCircleFilled(a, 9, color);
        d->AddText({a.x+14,a.y-7},color,M.colors[M.permutation[k]]?"P":"B");
        d->AddCircle(b, 11, k < M.index ? color : IM_COL32_WHITE, 0, 2);
        if(k==M.index)d->AddCircle(b,16,IM_COL32(247,202,94,255),24,3);
        d->AddText({b.x - 6, b.y - 7}, IM_COL32_WHITE,
                   std::to_string(k + 1).c_str());
        const ImVec2 c1{p.x + width * .33f, a.y}, c2{p.x + width * .66f, b.y};
        bool hover = ScenarioGuide::HitWire(mouse, a, c1, c2, b, 10);
        d->AddBezierCubic(a, c1, c2, b,
                          hover ? IM_COL32_WHITE : IM_COL32(120, 125, 135, 255),
                          hover ? 4.f : 1.f);
      }
      if(scrollWires)ImGui::EndChild();
    }
    const float buttonWidth = (ImGui::GetContentRegionAvail().x - 8) * .5f;
    if (ScenarioGuide::Button(PlayGuideText::Blue, false, buttonWidth))
      s.intents.push_back("color|B");
    ImGui::SameLine(0, 8);
    if (ScenarioGuide::Button(single ? PlayGuideText::PinkSolo
                                     : PlayGuideText::PinkCoop,
                              false, buttonWidth))
      s.intents.push_back("color|P");
    ScenarioGuide::Row(PlayGuideText::Live);
  }
  if (ScenarioGuide::Button(PlayGuideText::Close))
    s.intents.push_back("close");
  ImGui::End();
}

void BabyDollApplication::ReleaseScenarioUi() {
  bool released =
      Hakko::DataHub::ReleaseTexture(ScenarioPresentation::AtlasName);
  released =
      Hakko::DataHub::ReleaseTexture(ScenarioGuide::AtlasName) || released;
  if (released) {
    Hakko::DataHub::RTB_UpdateResources release{};
    release.command = Hakko::DataHub::RTBCMD_Release_Resource;
    Hakko::DataHub::SendRTB(release);
  }
}

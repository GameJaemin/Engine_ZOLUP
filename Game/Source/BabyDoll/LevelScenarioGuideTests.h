#pragma once
#include "DataHub_Interface.h"
#include "LevelScenarioPresentation.h"
#include "LevelScenarioTests.h"
#include "PlayGuideLabels.h"

// Native Play clone + real ImGui widgets/draw lists. Does not simulate OS
// focus.
struct LevelScenarioGuideTests final : IApplication {
  LevelScenarioTests fixture;
  int frame = 0;
  float fullWidth = 0;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  static void Dump(const char *name,
                   std::initializer_list<ImDrawList *> lists) {
    std::filesystem::path path;
    Paths::GetAbsolutePath(std::string("Intermediate/") + name + ".json", path);
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> w(buffer);
    w.StartArray();
    for (auto *d : lists) {
      w.StartObject();
      w.Key("vertices");
      w.StartArray();
      for (auto &v : d->VtxBuffer) {
        w.StartArray();
        w.Double(v.pos.x);
        w.Double(v.pos.y);
        w.Double(v.uv.x);
        w.Double(v.uv.y);
        w.Uint(v.col);
        w.EndArray();
      }
      w.EndArray();
      w.Key("indices");
      w.StartArray();
      for (auto i : d->IdxBuffer)
        w.Uint(i);
      w.EndArray();
      w.Key("commands");
      w.StartArray();
      for (auto &c : d->CmdBuffer) {
        if (!c.ElemCount || c.UserCallback)
          continue;
        std::string texture;
        if (auto *t = c.TexRef._TexData; t && t->Pixels) {
          texture = "font_" + std::to_string(t->UniqueID);
          std::ofstream raw(path.parent_path() / (texture + ".raw"),
                            std::ios::binary);
          raw.write(reinterpret_cast<const char *>(t->Pixels),
                    t->Width * t->Height * t->BytesPerPixel);
          std::ofstream info(path.parent_path() / (texture + ".txt"));
          info << t->Width << ' ' << t->Height << ' ' << t->BytesPerPixel;
        } else if (c.GetTexID() ==
                   Hakko::DataHub::GetTexId(L"BabyDoll.Readable.PlayGuide"))
          texture = "PlayGuide";
        else if (c.GetTexID() ==
                 Hakko::DataHub::GetTexId(ScenarioPresentation::AtlasName))
          texture = "HudLabels";
        else
          continue;
        w.StartObject();
        w.Key("texture");
        w.String(texture.c_str());
        w.Key("offset");
        w.Uint(c.IdxOffset);
        w.Key("base");
        w.Uint(c.VtxOffset);
        w.Key("count");
        w.Uint(c.ElemCount);
        w.Key("clip");
        w.StartArray();
        for (float f : {c.ClipRect.x, c.ClipRect.y, c.ClipRect.z, c.ClipRect.w})
          w.Double(f);
        w.EndArray();
        w.EndObject();
      }
      w.EndArray();
      w.EndObject();
    }
    w.EndArray();
    std::ofstream(path) << buffer.GetString();
  }
  void OnUpdate(const InputState &, float) override {
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("guide Play initialization failed");
    auto &a = *c->GetSession();
    a.paused = true;
    ++frame;
    if (frame == 3) {
      auto &s = *a.levelScenario;
      const auto saved = s;
      auto check = LevelScenarioTests::Check;
      check(a.CurrentScenarioGoal().id == "L1:ul10we2moal6m",
            "new player is guided to the open curtain");
      s.chapter = 2;
      a.player->Teleport(s.Find("b1.start")->transform.position);
      check(a.CurrentScenarioGoal().id == "cargo.reader",
            "B1 arrival first explains unpowered elevator requirements");
      s.flags["cargo.inspected"] = true;
      check(a.CurrentScenarioGoal().id == "belt.top",
            "after elevator inspection guide leads to descending belt");
      a.player->Teleport(s.Find("b1.landing")->transform.position);
      check(a.CurrentScenarioGoal().id == "L2:datzrwb2mqkru",
            "lower arrival teaches player-only route to control room");
      s.flags["control.visited"] = true;
      check(a.CurrentScenarioGoal().id == "shutter.panel",
            "control room teaches security panel before power route");
      s.flags["security.learned"] = true;
      s.flags["control.secured"] = true;
      check(a.CurrentScenarioGoal().id == "L2:connector",
            "after control lesson guide leads to connector pickup");
      auto *connector = a.ScenarioBinding("L2:connector");
      connector->acquired = true;
      a.inventory->Take(102, 1);
      check(a.CurrentScenarioGoal().id == "connector.slot",
            "held connector changes destination to socket");
      connector->acquired = false;
      a.inventory->Consume();
      s.flags["power"] = true;
      check(a.CurrentScenarioGoal().id == "L2:4ekb8zeopjwyt",
            "power recovery directs through safe passage toward master card");
      s.flags["card2"] = true;
      s.flags["confined"] = true;
      check(a.CurrentScenarioGoal().id == "L2:datzrwb2mqkru","confinement guides out of warehouse through safe control passage");
      a.player->Teleport({650,-1280,450});
      check(a.CurrentScenarioGoal().id == "generator","inside power room directs to generator");
      s.flags["elevator.power"] = true;
      check(a.CurrentScenarioGoal().id == "L2:cfjzi4gnmr9t4","powered elevator guides back through display-store passage");
      a.player->Teleport({-230,-1280,350});
      check(a.CurrentScenarioGoal().id=="belt.panel","inside control room directs to belt wiring");
      s.flags["belt.up"] = true;
      check(a.CurrentScenarioGoal().id=="L2:datzrwb2mqkru","reversed belt guides through warehouse passage first");
      a.player->Teleport(s.Find("b1.landing")->transform.position);
      check(a.CurrentScenarioGoal().id == "belt.bottom","warehouse directs to ascending belt");
      a.player->Teleport(s.Find("b1.start")->transform.position);
      check(a.CurrentScenarioGoal().id == "cargo.reader",
            "upper return directs to elevator reader");
      a.player->Teleport({652, -1280, 65});
      a.orbit->ApplyRemoteLook(0, 12);
      auto selected = a.SelectInteraction();
      check(!(selected.kind == BabyDollApplication::InteractionKind::Authored &&
              a.contentScene->gameplay[selected.index].item.designID ==
                  "L2:connector"),
            "native window barrier blocks connector interaction from hall");
      a.player->Teleport({652, -1280, 305});
      a.orbit->ApplyRemoteLook(210, 12);
      const auto connectorPoint =
          connector->item.transform.ToMatrix().TransformPoint(
              connector->item.entryPoint);
      a.player->Teleport(
          {connectorPoint.x, -1280,
           connectorPoint.z + connector->item.interactionRadius * .6f});
      a.Present(1);
      selected = a.SelectInteraction();
      check(
          selected.kind == BabyDollApplication::InteractionKind::Authored &&
              a.contentScene->gameplay[selected.index].item.designID ==
                  "L2:connector",
          "native connector selected while looking 30 degrees off its center");
      a.UseHand(1);
      check(a.inventory->Contains(102),
            "same assisted selection picks up real connector through UseHand");
      connector->acquired = false;
      a.inventory->Consume();
      s = saved;
      a.player->Teleport(a.playerStart);
      const float before = s.time;
      InputState keys;
      a.soloControls = true;
      for (auto key : {Key::S, Key::D, Key::S, Key::D, Key::S, Key::D}) {
        keys.ClearFrameEvents();
        keys.ReleaseAllKeys();
        keys.PressKey(key);
        a.OnUpdate(keys, 1.f / 60);
      }
      check(a.scenarioPracticeSteps == 6 && !a.scenarioPracticeError,
            "paused guide accepts six alternating hardware foot events as "
            "practice");
      check(s.time == before &&
                PrototypeMath::Distance(a.playerStart,
                                        a.player->GetPosition()) < .01f,
            "practice neither advances scenario nor moves player");
      keys.ClearFrameEvents();
      keys.ReleaseAllKeys();
      keys.PressKey(Key::D);
      a.OnUpdate(keys, 1.f / 60);
      check(a.scenarioPracticeError,
            "repeated practice foot gives corrective feedback");
      const bool oldHints = a.scenarioHints;
      keys.ClearFrameEvents();
      keys.ReleaseAllKeys();
      keys.PressKey(Key::H);
      a.OnUpdate(keys, 1.f / 60);
      check(a.scenarioHints != oldHints,
            "H toggles detailed hints without modifying quest state");
      a.scenarioHints = true;
      a.ResumeScenarioGuide();
      check(a.captured && !a.paused && a.pending.feet.empty(),
            "start/continue captures game and clears buffered input");
      a.SetCaptured(false);
      a.paused = true;
    }
    if (frame == 17) {
      fixture.engine->RequestExit();
    }
  }
  void OnGui() override {
    auto *c = PrototypeMap::active;
    if (!c || !c->IsReady())
      return;
    auto &a = *c->GetSession();
    auto &s = *a.levelScenario;
    const auto encoded = s.Encode();
    ImGui::SetNextWindowPos({16, 16}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({720, 680}, ImGuiCond_Always);
    ImGui::Begin("BABYDOLL###GuideTest", nullptr,
                 ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoCollapse);
    auto *d = ImGui::GetWindowDrawList();
    a.DrawScenarioMenu();
    ImGui::End();
    if (frame == 5) {
      LevelScenarioTests::Check(
          d->VtxBuffer.size() > 100 &&
              Hakko::DataHub::GetTexId(L"BabyDoll.Readable.PlayGuide") != 0,
          "real ImGui menu renders Korean atlas and interactive controls");
      Dump("PlayGuideMenu", {d});
    }
    LevelScenarioTests::Check(
        s.Encode() == encoded,
        "drawing guide never changes deterministic scenario state");
    if (frame == 8) {
      const auto *vp = ImGui::GetMainViewport();
      a.nativeUiRect = {vp->WorkPos.x, vp->WorkPos.y, vp->WorkSize.x,
                        vp->WorkSize.y};
      const float cut = s.cut;
      s.cut = 0;
      a.DrawScenario();
      Dump("PlayGuideHud", {ImGui::GetForegroundDrawList()});
      s.cut = cut;
    }
    if (frame >= 9 && frame <= 11) {
      const auto saved = s;
      s.chapter = 2;
      s.cut = 0;
      s.flags["power"] = true;
      s.readID = frame == 9    ? "shutter.panel"
                 : frame == 10 ? "generator"
                               : "belt.panel";
      s.mini.mode = frame == 9    ? "secpanel"
                    : frame == 10 ? "generator"
                                  : "convpanel";
      if (frame == 11) {
        s.mini.Start(10);
        s.mini.index = 2;
        s.mini.misses = 1;
      }
      if (frame == 10) {
        s.mini.successes = 2;
        s.mini.track = .6f;
        s.flags["confined"]=true;s.flags["alarm.generator"]=true;s.alarmTime=2;
        s.shutters["doll.shutter"]={true,false,s.Tune("shutterBreakSeconds",3.2f)*.45f};
      }
      a.DrawScenario();
      ImGui::Begin("BABYDOLL###BabyDoll interaction", nullptr,
                   ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoCollapse);
      auto *modal = ImGui::GetWindowDrawList();
      ImGui::End();
      Dump(frame == 9    ? "B1GuideSecurity"
           : frame == 10 ? "B1GuideGenerator"
                         : "B1GuideWiring",
           {modal});
      LevelScenarioTests::Check(modal->VtxBuffer.size() > 200,
                                "actual B1 ImGui map/puzzle draw path renders");
      s = saved;
    }
    if(frame==16) {
      const auto saved=s;const auto brain=a.brain->Capture();const auto position=a.player->GetPosition();
      s.visible=true;a.player->Teleport({-230,-1280,350});
      s.chapter=2;s.cut=0;s.flags["power"]=true;s.flags["card2"]=true;s.flags["confined"]=false;s.readID="shutter.panel";s.mini.mode="secpanel";
      a.brain->Reset(s.Find("doll.room")->transform.position);
      LevelScenarioTests::Check(a.ScenarioCondition("monsterInside:doll.room"),"named shutter button uses actual occupied warehouse state");
      const auto encoded=s.Encode();a.DrawScenario();
      ImGui::Begin("BABYDOLL###BabyDoll interaction",nullptr,ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoCollapse);
      Dump("B1GuideSecurityReady",{ImGui::GetWindowDrawList()});ImGui::End();
      LevelScenarioTests::Check(s.Encode()==encoded,"named shutter action rendering never closes a door automatically");
      s=saved;a.brain->Restore(brain);a.player->Teleport(position);
    }
    if(frame==15) {
      const auto saved=s;auto position=a.player->GetPosition();auto look=a.orbit->GetYaw();
      s.chapter=2;s.cut=0;s.readID.clear();s.ride=0;s.flags["power"]=true;s.flags["card2"]=true;s.flags["confined"]=false;
      a.player->Teleport({95,-1280,300});a.orbit->ApplyRemoteLook(180,15);a.Present(1.f/120);
      const auto encoded=s.Encode();a.DrawScenario();Dump("B1GuideNextAction",{ImGui::GetForegroundDrawList()});
      LevelScenarioTests::Check(s.Encode()==encoded,"next-action guidance and route trail never advance quest state");
      LevelScenarioTests::Check(a.CurrentScenarioGoal().id=="L2:radio_shelf","display store after master card points to radio pickup");
      s=saved;a.player->Teleport(position);a.orbit->ApplyRemoteLook(look,12);
    }
    if (frame >= 12 && frame <= 14) {
      c->fullscreenPlay = frame != 13;
      c->resetPlayLayout = true;
      a.ResumeScenarioGuide();
      a.nativeUiRect = {};
      c->DrawPanel();
      const auto *vp = ImGui::GetMainViewport();
      if (frame == 12) {
        fullWidth = a.nativeUiRect[2];
        LevelScenarioTests::Check(
            fullWidth > vp->Size.x * .8f &&
                a.nativeUiRect[3] > vp->Size.y * .8f,
            "native Play starts with a viewport-filling game image");
      }
      if (frame == 13)
        LevelScenarioTests::Check(
            a.nativeUiRect[2] > 0 && a.nativeUiRect[2] < fullWidth - 1,
            "Editor view restores a smaller floating game panel");
      if (frame == 14)
        LevelScenarioTests::Check(
            std::abs(a.nativeUiRect[2] - fullWidth) < 1,
            "Fill game view restores fullscreen image bounds");
      a.SetCaptured(false);
      a.paused = true;
    }
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};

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
      check(a.CurrentScenarioGoal().id == "belt.top",
            "B1 upper landing directs to descending belt before connector");
      a.player->Teleport(s.Find("b1.landing")->transform.position);
      check(a.CurrentScenarioGoal().id == "L2:connector",
            "B1 lower landing directs to connector pickup");
      auto *connector = a.ScenarioBinding("L2:connector");
      connector->acquired = true;
      a.inventory->Take(102, 1);
      check(a.CurrentScenarioGoal().id == "connector.slot",
            "held connector changes destination to socket");
      connector->acquired = false;
      a.inventory->Consume();
      s.flags["power"] = true;
      check(a.CurrentScenarioGoal().id == "L2:cardkey",
            "power recovery directs to master card");
      s.flags["card2"] = true;
      s.flags["confined"] = true;
      check(a.CurrentScenarioGoal().id == "generator",
            "confinement directs to generator");
      s.flags["elevator.power"] = true;
      check(a.CurrentScenarioGoal().id == "belt.panel",
            "generator directs to belt wiring");
      s.flags["belt.up"] = true;
      check(a.CurrentScenarioGoal().id == "belt.bottom",
            "lower floor directs to ascending belt");
      a.player->Teleport(s.Find("b1.start")->transform.position);
      check(a.CurrentScenarioGoal().id == "cargo.reader",
            "upper return directs to elevator reader");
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
    if (frame == 12) {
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
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};

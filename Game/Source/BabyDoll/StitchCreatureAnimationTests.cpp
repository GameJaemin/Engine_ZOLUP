// --stitch-creature-animation-test: drives StitchCreatureAnimation on the real
// Creature model (Characters.json "stitch") through the situations of the
// creature animation spec and checks which base clip / tentacle layer plays.
#include "../GameLaunch.h"
#include "Engine.h"
#include "LevelScenarioTests.h"
#include "PoseAnimatorComponent.h"
#include "StitchCreatureAnimation.h"

#include <cmath>
#include <cstdio>
#include <string>

struct StitchCreatureAnimationTests final : IApplication {
  LevelScenarioTests fixture;
  bool ran = false;
  int failures = 0;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override {
    fixture.mapPath = "Game/Content/Maps/L_1F_Exhibition.level.json";
    return fixture.OnInitialize(e);
  }
  void Check(bool ok, const std::string &label) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", label.c_str());
    std::fflush(stdout);
    if (!ok) ++failures;
  }

  struct Rig {
    PoseAnimatorComponent &animator;
    const BabyDollCharacter &character;
    StitchCreatureAnimation director;
    StitchCreatureAnimation::Input input;
    float rate = 1;
    // Advance like BabyDollApplication: decide, then step the pose.
    void Run(float seconds, float dt = 1.f / 60) {
      for (float t = 0; t < seconds - 1e-4f; t += dt) {
        input.deltaTime = dt;
        rate = director.Update(animator, character, input);
        animator.Step(dt, rate);
      }
    }
    std::string Base() const { return std::string(animator.GetClipName()); }
    std::string Layer() const { return std::string(animator.GetLayerClipName()); }
  };

  void Scenario(PoseAnimatorComponent &animator, const BabyDollCharacter &c) {
    using S = StitchState;
    using A = StitchAction;
    Check(StitchCreatureAnimation::Supports(c), "Characters.json stitch binds tentacleOut/Loop/In");
    const std::string walk(c.Clip("walk")), run(c.Clip("run")), listen(c.Clip("listen")), smash(c.Clip("smash")),
        roar(c.Clip("roar")), out(c.Clip("tentacleOut")), loop(c.Clip("tentacleLoop")), in(c.Clip("tentacleIn"));
    const float outLen = animator.GetClipDuration(out), inLen = animator.GetClipDuration(in);
    const float smashLen = animator.GetClipDuration(smash), roarLen = animator.GetClipDuration(roar);

    BabyDollCharacter noFidget = c;
    noFidget.fidgetMaxSeconds = noFidget.fidgetMinSeconds = 0;
    Rig r{animator, noFidget};
    animator.StopLayer(0);
    r.director.Reset();

    // 3-1 closed
    r.input = {S::Patrol, A::Waiting};
    r.Run(0.5f);
    const float cycleA = animator.GetCyclePosition();
    r.Run(0.5f);
    Check(r.Base() == walk && r.rate == 0 && std::abs(animator.GetCyclePosition() - cycleA) < 1e-4f,
          "standing still: Patrol_Walk pose held, no walking in place");
    Check(r.Layer().empty(), "standing still: tentacles closed (no layer)");
    r.input.action = A::Moving; r.input.locomoting = true; r.input.locomotionRate = 1.2f;
    r.Run(0.3f);
    Check(r.Base() == walk && std::abs(r.rate - 1.2f) < 1e-4f, "patrol walking: Patrol_Walk at movement speed");
    r.input.state = S::Suspicious;
    r.Run(0.3f);
    Check(r.Base() == run && r.Layer().empty(), "sound heard: Run with tentacles closed");
    r.input.locomoting = false; r.input.action = A::Listening;
    r.Run(0.3f);
    Check(r.Base() == listen && std::abs(r.rate - animator.GetClipDuration(listen) / 2.2f) < 1e-3f,
          "arrived, no heartbeat: Listen stretched to 2.2 s");
    r.input.action = A::Roaring; r.input.roarTime = 2;
    r.Run(0.5f);
    Check(r.Base() == listen && r.Layer().empty(), "AI search roar while closed: no Scream, keeps Listen (3-1)");

    // closed -> open
    r.input = {S::Chase, A::Moving, 0, true, 1.0f};
    r.Run(1.f / 60);
    Check(r.Layer() == out && r.Base() == run, "player found: Tentacle_Out layered on Run");
    r.input.state = S::Suspicious;
    r.Run(outLen * 0.5f);
    Check(r.Layer() == out, "Tentacle_Out is not interrupted when the chase drops");
    r.input.state = S::Chase;
    r.Run(outLen * 0.5f + 0.1f);
    Check(r.Layer() == loop && r.Base() == run, "after Tentacle_Out: Run + Tentacle_Loop");

    // 3-2 open: smash -> scream -> loop (table/door smash path)
    r.input.action = A::Smashing; r.input.locomoting = false;
    r.Run(1.f / 60);
    Check(r.Base() == smash && r.Layer().empty(), "attack: Smash full body, layer off");
    r.Run(1.0f);
    r.input.action = A::Roaring;
    r.Run(0.1f);
    Check(r.Base() == smash, "Smash is not interrupted by the roar that follows");
    r.Run(smashLen - 1.1f + 0.05f);
    Check(r.Base() == roar, "after Smash: Scream");
    r.input.action = A::Moving; r.input.locomoting = true;
    r.Run(roarLen + 0.2f);
    Check(r.Base() == run && (r.Layer() == out || r.Layer() == loop), "after Scream, still chasing: tentacles open again");
    r.Run(outLen + 0.1f);
    Check(r.Layer() == loop, "chase resumes with Tentacle_Loop");

    // flow 3: scream 1.5 s
    r.input.action = A::Roaring; r.input.roarTime = 1.5f;
    r.Run(1.f / 60);
    Check(r.Base() == roar && std::abs(r.rate - roarLen / 1.5f) < 0.05f, "1.5 s roar: Scream sped up to fit (x1.36 for 2.04 s)");
    r.input = {S::Patrol, A::Moving, 0, true, 1.0f};
    r.Run(roarLen / (roarLen / 1.5f) + 0.1f);
    Check(r.Base() == walk, "after the roar, chase released: back to Patrol_Walk");

    // open -> closed through Tentacle_In
    r.input = {S::Chase, A::Moving, 0, true, 1.0f};
    r.Run(outLen + 0.2f);
    Check(r.Layer() == loop, "chasing again: loop");
    r.input.state = S::Suspicious;
    r.Run(1.f / 60);
    Check(r.Layer() == in, "chase released: Tentacle_In");
    r.input.state = S::Chase;
    r.Run(inLen * 0.5f);
    Check(r.Layer() == in, "Tentacle_In is not interrupted by a new chase");
    r.Run(inLen * 0.5f + 0.1f);
    Check(r.Layer() == out, "then opens again with Tentacle_Out");
    r.input.state = S::Patrol;
    r.Run(outLen + inLen + 0.4f);
    Check(r.Layer().empty() && r.Base() == walk, "closed again on patrol");

    // scripted: radio / door knock smash from closed, scripted roar screams
    r.input = {S::Patrol, A::Smashing, 0, false, 1.0f};
    r.input.scripted = true;
    r.Run(1.f / 60);
    Check(r.Base() == smash, "scripted radio attack: Smash");
    r.Run(smashLen + 0.05f);
    Check(r.Base() == smash && animator.GetCyclePosition() < 0.2f, "door knocking keeps striking: Smash restarts");
    r.input.action = A::Roaring; r.input.roarTime = 2;
    r.Run(smashLen + 0.05f);
    Check(r.Base() == roar, "scripted / door-break roar: Scream even with tentacles closed");
    r.input.action = A::Moving; r.input.scripted = false;
    r.Run(roarLen + 0.3f);
    Check(r.Base() == walk && r.Layer().empty(), "after the scripted roar: patrol, tentacles closed");

    // catch
    r.director.PlayCatch(animator, noFidget);
    Check(r.Base() == std::string(c.Clip("catch")) && r.Layer().empty(), "catch: catch clip, layer off");

    // random idle (only while patrolling and standing still)
    BabyDollCharacter fidget = c;
    fidget.fidgetMinSeconds = fidget.fidgetMaxSeconds = 0.5f;
    Rig f{animator, fidget};
    f.director.Reset();
    animator.StopLayer(0);
    f.input = {S::Patrol, A::Moving, 0, true, 1.0f};
    f.Run(1.0f);
    Check(f.Base() == walk, "no random idle while walking (no foot sliding)");
    f.input.locomoting = false; f.input.action = A::Waiting;
    f.Run(0.1f);
    Check(f.Base() == listen || f.Base() == std::string(c.Clip("fidget")), "standing on patrol: Listen or Tentacle_Hi now and then");
    f.input.state = S::Suspicious; f.input.action = A::Moving; f.input.locomoting = true;
    f.Run(0.1f);
    Check(f.Base() == run, "sound interrupts the random idle at once: Run");
  }

  // The 1F radio cutscene as authored (TRG01_04 tail): Stitch strikes the
  // radio with Smash, the radio breaks at the strike, then he patrols.
  void RadioScene(BabyDollApplication &a) {
    auto &sc = *a.levelScenario;
    const auto *radio = sc.Find("radio.target");
    Check(radio != nullptr, "1F has radio.target");
    if (!radio) return;
    a.paused = false;
    a.TeleportForTest(radio->transform.position + Vector3{0, 0, 600});
    sc.runs.push_back({"radio.anim.test", {"spawn|monster.1", "attack|radio.target", "wait|0.8",
                                           "break|radio.target", "wait|0.7", "patrol|1f.hall"}});
    a.brain->Reset(radio->transform.position + Vector3{0, 0, 120});
    const std::string smash(a.stitchCharacter.Clip("smash"));
    bool smashed = false, brokenDuringSmash = false, smashBeforeBreak = false;
    for (int frame = 0; frame < 60 * 3; ++frame) {
      a.Simulate({}, 1.f / 60);
      a.Present(1.f / 60);
      const bool broken = sc.Flag("broken:radio.target");
      const bool playing = a.animator->GetClipName() == smash;
      smashed = smashed || playing;
      if (playing && !broken) smashBeforeBreak = true;
      if (playing && broken) brokenDuringSmash = true;
    }
    Check(smashed && smashBeforeBreak, "radio scene: Stitch plays Smash before the radio breaks");
    Check(brokenDuringSmash && sc.Flag("broken:radio.target"), "radio scene: the radio breaks during the Smash strike");
    Check(!sc.scriptMonster && a.brain->GetState() == StitchState::Patrol, "radio scene: then he patrols on his own AI");
  }

  void OnUpdate(const InputState &, float) override {
    auto *map = PrototypeMap::active;
    if (!map) return;
    map->Prepare();
    if (!map->IsReady()) throw std::runtime_error("1F map failed");
    if (ran) return;
    ran = true;
    auto &a = *map->GetSession();
    if (!a.animator) throw std::runtime_error("no Stitch animator");
    Scenario(*a.animator, a.stitchCharacter);
    RadioScene(a);
    std::printf("StitchCreatureAnimation: %d failure(s)\n", failures);
    std::fflush(stdout);
    if (failures) throw std::runtime_error("StitchCreatureAnimation tests failed");
    fixture.engine->RequestExit();
  }
  void OnGui() override {}
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};

int GameLaunch::RunStitchCreatureAnimationTests(Engine &engine) {
  StitchCreatureAnimationTests app;
  try { return engine.Run(app); }
  catch (...) { app.OnShutdown(); throw; }
}

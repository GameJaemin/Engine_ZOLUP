#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "ContentAuthoringTests.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"
#include "PoseAnimatorComponent.h"
#include "World.h"
#include <limits>

void ContentAuthoringTests::CheckPushOutRootMotion(BabyDollApplication &a) {
  const auto model = AssetManager::Get().LoadModel(a.playerCharacter.modelPath);
  Check(bool(model), "push-out uses the actual configured player model");
  World fixture;
  auto *actor = fixture.CreateGameObject("root motion fixture", {});
  auto *output = static_cast<AnimationComponent *>(
      actor->AddComponent(std::make_unique<AnimationComponent>()));
  auto *animator = static_cast<PoseAnimatorComponent *>(
      actor->AddComponent(std::make_unique<PoseAnimatorComponent>()));
  output->SetModel(model);
  Check(animator->Initialize(model, *output),
        "push-out root motion initializes on the actual Doll asset");
  const auto name = a.playerCharacter.Clip("hideExit");
  const auto begin = animator->RootMotionProgress(name, 0);
  const auto end = animator->RootMotionProgress(name, 1);
  const auto middle = animator->RootMotionProgress(name, .2f);
  Check(begin && end && middle && *begin == 0 && *end == 1 && *middle > .1f &&
            *middle < .9f,
        "Hide_PushOut root translation supplies its authored travel curve");
  Check(!animator->RootMotionProgress("missing clip", .5f) &&
            !animator->RootMotionProgress(
                name, std::numeric_limits<float>::quiet_NaN()),
        "missing root-motion data falls back without invalid positions");
  std::size_t root = 0;
  while (root < model->sceneNodes.size() &&
         model->sceneNodes[root].name != "root")
    ++root;
  Check(root < model->sceneNodes.size(), "Doll root-motion node exists");
  animator->Play(name, 0, false, false, true);
  animator->Step(animator->GetCurrentClipDuration() * .2f);
  const auto rest = model->sceneNodes[root].localTransform.position;
  Check((output->GetPose()[root].position - rest).Length() > 1.f,
        "unextracted push-out animation contains actual root travel");
  animator->SetRootMotionInPlace(true);
  animator->Step(0);
  Check((output->GetPose()[root].position - rest).Length() < .001f,
        "extracting push-out root motion prevents double movement of the "
        "rendered doll");
}

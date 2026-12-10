#include "PrototypeMapViewport.h"
#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/ExponentialHeightFogComponent.h"
#include "Component/LightComponent.h"
#include "Component/ParticleSystemComponent.h"
#include "Component/ReflectionCaptureComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/StaticMeshComponent.h"
#include "GameObject.h"
#include "PrototypeMapComponent.h"
#include "Renderer/RenderScene.h"
#include "World.h"
#include "WorldContext.h"
#include <set>
namespace {
template <class T> struct References {
  std::set<T *> values;
  void Sync(RenderScene &scene, const std::set<T *> &next,
            void (RenderScene::*add)(T *), void (RenderScene::*remove)(T *)) {
    for (auto *p : values)
      if (!next.contains(p))
        (scene.*remove)(p);
    for (auto *p : next)
      if (!values.contains(p))
        (scene.*add)(p);
    values = next;
  }
};
} // namespace
struct PrototypeMapViewport::Impl {
  WorldContext context;
  References<StaticMeshComponent> meshes;
  References<LightComponent> lights;
  References<SkyboxComponent> sky;
  References<SkyLightComponent> ibl;
  References<ReflectionCaptureComponent> reflections;
  References<ExponentialHeightFogComponent> fog;
  References<ParticleSystemComponent> particles;
  References<SceneCapture2DComponent> captures;
  Impl() {
    context.SetWorld(std::make_unique<World>());
    context.SetRunning(false);
  }
  void Sync(World *source, SceneCapture2DComponent *runner) {
    std::set<StaticMeshComponent *> m;
    std::set<LightComponent *> l;
    std::set<SkyboxComponent *> s;
    std::set<SkyLightComponent *> i;
    std::set<ReflectionCaptureComponent *> r;
    std::set<ExponentialHeightFogComponent *> f;
    std::set<ParticleSystemComponent *> p;
    std::set<SceneCapture2DComponent *> c;
    if (source)
      for (const auto &object : source->GetGameObjects())
        for (const auto &component : object->GetComponents()) {
          auto *v = component.get();
          if (auto *x = dynamic_cast<StaticMeshComponent *>(v))
            m.insert(x);
          if (auto *x = dynamic_cast<LightComponent *>(v))
            l.insert(x);
          if (auto *x = dynamic_cast<SkyboxComponent *>(v))
            s.insert(x);
          if (auto *x = dynamic_cast<SkyLightComponent *>(v))
            i.insert(x);
          if (auto *x = dynamic_cast<ReflectionCaptureComponent *>(v))
            r.insert(x);
          if (auto *x = dynamic_cast<ExponentialHeightFogComponent *>(v))
            f.insert(x);
          if (auto *x = dynamic_cast<ParticleSystemComponent *>(v))
            p.insert(x);
          if (auto *x = dynamic_cast<SceneCapture2DComponent *>(v);
              x && x != runner)
            c.insert(x);
        }
    auto &scene = context.GetWorld()->GetRenderScene();
    meshes.Sync(scene, m, &RenderScene::AddStaticMeshComponent,
                &RenderScene::RemoveStaticMeshComponent);
    lights.Sync(scene, l, &RenderScene::AddLightComponent,
                &RenderScene::RemoveLightComponent);
    sky.Sync(scene, s, &RenderScene::AddSkyboxComponent,
             &RenderScene::RemoveSkyboxComponent);
    ibl.Sync(scene, i, &RenderScene::AddSkyLightComponent,
             &RenderScene::RemoveSkyLightComponent);
    reflections.Sync(scene, r, &RenderScene::AddReflectionCaptureComponent,
                     &RenderScene::RemoveReflectionCaptureComponent);
    fog.Sync(scene, f, &RenderScene::AddExponentialHeightFogComponent,
             &RenderScene::RemoveExponentialHeightFogComponent);
    particles.Sync(scene, p, &RenderScene::AddParticleSystemComponent,
                   &RenderScene::RemoveParticleSystemComponent);
    captures.Sync(scene, c, &RenderScene::AddSceneCaptureComponent,
                  &RenderScene::RemoveSceneCaptureComponent);
  }
};
PrototypeMapViewport::PrototypeMapViewport() : impl(std::make_unique<Impl>()) {
  SetWorldContext(&impl->context);
}
PrototypeMapViewport::~PrototypeMapViewport() { ClearCaptures(); }
void PrototypeMapViewport::ClearCaptures() { impl->Sync(nullptr, nullptr); }
void PrototypeMapViewport::PreparePresentation() {
  if (auto *runner = PrototypeMap::active; runner && runner->IsReady())
    runner->GetGameObject()
        ->GetWorld()
        .GetRenderScene()
        .RemoveSceneCaptureComponent(runner);
}
bool PrototypeMapViewport::BuildSceneView(SceneView &view) {
  auto *runner = PrototypeMap::active;
  if (!runner || !runner->IsReady()) {
    ClearCaptures();
    return false;
  }
  auto *owner = runner->GetGameObject();
  auto *camera = owner->GetComponent<CameraComponent>();
  if (!camera || !camera->GetCameraViewInfo(view.camera))
    return false;
  PreparePresentation();
  impl->Sync(&owner->GetWorld(), runner);
  SetRenderTarget(directWindowOutput ? nullptr : &runner->GetRenderTarget());
  if (auto *app = runner->GetSession()) {
    app->SetWidgetWorld(impl->context.GetWorld());
    // The mirror scene registers the game World's own mesh components, so
    // outline keys taken from that World match what this view draws.
    app->interactionHighlight.AppendTo(owner->GetWorld(), view.debugDraws);
  }
  view.saturation = camera->GetSaturation();
  view.postProcessPasses = camera->MakePostProcessPasses();
  return true;
}

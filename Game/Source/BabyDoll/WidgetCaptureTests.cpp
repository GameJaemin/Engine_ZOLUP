#include "WidgetCaptureTests.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Engine.h"
#include "LevelScenarioTests.h"
#include "PlayerUi.h"
#include "PoseAnimatorComponent.h"
#include "UI/Geometry.h"
#include "UI/WidgetLayer.h"
#include <cstdio>
#include <wincodec.h>
#include <wrl/client.h>
#pragma comment(lib, "windowscodecs.lib")
namespace {
void Png(const std::filesystem::path &path, const std::vector<std::byte> &rgba,
         unsigned width, unsigned height) {
  using Microsoft::WRL::ComPtr;
  ComPtr<IWICImagingFactory> factory;
  HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
  if (FAILED(hr))
    throw std::runtime_error("WIC factory");
  ComPtr<IWICStream> stream;
  factory->CreateStream(&stream);
  if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)))
    throw std::runtime_error("PNG stream");
  ComPtr<IWICBitmapEncoder> encoder;
  factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
  encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
  ComPtr<IWICBitmapFrameEncode> frame;
  encoder->CreateNewFrame(&frame, nullptr);
  frame->Initialize(nullptr);
  frame->SetSize(width, height);
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  frame->SetPixelFormat(&format);
  auto bgra = rgba;
  for (size_t i = 0; i + 3 < bgra.size(); i += 4)
    std::swap(bgra[i], bgra[i + 2]);
  if (FAILED(frame->WritePixels(height, width * 4, UINT(bgra.size()),
                                reinterpret_cast<BYTE *>(bgra.data()))) ||
      FAILED(frame->Commit()) || FAILED(encoder->Commit()))
    throw std::runtime_error("PNG encode");
}
constexpr const char *Names[]{"title",         "start_transition",
                              "play",          "prompt_gray",
                              "prompt_active", "hiding",
                              "radio",         "esc",
                              "settings",      "map",
                              "respawn",       "clear",
                              "key_settings", "ring_dashed", "ring_soft", "ring_dots"};
constexpr unsigned Widths[]{1920, 1280, 2560}, Heights[]{1080, 720, 1440};
} // namespace
struct WidgetCaptureTests::Impl {
  LevelScenarioTests fixture;
  int shot = 0, resolution = 0, frame = 0;
  bool requested = false;
  Vector3 spawn;
  size_t objects = 0;
};
WidgetCaptureTests::WidgetCaptureTests() : impl(std::make_unique<Impl>()) {}
WidgetCaptureTests::~WidgetCaptureTests() = default;
bool WidgetCaptureTests::OnInitialize(Engine &e) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  return impl->fixture.OnInitialize(e);
}
void WidgetCaptureTests::OnUpdate(const InputState &, float) {
  auto &t = *impl;
  auto *c = PrototypeMap::active;
  if (!c)
    return;
  c->Prepare();
  LevelScenarioTests::Check(c->IsReady(), "widget capture map starts");
  auto &a = *c->GetSession();
  auto &s = *a.levelScenario;
  InputState empty;
  if (t.frame == 0) {
    if (t.objects == 0) {
      t.spawn = a.player->GetPosition();
      t.objects = a.world->GetGameObjects().size();
    }
    a.HandleWidgetMenu(empty, 0);
    c->SetWidth(Widths[t.resolution]);
    c->SetHeight(Heights[t.resolution]);
    a.player->Teleport(t.spawn);
    a.player->SetMode(PlayerMode::Moving);
    a.player->RequireFirstFoot(0);
    a.occupiedTable = -1;
    a.paused = false;
    a.captured = true;
    a.scenarioEscMenu = false;
    a.respawnWaiting = false;
    a.progress.stage = EscapeStage::FindKey;
    s.time = 20;
    s.cut = 0;
    s.readID.clear();
    s.mini = {};
    s.radioSay.clear();
    s.subtitle.clear();
    a.toastTime = 0;
    a.playerUi->transition = 0;
    a.playerUi->screen = 0;
    if (t.shot == 0) {
      s.time = 0;
      a.paused = true;
      a.captured = false;
    }
    if (t.shot == 1) {
      s.time = 1;
      a.playerUi->transitionDuration = 1.8f;
      a.playerUi->transition = .9f;
      a.playerUi->transitionFrom = a.camera->GetGameObject()
                                       ->GetComponent<TransformComponent>()
                                       ->GetWorldTransform();
    }
    if (t.shot == 5) {
      for (size_t i = 0; i < a.tables.size(); ++i)
        if (a.tables[i]) {
          a.occupiedTable = int(i);
          a.player->Teleport(a.tables[i]->center);
          a.player->SetMode(PlayerMode::Hidden);
          break;
        }
    }
    if (t.shot == 6) {
      s.radioSay = "거기 누구 있어요?\n아직 이곳에 남아 있어요.\n조용히 문을 "
                   "열어 주세요.";
      s.radioSayID = "radio.target";
      s.radioSaySince = s.time - 3;
    }
    if (t.shot == 7 || t.shot == 8) {
      a.captured = false;
      a.scenarioEscMenu = true;
    }
    if (t.shot == 8)
      a.playerUi->screen = 1;
    if (t.shot == 9) {
      for (const auto &[id, item] : s.authored)
        if (item->role == "room") {
          s.readID = id;
          s.mini.mode = "map";
          break;
        }
    }
    if (t.shot == 10)
      a.respawnWaiting = true;
    if (t.shot == 11) {
      a.progress.stage = EscapeStage::Cleared;
      a.captured = false;
      a.paused = true;
      a.clearTime = 125;
      a.deaths = 3;
    }
    if (t.shot == 12) {
      a.captured = false;
      a.scenarioEscMenu = true;
      a.playerUi->screen = 3;
      a.playerUi->selected = GameKeyBindings::Count;
      a.playerUi->bindings.Assign(GameKeyBindings::LeftFoot, Key::K);
    }
    // Match a real Start/teleport: each view begins with its own camera pivot.
    if (t.shot != 0)
      a.orbit->Reset(a.player->GetPosition() +
                         Vector3{0, a.config.cameraAimHeight, 0},
                     a.playerStartYaw, a.config);
    if (t.shot >= 2)
      a.playerWakeRemaining = 0;
    // Capture the settled hiding/respawn pose rather than the first crossfade
    // frame.
    if (t.shot == 0 || t.shot == 5 || t.shot == 10)
      for (int poseFrame = 0; poseFrame < 180; ++poseFrame)
        a.PresentPlayerCharacter(1.f / 60, 0);
  }
  a.previousPlayerPosition = a.player->GetPosition();
  a.previousPlayerYaw = a.player->GetYaw();
  const float poseBefore =
      a.playerAnimator ? a.playerAnimator->GetCyclePosition() : 0;
  a.Present(.016f);
  if (t.shot >= 13) {
    a.playerUi->soundRingOcclusion = t.shot - 13;
    a.soundRadius = 400;
    a.Present(0);
    auto *cameraPose = a.camera->GetGameObject()->GetComponent<TransformComponent>();
    cameraPose->SetPosition(t.spawn + Vector3{0, 380, -650});
    cameraPose->SetRotation({28, 0, 0});
  }
  if (t.shot == 0 && a.playerAnimator)
    LevelScenarioTests::Check(
        a.playerAnimator->GetCyclePosition() > poseBefore,
        "title doll pose animates while the gameplay clock is paused");
  a.PresentScenarioCamera();
  a.UpdateWidgetHud(.2f);
  a.UpdateWidgetModals(empty, 0);
  a.UpdateWidgetMenus(empty, 0);
  a.UpdateInteractionPrompt();
  if (t.shot == 3 || t.shot == 4) {
    InteractionPromptState p;
    p.interact = true;
    p.interactKey = Key::T;
    p.interactAction = t.shot == 3 ? "Lv.01 카드키 필요" : "문 열기";
    p.interactActive = t.shot == 4;
    // 활성 안내는 대상 옆(대상 오른쪽 40 px)에 붙는다.
    if (t.shot == 4)
      p.interactAnchor = Vector2{1100, 560};
    a.interactionPrompt.Update(a.GetWidgetWorld(), p);
  }
  auto *transform = c->GetGameObject()->GetComponent<TransformComponent>();
  transform->SetTransform(a.camera->GetGameObject()
                              ->GetComponent<TransformComponent>()
                              ->GetWorldTransform());
  c->GetGameObject()->GetComponent<CameraComponent>()->SetVerticalFovDegrees(
      a.camera->GetVerticalFovDegrees());
  auto *outputCamera = c->GetGameObject()->GetComponent<CameraComponent>();
  outputCamera->SetClipDistances(a.camera->GetNearClipDistance(), a.camera->GetFarClipDistance());
  if (const auto request = a.GetRenderRequest()) {
    const auto &passes = request->postProcessPasses;
    outputCamera->SetPostProcessShaderPath(passes.empty() ? "" : passes.front().shaderPath);
    outputCamera->SetPostProcessParameters(passes.empty() ? std::vector<float>{} : passes.front().parameters);
  }
  // Layout the real engine widgets at every requested resolution and reject
  // overflow.
  const float scale = Widths[t.resolution] / 1920.f;
  auto &layer = a.GetWidgetWorld()->GetWidgetLayer();
  layer.Layout(Geometry::MakeRoot({1920, 1080}, {scale, {}}));
  WidgetDrawList list;
  layer.Paint(list);
  bool inside = true;
  for (const auto &e : list)
    if (e.alpha > .01f)
      inside = inside && e.position.x >= -1 && e.position.y >= -1 &&
               e.position.x + e.size.x <= Widths[t.resolution] + 1 &&
               e.position.y + e.size.y <= Heights[t.resolution] + 1;
  LevelScenarioTests::Check(inside, "widget elements stay inside the viewport");
  if (++t.frame == 7) {
    Hakko::DataHub::RTB_ReadbackTexture request{};
    request.texId = c->GetRenderTarget().FindTextureID();
    Hakko::DataHub::SendRTB(request);
    t.requested = true;
  }
  if (t.requested)
    for (const auto &r : Hakko::DataHub::ReadbackResultList)
      if (r.texId == c->GetRenderTarget().FindTextureID() &&
          r.rawData.size() ==
              size_t(Widths[t.resolution]) * Heights[t.resolution] * 4) {
        std::filesystem::path path;
        Paths::GetAbsolutePath(
            "Intermediate/UIUXV5/" + std::string(Names[t.shot]) + "_" +
                std::to_string(Widths[t.resolution]) + ".png",
            path);
        std::filesystem::create_directories(path.parent_path());
        Png(path, r.rawData, Widths[t.resolution], Heights[t.resolution]);
        std::printf("[PASS] screenshot %s\n", path.string().c_str());
        t.requested = false;
        t.frame = 0;
        if (++t.shot == int(std::size(Names))) {
          t.shot = 0;
          if (++t.resolution == 3) {
            LevelScenarioTests::Check(
                a.world->GetGameObjects().size() == t.objects,
                "widget views never spawn gameplay actors");
            t.fixture.engine->RequestExit();
          }
        }
        break;
      }
  if (t.frame > 180)
    throw std::runtime_error("widget readback timeout");
}
void WidgetCaptureTests::OnGui() {}
void WidgetCaptureTests::OnShutdown() noexcept {
  impl->fixture.OnShutdown();
  CoUninitialize();
}

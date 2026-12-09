#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "ContentAuthoringTests.h"
#include "HandInventoryComponent.h"
#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include <functional>

void ContentAuthoringTests::CheckCrawlInteractions(BabyDollApplication &a) {
  auto gameplay = std::move(a.contentScene->gameplay);
  auto sensors = std::move(a.interactionOverlaps);
  auto tables = std::move(a.tables);
  auto links = std::move(a.traversal->links);
  const auto traversal = a.traversal->CaptureNetwork();
  const auto inventory = a.inventory->Capture();
  const auto position = a.player->GetPosition();
  const auto mode = a.player->GetMode();
  auto space = a.space;
  const auto latch = a.interactionLatch;
  const bool gate = a.doorEnabled;
  auto *camera = a.camera->GetGameObject()->GetComponent<TransformComponent>();
  const auto view = camera->GetTransform();
  struct Restore {
    std::function<void()> run;
    ~Restore() { run(); }
  } restore{[&] {
    a.contentScene->gameplay = std::move(gameplay);
    a.interactionOverlaps = std::move(sensors);
    a.tables = std::move(tables);
    a.traversal->links = std::move(links);
    a.traversal->ApplyNetwork(traversal);
    a.inventory->Restore(inventory);
    a.player->Teleport(position);
    a.player->SetMode(mode);
    a.space = std::move(space);
    a.interactionLatch = latch;
    a.doorEnabled = gate;
    camera->SetTransform(view);
  }};
  const auto yawOf = [](const Vector3 &d) {
    return std::atan2(d.x, d.z) * 57.2957795f;
  };
  // Real authored passages: every collision-safe standing point inside the
  // placed trigger box is an entry while looking the way the crawl goes, and
  // never while looking back the way the player came.
  a.doorEnabled = false;
  a.inventory->Restore({0, 0});
  a.traversal->links = links;
  a.traversal->ApplyNetwork({});
  int nativePassages = 0, nativeSideProbes = 0;
  for (const auto &binding : gameplay) {
    const int index = binding.traversal;
    if (index < 0 || index >= int(links.size()) ||
        links[index].kind != TraversalKind::Crawl)
      continue;
    ++nativePassages;
    auto native = binding;
    native.traversal = 0;
    a.contentScene->gameplay = {native};
    const auto &link = links[index];
    a.traversal->links = {link};
    for (bool reverse : {false, true}) {
      const auto entry = reverse ? link.end : link.start;
      Vector3 inward = reverse ? link.start - link.end : link.end - link.start;
      inward.y = 0;
      inward = inward / (std::max)(inward.Length(), .001f);
      const Vector3 side{-inward.z, 0, inward.x};
      for (float lateral : {-60.f, -30.f, 0.f, 30.f, 60.f})
        for (float out : {0.f, 25.f}) {
          const auto p = entry + side * lateral - inward * out;
          const auto ground = a.space.GroundHeight(p, p.y);
          if (!ground || std::abs(*ground - p.y) > 2 ||
              !a.space.IsFree(p, a.config.playerRadius, a.config.playerHeight) ||
              !InteractionVolumes::Contains(native.item, p))
            continue;
          a.player->SetMode(PlayerMode::Moving);
          a.player->Teleport(p);
          if (!a.traversal->CanBegin(0, *a.player, a.config, &a.space))
            continue;
          for (bool away : {false, true}) {
            Transform t;
            t.position = p + Vector3{0, 160, 0};
            t.rotation = Quaternion::CreateFromEulerAngles(
                {0, yawOf(inward) + (away ? 180.f : 0.f), 0});
            camera->SetTransform(t);
            a.interactionLatch = {};
            const auto selected = a.SelectV4Interaction();
            const bool picked =
                selected.kind == BabyDollApplication::InteractionKind::Traversal &&
                selected.index == 0;
            Check(away ? !picked : picked,
                  away ? "authored passage is not entered while looking back"
                       : "authored passage trigger accepts a standing point "
                         "beside or against its mouth, looking along it");
          }
          ++nativeSideProbes;
        }
    }
  }
  std::printf(
      "[native-crawl] %d authored passages, %d collision-safe side probes\n",
      nativePassages, nativeSideProbes);
  Check(nativePassages == 0 || nativeSideProbes > 0,
        "native crawl geometry has usable side-entry probes");
  a.space = {};
  a.doorEnabled = false;
  a.inventory->Restore({0, 0});
  TraversalLink passage;
  passage.kind = TraversalKind::Crawl;
  passage.start = {0, 0, 0};
  passage.end = {0, 0, 200};
  passage.width = 100;
  a.traversal->links = {passage};
  a.traversal->ApplyNetwork({});
  // Automatic trigger: entry/exit and a zero-size body, plus the side margin.
  ContentGameplayBinding mouth;
  mouth.item.id = "test.crawl";
  mouth.item.behavior = ContentBehavior::Passage;
  mouth.item.entryPoint = passage.start;
  mouth.item.exitPoint = passage.end;
  mouth.item.halfExtents = {1, 150, 1};
  mouth.traversal = 0;
  const float margin = InteractionVolumes::PassageMargin;
  ContentGameplayBinding toy;
  toy.item.id = "test.toy";
  toy.item.behavior = ContentBehavior::Lure;
  toy.item.transform.position = {0, 0, -10};
  toy.item.interactionBoxHalf = {150, 150, 150};
  auto radio = toy;
  radio.item.id = "test.radio";
  radio.item.transform.position = {30, 0, -10};
  radio.item.role = "radio";
  a.contentScene->gameplay = {mouth, toy, radio};
  const auto look = [&](float pitch, float yaw) {
    Transform t;
    t.position = a.player->GetPosition() + Vector3{0, 180, -250};
    t.rotation = Quaternion::CreateFromEulerAngles({pitch, yaw, 0});
    camera->SetTransform(t);
  };
  // Both mouths behave the same: the side the player stands on picks the
  // mouth, and the view must point toward the other one.
  for (float end : {0.f, 200.f})
    for (float side : {-(margin - 1), -15.f, 0.f, 15.f, margin - 1})
      for (float out : {0.f, margin - 5})
        for (float yaw : {0.f, 90.f, 180.f, 270.f}) {
          a.player->SetMode(PlayerMode::Moving);
          a.player->Teleport({side, 0, end + (end == 0 ? -out : out)});
          a.interactionLatch = {};
          look(0, yaw);
          const bool along = end == 0 ? yaw == 0.f : yaw == 180.f;
          const auto target = a.SelectV4Interaction();
          Check((target.kind == BabyDollApplication::InteractionKind::Traversal) ==
                    along,
                along ? "crawl mouth works pressed against or beside either "
                        "entrance while looking along the passage"
                      : "crawl mouth is not offered while looking elsewhere");
          Check(a.traversal->CanBegin(0, *a.player, a.config, &a.space),
                "a player inside the trigger can actually enter");
        }
  // Beside the passage body, not at a mouth: still inside its trigger.
  for (bool second : {false, true}) {
    a.player->SetMode(PlayerMode::Moving);
    a.player->Teleport({margin - 1, 0, second ? 120.f : 80.f});
    a.interactionLatch = {};
    look(0, second ? 180.f : 0.f);
    Check(a.SelectV4Interaction().kind ==
              BabyDollApplication::InteractionKind::Traversal,
          "standing beside the passage body offers it toward the far mouth");
    const float startZ = second ? 120.f : 80.f;
    Check(a.traversal->Begin(0, *a.player, a.config, &a.space) &&
              std::abs(a.player->GetPosition().x) < .01f &&
              std::abs(a.player->GetPosition().z - startZ) <=
                  a.config.playerRadius + 1 &&
              a.traversal->GetLink() &&
              a.traversal->CaptureNetwork().reverse == second,
          "entering from beside the body starts on the passage line beside the "
          "player, crawling toward the far mouth");
    a.traversal->ApplyNetwork({});
  }
  a.player->SetMode(PlayerMode::Moving);
  a.player->Teleport({0, 0, -25});
  for (int n = 0; n < 20; ++n) {
    look(0, n % 2 ? .1f : -.1f);
    Check(a.SelectV4Interaction().kind ==
              BabyDollApplication::InteractionKind::Traversal,
          "small view changes never flicker between the passage and nearby "
          "floor bait");
  }
  // Looking directly down at a same-side item deliberately yields to pickup.
  Transform down;
  down.position = {0, 180, -120};
  down.rotation = Quaternion::CreateFromEulerAngles({58.5704f, 0, 0});
  camera->SetTransform(down);
  const auto pickup = a.SelectV4Interaction();
  Check(pickup.kind == BabyDollApplication::InteractionKind::Authored &&
            pickup.index == 1,
        "deliberately looking down can pick up the toy below a usable crawl "
        "entrance");
  down.position = a.player->GetPosition() + Vector3{0, 170, -20};
  down.rotation = Quaternion::CreateFromEulerAngles({60, 0, 0});
  camera->SetTransform(down);
  const auto closePickup = a.SelectV4Interaction();
  Check(closePickup.kind == BabyDollApplication::InteractionKind::Authored &&
            closePickup.index == 1,
        "looking down at floor loot still works when a wall has retracted the "
        "camera");
  auto far = toy;
  far.item.id = "test.far";
  far.item.transform.position = {0, 0, 220};
  far.item.entryPoint = {
      0, 0,
      -250}; // An incorrect/oversized aim point must not bypass the barrier.
  far.item.interactionBoxHalf = {350, 150, 350};
  a.contentScene->gameplay = {mouth, far};
  a.interactionLatch = {};
  look(0, 0);
  Check(a.SelectV4Interaction().kind ==
            BabyDollApplication::InteractionKind::Traversal,
        "far-side object is excluded even when its interaction point reaches "
        "through the passage");
  a.contentScene->gameplay = {mouth};
  a.player->Teleport({margin + 40, 0, 0});
  a.interactionLatch = {};
  look(0, 0);
  Check(a.SelectV4Interaction().kind !=
            BabyDollApplication::InteractionKind::Traversal,
        "outside the passage trigger box the passage is never offered");
  // An authored (resized) trigger replaces the automatic one.
  auto authored = mouth;
  authored.item.interactionBoxCenter = {0, 0, -100};
  authored.item.interactionBoxHalf = {100, 100, 100};
  a.contentScene->gameplay = {authored};
  a.player->Teleport({margin + 40, 0, -150});
  a.interactionLatch = {};
  look(0, 0);
  Check(a.SelectV4Interaction().kind ==
            BabyDollApplication::InteractionKind::Traversal,
        "a resized passage trigger box extends the reach");
  auto adjacent = passage;
  adjacent.start.x = 50;
  adjacent.end.x = 50;
  auto adjacentMouth = mouth;
  adjacentMouth.traversal = 1;
  adjacentMouth.item.id = "test.adjacent";
  adjacentMouth.item.transform.position.x = 50;
  a.traversal->links = {passage, adjacent};
  a.contentScene->gameplay = {mouth, adjacentMouth};
  a.player->Teleport({28, 0, -15});
  a.interactionLatch = {};
  look(0, 0);
  const auto nearer = a.SelectV4Interaction();
  Check(nearer.kind == BabyDollApplication::InteractionKind::Traversal &&
            nearer.index == 1,
        "overlapping passage triggers prefer the nearer mouth");
  a.traversal->links = {passage};
  a.contentScene->gameplay = {mouth};
  a.player->Teleport({0, 0, -25});
  a.interactionLatch = {};
  look(0, 180);
  Check(a.SelectV4Interaction().kind !=
            BabyDollApplication::InteractionKind::Traversal,
        "inside the trigger looking away does not capture the interaction key");
  look(0, 0);
  Check(a.SelectV4Interaction().kind ==
            BabyDollApplication::InteractionKind::Traversal,
        "inside the trigger looking into the passage permits entry");
  Check(a.traversal->Begin(0, *a.player, a.config, &a.space) &&
            a.traversal->IsActive(),
        "chosen crawl target executes the normal traversal Begin path");
}

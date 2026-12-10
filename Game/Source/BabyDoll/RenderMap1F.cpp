#include "RenderMap1F.h"

#include "AssetManager.h"
#include "Component/LightComponent.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Engine.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/Material.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "Scene/LevelLoader.h"
#include "World.h"
#include "WorldContext.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace {
void Check(bool ok, const std::string &text) {
  std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text.c_str());
  std::fflush(stdout);
  if (!ok)
    throw std::runtime_error(text);
}

// Nearest prefab instance root at or above o (o itself counts).
GameObject *InstanceRoot(GameObject *o) {
  for (; o; o = o->GetParent())
    if (o->GetComponent<PrefabInstanceComponent>())
      return o;
  return nullptr;
}
} // namespace

void RenderMap1F::OnShutdown() noexcept { PrototypeMap::host = nullptr; }

bool RenderMap1F::OnInitialize(Engine &e) {
  PrototypeMap::host = &e;
  switch (mode) {
  case Mode::Dump:
    return Dump(e);
  }
  return false;
}

bool RenderMap1F::Dump(Engine &e) {
  std::filesystem::path path, out;
  Check(Paths::GetAbsolutePath(level, path), "level path " + level);
  Check(Paths::GetAbsolutePath("Saved/RenderMapDump.tsv", out), "output path");
  auto &c = e.CreateWorldContext();
  c.SetWorld(std::make_unique<::World>());
  c.SetRunning(false);
  ::World &world = *c.GetWorld();
  Check(LoadLevel(path, world).has_value(), "load " + level);

  std::filesystem::create_directories(out.parent_path());
  std::ofstream file(out, std::ios::binary);
  file << "id\tname\tparent\tinstanceRoot\tinstancePrefab\tkind\tpx\tpy\tpz\tminx\tminy\tminz\tmaxx\tmaxy\tmaxz\tmesh\tqx\tqy\tqz\tqw\tsx\tsy\tsz\tmaterials\tparentID\trootID\tlminx\tlminy\tlminz\tlmaxx\tlmaxy\tlmaxz\n";
  std::size_t count = 0;
  for (const auto &holder : world.GetGameObjects()) {
    GameObject *o = holder.get();
    if (o->IsPendingDestroy())
      continue;
    const Matrix4x4 m = o->GetComponent<TransformComponent>()->GetWorldMatrix();
    const Vector3 at = m.TransformPoint({});
    std::string kind, meshPath, materialPaths;
    constexpr float big = (std::numeric_limits<float>::max)();
    Vector3 lo{big, big, big}, hi{-big, -big, -big}, llo{big, big, big}, lhi{-big, -big, -big};
    for (const auto &component : o->GetComponents()) {
      if (auto *mesh = dynamic_cast<StaticMeshComponent *>(component.get())) {
        if (!mesh->GetStaticMesh())
          continue;
        kind += "mesh,";
        meshPath = mesh->GetStaticMesh()->GetPath();
        for (std::size_t slot = 0; slot < mesh->GetMaterialSlotCount(); ++slot) {
          const auto &material = mesh->GetActiveMaterial(slot);
          materialPaths += (material ? material->GetPath() : std::string()) + ";";
        }
        for (const auto &v : mesh->GetStaticMesh()->vertices) {
          const Vector3 &q = v.position;
          llo = {(std::min)(llo.x, q.x), (std::min)(llo.y, q.y), (std::min)(llo.z, q.z)};
          lhi = {(std::max)(lhi.x, q.x), (std::max)(lhi.y, q.y), (std::max)(lhi.z, q.z)};
          const Vector3 p = m.TransformPoint(v.position);
          lo = {(std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z)};
          hi = {(std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z)};
        }
      } else if (dynamic_cast<LightComponent *>(component.get()))
        kind += "light,";
      else if (dynamic_cast<PrototypePlacementComponent *>(component.get()))
        kind += "placement:" + static_cast<PrototypePlacementComponent *>(component.get())->item.role + ",";
    }
    if (lo.x > hi.x) {
      lo = hi = at;
      llo = lhi = {};
    }
    GameObject *root = InstanceRoot(o);
    std::string prefab;
    if (root)
      prefab = root->GetComponent<PrefabInstanceComponent>()->GetPrefabPath();
    file << o->GetObjectID().ToString() << '\t' << o->GetName() << '\t'
         << (o->GetParent() ? o->GetParent()->GetName() : std::string()) << '\t'
         << (root ? root->GetName() : std::string()) << '\t' << prefab << '\t' << kind << '\t' << at.x << '\t'
         << at.y << '\t' << at.z << '\t' << lo.x << '\t' << lo.y << '\t' << lo.z << '\t' << hi.x << '\t' << hi.y
         << '\t' << hi.z << '\t' << meshPath;
    const Transform w = o->GetComponent<TransformComponent>()->GetWorldTransform();
    file << '\t' << w.rotation.x << '\t' << w.rotation.y << '\t' << w.rotation.z << '\t' << w.rotation.w << '\t'
         << w.scale.x << '\t' << w.scale.y << '\t' << w.scale.z << '\t' << materialPaths << '\t'
         << (o->GetParent() ? o->GetParent()->GetObjectID().ToString() : std::string()) << '\t'
         << (root ? root->GetObjectID().ToString() : std::string()) << '\t' << llo.x << '\t' << llo.y << '\t'
         << llo.z << '\t' << lhi.x << '\t' << lhi.y << '\t' << lhi.z << '\n';
    ++count;
  }
  Check(count > 0, "wrote " + std::to_string(count) + " objects to Saved/RenderMapDump.tsv");
  e.RequestExit();
  return true;
}

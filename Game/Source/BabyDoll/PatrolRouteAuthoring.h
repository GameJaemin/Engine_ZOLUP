#pragma once
#include "AssetManager.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "PrototypeMapComponent.h"
#include "World.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

// A patrol route placed in the map. Put PatrolRouteComponent on an empty parent
// object; its direct children are the points, visited in their "order" (content
// points) or child order (plain empty objects). Move points to reshape the path,
// duplicate the parent to make another route. Used by:
//  - trigger step "patrol|<routeID>" (switch Stitch to this route),
//  - initialRoute = true: the route Stitch walks when Play starts.
class PatrolRouteComponent;
class PatrolPointMarkerComponent;
namespace PatrolRouteAuthoring {
inline std::vector<PatrolRouteComponent *> routes;
}

class PatrolRouteComponent final : public Component {
public:
  std::string routeID = "route";
  float waitSeconds = 2.2f; // pause at every point (v4: 2.2 s)
  bool initialRoute = false;
  ~PatrolRouteComponent() override { std::erase(PatrolRouteAuthoring::routes, this); }
  void OnRegister() override {
    Component::OnRegister();
    PatrolRouteAuthoring::routes.push_back(this);
  }
};

// Editor-only pin on a patrol point so the point shows (and can be clicked) in
// every viewport. The first point of the route is red, the rest orange. Play
// hides it. The level editor adds one to every point that has none, so a
// duplicated or newly added point shows up at once.
class PatrolPointMarkerComponent final : public StaticMeshComponent {
public:
  void BeginPlay() override {
    StaticMeshComponent::BeginPlay();
    SetStaticMesh(nullptr);
  }
};

namespace PatrolRouteAuthoring {
struct Route {
  std::vector<Vector3> points;
  float wait = 2.2f;
};

inline Route Collect(const PatrolRouteComponent &route) {
  struct Point { int order; std::size_t index; Vector3 position; };
  std::vector<Point> points;
  const auto &children = route.GetGameObject()->GetChildren();
  for (std::size_t n = 0; n < children.size(); ++n) {
    auto *child = children[n];
    if (child->IsPendingDestroy())
      continue;
    const auto *placement = child->GetComponent<PrototypePlacementComponent>();
    points.push_back({placement ? placement->item.order : int(n), n,
                      child->GetComponent<TransformComponent>()->GetWorldTransform().position});
  }
  std::stable_sort(points.begin(), points.end(), [](const Point &a, const Point &b) {
    return a.order != b.order ? a.order < b.order : a.index < b.index;
  });
  Route out{.wait = route.waitSeconds};
  for (const auto &p : points)
    out.points.push_back(p.position);
  return out;
}

// The placed route with this id, or (id empty) the one marked initialRoute.
inline std::optional<Route> Find(World &world, const std::string &routeID) {
  for (const auto &object : world.GetGameObjects())
    if (auto *route = object->GetComponent<PatrolRouteComponent>(); route && !object->IsPendingDestroy())
      if (routeID.empty() ? route->initialRoute : route->routeID == routeID) {
        auto out = Collect(*route);
        if (!out.points.empty())
          return out;
      }
  return std::nullopt;
}

// Points in visiting order (same order as Collect).
inline std::vector<GameObject *> Points(const PatrolRouteComponent &route) {
  std::vector<std::pair<int, GameObject *>> points;
  const auto &children = route.GetGameObject()->GetChildren();
  for (std::size_t n = 0; n < children.size(); ++n)
    if (!children[n]->IsPendingDestroy()) {
      const auto *placement = children[n]->GetComponent<PrototypePlacementComponent>();
      points.emplace_back(placement ? placement->item.order : int(n), children[n]);
    }
  std::stable_sort(points.begin(), points.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  std::vector<GameObject *> out;
  for (auto &p : points)
    out.push_back(p.second);
  return out;
}

// Gives every point of every edited route its pin (no-op in Play worlds).
// Returns how many pins were added.
inline int RefreshMarkers() {
  static const char *Mesh = "Game/Content/BabyDoll/PatrolAuthoring/Point.gltf";
  static const char *Colors[2] = {"Game/Content/BabyDoll/PatrolAuthoring/First.material.json",
                                  "Game/Content/BabyDoll/PatrolAuthoring/Point.material.json"};
  int added = 0;
  const auto routesNow = routes; // adding components may register more
  for (auto *route : routesNow) {
    auto *owner = route->GetGameObject();
    if (!owner || owner->IsPendingDestroy() || owner->GetWorld().HasBegunPlay())
      continue;
    const auto points = Points(*route);
    for (std::size_t n = 0; n < points.size(); ++n) {
      auto *marker = points[n]->GetComponent<PatrolPointMarkerComponent>();
      if (!marker) {
        if (points[n]->GetComponent<StaticMeshComponent>())
          continue; // a point with its own mesh already shows
        marker = static_cast<PatrolPointMarkerComponent *>(
            points[n]->AddComponent(std::make_unique<PatrolPointMarkerComponent>()));
        if (!marker)
          continue;
        ++added;
      }
      if (!marker->GetStaticMesh())
        if (const auto model = AssetManager::Get().LoadModel(Mesh); model && !model->meshes.empty())
          marker->SetStaticMesh(model->meshes.front());
      const auto material = AssetManager::Get().LoadMaterial(Colors[n == 0 ? 0 : 1]);
      if (material && marker->GetMaterial() != material)
        marker->SetMaterial(material);
    }
  }
  return added;
}

inline bool Register(ComponentTypeRegistry &r) {
  using S = PatrolRouteComponent;
  if (!r.Register<PatrolPointMarkerComponent, StaticMeshComponent>(
          "PatrolPointMarkerComponent",
          {.isInternal = true, .description = "순찰 지점 표시 (에디터 전용 · Play에서는 숨김)"}))
    return false;
  bool ok = r.Register<S, Component>(
      "PatrolRouteComponent",
      {.description = "순찰 경로 · 자식 오브젝트가 순찰 지점(order 순) · 트리거 단계 'patrol|경로ID'로 전환"});
  ok = r.AddField<S>(
           "routeID", [](const S &s) { return s.routeID; },
           [](S &s, std::string v) {
             if (v.empty() || v.find_first_of("|,\n") != std::string::npos)
               return false;
             s.routeID = std::move(v);
             return true;
           },
           {.displayName = "경로 ID (트리거: patrol|경로ID)"}) &&
       ok;
  ok = r.AddField<S>(
           "waitSeconds", [](const S &s) { return s.waitSeconds; },
           [](S &s, float v) {
             if (!std::isfinite(v) || v < 0 || v > 60)
               return false;
             s.waitSeconds = v;
             return true;
           },
           {.displayName = "지점마다 멈추는 시간 (초)", .dragSpeed = .05f}) &&
       ok;
  ok = r.AddField<S>(
           "initialRoute", [](const S &s) { return s.initialRoute; }, [](S &s, bool v) { s.initialRoute = v; },
           {.displayName = "Play 시작 경로"}) &&
       ok;
  return ok;
}
} // namespace PatrolRouteAuthoring

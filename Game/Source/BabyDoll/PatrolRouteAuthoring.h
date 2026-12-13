#pragma once
#include "Reflection/TypeRegistry.h"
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
// The editor draws a pin icon on every point and the path lines from the same
// Points() (InteractionVolumeVisualizer); nothing is added to the points.
class PatrolRouteComponent;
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

inline bool Register(TypeRegistry<Component> &r) {
  using S = PatrolRouteComponent;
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

#pragma once
#include "GameplaySpace.h"
#include "ScenarioPerformance.h"
#include "Core/Log.h"
#include <chrono>
#include <cstdio>
#include <bit>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <queue>
#include <unordered_map>

// Bounded, thread-local game navigation cache. All collision/support inputs are
// part of the key: opening a door or breaking furniture cannot reuse stale
// cells.
namespace LayerNavigation {
inline GameplaySpace AgentFloor(const GameplaySpace &space, float floor,
                                float radius) {
  GameplaySpace result = space;
  std::erase_if(result.groundPatches, [&](const GroundPatch &p) {
    return p.steps > 0 || std::abs(p.startHeight - floor) > 1;
  });
  result.baseGroundEnabled = false;
  result.additionalGroundFloors.clear();
  if (result.navigationCell <= 20 && !result.groundPatches.empty()) {
    float x = 0, z = 0;
    for (auto &p : result.groundPatches) {
      x = (std::max)(x,
                     (std::max)(std::abs(p.minimum.x), std::abs(p.maximum.x)));
      z = (std::max)(z,
                     (std::max)(std::abs(p.minimum.z), std::abs(p.maximum.z)));
    }
    const float margin = 2 * result.navigationCell + radius;
    result.halfWidth = (std::min)(result.halfWidth, x + margin);
    result.halfDepth = (std::min)(result.halfDepth, z + margin);
  }
  return result;
}
struct Graph {
  std::uint64_t key = 0, dynamicKey = 0;
  GameplaySpace permanent;
  bool flat = false;
  float floor = 0;
  int binWidth = 0, binDepth = 0;
  std::vector<std::vector<int>> obstacleBins;
  int width = 0, depth = 0;
  std::vector<Vector3> nodes;
  std::vector<std::vector<int>> cells, edges;
  std::vector<bool> edgesReady;
  std::unordered_map<std::uint64_t, std::vector<int>> routes;
  // Areas cut off by the current doors: a search that runs out of nodes has
  // visited everything reachable from its start, so those nodes form a closed
  // region; a later route from it to a node outside it fails at once instead of
  // scanning the whole floor again (an objective behind a locked door).
  std::vector<int> region;
  int regions = 0;
};
inline std::uint64_t Key(const GameplaySpace &s, float radius, float height) {
  std::uint64_t h = 1469598103934665603ull;
  auto add = [&](float f) {
    h ^= std::bit_cast<std::uint32_t>(f);
    h *= 1099511628211ull;
  };
  auto vec = [&](Vector3 v) {
    add(v.x);
    add(v.y);
    add(v.z);
  };
  add(radius);
  add(height);
  add(s.navigationCell);
  add(s.halfWidth);
  add(s.halfDepth);
  add(s.baseGroundEnabled ? 1.f : 0.f);
  add(float(s.obstacles.size()));
  add(float(s.groundPatches.size()));
  for (auto &o : s.obstacles) {
    vec(o.minimum);
    vec(o.maximum);
    add(o.navigationDynamic ? 2.f : (o.enabled ? 1.f : 0.f));
    add(o.groundOnly ? 1.f : 0.f);
    add(o.passHeight);
    add(o.turned ? 1.f : 0.f);
    add(o.axisX);
    add(o.axisZ);
    add(o.halfX);
    add(o.halfZ);
  }
  for (auto &p : s.groundPatches) {
    vec(p.minimum);
    vec(p.maximum);
    add(p.startHeight);
    add(p.endHeight);
    add(float(p.steps));
    add(p.treadThickness);
  }
  // Flat layered navigation uses GroundHeight for support, including
  // transformed floors.
  for (auto &t : s.additionalGroundFloors) {
    auto m = t.ToMatrix();
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j)
        add(m.m[i][j]);
  }
  auto m = s.baseGroundTransform.ToMatrix();
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j)
      add(m.m[i][j]);
  return h;
}
inline Graph &Get(const GameplaySpace &space, float radius, float height) {
  static thread_local std::vector<std::unique_ptr<Graph>> cache;
  auto key = Key(space, radius, height);
  for (std::size_t i = 0; i < cache.size(); ++i)
    if (cache[i]->key == key) {
      auto g = std::move(cache[i]);
      cache.erase(cache.begin() + i);
      cache.push_back(std::move(g));
      return *cache.back();
    }
  ScenarioPerformance::Scope build("GridBuild");
  const auto buildStart = std::chrono::steady_clock::now();
  auto g = std::make_unique<Graph>();
  g->key = key;
  g->permanent = space;
  for (auto &o : g->permanent.obstacles)
    if (o.navigationDynamic)
      o.enabled = false;
  const float cell = space.navigationCell;
  g->width = int(space.halfWidth * 2 / cell) + 1;
  g->depth = int(space.halfDepth * 2 / cell) + 1;
  g->cells.resize(g->width * g->depth);
  for (int n = 0; n < g->width * g->depth; ++n) {
    Vector3 point{(n % g->width) * cell - space.halfWidth, 0,
                  (n / g->width) * cell - space.halfDepth};
    std::vector<float> heights;
    if (space.baseGroundEnabled)
      heights.push_back(0);
    // Two floor patches that meet on a grid line (one ends at x, the next
    // starts at x) can leave a float hairline that holds neither: no node
    // there cuts the doorway on that seam for good. Accept a 1 cm seam.
    constexpr float Seam = 1.0f;
    for (auto &p : space.groundPatches)
      if (point.x >= p.minimum.x - Seam && point.x <= p.maximum.x + Seam &&
          point.z >= p.minimum.z - Seam && point.z <= p.maximum.z + Seam)
        heights.push_back(p.Height(point));
    std::sort(heights.begin(), heights.end());
    heights.erase(std::unique(heights.begin(), heights.end()), heights.end());
    for (float y : heights) {
      point.y = y;
      if (!g->permanent.IsFree(point, radius, height))
        continue;
      g->cells[n].push_back(int(g->nodes.size()));
      g->nodes.push_back(point);
    }
  }
  g->flat = !g->nodes.empty() &&
            std::all_of(g->nodes.begin(), g->nodes.end(), [&](Vector3 p) {
              return std::abs(p.y - g->nodes.front().y) < .01f;
            });
  // Obstacle bins (1 m, grown by the agent and two cells): a link sweep only
  // tests the obstacles of its own bin. Flat graphs also drop obstacles above
  // or below their single floor; layered graphs keep every height.
  {
    if (g->flat)
      g->floor = g->nodes.front().y;
    g->binWidth = int(space.halfWidth * 2 / 100) + 1;
    g->binDepth = int(space.halfDepth * 2 / 100) + 1;
    g->obstacleBins.resize(g->binWidth * g->binDepth);
    const float expansion = radius + 2 * cell;
    for (std::size_t n = 0; n < g->permanent.obstacles.size(); ++n) {
      const auto &o = g->permanent.obstacles[n];
      if (!o.enabled || o.groundOnly || (o.passHeight > 0 && height <= o.passHeight) ||
          (g->flat && (g->floor + height <= o.minimum.y || g->floor >= o.maximum.y)))
        continue;
      int x0 = std::clamp(
              int(std::floor((o.minimum.x - expansion + space.halfWidth) /
                             100)),
              0, g->binWidth - 1),
          x1 = std::clamp(
              int(std::floor((o.maximum.x + expansion + space.halfWidth) /
                             100)),
              0, g->binWidth - 1);
      int z0 = std::clamp(
              int(std::floor((o.minimum.z - expansion + space.halfDepth) /
                             100)),
              0, g->binDepth - 1),
          z1 = std::clamp(
              int(std::floor((o.maximum.z + expansion + space.halfDepth) /
                             100)),
              0, g->binDepth - 1);
      for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
          g->obstacleBins[z * g->binWidth + x].push_back(int(n));
    }
  }
  g->edges.resize(g->nodes.size());
  g->edgesReady.resize(g->nodes.size(), false);
  // Link every node now, while the grid is being built (at level load), not on
  // the first search that reaches it: a first route across a fresh room used to
  // test hundreds of thousands of sweeps inside one game frame.
  {
    GameplaySpace edgeSpace;
    if (g->flat) {
      edgeSpace.baseGroundEnabled = false;
      edgeSpace.halfWidth = space.halfWidth;
      edgeSpace.halfDepth = space.halfDepth;
      edgeSpace.groundPatches = {{{-space.halfWidth, g->floor, -space.halfDepth},
                                  {space.halfWidth, g->floor, space.halfDepth},
                                  g->floor, g->floor, 0}};
    } else {
      edgeSpace = g->permanent;
      edgeSpace.obstacles.clear();
    }
    int binX = -1, binZ = -1;
    for (std::size_t current = 0; current < g->nodes.size(); ++current) {
      const Vector3 at = g->nodes[current];
      {
        const int x = std::clamp(int((at.x + space.halfWidth) / 100), 0, g->binWidth - 1),
                  z = std::clamp(int((at.z + space.halfDepth) / 100), 0, g->binDepth - 1);
        if (x != binX || z != binZ) {
          binX = x; binZ = z;
          edgeSpace.obstacles.clear();
          for (int n : g->obstacleBins[z * g->binWidth + x])
            edgeSpace.obstacles.push_back(g->permanent.obstacles[n]);
        }
      }
      const int cx = int(std::round((at.x + space.halfWidth) / cell)),
                cz = int(std::round((at.z + space.halfDepth) / cell));
      for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
          if (cx + dx < 0 || cx + dx >= g->width || cz + dz < 0 || cz + dz >= g->depth)
            continue;
          for (int next : g->cells[(cz + dz) * g->width + cx + dx])
            if (next != int(current) && std::abs(at.y - g->nodes[next].y) <= 65 &&
                edgeSpace.CanTraverse(at, g->nodes[next], radius, height))
              g->edges[current].push_back(next);
        }
      g->edgesReady[current] = true;
    }
  }
  {
    std::size_t links = 0;
    for (const auto &e : g->edges) links += e.size();
    char text[256];
    std::snprintf(text, sizeof(text), "navigation grid r%.0f h%.0f: %zu nodes, %zu links, flat %d, %zu obstacles, %zu patches in %.0f ms", radius, height, g->nodes.size(), links, int(g->flat), g->permanent.obstacles.size(), g->permanent.groundPatches.size(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - buildStart).count());
    Log::Write(LogLevel::Info, "Navigation", text);
  }
  if (cache.size() >= 8)
    cache.erase(cache.begin());
  cache.push_back(std::move(g));
  return *cache.back();
}
} // namespace LayerNavigation
inline std::vector<Vector3> FindLayeredPath(const GameplaySpace &space,
                                            const Vector3 &start,
                                            const Vector3 &goal, float radius,
                                            float height) {
  ScenarioPerformance::Scope profile("Path");
  auto &g = LayerNavigation::Get(space, radius, height);
  const float cell = space.navigationCell;
  GameplaySpace dynamic = space;
  std::erase_if(dynamic.obstacles,
                [](const auto &o) { return !o.navigationDynamic; });
  // Keep the exact swept-circle test at prop corners. A floorless test uses
  // square expansion and can strand a valid circular agent beside a table.
  if (g.flat) {
    dynamic.baseGroundEnabled = false;
    dynamic.additionalGroundFloors.clear();
    dynamic.groundPatches = {{{-space.halfWidth, g.floor, -space.halfDepth},
                              {space.halfWidth, g.floor, space.halfDepth},
                              g.floor,
                              g.floor,
                              0}};
  }
  std::uint64_t dynamicKey = 1469598103934665603ull;
  for (auto &o : dynamic.obstacles) {
    dynamicKey ^= o.enabled ? 1ull : 0ull;
    dynamicKey *= 1099511628211ull;
  }
  if (g.dynamicKey != dynamicKey || g.region.size() != g.nodes.size()) {
    g.routes.clear();
    g.dynamicKey = dynamicKey;
    g.region.assign(g.nodes.size(), -1);
    g.regions = 0;
  }
  const auto &nodes = g.nodes;
  auto &cells = g.cells;
  const int width = g.width, depth = g.depth;
  std::vector<std::pair<float, int>> candidates;
  const int sx = int(std::round((start.x + space.halfWidth) / cell)),
            sz = int(std::round((start.z + space.halfDepth) / cell));
  for (int z = (std::max)(0, sz - 3); z <= (std::min)(depth - 1, sz + 3); ++z)
    for (int x = (std::max)(0, sx - 3); x <= (std::min)(width - 1, sx + 3); ++x)
      for (int n : cells[z * width + x])
        if (std::abs(nodes[n].y - start.y) <= 70 &&
            (nodes[n] - start).Length() <= cell * 3)
          candidates.push_back({(nodes[n] - start).Length(), n});
  std::sort(candidates.begin(), candidates.end());
  int first = -1, last = -1;
  for (auto [distance, n] : candidates)
    if (space.CanTraverse(start, nodes[n], radius, height)) {
      first = n;
      break;
    }
  // An agent pressed a few cm into a wall or a closed door cannot sweep its
  // full radius out of the overlap; let it leave through a thinner sweep so it
  // still gets a route instead of steering into the wall forever. The node it
  // leaves to must itself be clear of closed doors, or every edge out of it fails.
  if (first < 0 && !space.IsFree(start, radius, height))
    for (auto [distance, n] : candidates)
      if (space.IsFree(nodes[n], radius, height) &&
          space.CanTraverse(start, nodes[n], radius * .5f, height)) {
        first = n;
        break;
      }
  float best = (std::numeric_limits<float>::max)();
  for (std::size_t n = 0; n < nodes.size(); ++n) {
    if (std::abs(nodes[n].y - goal.y) > 70)
      continue;
    auto delta = nodes[n] - goal;
    float cost = delta.Dot(delta);
    if (cost < best && dynamic.IsFree(nodes[n], radius, height)) {
      best = cost;
      last = int(n);
    }
  }
  if (first < 0 || last < 0)
    return {};
  if (g.region[first] >= 0 && g.region[last] != g.region[first])
    return {};
  const std::uint64_t query =
      (std::uint64_t(std::uint32_t(first)) << 32) | std::uint32_t(last);
  auto found = g.routes.find(query);
  if (found == g.routes.end()) {
    ScenarioPerformance::Scope search("Search");
    std::vector<float> costs(nodes.size(), (std::numeric_limits<float>::max)());
    std::vector<int> parents(nodes.size(), -1);
    std::priority_queue<std::pair<float, int>,
                        std::vector<std::pair<float, int>>,
                        std::greater<std::pair<float, int>>>
        open;
    costs[first] = 0;
    open.push({0, first});
    // Doors and breakables (dynamic obstacles) only matter on links near them:
    // mark the 1 m bins they reach (plus the agent) and sweep only those links.
    const int dynWidth = int(space.halfWidth * 2 / 100) + 1,
              dynDepth = int(space.halfDepth * 2 / 100) + 1;
    std::vector<char> dynamicBin(std::size_t(dynWidth) * dynDepth, 0);
    for (const auto &o : dynamic.obstacles) {
      if (!o.enabled || o.groundOnly)
        continue;
      const float grow = radius + 2 * cell + 100;
      const int x0 = std::clamp(int(std::floor((o.minimum.x - grow + space.halfWidth) / 100)), 0, dynWidth - 1),
                x1 = std::clamp(int(std::floor((o.maximum.x + grow + space.halfWidth) / 100)), 0, dynWidth - 1),
                z0 = std::clamp(int(std::floor((o.minimum.z - grow + space.halfDepth) / 100)), 0, dynDepth - 1),
                z1 = std::clamp(int(std::floor((o.maximum.z + grow + space.halfDepth) / 100)), 0, dynDepth - 1);
      for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
          dynamicBin[std::size_t(z) * dynWidth + x] = 1;
    }
    const auto nearDynamic = [&](const Vector3 &at) {
      const int x = std::clamp(int((at.x + space.halfWidth) / 100), 0, dynWidth - 1),
                z = std::clamp(int((at.z + space.halfDepth) / 100), 0, dynDepth - 1);
      return dynamicBin[std::size_t(z) * dynWidth + x] != 0;
    };
    GameplaySpace edgeSpace;
    if (g.flat) {
      edgeSpace.baseGroundEnabled = false;
      edgeSpace.halfWidth = space.halfWidth;
      edgeSpace.halfDepth = space.halfDepth;
      edgeSpace.groundPatches = dynamic.groundPatches;
    } else {
      edgeSpace = g.permanent;
      edgeSpace.obstacles.clear();
    }
    while (!open.empty()) {
      const auto [priority, current] = open.top();
      open.pop();
      if (current == last)
        break;
      if (priority >
          costs[current] + (nodes[current] - nodes[last]).Length() + .01f)
        continue;
      if (!g.edgesReady[current]) {
        g.edgesReady[current] = true;
        {
          edgeSpace.obstacles.clear();
          int x = std::clamp(int((nodes[current].x + space.halfWidth) / 100), 0,
                             g.binWidth - 1),
              z = std::clamp(int((nodes[current].z + space.halfDepth) / 100), 0,
                             g.binDepth - 1);
          for (int n : g.obstacleBins[z * g.binWidth + x])
            edgeSpace.obstacles.push_back(g.permanent.obstacles[n]);
        }
        const int cx = int(
                      std::round((nodes[current].x + space.halfWidth) / cell)),
                  cz = int(
                      std::round((nodes[current].z + space.halfDepth) / cell));
        for (int dz = -1; dz <= 1; ++dz)
          for (int dx = -1; dx <= 1; ++dx) {
            if (cx + dx < 0 || cx + dx >= width || cz + dz < 0 ||
                cz + dz >= depth)
              continue;
            for (int next : cells[(cz + dz) * width + cx + dx])
              if (next != current &&
                  std::abs(nodes[current].y - nodes[next].y) <= 65 &&
                  edgeSpace.CanTraverse(nodes[current], nodes[next], radius,
                                        height))
                g.edges[current].push_back(next);
          }
      }
      const bool checkDynamic = nearDynamic(nodes[current]);
      for (int next : g.edges[current]) {
        if (checkDynamic &&
            !dynamic.CanTraverse(nodes[current], nodes[next], radius, height))
          continue;
        const float cost =
            costs[current] + (nodes[current] - nodes[next]).Length();
        if (cost >= costs[next])
          continue;
        costs[next] = cost;
        parents[next] = current;
        open.push({cost + (nodes[next] - nodes[last]).Length(), next});
      }
    }
    if (first != last && parents[last] < 0) {
      const int id = g.regions++;
      for (std::size_t n = 0; n < nodes.size(); ++n)
        if (costs[n] < (std::numeric_limits<float>::max)())
          g.region[n] = id;
    }
    std::vector<int> route;
    if (first == last || parents[last] >= 0) {
      for (int n = last; n != first; n = parents[n])
        route.push_back(n);
      route.push_back(first);
      std::reverse(route.begin(), route.end());
    }
    if (g.routes.size() >= 64)
      g.routes.clear();
    found = g.routes.emplace(query, std::move(route)).first;
  }
  std::vector<Vector3> path;
  path.reserve(found->second.size() + 1);
  for (int n : found->second)
    path.push_back(nodes[n]);
  if (path.empty())
    return {};
  if (space.IsFree(goal, radius, height) &&
      space.CanTraverse(path.back(), goal, radius, height))
    path.push_back(goal);
  return path;
}

#include "MapPlan.h"
#include "Core/Log.h"
#include "Paths.h"
#include "rapidjson/document.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
namespace BabyDoll::WidgetLogic {
namespace {
constexpr const char *PlanPath = "Game/Content/BabyDoll/UI/WidgetLogic/Map/MapPlans.json";

void Warn(const std::string &message) { Log::Write(LogLevel::Warning, "BabyDoll", message); }
void Fail(const std::string &message) {
  Log::Write(LogLevel::Error, "BabyDoll", std::string("Map plans ") + PlanPath + ": " + message);
}

std::optional<std::string> Text(const rapidjson::Value &row, const char *key) {
  if (!row.IsObject() || !row.HasMember(key) || !row[key].IsString() || !*row[key].GetString())
    return std::nullopt;
  return std::string(row[key].GetString());
}

// [a, b] 숫자 두 개.
std::optional<Vector2> Pair(const rapidjson::Value &row, const char *key) {
  if (!row.IsObject() || !row.HasMember(key))
    return std::nullopt;
  const auto &v = row[key];
  if (!v.IsArray() || v.Size() != 2 || !v[0].IsNumber() || !v[1].IsNumber() ||
      !std::isfinite(v[0].GetDouble()) || !std::isfinite(v[1].GetDouble()))
    return std::nullopt;
  return Vector2{v[0].GetFloat(), v[1].GetFloat()};
}
} // namespace

bool MapPlan::Load() {
  if (loaded)
    return true;
  if (loadFailed)
    return false;
  loadFailed = true;
  std::filesystem::path path;
  std::ifstream in;
  if (Paths::GetAbsolutePath(PlanPath, path))
    in.open(path);
  if (!in) {
    Fail("could not be opened");
    return false;
  }
  const std::string json{std::istreambuf_iterator<char>(in), {}};
  rapidjson::Document doc;
  doc.Parse(json.c_str());
  if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("floors") ||
      !doc["floors"].IsArray() || doc["floors"].Empty()) {
    Fail("needs a non-empty \"floors\" array");
    return false;
  }
  // 층 번호가 핀·층 이동의 기준이라 층이 하나라도 잘못되면 전부 옛 화면을 쓴다.
  for (const auto &row : doc["floors"].GetArray()) {
    auto id = Text(row, "id"), widget = Text(row, "widget");
    if (!id || !widget) {
      Fail("every floor needs \"id\" and \"widget\"");
      floors.clear();
      return false;
    }
    floors.push_back({std::move(*id), std::move(*widget)});
  }
  if (doc.HasMember("matchRadius") && doc["matchRadius"].IsNumber() &&
      doc["matchRadius"].GetDouble() > 0)
    matchRadius = doc["matchRadius"].GetFloat();
  // 잘못된 물체 줄은 건너뛴다. 그 물체만 옛 화면이 된다.
  if (doc.HasMember("objects") && doc["objects"].IsArray())
    for (const auto &row : doc["objects"].GetArray()) {
      auto id = Text(row, "designID"), floorID = Text(row, "floor");
      auto world = Pair(row, "world"), pin = Pair(row, "pin");
      const auto at = floorID ? std::ranges::find(floors, *floorID, &MapFloor::id) : floors.end();
      if (!id || at == floors.end() || !world || !pin) {
        Fail("skipped an object; it needs \"designID\", a listed \"floor\", \"world\" [x, z] and \"pin\" [x, y]");
        continue;
      }
      objects.push_back({std::move(*id), int(at - floors.begin()), *world, *pin});
    }
  loaded = true;
  loadFailed = false;
  return true;
}

bool MapPlan::Open(const std::string &designID, float worldX, float worldZ) {
  if (designID == openID)
    return opened != nullptr;
  openID = designID;
  opened = nullptr;
  if (!Load())
    return false;
  // 같은 designID가 레벨마다 다른 자리에 있을 수 있어(L_1F_Exhibition, L_1F_BabyDoll)
  // 데이터에 같은 designID 줄을 여럿 둘 수 있다. 지금 자리에 가장 가까운 줄을 쓴다.
  auto it = objects.end();
  float best = 0;
  for (auto row = objects.begin(); row != objects.end(); ++row) {
    if (row->designID != designID)
      continue;
    const float dx = worldX - row->world.x, dz = worldZ - row->world.y;
    const float distance = dx * dx + dz * dz;
    if (it == objects.end() || distance < best) {
      it = row;
      best = distance;
    }
  }
  if (it == objects.end()) {
    Warn("Map object " + designID + " is not in MapPlans.json; showing the old map screen");
    return false;
  }
  // 같은 designID가 다른 맵(Map_Prototype)에 있거나 물체를 옮겼으면 평면도·핀이 맞지 않는다.
  if (best > matchRadius * matchRadius) {
    Warn("Map object " + designID + " is at (" + std::to_string(int(std::lround(worldX))) + ", " +
         std::to_string(int(std::lround(worldZ))) + "), MapPlans.json has (" +
         std::to_string(int(std::lround(it->world.x))) + ", " +
         std::to_string(int(std::lround(it->world.y))) +
         "); showing the old map screen. Update its world and pin if it moved");
    return false;
  }
  opened = &*it;
  floor = it->floor;
  return true;
}

void MapPlan::Close() {
  openID.clear();
  opened = nullptr;
}

void MapPlan::Select(int index) {
  if (opened && index >= 0 && index < int(floors.size()))
    floor = index;
}

void MapPlan::Step(int delta) {
  if (opened)
    floor = std::clamp(floor + delta, 0, int(floors.size()) - 1);
}
} // namespace BabyDoll::WidgetLogic

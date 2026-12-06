#pragma once
#include "ContentScene.h"
#include "Core/Math/Vector2.h"
#include <array>
#include <map>
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <set>
#include <sstream>
#include <stdexcept>

// Game-only deterministic state. No ImGui, renderer, World or asset ownership.
namespace LevelDesign {
inline std::vector<std::string> Split(const std::string &text,
                                      char delimiter = '|') {
  std::vector<std::string> out;
  std::stringstream stream(text);
  std::string part;
  while (std::getline(stream, part, delimiter)) {
    const auto a = part.find_first_not_of(" \t\r");
    out.push_back(a == std::string::npos
                      ? ""
                      : part.substr(a, part.find_last_not_of(" \t\r") - a + 1));
  }
  return out;
}
struct Run {
  std::string source;
  std::vector<std::string> lines;
  std::size_t next = 0;
  float wait = 0;
  bool arrive = false;
};
struct Shutter {
  bool closed = false, broken = false;
  float bash = 0;
};
struct Lure {
  std::string id;
  float elapsed = 0, next = 0;
  int crackles = 0;
  bool radio = false;
};
struct MiniGame {
  std::string mode, source;
  int successes = 0, misses = 0, index = 0;
  bool running = false;
  float time = 10, marker = 0, track = 0, target = .5f, ballX = .5f,
        ballY = .5f, vx = .33f, vy = .21f;
  std::array<int, 5> permutation{0, 1, 2, 3, 4}, colors{};
  unsigned random = 0x6d2b79f5u;
  unsigned Next() {
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return random;
  }
  void Start(float seconds) {
    running = true;
    time = seconds;
    index = 0;
    for (int i = 0; i < 5; ++i) {
      colors[i] = Next() % 2;
      permutation[i] = i;
    }
    for (int i = 4; i > 0; --i)
      std::swap(permutation[i], permutation[Next() % (i + 1)]);
  }
  // 0: ongoing/start, 1: solved, -1: mistake, -2: alarm after third mistake.
  int Input(int color, float seconds) {
    if (!running) {
      Start(seconds);
      return 0;
    }
    if (colors[permutation[index]] != color)
      return Fail();
    if (++index == 5) {
      running = false;
      return 1;
    }
    return 0;
  }
  int Fail() {
    running = false;
    index = 0;
    return ++misses >= 3 ? (misses = 0, -2) : -1;
  }
  bool Press() {
    const float width = .08f + .14f * track;
    if (std::abs((marker > 1 ? 2 - marker : marker) - target) > width * .5f)
      return false;
    ++successes;
    target = .15f + float(Next() % 700) / 1000;
    return true;
  }
};
} // namespace LevelDesign
struct LevelScenario {
  std::map<std::string, float> tuning;
  float Tune(const std::string &key, float fallback) const {
    auto it = tuning.find(key);
    return it == tuning.end() ? fallback : it->second;
  }
  float ShutterBreakDuration(bool generatorAlarm) const {
    const float normal=Tune("shutterBreakSeconds",3.2f);
    return generatorAlarm?(std::max)(normal,Tune("generatorShutterBreakSeconds",45.f)):normal;
  }
  float ShutterSecondsLeft(const LevelDesign::Shutter& shutter,bool generatorAlarm) const {
    return (std::max)(0.f,1.f-shutter.bash/Tune("shutterBreakSeconds",3.2f))*ShutterBreakDuration(generatorAlarm);
  }
  int chapter = 1, stage = 1, sectionDeaths = 0;
  float time = 0, cut = 0, moveTimeout = 0, ride = 0, rideElapsed = 0,
        monsterBelt = -1, alarmTime = 0;
  bool visible = false, scriptMonster = true, moving = false,
       forceHeart = false, saveRequested = false, assist = false;
  std::string objective = "Follow the curtain light", subtitle, readID, moveID,
              cameraID, knockID, closedID, rideID;
  Vector3 knockPoint;
  float knockTime = 0;
  int knockCount = 0, alarmCount = 0;
  std::map<std::string, bool> flags;
  std::map<std::string, LevelDesign::Shutter> shutters;
  std::set<std::string> fired, inside;
  std::vector<LevelDesign::Run> runs;
  std::vector<LevelDesign::Lure> lures;
  LevelDesign::MiniGame mini;
  // UI submits intent; simulation applies it on a fixed tick. Never mutate
  // gameplay in Draw.
  std::vector<std::string> intents;
  Vector2 cursor{.5f, .5f};
  std::map<std::string, const ContentItem *> authored;
  const ContentItem *Find(const std::string &id) const {
    auto it = authored.find(id);
    return it == authored.end() ? nullptr : it->second;
  }
  void Bind(const ContentDocument &document) {
    authored.clear();
    for (const auto &item : document.items)
      if (!item.designID.empty()) {
        if (!authored.emplace(item.designID, &item).second)
          throw std::runtime_error("Duplicate designID: " + item.designID);
        if (item.mechanismSeconds < .05f ||
            !std::isfinite(item.mechanismSeconds) || item.mechanismRadius < 0 ||
            !std::isfinite(item.mechanismRadius))
          throw std::runtime_error("Invalid mechanism values: " +
                                   item.designID);
      }
    for (const auto &[id, item] : authored)
      if (item->triggerEvent == "enter" && !item->triggerTarget.empty() &&
          !Find(item->triggerTarget))
        throw std::runtime_error("Missing enter trigger script: " + id + " / " + item->triggerTarget);
    static const std::set<std::string> commands{
        "flag",  "say",    "objective",  "stage",   "wait",   "shot",
        "spawn", "move",   "attack",     "break",   "patrol", "noise",
        "heart", "checkpoint", "chapter", "clear",  "roar"};
    for (const auto &[id, item] : authored)
      if (!item->triggerEvent.empty())
        for (const auto &line :
             LevelDesign::Split(item->triggerActions, '\n')) {
          if (line.empty())
            continue;
          auto args = LevelDesign::Split(line);
          if (!commands.contains(args[0]))
            throw std::runtime_error("Unknown scenario command: " + id + " / " +
                                     line);
          if (args.size() > 1 &&
              (args[0] == "spawn" || args[0] == "move" || args[0] == "attack" ||
               args[0] == "break" || args[0] == "shot") &&
              !Find(args[1]))
            throw std::runtime_error("Missing design reference: " + args[1]);
        }
  }
  bool Flag(const std::string &name) const {
    auto it = flags.find(name);
    return it != flags.end() && it->second;
  }
  std::string Encode() const {
    rapidjson::StringBuffer b;
    rapidjson::Writer<rapidjson::StringBuffer> w(b);
    w.StartObject();
    w.Key("version");
    w.Int(1);
    w.Key("numbers");
    w.StartArray();
    for (double v :
         {double(chapter), double(stage), double(sectionDeaths), double(time),
          double(cut), double(moveTimeout), double(ride), double(rideElapsed),
          double(monsterBelt), double(alarmTime), double(knockTime),
          double(knockCount), double(alarmCount), double(knockPoint.x),
          double(knockPoint.y), double(knockPoint.z)})
      w.Double(v);
    w.EndArray();
    w.Key("booleans");
    w.StartArray();
    for (bool v : {visible, scriptMonster, moving, forceHeart, assist})
      w.Bool(v);
    w.EndArray();
    w.Key("strings");
    w.StartArray();
    for (const auto *s : {&objective, &subtitle, &readID, &moveID, &cameraID,
                          &knockID, &closedID, &rideID})
      w.String(s->c_str());
    w.EndArray();
    w.Key("flags");
    w.StartObject();
    for (auto &[k, v] : flags) {
      w.Key(k.c_str());
      w.Bool(v);
    }
    w.EndObject();
    for (auto pair :
         {std::pair{"fired", &fired}, std::pair{"inside", &inside}}) {
      w.Key(pair.first);
      w.StartArray();
      for (auto &s : *pair.second)
        w.String(s.c_str());
      w.EndArray();
    }
    w.Key("shutters");
    w.StartArray();
    for (auto &[k, v] : shutters) {
      w.StartArray();
      w.String(k.c_str());
      w.Bool(v.closed);
      w.Bool(v.broken);
      w.Double(v.bash);
      w.EndArray();
    }
    w.EndArray();
    w.Key("runs");
    w.StartArray();
    for (auto &r : runs) {
      w.StartArray();
      w.String(r.source.c_str());
      w.Uint(unsigned(r.next));
      w.Double(r.wait);
      w.Bool(r.arrive);
      w.StartArray();
      for (auto &l : r.lines)
        w.String(l.c_str());
      w.EndArray();
      w.EndArray();
    }
    w.EndArray();
    w.Key("lures");
    w.StartArray();
    for (auto &l : lures) {
      w.StartArray();
      w.String(l.id.c_str());
      w.Double(l.elapsed);
      w.Double(l.next);
      w.Int(l.crackles);
      w.Bool(l.radio);
      w.EndArray();
    }
    w.EndArray();
    w.Key("mini");
    w.StartArray();
    w.String(mini.mode.c_str());
    w.String(mini.source.c_str());
    for (float v :
         {float(mini.successes), float(mini.misses), float(mini.index),
          mini.running ? 1.f : 0.f, mini.time, mini.marker, mini.track,
          mini.target, mini.ballX, mini.ballY, mini.vx, mini.vy})
      w.Double(v);
    w.Uint(mini.random);
    for (auto v : mini.permutation)
      w.Int(v);
    for (auto v : mini.colors)
      w.Int(v);
    w.EndArray();
    w.EndObject();
    return {b.GetString(), b.GetSize()};
  }
  bool Decode(const std::string &json) {
    rapidjson::Document d;
    d.Parse(json.c_str());
    if (d.HasParseError() || !d.IsObject() || !d.HasMember("version") ||
        d["version"] != 1)
      return false;
    try {
      for (auto k : {"numbers", "booleans", "strings", "fired", "inside",
                     "shutters", "runs", "lures", "mini"})
        if (!d.HasMember(k) || !d[k].IsArray())
          return false;
      auto &n = d["numbers"];
      auto &b = d["booleans"];
      auto &s = d["strings"];
      auto &m = d["mini"];
      if (n.Size() != 16 || b.Size() != 5 || s.Size() != 8 || m.Size() != 25 ||
          !d.HasMember("flags") || !d["flags"].IsObject())
        return false;
      for (auto &v : n.GetArray())
        if (!v.IsNumber() || !std::isfinite(v.GetDouble()))
          return false;
      for (auto &v : b.GetArray())
        if (!v.IsBool())
          return false;
      for (auto &v : s.GetArray())
        if (!v.IsString())
          return false;
      if (!m[0].IsString() || !m[1].IsString())
        return false;
      for (unsigned i = 2; i < m.Size(); ++i)
        if (!m[i].IsNumber() || !std::isfinite(m[i].GetDouble()))
          return false;
      for (auto it = d["flags"].MemberBegin(); it != d["flags"].MemberEnd();
           ++it)
        if (!it->value.IsBool())
          return false;
      for (auto k : {"fired", "inside"})
        for (auto &v : d[k].GetArray())
          if (!v.IsString())
            return false;
      for (auto &v : d["shutters"].GetArray())
        if (!v.IsArray() || v.Size() != 4 || !v[0].IsString() ||
            !v[1].IsBool() || !v[2].IsBool() || !v[3].IsNumber())
          return false;
      for (auto &v : d["runs"].GetArray()) {
        if (!v.IsArray() || v.Size() != 5 || !v[0].IsString() ||
            !v[1].IsUint() || !v[2].IsNumber() || !v[3].IsBool() ||
            !v[4].IsArray())
          return false;
        for (auto &l : v[4].GetArray())
          if (!l.IsString())
            return false;
      }
      for (auto &v : d["lures"].GetArray())
        if (!v.IsArray() || v.Size() != 5 || !v[0].IsString() ||
            !v[1].IsNumber() || !v[2].IsNumber() || !v[3].IsInt() ||
            !v[4].IsBool())
          return false;
      LevelScenario t;
      t.authored = authored;
      t.tuning = tuning;
      t.chapter = int(n[0].GetDouble());
      t.stage = int(n[1].GetDouble());
      t.sectionDeaths = int(n[2].GetDouble());
      t.time = n[3].GetFloat();
      t.cut = n[4].GetFloat();
      t.moveTimeout = n[5].GetFloat();
      t.ride = n[6].GetFloat();
      t.rideElapsed = n[7].GetFloat();
      t.monsterBelt = n[8].GetFloat();
      t.alarmTime = n[9].GetFloat();
      t.knockTime = n[10].GetFloat();
      t.knockCount = int(n[11].GetDouble());
      t.alarmCount = int(n[12].GetDouble());
      t.knockPoint = {n[13].GetFloat(), n[14].GetFloat(), n[15].GetFloat()};
      t.visible = b[0].GetBool();
      t.scriptMonster = b[1].GetBool();
      t.moving = b[2].GetBool();
      t.forceHeart = b[3].GetBool();
      t.assist = b[4].GetBool();
      int k = 0;
      for (auto *p : {&t.objective, &t.subtitle, &t.readID, &t.moveID,
                      &t.cameraID, &t.knockID, &t.closedID, &t.rideID})
        *p = s[k++].GetString();
      for (auto it = d["flags"].MemberBegin(); it != d["flags"].MemberEnd();
           ++it)
        t.flags[it->name.GetString()] = it->value.GetBool();
      for (auto key : {"fired", "inside"})
        for (auto &v : d[key].GetArray())
          (std::string(key) == "fired" ? t.fired : t.inside)
              .insert(v.GetString());
      for (auto &v : d["shutters"].GetArray())
        t.shutters[v[0].GetString()] = {v[1].GetBool(), v[2].GetBool(),
                                        v[3].GetFloat()};
      for (auto &v : d["runs"].GetArray()) {
        LevelDesign::Run r;
        r.source = v[0].GetString();
        r.next = v[1].GetUint();
        r.wait = v[2].GetFloat();
        r.arrive = v[3].GetBool();
        for (auto &l : v[4].GetArray())
          r.lines.push_back(l.GetString());
        if (r.next > r.lines.size())
          return false;
        t.runs.push_back(r);
      }
      for (auto &v : d["lures"].GetArray())
        t.lures.push_back({v[0].GetString(), v[1].GetFloat(), v[2].GetFloat(),
                           v[3].GetInt(), v[4].GetBool()});
      t.mini.mode = m[0].GetString();
      t.mini.source = m[1].GetString();
      t.mini.successes = int(m[2].GetDouble());
      t.mini.misses = int(m[3].GetDouble());
      t.mini.index = int(m[4].GetDouble());
      t.mini.running = m[5].GetDouble() != 0;
      t.mini.time = m[6].GetFloat();
      t.mini.marker = m[7].GetFloat();
      t.mini.track = m[8].GetFloat();
      t.mini.target = m[9].GetFloat();
      t.mini.ballX = m[10].GetFloat();
      t.mini.ballY = m[11].GetFloat();
      t.mini.vx = m[12].GetFloat();
      t.mini.vy = m[13].GetFloat();
      t.mini.random = unsigned(m[14].GetDouble());
      for (int i = 0; i < 5; ++i) {
        t.mini.permutation[i] = int(m[15 + i].GetDouble());
        t.mini.colors[i] = int(m[20 + i].GetDouble());
      }
      std::set<int> perm(t.mini.permutation.begin(), t.mini.permutation.end());
      if (t.chapter < 1 || t.chapter > 2 || t.stage < 1 || t.stage > 23 ||
          t.mini.index < 0 || t.mini.index > 5 ||
          perm != std::set<int>{0, 1, 2, 3, 4})
        return false;
      *this = std::move(t);
      return true;
    } catch (...) {
      return false;
    }
  }
};

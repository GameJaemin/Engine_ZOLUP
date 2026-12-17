#include "LevelScenario.h"
#include "ContentScene.h"
#include "Core/Math/Vector2.h"
#include "WidgetLogic/Minigame/ConveyorPuzzle.h"
#include <array>
#include <functional>
#include <map>
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <set>
#include <sstream>
#include <stdexcept>

auto LevelDesign::Split(const std::string &text,
                                      char delimiter ) -> std::vector<std::string> {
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

auto LevelDesign::MiniGame::Next() -> unsigned {
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return random;
  }

auto LevelDesign::MiniGame::Start(float seconds,int count) -> void {
    count=std::clamp(count,1,16);permutation.resize(count);colors.resize(count);
    running = true;
    time = seconds;
    index = 0;
    for (int i = 0; i < count; ++i) {
      colors[i] = Next() % 2;
      permutation[i] = i;
    }
    // 배선은 아트가 그린 그림 5장 중 하나다. 불 색은 위에서 무작위로 정했다.
    if (BabyDoll::WidgetLogic::PickConveyorPreset(permutation, Next()))
      return;
    // 전선 수가 그림과 다르면 예전처럼 섞는다.
    // 처음부터 꼬인 판: 어느 전선도 자기 줄의 끝 불로 곧장 가지 않는다
    // (Sattolo 섞기는 한 바퀴 순환을 만들어 항상 이 조건을 지킨다).
    for (int i = count-1; i > 0; --i)
      std::swap(permutation[i], permutation[Next() % i]);
  }

auto LevelDesign::MiniGame::Input(int color, float seconds,int required,int mistakeLimit) -> int {
    required=std::clamp(required,1,16);
    if (!running || int(permutation.size())!=required || int(colors.size())!=required) {
      Start(seconds,required);
      return 0;
    }
    // 틀려도 판과 지금 자를 차례는 그대로다. 실수 칸만 하나 찬다.
    if (colors[permutation[index]] != color)
      return Fail(mistakeLimit);
    if (++index == required) {
      running = false;
      return 1;
    }
    return 0;
  }

auto LevelDesign::MiniGame::Fail(int mistakeLimit) -> int {
    return ++misses >= mistakeLimit ? (misses = 0, -2) : -1;
  }

auto LevelDesign::MiniGame::Press(float baseWindow,float bonus) -> bool {
    const float width = baseWindow + bonus * track;
    if (std::abs((marker > 1 ? 2 - marker : marker) - target) > width * .5f)
      return false;
    ++successes;
    target = .15f + float(Next() % 700) / 1000;
    return true;
  }

auto LevelDesign::SeedMiniGame(MiniGame &m, const std::string &device, float time) -> void {
  unsigned seed = 0x6d2b79f5u ^ unsigned(time * 997.f) ^ unsigned(std::hash<std::string>{}(device));
  m.random = seed ? seed : 1u;
  m.target = .3f + float(m.Next() % 400) / 1000; // design: .3 + random * .4
}

auto LevelScenario::ShutterBreakDuration(bool generatorAlarm,const std::string& id) const -> float {
    const auto* item=Find(id);
    const float normal=item&&item->shutterBreakSeconds>0?item->shutterBreakSeconds:Tune("shutterBreakSeconds",3.2f);
    const float generator=item&&item->generatorShutterBreakSeconds>0?item->generatorShutterBreakSeconds:Tune("generatorShutterBreakSeconds",3.2f);
    return generatorAlarm?(std::max)(normal,generator):normal;
  }

auto LevelScenario::ShutterSecondsLeft(const LevelDesign::Shutter& shutter,bool generatorAlarm,const std::string& id) const -> float {
    return (std::max)(0.f,1.f-shutter.bash/Tune("shutterBreakSeconds",3.2f))*ShutterBreakDuration(generatorAlarm,id);
  }

auto LevelScenario::Bind(const ContentDocument &document) -> void {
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
        "heart", "checkpoint", "chapter", "clear",  "roar", "signal", "door", "enable", "shutter", "objectiveCustom",
        "radiosay", "skylight", "fog", "level", "smashloop", "knock", "repair", "board", "sequence", "hunt", "blackout",
        // Removed light-off actions: still accepted (and ignored) so older maps load.
        "lightsout", "darken", "lightoff"};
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
          if(args[0]=="door"||args[0]=="shutter"||args[0]=="enable") {
            auto* target=args.size()>1?Find(args[1]):nullptr;
            if(!target||(args[0]=="door"&&target->behavior!=ContentBehavior::Door)||(args[0]=="shutter"&&target->role!="shutter")||(args[0]=="enable"&&(!target->enabled||target->behavior==ContentBehavior::None)))throw std::runtime_error("Invalid content action target: "+id+" / "+line);
          }
          if (args.size() > 1 &&
              (args[0] == "spawn" || args[0] == "move" || args[0] == "attack" ||
               args[0] == "break" || args[0] == "repair" || args[0] == "board" || args[0] == "shot" || args[0] == "knock") &&
              !Find(args[1]) &&
              !((args[0] == "spawn" || args[0] == "move") &&
                (args[1] == "trigger" || args[1] == "player")))
            throw std::runtime_error("Missing design reference: " + args[1]);
        }
    for(const auto& [id,item]:authored)if(item->reusableDevice)
      for(const auto& token:LevelDesign::Split(item->activationCondition,',')) {
        auto condition=token;if(condition.starts_with("!"))condition.erase(0,1);
        for(auto prefix:{"playerInside:","monsterInside:","shutterClosed:","looking:"})if(condition.starts_with(prefix)&&!Find(condition.substr(std::string(prefix).size())))throw std::runtime_error("Missing device condition target: "+id+" / "+token);
      }
    for(const auto&[id,item]:authored)
      for(const auto& token:LevelDesign::Split(item->unlockCondition,',')) {
        auto condition=token;if(condition.starts_with("!"))condition.erase(0,1);
        for(auto prefix:{"playerInside:","monsterInside:","shutterClosed:","fired:","looking:"})if(condition.starts_with(prefix)&&!Find(condition.substr(std::string(prefix).size())))throw std::runtime_error("Missing door unlock condition target: "+id+" / "+token);
      }
    for(const auto&[id,item]:authored){
      if(!item->ownerRoom.empty()&&(!Find(item->ownerRoom)||Find(item->ownerRoom)->role!="room"))throw std::runtime_error("Missing shutter owner room: "+id+" / "+item->ownerRoom);
      if(!item->monitoredShutter.empty()&&(!Find(item->monitoredShutter)||Find(item->monitoredShutter)->role!="shutter"))throw std::runtime_error("Missing monitored shutter: "+id+" / "+item->monitoredShutter);
    }
  }

auto LevelScenario::Encode() const -> std::string {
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
          double(knockPoint.y), double(knockPoint.z), double(knockRoar),
          knockTrapped ? 1.0 : 0.0, knockBroken ? 1.0 : 0.0})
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
      w.String(r.origin.c_str());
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
      w.Bool(l.unreachable);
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
    w.Key("alarmSource");w.String(alarmSource.c_str());
    w.Key("objectiveTarget");w.String(objectiveTarget.c_str());
    w.Key("patrolRoute");w.String(patrolRoute.c_str());
    w.Key("deviceMisses");w.StartObject();for(const auto&[id,count]:deviceMisses){w.Key(id.c_str());w.Int(count);}w.EndObject();
    w.Key("deviceProgress");w.StartObject();for(const auto&[id,count]:deviceProgress){w.Key(id.c_str());w.Int(count);}w.EndObject();
    w.EndObject();
    return {b.GetString(), b.GetSize()};
  }

auto LevelScenario::Decode(const std::string &json) -> bool {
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
      if ((n.Size() != 16 && n.Size() != 19) || b.Size() != 5 || s.Size() != 8 || m.Size()<17 || m.Size()>47 || (m.Size()-15)%2!=0 ||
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
        if (!v.IsArray() || v.Size() < 5 || v.Size() > 6 || !v[0].IsString() ||
            !v[1].IsUint() || !v[2].IsNumber() || !v[3].IsBool() ||
            !v[4].IsArray() || (v.Size() > 5 && !v[5].IsString()))
          return false;
        for (auto &l : v[4].GetArray())
          if (!l.IsString())
            return false;
      }
      for (auto &v : d["lures"].GetArray())
        if (!v.IsArray() || v.Size() < 5 || v.Size() > 6 || !v[0].IsString() ||
            !v[1].IsNumber() || !v[2].IsNumber() || !v[3].IsInt() ||
            !v[4].IsBool() || (v.Size() > 5 && !v[5].IsBool()))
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
      if (n.Size() == 19) {
        t.knockRoar = n[16].GetFloat();
        t.knockTrapped = n[17].GetDouble() != 0;
        t.knockBroken = n[18].GetDouble() != 0;
      }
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
        if (v.Size() > 5 && v[5].IsString()) // older saves have no origin
          r.origin = v[5].GetString();
        if (r.next > r.lines.size())
          return false;
        t.runs.push_back(r);
      }
      for (auto &v : d["lures"].GetArray())
        t.lures.push_back({v[0].GetString(), v[1].GetFloat(), v[2].GetFloat(),
                           v[3].GetInt(), v[4].GetBool(),
                           v.Size() > 5 && v[5].GetBool()}); // older saves: 5 fields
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
      const int count=(m.Size()-15)/2;t.mini.permutation.resize(count);t.mini.colors.resize(count);
      for (int i = 0; i < count; ++i) {
        t.mini.permutation[i] = int(m[15 + i].GetDouble());
        t.mini.colors[i] = int(m[15 + count + i].GetDouble());
      }
      std::set<int> perm(t.mini.permutation.begin(), t.mini.permutation.end());
      std::set<int> expected;for(int i=0;i<count;++i)expected.insert(i);
      if (t.chapter < 1 || t.chapter > 2 || t.stage < 1 || t.stage > 23 ||
          t.mini.index < 0 || t.mini.index > count || (t.mini.running&&t.mini.index>=count) ||
          perm != expected || std::any_of(t.mini.colors.begin(),t.mini.colors.end(),[](int c){return c!=0&&c!=1;}))
        return false;
      t.alarmSource.clear();t.deviceMisses.clear();t.deviceProgress.clear();
      t.patrolRoute.clear();if(d.HasMember("patrolRoute")){if(!d["patrolRoute"].IsString())return false;t.patrolRoute=d["patrolRoute"].GetString();}
      t.objectiveTarget.clear();if(d.HasMember("objectiveTarget")){if(!d["objectiveTarget"].IsString())return false;t.objectiveTarget=d["objectiveTarget"].GetString();}
      if(d.HasMember("alarmSource")){if(!d["alarmSource"].IsString())return false;t.alarmSource=d["alarmSource"].GetString();}
      if(d.HasMember("deviceMisses")){
        if(!d["deviceMisses"].IsObject())return false;
        for(auto it=d["deviceMisses"].MemberBegin();it!=d["deviceMisses"].MemberEnd();++it){if(!it->value.IsInt()||it->value.GetInt()<0||it->value.GetInt()>8)return false;t.deviceMisses[it->name.GetString()]=it->value.GetInt();}
      }
      if(d.HasMember("deviceProgress")){
        if(!d["deviceProgress"].IsObject())return false;
        for(auto it=d["deviceProgress"].MemberBegin();it!=d["deviceProgress"].MemberEnd();++it){if(!it->value.IsInt()||it->value.GetInt()<0||it->value.GetInt()>64)return false;t.deviceProgress[it->name.GetString()]=it->value.GetInt();}
      }
      *this = std::move(t);
      return true;
    } catch (...) {
      return false;
    }
  }

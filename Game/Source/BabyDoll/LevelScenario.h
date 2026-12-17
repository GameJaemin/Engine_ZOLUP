#pragma once
#include "ContentScene.h"
#include "Core/Math/Vector2.h"
#include <map>
#include <set>
#include <string>
#include <vector>

// Game-only deterministic state. No ImGui, renderer, World or asset ownership.
namespace LevelDesign {
std::vector<std::string> Split(const std::string &text,
                                      char delimiter = '|');
struct Run {
  std::string source;
  std::vector<std::string> lines;
  std::size_t next = 0;
  float wait = 0;
  bool arrive = false;
  bool skipping = false; // cutscene skip in progress (transient, not saved)
  // designID of the enter volume that started this run (e.g. the glass patch
  // stepped on). Steps name it "trigger": noise|trigger, move|trigger.
  std::string origin;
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
  // In a no-entry room (toilet) and already investigated from its entrance:
  // its sound no longer calls Stitch (Docs/Stitch_출입제한_설계.md R7). Saved.
  bool unreachable = false;
  // Sound over, Stitch still walking to it (transient, not saved).
  bool investigating = false;
  // Seconds into Stitch's Smash on it; it breaks when his arm lands
  // (lureSmashStrike). -1: not being smashed (transient, not saved).
  float smash = -1;
};
struct MiniGame {
  std::string mode, source;
  int successes = 0, misses = 0, index = 0;
  bool running = false;
  float time = 10, marker = 0, track = 0, target = .5f, ballX = .5f,
        ballY = .5f, vx = .33f, vy = .21f;
  std::vector<int> permutation{0, 1, 2, 3, 4}, colors=std::vector<int>(5);
  unsigned random = 0x6d2b79f5u;
  // QA UI-01/02: 1 while the solved puzzle stays on screen (green) for
  // resultTime more seconds before it closes and signals. Not saved.
  int result = 0;
  float resultTime = 0;
  unsigned Next();
  void Start(float seconds,int count=5);
  // 0: ongoing/start, 1: solved, -1: mistake, -2: alarm after third mistake.
  int Input(int color, float seconds,int required=5,int mistakeLimit=3);
  int Fail(int mistakeLimit=3);
  bool Press(float baseWindow=.08f,float bonus=.14f);
};
// Design: every open of a puzzle is a new random layout (wiring colours,
// generator target), not the same memorisable sequence.
void SeedMiniGame(MiniGame &m, const std::string &device, float time);
} // namespace LevelDesign
struct LevelScenario {
  std::map<std::string, float> tuning;
  float Tune(const std::string &key, float fallback) const {
    auto it = tuning.find(key);
    return it == tuning.end() ? fallback : it->second;
  }
  float ShutterBreakDuration(bool generatorAlarm,const std::string& id={}) const;
  float ShutterSecondsLeft(const LevelDesign::Shutter& shutter,bool generatorAlarm,const std::string& id={}) const;
  int chapter = 1, stage = 1, sectionDeaths = 0;
  float time = 0, cut = 0, moveTimeout = 0, ride = 0, rideElapsed = 0,
        monsterBelt = -1, alarmTime = 0;
  // Scenario time the player stepped off the up belt while Stitch still rides
  // (-1: not yet). Not saved: a restore starts the landing grace again.
  float beltLandTime = -1;
  // Down belt (ride 1): distance travelled along the belt path and sideways
  // offset from its centre line (cm). Transient: a save never happens mid-ride.
  // beltS < 0: just boarded, taken from where the player stands on the belt.
  float beltS = 0, beltU = 0;
  // Stepping off the down belt (ride 4): from the belt edge to the landing spot.
  Vector3 beltStepFrom, beltStepTo;
  bool beltStepUp = false; // the step-off ends the up ride (b1.top) rather than the down one
  // knock|<id>: scripted knocks on a door or shutter (transient; the run waits).
  std::string knockScriptID;
  float knockScriptTime = -1, knockScriptInterval = 1;
  int knockScriptCount = 0, knockScriptDone = 0;
  bool visible = false, scriptMonster = true, moving = false,
       forceHeart = false, saveRequested = false, assist = false;
  std::string objective = "Follow the curtain light", subtitle, readID, moveID,
              cameraID, knockID, closedID, rideID;
  // break|<hiding table>: the scripted walk ends at the spot beside the table
  // (moveGoal) instead of the table itself (transient; the run waits on it).
  Vector3 moveGoal;
  bool moveToGoal = false;
  Vector3 knockPoint;
  float knockTime = 0;
  // Walking to the knock spot: the nearest he has come, and seconds without
  // coming 20 cm nearer. A spot he cannot reach is given up (knockGiveUpSeconds).
  float knockApproachBest = 1e9f, knockApproachStall = 0;
  // A door given up that way is not knocked again for a while (transient).
  std::string knockSkipID;
  float knockSkipTime = 0;
  // smashloop: seconds into the current strike at the target (-1 idle).
  // The target itself is the saved flag "smashloop:<id>".
  float smashLoopTime = -1;
  float attackTime = -1; // attack|<id>: time into the scripted smash (strikes thud like smashloop)
  // Flag "pathtables" (1F): the sound spot whose straight line was last checked
  // for a hiding table in the way (transient; a restore checks again).
  Vector3 pathTableGoal;
  bool pathTableChecked = false;
  // Card door stand-off (monsterCannotOpen): door Stitch waits at, and for how long.
  // checkpoint|yaw : respawn facing for the pending save (v5 SpawnFacing). -1 = player yaw.
  float saveFacing = -1;
  // Knocking: resume a chase after the knocks (else keep investigating).
  bool knockChase = true;
  // v5 5.1.3 confinement: trapped Stitch roars before knocking and again after
  // the door breaks (knockRoar counts down the current roar).
  bool knockTrapped = false, knockBroken = false;
  float knockRoar = 0;
  // radiosay: line typed above the radio (UI only; not saved).
  std::string radioSayID, radioSay;
  float radioSaySince = -100;
  std::string doorWaitID;
  float doorWait = 0;
  // No-entry room (1F toilets): near its entrance, where Stitch last moved and
  // seconds since. Stuck against the frame he stands and waits (transient).
  Vector3 noEntryStallFrom{};
  float noEntryStall = 0;
  // Cargo card read in progress (transient): seconds held and reader id.
  float cargoRead = 0;
  std::string cargoReader;
  int knockCount = 0, alarmCount = 0;
  std::map<std::string, bool> flags;
  std::map<std::string,int> deviceMisses;
  std::map<std::string,int> deviceProgress; // generator steps kept after closing the puzzle
  std::string alarmSource;
  // The route Stitch was last put on by patrol|<route> (or the B1F route). Saved
  // with the checkpoint so a respawn does not keep the route of where he was
  // when the player died (QA AI-04).
  std::string patrolRoute;
  std::string objectiveTarget;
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
  void Bind(const ContentDocument &document);
  bool Flag(const std::string &name) const {
    auto it = flags.find(name);
    return it != flags.end() && it->second;
  }
  // 1F TRG01_08: Stitch has broken the exhibition table he smashes in the
  // cutscene. It is the first (tutorial) table now; older maps break the
  // dedicated "break.table".
  bool ExhibitTableBroken() const {
    return Flag("broken:L1:lv4qmw2wxfogo") || Flag("broken:break.table");
  }
  std::string Encode() const;
  bool Decode(const std::string &json);
};

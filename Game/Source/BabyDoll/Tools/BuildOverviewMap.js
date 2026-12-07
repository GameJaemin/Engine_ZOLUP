// Builds Game/Content/Maps/Map_Overview.level.json: one copy of every content
// kit prefab (and a few Map_Prototype-only examples), laid out on a grid and
// grouped into folders, so each authoring component can be inspected and
// copied by hand. Objects are plain (not prefab instances).
//   node Game/Source/BabyDoll/Tools/BuildOverviewMap.js
const fs = require("fs");
const path = require("path");
const crypto = require("crypto");

const ROOT = path.resolve(__dirname, "../../../..");
const PREFABS = path.join(ROOT, "Game/Content/Prefabs/Kit");
const PROTOTYPE = path.join(ROOT, "Game/Content/Maps/Map_Prototype.level.json");
const PLAYER = path.join(ROOT, "Game/Content/Prefabs/Characters/Player.prefab.json");
const OUT = path.join(ROOT, "Game/Content/Maps/Map_Overview.level.json");

const read = (p) => JSON.parse(fs.readFileSync(p, "utf8").replace(/^﻿/, ""));
const prototype = read(PROTOTYPE);
const prototypeById = Object.fromEntries(prototype.objects.map((o) => [o.id, o]));

const objects = [];
let activeCamera = "";

// Copies `list` (a root and its subtree) with fresh IDs and returns the new root.
function copyTree(list, rootId, { name, folder, position }) {
  const ids = Object.fromEntries(list.map((o) => [o.id, crypto.randomUUID()]));
  const remap = (v) => {
    if (typeof v === "string") return ids[v] ?? v;
    if (Array.isArray(v)) return v.map(remap);
    if (v && typeof v === "object") return Object.fromEntries(Object.entries(v).map(([k, x]) => [k, remap(x)]));
    return v;
  };
  let root;
  for (const src of list) {
    const o = remap(structuredClone(src));
    for (const c of o.components)
      if (c.fields && "identityOwner" in c.fields) c.fields.identityOwner = o.id; // own design ID, not the source's
    if (src.id === rootId) {
      root = o;
      o.name = name;
      if (folder) o.folder = folder;
      if (position) o.components[0].fields.position = position;
    }
    objects.push(o);
  }
  return root;
}

function prefab(file, name, folder, position) {
  const d = read(file === "Player" ? PLAYER : path.join(PREFABS, file + ".prefab.json"));
  return copyTree(d.objects, d.rootObject, { name, folder, position });
}

function fromPrototype(sourceName, componentType, name, folder, position) {
  const src = prototype.objects.find(
    (o) => o.name === sourceName && o.components.some((c) => c.type === componentType));
  if (!src) throw new Error(`Map_Prototype has no "${sourceName}" with ${componentType}`);
  const list = [];
  const stack = [src.id];
  while (stack.length) {
    const o = prototypeById[stack.pop()];
    list.push(o);
    stack.push(...(o.children ?? []));
  }
  return copyTree(list, src.id, { name, folder, position });
}

const SETUP = "0 게임 기본 (필수)";
const STRUCTURE = "1 구조물";
const INTERACT = "2 상호작용";
const LOGIC = "3 트리거 · 퍼즐";
const EXTRA = "4 기타 (Map_Prototype 예시)";

// 0. Game setup: rig (Stitch, camera, rules), player character, floor, starts, patrol.
const game = prefab("BabyDoll Game", "BabyDoll Game  [ContentMap + GameRules]", SETUP, [0, 0, 0]);
for (const o of objects)
  if (o.components.some((c) => c.type === "ContentMapComponent")) activeCamera = o.id; // the game view camera

const floor = prefab("Floor", "바닥  [GroundContentComponent]", SETUP, [0, 0, 0]);
const ground = floor.components.find((c) => c.type === "GroundContentComponent").fields;
ground.halfExtents = [1600, 10, 1600];
ground.collision = true;
const floorArt = objects.find((o) => o.id === floor.children[0]);
floorArt.components[0].fields.scale = [32, 0.2, 32]; // Box.gltf is 100 units: 1600*2/100

fromPrototype("Editor graybox lighting (off in Play)", "PrototypeEditorPreviewComponent",
  "에디터 조명  [PrototypeEditorPreviewComponent]", SETUP, [0, 2000, 0]);
// The player starts where the Player prefab is placed, facing its forward.
const player = prefab("Player", "플레이어 캐릭터  [GameRigComponent role=player]", SETUP, [0, 0, 1350]);
player.components[0].fields.rotationQuaternion = [0, 1, 0, 0]; // face the rows (-z)
// Optional: an enabled Player Start overrides the Player's placed pose. Kept off here.
const start = prefab("Player Start", "플레이어 시작 (선택 · 꺼짐)  [PlayerStartContentComponent]", SETUP, [-300, 0, 1350]);
start.components.find((c) => c.type === "PlayerStartContentComponent").fields.enabled = false;
prefab("Enemy Start", "스티치 시작  [EnemyStartContentComponent]", SETUP, [1350, 0, -1350]);
prefab("Patrol Route", "순찰 경로  [PatrolRouteComponent]", SETUP, [700, 0, -1450]);

// 1. Structure (row z = -900).
prefab("Wall", "벽  [CollisionContentComponent]", STRUCTURE, [0, 0, -1550]);
prefab("Door", "문  [DoorContentComponent]", STRUCTURE, [-900, 0, -900]);
prefab("Crawl Passage", "기어가는 통로  [PassageContentComponent]", STRUCTURE, [-450, 0, -900]);
prefab("Shutter", "셔터  [ShutterContentComponent]", STRUCTURE, [0, 0, -900]);
prefab("Glass Tile", "유리 바닥  [GlassContentComponent]", STRUCTURE, [450, 0, -900]);
prefab("Block", "가구·기둥 충돌 상자  [CollisionContentComponent]", STRUCTURE, [900, 0, -900]);
prefab("Room", "방 영역  [AreaContentComponent]", STRUCTURE, [1300, 0, -900]);

// 2. Interaction (row z = -300).
prefab("Hiding Spot", "은신처  [HidingContentComponent + 앵커 3개]", INTERACT, [-900, 0, -300]);
prefab("Pickup", "줍는 물건  [PickupContentComponent]", INTERACT, [-450, 0, -300]);
prefab("Lure", "유인 인형  [LureContentComponent]", INTERACT, [0, 0, -300]);
prefab("Marker", "마커  [MarkerContentComponent]", INTERACT, [450, 0, -300]);
prefab("Sound Loop", "게임 사운드 루프  [Marker + ObjectSoundEventComponent]", INTERACT, [900, 0, -300]);
prefab("Ambient Sound", "환경음  [SoundEmitterContentComponent]", INTERACT, [1350, 0, -300]);

// 3. Triggers and puzzles (row z = 300).
prefab("Trigger", "트리거  [TriggerContentComponent + 실행 단계]", LOGIC, [-900, 0, 300]);
prefab("Generator Puzzle", "발전기 퍼즐  [GeneratorPuzzleComponent]", LOGIC, [-350, 0, 300]);
prefab("Wiring Puzzle", "배선 퍼즐  [WiringPuzzleComponent]", LOGIC, [250, 0, 300]);
prefab("Switch", "스위치  [SwitchContentComponent + 실행 단계]", LOGIC, [1350, 0, 300]);
prefab("Checkpoint", "체크포인트  [CheckpointContentComponent]", LOGIC, [-1350, 0, 300]);
prefab("Security Panel", "보안 제어판  [SecurityPanelContentComponent · 감시 셔터]", LOGIC, [850, 0, 300]);

// 4. Examples that only exist in Map_Prototype (row z = 900).
prefab("Conveyor", "컨베이어  [ConveyorContentComponent · 탑승·하차 위치]", EXTRA, [-900, 0, 900]);
fromPrototype("Authored room light", "ProximityLightComponent",
  "근접 조명  [PointLight + ProximityLight]", EXTRA, [-200, 300, 900]);
prefab("Breakable", "깨지는 물건  [BreakableContentComponent]", INTERACT, [400, 0, 900]);
prefab("Noise Prop", "소리 나는 물건  [NoisePropContentComponent]", INTERACT, [800, 0, 900]);
prefab("Sign", "표지판  [ReadableContentComponent · 안내 문구]", INTERACT, [1200, 0, 900]);

// Content pieces pivot at the centre of their box (as in Map_Prototype): stand
// them on the floor by raising the root half the box height. Start markers,
// markers and the floor itself stay at floor level; explicit heights are kept.
const FLOOR_LEVEL = new Set(["GroundContentComponent", "PlayerStartContentComponent",
  "EnemyStartContentComponent", "MarkerContentComponent", "SoundEmitterContentComponent"]);
for (const o of objects) {
  if (!o.folder) continue;
  const content = o.components.find((c) => c.fields && Array.isArray(c.fields.halfExtents));
  const position = o.components[0].fields.position;
  if (content && !FLOOR_LEVEL.has(content.type) && position[1] === 0)
    position[1] = content.fields.halfExtents[1];
}

if (!activeCamera) throw new Error("BabyDoll Game prefab has no camera");
fs.writeFileSync(OUT, JSON.stringify({ activeCamera, objects }, null, "\t") + "\n", "utf8");
console.log(`Wrote ${path.relative(ROOT, OUT)}: ${objects.length} objects`);

// Level_Main: L_1F_BabyDoll을 그대로 복사하고, 그 아래에 L_B1F_Factory를 붙인다.
// - 1층 부분은 L_1F_BabyDoll과 같다(오브젝트·폴더·이름·순서). 바뀌는 것은 한 맵으로 돌기 위해
//   꼭 필요한 셋뿐: 맵 세션의 nextLevel/firstLevel/startChapter, 계단(Level Transition →
//   Floor Transition), 지하 챕터 전용 수치(이름이 2로 끝나는 규칙)는 지하 1층 맵 값.
// - 원본 두 맵은 읽기만 한다. 원본이 바뀌면 이 스크립트를 다시 돌려 Level_Main을 새로 만든다.
// - 1층은 좌표 그대로, 지하 1층은 루트 오브젝트만 Y로 B1F_OFFSET_Y 내린다(XZ 그대로라
//   MapPlans.json 지도 핀이 그대로 맞는다). 게임은 y -100 아래를 지하로 본다(SplitFloorsByHeight).
// - 두 맵이 같은 ID로 가진 리그 오브젝트(맵 세션, 게임 설정, 카메라, 트리거 probe 등)는 1층 것만 남긴다.
// - 맵 세션은 하나: nextLevel 없음, firstLevel은 Level_Main 자신, startChapter 1 → 두 챕터를 한 맵에서 돈다.
// - 1층 계단의 Level Transition(맵 로드)은 Floor Transition(같은 맵 안 이동)으로 바꾼다.
// 사용: node Tools/Migration/level_main_merge_20261217.mjs
import fs from "node:fs";

const F1 = "Game/Content/Maps/L_1F_BabyDoll.level.json";
const B1 = "Game/Content/Maps/L_B1F_Factory.level.json";
const OUT = "Game/Content/Maps/Level_Main.level.json";
const B1F_OFFSET_Y = -3000;
const FLOOR_TRANSITION_PREFAB = "Game/Content/Prefabs/Kit/Floor Transition.prefab.json";
const LEVEL_TRANSITION_PREFAB = "Game/Content/Prefabs/Kit/Level Transition.prefab.json";
// 지하 1층 맵 전용 하늘·조명 오브젝트: 1층 Hdri(같은 HDR, 같은 세기)와 겹치므로 뺀다.
const B1F_DROP_NAMES = new Set(["B1F | Lighting"]);
// 지하 1층 맵의 플레이어 시작점: 플레이어는 1층에서 시작하고 지하에는 b1.start 마커로 도착한다.
const B1F_DROP_PREFABS = new Set(["Game/Content/Prefabs/Kit/Player Start.prefab.json"]);
// 지하 챕터(…2) 수치는 지하 1층 맵 값을 쓴다.
const B1F_RULE_KEYS = /2$/;

const read = (path) => JSON.parse(fs.readFileSync(path, "utf8"));
const f1 = read(F1);
const b1 = read(B1);
const floorPrefab = read(FLOOR_TRANSITION_PREFAB);
const levelPrefab = read(LEVEL_TRANSITION_PREFAB);

const f1Ids = new Set(f1.objects.map((o) => o.id));
// 자식: children 목록과, 프리팹 인스턴스가 addedObjects로 붙인 오브젝트(레벨 최상위에 따로 저장된다).
const childrenOf = (o) => [...(o.children ?? []), ...(o.addedObjects ?? []).flatMap((a) => a.children ?? [])];
const childIds = (objects) => new Set(objects.flatMap(childrenOf));

// 지하 1층에서 뺄 오브젝트: 1층과 ID가 같은 것, 하늘·조명 중복, 그리고 그 자식들.
const b1ById = new Map(b1.objects.map((o) => [o.id, o]));
const drop = new Set();
const dropTree = (id) => {
	if (drop.has(id)) return;
	drop.add(id);
	const o = b1ById.get(id);
	for (const c of o ? childrenOf(o) : []) dropTree(c);
};
for (const o of b1.objects) if (f1Ids.has(o.id) || B1F_DROP_NAMES.has(o.name) || B1F_DROP_PREFABS.has(o.prefab)) dropTree(o.id);
const sharedIds = b1.objects.filter((o) => f1Ids.has(o.id));
console.log(`지하 1층에서 뺀 오브젝트 ${drop.size}개 (1층과 같은 ID ${sharedIds.length}개: ${sharedIds.map((o) => o.name).join(", ")})`);

const b1Children = childIds(b1.objects);
const b1Kept = b1.objects
	.filter((o) => !drop.has(o.id))
	.map((o) => (o.children ? { ...o, children: o.children.filter((c) => !drop.has(c)) } : o))
	.map((o) =>
		o.addedObjects
			? { ...o, addedObjects: o.addedObjects.map((a) => ({ ...a, children: (a.children ?? []).filter((c) => !drop.has(c)) })) }
			: o,
	);

// 루트(어느 오브젝트의 자식도 아닌 것)만 옮긴다. 자식은 부모를 따라간다.
let moved = 0;
for (const o of b1Kept) {
	if (b1Children.has(o.id)) continue;
	// 게임 리그(스티치 빨간 조명 등)는 세션이 매 프레임 자리를 잡는다: 층과 무관하다.
	if (o.components?.some((c) => c.type === "GameRigComponent")) continue;
	if (o.prefab) {
		o.transform.position[1] += B1F_OFFSET_Y;
	} else {
		const t = o.components?.find((c) => c.type === "TransformComponent");
		if (!t) throw new Error(`Transform 없는 루트: ${o.name}`);
		t.fields.position[1] += B1F_OFFSET_Y;
		// 단계별로 움직이는 조명은 그 위치도 같은 공간(루트면 월드)이다.
		const stage = o.components.find((c) => c.type === "LightStageComponent");
		for (const n of [2, 3])
			if (stage?.fields[`stage${n}Moves`]) stage.fields[`stage${n}Position`][1] += B1F_OFFSET_Y;
	}
	if ((o.overrides ?? []).some((ov) => ov.component === "LightStageComponent" && /Position$/.test(ov.field)))
		throw new Error(`프리팹 LightStage 위치 덮어쓰기는 아직 옮기지 않음: ${o.name}`);
	++moved;
}
console.log(`지하 1층 루트 ${moved}개를 Y ${B1F_OFFSET_Y} 옮김`);

// 지하 스티치: 한 맵에 스티치가 둘이므로 지하 것은 GameRig 역할 stitchBasement로 둔다
// (ScenarioStitchActors가 챕터 2에서 이 리그로 바꾼다). Map_Prototype 합본과 같은 방식.
const STITCH_PREFAB = "Game/Content/Prefabs/Characters/Stitch.prefab.json";
const stitchRoot = read(STITCH_PREFAB).rootObject;
const basementStitches = b1Kept.filter((o) => o.prefab === STITCH_PREFAB);
if (basementStitches.length !== 1) throw new Error(`지하 1층 스티치 프리팹이 ${basementStitches.length}개`);
for (const o of basementStitches) {
	o.overrides = (o.overrides ?? []).filter((ov) => !(ov.component === "GameRigComponent" && ov.field === "role"));
	o.overrides.push({ target: stitchRoot, targetName: "Stitch", component: "GameRigComponent", field: "role", value: "stitchBasement" });
	console.log(`지하 스티치 역할 stitchBasement: ${o.name}`);
}

// 1층: L_1F_BabyDoll 복사본에서 시작한다.
const main = structuredClone(f1);
const f1Objects = main.objects;
const session = f1Objects.find((o) => o.components?.some((c) => c.type === "PrototypeMapComponent"));
const map = session.components.find((c) => c.type === "PrototypeMapComponent");
// firstLevel: 클리어 화면의 다시 하기·타이틀로가 이 맵을 처음부터 다시 연다(1층 시작 / 1층 타이틀).
Object.assign(map.fields, { nextLevel: "", firstLevel: OUT, startChapter: 1 });

const rulesOf = (objects) =>
	objects.flatMap((o) => o.components ?? []).find((c) => c.type === "GameRulesComponent")?.fields;
const rules = rulesOf(f1Objects);
const b1Rules = rulesOf(b1.objects);
for (const [key, value] of Object.entries(b1Rules))
	if (B1F_RULE_KEYS.test(key) && JSON.stringify(rules[key]) !== JSON.stringify(value)) {
		console.log(`규칙 ${key}: ${rules[key]} → ${value} (지하 1층 값)`);
		rules[key] = value;
	}

// 1층 계단 Level Transition → Floor Transition (같은 자리, 같은 상자 크기).
const levelRoot = levelPrefab.rootObject;
const floorRoot = floorPrefab.rootObject;
const stairs = f1Objects.filter((o) => o.prefab === LEVEL_TRANSITION_PREFAB);
if (stairs.length !== 1) throw new Error(`1층 Level Transition이 ${stairs.length}개`);
for (const o of stairs) {
	o.prefab = FLOOR_TRANSITION_PREFAB;
	o.name = "1F 계단 → B1F (Floor Transition)";
	for (const ov of o.overrides ?? []) {
		if (ov.target !== levelRoot) throw new Error(`알 수 없는 덮어쓰기 대상: ${o.name}`);
		ov.target = floorRoot;
		ov.targetName = "Floor Transition";
		if (ov.component === "LevelTransitionComponent") throw new Error(`Level Transition 값 덮어쓰기가 있음: ${o.name}`);
	}
}

// 지하 1층은 B1F 폴더 아래에 붙인다(1층 폴더는 그대로).
const b1Objects = b1Kept.map((o) => ({ ...o, folder: o.folder ? `B1F/${o.folder}` : "B1F" }));
const objects = [...f1Objects, ...b1Objects];
const folders = [...main.folders, "B1F", ...b1.folders.map((f) => `B1F/${f}`)];

// 검사: ID 유일, 자식 참조가 모두 있음, 맵 세션 하나.
const ids = new Set();
for (const o of objects) {
	if (ids.has(o.id)) throw new Error(`ID 중복: ${o.name}`);
	ids.add(o.id);
}
for (const o of objects) for (const c of childrenOf(o)) if (!ids.has(c)) throw new Error(`없는 자식 ${c}: ${o.name}`);
const sessions = objects.filter((o) => o.components?.some((c) => c.type === "PrototypeMapComponent"));
if (sessions.length !== 1) throw new Error(`맵 세션이 ${sessions.length}개`);

const out = { ...main, folders, objects };
fs.writeFileSync(OUT, JSON.stringify(out, null, "\t").replace(/\n/g, "\r\n") + "\r\n");
console.log(`${OUT}: 오브젝트 ${objects.length}개 (1층 ${f1Objects.length}, 지하 1층 ${b1Kept.length})`);

// L_B1F: 정적 gltf "유리 파편"(SM_GlassShards_Only ~ .005, 6조각)을
// 밟으면 소리가 나는 Glass Tile 프리팹 6개로 바꾼다.
// - 자리·회전은 B1F_GlassShards.gltf 노드에서 가져온다 (m → cm).
// - 겉모습은 같은 B1F 메시/머티리얼을 Art 오버라이드로 넣어 그대로 둔다.
// - 밟기 판정 반경은 파편 패치 크기(반폭 ~160cm)에 맞춘다.
// 사용: node Tools/Migration/b1f_glass_shards_sound_20261215.mjs
import fs from "node:fs";
import crypto from "node:crypto";

const LEVEL = "Game/Content/Maps/L_B1F_Factory.level.json";
const GLTF = "Game/Content/BabyDoll/B1F/Props/B1F_GlassShards/B1F_GlassShards.gltf";
const OLD_ID = "162005dd-1285-59b7-9700-f7115a3b601a";
const PREFAB = "Game/Content/Prefabs/Kit/Glass Tile.prefab.json";
const ART = "0a77d487-d13e-4173-9638-c542e519bfd6";
const FUNC = "3fe98166-971e-4b75-9846-d7be8cd6aa2e";
const FOLDER = "B1F_Props/유리 파편";

let text = fs.readFileSync(LEVEL, "utf8");
const gltf = JSON.parse(fs.readFileSync(GLTF, "utf8"));

// 옛 gltf 인스턴스 블록을 찾는다: `{\n\t\t\t"id": OLD_ID ... \n\t\t}`
const idAt = text.indexOf(`"id": "${OLD_ID}"`);
if (idAt < 0) throw new Error("유리 파편 gltf 인스턴스가 없습니다 (이미 바뀌었나요?)");
const start = text.lastIndexOf("{", idAt);
const end = text.indexOf("\n\t\t}", idAt) + "\n\t\t}".length;
const block = text.slice(start, end);
if (!block.includes("B1F_GlassShards.gltf") || !block.includes('"transform"'))
	throw new Error("예상과 다른 블록입니다");
if (block.includes('"overrides"')) throw new Error("옛 인스턴스에 오버라이드가 있습니다: 수동 확인 필요");

const f = (v) => {
	const r = Math.round(v * 10000) / 10000;
	return Number.isInteger(r) ? r.toFixed(1) : String(r);
};
const vec = (a) => `[${a.map(f).join(", ")}]`;
const uuid = (seed) => {
	const h = crypto.createHash("sha1").update("b1f-glass-shard/" + seed).digest("hex");
	return `${h.slice(0, 8)}-${h.slice(8, 12)}-5${h.slice(13, 16)}-${((parseInt(h[16], 16) & 3) | 8).toString(16)}${h.slice(17, 20)}-${h.slice(20, 32)}`;
};
const ov = (target, targetName, component, field, value) =>
	`{\n\t\t\t\t\t"target": "${target}",\n\t\t\t\t\t"targetName": "${targetName}",\n\t\t\t\t\t"component": "${component}",\n\t\t\t\t\t"field": "${field}",\n\t\t\t\t\t"value": ${value}\n\t\t\t\t}`;

const nodes = gltf.scenes[0].nodes.map((i) => gltf.nodes[i]);
const instances = nodes.map((n, i) => {
	const t = (n.translation ?? [0, 0, 0]).map((v) => v * 100);
	const r = n.rotation ?? [0, 0, 0, 1];
	const overrides = [
		ov(ART, "Art (replaceable)", "TransformComponent", "position", "[0.0, -3.7, 0.0]"),
		ov(ART, "Art (replaceable)", "TransformComponent", "scale", "[1.0, 1.0, 1.0]"),
		ov(ART, "Art (replaceable)", "StaticMeshComponent", "mesh", `{\n\t\t\t\t\t\t"path": "${GLTF}|#0"\n\t\t\t\t\t}`),
		ov(ART, "Art (replaceable)", "StaticMeshComponent", "materials", `[{\n\t\t\t\t\t\t\t"path": "${GLTF}|${gltf.materials[0].name}"\n\t\t\t\t\t\t}]`),
		ov(FUNC, "Glass Tile · 기능", "GlassContentComponent", "interactionRadius", "165.0"),
		ov(FUNC, "Glass Tile · 기능", "GlassContentComponent", "halfExtents", "[160.0, 4.0, 160.0]"),
	];
	return `{\n\t\t\t"id": "${uuid(n.name)}",\n\t\t\t"name": "${n.name}",\n\t\t\t"folder": "${FOLDER}",\n\t\t\t"prefab": "${PREFAB}",\n\t\t\t"transform": {\n\t\t\t\t"position": ${vec([t[0], 0, t[2]])},\n\t\t\t\t"rotation": ${vec(r)},\n\t\t\t\t"scale": [1.0, 1.0, 1.0]\n\t\t\t},\n\t\t\t"overrides": [${overrides.join(", ")}]\n\t\t}`;
});

text = text.slice(0, start) + instances.join(", ") + text.slice(end);

// 폴더 목록에 새 하위 폴더를 넣는다.
const foldersAt = text.indexOf('"folders": [');
const foldersEnd = text.indexOf("]", foldersAt);
if (!text.slice(foldersAt, foldersEnd).includes(`"${FOLDER}"`))
	text = text.slice(0, foldersEnd) + `, "${FOLDER}"` + text.slice(foldersEnd);

JSON.parse(text); // 깨지지 않았는지 확인
fs.writeFileSync(LEVEL, text);
console.log(`유리 파편 ${instances.length}개를 Glass Tile 프리팹으로 바꿨습니다.`);

// L_B1F: 카메라가 천장(과 1층에서 본 상층 바닥)을 뚫고 나가 벽 너머가 보이는 문제를 고친다.
// - B1F 천장 상자는 BlockAll 프리셋이라 SceneryCollision(카메라 팔 충돌)에 들어가지 않는다.
// - 상층 바닥은 SceneryFloor라 걷는 면일 뿐 카메라를 막지 않는다.
// 1F와 같이 CameraCeilingComponent를 붙여, 그 메시 삼각형이 카메라 팔만 막게 한다
// (이동·길찾기·소리에는 영향 없음). 메시 없는 "충돌만" 바닥은 막을 삼각형이 없어 뺀다.
// 사용: node Tools/Migration/b1f_camera_ceiling_20261215.mjs
import fs from "node:fs";

const LEVEL = "Game/Content/Maps/L_B1F_Factory.level.json";
const FOLDERS = /^B1F_(Ceiling|Floor_Upper)$/;

let text = fs.readFileSync(LEVEL, "utf8");
const level = JSON.parse(text);
const targets = level.objects.filter(
	(o) =>
		FOLDERS.test(o.folder ?? "") &&
		o.components?.some((c) => c.type === "StaticMeshComponent") &&
		!o.components.some((c) => c.type === "CameraCeilingComponent")
);

const mark = `, {\n\t\t\t\t\t"type": "CameraCeilingComponent",\n\t\t\t\t\t"fields": {\n\t\t\t\t\t\t"blockCamera": true\n\t\t\t\t\t}\n\t\t\t\t}`;
for (const o of targets) {
	const at = text.indexOf(`"id": "${o.id}"`);
	if (at < 0) throw new Error(`오브젝트를 못 찾음: ${o.name}`);
	const close = text.indexOf("\n\t\t\t\t}]", at); // components 배열의 끝
	const next = text.indexOf('\n\t\t}, {', at);
	if (close < 0 || (next >= 0 && close > next)) throw new Error(`components 끝을 못 찾음: ${o.name}`);
	const insertAt = close + "\n\t\t\t\t}".length;
	text = text.slice(0, insertAt) + mark + text.slice(insertAt);
	console.log(`+ CameraCeilingComponent: ${o.name}`);
}

const check = JSON.parse(text);
const added = check.objects.filter((o) => targets.some((t) => t.id === o.id) && o.components.some((c) => c.type === "CameraCeilingComponent"));
if (added.length !== targets.length) throw new Error("일부 오브젝트에 붙지 않았습니다");
fs.writeFileSync(LEVEL, text);
console.log(`${targets.length}개 오브젝트가 이제 카메라를 막습니다.`);

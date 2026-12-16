// BabyDoll 최종 사운드(사운드 파트 Final 폴더)를 게임 음원으로 옮긴다.
//   node Tools/AssetPipeline/PrepareFinalSound.mjs [Final 폴더]
// 기본 원본: D:/D_Download/Final/Final/Final. 출력: Game/Content/BabyDoll/Audio/Final.
// 선택 기준(2026-12-16): 사운드 파트 폴더의 " O" 표시 파일. 표시가 없는 항목은 이전 선택을, 음악·퍼즐은 엑셀을 따른다.
// - 대부분은 그대로 48kHz 16-bit로 다시 쓴다(채널 유지).
// - 괴물 소리는 벽 너머용 650Hz 저역통과 버전(_wall)을 같이 만든다(기존 큐 muffledFiles 규칙).
// - 음악: 루프 구간을 자르고 이음새를 크로스페이드, 44.1kHz는 48kHz로 변환.
//   포토존 오르골은 3D 재생이라 모노로 합치고 낡은 노이즈를 더한다.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const source = path.resolve(process.argv[2] ?? 'D:/D_Download/Final/Final/Final');
const output = path.join(root, 'Game/Content/BabyDoll/Audio/Final');
const RATE = 48000;

function readWav(file) {
	const b = fs.readFileSync(file);
	if (b.toString('ascii', 0, 4) !== 'RIFF' || b.toString('ascii', 8, 12) !== 'WAVE') throw new Error(`not a wav: ${file}`);
	let o = 12, fmt, start, size;
	while (o + 8 <= b.length) {
		const id = b.toString('ascii', o, o + 4), sz = b.readUInt32LE(o + 4);
		if (id === 'fmt ') fmt = { tag: b.readUInt16LE(o + 8), ch: b.readUInt16LE(o + 10), sr: b.readUInt32LE(o + 12), bits: b.readUInt16LE(o + 22) };
		if (id === 'data') { start = o + 8; size = Math.min(sz, b.length - start); }
		o += 8 + sz + (sz & 1);
	}
	if (!fmt || start === undefined) throw new Error(`no fmt/data: ${file}`);
	const bytes = fmt.bits / 8, frames = Math.floor(size / (bytes * fmt.ch));
	const ch = Array.from({ length: fmt.ch }, () => new Float32Array(frames));
	for (let i = 0; i < frames; i++)
		for (let c = 0; c < fmt.ch; c++) {
			const p = start + (i * fmt.ch + c) * bytes;
			ch[c][i] = fmt.tag === 3 ? b.readFloatLE(p) : bytes === 2 ? b.readInt16LE(p) / 32768 : bytes === 3 ? b.readIntLE(p, 3) / 8388608 : b.readInt32LE(p) / 2147483648;
		}
	return { sr: fmt.sr, ch };
}

function writeWav(file, { sr, ch }) {
	const frames = ch[0].length, n = ch.length, data = frames * n * 2;
	const b = Buffer.alloc(44 + data);
	b.write('RIFF', 0); b.writeUInt32LE(36 + data, 4); b.write('WAVE', 8);
	b.write('fmt ', 12); b.writeUInt32LE(16, 16); b.writeUInt16LE(1, 20); b.writeUInt16LE(n, 22);
	b.writeUInt32LE(sr, 24); b.writeUInt32LE(sr * n * 2, 28); b.writeUInt16LE(n * 2, 32); b.writeUInt16LE(16, 34);
	b.write('data', 36); b.writeUInt32LE(data, 40);
	let peak = 0;
	for (let i = 0; i < frames; i++)
		for (let c = 0; c < n; c++) {
			const v = Math.max(-1, Math.min(1, ch[c][i]));
			peak = Math.max(peak, Math.abs(v));
			// 삼각 디더 후 16-bit
			const d = (Math.random() - Math.random()) / 32768;
			b.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round((v + d) * 32767))), 44 + (i * n + c) * 2);
		}
	fs.mkdirSync(path.dirname(file), { recursive: true });
	fs.writeFileSync(file, b);
	return peak;
}

// 블랙먼 창 sinc 리샘플(32탭). 드론·음악용이라 품질보다 위상 무해함이 중요하다.
function resample(audio, rate) {
	if (audio.sr === rate) return audio;
	const ratio = audio.sr / rate, cutoff = Math.min(1, 1 / ratio), half = 16, phases = 1024;
	// 소수 위치를 1024단계로 나눈 탭 표(정규화 포함)
	const table = Array.from({ length: phases }, (_, p) => {
		const frac = p / phases, taps = new Float32Array(2 * half);
		let sum = 0;
		for (let j = 0; j < 2 * half; j++) {
			const t = frac + half - 1 - j;
			const sinc = t === 0 ? 1 : Math.sin(Math.PI * t * cutoff) / (Math.PI * t * cutoff);
			const u = (t + half) / (2 * half);
			taps[j] = sinc * (0.42 - 0.5 * Math.cos(2 * Math.PI * u) + 0.08 * Math.cos(4 * Math.PI * u));
			sum += taps[j];
		}
		return taps.map(v => v / sum);
	});
	const ch = audio.ch.map(src => {
		const out = new Float32Array(Math.floor(src.length / ratio));
		for (let i = 0; i < out.length; i++) {
			const x = i * ratio, c = Math.floor(x), taps = table[Math.min(phases - 1, Math.round((x - c) * phases))];
			let acc = 0;
			for (let j = 0; j < 2 * half; j++) {
				const k = c - half + 1 + j;
				if (k >= 0 && k < src.length) acc += src[k] * taps[j];
			}
			out[i] = acc;
		}
		return out;
	});
	return { sr: rate, ch };
}

// [from, to)초만 남기고 끝 fade초를 코사인으로 줄인다.
function cutFade(a, from, to, fade) {
	const s = Math.round(from * a.sr), e = Math.min(a.ch[0].length, Math.round(to * a.sr)), f = Math.round(fade * a.sr);
	return { sr: a.sr, ch: a.ch.map(c => { const o = c.slice(s, e); for (let i = 0; i < f && i < o.length; i++) o[o.length - 1 - i] *= 0.5 - 0.5 * Math.cos(Math.PI * i / f); return o; }) };
}
function normalizePeak(a, target) {
	let p = 0; for (const c of a.ch) for (const v of c) p = Math.max(p, Math.abs(v));
	return p > 0 ? gain(a, target / p) : a;
}

// 크게 들리는 절반(50ms 블록 RMS 상위 50%)의 평균. 제작 계열이 다른 후보(A안)를 같은 큐 기준 파일 크기에 맞출 때 쓴다.
function bodyRms(a) {
	const c = a.ch[0], blk = Math.round(a.sr * 0.05), rs = [];
	for (let i = 0; i < c.length; i += blk) { let e = 0, n = 0; for (let j = i; j < Math.min(c.length, i + blk); j++, n++) e += c[j] * c[j]; rs.push(Math.sqrt(e / Math.max(1, n))); }
	rs.sort((x, y) => x - y); const top = rs.slice(Math.floor(rs.length / 2));
	return top.reduce((x, y) => x + y, 0) / Math.max(1, top.length);
}
// 피크가 0.9를 넘으면 부드럽게 눌러 깨지지 않게 한다.
const softLimit = a => ({ sr: a.sr, ch: a.ch.map(c => c.map(v => Math.abs(v) <= 0.9 ? v : Math.sign(v) * (0.9 + 0.09 * Math.tanh((Math.abs(v) - 0.9) / 0.09)))) });

const mono = a => a.ch.length === 1 ? a : { sr: a.sr, ch: [a.ch[0].map((v, i) => (v + a.ch[1][i]) * 0.5)] };
const gain = (a, g) => ({ sr: a.sr, ch: a.ch.map(c => c.map(v => v * g)) });

// 2차 버터워스 저역통과를 두 번(24dB/oct).
function lowpass(a, hz) {
	const w = 2 * Math.PI * hz / a.sr, q = Math.SQRT1_2, al = Math.sin(w) / (2 * q), cw = Math.cos(w), a0 = 1 + al;
	const b0 = (1 - cw) / 2 / a0, b1 = (1 - cw) / a0, b2 = b0, a1 = -2 * cw / a0, a2 = (1 - al) / a0;
	const pass = s => { const o = new Float32Array(s.length); let x1 = 0, x2 = 0, y1 = 0, y2 = 0; for (let i = 0; i < s.length; i++) { const y = b0 * s[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = s[i]; y2 = y1; y1 = y; o[i] = y; } return o; };
	return { sr: a.sr, ch: a.ch.map(c => pass(pass(c))) };
}

// [from, to) 구간을 루프로 만든다. 시작 xf초에는 to 뒤에 이어지는 소리를 같은 파워로 겹쳐
// 끝 → 처음이 원래 곡의 흐름처럼 이어지게 한다(to + xf까지 원본이 있어야 한다).
function loopRegion(a, from, to, xf) {
	const s = Math.round(from * a.sr), e = Math.round(to * a.sr), x = Math.round(xf * a.sr);
	if (e + x > a.ch[0].length) throw new Error('loop crossfade runs past the source');
	return { sr: a.sr, ch: a.ch.map(c => {
		const o = c.slice(s, e);
		for (let i = 0; i < x; i++) { const t = (i + 0.5) / x; o[i] = c[s + i] * Math.sin(t * Math.PI / 2) + c[e + i] * Math.cos(t * Math.PI / 2); }
		return o;
	}) };
}

// 낡은 오르골/스피커 잡음: 대역 제한된 쉬익 + 드문 바삭임. 루프 경계에서 이어지게 같은 시드로 감싼다.
function agedNoise(a, hissDb, crackles) {
	let seed = 1337; const rnd = () => ((seed = (seed * 1664525 + 1013904223) >>> 0) / 4294967296);
	const n = a.ch[0].length, hiss = new Float32Array(n);
	for (let i = 0; i < n; i++) hiss[i] = rnd() * 2 - 1;
	const band = lowpass({ sr: a.sr, ch: [hiss] }, 3200).ch[0];
	let hp = 0; for (let i = 0; i < n; i++) { hp += (band[i] - hp) * 0.02; band[i] -= hp; }
	let rms = 0; for (const v of band) rms += v * v; rms = Math.sqrt(rms / n);
	const g = Math.pow(10, hissDb / 20) / rms;
	return { sr: a.sr, ch: a.ch.map(c => {
		const o = Float32Array.from(c, (v, i) => v + band[i] * g * (0.85 + 0.15 * Math.sin(i / a.sr * 0.7)));
		for (let k = 0; k < crackles; k++) {
			const at = Math.floor(rnd() * (n - 400)), amp = 0.02 + rnd() * 0.05;
			for (let j = 0; j < 240; j++) o[at + j] += (rnd() * 2 - 1) * amp * Math.exp(-j / 40);
		}
		return o;
	}) };
}

const jobs = [];
const add = (from, to, opts = {}) => jobs.push({ from, to, ...opts });
const series = (dir, pattern, ids, toDir, opts) => ids.forEach(id => add(`${dir}/${pattern.replace('#', id)}`, `${toDir}/${pattern.replace('#', id)}`, opts));
const two = n => String(n).padStart(2, '0');
// 사운드 파트가 고른 파일은 이름 끝에 " O"가 붙어 있다(폴더도 같음). 게임 파일 이름에서는 뺀다.
const O = name => name.replace(/\.wav$/, ' O.wav');

// 01 크리처: 순찰 C·D안(둘 다 O, 같은 이름이라 C는 _C로), 추격 D안(O 없음, E안이 X가 되어 같은 계열 D안),
// 포효는 O 5개, 문 두드리기·책상은 표시 없음(그대로), 잡아먹기 Full_02·03·04(O)
series('01_Creature/01_Patrol_D O', 'SFX_Creature_01_Patrol_Step_#.wav', [1, 2, 3, 4, 5, 6].map(two), 'Creature', { wall: true });
[1, 2, 3, 4, 5, 6].map(two).forEach(id => add(`01_Creature/01_Patrol_C O/SFX_Creature_01_Patrol_Step_${id}.wav`, `Creature/SFX_Creature_01_Patrol_Step_C${id}.wav`, { wall: true }));
add('01_Creature/01_Patrol_D O/SFX_Creature_01_Patrol_Breath_Loop.wav', 'Creature/SFX_Creature_01_Patrol_Breath_Loop.wav');
series('01_Creature/02_Chase_D', 'SFX_Creature_02_Chase_Step_#.wav', [1, 2, 3, 4, 5, 6].map(two), 'Creature', { wall: true });
series('01_Creature/02_Chase_D', 'SFX_Creature_02_Chase_Whip_#.wav', [1, 2, 3, 4].map(two), 'Creature', { wall: true });
add('01_Creature/02_Chase_D/SFX_Creature_02_Chase_Breath_Loop.wav', 'Creature/SFX_Creature_02_Chase_Breath_Loop.wav');
for (const f of ['SFX_Creature_03_Roar_01', 'SFX_Creature_03_Roar_05'])
	add(`01_Creature/03_Roar/${O(f + '.wav')}`, `Creature/${f}.wav`, { wall: true });
for (const [f, to] of [['roar_A_02_TornDollShriek', 'A02'], ['roar_A_04_MechanicalSnarl', 'A04'], ['roar_A_06_StrangledGrowl', 'A06']])
	add(`01_Creature/03_Roar/${O(f + '.wav')}`, `Creature/SFX_Creature_03_Roar_${to}.wav`, { wall: true, match: 'Creature/SFX_Creature_03_Roar_05.wav' });
for (const f of ['Pound_02', 'Pound_04', 'Pound_05', 'Handle_Jiggle_01', 'Door_Break_01', 'Door_Break_02'])
	add(`01_Creature/04_Knock/SFX_Creature_04_${f}.wav`, `Creature/SFX_Creature_04_${f}.wav`);
for (const f of ['Hit_01', 'Hit_02', 'Hit_03', 'Hit_04', 'Break_01', 'Break_02'])
	add(`01_Creature/05_Table/SFX_Creature_05_Table_${f}.wav`, `Creature/SFX_Creature_05_Table_${f}.wav`);
for (const id of ['02', '03', '04'])
	add(`01_Creature/06_Catch/${O(`SFX_Creature_06_Catch_Full_${id}.wav`)}`, `Creature/SFX_Creature_06_Catch_Full_${id}.wav`);

// 02 플레이어: 심장 Single, 발소리 B안(O), 넘어짐 02·04·06·stumble_A(O), 숨기 B안(O), 기어가기 B안(표시 없음, 그대로),
// 추격 스팅거, 체크포인트 부활(07_Respawn)
series('02_Player/01_Heartbeat', 'SFX_Player_01_Heartbeat_Single_#.wav', ['01', '02', '03'], 'Player');
for (const side of ['L', 'R']) for (const floor of ['Marble', 'Concrete'])
	series('02_Player/02_Footstep_B O', `SFX_Player_02_Foot_${side}_${floor}_#.wav`, [1, 2, 3, 4, 5].map(two), 'Player');
for (const id of ['02', '04', '06']) add(`02_Player/03_Fall/${O(`SFX_Player_03_Fall_${id}.wav`)}`, `Player/SFX_Player_03_Fall_${id}.wav`);
add(`02_Player/03_Fall/${O('stumble_A_01_Fall.wav')}`, 'Player/SFX_Player_03_Fall_A01.wav', { match: 'Player/SFX_Player_03_Fall_06.wav' });
for (const way of ['In', 'Out']) series('02_Player/04_Hide_B O', `SFX_Player_04_Hide_${way}_#.wav`, ['01', '02', '03'], 'Player');
for (const side of ['L', 'R']) series('02_Player/05_Crawl_B', `SFX_Player_05_Crawl_${side}_#.wav`, [1, 2, 3, 4].map(two), 'Player');
add('02_Player/06_ChaseStinger/SFX_Player_06_ChaseStinger_01.wav', 'Player/SFX_Player_06_ChaseStinger_01.wav');
add('02_Player/07_Respawn/SFX_Player_07_Respawn_01.wav', 'Player/SFX_Player_07_Respawn_01.wav');

// 03 아이템: 줍기·오리 미끼는 표시 없음(그대로), 종이 펼치기·넘기기는 O, 닫기는 표시 없음(그대로)
add('03_Item/01_Pickup/SFX_Item_01_Pickup_Duck_Card.wav', 'Item/SFX_Item_01_Pickup_Duck_Card.wav');
add('03_Item/01_Pickup/SFX_Item_01_Pickup_Fuse.wav', 'Item/SFX_Item_01_Pickup_Fuse.wav');
add('03_Item/02_DuckLure/SFX_Item_02_DuckLure_Full_01.wav', 'Item/SFX_Item_02_DuckLure_Full_01.wav');
add(`03_Item/03_Paper/${O('SFX_Item_03_Paper_Open_02.wav')}`, 'Item/SFX_Item_03_Paper_Open_02.wav');
add(`03_Item/03_Paper/${O('paper_A_01_Open.wav')}`, 'Item/SFX_Item_03_Paper_Open_A01.wav', { match: 'Item/SFX_Item_03_Paper_Open_02.wav' });
add(`03_Item/03_Paper/${O('SFX_Item_03_Paper_PageTurn_01.wav')}`, 'Item/SFX_Item_03_Paper_PageTurn_01.wav');
add(`03_Item/03_Paper/${O('paper_A_02_PageTurn.wav')}`, 'Item/SFX_Item_03_Paper_PageTurn_A02.wav', { match: 'Item/SFX_Item_03_Paper_PageTurn_01.wav' });
series('03_Item/03_Paper', 'SFX_Item_03_Paper_Close_#.wav', ['01', '02'], 'Item');

// 04 문: 모두 O 표시만
for (const f of ['Open_01', 'Open_02', 'Close_01', 'Close_03']) add(`04_Door/01_DoorOpen/${O(`SFX_Door_01_Door_${f}.wav`)}`, `Door/SFX_Door_01_Door_${f}.wav`);
add(`04_Door/02_Locked/${O('SFX_Door_02_Locked_04.wav')}`, 'Door/SFX_Door_02_Locked_04.wav');
add(`04_Door/02_Locked/${O('locked_A_01_TwoPulls_Fast.wav')}`, 'Door/SFX_Door_02_Locked_A01.wav', { match: 'Door/SFX_Door_02_Locked_04.wav' });
add(`04_Door/03_CardReader/${O('SFX_Door_03_Card_Accept_01.wav')}`, 'Door/SFX_Door_03_Card_Accept_01.wav');
add(`04_Door/03_CardReader/${O('card_A_02_Approved_Unlock.wav')}`, 'Door/SFX_Door_03_Card_Accept_A02.wav', { match: 'Door/SFX_Door_03_Card_Accept_01.wav' });
for (const f of ['Open_01', 'Open_03', 'Close_01']) add(`04_Door/04_Cabinet/${O(`SFX_Door_04_Cabinet_${f}.wav`)}`, `Door/SFX_Door_04_Cabinet_${f}.wav`);
add(`04_Door/04_Cabinet/${O('cabinet_A_02_Close.wav')}`, 'Door/SFX_Door_04_Cabinet_Close_A02.wav', { match: 'Door/SFX_Door_04_Cabinet_Close_01.wav' });

// 05 이벤트: 라디오·엘리베이터·유리는 O, 바리케이드는 표시 없음(그대로). 라디오 켜기는 O 없음(켜기는 하나뿐)
add('05_Event/01_Radio/SFX_Event_01_Radio_On_01.wav', 'Event/SFX_Event_01_Radio_On_01.wav');
add(`05_Event/01_Radio/${O('SFX_Event_01_Radio_Loop_01.wav')}`, 'Event/SFX_Event_01_Radio_Loop_01.wav');
add(`05_Event/01_Radio/${O('radio_B_01_MusicStatic_loop.wav')}`, 'Event/SFX_Event_01_Radio_Loop_B01.wav', { match: 'Event/SFX_Event_01_Radio_Loop_01.wav' });
add(`05_Event/01_Radio/${O('SFX_Event_01_Radio_BreakOff_02.wav')}`, 'Event/SFX_Event_01_Radio_BreakOff_02.wav');
add(`05_Event/01_Radio/${O('radio_B_02_HitBreakOff.wav')}`, 'Event/SFX_Event_01_Radio_BreakOff_B02.wav', { match: 'Event/SFX_Event_01_Radio_BreakOff_02.wav' });
add(`05_Event/02_Elevator/${O('SFX_Event_02_Elevator_Arrive_01.wav')}`, 'Event/SFX_Event_02_Elevator_Arrive_01.wav');
add(`05_Event/02_Elevator/${O('elevator_A_01_OperateStopDingOpenClose.wav')}`, 'Event/SFX_Event_02_Elevator_Arrive_A01.wav', { match: 'Event/SFX_Event_02_Elevator_Arrive_01.wav' });
for (const id of ['05', '07', '08']) add(`05_Event/03_GlassShard/${O(`SFX_Event_03_GlassShard_${id}.wav`)}`, `Event/SFX_Event_03_GlassShard_${id}.wav`);
for (const id of ['01', '02', '03']) add(`05_Event/03_GlassShard/${O(`glass_A_${id}_Shards.wav`)}`, `Event/SFX_Event_03_GlassShard_A${id}.wav`);
for (const f of ['Hit_01', 'Hit_02', 'Hit_03', 'Hit_04', 'Break_01', 'Break_02']) add(`05_Event/04_Barricade/SFX_Event_04_Barricade_${f}.wav`, `Event/SFX_Event_04_Barricade_${f}.wav`);

// 06 앰비언스(엑셀 A1~A4). 스파크 단발 01~03은 X라 뺀다.
series('06_Ambience/01_Ambience', 'SFX_Amb_01_Ambience_#_Loop.wav', ['01', '02'], 'Ambience');
series('06_Ambience/02_WaterDrip', 'SFX_Amb_02_WaterDrip_#_Loop.wav', ['01', '02'], 'Ambience');
add('06_Ambience/04_Spark/SFX_Amb_04_Spark_04.wav', 'Ambience/SFX_Amb_04_Spark_04.wav');
add('06_Ambience/04_Spark/SFX_Amb_04_Spark_04_Fix.wav', 'Ambience/SFX_Amb_04_Spark_04_Fix.wav');
add('06_Ambience/04_Spark/SFX_Amb_04_Spark_Loop_01.wav', 'Ambience/SFX_Amb_04_Spark_Loop_01.wav');
series('06_Ambience/04_Spark', 'SFX_Amb_04_Explode_#.wav', ['01', '02', '03'], 'Ambience');

// 07 음악(엑셀 M1~M5). 드론은 메모리(32-bit 실수로 풀림)를 줄이려고 100초 루프로 자른다.
add('07_Music/M1_평소-드론/M1_05_순수-드론-다크-앰비언트_Ossuary-6---Air_icUSUAN1500048.wav', 'Music/MUS_Drone_1F_Loop.wav', { loop: [30, 130, 4] });
add('07_Music/M1_평소-드론/M1_06_순수-드론-다크-앰비언트_Echoes-of-Time-v2_icUSUAN1300030.wav', 'Music/MUS_Drone_B1F_Loop.wav', { loop: [30, 130, 4] });
// 엑셀: 0:00~0:10, 첫 8박 반복 → 1초 간격 시계 박 8개(0.45~8.45초)
add('07_Music/M2_추격/M2_05_Pixabay_Horror-Clocks_px571882.wav', 'Music/MUS_Chase_Loop.wav', { loop: [0.45, 8.45, 0.03] });
// 엑셀: 포토존, 노이즈 추가. 위치 있는 소리라 모노.
add('07_Music/M3_오르골-테마/M3_03_원곡-소스_Happy-Birthday-Music-Box-Loop_px94061.wav', 'Music/MUS_MusicBox_PhotoZone_Loop.wav', { mono: true, noise: true });
// 엑셀 M4 메인 타이틀 = M1_01
add('07_Music/M1_평소-드론/M1_01_오르골-느낌이-있는-드론_Cracked-Music-Box-Horror-Ambient_px590141.wav', 'Music/MUS_Title_Loop.wav', { loop: [10, 110, 4] });
add('07_Music/M5_추격-전환음/M5_01_시작-심장-쿵-스팅거_Heartbeat-Stinger_px421685.wav', 'Music/MUS_Chase_Start.wav');
add('07_Music/M5_추격-전환음/M5_08_종료-저음-꼬리음-하나_Suspenseful-Boom_px451863.wav', 'Music/MUS_Chase_End.wav');

// 08 UI(엑셀 U1·U2). U3 체크포인트 재시작은 02_Player/07_Respawn.
add('08_UI/01_Button_Move/SFX_UI_01_Move_01.wav', 'UI/SFX_UI_01_Move_01.wav');
// 엑셀 U2: 두 개를 빠르게 연달아 → 한 파일로 묶는다(45ms 간격).
jobs.push({ concat: ['08_UI/02_Button_Select/SFX_UI_02_Select_01.wav', '08_UI/02_Button_Select/SFX_UI_02_Select_02.wav'], gap: 0.045, to: 'UI/SFX_UI_02_Select_Double.wav' });

// 09 공용 장치(엑셀 G1~G6): 발전기·퓨즈·경보·컨베이어는 O, 퍼즐은 표시 없음 → 엑셀 G5 가공본, 제어판은 엑셀대로 0~10초 + 페이드아웃
add(`09_Shared/01_Generator/${O('generator_A_01_NoFuse_FailedStart.wav')}`, 'Shared/SFX_Shared_01_Generator_Fail_A01.wav');
add(`09_Shared/01_Generator/${O('generator_A_02_StartSuccess.wav')}`, 'Shared/SFX_Shared_01_Generator_Start_A02.wav');
add(`09_Shared/01_Generator/${O('generator_A_03_StableHum_loop.wav')}`, 'Shared/SFX_Shared_01_Generator_Run_Loop_A03.wav');
for (const id of ['01', '02', '03']) add(`09_Shared/02_Fuse/${O(`SFX_Shared_02_Fuse_Spark_${id}.wav`)}`, `Shared/SFX_Shared_02_Fuse_Spark_${id}.wav`);
add(`09_Shared/02_Fuse/${O('fuse_A_01_NoFuse_Sparks.wav')}`, 'Shared/SFX_Shared_02_Fuse_Spark_A01.wav');
// 배터리 커넥터·연결 부품을 끼울 때(엑셀 G2). 원본이 다른 효과음보다 10dB 넘게 작아 키운다.
add(`09_Shared/02_Fuse/${O('fuse_A_02_InsertClack.wav')}`, 'Shared/SFX_Shared_02_Fuse_Insert_A02.wav', { gainDb: 10 });
add(`09_Shared/02_Fuse/${O('fuse_A_03_PowerCharge.wav')}`, 'Shared/SFX_Shared_02_Fuse_PowerUp_A03.wav', { gainDb: 11 });
// 발전기 사용 중 경보: 미니게임 내내 들려야 해서 원본보다 8dB 키운다(피크 -12 → 약 -4dB).
add(`09_Shared/03_Alarm/${O('SFX_Shared_03_Alarm_01_Loop.wav')}`, 'Shared/SFX_Shared_03_Alarm_01_Loop.wav', { gainDb: 8 });
add(`09_Shared/03_Alarm/${O('alarm_A_01_RedAlert_loop.wav')}`, 'Shared/SFX_Shared_03_Alarm_A01_Loop.wav');
add(`09_Shared/04_Conveyor/${O('SFX_Shared_04_Conveyor_01_Loop.wav')}`, 'Shared/SFX_Shared_04_Conveyor_01_Loop.wav');
add(`09_Shared/04_Conveyor/${O('conveyor_A_01_MotorBeltObjects_loop.wav')}`, 'Shared/SFX_Shared_04_Conveyor_A01_Loop.wav', { match: 'Shared/SFX_Shared_04_Conveyor_01_Loop.wav' });
for (const f of ['Input_01_Short', 'Input_02_Short', 'Wrong_01', 'Complete_01'])
	add(`09_Shared/05_Puzzle/SFX_Shared_05_Puzzle_${f}.wav`, `Shared/SFX_Shared_05_Puzzle_${f}.wav`);
// 원본은 96kHz 스테레오 -46 LUFS로 아주 작다: 3D 재생용 모노, 0~10초, 끝 3초 페이드아웃, 피크를 맞춘 뒤 +12dB(넘치는 피크는 부드럽게 누름).
add('09_Shared/06_ControlPanel/SFX_Shared_06_ControlPanel_PowerUp_01.wav', 'Shared/SFX_Shared_06_ControlPanel_PowerUp_01.wav', { mono: true, cut: [0, 10, 3], peak: 0.7, gainDb: 12 });

// 고른 파일이 바뀌면 빠진 파일이 남지 않게 이전 출력 WAV를 지운다(이 폴더는 이 스크립트만 만든다).
for (const dir of fs.existsSync(output) ? fs.readdirSync(output, { withFileTypes: true }) : [])
	if (dir.isDirectory())
		for (const f of fs.readdirSync(path.join(output, dir.name)))
			if (f.endsWith('.wav')) fs.rmSync(path.join(output, dir.name, f));

let written = 0;
const manifest = [];
for (const job of jobs) {
	let audio;
	if (job.concat) {
		const [a, b] = job.concat.map(f => resample(readWav(path.join(source, f)), RATE));
		const off = Math.round(job.gap * RATE), len = Math.max(a.ch[0].length, off + b.ch[0].length);
		const out = new Float32Array(len); a.ch[0].forEach((v, i) => out[i] += v); b.ch[0].forEach((v, i) => out[off + i] += v);
		audio = { sr: RATE, ch: [out] };
	} else {
		audio = readWav(path.join(source, job.from));
		if (job.loop) audio = loopRegion(audio, ...job.loop); // 원본 샘플레이트에서 자른 뒤 변환
		audio = resample(audio, RATE);
		if (job.mono) audio = mono(audio);
		if (job.cut) audio = cutFade(audio, ...job.cut);
		if (job.peak) audio = normalizePeak(audio, job.peak);
		// 기준 파일은 같은 실행에서 먼저 쓰인다(jobs 순서).
		if (job.match) audio = softLimit(gain(audio, bodyRms(readWav(path.join(output, job.match))) / bodyRms(audio)));
		if (job.gainDb) audio = softLimit(gain(audio, Math.pow(10, job.gainDb / 20)));
		if (job.noise) audio = agedNoise(gain(audio, 0.9), -38, Math.round(audio.ch[0].length / RATE * 1.5));
	}
	const peak = writeWav(path.join(output, job.to), audio);
	manifest.push({ source: job.from ?? job.concat.join(' + '), output: job.to, ...(job.match ? { matchedTo: job.match } : {}), ...(job.gainDb ? { gainDb: job.gainDb } : {}), channels: audio.ch.length, seconds: +(audio.ch[0].length / RATE).toFixed(3), peak: +peak.toFixed(3), ...(job.loop ? { loop: job.loop } : {}) });
	++written;
	if (job.wall) {
		const wallTo = job.to.replace(/\.wav$/, '_wall.wav');
		writeWav(path.join(output, wallTo), lowpass(audio, 650));
		manifest.push({ source: job.to, output: wallTo, process: 'lowpass 650Hz x2' });
		++written;
	}
}
fs.writeFileSync(path.join(output, 'Manifest.json'), JSON.stringify(manifest, null, '\t') + '\n');
console.log(`${written} files -> ${path.relative(root, output)}`);

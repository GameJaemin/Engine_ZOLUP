// SONNISS 원본을 게임 전용 단발 효과음으로 편집한다. 생성형 오디오나 학습에는 사용하지 않는다.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';

const sourceRoot = path.resolve(process.env.BABYDOLL_AUDIO_SOURCE_ROOT ?? 'Intermediate/HorrorAudioSources');
const rate = 48000;
const sourceInfo = JSON.parse(fs.readFileSync(path.join(sourceRoot, 'downloaded-sources.json'), 'utf8'));
const decoded = new Map();
function readWav(file) {
  const bytes = fs.readFileSync(file); let format, data;
  for (let p = 12; p + 8 <= bytes.length;) {
    const id = bytes.toString('ascii', p, p + 4), size = bytes.readUInt32LE(p + 4);
    if (id === 'fmt ') format = { tag: bytes.readUInt16LE(p + 8), channels: bytes.readUInt16LE(p + 10), rate: bytes.readUInt32LE(p + 12), bits: bytes.readUInt16LE(p + 22) };
    if (id === 'data') data = bytes.subarray(p + 8, p + 8 + size);
    p += 8 + size + (size & 1);
  }
  if (!format || !data) throw new Error(`Invalid WAV: ${file}`);
  return { format, data };
}
function original(name) {
  if (!decoded.has(name)) {
    const wav = readWav(path.join(sourceRoot, 'Decoded', name));
    if (wav.format.tag !== 3 || (wav.format.channels !== 1 && wav.format.channels !== 2) || wav.format.rate !== rate || wav.format.bits !== 32) throw new Error(`Expected mono float 48k staging file: ${name}`);
    const samples = new Float32Array(wav.data.length / 4);
    for (let i = 0; i < samples.length; i++) samples[i] = wav.data.readFloatLE(i * 4);
    decoded.set(name, samples);
  }
  return decoded.get(name);
}
function envelope(name, step = 0.005) {
  const x = original(name), n = Math.round(step * rate), result = [];
  for (let i = 0; i < x.length; i += n) {
    let sum = 0; for (let j = i; j < Math.min(x.length, i + n); j++) sum += x[j] * x[j];
    result.push(Math.sqrt(sum / Math.min(n, x.length - i)));
  }
  return result;
}
function transients(name, spacing = 0.35, minTime = 0, maxTime = Infinity) {
  const env = envelope(name), maximum = Math.max(...env), candidates = [];
  for (let i = 2; i < env.length - 2; i++) {
    const t = i * 0.005;
    if (t < minTime || t > maxTime || env[i] < maximum * 0.08) continue;
    if (env[i] >= env[i - 1] && env[i] >= env[i + 1]) candidates.push({ time: t, rms: env[i] });
  }
  const selected = [];
  for (const candidate of candidates.sort((a, b) => b.rms - a.rms)) {
    if (selected.every(s => Math.abs(s.time - candidate.time) >= spacing)) selected.push(candidate);
  }
  return selected.sort((a, b) => a.time - b.time);
}
if (process.argv.includes('--inspect')) {
  for (const info of sourceInfo) {
    const raw = readWav(path.join(sourceRoot, 'Originals', info.local));
    const times = transients(info.local, /door/.test(info.local) ? 1.0 : 0.35).map(x => `${x.time.toFixed(3)}(${x.rms.toFixed(3)})`).join(' ');
    console.log(`${info.local}: ${(original(info.local).length / rate).toFixed(3)}s ${raw.format.rate}Hz/${raw.format.bits}bit/${raw.format.channels}ch\n  ${times}`);
  }
  process.exit(0);
}

const outRoot = path.resolve('Game/Content/BabyDoll/Audio/Horror');
fs.mkdirSync(outRoot, { recursive: true });
const manifest = [];
function cut(name, start, duration, gain = 1, fadeIn = 0.003, fadeOut = 0.035) {
  const source = original(name), first = Math.max(0, Math.round(start * rate));
  const samples = source.slice(first, Math.min(source.length, first + Math.round(duration * rate)));
  let mean = 0; for (const value of samples) mean += value; mean /= Math.max(1, samples.length);
  for (let i = 0; i < samples.length; i++) {
    const fade = Math.min(1, i / Math.max(1, fadeIn * rate), (samples.length - 1 - i) / Math.max(1, fadeOut * rate));
    samples[i] = (samples[i] - mean) * gain * Math.max(0, fade);
  }
  return { samples, sources: [{ file: name, startSeconds: start, durationSeconds: samples.length / rate, gain }] };
}
function mix(layers, duration) {
  const samples = new Float32Array(Math.round(duration * rate)), sources = [];
  for (const layer of layers) {
    const offset = Math.round((layer.offset ?? 0) * rate);
    for (let i = 0; i < layer.samples.length && offset + i < samples.length; i++) samples[offset + i] += layer.samples[i];
    sources.push(...layer.sources.map(s => ({ ...s, offsetSeconds: layer.offset ?? 0 })));
  }
  return { samples, sources };
}
function filter(samples, cutoff, highpass = 45, channels = 1) {
  const out = new Float32Array(samples.length), lo = new Float64Array(channels), dc = new Float64Array(channels);
  const a = 1 - Math.exp(-2 * Math.PI * cutoff / rate), h = 1 - Math.exp(-2 * Math.PI * highpass / rate);
  for (let i = 0; i < out.length; i++) { const c = i % channels; dc[c] += h * (samples[i] - dc[c]); lo[c] += a * (samples[i] - dc[c] - lo[c]); out[i] = lo[c]; }
  return out;
}
function hall(clip, cutoff = 4000, wet = 0.06) {
  const dry = filter(clip.samples, cutoff), reflection = filter(dry, 1800), out = new Float32Array(dry.length + Math.round(rate * 0.14));
  out.set(dry);
  for (const [delay, gain] of [[0.027, 1], [0.049, 0.65], [0.073, 0.4], [0.113, 0.22]]) {
    const offset = Math.round(delay * rate); for (let i = 0; i < reflection.length; i++) out[offset + i] += reflection[i] * wet * gain;
  }
  for (let i = 0; i < out.length; i++) out[i] *= Math.min(1, i / 144, (out.length - 1 - i) / 960);
  return { ...clip, samples: out };
}
const authored = new Map();
function write(name, clip, targetPeak = 0.65, fixedGain) {
  if (!clip.channels && !name.endsWith('_wall')) clip = name.startsWith('heart') ? {...clip, samples: filter(clip.samples, 450, 35)} : hall(clip, /doll_step/.test(name) ? 4300 : /crawl/.test(name) ? 2600 : /creature/.test(name) ? 2900 : 4200);

  if (!clip.channels) for (let i = 0; i < clip.samples.length; i++) clip.samples[i] *= Math.min(1, i / 96, (clip.samples.length - 1 - i) / 480);
  let peak = 0; for (const x of clip.samples) peak = Math.max(peak, Math.abs(x));
  if (peak < 0.00001) throw new Error(`Silent edit: ${name}`);
  const gain = fixedGain ?? Math.min(20, targetPeak / peak);
  authored.set(name, {...clip, samples: Float32Array.from(clip.samples, x => x * gain)});
  const data = Buffer.alloc(clip.samples.length * 3);
  let squares = 0, maximum = 0;
  for (let i = 0; i < clip.samples.length; i++) {
    const x = clip.samples[i] * gain;
    if (!Number.isFinite(x) || Math.abs(x) > 0.98) throw new Error(`Clipping edit: ${name}`);
    squares += x * x; maximum = Math.max(maximum, Math.abs(x));
    data.writeIntLE(Math.round(x * 8388607), i * 3, 3);
  }
  const header = Buffer.alloc(44); header.write('RIFF'); header.writeUInt32LE(36 + data.length + (data.length & 1), 4); header.write('WAVEfmt ', 8);
  header.writeUInt32LE(16, 16); header.writeUInt16LE(1, 20); header.writeUInt16LE(clip.channels ?? 1, 22); header.writeUInt32LE(rate, 24); header.writeUInt32LE(rate * 3 * (clip.channels ?? 1), 28); header.writeUInt16LE(3 * (clip.channels ?? 1), 32); header.writeUInt16LE(24, 34); header.write('data', 36); header.writeUInt32LE(data.length, 40);
  const bytes = Buffer.concat([header, data, ...(data.length & 1 ? [Buffer.alloc(1)] : [])]);
  fs.writeFileSync(path.join(outRoot, `${name}.wav`), bytes);
  const entry = { file: `${name}.wav`, durationSeconds: clip.samples.length / rate / (clip.channels ?? 1), sampleRate: rate, bits: 24, channels: clip.channels ?? 1, peakDbFS: 20 * Math.log10(maximum), rmsDbFS: 10 * Math.log10(squares / clip.samples.length), gain, outputSha256: createHash('sha256').update(bytes).digest('hex'), sources: clip.sources.map(s => ({ ...s, ...sourceInfo.find(info => info.local === s.file) })) };
  manifest.push(entry);
  console.log(`${name}: ${entry.durationSeconds.toFixed(3)}s peak ${entry.peakDbFS.toFixed(1)} dBFS`);
  return `Game/Content/BabyDoll/Audio/Horror/${name}.wav`;
}
function footBank(prefix, source, count, duration, peak, minTime = 0, maxTime = Infinity) {
  const events = transients(source, 0.48, minTime, maxTime);
  const strongest = Math.max(...events.map(e => e.rms));
  const selected = events.filter(e => e.rms >= strongest * 0.24).slice(0, count);
  if (selected.length < count) throw new Error(`Not enough distinct performances: ${source}`);
  const clips = selected.map(event => cut(source, Math.max(0, event.time - 0.045), duration));
  if (prefix === 'creature_step') for (const clip of clips) {
    const body = filter(clip.samples, 170, 35);
    for (let i = 0; i < clip.samples.length; i++) clip.samples[i] += body[i] * 0.7;
  }
  const peaks = clips.map(clip => { let p = 0; for (const x of clip.samples) p = Math.max(p, Math.abs(x)); return p; });
  const maximum = Math.max(...peaks);
  // 실제 접지별 음색은 보존하되 지나치게 작은 테이크가 한 걸음씩 사라지지 않도록 제한적으로 보정한다.
  return clips.map((clip, i) => write(`${prefix}_${i + 1}`, clip, peak, (peak / maximum) * Math.min(1.8, Math.max(0.8, maximum * 0.78 / peaks[i]))));
}

// 동일 공간·재질의 녹음만 조합하고 장식용 영화 스팅어는 사용하지 않는다.
const banks = {}, muffled = {};
banks.player_step = footBank('doll_step', 'player_barewood.wav', 8, 0.30, 0.38, 1, 20);
banks.monster_step = footBank('creature_step', 'boot_concrete.wav', 8, 0.36, 0.50, 1, 23);
banks.ladder_step = footBank('ladder_contact', 'bare_metal.wav', 6, 0.23, 0.28, 0.5, 20);
// 기어가기도 같은 목재 접지 녹음으로 짧고 작은 접촉음만 남긴다.
banks.crawl_step = footBank('crawl_wood', 'player_barewood.wav', 6, 0.20, 0.22, 1, 20);
banks.mistake = [0, 0.012, 0.024].map((start, i) => write(`body_fall_${i + 1}`, cut('body_fall.wav', start, 0.446 - start), 0.50));
banks.crate_bump = [0.57, 3.29, 7.575, 13.63].map((t, i) => write(`crate_wood_${i + 1}`, cut('wood_bumps.wav', t - 0.045, 0.42), 0.4));
banks.table_break = [
  mix([cut('wood_crack.wav', 0, 0.455, 0.8), {...cut('wood_tear.wav', 0, 0.618, 0.48), offset: 0.05}, {...cut('wood_debris.wav', 0, 0.659, 0.65), offset: 0.14}], 1.02),
  mix([cut('wood_smash.wav', 0, 1.1, 0.85), {...cut('wood_tear.wav', 0.06, 0.55, 0.3), offset: 0.08}], 1.2),
  mix([cut('wood_tear.wav', 0, 0.618, 0.75), {...cut('wood_crack.wav', 0, 0.455, 0.45), offset: 0.12}, {...cut('wood_debris.wav', 0, 0.659, 0.8), offset: 0.21}], 1.06)
].map((clip, i) => write(`table_fracture_${i + 1}`, clip, 0.65));
// 같은 문 녹음의 래치와 경첩: 실제 문 열림 시간별로 편집한다.
for (const [id, duration] of [['door_open', 0.50], ['door_open_fast', 0.20], ['door_open_slow', 1.50]]) {
  banks[id] = [0.55, 14.84].map((start, i) => write(`${id}_${i + 1}`, cut('door_large.wav', start, duration, 1, 0.003, 0.05), id === 'door_open_fast' ? 0.45 : 0.34));
}
banks.door_close = [9.76, 9.84].map((start, i) => write(`gate_close_${i + 1}`, cut('door_large.wav', start, 0.35), 0.4));
// 수색/평상 발성은 Troll 연기 계열의 목/흉부 긴장음으로 유지한다.
// 발견 전용 포효는 SONNISS GDC의 SoundMorph Large Beast 원본을 사용한다.
banks.monster_alert = [write('creature_alert_roar', cut('creature_roar.wav', 0, 2.771, 1, 0.005, 0.18), 0.60)];
banks.roar = [write('creature_warning', cut('creature_taunt.wav', 0.05, 1.65, 1, 0.025, 0.18), 0.55)];
banks.monster_presence = [
  write('creature_breath_growl', cut('creature_growl.wav', 2.75, 1.20, 1, 0.10, 0.20), 0.26),
  write('creature_throat_grunt', cut('creature_taunt.wav', 3.4, 0.80, 1, 0.07, 0.16), 0.25)
];
banks.monster_strain = [write('creature_effort', cut('creature_growl.wav', 0.35, 0.75, 1, 0.025, 0.10), 0.40)];
banks.caught = [write('capture_contact', mix([
  cut('creature_taunt.wav', 4.05, 0.95, 0.65, 0.035, 0.16),
  {...cut('body_fall.wav', 0, 0.446, 0.30), offset: 0.24}
], 1.25), 0.58)];
banks.heartbeat = [write('heart_lub_dub', mix([
  cut('heartbeat.wav', 0, 0.22, 1, 0.003, 0.025), {...cut('heartbeat.wav', 0.36, 0.22, 0.65, 0.003, 0.03), offset: 0.14}
], 0.37), 0.32)];
// 두 채널의 독립성을 유지하며 원음의 끝과 시작을 겹쳐 16초 루프로 연결한다.
const roomSource = original('exhibition_room.wav'), roomFrames = 16 * rate, cross = rate;
const room = new Float32Array(roomFrames * 2), sourceStart = 12 * rate;
for (let f = 0; f < roomFrames; f++) for (let c = 0; c < 2; c++) {
  let x = roomSource[(sourceStart + f + cross) * 2 + c];
  if (f >= roomFrames - cross) { const t = (f - roomFrames + cross) / cross; x = x * (1 - t) + roomSource[(sourceStart + f - roomFrames + cross) * 2 + c] * t; }
  room[f * 2 + c] = x;
}
const filteredRoom = filter(room, 1700, 110, 2);
// 필터의 초기 상태 차이가 경계에서 클릭을 만들지 않도록 짧은 경계 블렌딩.
for (let c = 0; c < 2; c++) for (let f = 0; f < 480; f++) {
  const t = f / 480; filteredRoom[f * 2 + c] = filteredRoom[(roomFrames - 1) * 2 + c] * (1 - t) + filteredRoom[f * 2 + c] * t;
}
banks.room_tone = [write('exhibition_air', {samples: filteredRoom, channels: 2, sources: [{file: 'exhibition_room.wav', startSeconds: 12, durationSeconds: 18, processing: 'stereo 16s overlap loop; 110Hz highpass / 1700Hz lowpass'}]}, 0.065)];
for (const id of ['monster_step', 'monster_presence', 'monster_strain', 'roar', 'monster_alert']) {
  muffled[id] = banks[id].map(file => {
    const name = path.basename(file, '.wav'), clip = authored.get(name);
    // 같은 테이크의 벽 너머 음색. 음량 감쇠는 실시간 공간 상태에서 별도로 적용한다.
    return write(`${name}_wall`, {...clip, samples: filter(clip.samples, 650, 100)}, 0.5, 1);
  });
}
const cue = (id, volume, bus, spatial = false, extras = {}) => ({files: banks[id], volumeMin: volume * 0.94, volumeMax: volume, pitchMin: id === 'room_tone' || id === 'heartbeat' ? 1 : 0.98, pitchMax: id === 'room_tone' || id === 'heartbeat' ? 1 : 1.02, spatial, minDistanceCm: 200, bus, priority: 2, maxInstances: 2, ...extras});
const threat = id => ({followsMonster: true, heightCm: id === 'monster_step' ? 20 : 200, minDistanceCm: 150, maxDistanceCm: id === 'monster_alert' ? 3200 : id === 'roar' ? 2800 : 2000, muffledFiles: muffled[id], priority: 5});
const cues = {
  player_step: cue('player_step', 0.40, 'player', false, {maxInstances: 2}),
  crawl_step: cue('crawl_step', 0.34, 'player'), ladder_step: cue('ladder_step', 0.38, 'player'),
  monster_step: cue('monster_step', 0.66, 'threat', true, {...threat('monster_step'), pitchMin: 0.94, pitchMax: 0.98}),
  monster_presence: cue('monster_presence', 0.32, 'threat', true, {...threat('monster_presence'), maxInstances: 1, cooldownSeconds: 5}),
  monster_strain: cue('monster_strain', 0.5, 'threat', true, {...threat('monster_strain'), maxInstances: 1, cooldownSeconds: 0.5}),
  monster_alert: cue('monster_alert', 0.66, 'threat', true, {...threat('monster_alert'), minDistanceCm: 250, priority: 8, maxInstances: 1, cooldownSeconds: 4}),
  roar: cue('roar', 0.6, 'threat', true, {...threat('roar'), priority: 7, maxInstances: 1, cooldownSeconds: 0.8}),
  caught: cue('caught', 0.65, 'impact', true, {followsMonster: true, heightCm: 200, minDistanceCm: 100, maxDistanceCm: 2000, priority: 8, maxInstances: 1}),
  heartbeat: cue('heartbeat', 0.32, 'heart', false, {priority: 3, maxInstances: 1}),
  mistake: cue('mistake', 0.65, 'impact', false, {priority: 6, cooldownSeconds: 0.25}),
  door_open: cue('door_open', 0.50, 'world', true, {cooldownSeconds: 0.3}),
  door_open_fast: cue('door_open_fast', 0.60, 'world', true, {cooldownSeconds: 0.3}),
  door_open_slow: cue('door_open_slow', 0.50, 'world', true, {cooldownSeconds: 0.3}),
  door_close: cue('door_close', 0.55, 'world', true, {delaySeconds: 0.32, cooldownSeconds: 0.45}),
  table_break: cue('table_break', 0.75, 'impact', true, {minDistanceCm: 300, priority: 7, cooldownSeconds: 0.3}),
  crate_bump: cue('crate_bump', 0.48, 'world', true, {cooldownSeconds: 0.15}),
  room_tone: cue('room_tone', 0.20, 'room', false, {looping: true, priority: 0, maxInstances: 1})
};
fs.writeFileSync(path.join(sourceRoot, 'edited-banks.json'), JSON.stringify(banks, null, 2));
const notice = {license: 'SONNISS GameAudioGDC EULA v2.0', licenseUrl: 'https://sonniss.com/gdc-bundle-license/', downloadDate: '2026-11-28', design: 'quiet exhibition hall / wooden-board doll footsteps / heavy creature footsteps / no cloth friction; shared short early reflections; state-driven mix', files: manifest};
const oldManifestPath = path.join(outRoot, 'Sources.json');
if (fs.existsSync(oldManifestPath)) for (const entry of JSON.parse(fs.readFileSync(oldManifestPath, 'utf8')).files) {
  if (!manifest.some(x => x.file === entry.file)) { const old = path.resolve(outRoot, entry.file); if (path.dirname(old) !== outRoot) throw new Error('Unsafe stale asset path'); fs.unlinkSync(old); }
}
fs.writeFileSync(oldManifestPath, JSON.stringify(notice, null, 2));
fs.writeFileSync(path.join(outRoot, '..', 'Sources.json'), JSON.stringify({...notice, files: manifest.map(entry => ({...entry, file: `Horror/${entry.file}`}))}, null, 2));
fs.writeFileSync(path.resolve('Game/Content/BabyDoll/Config/AudioCues.json'), JSON.stringify(cues, null, 2) + '\n');
console.log(`Prepared ${manifest.length} edits across ${Object.keys(cues).length} cues.`);

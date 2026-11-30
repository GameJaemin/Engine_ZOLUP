// 실제 출력 WAV의 무결성/포맷/클리핑을 검사하고 팀 내부 검토용 믹스를 만든다.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';

const root = path.resolve('Game/Content/BabyDoll/Audio');
const outputRoot = path.resolve(process.env.BABYDOLL_AUDIO_SOURCE_ROOT ?? 'Intermediate/HorrorAudioSources');
const manifest = JSON.parse(fs.readFileSync(path.join(root, 'Sources.json'), 'utf8'));
const cues = JSON.parse(fs.readFileSync('Game/Content/BabyDoll/Config/AudioCues.json', 'utf8'));
const decoded = new Map(), hashes = new Set(), sourceNames = new Set();
for (const entry of manifest.files) {
  const bytes = fs.readFileSync(path.join(root, entry.file));
  const hash = createHash('sha256').update(bytes).digest('hex');
  if (hash !== entry.outputSha256 || hashes.has(hash)) throw new Error(`Invalid/duplicate output hash: ${entry.file}`);
  hashes.add(hash);
  let format, data;
  for (let p = 12; p + 8 <= bytes.length;) {
    const id = bytes.toString('ascii', p, p + 4), size = bytes.readUInt32LE(p + 4);
    if (id === 'fmt ') format = { tag: bytes.readUInt16LE(p + 8), channels: bytes.readUInt16LE(p + 10), rate: bytes.readUInt32LE(p + 12), bits: bytes.readUInt16LE(p + 22) };
    if (id === 'data') data = bytes.subarray(p + 8, p + 8 + size);
    p += 8 + size + (size & 1);
  }
  if (!data || format?.tag !== 1 || format.rate !== 48000 || format.bits !== 24 || ![1, 2].includes(format.channels) || data.length % 3) throw new Error(`Invalid runtime format: ${entry.file}`);
  const samples = new Float32Array(data.length / 3);
  let peak = 0;
  for (let i = 0; i < samples.length; i++) { samples[i] = data.readIntLE(i * 3, 3) / 8388608; peak = Math.max(peak, Math.abs(samples[i])); }
  if (peak >= 0.98 || peak < 0.001 || (format.channels === 1 ? samples[0] !== 0 || samples.at(-1) !== 0 : Math.abs(samples[0] - samples.at(-2)) > 0.00001 || Math.abs(samples[1] - samples.at(-1)) > 0.00001)) throw new Error(`Clipping/silent/unclean edge: ${entry.file}`);
  samples.channels = format.channels;
  decoded.set(`Game/Content/BabyDoll/Audio/${entry.file}`, samples);
  for (const source of entry.sources) sourceNames.add(source.member);
}
const referenced = new Set();
for (const [name, cue] of Object.entries(cues)) {
  for (const file of [...cue.files, ...(cue.muffledFiles ?? [])]) { if (!decoded.has(file)) throw new Error(`Missing replacement: ${name}: ${file}`); referenced.add(file); }
}
if (referenced.size !== manifest.files.length || Object.keys(cues).length !== 18) throw new Error('Unreferenced output or missing cue');

// 실제 게임 캡처가 아닌 연출 검토용 시퀀스: 탐색→접근→추격→숨기→진정.
const rate = 48000, duration = 38, left = new Float32Array(rate * duration), right = new Float32Array(left.length), timeline = [];
function add(cueID, time, variant = 0, volume = 1, pan = 0, wall = false) {
  const cue = cues[cueID], files = wall ? cue.muffledFiles : cue.files, samples = decoded.get(files[variant % files.length]);
  const channels = samples.channels, angle = (pan + 1) * Math.PI / 4, l = Math.cos(angle), r = Math.sin(angle);
  const gain = (cue.volumeMin + cue.volumeMax) / 2 * volume, first = Math.round(time * rate);
  for (let f = 0; f < samples.length / channels && first + f < left.length; f++) {
    left[first + f] += samples[f * channels] * gain * (channels === 2 ? 1 : l);
    right[first + f] += samples[f * channels + channels - 1] * gain * (channels === 2 ? 1 : r);
  }
  timeline.push({cue: cueID, seconds: time, variant, gain, pan, wall});
}
const room = decoded.get(cues.room_tone.files[0]);
for (let i = 0; i < left.length; i++) {
  const t = i / rate, mix = t < 13 ? 0.8 : t < 21 ? 0.35 : t < 28 ? 0.5 : 0.8;
  const fade = Math.min(1, t / 0.6, (duration - t) / 1.5), gain = cues.room_tone.volumeMax * mix * fade;
  left[i] = room[i * 2 % room.length] * gain; right[i] = room[(i * 2 + 1) % room.length] * gain;
}
for (let i = 0; i < 12; i++) add('player_step', 0.7 + i * 0.62, i, 0.7);
add('door_open', 8.1, 0, 0.85, 0.2); add('door_close', 9.2, 0, 0.85, 0.2);
for (let i = 0; i < 5; i++) add('monster_step', 9.8 + i * 0.7, i, 0.16 + i * 0.03, -0.65, true);
add('monster_presence', 11.3, 0, 0.35, -0.65);
add('monster_alert', 13.8, 0, 0.7, -0.6);
for (let i = 0; i < 12; i++) {
  add('player_step', 14.0 + i * 0.38, i, 0.62);
  add('monster_step', 14.2 + i * 0.41, i, 0.6 + i * 0.025, -0.55 + i * 0.06);
}
for (let t = 14.2; t < 23; t += 0.48) add('heartbeat', t, 0, t < 21 ? 0.8 : 1);
add('crawl_step', 20.7, 0, 0.5);
for (let i = 0; i < 5; i++) add('monster_step', 21.3 + i * 0.8, i, 0.42 - i * 0.06, 0.35 + i * 0.1, true);
for (let i = 0; i < 10; i++) add('heartbeat', 23.3 + i * 0.75, 0, Math.max(0.035, 1 - i * 0.12));

for (let i = 0; i < 5; i++) add('player_step', 33 + i * 0.65, i + 3, 0.7);
let peak = 0; for (let i = 0; i < left.length; i++) peak = Math.max(peak, Math.abs(left[i]), Math.abs(right[i]));
if (peak >= 0.98) throw new Error('Reference mix clips; rebalance authoring levels');
const data = Buffer.alloc(left.length * 4);
for (let i = 0; i < left.length; i++) { data.writeInt16LE(Math.round(left[i] * 32767), i * 4); data.writeInt16LE(Math.round(right[i] * 32767), i * 4 + 2); }
const header = Buffer.alloc(44); header.write('RIFF'); header.writeUInt32LE(36 + data.length, 4); header.write('WAVEfmt ', 8); header.writeUInt32LE(16, 16); header.writeUInt16LE(1, 20); header.writeUInt16LE(2, 22); header.writeUInt32LE(rate, 24); header.writeUInt32LE(rate * 4, 28); header.writeUInt16LE(4, 32); header.writeUInt16LE(16, 34); header.write('data', 36); header.writeUInt32LE(data.length, 40);
fs.writeFileSync(path.join(outputRoot, 'SoundscapeReview.wav'), Buffer.concat([header, data]));
const report = {files: manifest.files.length, cues: Object.keys(cues).length, originalSourcesUsed: sourceNames.size, format: '48000 Hz PCM24; mono events / stereo room', duplicateOutputs: 0, clippingFiles: 0, previewPeakDbFS: 20 * Math.log10(peak), timeline};
fs.writeFileSync(path.join(outputRoot, 'quality-report.json'), JSON.stringify(report, null, 2));
console.log(`PASS: ${report.files} unique edits, ${report.cues} cues, no clipping; stereo loop seam verified.`);
console.log(`Scene reference: ${duration}s stereo, peak ${report.previewPeakDbFS.toFixed(1)} dBFS.`);

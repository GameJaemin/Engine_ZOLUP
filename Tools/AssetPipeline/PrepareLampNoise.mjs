// 실제 형광등 녹음의 고음질 공개 파일을 게임용 모노 루프로 편집한다.
import fs from 'node:fs';
import path from 'node:path';
import {createHash} from 'node:crypto';
const audioRoot = path.resolve('Game/Content/BabyDoll/Audio');
const sourceRoot = path.resolve(process.env.BABYDOLL_AUDIO_SOURCE_ROOT ?? 'Intermediate/HorrorAudioSources');
const plan = JSON.parse(fs.readFileSync(path.join(audioRoot, 'LampNoiseSource.json'), 'utf8'));
const hash = bytes => createHash('sha256').update(bytes).digest('hex');
const originalPath = path.join(sourceRoot, 'Originals', plan.local);
if (process.argv.includes('--download')) {
  let bytes = fs.existsSync(originalPath) ? fs.readFileSync(originalPath) : undefined;
  if (!bytes || hash(bytes) !== plan.sourceSha256) {
    const response = await fetch(plan.downloadUrl, {signal: AbortSignal.timeout(45000)});
    if (!response.ok) throw Error(`Recording download failed: ${response.status}`);
    bytes = Buffer.from(await response.arrayBuffer());
    if (hash(bytes) !== plan.sourceSha256) throw Error('Recording source hash mismatch');
    fs.mkdirSync(path.dirname(originalPath), {recursive: true}); fs.writeFileSync(originalPath, bytes);
  }
  console.log('Verified CC0 fluorescent light recording.'); process.exit(0);
}
if (hash(fs.readFileSync(originalPath)) !== plan.sourceSha256) throw Error('Recording source hash mismatch');
const wav = fs.readFileSync(path.join(sourceRoot, 'Decoded', plan.decoded));
let format, data;
for (let p = 12; p + 8 <= wav.length;) {
  const name = wav.toString('ascii', p, p + 4), size = wav.readUInt32LE(p + 4);
  if (name === 'fmt ') format = {tag: wav.readUInt16LE(p + 8), channels: wav.readUInt16LE(p + 10), rate: wav.readUInt32LE(p + 12), bits: wav.readUInt16LE(p + 22)};
  if (name === 'data') data = wav.subarray(p + 8, p + 8 + size);
  p += 8 + size + (size & 1);
}
if (!data || format.tag !== 3 || format.channels !== 1 || format.rate !== 48000 || format.bits !== 32) throw Error('Expected decoded mono float 48kHz recording');
const rate = 48000, frames = 5 * rate, cross = rate / 4, start = 1.75 * rate;
if (data.length / 4 < start + frames + cross) throw Error('Insufficient recorded audio');
const samples = new Float64Array(frames), source = i => data.readFloatLE(i * 4);
let mean = 0;
for (let i = 0; i < frames; i++) {
  let x = source(start + cross + i);
  if (i >= frames - cross) { const t = (i - frames + cross) / cross; x = x * (1 - t) + source(start + i - frames + cross) * t; }
  if (!Number.isFinite(x)) throw Error('Invalid recording sample'); samples[i] = x; mean += x / frames;
}
// 접합부의 작은 필터/압축 차이를 5ms 구간으로 연결한다. 음색 합성/효과 레이어는 없다.
const tail = samples[frames - 1];
for (let i = 0; i < 240; i++) { const t = i / 240, smooth = t * t * (3 - 2 * t); samples[i] = tail * (1 - smooth) + samples[i] * smooth; }
let peak = 0; for (const x of samples) peak = Math.max(peak, Math.abs(x - mean));
if (peak < 0.00001) throw Error('Silent recording');
const gain = 0.4 / peak, output = Buffer.alloc(frames * 3); let squares = 0;
for (let i = 0; i < frames; i++) { const x = (samples[i] - mean) * gain; if (Math.abs(x) > 0.98) throw Error('Clipping edit'); output.writeIntLE(Math.round(x * 8388607), i * 3, 3); squares += x * x; }
if (output.readIntLE(0, 3) !== output.readIntLE(output.length - 3, 3)) throw Error('Loop seam mismatch');
const header = Buffer.alloc(44); header.write('RIFF'); header.writeUInt32LE(36 + output.length, 4); header.write('WAVEfmt ', 8); header.writeUInt32LE(16, 16); header.writeUInt16LE(1, 20); header.writeUInt16LE(1, 22); header.writeUInt32LE(rate, 24); header.writeUInt32LE(rate * 3, 28); header.writeUInt16LE(3, 32); header.writeUInt16LE(24, 34); header.write('data', 36); header.writeUInt32LE(output.length, 40);
const bytes = Buffer.concat([header, output]);
fs.writeFileSync(path.join(audioRoot, 'LampNoise.wav'), bytes);
fs.writeFileSync(path.join(audioRoot, 'LampNoise.json'), JSON.stringify({file: 'LampNoise.wav', ...plan, processing: 'mono decode/resample, DC removal, 1.75s-7s segment, 250ms loop crossfade, seam smoothing, peak gain only; no synthesized layers', sourceStartSeconds: 1.75, sourceDurationSeconds: 5.25, durationSeconds: 5, sampleRate: rate, channels: 1, bits: 24, note: 'PCM24 output does not restore information lost in the public MP3 source', gain, peakDbFS: 20 * Math.log10(0.4), rmsDbFS: 10 * Math.log10(squares / frames), outputSha256: hash(bytes)}, null, 2) + '\n');
console.log(`PASS recorded fluorescent lamp: 5s mono loop, continuous seam, peak -8.0dBFS, RMS ${(10 * Math.log10(squares / frames)).toFixed(1)}dBFS.`);

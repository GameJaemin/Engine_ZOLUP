// 공식 배포 페이지가 안내하는 미러의 ZIP에서 선택한 WAV만 가져온다.
// 게임 제작용 로컬 도구이며 라이선스는 https://sonniss.com/gdc-bundle-license/ 를 따른다.
import fs from 'node:fs/promises';
import path from 'node:path';
import { inflateRawSync } from 'node:zlib';
import { createHash } from 'node:crypto';

const root = path.resolve(process.env.BABYDOLL_AUDIO_SOURCE_ROOT ?? 'Intermediate/HorrorAudioSources');
await fs.mkdir(root, { recursive: true });
const [operation, ...args] = process.argv.slice(2);

async function range(url, start, end) {
  const requested = start < 0 ? `bytes=${start}` : `bytes=${start}-${end}`;
  const response = await fetch(url, { headers: { Range: requested }, signal: AbortSignal.timeout(180000) });
  if (response.status !== 206) { await response.body?.cancel(); throw new Error(`Range unsupported (${response.status}): ${url}`); }
  const contentRange = response.headers.get('content-range');
  const match = /^bytes (\d+)-(\d+)\/(\d+)$/.exec(contentRange ?? '');
  if (!match || +match[2] - +match[1] > 160 * 1024 * 1024) { await response.body?.cancel(); throw new Error('Invalid/oversized range'); }
  const bytes = Buffer.from(await response.arrayBuffer());
  if (bytes.length !== +match[2] - +match[1] + 1) throw new Error('Incomplete range');
  return { bytes, start: +match[1], total: +match[3] };
}

function archives(year) {
  if (year === '2017' || year === '2018') {
    const count = year === '2017' ? 9 : 8;
    return Array.from({ length: count }, (_, i) => `https://ftpmirror.your.org/pub/misc/sonniss${year}/${encodeURIComponent(`Sonniss.com - GDC ${year} - Game Audio Bundle Part ${i + 1}of${count}.zip`)}`);
  }
  if (year === '2023') return Array.from({ length: 14 }, (_, i) => `https://hippolytus.feralhosting.com/sonniss/Sonniss.com-GDC2023-GameAudioBundle${i + 1}of14.zip`);
  throw new Error('Unsupported collection');
}

async function readIndex(url) {
  const tail = await range(url, -131072);
  let eocd = -1;
  for (let i = tail.bytes.length - 22; i >= 0; i--) {
    if (tail.bytes.readUInt32LE(i) === 0x06054b50 && i + 22 + tail.bytes.readUInt16LE(i + 20) === tail.bytes.length) { eocd = i; break; }
  }
  if (eocd < 0) throw new Error('ZIP directory not found');
  const size = tail.bytes.readUInt32LE(eocd + 12);
  const offset = tail.bytes.readUInt32LE(eocd + 16);
  if (size === 0xffffffff || offset === 0xffffffff) throw new Error('ZIP64 directory needs separate support');
  const data = offset >= tail.start ? tail.bytes.subarray(offset - tail.start, offset - tail.start + size) : (await range(url, offset, offset + size - 1)).bytes;
  const entries = [];
  for (let pos = 0; pos + 46 <= data.length;) {
    if (data.readUInt32LE(pos) !== 0x02014b50) throw new Error('Invalid ZIP member');
    const nameLength = data.readUInt16LE(pos + 28), extraLength = data.readUInt16LE(pos + 30), commentLength = data.readUInt16LE(pos + 32);
    const name = data.toString('utf8', pos + 46, pos + 46 + nameLength);
    entries.push({ name, method: data.readUInt16LE(pos + 10), crc32: data.readUInt32LE(pos + 16), compressed: data.readUInt32LE(pos + 20), size: data.readUInt32LE(pos + 24), offset: data.readUInt32LE(pos + 42), url });
    pos += 46 + nameLength + extraLength + commentLength;
  }
  return entries;
}

const crcTable = Array.from({ length: 256 }, (_, i) => { let c = i; for (let n = 0; n < 8; n++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
function crc32(bytes) { let crc = 0xffffffff; for (const b of bytes) crc = crcTable[(crc ^ b) & 255] ^ (crc >>> 8); return (crc ^ 0xffffffff) >>> 0; }

if (operation === 'index') {
  for (const year of args) {
    const all = [];
    const urls = archives(year);
    for (let i = 0; i < urls.length; i += 3) {
      const results = await Promise.all(urls.slice(i, i + 3).map(async url => { const entries = await readIndex(url); console.log(`Indexed ${entries.length}: ${url}`); return entries; }));
      all.push(...results.flat());
    }
    await fs.writeFile(path.join(root, `index-${year}.json`), JSON.stringify(all, null, 2));
    console.log(`Saved ${year}: ${all.length} entries`);
  }
} else if (operation === 'get') {
  const plan = JSON.parse(await fs.readFile(args[0], 'utf8'));
  for (const item of plan) {
    const index = JSON.parse(await fs.readFile(path.join(root, `index-${item.year}.json`), 'utf8'));
    const matches = index.filter(e => e.name === item.member);
    if (matches.length !== 1) throw new Error(`Expected unique member: ${item.member}`);
    const entry = matches[0];
    const destination = path.resolve(root, 'Originals', item.local);
    if (!destination.startsWith(path.join(root, 'Originals') + path.sep)) throw new Error('Invalid destination');
    await fs.mkdir(path.dirname(destination), { recursive: true });
    let bytes;
    try { bytes = await fs.readFile(destination); } catch (e) { if (e.code !== 'ENOENT') throw e; }
    if (!bytes || bytes.length !== entry.size || crc32(bytes) !== entry.crc32) {
      const header = (await range(entry.url, entry.offset, entry.offset + 29)).bytes;
      if (header.readUInt32LE(0) !== 0x04034b50) throw new Error('Invalid local member header');
      const start = entry.offset + 30 + header.readUInt16LE(26) + header.readUInt16LE(28);
      const compressed = (await range(entry.url, start, start + entry.compressed - 1)).bytes;
      bytes = entry.method === 8 ? inflateRawSync(compressed, { maxOutputLength: 160 * 1024 * 1024 }) : entry.method === 0 ? compressed : null;
      if (!bytes || bytes.length !== entry.size || crc32(bytes) !== entry.crc32) throw new Error('Member integrity check failed');
      await fs.writeFile(destination, bytes);
    }
    item.archive = entry.url;
    item.sourceSha256 = createHash('sha256').update(bytes).digest('hex');
    item.sourceBytes = bytes.length;
    console.log(`Verified ${bytes.length} bytes: ${item.local}`);
  }
  await fs.writeFile(path.join(root, 'downloaded-sources.json'), JSON.stringify(plan, null, 2));
} else throw new Error('Usage: node FetchSonnissAudio.mjs index 2017 2018 | get plan.json');

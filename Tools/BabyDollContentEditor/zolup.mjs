import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { spawn } from 'node:child_process';

export const configPath = 'Game/Content/BabyDoll/Config';
const contentPath = 'Game/Content';
const scenePath = 'Game/Content/BabyDoll/Scenes';
const runtimePath = 'Binaries/v143/x64/Release';
const adapter = 'zolup-gallery-v1';
const format = 'babydoll-content-project';
export const tuning = {
  stumbleTime: [0.01, 3], stumbleMashSpeed: [1, 680], gripRecoverRate: [0, 60],
  lureDistance: [1, 4000], lureDuration: [0.1, 30], approachRoarDistance: [0, 3000],
};
const defaultTuning = [0.28, 100, 2, 500, 2.5, 0];
const cueNames = ['door_open', 'door_close'];

function requireValue(condition, message) {
  if (!condition) throw Error(message);
}
function read(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, ''));
}
function write(file, data) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  const temp = file + '.' + process.pid + '.tmp';
  fs.writeFileSync(temp, JSON.stringify(data, null, 2) + '\n', { flag: 'wx' });
  try { fs.renameSync(temp, file); } finally { fs.rmSync(temp, { force: true }); }
}
function relative(value) {
  requireValue(typeof value === 'string' && !/[\\:\x00-\x1f<>|?*"#]/.test(value)
    && value.split('/').every(part => part && part !== '..' && part !== '.'
      && !/[ .]$/.test(part) && !/^(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)/i.test(part)), 'Invalid relative asset path: ' + value);
  return value;
}
function contentRef(value) {
  requireValue(relative(value).startsWith(contentPath + '/'), 'Asset must be inside Game/Content: ' + value);
  return value;
}
function assetFile(root, value) {
  const asset = fs.realpathSync(path.join(root, relative(value)));
  const difference = path.relative(fs.realpathSync(root), asset);
  requireValue(!path.isAbsolute(difference) && difference !== '..' && !difference.startsWith('..' + path.sep), 'Asset is outside its source folder: ' + value);
  requireValue(fs.statSync(asset).isFile(), 'Asset is not a file: ' + value);
  return asset;
}
function filesInGltf(bytes) {
  const gltf = JSON.parse(bytes.toString('utf8').replace(/^\uFEFF/, ''));
  requireValue(gltf.asset?.version === '2.0' && gltf.meshes?.length, 'Choose a glTF 2.0 model containing a mesh.');
  return [...new Set([...(gltf.buffers ?? []), ...(gltf.images ?? [])]
    .map(entry => entry.uri).filter(uri => uri && !uri.startsWith('data:')).map(uri => relative(decodeURIComponent(uri))))];
}
function verifyWav(bytes) {
  requireValue(bytes.length >= 44 && bytes.toString('ascii', 0, 4) === 'RIFF'
    && bytes.toString('ascii', 8, 12) === 'WAVE', 'Choose a RIFF/WAVE audio file.');
}
function bundle(file, kind) {
  const ext = kind === 'model' ? '.gltf' : '.wav';
  requireValue(path.extname(file).toLowerCase() === ext, 'Expected ' + ext + ': ' + file);
  const bytes = fs.readFileSync(file);
  if (kind === 'sound') verifyWav(bytes);
  const related = kind === 'model' ? filesInGltf(bytes) : [];
  const entry = kind + ext;
  requireValue(!related.some(name => name.toLowerCase() === entry), 'A sidecar filename conflicts with the bundled model.');
  const sources = [[entry, bytes], ...related.map(name => [name, fs.readFileSync(assetFile(path.dirname(file), name))])];
  requireValue(sources.reduce((total, [, data]) => total + data.length, 0) <= 64 * 1024 * 1024, 'One imported asset may use up to 64 MB.');
  const hash = createHash('sha256');
  for (const [name, data] of sources) hash.update(name).update('\0').update(data);
  const id = hash.digest('hex').slice(0, 20);
  return { id, entry, name: path.basename(file), files: Object.fromEntries(sources.map(([name, data]) => [name, data.toString('base64')])) };
}
function isDoor(item) { return item.source === 'Locked exit gate#0' || item.behavior === 3; }
function readBaseline(root, file) {
  const scene = read(file);
  requireValue(scene.version === 1 && scene.baseLayout === 'babydoll-graybox-1' && Array.isArray(scene.items),
    'This adapter supports Gallery scene version 1. The editor project can still be opened independently.');
  requireValue(new Set(scene.items.map(item => item.id)).size === scene.items.length && scene.items.every(item => typeof item.id === 'string'),
    'The scene must contain unique placement IDs.');
  requireValue(scene.items.some(isDoor), 'The scene has no supported door placement.');
  const prototype = read(path.join(root, configPath, 'Prototype.json'));
  const audio = read(path.join(root, configPath, 'AudioCues.json'));
  const sounds = read(path.join(root, configPath, 'ObjectSounds.json'));
  requireValue(cueNames.every(name => Array.isArray(audio[name]?.files)), 'The current ZOLUP audio format is unsupported.');
  return { adapter, scene, prototype, audio, sounds, escape: read(path.join(root, configPath, 'Escape.json')) };
}
export function newProject(root, file = path.join(root, scenePath, 'Gallery.scene.json')) {
  return { format, version: 1, name: path.basename(file, '.scene.json'), edits: { models: {}, cues: {}, tuning: {} },
    assets: {}, baseline: readBaseline(root, file) };
}
export function openProject(file) {
  const project = read(file);
  requireValue(project.format === format && project.version === 1, 'Unsupported BabyDoll project version.');
  requireValue(project.baseline?.adapter === adapter && project.baseline.scene?.items && project.edits?.models && project.edits?.cues
    && project.edits?.tuning && project.assets, 'The BabyDoll project is incomplete.');
  return project;
}
export function updateProject(project, draft) {
  const updated = structuredClone(project);
  for (const [id, file] of Object.entries(draft.models ?? {})) {
    const item = updated.baseline.scene.items.find(item => item.id === id && isDoor(item));
    requireValue(item, 'The selected door ID does not exist: ' + id);
    if (!file) { delete updated.edits.models[id]; continue; }
    const asset = bundle(file, 'model');
    updated.assets[asset.id] = asset;
    updated.edits.models[id] = asset.id;
  }
  for (const [name, file] of Object.entries(draft.cues ?? {})) {
    requireValue(cueNames.includes(name), 'Unsupported door cue: ' + name);
    if (!file) { delete updated.edits.cues[name]; continue; }
    const asset = bundle(file, 'sound');
    updated.assets[asset.id] = asset;
    updated.edits.cues[name] = asset.id;
  }
  for (const [key, value] of Object.entries(draft.tuning ?? {})) {
    requireValue(Object.hasOwn(tuning, key) && Number.isFinite(value) && value >= tuning[key][0] && value <= tuning[key][1], 'Out of range: ' + key);
    if (value === summary({ ...updated, edits: { ...updated.edits, tuning: {} } }).values[key]) delete updated.edits.tuning[key];
    else updated.edits.tuning[key] = value;
  }
  const keep = new Set([...Object.values(updated.edits.models), ...Object.values(updated.edits.cues)]);
  updated.assets = Object.fromEntries(Object.entries(updated.assets).filter(([key]) => keep.has(key)));
  return updated;
}
export function reimport(project, root, file) {
  const updated = structuredClone(project);
  const baseline = readBaseline(root, file);
  const missing = Object.keys(updated.edits.models).filter(id => !baseline.scene.items.some(item => item.id === id && isDoor(item)));
  requireValue(!missing.length, 'Door ID changed. Existing project was preserved. Missing: ' + missing.join(', '));
  updated.baseline = baseline;
  return updated;
}
export function summary(project) {
  const { baseline, edits, assets } = project;
  const assetName = id => assets[id]?.name ?? assets[id]?.entry ?? id;
  return {
    name: project.name, itemCount: baseline.scene.items.length,
    doors: baseline.scene.items.filter(isDoor).map(item => ({
      id: item.id, name: item.name, model: edits.models[item.id] ? assetName(edits.models[item.id]) : item.visualAsset || item.asset || 'Gallery default model',
    })),
    cues: Object.fromEntries(cueNames.map(name => [name, edits.cues[name] ? [assetName(edits.cues[name])] : baseline.audio[name].files])),
    values: Object.fromEntries(Object.keys(tuning).map((key, index) => [key, edits.tuning[key] ?? baseline.prototype[key] ?? defaultTuning[index]])),
  };
}
export function saveProject(file, project) {
  requireValue(file.toLowerCase().endsWith('.babydoll.json'), 'Save as a .babydoll.json project file.');
  write(file, project);
}
export function exportProject(project, root, parent, runtime = path.join(root, runtimePath)) {
  const { baseline, edits, assets } = project;
  const scene = structuredClone(baseline.scene);
  const audio = structuredClone(baseline.audio);
  requireValue(baseline.adapter === adapter, 'This project needs a compatible ZOLUP adapter.');
  for (const file of ['SeonEngine.exe', 'dxcompiler.dll', 'dxil.dll', 'Render/D3D12/shader/defaultWorld_VS.hlsl']) {
    requireValue(fs.existsSync(path.join(runtime, file)), 'Missing ZOLUP runtime file: ' + path.join(runtime, file));
  }
  const assetPath = (id, entry) => {
    requireValue(/^[a-f0-9]{20}$/.test(id) && assets[id]?.entry === entry && assets[id].files[entry], 'Missing or invalid bundled asset: ' + id);
    return `${contentPath}/BabyDoll/EditorImported/${id}/${entry}`;
  };
  for (const [id, key] of Object.entries(edits.models)) {
    const item = scene.items.find(item => item.id === id && isDoor(item));
    requireValue(item, 'Door no longer exists: ' + id);
    item.visualAsset = assetPath(key, 'model.gltf');
    item.visualPosition ??= [0, 0, 0];
    item.visualRotation ??= [0, 0, 0, 1];
    item.visualScale ??= [1, 1, 1];
  }
  for (const [name, key] of Object.entries(edits.cues)) {
    requireValue(cueNames.includes(name), 'Unsupported door cue: ' + name);
    audio[name].files = [assetPath(key, 'sound.wav')];
  }
  const validatedTuning = updateProject(project, { tuning: edits.tuning }).edits.tuning;
  const prototype = { ...baseline.prototype, ...validatedTuning, sceneFile: 'Gallery.scene.json' };
  const rootPath = fs.realpathSync(root);
  const exportParent = fs.realpathSync(parent);
  // Copy-on-export. The source content, runtime and any previous export remain usable.
  const insideContent = path.relative(fs.realpathSync(path.join(rootPath, contentPath)), exportParent);
  requireValue(insideContent === '..' || insideContent.startsWith('..' + path.sep) || path.isAbsolute(insideContent), 'Choose an output folder outside Game/Content.');
  rejectEngineDestination(rootPath, exportParent);
  const output = fs.mkdtempSync(path.join(exportParent, 'BabyDoll-'));
  try {
    const copy = (source, destination) => {
      fs.mkdirSync(path.dirname(destination), { recursive: true });
      fs.cpSync(source, destination, { recursive: true });
    };
    copy(path.join(rootPath, contentPath, 'BabyDoll'), path.join(output, contentPath, 'BabyDoll'));
    // Assets beyond the BabyDoll folder can carry their own glTF/prefab dependencies.
    const external = [...scene.items.flatMap(item => [item.asset, item.visualAsset]), ...Object.values(audio).flatMap(cue => cue.files ?? [])]
      .filter(value => value && !value.startsWith(contentPath + '/BabyDoll/EditorImported/'));
    for (const ref of new Set(external)) {
      contentRef(ref);
      assetFile(rootPath, ref);
      const group = ref.split('/')[2];
      if (group !== 'BabyDoll' && !fs.existsSync(path.join(output, contentPath, group))) {
        copy(path.join(rootPath, contentPath, group), path.join(output, contentPath, group));
      }
    }
    for (const id of new Set([...Object.values(edits.models), ...Object.values(edits.cues)])) {
      for (const [file, encoded] of Object.entries(assets[id].files)) {
        const target = path.join(output, contentPath, 'BabyDoll', 'EditorImported', id, relative(file));
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(target, Buffer.from(encoded, 'base64'));
      }
    }
    for (const file of ['SeonEngine.exe', 'dxcompiler.dll', 'dxil.dll', 'Render']) {
      copy(path.join(runtime, file), path.join(output, runtimePath, file));
    }
    // Engine/Content in this checkout is runtime art only.
    if (fs.existsSync(path.join(rootPath, 'Engine/Content/Textures'))) {
      copy(path.join(rootPath, 'Engine/Content/Textures'), path.join(output, 'Engine/Content/Textures'));
    }
    write(path.join(output, scenePath, 'Gallery.scene.json'), scene);
    for (const [file, data] of Object.entries({ Prototype: prototype, AudioCues: audio, ObjectSounds: baseline.sounds, Escape: baseline.escape })) {
      write(path.join(output, configPath, file + '.json'), data);
    }
    fs.writeFileSync(path.join(output, 'Play.cmd'), '@echo off\r\ncd /d "%~dp0"\r\n"%~dp0Binaries\\v143\\x64\\Release\\SeonEngine.exe"\r\n');
    write(path.join(output, 'BabyDollExport.json'), { adapter, project: project.name, entry: runtimePath + '/SeonEngine.exe' });
    return output;
  } catch (error) {
    throw Error(`Export failed. The incomplete folder can be inspected at ${output}. ${error.message}`);
  }
}
export function rejectEngineDestination(root, destination) {
  const engine = path.join(root, 'Engine');
  if (!fs.existsSync(engine)) return;
  const actualDestination = fs.existsSync(destination) ? fs.realpathSync(destination)
    : path.join(fs.realpathSync(path.dirname(destination)), path.basename(destination));
  const difference = path.relative(fs.realpathSync(engine), actualDestination);
  requireValue(difference === '..' || difference.startsWith('..' + path.sep) || path.isAbsolute(difference), 'Choose a destination outside the Engine folder.');
}
export async function play(output) {
  const target = path.resolve(output);
  requireValue(read(path.join(target, 'BabyDollExport.json')).adapter === adapter, 'Select a BabyDoll export first.');
  const child = spawn(path.join(target, runtimePath, 'SeonEngine.exe'), [], { cwd: target, detached: true, stdio: 'ignore' });
  await new Promise((resolve, reject) => { child.once('spawn', resolve); child.once('error', reject); });
  child.unref();
  return child.pid;
}

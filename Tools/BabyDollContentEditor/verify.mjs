import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { configPath, newProject, openProject, reimport, saveProject, updateProject, exportProject, summary } from './zolup.mjs';

const root = fileURLToPath(new URL('../../', import.meta.url));
const parent = path.join(root, 'Intermediate/BabyDoll/ContentEditor');
fs.mkdirSync(parent, { recursive: true });
const run = fs.mkdtempSync(path.join(parent, 'check-'));
const sceneFile = path.join(root, 'Game/Content/BabyDoll/Scenes/Gallery.scene.json');
const modelFile = path.join(root, 'Game/Content/BabyDoll/Geometry/Box.gltf');
const wavFile = path.join(root, 'Game/Content/BabyDoll/Audio/Horror/gate_close_1.wav');
const playerModel = path.join(root, 'Game/Content/Characters/XBot/XBot.gltf');
const stitchModel = path.join(root, 'Game/Content/BabyDoll/Scissorman/Scissorman.gltf');
const protectedFiles = [sceneFile, path.join(root, configPath, 'Prototype.json'), path.join(root, configPath, 'AudioCues.json')];
const original = protectedFiles.map(file => fs.readFileSync(file));

const standaloneSources = path.join(run, 'user-assets');
fs.mkdirSync(standaloneSources);
for (const file of [modelFile, modelFile.replace(/\.gltf$/, '.bin'), wavFile]) {
  fs.copyFileSync(file, path.join(standaloneSources, path.basename(file)));
}
const projectFile = path.join(run, 'Gallery.babydoll.json');
const gallery = newProject(root, sceneFile);
const door = summary(gallery).doors[0].id;
const edited = updateProject(gallery, {
  models: { [door]: path.join(standaloneSources, 'Box.gltf') },
  cues: { door_open: path.join(standaloneSources, path.basename(wavFile)) },
  tuning: { stumbleTime: 0.45, lureDistance: 620 },
  characters: {
    player: { file: playerModel, height: 123, yaw: 10, groundOffset: 1, anchor: 'mixamorig:RightHand',
      clips: { idle: 'Idle', walk: 'Walk', run: 'Run' } },
    stitch: { file: stitchModel, height: 275, yaw: 90, groundOffset: 0, anchor: 'Head2',
      clips: { idle: 'Scissorman_Idle', walk: 'Scissorman_Walk', run: 'Scissorman_Run',
        roar: 'Scissorman_ChargeAttack', catch: 'Scissorman_SimplesAttack2' } },
  },
});
saveProject(projectFile, edited);
for (const name of fs.readdirSync(standaloneSources)) fs.unlinkSync(path.join(standaloneSources, name));
const reopened = openProject(projectFile);
assert.deepEqual(reopened.edits, edited.edits);
assert.deepEqual(reimport(reopened, root, sceneFile).edits, reopened.edits);
const playerEdit = reopened.edits.characters.player;
const remapped = updateProject(reopened, { characters: { player: { ...playerEdit, clips: { ...playerEdit.clips, walk: 'Run' } } } });
assert.equal(remapped.edits.characters.player.asset, playerEdit.asset);
assert.equal(summary(remapped).characters.player.bindings.clips.walk, 'Run');
assert.throws(() => updateProject(reopened, { characters: { player: { ...playerEdit, clips: { ...playerEdit.clips, walk: 'Missing' } } } }),
  /player \/ walk/);
const changedScene = structuredClone(gallery.baseline.scene);
changedScene.items.find(item => item.id === door).id = door + '-renamed';
const changedFile = path.join(run, 'changed.scene.json');
fs.writeFileSync(changedFile, JSON.stringify(changedScene));
assert.throws(() => reimport(reopened, root, changedFile), /Door ID changed/);
assert.throws(() => updateProject(reopened, { tuning: { stumbleTime: 4 } }), /Out of range/);

const output = exportProject(reopened, root, run);
const read = file => JSON.parse(fs.readFileSync(path.join(output, file), 'utf8'));
const scene = read('Game/Content/BabyDoll/Scenes/Gallery.scene.json');
const replacement = scene.items.find(item => item.id === door);
const sourceDoor = gallery.baseline.scene.items.find(item => item.id === door);
assert.equal(replacement.source, sourceDoor.source);
assert.deepEqual(replacement.position, sourceDoor.position);
assert.equal(replacement.collision, sourceDoor.collision);
assert.deepEqual(fs.readFileSync(path.join(output, replacement.visualAsset)), fs.readFileSync(modelFile));
assert.deepEqual(fs.readFileSync(path.join(path.dirname(path.join(output, replacement.visualAsset)), 'Box.bin')), fs.readFileSync(modelFile.replace(/\.gltf$/, '.bin')));
const audio = read(configPath + '/AudioCues.json');
assert.deepEqual(fs.readFileSync(path.join(output, audio.door_open.files[0])), fs.readFileSync(wavFile));
assert.deepEqual(audio.door_close, gallery.baseline.audio.door_close);
const prototype = read(configPath + '/Prototype.json');
assert.equal(prototype.stumbleTime, 0.45);
assert.equal(prototype.lureDistance, 620);
const characters = read(configPath + '/Characters.json');
assert.equal(characters.player.clips.walk, 'Walk');
assert.equal(characters.player.height, 123);
assert.equal(characters.player.anchor, 'mixamorig:RightHand');
assert.equal(characters.stitch.clips.roar, 'Scissorman_ChargeAttack');
assert.equal(characters.stitch.clips.catch, 'Scissorman_SimplesAttack2');
assert.notEqual(characters.player.model, characters.stitch.model);
assert.deepEqual(fs.readFileSync(path.join(output, characters.player.model)), fs.readFileSync(playerModel));
assert.deepEqual(fs.readFileSync(path.join(output, characters.stitch.model)), fs.readFileSync(stitchModel));
for (const [index, file] of protectedFiles.entries()) assert.deepEqual(fs.readFileSync(file), original[index]);
console.log(JSON.stringify({ output, projectFile, result: 'Gallery and character edits survived save, reopen, reimport and export' }));

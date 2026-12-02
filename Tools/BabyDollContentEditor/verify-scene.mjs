import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import { configPath, exportProject, newProject, openProject, saveProject, summary, updateProject } from './zolup.mjs';
import { previewGeometry } from './scene-preview.mjs';

const folder = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(folder, '../..');
const base = path.join(root, 'Intermediate/BabyDoll/ContentEditor');
fs.mkdirSync(base, { recursive: true });
const outputParent = fs.mkdtempSync(path.join(base, 'scene-'));
const file = path.join(outputParent, 'Gallery.babydoll.json');
const initial = newProject(root);
const id = summary(initial).doors[0].id;
const door = initial.baseline.scene.items.find(item => item.id === id);
const model = path.join(root, 'Game/Content/BabyDoll/Geometry/Box.gltf');
const wav = path.join(root, 'Game/Content/BabyDoll/Audio/Horror/gate_close_1.wav');
saveProject(file, updateProject(initial, { models: { [id]: model }, cues: { door_open: wav } }));
assert(previewGeometry(root, openProject(file), id)[0].points.length >= 9, 'replacement glTF has actual preview triangles');

// Pass the absolute Playwright package path to verify the actual viewport in Edge.
if (process.argv[2]) {
  const nodeRequire = createRequire(import.meta.url);
  const { chromium } = nodeRequire(process.argv[2]);
  const server = spawn(process.execPath, [path.join(folder, 'scene-server.mjs'), '--no-open', file], { stdio: ['ignore','pipe','inherit'] });
  try {
    const [line] = await new Promise((resolve, reject) => {
      server.stdout.once('data', chunk => resolve(chunk.toString().trim().split(/\r?\n/)));
      server.once('error', reject);
      server.once('exit', code => reject(Error('Scene server exited: ' + code)));
    });
    const browser = await chromium.launch({ channel: 'msedge', headless: true,
      args: ['--no-first-run'], downloadsPath: outputParent });
    try {
      const page = await browser.newPage({ viewport: { width: 1350, height: 850 } });
      const errors = [];
      page.on('pageerror', error => errors.push(error.message));
      await page.goto(line);
      const gate = page.getByRole('button', { name: 'Locked exit gate', exact: true });
      await gate.click();
      await page.locator('#focus').click();
      const redraw = () => page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
      await redraw();
      const scene = await page.locator('#scene').boundingBox();
      const pivot = [scene.x + scene.width/2, scene.y + scene.height/2];
      await page.mouse.click(scene.x+16, scene.y+180);
      await page.locator('#door-fields').waitFor({ state: 'hidden' });
      await redraw();
      await page.mouse.click(...pivot);
      await page.locator('#door-fields').waitFor({ state: 'visible' });
      // The overview orbit defines the positive X handle to the right and slightly down.
      const az = -.64, el = .94;
      const right = [Math.cos(az), 0, -Math.sin(az)];
      const up = [-Math.sin(az)*Math.sin(el), Math.cos(el), -Math.cos(az)*Math.sin(el)];
      const dx = right[0]*54, dy = -up[0]*54;
      await page.mouse.move(pivot[0]+dx,pivot[1]+dy);
      await page.mouse.down();
      await page.mouse.move(pivot[0]+dx*1.6,pivot[1]+dy*1.6, {steps: 7});
      await page.mouse.up();
      await page.waitForFunction(x => Number(document.getElementById('x').value) !== x, door.position[0]);
      await page.locator('#rotate').click();
      // Focus again so the updated door remains at the viewport centre.
      await page.locator('#focus').click();
      const projection = (x,z) => {
        const depth = 1230 - (x*Math.sin(az)+z*Math.cos(az))*Math.cos(el);
        const lens = Math.min(scene.width,scene.height)*1.43;
        return [pivot[0]+(x*right[0]+z*right[2])*lens/depth,pivot[1]-(x*up[0]+z*up[2])*lens/depth];
      };
      const radius = 1230/(Math.min(scene.width,scene.height)*1.43)*72;
      await page.mouse.move(...projection(radius,0));
      await page.mouse.down();
      await page.mouse.move(...projection(0,radius),{steps:12});
      await page.mouse.up();
      await page.waitForFunction(() => Math.abs(Number(document.getElementById('yaw').value)) > 60);
      await page.locator('[data-action="save"]').click();
      await page.getByRole('status').filter({hasText:'프로젝트에 저장했습니다.'}).waitFor();
      assert.deepEqual(errors, []);
      await page.screenshot({path: path.join(outputParent,'viewport.png')});
    } finally { await browser.close(); }
  } finally { server.kill(); }
} else {
  saveProject(file, updateProject(openProject(file), { transforms: { [id]: { position: [800,215,-1030], yaw: 90 } } }));
}

const project = openProject(file);
const result = exportProject(project, root, outputParent);
const read = target => JSON.parse(fs.readFileSync(path.join(result, target), 'utf8'));
const placed = read('Game/Content/BabyDoll/Scenes/Gallery.scene.json').items.find(item => item.id === id);
const edit = project.edits.transforms[id];
assert.deepEqual(placed.position, edit.position);
assert(Math.abs(placed.rotation[1] - Math.sin(edit.yaw*Math.PI/360)) < .00001);
assert.deepEqual(placed.scale, door.scale);
assert.equal(placed.source, door.source);
assert.deepEqual(fs.readFileSync(path.join(result,placed.visualAsset)), fs.readFileSync(model));
const audio = read(configPath + '/AudioCues.json');
assert.deepEqual(fs.readFileSync(path.join(result,audio.door_open.files[0])), fs.readFileSync(wav));
console.log(JSON.stringify({ result, edit, file, browser: Boolean(process.argv[2]) }));

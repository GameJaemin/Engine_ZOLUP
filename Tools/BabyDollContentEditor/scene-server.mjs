import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createServer } from 'node:http';
import { randomBytes } from 'node:crypto';
import { execFile, spawn } from 'node:child_process';
import { promisify } from 'node:util';
import { newProject, openProject, saveProject, updateProject, exportProject, play, sceneItems, summary, rejectEngineDestination } from './zolup.mjs';
import { previewGeometry } from './scene-preview.mjs';

const folder = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(folder, '../..');
const token = randomBytes(24).toString('hex');
const args = process.argv.slice(2);
const initialFile = args.find(arg => arg.toLowerCase().endsWith('.babydoll.json'));
let project = initialFile ? openProject(initialFile) : newProject(root);
let projectFile = initialFile ? path.resolve(initialFile) : '';
const modelCache = new Map();
let revision = 0;
let savedRevision = 0;
let busy = false;
const data = () => ({ name: project.name, items: sceneItems(project), summary: summary(project), projectFile,
  revision, dirty: revision !== savedRevision });
const staticFiles = { '/': 'scene.html', '/scene.css': 'scene.css', '/scene.mjs': 'scene.mjs' };
const types = { '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8' };
const picker = async (kind) => (await promisify(execFile)('powershell.exe',
  ['-NoProfile', '-STA', '-ExecutionPolicy', 'RemoteSigned', '-File', path.join(folder, 'scene-picker.ps1'),
    '-Kind', kind, '-Initial', kind === 'folder' ? path.join(root, 'Binaries') : projectFile ? path.dirname(projectFile) : root],
  { encoding: 'utf8', windowsHide: true })).stdout.trim();
async function body(req) {
  let size = 0;
  const list = [];
  for await (const chunk of req) {
    size += chunk.length;
    if (size > 65536) throw Error('Request is too large.');
    list.push(chunk);
  }
  return JSON.parse(Buffer.concat(list).toString('utf8') || '{}');
}
async function action(request) {
  // Browsers only send the action and editable values. File selection stays in the local dialog.
  switch (request.action) {
    case 'gallery':
      project = newProject(root); projectFile = ''; savedRevision = ++revision; modelCache.clear(); break;
    case 'open': {
      const chosen = await picker('project');
      if (!chosen) return { cancelled: true };
      project = openProject(chosen); projectFile = chosen; savedRevision = ++revision; modelCache.clear(); break;
    }
    case 'transform':
      project = updateProject(project, { transforms: { [request.id]: request.transform } }); ++revision; break;
    case 'model':
    case 'sound': {
      const chosen = await picker(request.action);
      if (!chosen) return { cancelled: true };
      const draft = request.action === 'model' ? { models: { [request.id]: chosen } } : { cues: { [request.cue]: chosen } };
      project = updateProject(project, draft); ++revision; modelCache.clear(); break;
    }
    case 'reset-model':
      project = updateProject(project, { models: { [request.id]: null } }); ++revision; modelCache.clear(); break;
    case 'reset-sound':
      project = updateProject(project, { cues: { [request.cue]: null } }); ++revision; break;
    case 'save':
    case 'save-as': {
      const chosen = request.action === 'save-as' || !projectFile ? await picker('save') : projectFile;
      if (!chosen) return { cancelled: true };
      rejectEngineDestination(root, chosen);
      saveProject(chosen, project); projectFile = chosen; savedRevision = revision; break;
    }
    case 'export':
    case 'play': {
      if (!projectFile || revision !== savedRevision) throw Error('Save the project before exporting.');
      const chosen = await picker('folder');
      if (!chosen) return { cancelled: true };
      const output = exportProject(project, root, chosen);
      if (request.action === 'play') await play(output);
      return { output };
    }
    default: throw Error('Unknown editor action.');
  }
  return { project: data() };
}
const server = createServer(async (req, res) => {
  res.setHeader('Cache-Control', 'no-store');
  res.setHeader('X-Content-Type-Options', 'nosniff');
  res.setHeader('Content-Security-Policy', "default-src 'self'; object-src 'none'; frame-ancestors 'none'");
  const json = (status, payload) => { res.writeHead(status, { 'Content-Type': 'application/json; charset=utf-8' }); res.end(JSON.stringify(payload)); };
  let ownsLock = false;
  try {
    const origin = `http://127.0.0.1:${server.address().port}`;
    if (req.headers.host !== new URL(origin).host || (req.headers.origin && req.headers.origin !== origin)) return json(403, { error: 'Local editor only.' });
    const url = new URL(req.url, origin);
    if (Object.hasOwn(staticFiles, url.pathname) && req.method === 'GET') {
      const file = path.join(folder, staticFiles[url.pathname]);
      res.writeHead(200, { 'Content-Type': types[path.extname(file)] });
      return res.end(fs.readFileSync(file));
    }
    if (req.headers['x-babydoll-token'] !== token) return json(403, { error: 'Open the editor from SceneView.cmd.' });
    if (url.pathname === '/api/project' && req.method === 'GET') return json(200, data());
    if (url.pathname === '/api/preview' && req.method === 'GET') {
      const id = url.searchParams.get('id');
      if (!modelCache.has(id)) modelCache.set(id, previewGeometry(root, project, id));
      return json(200, modelCache.get(id));
    }
    if (url.pathname !== '/api/action' || req.method !== 'POST') return json(404, { error: 'Not found.' });
    if (busy) return json(409, { error: 'An editor operation is in progress.' });
    ownsLock = busy = true;
    return json(200, await action(await body(req)));
  } catch (error) { return json(400, { error: error.message }); }
  finally { if (ownsLock) busy = false; }
});
server.listen(0, '127.0.0.1', () => {
  const url = `http://127.0.0.1:${server.address().port}/#${token}`;
  console.log(url);
  if (!args.includes('--no-open')) {
    const opener = spawn('rundll32.exe', ['url.dll,FileProtocolHandler', url], { windowsHide: true, stdio: 'ignore' });
    opener.once('error', error => console.error(error.message));
  }
});

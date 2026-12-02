import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { newProject, openProject, updateProject, reimport, summary, saveProject, exportProject, play, rejectEngineDestination, inspectCharacter } from './zolup.mjs';

const workspace = fileURLToPath(new URL('../../', import.meta.url));
try {
  const request = JSON.parse(fs.readFileSync(process.argv[2], 'utf8').replace(/^\uFEFF/, ''));
  const { action, root = workspace, projectFile, sceneFile, draft, output } = request;
  const destination = ['import', 'save', 'reimport'].includes(action) ? request.saveAs || projectFile : action === 'export' ? output : null;
  if (destination) {
    rejectEngineDestination(workspace, path.resolve(destination));
    rejectEngineDestination(root, path.resolve(destination));
  }
  let result;
  switch (action) {
    case 'inspect-character':
      result = inspectCharacter(request.modelFile);
      break;
    case 'import':
      saveProject(projectFile, newProject(root, sceneFile || undefined));
      result = summary(openProject(projectFile));
      break;
    case 'open':
      result = summary(openProject(projectFile));
      break;
    case 'save': {
      const project = updateProject(openProject(projectFile), draft);
      saveProject(request.saveAs || projectFile, project);
      result = summary(project);
      break;
    }
    case 'reimport': {
      const project = reimport(openProject(projectFile), root, sceneFile || path.join(root, 'Game/Content/BabyDoll/Scenes/Gallery.scene.json'));
      saveProject(projectFile, project);
      result = summary(project);
      break;
    }
    case 'export':
      result = { output: exportProject(openProject(projectFile), root, output, request.runtime || undefined) };
      break;
    case 'play':
      result = { pid: await play(output) };
      break;
    default:
      throw Error('Unknown editor action: ' + action);
  }
  console.log(JSON.stringify({ ok: true, result }));
} catch (error) {
  console.log(JSON.stringify({ ok: false, error: error.message }));
  process.exitCode = 1;
}

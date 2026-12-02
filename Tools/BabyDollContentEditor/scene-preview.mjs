import fs from 'node:fs';
import path from 'node:path';

const unit = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const multiply = (a, b) => Array.from({ length: 16 }, (_, i) => {
  const col = Math.floor(i / 4), row = i % 4;
  return a[row] * b[col * 4] + a[row + 4] * b[col * 4 + 1] + a[row + 8] * b[col * 4 + 2] + a[row + 12] * b[col * 4 + 3];
});
function matrix(node) {
  if (node.matrix) return node.matrix;
  const [x, y, z, w] = node.rotation ?? [0, 0, 0, 1];
  const [sx, sy, sz] = node.scale ?? [1, 1, 1];
  return [
    (1-2*(y*y+z*z))*sx, 2*(x*y+w*z)*sx, 2*(x*z-w*y)*sx, 0,
    2*(x*y-w*z)*sy, (1-2*(x*x+z*z))*sy, 2*(y*z+w*x)*sy, 0,
    2*(x*z+w*y)*sz, 2*(y*z-w*x)*sz, (1-2*(x*x+y*y))*sz, 0,
    ...(node.translation ?? [0, 0, 0]), 1,
  ];
}
function readWithin(root, relative) {
  const file = fs.realpathSync(path.resolve(root, relative));
  const delta = path.relative(fs.realpathSync(root), file);
  if (!delta || path.isAbsolute(delta) || delta === '..' || delta.startsWith('..' + path.sep)) throw Error('Preview asset path escaped its folder.');
  return fs.readFileSync(file);
}
export function previewGeometry(root, project, id) {
  const item = project.baseline.scene.items.find(item => item.id === id);
  if (!item) return null;
  const asset = project.assets[project.edits.models[id]];
  const ref = item.visualAsset || item.asset;
  if (!asset && !ref?.toLowerCase().endsWith('.gltf')) return null;
  const read = asset ? name => {
    if (!Object.hasOwn(asset.files, name)) throw Error('Missing glTF preview buffer.');
    return Buffer.from(asset.files[name], 'base64');
  } : name => readWithin(path.join(root, 'Game/Content'), path.posix.join(path.posix.dirname(ref.slice('Game/Content/'.length)), name));
  if (!asset && !ref.startsWith('Game/Content/')) throw Error('Preview supports models under Game/Content.');
  const doc = JSON.parse(read(asset?.entry ?? path.posix.basename(ref)).toString('utf8').replace(/^\uFEFF/, ''));
  const buffers = doc.buffers.map(buffer => {
    if (buffer.uri.startsWith('data:')) return Buffer.from(buffer.uri.split(',')[1], 'base64');
    return read(decodeURIComponent(buffer.uri));
  });
  const accessor = (index, expected) => {
    const a = doc.accessors[index], v = doc.bufferViews[a.bufferView];
    const count = expected === 'VEC3' ? 3 : 1;
    if (a.type !== expected || a.sparse || ![5121, 5123, 5125, 5126].includes(a.componentType)) throw Error('This glTF accessor is outside the scene preview format.');
    const size = {5121: 1, 5123: 2, 5125: 4, 5126: 4}[a.componentType];
    const method = {5121: 'readUInt8', 5123: 'readUInt16LE', 5125: 'readUInt32LE', 5126: 'readFloatLE'}[a.componentType];
    const offset = (v.byteOffset ?? 0) + (a.byteOffset ?? 0), stride = v.byteStride ?? size * count;
    if (a.count > 400000) throw Error('This mesh is too large for the scene preview.');
    return { count: a.count, get: (n, c = 0) => buffers[v.buffer][method](offset + n * stride + c * size) };
  };
  const meshes = [];
  let triangles = 0;
  function visit(index, parent, ancestors) {
    if (ancestors.has(index) || ancestors.size > 64) throw Error('Invalid glTF node hierarchy.');
    const node = doc.nodes[index];
    const world = multiply(parent, matrix(node));
    for (const primitive of doc.meshes?.[node.mesh]?.primitives ?? []) {
      if ((primitive.mode ?? 4) !== 4 || primitive.attributes.POSITION === undefined) continue;
      const p = accessor(primitive.attributes.POSITION, 'VEC3');
      const indices = primitive.indices === undefined ? { count: p.count, get: i => i } : accessor(primitive.indices, 'SCALAR');
      const sample = Math.max(1, Math.ceil(indices.count / 3 / 2600));
      const points = [];
      for (let i = 0; i + 2 < indices.count && triangles < 6500; i += sample * 3, triangles++) {
        for (let c = 0; c < 3; c++) {
          const n = indices.get(i + c);
          const x = p.get(n), y = p.get(n, 1), z = p.get(n, 2);
          points.push(-100*(world[0]*x+world[4]*y+world[8]*z+world[12]),
            100*(world[1]*x+world[5]*y+world[9]*z+world[13]),
            100*(world[2]*x+world[6]*y+world[10]*z+world[14]));
        }
      }
      if (points.length) meshes.push({ points, color: doc.materials?.[primitive.material]?.pbrMetallicRoughness?.baseColorFactor?.slice(0, 3) ?? [0.58, 0.69, 0.75] });
    }
    const visited = new Set([...ancestors, index]);
    for (const child of node.children ?? []) visit(child, world, visited);
  }
  for (const index of doc.scenes?.[doc.scene ?? 0]?.nodes ?? []) visit(index, unit, new Set());
  return meshes.length ? meshes : null;
}

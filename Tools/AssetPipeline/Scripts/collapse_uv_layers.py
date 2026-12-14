"""Blender 백그라운드: .blend 안의 메시마다 재질이 쓰는 UV를 첫 UV 레이어로 모으고 나머지 UV 레이어를 지운다.
엔진(GLTFLoader)은 TEXCOORD_0만 읽어 texCoord가 0이 아닌 텍스처가 있으면 모델을 열지 못한다.
사용: blender --background <file.blend> --python collapse_uv_layers.py   (파일을 덮어쓴다. 변환용 사본에만 쓴다)"""
import bpy


def MaterialUVName(material, mesh):
    """재질의 이미지 텍스처가 쓰는 UV 레이어 이름. UV Map 노드가 없으면 렌더용 활성 UV."""
    fallback = next((layer.name for layer in mesh.uv_layers if layer.active_render), mesh.uv_layers[0].name)
    if not material or not material.node_tree:
        return fallback
    names = {node.uv_map for node in material.node_tree.nodes if node.type == 'UVMAP' and node.uv_map}
    names |= {node.uv_map for node in material.node_tree.nodes if node.type == 'NORMAL_MAP' and node.uv_map}
    names &= {layer.name for layer in mesh.uv_layers}
    if len(names) > 1:
        print('WARN', material.name, 'uses several UV maps', sorted(names), '- first one kept')
    return sorted(names)[0] if names else fallback


changed = 0
for mesh in bpy.data.meshes:
    if len(mesh.uv_layers) <= 1:
        continue
    first = mesh.uv_layers[0]
    sources = {}
    for polygon in mesh.polygons:
        material = mesh.materials[polygon.material_index] if polygon.material_index < len(mesh.materials) else None
        name = MaterialUVName(material, mesh)
        if name == first.name:
            continue
        source = sources.setdefault(name, mesh.uv_layers[name].data)
        for loop in polygon.loop_indices:
            first.data[loop].uv = source[loop].uv
    for layer in list(mesh.uv_layers)[1:]:
        mesh.uv_layers.remove(layer)
    mesh.uv_layers[0].active = True
    mesh.uv_layers[0].active_render = True
    changed += 1

for material in bpy.data.materials:
    if material.node_tree:
        for node in material.node_tree.nodes:
            if node.type in ('UVMAP', 'NORMAL_MAP'):
                node.uv_map = ''

bpy.ops.wm.save_mainfile()
print('COLLAPSE_UV_DONE meshes', changed)

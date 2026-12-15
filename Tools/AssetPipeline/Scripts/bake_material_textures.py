"""Blender background: bake an object's final look into image textures, replacing procedural colors the engine can't read (node groups, color attributes, gradients).
The base color, metallic and roughness the Principled BSDF receives are baked via Emission and the normal via Normal bake, into one new UV, then replaced with a single plain material.
Usage: blender --background <conversion copy.blend> --python bake_material_textures.py -- <object name> <resolution> (overwrites the file)"""
import bpy, sys

args = sys.argv[sys.argv.index('--') + 1:]
objectName, size = args[0], int(args[1])
obj = bpy.data.objects[objectName]
mesh = obj.data
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
scene.cycles.samples = 1
scene.render.bake.margin = 8
scene.render.bake.use_clear = True

# 1) new UV for baking. Existing UVMap nodes name their UV explicitly, so render UV stays as is and only the active (bake target) changes.
renderUV = next(layer for layer in mesh.uv_layers if layer.active_render)
bakeUV = mesh.uv_layers.new(name='BakeUV')
mesh.uv_layers.active = bakeUV
renderUV.active_render = True
for other in bpy.data.objects:
    other.select_set(False)
bpy.context.view_layer.objects.active = obj
obj.select_set(True)
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.004)
bpy.ops.object.mode_set(mode='OBJECT')
renderUV.active_render = True


def Principled(material):
    return next((n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)


def Output(material):
    return next((n for n in material.node_tree.nodes if n.type == 'OUTPUT_MATERIAL' and n.is_active_output), None) or next((n for n in material.node_tree.nodes if n.type == 'OUTPUT_MATERIAL'), None)


materials = [m for m in {slot.material for slot in obj.material_slots} if m and m.use_nodes]
images = {}
for key, colorspace in (('BaseColor', 'sRGB'), ('Metallic', 'Non-Color'), ('Roughness', 'Non-Color'), ('Normal', 'Non-Color')):
    image = bpy.data.images.new(f'{objectName}_{key}', size, size, alpha=False, float_buffer=False)
    image.colorspace_settings.name = colorspace
    images[key] = image


def SetTarget(image):
    for material in materials:
        tree = material.node_tree
        node = tree.nodes.get('__bake_target') or tree.nodes.new('ShaderNodeTexImage')
        node.name = '__bake_target'
        node.image = image
        node.interpolation = 'Linear'
        tree.nodes.active = node
        node.select = True


def BakeChannel(key, inputName):
    """Connect what feeds the Principled input to an Emission shader and bake it. Unlinked inputs use their value."""
    saved = []
    for material in materials:
        tree = material.node_tree
        bsdf, out = Principled(material), Output(material)
        if not out:
            continue
        surfaceLinks = [(l.from_socket) for l in out.inputs['Surface'].links]
        saved.append((material, surfaceLinks))
        emission = tree.nodes.new('ShaderNodeEmission')
        emission.name = '__bake_emission'
        emission.inputs['Strength'].default_value = 1.0
        source = bsdf.inputs[inputName] if bsdf else None
        if source and source.is_linked:
            tree.links.new(source.links[0].from_socket, emission.inputs['Color'])
        elif source:
            value = source.default_value
            emission.inputs['Color'].default_value = (value[0], value[1], value[2], 1) if hasattr(value, '__len__') else (value, value, value, 1)
        else:
            emission.inputs['Color'].default_value = (0.5, 0.5, 0.5, 1) if key != 'Metallic' else (0, 0, 0, 1)
        tree.links.new(emission.outputs['Emission'], out.inputs['Surface'])
    SetTarget(images[key])
    bpy.ops.object.bake(type='EMIT')
    for material, surfaceLinks in saved:
        tree = material.node_tree
        tree.nodes.remove(tree.nodes['__bake_emission'])
        for socket in surfaceLinks:
            tree.links.new(socket, Output(material).inputs['Surface'])
    print('BAKED', key)


BakeChannel('BaseColor', 'Base Color')
BakeChannel('Metallic', 'Metallic')
BakeChannel('Roughness', 'Roughness')
SetTarget(images['Normal'])
scene.render.bake.normal_space = 'TANGENT'
bpy.ops.object.bake(type='NORMAL')
print('BAKED Normal')

# 2) replace with one plain material and keep only BakeUV.
baked = bpy.data.materials.new(f'{objectName}_Baked')
baked.use_nodes = True
tree = baked.node_tree
bsdf = Principled(baked)
def Tex(key, y):
    node = tree.nodes.new('ShaderNodeTexImage')
    node.image = images[key]
    node.location = (-600, y)
    return node
tree.links.new(Tex('BaseColor', 300).outputs['Color'], bsdf.inputs['Base Color'])
tree.links.new(Tex('Metallic', 0).outputs['Color'], bsdf.inputs['Metallic'])
tree.links.new(Tex('Roughness', -300).outputs['Color'], bsdf.inputs['Roughness'])
normalMap = tree.nodes.new('ShaderNodeNormalMap')
tree.links.new(Tex('Normal', -600).outputs['Color'], normalMap.inputs['Color'])
tree.links.new(normalMap.outputs['Normal'], bsdf.inputs['Normal'])
for image in images.values():
    image.pack()
mesh.materials.clear()
mesh.materials.append(baked)
for polygon in mesh.polygons:
    polygon.material_index = 0
for layer in [l for l in mesh.uv_layers if l.name != 'BakeUV']:
    mesh.uv_layers.remove(layer)
mesh.uv_layers['BakeUV'].active = True
mesh.uv_layers['BakeUV'].active_render = True
bpy.ops.wm.save_mainfile()
print('BAKE_DONE', objectName, size)

"""스티치(Creature) 'Climb' 클립 제작 - Blender 백그라운드 전용.

상행 컨베이어 통로(폭 240cm, 양옆 벽 x=±120cm, 경사 약 10.6도)를 스티치가
양손으로 벽을 번갈아 짚으며 끌어오르는 제자리 루프 클립을 만들고,
Creature.gltf에 'Climb' 애니메이션으로 병합한다.

  blender -b --factory-startup -P Tools/AssetPipeline/BuildStitchClimb.py -- [--preview DIR] [--no-merge]

- 손이 벽에 붙어 있는 동안 손은 몸 기준으로 STRIDE m를 뒤로 미끄러진다.
  즉 클립 1회 재생(CYCLE_FRAMES/24초)에 2*STRIDE m를 오른다. 게임 코드는
  실제 이동 속도 / REFERENCE_SPEED 로 재생 속도를 맞춘다.
- 원점은 벨트 윗면, 몸 앞은 Blender -Y(glTF +Z).
- EXTENT 출력: 변형된 메시의 좌우 끝. 벽을 짚는 프레임에서 ±1.2 근처여야 한다.
"""

import math
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'Tools' / 'AssetPipeline' / 'Scripts'))
from gltf_asset import Document, MergeAnimation  # noqa: E402

MODEL = ROOT / 'Game' / 'Content' / 'Characters' / 'Creature' / 'Creature.gltf'
STAGE = ROOT / 'Intermediate' / 'AssetPipeline' / 'StitchClimb'
CLIP = 'Climb'
FPS = 24
CYCLE_FRAMES = 20            # 0.833초 1회 = 왼손 짚기 + 오른손 짚기
STRIDE = 1.2                 # 손 하나가 벽에 붙어 있는 동안 몸이 나아가는 거리(m)
WALL_X = 0.8                 # Hand 뼈 머리 x. 손+발톱이 60cm라 이 위치에서 발톱 끝이 벽면 x=1.2에 박힌다
CLAW_OPEN, CLAW_GRIP = 10.0, 27.0  # 발톱 오므림(도): 휘두를 때 / 벽을 짚을 때
SLOPE = math.radians(10.6)   # 벨트 경사: 앞(-Y)으로 갈수록 높다
REFERENCE_SPEED = 2 * STRIDE / (CYCLE_FRAMES / FPS)  # m/s


def Args():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    preview = Path(argv[argv.index('--preview') + 1]) if '--preview' in argv else None
    return preview, '--no-merge' not in argv


def Smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def Ground(y):
    return max(-0.2, -y * math.tan(SLOPE))


def HandTarget(phase, side):
    """phase 0..1. 앞 절반은 벽에 붙어 뒤로 당기고, 뒤 절반은 벽에서 떼어 앞으로 뻗는다."""
    front, back = Vector((side * WALL_X, -0.95, 2.15)), Vector((side * WALL_X, 0.25, 1.55))
    if phase < 0.5:
        t = phase / 0.5
        # 당기기: 처음엔 꽉 잡고 버티다 끝으로 갈수록 빠르게 끌어내린다(선형에 가깝게 유지해 미끄러짐을 막는다).
        p = front.lerp(back, t)
        p.z -= 0.08 * math.sin(math.pi * t)
        return p, 1.0
    t = Smooth((phase - 0.5) / 0.5)
    p = back.lerp(front, t)
    p.x = side * (WALL_X - 0.28 * math.sin(math.pi * t))   # 벽에서 떼어 안쪽으로 휘두른다
    p.z += 0.55 * math.sin(math.pi * t)                     # 위로 크게 치켜든다
    return p, 0.0


def FootTarget(phase, side):
    front, back = -0.6, 0.6
    x = side * 0.44
    if phase < 0.5:
        y = front + (back - front) * (phase / 0.5)
        return Vector((x, y, 0.18 + Ground(y)))
    t = Smooth((phase - 0.5) / 0.5)
    y = back + (front - back) * t
    return Vector((x, y, 0.18 + Ground(y) + 0.32 * math.sin(math.pi * t)))


def RotateAbout(matrix, pivot, rotation):
    return Matrix.Translation(pivot) @ rotation.to_matrix().to_4x4() @ Matrix.Translation(-pivot) @ matrix


def main():
    preview, merge = Args()
    STAGE.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(MODEL))
    scene = bpy.context.scene
    scene.render.fps = FPS
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    meshes = [o for o in bpy.data.objects if o.type == 'MESH' and o.parent == arm]
    for o in bpy.data.objects:
        if o not in meshes and o != arm:
            bpy.data.objects.remove(o, do_unlink=True)
    bones = arm.pose.bones
    rest = {b.name: b.matrix_local.copy() for b in arm.data.bones}

    # 촉수·귀·이빨 등은 Patrol_Walk 첫 프레임(촉수 닫힘) 자세를 기본으로 쓴다.
    arm.animation_data_create()
    base = bpy.data.actions['Patrol_Walk']
    arm.animation_data.action = base
    if base.slots:
        arm.animation_data.action_slot = base.slots[0]
    scene.frame_set(int(base.frame_range[0]))
    basePose = {pb.name: pb.matrix_basis.copy() for pb in bones}
    arm.animation_data.action = None
    for pb in bones:
        pb.rotation_mode = 'QUATERNION'

    bpy.context.preferences.edit.keyframe_new_interpolation_type = 'LINEAR'
    action = bpy.data.actions.new(CLIP)
    arm.animation_data.action = action

    # 팔·다리 IK
    targets = {}
    def Empty(name):
        e = bpy.data.objects.new(name, None)
        scene.collection.objects.link(e)
        e.parent = arm
        targets[name] = e
        return e
    for side, s in (('L', 1), ('R', -1)):
        hand, pole = Empty(f'HandIK.{side}'), Empty(f'ElbowPole.{side}')
        c = bones[f'Forearm.{side}'].constraints.new('IK')
        c.target, c.pole_target, c.chain_count = hand, pole, 2
        c.pole_angle = math.radians(-90 if s > 0 else -90)
        foot, knee = Empty(f'FootIK.{side}'), Empty(f'KneePole.{side}')
        c = bones[f'Shin.{side}'].constraints.new('IK')
        c.target, c.pole_target, c.chain_count = foot, knee, 2
        c.pole_angle = math.radians(-90)

    spine = ['Hips', 'Spine01', 'Spine02', 'Chest', 'Neck', 'Head']
    for frame in range(CYCLE_FRAMES + 1):
        phase = frame / CYCLE_FRAMES
        scene.frame_set(frame)
        for pb in bones:
            pb.matrix_basis = basePose[pb.name]
        bpy.context.view_layer.update()
        w = 2 * math.pi * phase
        grip = math.cos(w)            # +1: 왼손이 막 짚음, -1: 오른손이 막 짚음
        # 몸통: 앞으로 숙이고, 당기는 손 쪽으로 비틀고, 걸음마다 위아래로 들썩인다.
        hipsOffset = Vector((0.06 * math.sin(w), -0.12, -0.17 + 0.05 * math.cos(2 * w)))
        rotations = {
            'Hips': Euler((math.radians(16 + 3 * math.cos(2 * w)), math.radians(4 * math.sin(w)), math.radians(-7 * math.sin(w))), 'XYZ'),
            'Spine01': Euler((math.radians(8), 0, math.radians(-5 * math.sin(w))), 'XYZ'),
            'Spine02': Euler((math.radians(6), math.radians(-3 * math.sin(w)), math.radians(-6 * math.sin(w))), 'XYZ'),
            'Chest': Euler((math.radians(4 + 4 * math.cos(2 * w)), 0, math.radians(-6 * math.sin(w))), 'XYZ'),
            'Neck': Euler((math.radians(-16), 0, math.radians(8 * math.sin(w))), 'XYZ'),
            'Head': Euler((math.radians(-20 - 4 * math.cos(2 * w)), math.radians(-5 * math.sin(w)), math.radians(10 * math.sin(w))), 'XYZ'),
        }
        for name in spine:
            pb = bones[name]
            bpy.context.view_layer.update()
            current = pb.matrix.copy()
            pivot = current.translation.copy()
            m = RotateAbout(current, pivot, rotations[name].to_quaternion())
            if name == 'Hips':
                m = Matrix.Translation(hipsOffset) @ m
            pb.matrix = m
        bpy.context.view_layer.update()
        # 입: 으르렁거리며 벌린다.
        jaw = bones['Jaw']
        jaw.matrix = RotateAbout(jaw.matrix.copy(), jaw.matrix.translation.copy(),
                                 Quaternion(Vector((1, 0, 0)), math.radians(22 + 8 * math.sin(2 * w))))
        bpy.context.view_layer.update()
        # 귀가 몸짓을 따라 출렁인다.
        for side, s in (('L', 1), ('R', -1)):
            for i, amount in ((1, 6), (2, 10), (3, 14)):
                ear = bones[f'Ear_0{i}.{side}']
                bpy.context.view_layer.update()
                ear.matrix = RotateAbout(ear.matrix.copy(), ear.matrix.translation.copy(),
                                         Quaternion(Vector((0, 1, 0)), s * math.radians(amount * math.sin(w * 2 - i * 0.8))))
        bpy.context.view_layer.update()

        # IK 목표(아마추어 공간 = 오브젝트 로컬)
        for side, s, offset in (('L', 1, 0.0), ('R', -1, 0.5)):
            p = (phase + offset) % 1.0
            handPos, planted = HandTarget(p, s)
            targets[f'HandIK.{side}'].location = handPos
            targets[f'ElbowPole.{side}'].location = Vector((s * 1.9, 0.6, 2.6))
            footPhase = (phase + offset + 0.5) % 1.0  # 왼손과 오른발이 함께 민다
            targets[f'FootIK.{side}'].location = FootTarget(footPhase, s)
            targets[f'KneePole.{side}'].location = Vector((s * 0.7, -1.5, 0.6))
            for e in ('HandIK', 'ElbowPole', 'FootIK', 'KneePole'):
                targets[f'{e}.{side}'].keyframe_insert('location', frame=frame)
        bpy.context.view_layer.update()
        for pb in bones:
            if not pb.name.startswith(('Forearm', 'UpperArm', 'Thigh', 'Shin')):
                pb.keyframe_insert('location', frame=frame)
                pb.keyframe_insert('rotation_quaternion', frame=frame)
                pb.keyframe_insert('scale', frame=frame)

    # IK를 포함한 최종 자세를 모든 뼈에 굽는다.
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='POSE')
    bpy.ops.pose.select_all(action='SELECT')
    bpy.ops.nla.bake(frame_start=0, frame_end=CYCLE_FRAMES, step=1, only_selected=False, visual_keying=True,
                     clear_constraints=True, use_current_action=True, bake_types={'POSE'})
    bpy.ops.object.mode_set(mode='OBJECT')
    for e in list(targets.values()):
        bpy.data.objects.remove(e, do_unlink=True)
    baked = arm.animation_data.action
    OrientHands(arm, rest)
    baked.name = CLIP
    MeshExtent(arm, meshes)

    if preview:
        RenderPreview(arm, preview)

    # 내보내기 → Creature.gltf에 병합
    clipPath = STAGE / 'Climb.gltf'
    bpy.ops.object.select_all(action='DESELECT')
    for o in [arm] + meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.gltf(filepath=str(clipPath), check_existing=False, export_format='GLTF_SEPARATE', use_selection=True,
                              export_materials='NONE', export_cameras=False, export_lights=False, export_yup=True,
                              export_animations=True, export_animation_mode='ACTIVE_ACTIONS', export_force_sampling=True,
                              export_frame_step=1, export_frame_range=False, export_anim_slide_to_zero=True,
                              export_optimize_animation_size=False, export_skins=True, export_morph=False)
    exported = Document(clipPath)
    animations = exported.data.get('animations', [])
    assert len(animations) == 1, f'expected one animation, got {len(animations)}'
    print('CLIMB reference speed m/s', REFERENCE_SPEED)
    if merge:
        document = Document(MODEL)
        document.data['animations'] = [a for a in document.data.get('animations', []) if a.get('name') != CLIP]
        MergeAnimation(document, exported, animations[0], CLIP, None, FPS)
        document.Save()
        print('CLIMB merged into', MODEL)


def GripWeight(phase):
    """1: 손바닥이 벽을 짚음, 0: 벽에서 떼어 휘두르는 중."""
    if phase < 0.5:
        return 1.0
    if phase < 0.62:
        return 1.0 - Smooth((phase - 0.5) / 0.12)
    if phase > 0.88:
        return Smooth((phase - 0.88) / 0.12)
    return 0.0


def Frame(direction, normal):
    d = direction.normalized()
    n = (normal - d * normal.dot(d)).normalized()
    return Matrix((d, n, d.cross(n))).transposed()


def OrientHands(arm, rest):
    """IK가 정한 손목 위치는 두고, 손바닥이 벽을 향하고 발톱이 위·앞을 향하게 손을 돌린 뒤 발톱을 오므린다."""
    scene, bones = bpy.context.scene, arm.pose.bones
    for frame in range(CYCLE_FRAMES + 1):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        for side, s, offset in (('L', 1, 0.0), ('R', -1, 0.5)):
            weight = GripWeight((frame / CYCLE_FRAMES + offset) % 1.0)
            restRotation = rest[f'Hand.{side}'].to_3x3()
            restFrame = Frame(restRotation.col[1], Vector((0, 0, -1)))
            grip, swing = Vector((0, -0.45, 1)).normalized(), Vector((0, -1, 0.35)).normalized()
            direction = swing.lerp(grip, weight)
            palm = Vector((s, -0.35 * (1 - weight), 0))
            rotation = Frame(direction, palm) @ restFrame.transposed()
            hand = bones[f'Hand.{side}']
            head = hand.matrix.translation.copy()
            hand.matrix = Matrix.Translation(head) @ (rotation @ restRotation).to_4x4()
            hand.keyframe_insert('rotation_quaternion', frame=frame)
            hand.keyframe_insert('location', frame=frame)
            bpy.context.view_layer.update()
            axis = (rotation @ restFrame.col[2]).normalized()
            angle = math.radians(CLAW_OPEN + (CLAW_GRIP - CLAW_OPEN) * weight)
            for i in range(1, 6):
                claw = bones[f'Claw_0{i}.{side}']
                bpy.context.view_layer.update()
                current = claw.matrix.copy()
                tip = current.to_3x3().col[1]
                best = max((Quaternion(axis, sign * angle) for sign in (1, -1)), key=lambda q: (q @ tip).dot(palm.normalized()))
                claw.matrix = RotateAbout(current, current.translation.copy(), best)
                claw.keyframe_insert('rotation_quaternion', frame=frame)
                claw.keyframe_insert('location', frame=frame)


def MeshExtent(arm, meshes):
    """변형된 메시의 좌우 끝(벽면 x=±1.2 확인용)."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for frame in range(0, CYCLE_FRAMES + 1, 5):
        bpy.context.scene.frame_set(frame)
        depsgraph.update()
        xs = []
        for obj in meshes:
            ev = obj.evaluated_get(depsgraph)
            m = ev.to_mesh()
            xs += [(arm.matrix_world.inverted() @ obj.matrix_world @ v.co).x for v in m.vertices]
            ev.to_mesh_clear()
        print('EXTENT', frame, round(min(xs), 3), round(max(xs), 3))


def RenderPreview(arm, folder):
    folder.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.render.resolution_x, scene.render.resolution_y = 640, 480
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'SINGLE'
    # 통로 벽과 벨트
    for x in (1.2 + 0.05, -1.2 - 0.05):
        bpy.ops.mesh.primitive_cube_add(size=1, location=(x, 0, 2))
        bpy.context.object.scale = (0.1, 6, 4)
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, -0.05))
    bpy.context.object.scale = (2.4, 6, 0.1)
    bpy.context.object.rotation_euler = (-SLOPE, 0, 0)
    for wall in [o for o in scene.objects if o.type == 'MESH' and o.name.startswith('Cube')]:
        wall.display_type = 'WIRE' if wall.location.z > 1 else 'SOLID'
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = 4.6
    walls = [o for o in scene.objects if o.name.startswith('Cube') and abs(o.location.x) > 1]
    views = {'front': ((0, -9, 1.7), (math.radians(90), 0, 0)),
             'side': ((9, -0.3, 1.7), (math.radians(90), 0, math.radians(90))),
             'top': ((0, -0.3, 9), (0, 0, 0))}
    for view, (loc, rot) in views.items():
        cam.location, cam.rotation_euler = loc, rot
        for wall in walls:
            wall.hide_render = view == 'side' and wall.location.x > 0
        for frame in (0, 5, 10, 15):
            scene.frame_set(frame)
            scene.render.filepath = str(folder / f'{view}_{frame:02d}.png')
            bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    main()

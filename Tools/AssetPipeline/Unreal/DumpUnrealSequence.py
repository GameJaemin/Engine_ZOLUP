# Dumps one Unreal level sequence to JSON. Runs inside the Unreal editor
# (UE 5.8, PythonScriptPlugin). Reads the sequence and its level only; saves nothing.
#
#   UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
#     -script="<this file> <sequence path> <level path> [output.json]"
#     -EnablePlugins=PythonScriptPlugin -unattended -nullrhi -nosplash
#
# Each binding: its id, parent binding, display name and the bound object (name,
# label, class, attach parent, mesh, camera filmback). Each track: class,
# property name/path and sections. Each channel: its keys (frame, value,
# interpolation, tangents) and the values Unreal evaluates at every display
# frame of the playback range ("baked"), so an engine player can be compared.
# Frames are display frames. "baked" is the channel alone: section easing and
# blending between sections are not applied. Each section also keeps its easing
# settings as text, transform sections keep the baked rotation as Unreal
# quaternions, and animation sections keep the clip length and rate scale.
# Animation sections and skeletal mesh actors also keep the file Unreal imported
# the clip or mesh from ("animationSource", "skeletalMeshSource").
# Bound lights (light actors and light components) keep their color (sRGB bytes),
# intensity, units, temperature, attenuation radius, cone angles and shadow flag ("light").
# Animation offsets are in ticks (tickResolution).
import json
import os
import sys

import unreal

sequence_path = sys.argv[1] if len(sys.argv) > 1 else "/Game/Cinematic/SEQ_TRG01_04_StitchArrival"
level_path = sys.argv[2] if len(sys.argv) > 2 else "/Game/Cinematic/L_1F_Cinematic"
output = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(__file__), "Data", sequence_path.split("/")[-1] + ".json")


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def quat(q):
    return [round(q.x, 6), round(q.y, 6), round(q.z, 6), round(q.w, 6)]


def source_file(asset):
    """The file Unreal imported this asset from (absolute), or None."""
    data = asset.get_editor_property("asset_import_data") if asset else None
    name = data.get_first_filename() if data else ""
    return name or None


def plain(value):
    """JSON-safe key value: numbers and bools as they are, anything else as text."""
    if isinstance(value, (bool, int, float)) or value is None:
        return value
    if hasattr(value, "export_text"):
        return value.export_text()
    return str(value)


def enum_name(value):
    return str(value).split(".")[-1].rstrip(">").split(":")[0].strip()


def frame(t):
    """FrameTime in display frames, as a float."""
    return t.frame_number.value + t.sub_frame


unreal.log("UnrealSequenceDump loading " + level_path)
world = unreal.EditorLoadingAndSavingUtils.load_map(level_path)
seq = unreal.load_asset(sequence_path)
if not seq:
    raise RuntimeError("Sequence not found: " + sequence_path)

display_rate = seq.get_display_rate()
tick_resolution = seq.get_tick_resolution()
start, end = seq.get_playback_start(), seq.get_playback_end()
playback_range = seq.make_range(start, end - start)


def channel_row(channel):
    row = {"name": str(channel.channel_name), "class": channel.get_class().get_name(), "keys": []}
    if hasattr(channel, "has_default") and channel.has_default():
        row["default"] = plain(channel.get_default())
    for key in channel.get_keys():
        item = {"frame": frame(key.get_time()), "value": plain(key.get_value())}
        if hasattr(key, "get_interpolation_mode"):
            item["interp"] = enum_name(key.get_interpolation_mode())
            item["tangentMode"] = enum_name(key.get_tangent_mode())
            item["arrive"] = key.get_arrive_tangent()
            item["leave"] = key.get_leave_tangent()
        row["keys"].append(item)
    if hasattr(channel, "evaluate_keys"):
        row["baked"] = [plain(v) for v in channel.evaluate_keys(playback_range, display_rate)]
    return row


def section_row(section):
    row = {
        "class": section.get_class().get_name(),
        "start": section.get_start_frame() if section.has_start_frame() else None,
        "end": section.get_end_frame() if section.has_end_frame() else None,
        "channels": [channel_row(c) for c in section.get_all_channels()],
        # The easing fields are not exposed to Python one by one, so the whole struct is kept as text.
        "easing": section.get_editor_property("easing").export_text(),
    }
    if isinstance(section, unreal.MovieScene3DTransformSection):
        row["bakedRotation"] = baked_quaternions(row["channels"])
    if isinstance(section, unreal.MovieSceneCameraCutSection):
        camera = seq.resolve_binding_id(section.get_camera_binding_id())
        row["camera"] = camera.get_id().to_string()
    if isinstance(section, unreal.MovieSceneSkeletalAnimationSection):
        params = section.params
        row["animation"] = params.animation.get_path_name() if params.animation else None
        row["animationSource"] = source_file(params.animation)
        row["firstLoopStartOffset"] = params.first_loop_start_frame_offset.value
        row["startOffset"] = params.start_frame_offset.value
        row["endOffset"] = params.end_frame_offset.value
        row["playRate"] = params.play_rate.export_text()
        row["reverse"] = bool(params.reverse)
        row["animationLength"] = params.animation.get_play_length() if params.animation else None
        row["rateScale"] = params.animation.get_editor_property("rate_scale") if params.animation else None
    return row


def baked_quaternions(channels):
    """Unreal's own quaternion for every baked frame. Rotation.X/Y/Z are roll/pitch/yaw in degrees."""
    by_name = {c["name"]: c["baked"] for c in channels}
    rolls, pitches, yaws = by_name["Rotation.X"], by_name["Rotation.Y"], by_name["Rotation.Z"]
    return [quat(unreal.Rotator(roll=r, pitch=p, yaw=y).quaternion()) for r, p, y in zip(rolls, pitches, yaws)]


def track_row(track):
    row = {"class": track.get_class().get_name(), "name": str(track.get_display_name()), "sections": [section_row(s) for s in track.get_sections()]}
    if isinstance(track, unreal.MovieScenePropertyTrack):
        row["property"] = str(track.get_property_name())
        row["propertyPath"] = track.get_property_path()
    return row


def light_row(light):
    """Light component values the engine needs to rebuild the light. Color is Unreal's sRGB bytes."""
    color = light.get_editor_property("light_color")
    row = {
        "intensity": light.get_editor_property("intensity"),
        "color": [color.r, color.g, color.b],
        "castShadows": bool(light.get_editor_property("cast_shadows")),
        "useTemperature": bool(light.get_editor_property("use_temperature")),
        "temperature": light.get_editor_property("temperature"),
    }
    if isinstance(light, unreal.LocalLightComponent):
        row["intensityUnits"] = enum_name(light.get_editor_property("intensity_units"))
        row["attenuationRadius"] = light.get_editor_property("attenuation_radius")
    if isinstance(light, unreal.SpotLightComponent):
        row["innerConeAngle"] = light.get_editor_property("inner_cone_angle")
        row["outerConeAngle"] = light.get_editor_property("outer_cone_angle")
    return row


def object_row(obj):
    row = {"name": obj.get_name(), "class": obj.get_class().get_name()}
    if isinstance(obj, unreal.Actor):
        t = obj.get_actor_transform()
        parent = obj.get_attach_parent_actor()
        row["label"] = obj.get_actor_label()
        row["attachParent"] = parent.get_name() if parent else None
        row["location"] = vec(t.translation)
        row["rotation"] = quat(t.rotation)
        row["scale"] = vec(t.scale3d)
        row["hiddenInGame"] = bool(obj.get_editor_property("hidden"))
        if isinstance(obj, unreal.SkeletalMeshActor):
            mesh = obj.skeletal_mesh_component.get_skeletal_mesh_asset()
            row["skeletalMesh"] = mesh.get_path_name() if mesh else None
            row["skeletalMeshSource"] = source_file(mesh)
        if isinstance(obj, unreal.StaticMeshActor):
            mesh = obj.static_mesh_component.static_mesh
            row["staticMesh"] = mesh.get_path_name() if mesh else None
        if isinstance(obj, unreal.CineCameraActor):
            cam = obj.get_cine_camera_component()
            row["sensor"] = [cam.filmback.sensor_width, cam.filmback.sensor_height]
            row["focalLength"] = cam.current_focal_length
        if isinstance(obj, unreal.Light):
            light = obj.get_component_by_class(unreal.LightComponent)
            if light:
                row["light"] = light_row(light)
    else:
        owner = obj.get_owner() if hasattr(obj, "get_owner") else None
        row["owner"] = owner.get_name() if owner else None
        if isinstance(obj, unreal.LightComponent):
            row["light"] = light_row(obj)
    return row


bound = {}  # binding id -> bound objects, so child bindings can use the parent as context
bindings = []
for binding in seq.get_bindings():
    parent = binding.get_parent()
    parent_id = parent.get_id().to_string() if parent.is_valid() else None
    context = world
    if parent_id and bound.get(parent_id):
        context = bound[parent_id][0]
    objects = list(seq.locate_bound_objects(binding, context))
    if not objects and context is not world:
        objects = list(seq.locate_bound_objects(binding, world))
    binding_id = binding.get_id().to_string()
    bound[binding_id] = objects
    bindings.append({
        "id": binding_id,
        "parent": parent_id,
        "name": binding.get_name(),
        "displayName": str(binding.get_display_name()),
        "objects": [object_row(o) for o in objects],
        "tracks": [track_row(t) for t in binding.get_tracks()],
    })

result = {
    "sequence": sequence_path,
    "level": level_path,
    "displayRate": [display_rate.numerator, display_rate.denominator],
    "tickResolution": [tick_resolution.numerator, tick_resolution.denominator],
    "playback": [start, end],
    "tracks": [track_row(t) for t in seq.get_tracks()],
    "bindings": bindings,
}

os.makedirs(os.path.dirname(output), exist_ok=True)
with open(output, "w", encoding="utf-8") as f:
    json.dump(result, f, ensure_ascii=False, indent=1)
unreal.log("UnrealSequenceDump done %s bindings=%d -> %s" % (sequence_path, len(bindings), output))

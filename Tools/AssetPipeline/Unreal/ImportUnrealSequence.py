# Builds an engine sequence file (.sequence.json) from an Unreal sequence dump
# made by DumpUnrealSequence.py. Reads only the dump and writes only the output.
#
#   python Tools/AssetPipeline/Unreal/ImportUnrealSequence.py <dump.json> [output.sequence.json]
#
# Default output: Game/Content/BabyDoll/Cinematic/<sequence name>.sequence.json
# Settings: <dump name>.import.json next to the dump, when it exists (see Settings below).
#
# Rules:
# - Times are seconds from the playback start (display frame / display rate).
# - Engine (x, y, z) = Unreal (Y, Z, X), cm. Rotations use the quaternions the
#   dump took from Unreal, with only the axes swapped.
# - A mesh actor whose mesh Unreal imported from a glTF file (skeletalMeshSource
#   or staticMeshSource ends in .gltf) also turns +90 degrees about engine Y
#   before each key. Unreal's glTF import maps glTF (X, Y, Z) to Unreal (X, Z, Y),
#   so the model front (glTF +Z) is Unreal +Y, which is engine +X; the engine
#   loads the same file with its front on +Z.
# - Each top-level binding is one slot named by its display name. Display names
#   several top-level bindings share get " [<Unreal object name>]" on every one of
#   them (the binding id's first 8 characters when it has no object), since Unreal
#   tells bindings apart by id, not by name. Settings name such slots the same way.
#   A component
#   binding (light, camera) adds its tracks to its parent's slot and names the
#   engine component type in its float tracks.
# - Transform and cubic float tracks become Linear keys from the values Unreal
#   evaluated at every display frame. Float tracks whose keys are all constant
#   keep their keys as Step. Runs of equal keys are shortened to their ends.
# - Light intensity is Unreal value / pi. Focal length becomes the vertical FOV
#   of the camera sensor.
# - A track's section must cover the playback range. A camera's focal length
#   section only has to cover the camera cuts that use the camera: outside them the
#   camera is not on screen, so the values written there (the channel's own values)
#   change nothing.
# - Animation sections keep offsets in seconds, play rate times the clip rate
#   scale, whether Unreal loops the clip range, and "reverse": true when Unreal
#   plays it backward (only then). A first loop offset stops the conversion. The clip is written as the
#   engine path "<file>|<clip name>": the file is the clip's own source file
#   when it sits under Game/Content (it may differ from the slot's model; the
#   engine binds clips by node name), and the clip name is the Unreal asset name
#   without the source file name Unreal's importer puts in front of it. It must
#   be one clip of that file. A clip whose file is not found keeps only its name
#   and is reported as a warning; the engine skips that section.
# - A SkeletalMeshActor slot whose engine model is found spawns that model.
#   Slots without a spawn path stay bound slots that the level connects.
# - A visibility track becomes "visible" keys [[time, true or false], ...] (true
#   is shown). The value Unreal has at the playback start is the first key at 0;
#   keys that repeat the value before them are dropped. The engine hides only the
#   drawing and gives the hidden state back when the sequence stops, as Unreal's
#   level sequence default (RestoreState) does. Only top-level bindings may have it.
# - Section easing is not converted and is reported when it is not zero. Any
#   other track kind stops the conversion.
#
# Settings (all optional; a wrong entry stops the conversion):
#   "spawn":         {slot: repo path}. Spawn path for the slot; wins over the
#                    model found for a SkeletalMeshActor. A missing file is a warning.
#   "removeSlots":   name patterns (fnmatch, * allowed) of slots not to write.
#                    Each pattern must match a slot.
#   "relativeSlots": [{"slot", "source", "use", "reference"}]. Adds the slot with
#                    Relative transform keys made from the source slot's keys:
#                    "use" "position" keeps position - reference position,
#                    "rotation" keeps rotation * inverse(reference rotation);
#                    "reference" is the "first" or "last" key. Made before
#                    removeSlots, so the source may be a removed slot.
#   "makePrefabs":   slot names whose spawn file this tool writes from the dumped
#                    Unreal object (CineCameraActor, PointLight, SpotLight). The file
#                    is overwritten on every run, so change the values in Unreal.
#                    Light rules, checked against lights the map shares with Unreal:
#                    color = sRGB bytes / 255, intensity = value / pi (UNITLESS only),
#                    rangeCm = attenuation radius, outer cone angle as is.
#   "clips":         {Unreal clip asset name: engine clip path "<file>|<clip>"}. Used
#                    instead of the clip's source file, for clips whose source is not
#                    under Game/Content. The file must have the clip once, and every
#                    entry must be used by a section.
#   "ignoreScaleSlots": slot names whose scale keys are written as 1. For a slot whose
#                    spawn prefab (an Art prefab) already has the engine size of the
#                    character, so the Unreal actor scale must not be applied on top.
#                    Each slot must exist and have a transform track.
import collections
import fnmatch
import json
import math
import os
import re
import sys
import uuid

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUTPUT_FOLDER = "Game/Content/BabyDoll/Cinematic"
# Prefab object IDs are uuid5(this, sequence path/slot), so a new run keeps them.
PREFAB_ID_NAMESPACE = uuid.UUID("3f5c2a91-8d47-4b6e-a0c3-71e9d5b2f604")

# Unreal component class -> engine component type name.
COMPONENT_TYPES = {
    "SpotLightComponent": "SpotLightComponent",
    "PointLightComponent": "PointLightComponent",
    "CineCameraComponent": "CameraComponent",
}


class ConvertError(Exception):
    pass


def ue_pos(v):
    return [v[1], v[2], v[0]]


def ue_quat(q):
    return [q[1], q[2], q[0], q[3]]


def rounded(values, digits):
    return [round(v, digits) + 0.0 for v in values]


def parse_easing(text):
    """Ease durations in ticks. The dump keeps the easing struct as exported text."""
    fields = dict(re.findall(r"(\w+)=([^,()]+)", text))
    ease_in = int(fields["ManualEaseInDuration"] if fields["bManualEaseIn"] == "True" else fields["AutoEaseInDuration"])
    ease_out = int(fields["ManualEaseOutDuration"] if fields["bManualEaseOut"] == "True" else fields["AutoEaseOutDuration"])
    return ease_in, ease_out


def engine_model(source):
    """Repo path of the engine model Unreal imported, from its source file, or None.
    The part from "Game/Content/" on is taken, so the repo may sit anywhere on the Unreal machine."""
    if not source:
        return None
    path = source.replace("\\", "/")
    at = path.find("Game/Content/")
    if at < 0:
        return None
    relative = path[at:]
    return relative if os.path.isfile(os.path.join(ROOT, relative)) else None


def model_clip_names(relative):
    """Animation names of a glTF file, in file order (a name may repeat)."""
    with open(os.path.join(ROOT, relative), encoding="utf-8") as f:
        return [a.get("name", "") for a in json.load(f).get("animations", [])]


def sub_asset_name(name):
    """The engine's sub-asset name of a uniquely named item (Paths::EscapeSubAssetName)."""
    return name.replace("%", "%25").replace("|", "%7C").replace("#", "%23")


def vertical_fov(focal_length, sensor_height):
    """Vertical FOV in degrees of a filmback of this height (mm) at this focal length (mm)."""
    return math.degrees(2.0 * math.atan(sensor_height / (2.0 * focal_length)))


def light_fields(light, where):
    """Engine light component fields from a dump "light" row."""
    if light["useTemperature"]:
        raise ConvertError("%s: light temperature is not converted" % where)
    if light.get("intensityUnits") != "UNITLESS":
        raise ConvertError("%s: intensity units %s are not converted" % (where, light.get("intensityUnits")))
    fields = {
        "color": rounded([c / 255.0 for c in light["color"]], 4),
        "intensity": round(light["intensity"] / math.pi, 4),
        "enabled": True,
        "castShadow": light["castShadows"],
        "rangeCm": light["attenuationRadius"],
    }
    if "outerConeAngle" in light:
        fields["outerConeAngleDegrees"] = round(light["outerConeAngle"], 4)
    return fields


def prefab_file(object_id, name, components):
    """Prefab file content with one object at the origin."""
    transform = {"type": "TransformComponent", "fields": {"position": [0.0, 0.0, 0.0], "rotationQuaternion": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}}
    return {"rootObject": object_id, "objects": [{"id": object_id, "name": name, "components": [transform] + components}]}


def quat_mul(a, b):
    """Hamilton product of [x, y, z, w] quaternions: b first, then a.
    The engine applies a Relative key after its base in the same order (Matrix4x4 rows are the transposed rotation)."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz]


def quat_inverse(q):
    return [-q[0], -q[1], -q[2], q[3]]


# +90 degrees about engine Y: turns the engine model front (+Z) to +X, where the
# same glTF model faces after Unreal's glTF import (see Rules).
GLTF_MESH_TURN = [0.0, math.sqrt(0.5), 0.0, math.sqrt(0.5)]


def gltf_mesh_turn(binding):
    """GLTF_MESH_TURN when the binding's mesh came from a glTF file, otherwise None."""
    for item in binding.get("objects", []):
        source = item.get("skeletalMeshSource") or item.get("staticMeshSource") or ""
        if source.lower().endswith(".gltf"):
            return GLTF_MESH_TURN
    return None


def load_settings(dump_path):
    """<dump name>.import.json next to the dump, or empty settings when there is none."""
    path = os.path.splitext(dump_path)[0] + ".import.json"
    if not os.path.isfile(path):
        return {}, None
    with open(path, encoding="utf-8") as f:
        settings = json.load(f)
    unknown = set(settings) - {"spawn", "removeSlots", "relativeSlots", "makePrefabs", "clips", "ignoreScaleSlots"}
    if unknown:
        raise ConvertError("%s: unknown settings %s" % (path, ", ".join(sorted(unknown))))
    return settings, path


def drop_repeated_keys(times, rows):
    """Removes keys equal to both neighbours. Linear and Step give the same values without them."""
    keep = [i for i in range(len(rows)) if i == 0 or i == len(rows) - 1 or not (rows[i - 1] == rows[i] == rows[i + 1])]
    return [times[i] for i in keep], [rows[i] for i in keep]


def slot_names(bindings):
    """Top-level binding id -> slot name: the display name, with " [<object name>]" when
    other top-level bindings share it (see Rules)."""
    top = [b for b in bindings if not b["parent"]]
    counts = collections.Counter(b["displayName"] for b in top)
    names = {}
    for binding in top:
        name = binding["displayName"]
        if counts[name] > 1:
            name = "%s [%s]" % (name, binding["objects"][0]["name"] if binding["objects"] else binding["id"][:8])
        names[binding["id"]] = name
    repeated = [n for n, c in collections.Counter(names.values()).items() if c > 1]
    if repeated:
        raise ConvertError("slot names still repeat: %s" % ", ".join(sorted(repeated)))
    return names


class Converter:
    def __init__(self, dump, settings):
        self.dump = dump
        self.settings = settings
        self.rate = dump["displayRate"][0] / dump["displayRate"][1]
        self.ticks = dump["tickResolution"][0] / dump["tickResolution"][1]
        self.start, self.end = dump["playback"]
        self.by_id = {b["id"]: b for b in dump["bindings"]}
        self.slot_names = slot_names(dump["bindings"])  # top-level binding id -> slot name
        # Camera binding id -> (start, end) frames of the cuts that use it, within the playback range.
        self.cut_ranges = {}
        for track in dump["tracks"]:
            for section in track["sections"]:
                if section.get("camera"):
                    self.cut_ranges.setdefault(section["camera"], []).append((max(section["start"], self.start), min(section["end"], self.end)))
        self.slots = {}  # slot name -> output binding, in first-use order
        self.notes = []
        self.warnings = []
        self.file_clips = {}  # repo path of a clip file -> its animation names
        self.used_clips = set()  # "clips" settings entries a section used
        self.missing_source = False
        self.prefabs = []  # (repo path, prefab) written next to the sequence file

    def time(self, frame):
        return round((frame - self.start) / self.rate, 5) + 0.0

    def slot_of(self, binding):
        top = binding
        while top["parent"]:
            top = self.by_id[top["parent"]]
        name = self.slot_names[top["id"]]
        return self.slots.setdefault(name, {"slot": name})

    def single_section(self, binding, track, needed=None):
        """The track's only section. needed: (start, end) frame ranges it must cover; None is the playback range."""
        sections = track["sections"]
        if len(sections) != 1:
            raise ConvertError("%s: %s must have one section, has %d" % (binding["displayName"], track["class"], len(sections)))
        section = sections[0]
        for start, end in needed or [(self.start, self.end)]:
            if (section["start"] is not None and section["start"] > start) or (section["end"] is not None and section["end"] < end):
                raise ConvertError("%s: %s section must cover frames %s-%s" % (binding["displayName"], track["class"], start, end))
        return section

    def check_easing(self, where, section):
        ease_in, ease_out = parse_easing(section["easing"])
        if ease_in or ease_out:
            self.notes.append("easing not converted: %s (in %d, out %d ticks)" % (where, ease_in, ease_out))

    # ------------------------------------------------------------ tracks
    def transform(self, binding, track):
        section = self.single_section(binding, track)
        self.check_easing(binding["displayName"] + " transform", section)
        baked = {c["name"]: c["baked"] for c in section["channels"]}
        rotations = section["bakedRotation"]
        count = len(rotations)

        times, rows = [], []
        previous = None
        turn = gltf_mesh_turn(binding)
        for i in range(count):
            rotation = ue_quat(rotations[i])
            if turn:
                rotation = quat_mul(rotation, turn)
            # Keep each key on the same side as the one before, so blending goes the short way.
            if previous is not None and sum(a * b for a, b in zip(previous, rotation)) < 0.0:
                rotation = [-c for c in rotation]
            previous = rotation
            position = ue_pos([baked["Location.X"][i], baked["Location.Y"][i], baked["Location.Z"][i]])
            scale = ue_pos([baked["Scale.X"][i], baked["Scale.Y"][i], baked["Scale.Z"][i]])
            times.append(self.time(self.start + i))
            rows.append((tuple(rounded(position, 3)), tuple(rounded(rotation, 6)), tuple(rounded(scale, 4))))
        times, rows = drop_repeated_keys(times, rows)

        slot = self.slot_of(binding)
        if "transform" in slot:
            raise ConvertError("%s: more than one transform track" % slot["slot"])
        slot["transform"] = {
            "interpolation": "Linear",
            "times": times,
            "positions": [list(r[0]) for r in rows],
            "rotations": [list(r[1]) for r in rows],
            "scales": [list(r[2]) for r in rows],
        }

    def float_track(self, binding, track):
        objects = binding["objects"]
        if not objects or objects[0]["class"] not in COMPONENT_TYPES:
            raise ConvertError("%s: float track on an unsupported object" % binding["displayName"])
        component = COMPONENT_TYPES[objects[0]["class"]]
        prop = track["property"]
        if prop == "Intensity":
            field, convert, digits = "intensity", (lambda v: v / math.pi), 4
        elif prop == "CurrentFocalLength":
            parent = self.by_id[binding["parent"]]
            sensor_height = parent["objects"][0]["sensor"][1]
            field, convert, digits = "verticalFovDegrees", (lambda v: vertical_fov(v, sensor_height)), 4
        else:
            raise ConvertError("%s: float property %s is not supported" % (binding["displayName"], prop))

        # A camera's focal length only shows during its cuts; a camera no cut uses needs the playback range.
        needed = self.cut_ranges.get(binding["parent"]) if prop == "CurrentFocalLength" else None
        section = self.single_section(binding, track, needed)
        self.check_easing("%s %s" % (binding["displayName"], prop), section)
        channel = section["channels"][0]
        keys = channel["keys"]
        if not keys:
            interpolation, times, values = "Step", [0.0], [convert(channel["default"])]
        elif all(k["interp"] == "RCIM_CONSTANT" for k in keys):
            interpolation, times, values = "Step", [self.time(k["frame"]) for k in keys], [convert(k["value"]) for k in keys]
        else:
            interpolation = "Linear"
            times = [self.time(self.start + i) for i in range(len(channel["baked"]))]
            values = [convert(v) for v in channel["baked"]]
        times, values = drop_repeated_keys(times, [round(v, digits) + 0.0 for v in values])
        if interpolation == "Step":
            # A Step key equal to the key before changes nothing.
            keep = [i for i in range(len(values)) if i == 0 or values[i] != values[i - 1]]
            times, values = [times[i] for i in keep], [values[i] for i in keep]

        slot = self.slot_of(binding)
        floats = slot.setdefault("floats", [])
        if any(f["component"] == component and f["field"] == field for f in floats):
            raise ConvertError("%s: %s.%s is animated twice" % (slot["slot"], component, field))
        floats.append({"component": component, "field": field, "interpolation": interpolation, "keys": [[t, v] for t, v in zip(times, values)]})

    def clip_path(self, binding, section):
        """Engine clip path "<file>|<clip name>" of an Unreal animation section. Unreal's importer puts the
        source file name in front of the clip name (InterchangeGenericAnimationPipeline.cpp), so that prefix
        is taken off. The file is the clip's own source file under Game/Content; without one, only the name is kept."""
        asset = section["animation"].split(".")[-1]
        if "animationSource" not in section:
            self.missing_source = True
        source = section.get("animationSource")
        prefix = os.path.splitext(os.path.basename(source.replace("\\", "/")))[0] if source else ""
        stripped = asset[len(prefix):] if prefix and asset.startswith(prefix) and len(asset) > len(prefix) else asset
        mapped = self.settings.get("clips", {}).get(asset)
        if mapped is not None:
            self.used_clips.add(asset)
            return self.mapped_clip_path(asset, mapped)
        clip_file = engine_model(source)
        if clip_file is None:
            self.warnings.append("clip file not found for %s: %s (source %s); the engine skips this section" % (binding["displayName"], stripped, source))
            return stripped
        if clip_file not in self.file_clips:
            self.file_clips[clip_file] = model_clip_names(clip_file)
        names = self.file_clips[clip_file]
        # The full asset name is accepted too, for a clip imported without the prefix whose name starts with the file name.
        for name in (stripped, asset):
            if names.count(name) > 1:
                raise ConvertError("%s: clip %s is not unique in %s" % (binding["displayName"], name, clip_file))
            if name in names:
                return clip_file + "|" + sub_asset_name(name)
        self.warnings.append("clip not in %s: %s: %s (from %s)" % (clip_file, binding["displayName"], stripped, asset))
        return stripped

    def mapped_clip_path(self, asset, path):
        """A "clips" settings path, checked: the file exists and has the clip once."""
        clip_file, _, name = path.partition("|") if isinstance(path, str) else ("", "", "")
        if not clip_file or not name:
            raise ConvertError("clips: %s: path must be \"<file>|<clip>\"" % asset)
        if not os.path.isfile(os.path.join(ROOT, clip_file)):
            raise ConvertError("clips: %s: file not found: %s" % (asset, clip_file))
        if clip_file not in self.file_clips:
            self.file_clips[clip_file] = model_clip_names(clip_file)
        if [sub_asset_name(n) for n in self.file_clips[clip_file]].count(name) != 1:
            raise ConvertError("clips: %s: %s is not one clip of %s" % (asset, name, clip_file))
        return path

    def animation(self, binding, track):
        sections = []
        for section in sorted(track["sections"], key=lambda s: s["start"]):
            where = "%s animation %s-%s" % (binding["displayName"], section["start"], section["end"])
            self.check_easing(where, section)
            match = re.fullmatch(r"EMovieSceneTimeWarpType::FixedPlayRate\(PlayRate=([-+0-9.eE]+)\)", section["playRate"])
            if not match:
                raise ConvertError("%s: only a fixed play rate is supported (%s)" % (where, section["playRate"]))
            if section["firstLoopStartOffset"] != 0:
                raise ConvertError("%s: first loop offset is not supported" % where)
            length = section["animationLength"]
            start_offset = section["startOffset"] / self.ticks
            end_offset = section["endOffset"] / self.ticks
            if not length - start_offset - end_offset > 0.0:
                raise ConvertError("%s: offsets leave nothing of the clip" % where)

            # Unreal's rule (MovieSceneSkeletalAnimationSection.cpp, MakeTransform), in ticks:
            # the clip range loops when the section plus all offsets is longer than the clip.
            clip_ticks = length * self.ticks
            length_in_ticks = math.floor(clip_ticks) + int(clip_ticks - math.floor(clip_ticks) + 0.5) + 1
            section_ticks = round((section["end"] - section["start"]) * self.ticks / self.rate)
            looping = section_ticks + section["firstLoopStartOffset"] + section["startOffset"] + section["endOffset"] > length_in_ticks

            entry = {
                "start": self.time(section["start"]),
                "end": self.time(section["end"]),
                "clip": self.clip_path(binding, section),
                "clipStartOffset": round(start_offset, 5) + 0.0,
                "clipEndOffset": round(end_offset, 5) + 0.0,
                "playRate": round(float(match.group(1)) * section["rateScale"], 6),
                "looping": looping,
            }
            if section["reverse"]:
                entry["reverse"] = True
            sections.append(entry)
        slot = self.slot_of(binding)
        if "animation" in slot:
            raise ConvertError("%s: more than one animation track" % slot["slot"])
        slot["animation"] = sections

    def visibility(self, binding, track):
        if binding["parent"]:
            raise ConvertError("%s: visibility track on a component binding is not supported" % binding["displayName"])
        section = self.single_section(binding, track)
        channels = section["channels"]
        if len(channels) != 1:
            raise ConvertError("%s: visibility section must have one channel, has %d" % (binding["displayName"], len(channels)))
        channel = channels[0]
        keys = sorted(((k["frame"], bool(k["value"])) for k in channel["keys"]), key=lambda k: k[0])
        # Before its first key a channel holds the first key's value; without keys, its default.
        value = keys[0][1] if keys else bool(channel["default"])
        for frame, key_value in keys:
            if frame <= self.start:
                value = key_value
        result = [[0.0, value]]
        for frame, key_value in keys:
            if self.start < frame <= self.end and key_value != result[-1][1]:
                result.append([self.time(frame), key_value])

        slot = self.slot_of(binding)
        if "visible" in slot:
            raise ConvertError("%s: more than one visibility track" % slot["slot"])
        slot["visible"] = result

    # ------------------------------------------------------------ whole file
    def convert(self):
        for binding in self.dump["bindings"]:
            for track in binding["tracks"]:
                kind = track["class"]
                if kind == "MovieScene3DTransformTrack":
                    self.transform(binding, track)
                elif kind == "MovieSceneFloatTrack":
                    self.float_track(binding, track)
                elif kind == "MovieSceneSkeletalAnimationTrack":
                    self.animation(binding, track)
                elif kind == "MovieSceneVisibilityTrack":
                    self.visibility(binding, track)
                else:
                    raise ConvertError("%s: track %s is not supported" % (binding["displayName"], kind))

        cuts = []
        for track in self.dump["tracks"]:
            if track["class"] != "MovieSceneCameraCutTrack":
                raise ConvertError("root track %s is not supported" % track["class"])
            for section in sorted(track["sections"], key=lambda s: s["start"]):
                camera = self.by_id.get(section["camera"])
                if camera is None:
                    raise ConvertError("camera cut %s-%s: camera binding not found" % (section["start"], section["end"]))
                cut_start = max(section["start"], self.start)
                cut_end = min(section["end"], self.end)
                cuts.append({"start": self.time(cut_start), "end": self.time(cut_end), "slot": self.slot_of(camera)["slot"]})

        for rule in self.settings.get("relativeSlots", []):
            self.relative_slot(rule)
        self.remove_slots()
        self.ignore_scale()
        self.spawn_paths()
        self.prefabs = self.make_prefabs()

        unused = set(self.settings.get("clips", {})) - self.used_clips
        if unused:
            raise ConvertError("clips: not used by any section: %s" % ", ".join(sorted(unused)))
        if self.missing_source:
            self.warnings.insert(0, "dump has no source file; run DumpUnrealSequence.py again")
        result = {"duration": self.time(self.end), "bindings": list(self.slots.values())}
        if cuts:
            result["cameraCuts"] = cuts
        check(result)
        return result


    # ------------------------------------------------------------ settings
    def relative_slot(self, rule):
        unknown = set(rule) - {"slot", "source", "use", "reference"}
        if unknown:
            raise ConvertError("relativeSlots: unknown keys %s" % ", ".join(sorted(unknown)))
        name, source, use, reference = rule.get("slot"), rule.get("source"), rule.get("use"), rule.get("reference")
        if not name or name in self.slots:
            raise ConvertError("relativeSlots: slot %r is empty or already exists" % name)
        if use not in ("position", "rotation") or reference not in ("first", "last"):
            raise ConvertError("relativeSlots %s: use must be position or rotation, reference first or last" % name)
        transform = self.slots.get(source, {}).get("transform")
        if transform is None:
            raise ConvertError("relativeSlots %s: source slot %r has no transform" % (name, source))

        at = 0 if reference == "first" else -1
        base_position = transform["positions"][at]
        base_inverse = quat_inverse(transform["rotations"][at])
        rows = []
        previous = None
        for position, rotation in zip(transform["positions"], transform["rotations"]):
            if use == "position":
                moved = [p - b for p, b in zip(position, base_position)]
                turned = [0.0, 0.0, 0.0, 1.0]
            else:
                moved = [0.0, 0.0, 0.0]
                turned = quat_mul(rotation, base_inverse)
                # Keep each key on the same side as the one before, so blending goes the short way.
                if previous is not None and sum(a * b for a, b in zip(previous, turned)) < 0.0:
                    turned = [-c for c in turned]
                previous = turned
            rows.append((tuple(rounded(moved, 3)), tuple(rounded(turned, 6)), (1.0, 1.0, 1.0)))
        times, rows = drop_repeated_keys(transform["times"], rows)
        self.slots[name] = {"slot": name, "transform": {
            "blend": "Relative",
            "interpolation": transform["interpolation"],
            "times": times,
            "positions": [list(r[0]) for r in rows],
            "rotations": [list(r[1]) for r in rows],
            "scales": [list(r[2]) for r in rows],
        }}

    def remove_slots(self):
        relative = {rule["slot"] for rule in self.settings.get("relativeSlots", [])}
        for pattern in self.settings.get("removeSlots", []):
            names = [n for n in self.slots if n not in relative and fnmatch.fnmatchcase(n, pattern)]
            if not names:
                raise ConvertError("removeSlots: %r matches no slot" % pattern)
            for name in names:
                del self.slots[name]

    def ignore_scale(self):
        for name in self.settings.get("ignoreScaleSlots", []):
            transform = self.slots.get(name, {}).get("transform")
            if transform is None:
                raise ConvertError("ignoreScaleSlots: slot %r not found or has no transform" % name)
            transform["scales"] = [[1.0, 1.0, 1.0] for _ in transform["scales"]]

    def spawn_paths(self):
        paths = dict(self.settings.get("spawn", {}))
        for name in paths:
            if name not in self.slots:
                raise ConvertError("spawn: slot %r not found" % name)
        for binding in self.dump["bindings"]:
            if binding["parent"]:
                continue
            name = self.slot_names[binding["id"]]
            if name not in self.slots or name in paths:
                continue
            source = next((o.get("skeletalMeshSource") for o in binding["objects"] if o.get("skeletalMeshSource")), None)
            if source is None:
                continue
            model = engine_model(source)
            if model is None:
                self.warnings.append("no spawn path for %s (engine model not found); it stays a bound slot" % name)
                continue
            paths[name] = model
        for name, path in paths.items():
            if not isinstance(path, str) or not path:
                raise ConvertError("spawn: path of %r must be a non-empty string" % name)
            if name not in self.settings.get("makePrefabs", []) and not os.path.isfile(os.path.join(ROOT, path)):
                self.warnings.append("spawn file not found yet for %s: %s" % (name, path))
            # Put spawn right after the slot name so the file reads from what the slot is.
            slot = self.slots[name]
            self.slots[name] = {"slot": name, "spawn": path, **{k: v for k, v in slot.items() if k != "slot"}}


    def make_prefabs(self):
        """(repo path, prefab) for every makePrefabs slot, from its dumped Unreal object."""
        prefabs = []
        spawn = self.settings.get("spawn", {})
        for name in self.settings.get("makePrefabs", []):
            if name not in spawn:
                raise ConvertError("makePrefabs: %r has no spawn path" % name)
            binding = next((b for b in self.dump["bindings"] if not b["parent"] and self.slot_names[b["id"]] == name), None)
            if binding is None or not binding["objects"]:
                raise ConvertError("makePrefabs: no Unreal object for %r" % name)
            obj = binding["objects"][0]
            if obj["class"] == "CineCameraActor":
                components = [{"type": "CameraComponent", "fields": {"verticalFovDegrees": round(vertical_fov(obj["focalLength"], obj["sensor"][1]), 4)}}]
            elif obj["class"] in ("PointLight", "SpotLight"):
                components = [{"type": obj["class"] + "Component", "fields": light_fields(obj["light"], name)}]
            else:
                raise ConvertError("makePrefabs: %s is a %s, not a camera or a light" % (name, obj["class"]))
            object_id = str(uuid.uuid5(PREFAB_ID_NAMESPACE, self.dump["sequence"] + "/" + name))
            prefabs.append((spawn[name], prefab_file(object_id, name, components)))
        return prefabs


def check(result):
    """The rules ReadSequenceFile checks, so a broken file is caught here first."""
    if not result["duration"] > 0.0:
        raise ConvertError("duration must be greater than 0")
    for binding in result["bindings"]:
        name = binding["slot"]
        curves = []
        if "transform" in binding:
            curves.append(binding["transform"]["times"])
        curves += [[k[0] for k in f["keys"]] for f in binding.get("floats", [])]
        if "visible" in binding:
            curves.append([k[0] for k in binding["visible"]])
        for times in curves:
            if any(not b > a for a, b in zip(times, times[1:])):
                raise ConvertError("%s: key times must increase strictly" % name)
        sections = binding.get("animation", [])
        if any(b["start"] < a["end"] for a, b in zip(sections, sections[1:])):
            raise ConvertError("%s: animation sections overlap" % name)
    names = [b["slot"] for b in result["bindings"]]
    if len(set(names)) != len(names):
        raise ConvertError("slot names must be unique")
    cuts = result.get("cameraCuts", [])
    if any(c["slot"] not in names for c in cuts):
        raise ConvertError("a camera cut uses a removed slot")
    if any(b["start"] < a["end"] for a, b in zip(cuts, cuts[1:])):
        raise ConvertError("camera cuts overlap")


def to_text(result):
    """Tab-indented JSON with each list of numbers on one line."""
    text = json.dumps(result, ensure_ascii=False, indent="\t")
    return re.sub(r"\[\s+([-+0-9.eE,\s]+?)\s+\]", lambda m: "[" + ", ".join(p.strip() for p in m.group(1).split(",")) + "]", text) + "\n"


def main():
    if len(sys.argv) < 2:
        print("usage: ImportUnrealSequence.py <dump.json> [output.sequence.json]")
        return 1
    dump_path = sys.argv[1]
    with open(dump_path, encoding="utf-8") as f:
        dump = json.load(f)
    name = dump["sequence"].split("/")[-1]
    output = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, OUTPUT_FOLDER.replace("/", os.sep), name + ".sequence.json")

    try:
        settings, settings_path = load_settings(dump_path)
        converter = Converter(dump, settings)
        result = converter.convert()
    except ConvertError as error:
        print("ImportUnrealSequence failed: %s" % error)
        return 1

    os.makedirs(os.path.dirname(output), exist_ok=True)
    with open(output, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(to_text(result))
    for path, prefab in converter.prefabs:
        full = os.path.join(ROOT, path.replace("/", os.sep))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8", newline="\r\n") as f:
            f.write(to_text(prefab))

    keys = sum(len(b["transform"]["times"]) if "transform" in b else 0 for b in result["bindings"])
    floats = sum(len(b.get("floats", [])) for b in result["bindings"])
    sections = sum(len(b.get("animation", [])) for b in result["bindings"])
    print("ImportUnrealSequence %s -> %s" % (name, output))
    if settings_path:
        print("  settings " + settings_path)
    for path, _ in converter.prefabs:
        print("  prefab " + path)
    print("  duration %.4f s, slots %d, transform keys %d, float tracks %d, animation sections %d, camera cuts %d"
          % (result["duration"], len(result["bindings"]), keys, floats, sections, len(result.get("cameraCuts", []))))
    for note in converter.notes:
        print("  note: " + note)
    for warning in converter.warnings:
        print("  warning: " + warning)
    return 0


if __name__ == "__main__":
    sys.exit(main())

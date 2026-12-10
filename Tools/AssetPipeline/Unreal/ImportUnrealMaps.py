# Builds the two floor maps of the engine from the Unreal levels:
#
#   Game/Content/Maps/L_1F_Exhibition.level.json  <- Unreal L_1F_Exhibition
#   Game/Content/Maps/L_B1F_Factory.level.json    <- Unreal L_B1F_Factory
#
# Inputs: the Unreal dumps in Data/ (made by DumpUnrealLevel.py) and the
# current single map Game/Content/Maps/Map_Prototype.level.json, which holds
# the engine gameplay content of both floors. Map_Prototype is only read.
#
# Rules (Docs/UnrealMapSpec.md):
# - Engine (x, y, z) = Unreal (Y, Z, X). Each map keeps its Unreal origin.
# - Walls, floors, ceilings, partitions and furniture are rebuilt from the
#   Unreal static meshes as Kit/Wall, Kit/Floor, Kit/Block and ceiling pieces.
# - Engine gameplay objects (doors, hiding tables, triggers, items, puzzles,
#   markers, lights, patrol routes) keep their prefab and settings. Each is
#   moved into the same-named Unreal room at the same relative spot, then
#   snapped onto the Unreal actor of the same name when there is one.
#
#   python Tools/AssetPipeline/Unreal/ImportUnrealMaps.py
import copy
import json
import math
import os
import re
import uuid

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DATA = os.path.join(os.path.dirname(__file__), "Data")
SOURCE_MAP = "Game/Content/Maps/Map_Prototype.level.json"
PREFABS = "Game/Content/Prefabs/"
BOX = "Game/Content/BabyDoll/Geometry/Box.gltf|#0"
MATERIAL = {
    "wall": "Game/Content/BabyDoll/LevelDesign/GrayboxWall.material.json",
    "floor": "Game/Content/BabyDoll/LevelDesign/GrayboxFloor.material.json",
    "prop": "Game/Content/BabyDoll/LevelDesign/GrayboxProp.material.json",
    "door": "Game/Content/BabyDoll/LevelDesign/GrayboxDoor.material.json",
}
NAMESPACE = uuid.UUID("6a0b1f7e-3c55-4c1e-9a4f-2f1d4e0b7c11")


def path(p):
    return os.path.join(ROOT, p.replace("/", os.sep))


def load(p):
    with open(path(p) if not os.path.isabs(p) else p, encoding="utf-8") as f:
        return json.load(f)


def stable_id(*parts):
    return str(uuid.uuid5(NAMESPACE, "/".join(str(p) for p in parts)))


# ---------------------------------------------------------------- math
def qmul(a, b):  # Hamilton product a*b: rotate by b, then by a
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz]


def qrot(q, v):
    x, y, z, w = q
    p = qmul(qmul(q, [v[0], v[1], v[2], 0.0]), [-x, -y, -z, w])
    return p[:3]


def qnorm(q):
    n = math.sqrt(sum(c * c for c in q)) or 1.0
    q = [c / n for c in q]
    return q if q[3] >= 0 else [-c for c in q]


def yaw(deg):
    r = math.radians(deg) * 0.5
    return [0.0, math.sin(r), 0.0, math.cos(r)]


def ue_pos(v):
    return [v[1], v[2], v[0]]


def ue_quat(q):
    return qnorm([q[1], q[2], q[0], q[3]])


def rounded(v, digits=3):
    return [round(c, digits) + 0.0 for c in v]


# Old Map_Prototype layout is a turned copy of the Unreal one: old (x, z) ~
# Unreal (X, -Y). New engine axes are (Unreal Y, Unreal X), so a turned object
# gets this extra yaw.
OLD_TO_NEW = yaw(-90.0)
# Engine door, passage, shutter and hiding prefabs face local X; Unreal actors
# face local X too, which is engine local Z after the axis change.
FACE_X = yaw(-90.0)


# ---------------------------------------------------------------- prefabs
class Prefab:
    cache = {}

    def __init__(self, name):
        self.path = PREFABS + name + ".prefab.json"
        data = load(self.path)
        self.root = data["rootObject"]
        self.objects = {o["id"]: o for o in data["objects"]}

    @classmethod
    def get(cls, name):
        if name not in cls.cache:
            cls.cache[name] = Prefab(name)
        return cls.cache[name]

    def find(self, component=None, name=None):
        for o in self.objects.values():
            if name and o["name"] != name:
                continue
            if component and not any(c["type"] == component for c in o.get("components", [])):
                continue
            return o
        raise KeyError((self.path, component, name))

    def field(self, obj, component, field):
        for c in obj.get("components", []):
            if c["type"] == component:
                return c["fields"].get(field)
        return None


def override(obj, component, field, value):
    return {"target": obj["id"], "targetName": obj["name"], "component": component, "field": field, "value": value}


def set_override(instance, target_id, target_name, component, field, value):
    for ov in instance.setdefault("overrides", []):
        if ov["target"] == target_id and ov["component"] == component and ov["field"] == field:
            ov["value"] = value
            return
    instance["overrides"].append({"target": target_id, "targetName": target_name, "component": component,
                                  "field": field, "value": value})


def get_override(instance, component, field, target=None):
    for ov in instance.get("overrides", []):
        if ov["component"] == component and ov["field"] == field and (target is None or ov["target"] == target):
            return ov["value"]
    return None


def instance(prefab, name, position, rotation, folder, overrides, ident):
    obj = {"id": ident, "name": name, "prefab": prefab.path,
           "transform": {"position": rounded(position), "rotation": rounded(rotation, 7), "scale": [1.0, 1.0, 1.0]},
           "overrides": overrides}
    if folder:
        obj["folder"] = folder
    return obj


def box_piece(kind, name, center, half, rotation, folder, ident, design, collision=True, sound_pass=False,
              material="prop"):
    """Kit/Wall or Kit/Block whose collision box is center/half (engine axes, local half)."""
    prefab = Prefab.get("Kit/" + kind)
    body = prefab.find("CollisionContentComponent")
    art = prefab.find("StaticMeshComponent")
    up = qrot(rotation, [0.0, half[1], 0.0])
    base = [center[i] - up[i] for i in range(3)]
    ov = [override(body, "TransformComponent", "position", [0.0, round(half[1], 3), 0.0]),
          override(body, "CollisionContentComponent", "halfExtents", rounded(half)),
          override(body, "CollisionContentComponent", "collision", collision),
          override(body, "CollisionContentComponent", "soundPassThrough", sound_pass),
          override(body, "CollisionContentComponent", "designID", design),
          override(body, "CollisionContentComponent", "identityOwner", ident),
          override(art, "TransformComponent", "scale", rounded([2 * h / 100.0 for h in half], 5)),
          override(art, "StaticMeshComponent", "mesh", {"path": BOX}),
          override(art, "StaticMeshComponent", "materials", [{"path": MATERIAL[material]}])]
    return instance(prefab, name, base, rotation, folder, ov, ident)


def floor_piece(name, top_center, half, folder, ident, design):
    prefab = Prefab.get("Kit/Floor")
    ground = prefab.find("GroundContentComponent")
    art = prefab.find("StaticMeshComponent")
    thickness = 20.0
    ov = [override(ground, "GroundContentComponent", "halfExtents", rounded([half[0], thickness * 0.5, half[2]])),
          override(ground, "GroundContentComponent", "designID", design),
          override(ground, "GroundContentComponent", "identityOwner", ident),
          override(art, "TransformComponent", "position", [0.0, -thickness * 0.5, 0.0]),
          override(art, "TransformComponent", "scale", rounded([2 * half[0] / 100.0, thickness / 100.0, 2 * half[2] / 100.0], 5)),
          override(art, "StaticMeshComponent", "mesh", {"path": BOX}),
          override(art, "StaticMeshComponent", "materials", [{"path": MATERIAL["floor"]}])]
    return instance(prefab, name, top_center, [0.0, 0.0, 0.0, 1.0], folder, ov, ident)


def ceiling_piece(name, center, half, folder, ident, design):
    prefab = Prefab.get("Level_B1F/Industrial Ceiling")
    body = prefab.find("PrototypePlacementComponent")
    art = prefab.find("StaticMeshComponent")
    offset = prefab.field(body, "TransformComponent", "position")[1]
    ov = [override(body, "PrototypePlacementComponent", "designID", design),
          override(body, "PrototypePlacementComponent", "identityOwner", ident),
          override(art, "TransformComponent", "scale", rounded([2 * h / 100.0 for h in half], 5)),
          override(art, "StaticMeshComponent", "mesh", {"path": BOX}),
          override(art, "StaticMeshComponent", "materials", [{"path": MATERIAL["wall"]}])]
    return instance(prefab, name, [center[0], center[1] - offset, center[2]], [0.0, 0.0, 0.0, 1.0], folder, ov, ident)


# ---------------------------------------------------------------- Unreal level
class Unreal:
    def __init__(self, level):
        self.level = level
        self.actors = load(os.path.join(DATA, level + ".json"))["actors"]
        self.by_name = {a["name"]: a for a in self.actors}

    @staticmethod
    def prop(actor, key):
        v = actor["properties"].get(key)
        if v is None:
            return None
        return v[1:-1] if v.startswith('"') and v.endswith('"') else v

    def names(self, actor):
        out = set()
        for key in ("DoorName", "ShutterName", "TriggerName", "ItemKey", "DisplayName", "Title", "LeverName",
                    "ConsoleName"):
            v = self.prop(actor, key)
            if v:
                out.add(v)
        for t in actor["tags"]:
            if t.startswith("HL="):
                out.add(t[3:].replace("셔터:", ""))
        return {norm(n) for n in out}

    def rooms(self):
        """Room name -> list of (min, max) Unreal boxes, from the floor slabs."""
        result = {}
        for a in self.actors:
            if a["class"] != "StaticMeshActor" or not a["label"].startswith("Floor_"):
                continue
            room = re.sub(r"^Floor_(?:[UL]_)?", "", a["label"])
            room = re.sub(r"_\d+$", "", room)
            room = re.sub(r"(\D)2$", r"\1", room)
            c, e = a["boundsCenter"], a["boundsExtent"]
            top = c[2] + e[2]
            result.setdefault(norm(room), []).append(([c[0] - e[0], c[1] - e[1], top], [c[0] + e[0], c[1] + e[1], top]))
        return result


def norm(text):
    return re.sub(r"\s+", "", text or "")


# ---------------------------------------------------------------- engine map
def position_of(o):
    if "transform" in o:
        return o["transform"]["position"]
    for c in o.get("components", []):
        if c["type"] == "TransformComponent":
            return c["fields"]["position"]
    return None


def rotation_of(o):
    if "transform" in o:
        return o["transform"]["rotation"]
    for c in o.get("components", []):
        if c["type"] == "TransformComponent":
            return c["fields"]["rotationQuaternion"]
    return [0.0, 0.0, 0.0, 1.0]


def set_transform(o, position, rotation=None):
    if "transform" in o:
        o["transform"]["position"] = rounded(position)
        if rotation is not None:
            o["transform"]["rotation"] = rounded(qnorm(rotation), 7)
        return
    for c in o.get("components", []):
        if c["type"] == "TransformComponent":
            c["fields"]["position"] = rounded(position)
            if rotation is not None:
                c["fields"]["rotationQuaternion"] = rounded(qnorm(rotation), 7)


def design_id(o):
    for ov in o.get("overrides", []):
        if ov["field"] == "designID":
            return ov["value"]
    return ""


def prefab_kind(o):
    p = o.get("prefab", "")
    return p.replace(PREFABS, "").replace(".prefab.json", "") if p else ""


GEOMETRY_KINDS = {"Kit/Wall", "Kit/Floor", "Kit/Block", "Level_1F/Museum Ceiling", "Level_B1F/Industrial Ceiling",
                  "Level_B1F/Industrial Perimeter Art", "Level_B1F/Belt Opening Wall"}
KEEP_GEOMETRY = {"L2:shredder", "ending.floor"}


# Engine name -> Unreal name when they differ.
ALIASES = {
    "판매점쪽문카드리더기(안쪽)": "판매점쪽문손잡이(안쪽)",
    "toilet.arrival": "화장실진입(심장복귀)",
    "마스터카드키(빨강)": "마스터카드키",
    "연결부(끊어진전선사이)": "연결부",
    "소리인형": "오리인형",
    "보안문제어판": "보안문제어판",
    "카드리더기": "카드리더기",
}
# Prefab kinds that face local X like the Unreal door/hide actors.
FACING_KINDS = {"Kit/Door", "Kit/Crawl Passage", "Kit/Shutter", "Level_1F/Curtain", "Level_1F/One-way Partition",
                "Kit/Hiding Spot", "Level_1F/Furniture Barricade"}
# Unreal script-only triggers sit on a parking spot; their place means nothing.
PARKED = [(5.0, 5.0), (-298.0, 5.0)]


class Floor:
    def __init__(self, key, unreal, old_levels, new_levels, height_scale, ending=None):
        self.key = key                  # "1F" / "B1F"
        self.ue = unreal
        self.old_levels = old_levels    # old engine floor heights (y) on this floor, high first
        self.new_levels = new_levels    # matching Unreal floor heights (Z)
        self.height_scale = height_scale
        self.ending = ending
        self.ue_rooms = unreal.rooms()
        self.used = {}

    def old_level(self, y):
        """Index of the old floor this height stands on (old_levels: high first)."""
        for i, level in enumerate(self.old_levels):
            if y >= level - 60:
                return i
        return len(self.old_levels) - 1


class Importer:
    def __init__(self):
        self.source = load(SOURCE_MAP)
        self.objects = self.source["objects"]
        self.by_id = {o["id"]: o for o in self.objects}
        self.child_ids = {c for o in self.objects for c in o.get("children", [])}
        self.roots = [o for o in self.objects if o["id"] not in self.child_ids]
        self.report = {}

    # -- which floor an old root belongs to
    @staticmethod
    def floor_of(o):
        if "prefab" not in o:
            return "both"
        p = position_of(o)
        if prefab_kind(o) == "Kit/Patrol Route":
            name = o["name"]
            return "B1F" if "B1" in name else "1F"
        return "1F" if p[1] > -100 else "B1F"

    def subtree(self, o):
        out = [o]
        for c in o.get("children", []):
            if c in self.by_id:
                out.extend(self.subtree(self.by_id[c]))
        return out

    # -- old engine room boxes (x/z, from Room Area instances)
    def old_rooms(self, floor_key):
        rooms = []
        area = Prefab.get("Level_B1F/Room Area")
        default_half = area.field(area.find("PrototypePlacementComponent"), "PrototypePlacementComponent", "halfExtents")
        for o in self.roots:
            if prefab_kind(o) != "Level_B1F/Room Area" or self.floor_of(o) != floor_key:
                continue
            half = get_override(o, "PrototypePlacementComponent", "halfExtents") or default_half
            p = position_of(o)
            rooms.append({"name": norm(o["name"]), "id": o["id"], "y": p[1],
                          "min": [p[0] - half[0], p[2] - half[2]], "max": [p[0] + half[0], p[2] + half[2]]})
        return rooms

    def build(self, floor):
        ue = floor.ue
        old_rooms = self.old_rooms(floor.key)
        # Pair every old room piece with Unreal floor slabs of the same name.
        fit = self.global_fit(old_rooms, floor)
        for room in old_rooms:
            pieces = floor.ue_rooms.get(ROOM_ALIASES.get(room["name"], room["name"]), [])
            if not pieces:
                room["ue"] = None
                continue
            same = [r for r in old_rooms if r["name"] == room["name"]]
            if len(same) > 1:
                c = fit(center2(room))
                pieces = [p for p in pieces if min(same, key=lambda r: dist2(fit(center2(r)), center3(p)))["id"] == room["id"]] or pieces
            mn = [min(p[0][i] for p in pieces) for i in range(3)]
            mx = [max(p[1][i] for p in pieces) for i in range(3)]
            room["ue"] = (mn, mx)

        def to_unreal(p):
            """Old engine position -> Unreal position (X, Y, Z)."""
            level = floor.old_level(p[1])
            inside = [r for r in old_rooms if r["ue"] and abs(r["y"] - floor.old_levels[level]) < 100]
            if not inside:
                inside = [r for r in old_rooms if r["ue"]]
            room = min(inside, key=lambda r: rect_distance(r, p[0], p[2]))
            (mn, mx), u = room["ue"], (p[0] - room["min"][0]) / max(1.0, room["max"][0] - room["min"][0])
            v = (p[2] - room["min"][1]) / max(1.0, room["max"][1] - room["min"][1])
            x = mn[0] + u * (mx[0] - mn[0])
            y = mx[1] - v * (mx[1] - mn[1])
            dy = p[1] - floor.old_levels[level]
            return [x, y, floor.new_levels[level] + dy], room

        out = []
        folders = []
        # Map-wide settings objects (session, rules, lighting rigs) go to both maps.
        for o in self.roots:
            if self.floor_of(o) != "both":
                continue
            out.extend(copy.deepcopy(self.subtree(o)))

        # Unreal geometry.
        geometry = self.geometry(floor)
        out.extend(geometry)

        named = [(a, ue.names(a)) for a in ue.actors if ue.names(a)]
        moved, snapped, dropped = 0, 0, 0
        for o in self.roots:
            if self.floor_of(o) != floor.key:
                continue
            kind = prefab_kind(o)
            did = design_id(o)
            if (kind in GEOMETRY_KINDS and did not in KEEP_GEOMETRY and not o["name"].startswith("통창")) or \
                    did in NOT_IN_UNREAL.get(floor.key, ()):
                dropped += 1
                continue
            tree = copy.deepcopy(self.subtree(o))
            root = tree[0]
            old = position_of(root)
            if floor.ending and floor.ending["test"](old):
                set_transform(root, floor.ending["move"](old), qmul(OLD_TO_NEW, rotation_of(root)))
                if kind == "Kit/Floor":
                    axis_align_floor(root)
                out.extend(tree)
                moved += 1
                continue
            if kind == "Level_B1F/Room Area" and any(r["id"] == o["id"] and r["ue"] for r in old_rooms):
                room = next(r for r in old_rooms if r["id"] == o["id"])
                mn, mx = room["ue"]
                ue_c = [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]]
                set_transform(root, ue_pos(ue_c), [0.0, 0.0, 0.0, 1.0])
                body = Prefab.get(kind).find("PrototypePlacementComponent")
                half_y = (get_override(root, "PrototypePlacementComponent", "halfExtents") or [0, 150, 0])[1]
                set_override(root, body["id"], body["name"], "PrototypePlacementComponent", "halfExtents",
                             rounded([(mx[1] - mn[1]) / 2, half_y, (mx[0] - mn[0]) / 2]))
                out.extend(tree)
                moved += 1
                continue
            if kind == "Kit/Patrol Route":
                # Points are the route root's children, placed in world space.
                set_transform(root, [0.0, 0.0, 0.0], [0.0, 0.0, 0.0, 1.0])
                for t in tree[1:]:
                    if t["id"] in o.get("children", []) and position_of(t) is not None:
                        q, _ = to_unreal(position_of(t))
                        set_transform(t, ue_pos(self.nearest_patrol(floor, q)))
                out.extend(tree)
                moved += 1
                continue
            ue_p, room = to_unreal(old)
            dy = old[1] - floor.old_levels[floor.old_level(old[1])]
            if kind in ("Level_B1F/Room Light", "Kit/Lamp", "Level_1F/Landmark Sign") and dy > 100:
                ue_p[2] = floor.new_levels[floor.old_level(old[1])] + dy * floor.height_scale
            new_rot = qmul(OLD_TO_NEW, rotation_of(root))
            target = self.snap_target(o, kind, did, ue_p, named, floor)
            if target is not None:
                snapped += 1
                new_pos, new_rot = self.snap(root, kind, target, floor)
            else:
                new_pos = ue_pos(ue_p)
            set_transform(root, new_pos, new_rot)
            out.extend(tree)
            moved += 1
        out.extend(self.extras(floor))
        self.report[floor.key] = {"geometry": len(geometry), "moved": moved, "snapped": snapped,
                                  "droppedOldGeometry": dropped, "unmatchedRooms": [r["name"] for r in old_rooms if not r["ue"]]}
        level = {"activeCamera": self.source.get("activeCamera"), "objects": out}
        names = sorted({o.get("folder") for o in out if o.get("folder")})
        if names:
            level["folders"] = names
        return level

    def global_fit(self, old_rooms, floor):
        """Rough old (x, z) -> Unreal (X, Y) scale+offset from room centers with unique names."""
        pairs = []
        for r in old_rooms:
            pieces = floor.ue_rooms.get(ROOM_ALIASES.get(r["name"], r["name"]))
            if pieces and sum(1 for o in old_rooms if o["name"] == r["name"]) == 1:
                mn = [min(p[0][i] for p in pieces) for i in range(2)]
                mx = [max(p[1][i] for p in pieces) for i in range(2)]
                pairs.append((center2(r), [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2]))

        def solve(axis, sign):
            xs = [p[0][axis] for p in pairs]
            ys = [p[1][axis] for p in pairs]
            n = len(xs)
            mx_, my = sum(xs) / n, sum(ys) / n
            var = sum((x - mx_) ** 2 for x in xs) or 1.0
            k = sum((x - mx_) * (y - my) for x, y in zip(xs, ys)) / var
            return k, my - k * mx_

        kx, bx = solve(0, 1)
        ky, by = solve(1, -1)
        return lambda c: [kx * c[0] + bx, ky * c[1] + by]

    # -- snapping onto Unreal actors
    def snap_target(self, o, kind, did, ue_p, named, floor):
        name = norm(o["name"])
        keys = {name, ALIASES.get(name, name), norm(did), ALIASES.get(norm(did), norm(did))}
        trg = re.match(r"(TRG0\d_\d+)", did or o["name"])
        if kind == "Kit/Trigger":
            if trg is None and not did.startswith("glass") and did != "toilet.arrival":
                return None
            if self.trigger_event(o) != "enter":
                return None
        special = self.special_marker(o, kind, did, floor)
        if special is not None or kind in ("Kit/Marker", "Kit/Patrol Route", "Level_B1F/Room Light", "Kit/Lamp",
                                           "Level_1F/Door Frame Sign", "Level_1F/Landmark Sign",
                                           "Level_B1F/Room Area", "Kit/Player Start", "Kit/Enemy Start",
                                           "Characters/Stitch", "Kit/Conveyor"):
            return special
        cands = []
        for a, names in named:
            if a["class"] in ("StaticMeshActor", "NavModifierVolume"):
                continue
            hit = bool(keys & names)
            if not hit and trg:
                hit = any(n.startswith(trg.group(1)) for n in names)
            if not hit and did.startswith("glass") and floor.key == "1F":
                hit = any("소리타일" in n for n in names)
            if not hit and kind in ("Kit/Lure",) and "라디오" in name:
                hit = "라디오" in names
            if not hit and kind == "Kit/Generator Puzzle":
                hit = a["class"] == "HorrorConsole" and "동력발전기" in names
            if not hit:
                continue
            if kind == "Kit/Trigger" and a["class"] == "HorrorTrigger" and self.parked(a):
                continue
            if kind == "Kit/Hiding Spot" and a["class"] != "HideSpot":
                continue
            if kind in ("Kit/Door", "Kit/Crawl Passage", "Level_1F/Curtain", "Level_1F/One-way Partition") and a["class"] != "HorrorDoor":
                continue
            if kind == "Kit/Shutter" and a["class"] not in ("HorrorShutter", "HorrorDoor"):
                continue
            if abs(a["location"][2] - ue_p[2]) > 400:
                continue
            cands.append(a)
        used = floor.used.setdefault(kind, set())
        free = [a for a in cands if a["name"] not in used]
        if kind == "Kit/Shutter":
            shutters = [a for a in free if a["class"] == "HorrorShutter"]
            free = shutters or free
        if not free:
            return None
        best = min(free, key=lambda a: dist2(a["location"][:2], ue_p[:2]))
        # A one-of-a-kind actor is the same object even where the Unreal level moved it.
        if len(cands) > 1 and kind not in ("Kit/Trigger",) and dist2(best["location"][:2], ue_p[:2]) > 2500.0 ** 2:
            return None
        used.add(best["name"])
        return best

    def special_marker(self, o, kind, did, floor):
        """Unreal actor for objects found by role rather than by name."""
        ue = floor.ue
        cls = None
        if did == "TRG01_12" and floor.key == "1F":
            # The 1F stairs step (chapter|2 -> B1F map) fires in the Unreal ExitZone.
            cls = "ExitZone"
        elif did in ("player.start", "b1.start") or kind == "Kit/Player Start":
            cls = "PlayerStart"
        elif did in ("monster.1", "monster.2") or kind in ("Kit/Enemy Start", "Characters/Stitch"):
            cls = "AnimatronicBear"
        if cls is not None:
            hits = [a for a in ue.actors if a["class"] == cls]
            return hits[0] if hits else None
        belt = {"belt.start": 0, "belt.top": 0, "belt.finish": -1, "belt.bottom": -1}.get(did)
        conveyor = next((a for a in ue.actors if a["class"] == "HorrorConveyor"), None)
        if belt is not None and conveyor is not None:
            p = conveyor_path(conveyor)[belt]
            return {"name": "path", "class": "Point", "location": [p[0], p[1], p[2] - 8.0],
                    "rotation": [0.0, 0.0, 0.0, 1.0], "components": [], "properties": {}}
        return None

    @staticmethod
    def trigger_event(o):
        value = get_override(o, "TriggerContentComponent", "triggerEvent")
        if value is None:
            prefab = Prefab.get("Kit/Trigger")
            value = prefab.field(prefab.find("TriggerContentComponent"), "TriggerContentComponent", "triggerEvent")
        return value or ""

    @staticmethod
    def parked(a):
        return any(abs(a["location"][0] - x) < 1 and abs(a["location"][1] - y) < 1 for x, y in PARKED)

    def snap(self, root, kind, a, floor):
        pos = ue_pos(a["location"])
        rot = ue_quat(a["rotation"])
        if kind in FACING_KINDS:
            rot = qnorm(qmul(rot, FACE_X))
        if a["class"] == "Point":
            rot = rotation_of(root)
        if a["class"] in ("PlayerStart", "AnimatronicBear", "HideSpot", "HorrorDoor", "HorrorShutter"):
            # Openings stand on the floor under them: one Unreal crawl door
            # (B1F doll storage) floats at z 210 over its floor-level cabinet.
            pos[1] = self.floor_under(floor, a["location"])
        if a["class"] in ("HorrorTrigger", "ExitZone"):
            box = next((c for c in a["components"] if "boxExtent" in c), None)
            if box and kind == "Kit/Trigger":
                ext = box["boxExtent"]
                s = box["scale"]
                half = [ext[1] * s[1], ext[2] * s[2], ext[0] * s[0]]
                trig = Prefab.get("Kit/Trigger").find("TriggerContentComponent")
                set_override(root, trig["id"], trig["name"], "TriggerContentComponent", "halfExtents", rounded(half))
                root["transform"]["scale"] = [1.0, 1.0, 1.0]
                pos = ue_pos(box["location"])
                rot = ue_quat(box["rotation"])
        if a["class"] in ("HorrorDoor", "HorrorShutter") and kind in ("Kit/Door", "Kit/Crawl Passage", "Kit/Shutter",
                                                                       "Level_1F/Curtain", "Level_1F/One-way Partition"):
            self.fit_opening(root, kind, a)
        return pos, rot

    def fit_opening(self, root, kind, a):
        ue = Unreal
        width = float(ue.prop(a, "Width") or 240.0)
        height = float(ue.prop(a, "Height") or (320.0 if a["class"] == "HorrorDoor" else 340.0))
        component = {"Kit/Door": "DoorContentComponent", "Kit/Crawl Passage": "PassageContentComponent",
                     "Kit/Shutter": "ShutterContentComponent"}.get(kind)
        if component is None:
            return
        prefab = Prefab.get(kind)
        body = prefab.find(component)
        old_half = get_override(root, component, "halfExtents", body["id"]) or prefab.field(body, component, "halfExtents")
        new_half = [old_half[0], height * 0.5, width * 0.5]
        set_override(root, body["id"], body["name"], component, "halfExtents", rounded(new_half))
        old_y = (get_override(root, "TransformComponent", "position", body["id"]) or
                 prefab.field(body, "TransformComponent", "position") or [0.0, 0.0, 0.0])[1]
        new_y = round(height * 0.5, 3)
        set_override(root, body["id"], body["name"], "TransformComponent", "position", [0.0, new_y, 0.0])
        if kind == "Kit/Crawl Passage":
            self.cross_along_x(root, prefab, body, component)
        # Points the player walks to are local to this node. Keep them where
        # they were in the world (on the floor) when the node moves up or down.
        for field in NODE_POINTS:
            point = get_override(root, component, field, body["id"]) or prefab.field(body, component, field)
            if point is not None and old_y != new_y:
                set_override(root, body["id"], body["name"], component, field,
                             rounded([point[0], point[1] + old_y - new_y, point[2]]))
        art = next((x for x in prefab.objects.values() if x["name"].startswith("Art") and
                    any(c["type"] == "StaticMeshComponent" for c in x.get("components", []))), None)
        if art is not None:
            base = get_override(root, "TransformComponent", "scale", art["id"]) or prefab.field(art, "TransformComponent", "scale")
            k = [1.0, new_half[1] / max(1.0, old_half[1]), new_half[2] / max(1.0, old_half[2])]
            set_override(root, art["id"], art["name"], "TransformComponent", "scale", rounded([base[i] * k[i] for i in range(3)], 5))

    @staticmethod
    def cross_along_x(root, prefab, body, component):
        """A snapped opening faces local X through the Unreal wall: a passage
        authored crossing along local Z (old map) is turned a quarter, so its
        entry and exit are on both sides of the wall, not inside it."""
        def value(comp, field):
            return get_override(root, comp, field, body["id"]) or prefab.field(body, comp, field)
        a, b = value(component, "entryPoint"), value(component, "exitPoint")
        if a is None or b is None or abs(b[2] - a[2]) <= abs(b[0] - a[0]):
            return
        turn = lambda p: [p[2], p[1], -p[0]]
        for field in ("entryPoint", "exitPoint", "passageFixedPosition", "passageFixedTarget"):
            p = value(component, field)
            if p is not None:
                set_override(root, body["id"], body["name"], component, field, rounded(turn(p)))
        center = value("BoxColliderComponent", "localCenter")
        if center is not None:
            set_override(root, body["id"], body["name"], "BoxColliderComponent", "localCenter", rounded(turn(center)))
        half = value("BoxColliderComponent", "localHalfExtents")
        if half is not None:
            set_override(root, body["id"], body["name"], "BoxColliderComponent", "localHalfExtents",
                         rounded([half[2], half[1], half[0]]))

    def floor_under(self, floor, p):
        best = None
        for pieces in floor.ue_rooms.values():
            for mn, mx in pieces:
                if mn[0] - 1 <= p[0] <= mx[0] + 1 and mn[1] - 1 <= p[1] <= mx[1] + 1 and mn[2] <= p[2] + 60:
                    best = mn[2] if best is None else max(best, mn[2])
        return best if best is not None else 0.0

    def nearest_patrol(self, floor, p):
        pts = [a["location"] for a in floor.ue.actors if a["class"] == "TargetPoint" and abs(a["location"][2] - p[2]) < 250]
        if not pts:
            return p
        best = min(pts, key=lambda q: dist2(q[:2], p[:2]))
        return [best[0], best[1], self.floor_under(floor, best)]

    # -- Unreal static meshes -> kit geometry
    def geometry(self, floor):
        ue = floor.ue
        skip = set()
        for a in ue.actors:
            for key, value in a["properties"].items():
                if key.startswith("TableParts(") or key.startswith("Riders("):
                    m = re.search(r"'([^']+)'", value)
                    if m:
                        skip.add(m.group(1).split(".")[-1])
        out = []
        for a in ue.actors:
            if a["class"] != "StaticMeshActor" or a["name"] in skip:
                continue
            folder = a["folder"]
            if not geometry_folder(floor.key, folder) or any(t.endswith("_mesh") for t in a["tags"]):
                continue
            for c in a["components"]:
                if "meshMin" not in c or not c.get("visible", True):
                    continue
                mn, mx, s = c["meshMin"], c["meshMax"], c["scale"]
                half_ue = [abs(mx[i] - mn[i]) * 0.5 * abs(s[i]) for i in range(3)]
                if max(half_ue) < 8.0:
                    continue
                local_center = [(mn[i] + mx[i]) * 0.5 * s[i] for i in range(3)]
                q_ue = c["rotation"]
                center_ue = [c["location"][i] + v for i, v in enumerate(rotate_ue(q_ue, local_center))]
                center = ue_pos(center_ue)
                half = [half_ue[1], half_ue[2], half_ue[0]]
                rot = ue_quat(q_ue)
                ident = stable_id(ue.level, a["name"], c["name"])
                design = "UE:" + ue.level + "/" + a["name"]
                label = a["label"]
                sub = "Unreal/" + folder.replace("/", " ")
                collides = c.get("collision", "").startswith("QUERY_AND_PHYSICS") and label not in ART_ONLY
                if label in HOLLOW_BOXES:
                    # One closed mesh in Unreal (complex collision): the room
                    # inside is open, so build its sides, leaving the door gap.
                    out.extend(self.hollow_box(floor, a, center_ue, half_ue, sub, design))
                    continue
                if folder.endswith("Floor"):
                    if label.startswith("Under_"):
                        continue
                    out.append(floor_piece(label, [center[0], center[1] + half[1], center[2]], half, sub, ident, design))
                elif folder.endswith("Ceiling"):
                    out.append(ceiling_piece(label, center, half, sub, ident, design))
                elif "SoundBlock" in a["tags"]:
                    out.append(box_piece("Wall", label, center, half, rot, sub, ident, design, True, False, "wall"))
                elif "Partition" in a["tags"]:
                    out.append(box_piece("Block", label, center, half, rot, sub, ident, design, True, True, "wall"))
                else:
                    out.append(box_piece("Block", label, center, half, rot, sub, ident, design, collides, True,
                                         "wall" if folder.endswith("Walls") else "prop"))
        return out

    def hollow_box(self, floor, a, c, h, folder, design, thick=10.0):
        ue = floor.ue
        doors = [d for d in ue.actors if d["class"] == "HorrorDoor" and
                 all(abs(d["location"][i] - c[i]) <= h[i] + 30 for i in range(2))]
        door = min(doors, key=lambda d: dist2(d["location"][:2], c[:2])) if doors else None
        # Door side: the face whose plane is nearest to the door (0:-X 1:+X 2:-Y 3:+Y).
        faces = [(0, -1), (0, 1), (1, -1), (1, 1)]
        gap_side = None
        if door is not None:
            gap_side = min(range(4), key=lambda k: abs(door["location"][faces[k][0]] - (c[faces[k][0]] + faces[k][1] * h[faces[k][0]])))
        width = float(Unreal.prop(door, "Width") or 240.0) if door is not None else 0.0
        pieces = []
        for k, (axis, sign) in enumerate(faces):
            other = 1 - axis
            plane = c[axis] + sign * (h[axis] - thick / 2)
            spans = [(c[other] - h[other], c[other] + h[other])]
            if k == gap_side:
                mid = door["location"][other]
                spans = [(c[other] - h[other], mid - width / 2), (mid + width / 2, c[other] + h[other])]
            for j, (lo, hi) in enumerate(spans):
                if hi - lo < 4:
                    continue
                center = [0.0, 0.0, c[2]]
                half = [0.0, 0.0, h[2]]
                center[axis], half[axis] = plane, thick / 2
                center[other], half[other] = (lo + hi) / 2, (hi - lo) / 2
                ident = stable_id(ue.level, a["name"], "side", k, j)
                pieces.append(box_piece("Block", "%s side %d%s" % (a["label"], k, "abc"[j]), ue_pos(center),
                                        [half[1], half[2], half[0]], [0.0, 0.0, 0.0, 1.0], folder, ident,
                                        design + "/side%d%d" % (k, j), True, True, "prop"))
        return pieces

    # -- pieces the engine needs that the Unreal level makes with one mesh
    def extras(self, floor):
        out = []
        ue = floor.ue
        if floor.key == "1F":
            stairs = next(a for a in ue.actors if a["label"] == "StairsDown_B1F")
            c, e = stairs["boundsCenter"], stairs["boundsExtent"]
            x0, x1 = c[0] - e[0], c[0] + e[0]
            y0, y1 = c[1] - e[1], c[1] + e[1]
            top, bottom = 0.0, -330.0
            steps = 12
            run = (y1 - y0) / steps
            rise = (top - bottom) / steps
            for i in range(steps):
                height = top - (i + 1) * rise  # top surface of step i
                y_a, y_b = y0 + i * run, y0 + (i + 1) * run
                center_ue = [(x0 + x1) / 2, (y_a + y_b) / 2, (height + bottom - 20.0) / 2]
                half_ue = [(x1 - x0) / 2, run / 2, (height - (bottom - 20.0)) / 2]
                # Steps are the look only; the walkable surface is the ramp below.
                out.append(box_piece("Block", "지하실 계단 %02d" % (i + 1), ue_pos(center_ue),
                                     [half_ue[1], half_ue[2], half_ue[0]], [0.0, 0.0, 0.0, 1.0], "Unreal/1F Exit",
                                     stable_id(ue.level, "stairs", i), "UE:1F/stairs/%d" % i, False, True, "floor"))
            out.append(self.stairs_ramp(stairs, floor, top, LANDING_TOP))
            exit_zone = next(a for a in ue.actors if a["class"] == "ExitZone")
            out.append(self.marker("1F stairs exit (to B1F)", "f1.exit", exit_zone, "Unreal/1F Exit", floor))
            out.append(self.level_transition(exit_zone, floor))
        else:
            exit_zone = next(a for a in ue.actors if a["class"] == "ExitZone")
            out.append(self.marker("B1F cargo elevator exit", "b1.exit", exit_zone, "Unreal/B1F Exit", floor))
            # B1F is its own map: the player starts at the Unreal PlayerStart
            # (the stairs arrival, same place as b1.start).
            start = next(a for a in ue.actors if a["class"] == "PlayerStart")
            prefab = Prefab.get("Kit/Player Start")
            body = prefab.find("PlayerStartContentComponent")
            ident = stable_id(ue.level, "player start")
            pos = ue_pos(start["location"])
            pos[1] = self.floor_under(floor, start["location"])
            out.append(instance(prefab, "Wendy + Teddy (B1F 도착)", pos, ue_quat(start["rotation"]), "Unreal/B1F Start",
                                [override(body, "PlayerStartContentComponent", "designID", "b1.player.start"),
                                 override(body, "PlayerStartContentComponent", "identityOwner", ident)], ident))
            conveyor = next((a for a in ue.actors if a["class"] == "HorrorConveyor"), None)
            if conveyor is not None:
                for i, p in enumerate(conveyor_path(conveyor)):
                    out.append(self.point_marker("Conveyor A path %d" % i, "ue.belt.%d" % i, p, "Unreal/B1F Belt", floor))
        return out

    def stairs_ramp(self, stairs, floor, top, bottom):
        """Walkable ground of the 1F stairs: a Kit/Floor region turned to face -x (yaw -90),
        rising from the landing (east end, bottom) to the 1F floor (west end, top). The
        game climbs a smooth slope; 27.5 cm treads are higher than its 25 cm step limit."""
        prefab = Prefab.get("Kit/Floor")
        ground = prefab.find("GroundContentComponent")
        art = prefab.find("StaticMeshComponent")
        c, e = stairs["boundsCenter"], stairs["boundsExtent"]
        x_west, x_east = c[1] - e[1], c[1] + e[1]       # engine x = UE y
        width_half, length_half = e[0], (x_east - x_west) / 2
        ident = stable_id(floor.ue.level, "stairs ramp")
        pos = ue_pos([c[0], (x_west + x_east) / 2, bottom])
        ov = [override(ground, "GroundContentComponent", "halfExtents", rounded([width_half, 10.0, length_half])),
              override(ground, "GroundContentComponent", "groundRise", round(top - bottom, 3)),
              override(ground, "GroundContentComponent", "designID", "UE:1F/stairs/ramp"),
              override(ground, "GroundContentComponent", "identityOwner", ident)]
        obj = instance(prefab, "지하실 계단 경사 (걷는 면)", pos, yaw(-90.0), "Unreal/1F Exit", ov, ident)
        obj["removedObjects"] = [{"target": art["id"], "targetName": art["name"]}]
        return obj

    def level_transition(self, actor, floor):
        """Kit/Level Transition (engine trigger) filling the Unreal ExitZone at the foot of
        the stairs: walking down into it fades out and loads B1F at b1.start."""
        prefab = Prefab.get("Kit/Level Transition")
        root = prefab.objects[prefab.root]
        box = next((c for c in actor["components"] if "boxExtent" in c), None)
        ext = box["boxExtent"] if box else [120.0, 120.0, 120.0]
        half = rounded([ext[1], ext[2], ext[0]])
        pos = ue_pos(actor["location"])
        pos[1] -= half[1]  # root at the box bottom: the same volume as the Unreal zone
        ident = stable_id(floor.ue.level, "level transition", "b1")
        ov = [override(root, "BoxColliderComponent", "localHalfExtents", half),
              override(root, "BoxColliderComponent", "localCenter", [0.0, half[1], 0.0]),
              override(root, "LevelTransitionComponent", "targetLevel", B1_MAP),
              override(root, "LevelTransitionComponent", "arrivalID", "b1.start")]
        return instance(prefab, "1F 계단 → B1F (Level Transition)", pos, [0.0, 0.0, 0.0, 1.0],
                        "Unreal/1F Exit", ov, ident)

    def marker(self, name, design, actor, folder, floor):
        prefab = Prefab.get("Kit/Marker")
        body = prefab.find("MarkerContentComponent")
        box = next((c for c in actor["components"] if "boxExtent" in c), None)
        ext = box["boxExtent"] if box else [100.0, 100.0, 100.0]
        ident = stable_id(floor.ue.level, "marker", design)
        ov = [override(body, "MarkerContentComponent", "designID", design),
              override(body, "MarkerContentComponent", "identityOwner", ident),
              override(body, "MarkerContentComponent", "halfExtents", rounded([ext[1], ext[2], ext[0]]))]
        return instance(prefab, name, ue_pos(actor["location"]), ue_quat(actor["rotation"]), folder, ov, ident)

    def point_marker(self, name, design, p, folder, floor):
        prefab = Prefab.get("Kit/Marker")
        body = prefab.find("MarkerContentComponent")
        ident = stable_id(floor.ue.level, "marker", design)
        ov = [override(body, "MarkerContentComponent", "designID", design),
              override(body, "MarkerContentComponent", "identityOwner", ident)]
        return instance(prefab, name, ue_pos(p), [0.0, 0.0, 0.0, 1.0], folder, ov, ident)


# Old-map pieces the Unreal level does not have. B1F has three crawl passages
# (doll storage, security room, power control); the old fourth one sat in the
# control room door opening, so its far end was always blocked.
NOT_IN_UNREAL = {"B1F": {"L2:cfjzi4gnmr9t4"}}

# Fields in the function node's space that mark places on the floor.
NODE_POINTS = ("entryPoint", "exitPoint", "hidePoint", "passageFixedPosition", "passageFixedTarget")

# Unreal meshes that are a closed shell with a room inside (Stitch starts in the glass elevator).
HOLLOW_BOXES = {"GlassElevator"}
# Sloped Unreal meshes a box would turn into a wall: kept as art. The B1F
# arrival (PlayerStart) stands on the landing over the stairs from 1F.
ART_ONLY = {"StairsUp_1F"}

ROOM_ALIASES = {
    "파쇄장": "Shaft",
    "컨베이어하차장": "Shaft",
}


def geometry_folder(key, folder):
    if key == "1F":
        return folder in ("1F/Walls", "1F/Floor", "1F/Ceiling", "1F/Furniture", "1F/Exhibits", "1F/Lounge",
                          "1F/Toilets")
    return folder in ("B1F/Walls", "B1F/Floor", "B1F/Ceiling", "B1F_Upper", "B1F/Dressing", "B1F/Dressing2",
                      "B1F/Belt", "B1F/Towers", "B1F_Lower1209", "B1F/Elevator")


def conveyor_path(conveyor):
    keys = sorted((k for k in conveyor["properties"] if k.startswith("Path(")), key=lambda k: int(k[5:-1]))
    return [[float(v) for v in re.findall(r"=(-?[\d.]+)", conveyor["properties"][k])] for k in keys]


def rotate_ue(q, v):
    return qrot(q, v)


def center2(r):
    return [(r["min"][0] + r["max"][0]) / 2, (r["min"][1] + r["max"][1]) / 2]


def center3(p):
    return [(p[0][0] + p[1][0]) / 2, (p[0][1] + p[1][1]) / 2]


def dist2(a, b):
    return (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2


def rect_distance(r, x, z):
    dx = max(r["min"][0] - x, 0.0, x - r["max"][0])
    dz = max(r["min"][1] - z, 0.0, z - r["max"][1])
    return dx * dx + dz * dz


F1_MAP = "Game/Content/Maps/L_1F_Exhibition.level.json"
LANDING_TOP = -320.0  # 1F map: top of the B1F_Landing floor at the foot of the stairs
B1_MAP = "Game/Content/Maps/L_B1F_Factory.level.json"


def axis_align_floor(root):
    """Ground regions use world axes: turn a quarter-turned floor back, swapping its X/Z size."""
    q = rotation_of(root)
    if abs(q[0]) > 1e-4 or abs(q[2]) > 1e-4 or abs(abs(q[1]) - abs(q[3])) > 1e-3:
        return  # only a +-90 degree yaw is handled
    for v in root.get("overrides", []):
        if v["field"] in ("halfExtents", "scale") and isinstance(v["value"], list) and len(v["value"]) == 3:
            v["value"] = [v["value"][2], v["value"][1], v["value"][0]]
    root["transform"]["rotation"] = [0.0, 0.0, 0.0, 1.0]




def drop_chapter_step(o):
    """TRG01_12 keeps its story steps; the Level Transition prefab does the floor change."""
    for v in o.get("overrides", []):
        if v["field"] == "triggerActions":
            v["value"] = "\n".join(line for line in v["value"].split("\n") if line and not line.startswith("chapter|"))


def story_settings(level, key):
    """Floor maps play one chapter each: 1F loads B1F at chapter|2, B1F starts at chapter 2."""
    for o in level["objects"]:
        for c in o.get("components", []):
            if c.get("type") == "PrototypeMapComponent":
                o["name"] = "Map session (%s)" % key
                f = c.setdefault("fields", {})
                if key == "1F":
                    f.update(nextLevel=B1_MAP, firstLevel="", startChapter=1)
                else:
                    f.update(nextLevel="", firstLevel=F1_MAP, startChapter=2)
        # The 1F stairs exit is a placed Level Transition (engine trigger), so the
        # story trigger at the same spot no longer switches the chapter itself.
        if key == "1F" and o.get("prefab", "").endswith("Kit/Trigger.prefab.json") and \
                any(v["field"] == "designID" and v["value"] == "TRG01_12" for v in o.get("overrides", [])):
            drop_chapter_step(o)
        # The B1F Stitch is the only Stitch on its map: it keeps the prefab's
        # "stitch" role instead of the combined map's second "stitchBasement".
        if key == "B1F" and o.get("prefab", "").endswith("Characters/Stitch.prefab.json"):
            o["overrides"] = [v for v in o.get("overrides", []) if v.get("value") != "stitchBasement"]


def main():
    importer = Importer()
    f1 = Floor("1F", Unreal("L_1F_Exhibition"), [0.0], [0.0], 640.0 / 355.0)

    def ending_test(p):
        return p[1] < -1500 or p[0] > 3000

    def ending_move(p):
        # Old warehouse ending sits east of the old B1. Keep its shape, put it
        # east of the Unreal map (Unreal X > 4000), 520 cm under the lower floor.
        return ue_pos([5000.0 + (p[0] - 4100.0), -p[2] - 1000.0, p[1] + 1280.0])

    b1 = Floor("B1F", Unreal("L_B1F_Factory"), [-640.0, -1280.0], [700.0, 0.0], 1.0,
               {"test": ending_test, "move": ending_move})
    for floor, out in ((f1, "Game/Content/Maps/L_1F_Exhibition.level.json"),
                       (b1, "Game/Content/Maps/L_B1F_Factory.level.json")):
        level = importer.build(floor)
        story_settings(level, floor.key)
        with open(path(out), "w", encoding="utf-8", newline="\n") as f:
            json.dump(level, f, ensure_ascii=False, indent="\t")
            f.write("\n")
        print(out, len(level["objects"]), "objects", json.dumps(importer.report[floor.key], ensure_ascii=False))


if __name__ == "__main__":
    main()

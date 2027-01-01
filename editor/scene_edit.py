"""Batch edits for BMS object records. Project.change handles undo and rollback."""
import math
import struct

if __package__:
    from . import mission, studio
    from .extensions import integer, number
else:
    import mission, studio
    from extensions import integer, number

MAX = 256
HEADER = b"GROUP1"
RECORD = mission.STRIDE + 1


def unpack(data):
    if (not isinstance(data, bytes) or not data.startswith(HEADER) or
            not RECORD <= len(data)-len(HEADER) <= MAX*RECORD or
            (len(data)-len(HEADER)) % RECORD):
        raise ValueError("Invalid compound record")
    objects = [mission.Object(data[i], data[i+1:i+RECORD])
               for i in range(len(HEADER), len(data), RECORD)]
    if any(o.partition == 2 or o.type in (6001, 6005, 6088) for o in objects):
        raise ValueError("Compounds cannot contain markers")
    return objects


def validate(compounds):
    if not isinstance(compounds, dict) or len(compounds) > 32:
        raise ValueError("A project holds up to 32 compounds")
    for name, data in compounds.items():
        studio.check_name(name)
        unpack(data)
    return compounds


def value(a, key, lo=-32768, hi=32768, default=0):
    v = a.get(key, default)
    number(v, lo, hi)
    return v


def sample_path(points, spacing):
    """Keep spacing across bends. Each sample uses its segment's heading."""
    number(spacing, .1, 1000)
    if not isinstance(points, list) or not 2 <= len(points) <= 128:
        raise ValueError("Draw a line with 2 to 128 points")
    for p in points:
        if not isinstance(p, list) or len(p) != 3:
            raise ValueError("Supply X, Y and Z at each point")
        for v in p:
            number(v, -32768, 32768)
    result = []
    distance = 0.
    for a, b in zip(points, points[1:]):
        dx, dy, dz = (y-x for x, y in zip(a, b))
        length = math.hypot(dx, dy)
        if length < .001:
            raise ValueError("Consecutive points must be distinct")
        while len(result)*spacing < distance+length-1e-7:
            if len(result) >= MAX:
                raise ValueError("Increase spacing or shorten the line (256 objects maximum)")
            t = (len(result)*spacing-distance)/length
            result.append((a[0]+dx*t, a[1]+dy*t, a[2]+dz*t, math.degrees(math.atan2(dx, dy))))
        distance += length
    return result


def insert(m, objects):
    # Allocate in the same order as Mission.add. Rebuild route indices once.
    used = {o.id for o in m.objects}
    available = (n for n in range(9999, 0, -1) if n not in used)
    added = []
    for obj in objects:
        serial = next(available, None)
        if serial is None:
            raise ValueError("No free mission serial numbers")
        raw = bytearray(obj.raw)
        struct.pack_into("<H", raw, 8, serial)
        added.append(mission.Object(obj.partition, bytes(raw)))
    m._replace(sorted(m.objects + added, key=lambda o: o.partition))
    return m.objects.index(added[0])


def paste(m, objects, args):
    dx, dy, dz = (value(args, key) for key in "xyz")
    if args.get("center"):
        dx -= sum(o.x for o in objects) / len(objects)
        dy -= sum(o.y for o in objects) / len(objects)
        dz -= min(o.z for o in objects)
    if len(objects) == 1:
        # Mission.add enforces player limits and assigns the next waypoint number.
        obj = objects[0]
        return m.add(obj, x=obj.x+dx, y=obj.y+dy, z=obj.z+dz)
    return insert(m, [o.edited(x=o.x+dx, y=o.y+dy, z=o.z+dz) for o in objects])


def edit(project, a):
    m = project.m
    action = a["action"]
    if action in ("save", "stamp", "remove"):
        name = studio.check_name(a["name"])
        if action != "save" and name not in project.compounds:
            raise ValueError("Unknown compound")
        if action == "remove":
            project.compounds = {k: v for k, v in project.compounds.items() if k != name}
            return project.selected

    angle = value(a, "angle", -3600, 3600)
    if action == "path":
        if not project.templates:
            project.library()
        template = project.templates.get(integer(a["type"], 1, 65535))
        if not template or template.partition != 1:
            raise ValueError("Choose a static object from the library")
        samples = sample_path(a["points"], a["spacing"])
        heights = a.get("zValues", [p[2] for p in samples])
        if not isinstance(heights, list) or len(heights) != len(samples):
            raise ValueError("Expected a height for each placement")
        return insert(m, [template.edited(x=x, y=y, z=h, heading=(bearing+angle) % 360)
                          for (x, y, _, bearing), h in zip(samples, heights)])

    if action == "stamp":
        objects = unpack(project.compounds[name])
    elif action in ("transform", "duplicate", "save"):
        indices = a["indices"]
        if not isinstance(indices, list) or not 1 <= len(indices) <= MAX:
            raise ValueError("Select 1 to 256 objects")
        objects = [m.objects[integer(i, 0, len(m.objects)-1)] for i in indices]
        if len(set(indices)) != len(indices):
            raise ValueError("Repeated selection")
        if action != "transform" and any(o.partition == 2 for o in objects):
            raise ValueError("Deselect markers before duplicating or storing a compound")
        if action == "save":
            if name in project.compounds:
                raise ValueError("Choose a new compound name")
            data = HEADER + b''.join(bytes([o.partition])+o.raw for o in objects)
            project.compounds = validate({**project.compounds, name: data})
            return indices[0]
    else:
        raise ValueError("Unknown scene operation")

    cx = sum(o.x for o in objects)/len(objects)
    cy = sum(o.y for o in objects)/len(objects)
    x, y, z = (value(a, key) for key in "xyz")
    if action == "stamp":
        z -= min(o.z for o in objects)
    else:
        x += cx
        y += cy
    scale = value(a, "scale", .01, 100, 1)
    c, s = math.cos(math.radians(angle))*scale, math.sin(math.radians(angle))*scale
    transformed = []
    for o in objects:
        u, v = o.x-cx, o.y-cy
        transformed.append(o.edited(x=x+c*u+s*v, y=y-s*u+c*v, z=o.z+z,
                                    heading=(o.heading+angle) % 360 if angle else o.heading))
    if action == "transform":
        for i, obj in zip(indices, transformed):
            m.objects[i] = obj
        return indices[0]
    return insert(m, transformed)

"""MCP authoring tools. Keep all writes in the active undoable document."""
import base64
import struct

if __package__:
    from . import studio, extensions
else:
    import studio, extensions

BROWSER = {"texture_filter", "model_copy", "map_capture", "lighting_capture", "model_capture", "animation_capture", "model_inspect", "material_export"}
IMAGES = {"debug_capture", "map_capture", "lighting_capture", "animation_capture", "model_capture", "texture_capture"}


def tools(tool, n, position):
    def text(pattern):
        return dict(type="string", pattern="^(?:"+pattern+")$")

    def record(fields):
        return dict(type="object", properties=fields, required=list(fields), additionalProperties=False)

    def rows(item, limit):
        return dict(type="array", items=item, maxItems=limit)

    def real(a, b):
        return n(a, b, "number")

    flag = {"type": "boolean"}
    name = {"name": text(studio.NAME)}
    asset = {"name": text(studio.ASSET)}
    png = text(studio.NAME+r"\.png")
    model = {"name": text(studio.NAME+r"\.(?:glb|gltf|obj|stl|ply)")}
    payload = dict(type="string", maxLength=43*studio.MIB)
    xyz = dict.fromkeys("xyz", position)
    key = record(dict(group=text(studio.GROUP), frame=n(0, 3600), ease=text("linear|smooth|hold"),
                      **dict.fromkeys("xyz", real(-1000, 1000)),
                      **dict.fromkeys(["rx","ry","rz"], real(-3600, 3600)), scale=real(.01,100)))
    track = record(dict(version=n(1,1), type=n(1,65535), fps=n(1,60), frames=n(1,3600),
                        loop=flag, keys=rows(key,2048)))
    material = dict(material=n(0,65535), metallic=real(0,1), roughness=real(0,1),
                    baseColor=text("#[a-fA-F0-9]{6}"), baseMap=png, normalMap=png,
                    occlusionMap=png, ormMap=png)
    sample = record(dict(x=n(-32768,32767), y=n(-32768,32767), height=real(-1,255.99609375),
                         color=n(-1,16777215)))
    sample["properties"]["opacity"] = n(0,16777215)
    line = dict(duration=real(.25,120), voice=text(r"(?:[a-zA-Z0-9_-]{1,48}\.wav)?"),
                subtitle=dict(type="string", maxLength=240))
    shots = rows(record(dict(**xyz, yaw=real(-360,360), pitch=real(-89,89),
                             ease=text("smooth|linear|hold"), **line)),64)
    cues = rows(record(dict(time=real(0,3600), event=n(-1,65535), **line)),128)
    row = dict(type="array", minItems=8, maxItems=8, items=n(-2147483648,2147483647))
    event = dict(index=n(0,65535), flags=n(0,65535), interval=n(0,2147483647), delay=n(0,2147483647),
                 actions=rows(row,256), triggers=rows(row,256))
    version=text(r"(?:0|[1-9][0-9]{0,3})(?:\.(?:0|[1-9][0-9]{0,3})){2}")
    config=dict(version=version,enabled=flag,dependencies=rows(record(dict(**name,version=version)),16),
                overrides=rows(record(dict(type=n(1,65535),model=text("(?:"+studio.NAME+r"\.glb)?"),
                                           texture=text("(?:"+studio.NAME+r"\.png)?"))),128))
    coordinate=dict(type="array",items=position,minItems=3,maxItems=3)
    return [
        tool("debug_start","Start a live paused simulation on the active document. Resets any earlier debugger.",
             {"start":n(1,4)},edit=True),
        tool("debug_step","Advance neutral 50 ms ticks, optionally stopping at one event. Zero ticks inspects the paused state.",
             dict(ticks=n(0,600),event=n(0,4095),breakpoint=n(0,4095),ssn=n(1,65535)),edit=True),
        tool("debug_capture","Capture the native scene at the paused tick."),
        tool("debug_stop","Close the active debugger process.",edit=True),
        tool("mod_info","Inspect the active mod configuration and available workspace dependencies."),
        tool("mod_set","Replace the in-memory manifest. Local overrides load after all dependencies.",
             config,list(config),edit=True,overwrite=True),
        tool("mod_check","Validate dependency versions, resolve bindings and test compilation.",
             {"config":record(config)}),
        tool("mod_package","Package the saved mod and resolved dependencies into a new workspace ZIP.",edit=True),
        tool("scene_groups","List reusable compounds and their object counts."),
        tool("scene_edit","Transform, duplicate or save up to 256 SSNs. Stamp a saved group at absolute coordinates. "
             "Path places static types along xyz points. Remove only deletes a saved group.",
             dict(action=text("transform|duplicate|save|stamp|remove|path"),ssns=rows(n(1,65535),256),
                  **name,**xyz,angle=real(-3600,3600),scale=real(.01,100),type=n(1,65535),
                  points=rows(coordinate,128),spacing=real(.1,1000)),["action"],edit=True,overwrite=True),
        tool("map_capture","Capture the current mission overview and camera position in a connected browser."),
        tool("lighting_capture","Preview sky, weather and light without changing stored settings. Requires browser.",
             dict(sky=text("Noon|Sunrise|Dusk|Moonlight"),weather=text("Clear|Haze|Overcast|Sandstorm|Fog"),
                  bearing=n(0,359),altitude=n(1,90),ambient=n(0,150),direct=n(0,150),exposure=n(20,180),
                  clouds=n(0,100),visibility=n(40,760),waves=n(0,100),water=text("Detailed|Flat"))),
        tool("model_copy","Convert an installed viewport mesh with preview tiles to a new static project GLB. Requires browser.",
             {"type":n(1,65535),"output":text(studio.NAME+r"\.glb")},["type","output"],edit=True),
        tool("mission_settings","Update mission header fields in memory. Use mission_inspect before editing.",
             dict(title=dict(type="string",minLength=1,maxLength=31),environment=dict(type="string",maxLength=15),
                  saves=n(0,255),fog=n(0,65535),reverse=flag,zoom=real(0,.99999)),edit=True,overwrite=True),
        tool("project_list","List saved projects in this workspace."),
        tool("project_open","Open a workspace project. Save edits first.",name,["name"],edit=True),
        tool("asset_list","List project models, PNG sizes, animation names and WAV files."),
        tool("asset_add","Store one new base64 model or PNG in the project. Embedded model data only.",
             {**asset,"data":payload},["name","data"],edit=True),
        tool("asset_read","Read project bytes as base64. Page with byte offset and count.",
             {**asset,"offset":n(0,32*studio.MIB),"count":n(1,studio.MIB)},["name"]),
        tool("asset_remove","Remove one project file in memory. Undo restores it.",asset,["name"],edit=True,overwrite=True),
        tool("texture_filter","Create a new project PNG. Amount is a percentage. Normal uses wrapped luminance. Requires browser.",
             dict(name=png,output=png,action=text("Exposure|Contrast|Saturation|Normal|Alpha|Invert|Offset"),amount=n(0,800)),
             ["name","output","action"],edit=True),
        tool("texture_capture","View a project PNG at original resolution.",{"name":png},["name"]),
        tool("model_inspect","Inspect project mesh groups and PBR materials in a connected browser.",model,["name"]),
        tool("model_capture","Render a project model with optional PBR overrides, angles in degrees. Requires browser.",
             {**model,**material,"yaw":real(-360,360),"pitch":real(-89,89)},["name"]),
        tool("material_export","Create a new static GLB in the project from a model and optional PBR maps. Requires browser.",
             {**model,**material,"output":text(studio.NAME+r"\.glb")},["name","output"],edit=True),
        tool("animation_save","Create or replace a preview track for an installed model type. Key groups use material order or all.",
             {**name,"track":track},["name","track"],edit=True,overwrite=True),
        tool("animation_read","Read a complete project animation track.",name,["name"]),
        tool("animation_capture","Render a track at a frame in the connected editor. The model must be loaded.",
             {**name,"frame":n(0,3600)},["name","frame"]),
        tool("voice_add","Add base64 16-bit PCM WAV audio, 8 to 48 kHz, maximum 8 MiB.",
             {"name":text(studio.NAME+r"\.wav"),"data":payload},["name","data"],edit=True),
        tool("voice_read","Read a project WAV as base64.",{"name":text(studio.NAME+r"\.wav")},["name"]),
        tool("cinematics_read","Read the complete introduction, victory sequence and dialogue cues."),
        tool("cinematics_set","Replace all shots and cues. Event -1 means mission time in seconds.",
             dict(intro=shots,outro=shots,cues=cues),["intro","outro","cues"],edit=True,overwrite=True),
        tool("terrain_read","Page through changed metre samples. Color is RGB as an integer. -1 means original.",
             {"offset":n(0,262144),"count":n(1,2048)}),
        tool("terrain_edit","Set ground samples or water in metres. Supply both height and color. -1 restores a channel.",
             {"samples":rows(sample,16384),"water":real(-1,255.99609375),
              "tile":dict(type="object",properties=dict(slot=n(1,3),repeat=n(0,128),
                          rgb=dict(type="string",maxLength=65536)),required=["slot","repeat"],additionalProperties=False)},edit=True,overwrite=True),
        tool("marker_place","Place a start, waypoint or destination. Coordinates in metres. Starts count from 1.",
             {**xyz,"heading":n(-360,360),"kind":text("spawn|waypoint|destination"),"slot":n(1,4),
              "route":n(1,124),"radius":n(1,65535),"loop":flag,"number":n(1,255),
              "effect":dict(type="string",maxLength=31)},["kind","x","y","z"],edit=True),
        tool("event_set","Replace a BMS event or append at eventCount. Read event_inspect first.",
             event,list(event),edit=True,overwrite=True),
        tool("area_set","Replace or append an eight-integer area row. See area_inspect for raw fields.",
             {"index":n(0,65535),"row":row},["index","row"],edit=True,overwrite=True),
        tool("object_remove","Delete the specified SSN. Check for dangling script and event references.",
             {"ssn":n(1,65535)},["ssn"],edit=True,overwrite=True),
        tool("object_replace","Replace an object with an installed type in the same category.",
             {"ssn":n(1,65535),"type":n(1,65535)},["ssn","type"],edit=True,overwrite=True)
    ]


def level(value):
    if value == -1:
        return -1
    extensions.number(value,0,65535/256)
    return round(value*256)


def dispatch(p, op, args):
    if op == "scene_groups":
        if __package__:
            from . import scene_edit
        else:
            import scene_edit
        return dict(groups={k:len(scene_edit.unpack(v)) for k,v in p.compounds.items()})
    if op == "scene_edit":
        a = dict(args)
        for field in {"transform":["ssns"],"duplicate":["ssns"],"save":["ssns","name"],
                      "stamp":["name","x","y","z"],"remove":["name"],
                      "path":["points","spacing","type"]}[a["action"]]:
            if field not in a:
                raise ValueError("Missing "+field)
        if "ssns" in a:
            a["indices"]=[p.find(i) for i in a.pop("ssns")]
        return p.change(op,a)
    if op in studio.OPS:
        if op == "asset_read":
            args = {"count":65536,**args}
        return studio.dispatch(p, op, args)
    if op == "mission_settings":
        info = p.inspect()
        fields = {k: info[k] for k in ("title","environment","starts")}
        fields["saves"] = info["saveLimit"]
        if any(k in args for k in ("fog","reverse","zoom")):
            fields.update({k:info[k] for k in ("fog","reverse","zoom")})
        p.change("settings", {**fields, **args})
        return p.inspect()
    if op == "project_list":
        return dict(projects=p.state()["projects"])
    if op == "texture_capture":
        return p.assets[args["name"]]
    if op == "voice_read":
        return dict(data=base64.b64encode(p.voices[args["name"]]).decode())
    if op == "voice_add":
        p.change("voice",args)
        return studio.catalog(p)
    if op == "cinematics_read":
        return extensions.decode(p.cinema)
    if op == "cinematics_set":
        return p.change("cinematics",args)
    if op == "terrain_read":
        offset=args.get("offset",0)
        layers, values = extensions.unpack_land(p.land)
        cells=list(values.items())
        water=struct.unpack_from("<i",p.land,8)[0]
        return dict(total=len(cells),water=water/256 if water>=0 else -1,
                    repeats=[r for r,_ in layers],
                    samples=[dict(x=x,y=y,height=z/256 if z>=0 else -1,color=c,opacity=w)
                             for (x,y),(z,c,w) in cells[offset:offset+args.get("count",200)]])
    if op == "terrain_edit":
        data=dict(cells=[[v["x"],v["y"],level(v["height"]),v["color"]]+([v["opacity"]] if "opacity" in v else []) for v in args.get("samples",[])])
        if "tile" in args:
            data["tile"]=args["tile"]
        if "water" in args:
            data.update(water=level(args["water"]),baseLevel=0)
        return p.change("terrain",data)
    if op == "marker_place":
        key={"spawn":"slot","destination":"number","waypoint":"route"}[args["kind"]]
        if key not in args:
            raise ValueError("Supply "+key)
        values=dict(radius=4,loop=False,effect="")
        values.update(args)
        values["fields"]={k:values.pop(k) for k in ("x","y","z","heading") if k in values}
        result=p.change("marker",values)
        return dict(**result,ssn=p.m.objects[p.selected].id)
    if op in ("event_set","area_set"):
        values=dict(args)
        values["number"]=values.pop("index")
        return p.change(op.split("_")[0],values)
    if op in ("object_remove","object_replace"):
        if op=="object_replace" and not p.templates:
            p.library()
        return p.change(op.split("_")[1],dict(args,index=p.find(args["ssn"])))
    raise ValueError("Unknown editor operation")

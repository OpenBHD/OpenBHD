"""Resolve versioned project overrides without modifying the game installation."""
import base64
import io
import json
from pathlib import Path
import re
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

if __package__:
    from . import extensions, studio
else:
    import extensions, studio

ITEMS = {int(v) for v in re.findall(r'\{(\d+),', (Path(__file__).resolve().parents[1]/"native/items.inc").read_text())}
DEFAULT = {"version":"1.0.0","enabled":True,"dependencies":[],"overrides":[]}
VERSION = r"(?:0|[1-9][0-9]{0,3})\.(?:0|[1-9][0-9]{0,3})\.(?:0|[1-9][0-9]{0,3})"


def encode(value):
    return json.dumps(value, sort_keys=True, separators=(",",":"), allow_nan=False).encode()


def manifest(config):
    if not isinstance(config,dict) or config.keys()!=DEFAULT.keys() or type(config["enabled"]) is not bool:
        raise ValueError("Expected mod version, enabled flag, dependencies and overrides")
    def version(v):
        if not isinstance(v,str) or not re.fullmatch(VERSION,v):
            raise ValueError("Use a three-part numeric version such as 1.2.0")
    version(config["version"])
    for field, limit in (("dependencies",16),("overrides",128)):
        items=config[field]
        if not isinstance(items,list) or len(items)>limit:
            raise ValueError(f"At most {limit} {field}")
        used=set()
        for item in items:
            if not isinstance(item,dict):
                raise ValueError("Invalid manifest row")
            if field=="dependencies":
                if set(item)!={"name","version"}:
                    raise ValueError("Expected dependency name and exact version")
                key=studio.check_name(item["name"]).casefold()
                version(item["version"])
            else:
                if set(item)!={"type","model","texture"} or not (item["model"] or item["texture"]):
                    raise ValueError("Choose at least one GLB or PNG for each type")
                key=extensions.integer(item["type"],1,65535)
                if key not in ITEMS:
                    raise ValueError(f"Type {key} has no replaceable world model")
                for k,suffix in (("model",".glb"),("texture",".png")):
                    if item[k]!="" and not studio.check_name(item[k],True).endswith(suffix):
                        raise ValueError("Expected "+suffix+" for "+k)
            if key in used:
                raise ValueError(f"Repeated entry in {field}")
            used.add(key)
    return encode(config)


def read(folder):
    if folder is None:
        return {},manifest(DEFAULT)
    path=folder/"mission.compounds"
    compounds={}
    if path.exists():
        if __package__:
            from . import scene_edit
        else:
            import scene_edit
        raw=json.loads(extensions.bounded(path,16*studio.MIB))
        compounds=scene_edit.validate({k:base64.b64decode(v,validate=True) for k,v in raw.items()})
    path=folder/"mission.mod.json"
    data=json.loads(extensions.bounded(path,65536)) if path.exists() else DEFAULT
    return compounds,manifest(data)


def metadata(p):
    out={".mod.json":p.mod}
    if p.compounds or (p.saved and p.saved[-2]):
        out[".compounds"]=encode({k:base64.b64encode(v).decode() for k,v in p.compounds.items()})
        if len(out[".compounds"])>16*studio.MIB:
            raise ValueError("Compound library exceeds 16 MiB")
    return out


def dependencies(workspace):
    choices={}
    for path in workspace.glob("*/mission.mod.json"):
        if path.parent.is_symlink() or path.is_symlink():
            continue
        try:
            name=studio.check_name(path.parent.name)
            config=json.loads(manifest(json.loads(extensions.bounded(path,65536))))
            choices[name]=config["version"]
        except (ValueError,OSError,TypeError):
            continue
    return choices


def resolve(p, config=None):
    root=p.name or "(current)"
    config=json.loads(p.mod if config is None else manifest(config))
    stack,seen,order=[],{},[]
    bindings,files,owners={}, {}, {}
    notes=[]
    total=0
    def visit(name, required=None):
        nonlocal total
        if name in stack:
            raise ValueError("Dependency cycle " + " > ".join([*stack,name]))
        if name in seen:
            if seen[name]!=required:
                raise ValueError("Conflicting versions of "+name)
            return
        if len(stack)>=12 or len(seen)+len(stack)>=32:
            raise ValueError("Too many dependent projects")
        if name==root:
            info=config
        else:
            folder=p.workspace/studio.check_name(name)
            path=folder/"mission.mod.json"
            if folder.is_symlink() or path.is_symlink() or not path.is_file():
                raise ValueError("Missing dependency "+name)
            info=json.loads(manifest(json.loads(extensions.bounded(path,65536))))
            if info["version"]!=required:
                raise ValueError(f"{name} requires {required}, found {info['version']}")
            if not info["enabled"]:
                raise ValueError("Disabled dependency "+name)
        stack.append(name)
        if info["enabled"]:
            for dep in info["dependencies"]:
                visit(dep["name"],dep["version"])
            assets=p.assets if name==root else studio.read(folder)[1]
            for row in info["overrides"]:
                key=row["type"]
                if key in owners:
                    notes.append(f"Type {key} from {name} replaces the binding from {owners[key]}")
                binding={}
                for field in ("model","texture"):
                    asset=row[field]
                    if not asset:
                        continue
                    if asset not in assets:
                        raise ValueError(f"{name} needs {asset}")
                    alias=str(len(order))+"_"+asset
                    if alias not in files:
                        total+=len(assets[asset])
                        if total>96*studio.MIB:
                            raise ValueError("Resolved assets exceed 96 MiB")
                        files[alias]=assets[asset]
                    binding[field]=alias
                bindings[key]=binding
                owners[key]=name
        seen[name]=info["version"]
        order.append(dict(name=name,version=info["version"]))
        stack.pop()
    visit(root)
    used={o.type for o in p.m.objects}
    for t in sorted(bindings.keys()-used):
        notes.append(f"Type {t} has no placements on this map")
    if len(bindings)>128:
        raise ValueError("Too many active replacements")
    report=dict(order=order,owners=owners,notes=notes,bytes=total,enabled=config["enabled"])
    return report,bindings,files


def compile_models(p,config=None):
    report,bindings,files=resolve(p,config)
    if bindings:
        if __package__:
            from . import mod_convert
        else:
            import mod_convert
        models=mod_convert.convert(bindings,files)
    else:
        models=b""
    report["compiledBytes"]=len(models)
    return report,models


def package(p):
    if p.dirty or not p.name:
        raise ValueError("Save the project before packaging")
    report,models=compile_models(p)
    if not report["enabled"]:
        raise ValueError("Enable the project before exporting")
    data=io.BytesIO()
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"mission.bms"
        movie=extensions.decode(p.cinema)
        refs={row["voice"] for rows in movie.values() for row in rows if row["voice"]}
        voices={name:p.voices[name] for name in refs}
        extensions.write(path,p.m,p.land,p.cinema,voices,extra={".models":models} if models else {})
        folder=path.parent
        (folder/"manifest.json").write_bytes(encode(dict(format=1,base=p.code,project=p.name,**report)))
        guide=('Extract this folder. Use the matching BHD64 client and installed game.\n'
               'Run from the extracted folder with your own paths.\n\n'
               f'BHD64.exe --playtest "C:\\Games\\BHD" "mission.bms" --base {p.code} --start 1\n'
               f'wine /path/to/BHD64.exe --playtest "$(winepath -w "$GAME")" "$(winepath -w mission.bms)" --base {p.code} --start 1\n\n'
               'For co-op give everyone this folder and use --map with the extracted mission.bms.\n')
        (folder/"Play.txt").write_text(guide,encoding="utf8")
        with ZipFile(data,"w") as archive:
            for f in sorted(folder.rglob("*")):
                if f.is_file():
                    entry=ZipInfo(p.name+"/"+f.relative_to(folder).as_posix())
                    entry.external_attr=0o100644<<16
                    archive.writestr(entry,f.read_bytes(),compress_type=ZIP_DEFLATED,compresslevel=6)
    return data.getvalue()


def export(p):
    data=package(p)
    name=p.name+"-"+json.loads(p.mod)["version"]+".zip"
    path=p.workspace/name
    if path.is_symlink() or path.exists():
        raise ValueError("Package exists. Increase the version or save a new project.")
    with path.open("xb") as stream:
        stream.write(data)
    return dict(file=name,bytes=len(data))

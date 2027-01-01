"""Local mission editor. All game data stays on this computer."""
import argparse
import base64
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
if __package__:
    from . import studio, authoring, mods
    from .diagnostics import simulate
    from .project import Project, HERE, DIST, describe, stem, mission, safe_index, record
else:
    import studio, authoring, mods
    from diagnostics import simulate
    from project import Project, HERE, DIST, describe, stem, mission, safe_index, record

EXTRA = ["find.js", "titlebar.js", "debug.js", "debug.css", "scene_edit.js", "scene_edit.css", "mods.js", "mods.css",
         "classic.css", "appearance.js", "appearance.css", "studio.js", "studio.css", "animation_math.js", "animation.js", "animation.css", "asset_import.js", "asset_pbr.js", "learn.js", "learn.css",
         "texture.js", "assets.js", "asset_mesh.js", "assets.css", "sound.js", "sound.css", "environment.js", "environment.css", "workspace.js", "workspace.css", "map.js",
         "benchmark.js", "benchmark.css", "terrain.css", "preferences.js", "cinematics.js", "cinematics.css", "terrain.js"]
FILES = {"/": ("index.html", "text/html"), "/style.css": ("style.css", "text/css"),
         "/view.js": ("view.js", "text/javascript"), "/app.js": ("app.js", "text/javascript"),
         "/surface.js": ("surface.js", "text/javascript"),
         "/controls.js": ("controls.js", "text/javascript"), "/records.css": ("records.css", "text/css"),
         "/records.js": ("records.js", "text/javascript")}


for asset in EXTRA:
    FILES["/"+asset] = (asset, "text/css" if asset.endswith(".css") else "text/javascript")


def preferences(workspace, update=None):
    target = workspace / ".editor-settings.json"
    if target.is_symlink():
        raise ValueError("Settings links are unsupported")
    if update is None:
        if not target.is_file() or target.stat().st_size > 8192:
            return {}
        try:
            settings = json.loads(target.read_bytes())
        except (UnicodeError, ValueError):
            return {}
        return settings if isinstance(settings, dict) else {}
    data = json.dumps(update, allow_nan=False).encode()
    if not isinstance(update, dict) or len(data) > 8192:
        raise ValueError("Invalid editor preferences")
    with tempfile.NamedTemporaryFile(dir=workspace, delete=False) as stream:
        stream.write(data)
    Path(stream.name).replace(target)
    return update


class Session:
    def __init__(self, project):
        self.p = project
        self.pending = None
        self.cache = None
        self.token = secrets.token_urlsafe(32)

    def viewport(self, op, args):
        p = self.p
        with p.lock:
            if op == "viewport_focus":
                args = dict(index=p.find(args["ssn"]))
            p.serial += 1
            request = dict(op=op, args=args, id=p.serial, revision=p.revision)
            done = threading.Event()
            self.pending = (request, done)
        try:
            if not done.wait(15):
                raise ValueError("Open the editor viewport and wait for terrain to load")
            reply = done.reply
            if reply.get("error"):
                raise ValueError(str(reply["error"])[:200])
            if op in ("material_export", "model_copy", "texture_filter"):
                with p.lock:
                    if request["revision"] != p.revision:
                        raise ValueError("Mission changed during export")
                    return studio.dispatch(p, "asset_add", dict(name=args["output"],data=reply["data"]))
            if op == "model_inspect":
                return reply["result"]
            if op == "viewport_capture" or op in authoring.IMAGES:
                return base64.b64decode(reply["png"], validate=True)
            return reply["camera"]
        finally:
            with p.lock:
                self.pending = None

    def dispatch(self, op, args):
        if op.startswith("viewport_") or op in authoring.BROWSER:
            return self.viewport(op, args)
        p = self.p
        with p.lock:
            if op.startswith("debug_"):
                if __package__:
                    from . import debug
                else:
                    import debug
                return debug.dispatch(p, DIST, op, args)
            if op == "mod_info":
                return dict(config=json.loads(p.mod), available=mods.dependencies(p.workspace), types=sorted(mods.ITEMS))
            if op == "mod_check":
                return mods.compile_models(p, args.get("config"))[0]
            if op == "mod_package":
                return mods.export(p)
            if op == "mod_set":
                return p.change(op,args)
            if op == "project_open":
                if p.dirty:
                    raise ValueError("Save the current mission first")
                self.api("open",dict(name=args["name"],code=p.code),p.revision)
                return p.inspect()
            if op == "editor_status":
                return p.status()
            if op == "mission_inspect":
                return p.inspect()
            if op == "benchmark":
                if __package__:
                    from . import benchmark
                else:
                    import benchmark
                return benchmark.run(p, DIST, **args)
            if op in ("mission_trace", "playtest_capture"):
                return simulate(p, DIST, capture=op == "playtest_capture", **args)
            if op == "mission_validate":
                return p.check()
            if op in ("mission_open", "mission_new"):
                if p.dirty:
                    raise ValueError("Save the current mission first")
                p.open(args["code"], blank=args.get("title", ""))
                return p.inspect()
            if op == "mission_starts":
                p.change("settings", dict(title=p.m.title, environment=p.m.environment,
                                          saves=p.m.save_limit, starts=args["count"]))
                return p.inspect()
            if op == "library_list":
                query = args.get("query", "").casefold()
                matches = [o for o in p.library() if query in
                           f"{o['name']} {o['model']} {o['type']}".casefold()]
                i = args.get("offset", 0)
                return dict(total=len(matches), objects=matches[i:i+args.get("limit", 50)])
            if op == "object_place":
                p.change("place", dict(type=args["type"], fields={k: v for k, v in args.items() if k != "type"}))
                return describe(p.m.objects[p.selected], p.names)
            if op in ("history_undo", "history_redo"):
                return p.change(op.split("_")[1], {})
            if op == "area_inspect":
                row = safe_index(p.m.areas, args["index"])
                return dict(id=row[0], bounds=[v / 65536 for v in row[1:7]], kind=row[7], raw=row)
            if op == "mission_save":
                return p.save(args["name"])
            if op == "event_inspect":
                return record(safe_index(p.m.events, args["index"]))
            if op == "object_inspect":
                return describe(p.m.objects[p.find(args["ssn"])], p.names)
            if op == "object_list":
                matches = [o for o in p.m.objects if all(getattr(o, k) == args[k]
                           for k in ("type", "group", "route") if k in args)]
                i = args.get("offset", 0)
                return dict(total=len(matches), objects=[describe(o, p.names)
                            for o in matches[i:i+args.get("limit", 50)]])
            if op == "script_read":
                lines = p.m.wac.splitlines(keepends=True)
                i = args.get("start", 1)-1
                return dict(total=len(lines), text="".join(lines[i:i+args.get("count", 100)]))
            if op in ("object_update", "script_replace"):
                return p.change(op, args)
            return authoring.dispatch(p, op, args)

    def world(self, extra=None):
        p = self.p
        types = {o.type for o in p.m.objects}
        if extra is not None:
            if not p.templates:
                p.library()
            if type(extra) is not int or extra not in p.templates:
                raise ValueError("Choose a type from the object library")
            types.add(extra)
        extras = tuple(sorted(types - p.base_types))
        key = p.code, extras
        if not self.cache or self.cache[0] != key:
            exe = DIST / "editor" / ("preview.exe" if os.name == "nt" else "preview")
            if not exe.is_file():
                raise ValueError("Build the editor preview first")
            run = subprocess.run([str(exe), str(p.root), p.code, *map(str, extras)],
                                 capture_output=True, timeout=90)
            if run.returncode:
                raise ValueError(run.stderr.decode(errors="replace")[:500] or "Preview failed")
            self.cache = key, run.stdout
        return self.cache[1]

    def api(self, op, args, revision=None):
        p = self.p
        with p.lock:
            if op == "preferences_get":
                return preferences(p.workspace)
            if op == "preferences_set":
                return preferences(p.workspace, args["preferences"])
            if op == "status":
                return dict(revision=p.revision, request=self.pending[0] if self.pending else None)
            if op == "reply":
                if self.pending and self.pending[0]["id"] == args["id"]:
                    done = self.pending[1]
                    done.reply = args
                    done.set()
                return {}
            if op == "state":
                return p.state()
            if revision != p.revision:
                raise ValueError("The mission changed. Refresh the document before editing.")
            if op.startswith("debug_") or op in ("mod_info","mod_check"):
                return self.dispatch(op,args)
            if op == "mod_download":
                return mods.package(p)
            if op == "world":
                return self.world(args.get("type"))
            if op in studio.OPS:
                return studio.dispatch(p, op, args)
            if op == "voice_read":
                return {"data": base64.b64encode(p.voices[args["name"]]).decode()}
            if op == "voice":
                p.change(op, args)
                return dict(revision=p.revision, voices=sorted(p.voices))
            if op == "copy":
                return p.copy_selection(args["indices"])
            if op == "library":
                return p.library()
            if op == "validate":
                return p.check()
            if op in ("mission_trace", "playtest_capture", "benchmark"):
                return self.dispatch(op, args)
            if op == "play":
                return p.play(**args)
            if op == "open":
                name = args.get("name", "")
                code = args["code"]
                if name:
                    meta = p.workspace / stem(name) / "project.json"
                    if meta.is_symlink() or meta.parent.is_symlink():
                        raise ValueError("Project links are unsupported")
                    if meta.stat().st_size > 4096:
                        raise ValueError("Invalid project metadata")
                    project = json.loads(meta.read_text())
                    if project.get("version") != 1:
                        raise ValueError("Unsupported project version")
                    code = project["base"]
                imported = None
                if args.get("bms"):
                    imported = mission.Mission(base64.b64decode(args["bms"], validate=True),
                                               base64.b64decode(args.get("wac", ""), validate=True).decode("latin1"))
                p.open(code, name, args.get("blank", ""), imported)
            elif op == "save":
                p.save(args["name"], args.get("replace", False))
            else:
                p.change(op, args)
            return p.state()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, data, mime, code=200):
        self.send_response(code)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Content-Type", mime)
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; media-src blob:; frame-ancestors 'none'; object-src 'none'; base-uri 'none'")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.headers.get("Host") != self.server.host or self.path not in FILES:
            return self.send_error(404)
        file, mime = FILES[self.path]
        self.send((HERE / "web" / file).read_bytes(), mime+"; charset=utf-8")

    def do_POST(self):
        s = self.server.session
        if (self.path != "/api" or self.headers.get("Host") != self.server.host or
                self.headers.get("Origin") != "http://"+self.server.host or
                not secrets.compare_digest(self.headers.get("X-Session", "").encode(), s.token.encode())):
            return self.send_error(403)
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 44*1024**2:
                return self.send_error(413)
            result = s.api(**json.loads(self.rfile.read(size)))
            if isinstance(result, bytes):
                return self.send(result, "application/octet-stream")
            self.send(json.dumps(result).encode(), "application/json")
        except (ConnectionError, TimeoutError):
            return
        except Exception as exc:
            self.send(json.dumps({"error": str(exc)[:500]}).encode(), "application/json", 400)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, nargs="?")
    parser.add_argument("--mission", default="BH01")
    parser.add_argument("--workspace", type=Path, default=Path.home() / "BHD Missions")
    client = DIST / "native/BHD64"
    if os.name == "nt" or not client.is_file() or not os.access(client, os.X_OK):
        client = client.with_suffix(".exe")
    parser.add_argument("--client", type=Path, default=client)
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--mcp", action="store_true")
    a = parser.parse_args()
    if not a.game:
        if a.mcp or a.no_browser:
            parser.error("Supply the installed game folder")
        try:
            import tkinter
            from tkinter.filedialog import askdirectory
            picker = tkinter.Tk()
            picker.withdraw()
            game = askdirectory(parent=picker, title="Select your Black Hawk Down game folder")
            picker.destroy()
        except (ImportError, RuntimeError) as exc:
            parser.error(f"Pass the game folder on the command line ({exc})")
        if not game:
            return
        a.game = Path(game)
    if not a.game.is_dir():
        parser.error("Select the folder containing dfbhd.exe")
    project = Project(a.game, a.workspace, a.mission, a.client.resolve(), a.mcp)
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as http:
        http.session = Session(project)
        http.host = "127.0.0.1:%d" % http.server_port
        url = "http://"+http.host+"/#"+http.session.token
        print(url, file=sys.stderr, flush=True)
        threading.Thread(target=http.serve_forever, daemon=True).start()
        try:
            if not a.no_browser:
                webbrowser.open(url)
            if a.mcp:
                if __package__:
                    from . import mcp_server
                else:
                    import mcp_server
                mcp_server.serve(http.session.dispatch)
            else:
                threading.Event().wait()
        except KeyboardInterrupt:
            pass
        finally:
            http.shutdown()


if __name__ == "__main__":
    main()

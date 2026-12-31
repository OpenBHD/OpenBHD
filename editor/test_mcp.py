"""Protocol checks using only the Python standard library."""
import base64
import io
import json
import os
from tempfile import TemporaryDirectory
from pathlib import Path
import struct
import subprocess
import sys
import unittest

if __package__:
    from . import mcp_server as mcp
else:
    import mcp_server as mcp


PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk"
                       "+A8AAQUBAScY42YAAAAASUVORK5CYII=")


def rpc(method, params=None, request_id=0):
    message = {"jsonrpc": "2.0", "method": method, "params": params if params is not None else {}}
    if request_id is not None:
        message["id"] = request_id
    return message


INIT = rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                          "clientInfo": {"name": "test", "version": "1"}})
READY = rpc("notifications/initialized", request_id=None)


def call(name, args=None, request_id=1):
    return rpc("tools/call", {"name": name, "arguments": {} if args is None else args}, request_id)


def wire(*messages):
    return b"".join(json.dumps(message).encode() + b"\n" for message in messages)


class TestServer(unittest.TestCase):
    def setUp(self):
        self.calls = []

        def dispatch(name, args):
            self.calls.append((name, args))
            if name in ("viewport_capture", "playtest_capture", "animation_capture", "model_capture", "texture_capture", "lighting_capture", "map_capture", "debug_capture"):
                return PNG
            return {"object": 1, "script": "sample\ntext"}

        self.server = mcp.Server(dispatch)
        self.server.handle(INIT)
        self.server.handle(READY)

    def test_handshake(self):
        server = mcp.Server(self.server.dispatch)
        self.assertEqual(server.handle(call("editor_status"))["error"]["code"], -32002)
        server.handle(READY)
        self.assertEqual(server.handle(INIT)["result"]["protocolVersion"], "2025-06-18")
        self.assertIn("error", server.handle(call("editor_status")))
        self.assertIn("error", server.handle(INIT))
        self.assertIsNone(server.handle(READY))
        self.assertIsNone(server.handle(call("script_replace", {"text": ""}, None)))
        self.assertEqual(self.calls, [])
        self.assertEqual(server.handle(rpc("ping", request_id="heartbeat"))["id"], "heartbeat")
        self.assertIn("error", server.handle(rpc("ping", request_id=True)))
        self.assertIn("error", server.handle(rpc("tools/list", [])))
        self.assertIn("error", server.handle(rpc("unknown")))
        self.assertIn("error", server.handle([]))
        other = mcp.Server(self.server.dispatch)
        init = rpc("initialize", {"protocolVersion": "future"})
        self.assertEqual(other.handle(init)["result"]["protocolVersion"], mcp.VERSIONS[0])

    def test_tools(self):
        cases = {
            "debug_start":{"start":1},"debug_step":{"ticks":40,"breakpoint":3,"event":3,"ssn":4},
            "debug_capture":{},"debug_stop":{}, "mod_info":{}, "mod_check":{}, "mod_package":{},
            "mod_set":{"version":"1.0.0","enabled":True,"dependencies":[],"overrides":[]},
            "scene_groups":{},"scene_edit":{"action":"transform","ssns":[5,8],"angle":45},
            "map_capture":{}, "lighting_capture":{"weather":"Haze"}, "model_copy":{"type":1276,"output":"copy.glb"},
            "mission_settings":{"fog":40}, "project_list":{}, "project_open":{"name":"trial"}, "asset_list":{},
            "asset_add":{"name":"truck.obj","data":"eA=="}, "asset_read":{"name":"truck.obj"},
            "asset_remove":{"name":"truck.obj"}, "texture_capture":{"name":"t.png"},
            "texture_filter":{"name":"map.png","output":"normal.png","action":"Normal"},
            "model_inspect":{"name":"car.glb"}, "model_capture":{"name":"car.glb","pitch":30},
            "material_export":{"name":"car.obj","output":"export.glb","roughness":.5},
            "animation_save":{"name":"test","track":{"version":1,"type":1276,"fps":30,"frames":20,"loop":True,
                              "keys":[dict(group="all",frame=0,ease="linear",x=0,y=0,z=0,rx=0,ry=0,rz=0,scale=1)]}},
            "animation_read":{"name":"test"}, "animation_capture":{"name":"test","frame":0},
            "voice_add":{"name":"line.wav","data":"eA=="}, "voice_read":{"name":"line.wav"},
            "cinematics_read":{}, "cinematics_set":{"intro":[],"outro":[],"cues":[]},
            "terrain_read":{}, "terrain_edit":{"water":10}, "marker_place":{"kind":"spawn","slot":1,"x":0,"y":0,"z":0},
            "event_set":dict(index=1,flags=0,interval=0,delay=0,triggers=[],actions=[]),
            "area_set":{"index":1,"row":[1,0,1,0,1,0,1,1]}, "object_remove":{"ssn":3}, "object_replace":{"ssn":4,"type":1276},
            "mission_new": {"code": "BH01", "title": "Détour"},
            "mission_starts": {"count": 4}, "area_inspect": {"index": 0},
            "history_undo": {}, "history_redo": {}, "library_list": {"query": "jeep"},
            "object_place": {"type": 1276, "x": -10.25, "y": 0, "z": 5, "heading": 5},
            "benchmark": {"frames": 10, "enhanced": False}, "editor_status": {}, "mission_open": {"code": "BH01"}, "mission_inspect": {},
            "mission_validate": {}, "mission_save": {"name": "test_01"},
            "event_inspect": {"index": 0}, "object_list": {"group": 1, "offset": 5, "limit": 10},
            "object_inspect": {"ssn": 35}, "object_update": {"ssn": 35, "x": 3.25, "route": 1},
            "script_read": {"start": 1, "count": 25},
            "script_replace": {"text": 'if never() then\n text("été")\nendif'},
            "viewport_focus": {"ssn": 1},
            "viewport_camera": {"x": 0, "y": -3.5, "z": 1, "yaw": 95, "pitch": -4.5},
            "viewport_capture": {}, "playtest_capture": {"seconds": 0},
            "mission_trace": {"ssn": 5, "seconds": 2, "start": 1},
        }
        tools = self.server.handle(rpc("tools/list"))["result"]["tools"]
        self.assertCountEqual([item["name"] for item in tools], cases)
        for item in tools:
            self.assertFalse(item["inputSchema"]["additionalProperties"])
            name = item["name"]
            result = self.server.handle(call(name, cases[name]))["result"]
            self.assertFalse(result["isError"])
            content, = result["content"]
            if name in ("viewport_capture", "playtest_capture", "animation_capture", "model_capture", "texture_capture", "lighting_capture", "map_capture", "debug_capture"):
                self.assertEqual(content["mimeType"], "image/png")
                self.assertEqual(base64.b64decode(content["data"]), PNG)
            else:
                self.assertEqual(json.loads(content["text"]), result["structuredContent"])
        self.assertCountEqual(self.calls, list(cases.items()))

    def test_invalid_calls_never_dispatch(self):
        cases = [
            ("mission_save", {"name": bad}) for bad in
            ("", "nul", "LPT3", "bad\n", "map.bms", "a" * 49, "../a", r"C:\Games", "a/b")
        ] + [
            ("mission_open", {"code": "../../BH01"}), ("mission_open", {"code": "TS00\n"}),
            ("event_inspect", {"index": -1}), ("object_list", {"limit": 201}),
            ("object_list", {"type": False}), ("object_update", {"ssn": 1}),
            ("object_update", {"ssn": 1, "x": float("inf")}),
            ("object_update", {"ssn": 1, "z": -32769}),
            ("object_update", {"ssn": 1, "group": 256}),
            ("object_update", {"ssn": 1, "ssn2": 5}),
            ("script_read", {"start": 0}), ("script_replace", {"text": "\0"}),
            ("script_replace", {"text": "é" * 1048577}), ("script_replace", {"text": "☃"}),
            ("script_replace", {"text": "\ud800"}),
            ("benchmark", {"enhanced": 1}), ("benchmark", {"frames": 301}),
            ("mission_trace", {"seconds": 31}), ("playtest_capture", {"start": 0}),
            ("viewport_capture", {"path": "secret"}), ("viewport_camera", {"x": 0}),
            ("viewport_focus", {"ssn": 0}), ("viewport_focus", {"ssn": 1.0}),
            ("mission_new", {"code": "TS01", "title": ""}),
            ("mission_new", {"code": "TS01", "title": "  "}),
            ("mission_new", {"code": "TS01", "title": "ABC" * 11}),
            ("mission_new", {"code": "TS01", "title": "bad☃"}),
            ("mission_starts", {"count": 5}), ("mission_starts", {"count": False}),
            ("history_undo", {"force": True}), ("history_redo", {"index": 4}),
            ("object_place", {"type": 1276, "x": 1, "y": 0}),
            ("object_place", {"type": 1276, "x": 1, "y": 0, "z": 5, "ssn": 1}),
            ("library_list", {"query": "Q" * 49}), ("area_inspect", {"index": -1}),
            ("editor_status", []), ("shell", {}), ([], {}),
        ]
        for name, args in cases:
            with self.subTest(name=name):
                self.assertEqual(self.server.handle(call(name, args))["error"]["code"], -32602)
        self.assertEqual(self.calls, [])

    def test_resources(self):
        rows = self.server.handle(rpc("resources/list"))["result"]["resources"]
        self.assertEqual(len(rows), 2)
        for row in rows:
            doc = self.server.handle(rpc("resources/read", {"uri": row["uri"]}))
            item, = doc["result"]["contents"]
            self.assertEqual(json.loads(item["text"])["object"], 1)
        self.assertIn("error", self.server.handle(rpc("resources/read", {"uri": "file:///secret"})))
        self.assertEqual(self.calls, [("editor_status", {}), ("mission_inspect", {})])

    def test_dispatch_errors(self):
        def fail(name, args):
            if name == "mission_open":
                raise ValueError("Unsaved changes")
            if name in ("viewport_capture", "playtest_capture", "animation_capture", "model_capture", "texture_capture", "lighting_capture", "map_capture", "debug_capture"):
                raise TimeoutError("Browser did not answer")
            raise OSError("private path")

        self.server.dispatch = fail
        for request, reason in ((call("mission_open", {"code": "TS05"}), "Unsaved changes"),
                                (call("viewport_capture"), "Browser did not answer")):
            result = self.server.handle(request)["result"]
            self.assertTrue(result["isError"])
            self.assertEqual(result["content"][0]["text"], reason)
        self.assertNotIn("private path", str(self.server.handle(call("mission_inspect"))))
        for bad in (b"not an image", PNG[:45] + b"\0" + PNG[46:], PNG + PNG):
            self.server.dispatch = lambda name, args: bad
            self.assertTrue(self.server.handle(call("viewport_capture"))["result"]["isError"])

    def test_bad_lines_and_recovery(self):
        source = io.BytesIO(b'{"id":5,"id":6}\nNaN\n\xff\n' + b" " * (mcp.MAX_LINE + 1) +
                            b"\n" + wire(INIT, READY, call("editor_status")))
        sink = io.BytesIO()
        mcp.serve(self.server.dispatch, source, sink)
        replies = list(map(json.loads, sink.getvalue().splitlines()))
        self.assertEqual(len(replies), 6)
        self.assertTrue(all(reply["error"]["code"] == -32700 for reply in replies[:4]))
        self.assertEqual(self.calls, [("editor_status", {})])

    def test_stdio_process(self):
        code = ("from mcp_server import serve; "
                "serve(lambda name, args: {'name':name,'args':args})")
        text = {"text": "line 1\nline 2"}
        run = subprocess.run([sys.executable, "-B", "-c", code], cwd=Path(__file__).parent,
                             input=wire(INIT, READY, call("script_replace", text), rpc("ping")),
                             capture_output=True, check=True, timeout=10)
        self.assertEqual(run.stderr, b"")
        hello, answer, pong = map(json.loads, run.stdout.splitlines())
        self.assertIn("tools", hello["result"]["capabilities"])
        self.assertEqual(answer["result"]["structuredContent"]["args"], text)
        self.assertEqual(pong["result"], {})


@unittest.skipUnless(os.environ.get("BHD_TEST_GAME"), "Set BHD_TEST_GAME for the installed editor check")
class TestEditorProcess(unittest.TestCase):
    def test_campaign_copies(self):
        # Compare the bytes on disk with the archived originals, independently
        # of the editor serializer and the protocol's reported status.
        game = Path(os.environ["BHD_TEST_GAME"]).resolve()
        editor = Path(__file__).resolve().with_name("editor.py")
        sys.path.insert(0, str(editor.parents[1]))
        try:
            from native.pff import missions, files
        finally:
            sys.path.pop(0)
        with TemporaryDirectory(prefix="bhd mcp copies ") as workspace:
            checks = {}
            requests = []
            for stem, data in missions(game):
                code = ("BH" if stem.startswith("sp") else "TS") + stem[-6:-4]
                archive = game / ("localres.pff" if code.startswith("BH") else "EXP1.PFF")
                (offset, size), = [(o, n) for k, o, n in files(archive) if k == stem[:-4] + ".wac"]
                with archive.open("rb") as source:
                    source.seek(offset)
                    changed = source.read(size) + b"\r\n; MCP round trip\r\n"
                checks[code] = (data, changed)
                requests.extend([call("mission_open", {"code": code}),
                                 call("script_replace", {"text": changed.decode("latin1")}),
                                 call("mission_save", {"name": code})])
            self.assertEqual(len(checks), 28)
            for i, request in enumerate(requests, 1):
                request["id"] = i
            cmd = [sys.executable, "-B", str(editor), str(game), "--mcp", "--no-browser",
                   "--workspace", workspace, "--mission", "BH01"]
            run = subprocess.run(cmd, input=wire(INIT, READY, *requests), timeout=120,
                                 capture_output=True, check=True)
            hello, *responses = map(json.loads, run.stdout.splitlines())
            self.assertIn("result", hello)
            self.assertEqual(len(responses), len(requests))
            for request, response in zip(requests, responses):
                self.assertEqual(request["id"], response["id"])
                self.assertFalse(response["result"]["isError"], str(response)[:250])
            for code, (data, script) in checks.items():
                path = Path(workspace) / code / "mission.bms"
                self.assertTrue(path.read_bytes() == data, code)
                self.assertTrue(path.with_suffix(".wac").read_bytes() == script, code)

    def test_create_scenario(self):
        editor = Path(__file__).resolve().with_name("editor.py")
        game = Path(os.environ["BHD_TEST_GAME"]).resolve()
        requests = [
            call("area_inspect", {"index": 0}),
            call("mission_new", {"code": "BH01", "title": "Détour"}),
            call("mission_new", {"code": "TS01", "title": "Discard"}),
            call("mission_starts", {"count": 4}),
            call("library_list", {"query": "fHuM50", "limit": 10}),
            call("object_place", {"type": 1276, "x": 1577.5, "y": -245, "z": 30.5, "heading": 89}),
            call("history_undo"), call("mission_inspect"),
            call("history_redo"), call("mission_inspect"),
            call("mission_save", {"name": "trial"}),
        ]
        for i, req in enumerate(requests, 1):
            req["id"] = i
        with TemporaryDirectory(prefix="bhd mcp create ") as workspace:
            cmd = [sys.executable, "-B", str(editor), str(game), "--mcp", "--no-browser",
                   "--workspace", workspace, "--mission", "BH01"]
            run = subprocess.run(cmd, input=wire(INIT, READY, *requests), timeout=90,
                                 capture_output=True, check=True)
            _, *responses = map(json.loads, run.stdout.splitlines())
            self.assertEqual(len(responses), len(requests))
            for req, response in zip(requests, responses):
                self.assertEqual(req["id"], response["id"])
                self.assertEqual(response["result"]["isError"], req["id"] == 3,
                                 (req["params"]["name"], str(response)[:250]))
            rows = [r["result"].get("structuredContent") for r in responses]
            self.assertEqual(rows[0]["bounds"], [v / 65536 for v in rows[0]["raw"][1:7]])
            self.assertEqual(rows[1]["title"], "Détour")
            self.assertEqual(rows[3]["starts"], 4)
            self.assertIn(1276, [obj["type"] for obj in rows[4]["objects"]])
            self.assertEqual(rows[5]["heading"], 89)
            self.assertEqual(rows[7]["objectCount"], 4)
            self.assertEqual(rows[9]["objectCount"], 5)
            path = Path(workspace) / "trial" / "mission.bms"
            data = path.read_bytes()
            self.assertEqual(data[4:10], "Détour".encode("latin1"))
            self.assertEqual(data[139], 1)
            first = 616 + sum(struct.unpack_from("<H2xH", data, 578))
            count = sum(struct.unpack_from("<4I", data, 164))
            positions = range(first, first + 176 * count, 176)
            types = [struct.unpack_from("<H", data, pos)[0] for pos in positions]
            self.assertCountEqual(types, [6001] * 4 + [1276])
            truck = positions[types.index(1276)]
            coords = struct.unpack_from("<3i", data, truck + 16)
            self.assertEqual([v / 65536 for v in coords], [1577.5, -245, 30.5])

    def test_editor_session(self):
        game = Path(os.environ["BHD_TEST_GAME"]).resolve()
        editor = Path(__file__).resolve().with_name("editor.py")
        script = '; MCP édition\r\nif never() then\r\n  set(v1,1)\r\nendif\r\n'
        requests = [
            call("editor_status"), call("mission_inspect"), call("event_inspect", {"index": 0}),
            call("object_list", {"limit": 3}), call("object_inspect", {"ssn": 5}),
            call("object_update", {"ssn": 5, "heading": 42}),
            call("object_inspect", {"ssn": 5}), call("script_replace", {"text": script}),
            call("script_read", {"start": 1, "count": 2}),
            call("mission_open", {"code": "TS01"}), call("mission_validate"),
            call("mission_save", {"name": "mcp_trial"}), call("mission_open", {"code": "TS01"}),
            call("mission_save", {"name": "mcp_trial"}), call("editor_status"),
        ]
        for i, req in enumerate(requests, 1):
            req["id"] = i
        with TemporaryDirectory(prefix="bhd mcp ") as workspace:
            cmd = [sys.executable, "-B", str(editor), str(game), "--mcp", "--no-browser",
                   "--workspace", workspace, "--mission", "BH01"]
            run = subprocess.run(cmd, input=wire(INIT, READY, *requests), timeout=90,
                                 capture_output=True, check=True)
            hello, *responses = map(json.loads, run.stdout.splitlines())
            self.assertEqual(hello["result"]["serverInfo"]["name"], "bhd-editor")
            self.assertEqual(len(responses), len(requests))
            for req, response in zip(requests, responses):
                self.assertEqual(req["id"], response["id"])
                self.assertIn("result", response)
                self.assertEqual(response["result"]["isError"], req["id"] in (10, 14),
                                 (req["params"]["name"], str(response)[:250]))
            self.assertEqual(responses[0]["result"]["structuredContent"]["code"], "BH01")
            self.assertEqual(responses[-1]["result"]["structuredContent"]["code"], "TS01")
            self.assertIn("édition", str(responses[8]))
            copy = Path(workspace) / "mcp_trial" / "mission.bms"
            self.assertEqual(copy.with_suffix(".wac").read_bytes(), script.encode("latin1"))
            data = copy.read_bytes()
            first = 616 + sum(struct.unpack_from("<H2xH", data, 578))
            count = sum(struct.unpack_from("<4I", data, 164))
            headings = [struct.unpack_from("<h", data, pos + 52)[0]
                        for pos in range(first, first + 176 * count, 176)
                        if struct.unpack_from("<H", data, pos + 8)[0] == 5]
            self.assertEqual(headings, [42])


if __name__ == "__main__":
    unittest.main()

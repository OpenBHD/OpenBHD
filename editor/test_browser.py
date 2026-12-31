"""Headless editor and MCP integration. Requires matching Chromium and ChromeDriver."""
import argparse
import base64
from contextlib import contextmanager
import http.client
import json
import os
from pathlib import Path
import queue
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib

if __package__:
    from .test_mcp import INIT, READY, call, wire
    from .mcp_server import image
else:
    from test_mcp import INIT, READY, call, wire
    from mcp_server import image


def lines(stream):
    out = queue.Queue()

    def drain():
        for row in stream:
            out.put(row)
        out.put(None)

    threading.Thread(target=drain, daemon=True).start()
    return out


def receive(inbox, label):
    try:
        line = inbox.get(timeout=45)
    except queue.Empty:
        raise TimeoutError("Timeout waiting for " + label) from None
    if line is None:
        raise RuntimeError("Editor exited while waiting for " + label)
    return line


def stop(proc):
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()


@contextmanager
def editor(root, tmp):
    command = [sys.executable, "-B", str(Path(__file__).with_name("editor.py")), str(root),
               "--workspace", str(tmp / "workspace"), "--mission", "BH01", "--mcp", "--no-browser"]
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as proc:
        replies = lines(proc.stdout)
        logs = lines(proc.stderr)
        sequence = 0

        def invoke(name, /, **kwargs):
            nonlocal sequence
            sequence += 1
            proc.stdin.write(wire(call(name, kwargs, sequence)))
            proc.stdin.flush()
            message = json.loads(receive(replies, name))
            if message.get("id") != sequence or "error" in message:
                raise RuntimeError("Unexpected MCP response to " + name)
            result = message["result"]
            if result.get("isError"):
                raise RuntimeError(name + ": " + result["content"][0]["text"][:250])
            if name in ("viewport_capture", "playtest_capture", "animation_capture", "model_capture", "texture_capture", "lighting_capture", "map_capture", "debug_capture"):
                item, = result["content"]
                if item["type"] != "image" or item["mimeType"] != "image/png":
                    raise RuntimeError("Expected an MCP PNG response")
                return base64.b64decode(item["data"], validate=True)
            return result.get("structuredContent") or json.loads(result["content"][0]["text"])

        try:
            first = receive(logs, "editor address").decode().strip()
            match = re.search(r"http://127\.0\.0\.1:[0-9]+/#[A-Za-z0-9_-]+$", first)
            if not match:
                raise RuntimeError("Expected a private editor URL on the first stderr line")
            proc.stdin.write(wire(INIT))
            proc.stdin.flush()
            hello = json.loads(receive(replies, "initialize"))
            if "tools" not in hello["result"]["capabilities"]:
                raise RuntimeError("MCP tools unavailable")
            proc.stdin.write(wire(READY))
            proc.stdin.flush()
            yield match.group(), invoke
        finally:
            proc.stdin.close()
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                stop(proc)


@contextmanager
def browser(tmp, width, height):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    binary = shutil.which("chromium") or shutil.which("google-chrome")
    flags = ["--headless=new", "--no-first-run", "--disable-background-networking",
             "--disable-sync", "--no-default-browser-check", "--disable-extensions",
             "--remote-debugging-pipe", "--disable-dev-shm-usage",
             "--use-angle=swiftshader", "--force-device-scale-factor=1", "--window-size=%d,%d" % (width, height),
             "--user-data-dir=" + str(tmp / "chromium")]
    options = {"args": flags}
    if binary:
        options["binary"] = binary
    env = dict(os.environ)
    for key in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(key, None)
    with subprocess.Popen(["chromedriver", f"--port={port}"], env=env,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as driver:
        session = ""

        def request(method, path, value=None):
            connection = http.client.HTTPConnection("127.0.0.1", port, timeout=45)
            try:
                body = None if value is None else json.dumps(value)
                connection.request(method, session + path, body, {"Content-Type": "application/json"})
                response = connection.getresponse()
                result = json.loads(response.read())["value"]
                if response.status != 200:
                    raise RuntimeError(f"WebDriver {path} failed: " + result.get("error", "unknown"))
                return result
            finally:
                connection.close()

        try:
            end = time.monotonic() + 12
            while True:
                if driver.poll() is not None or time.monotonic() > end:
                    raise RuntimeError("ChromeDriver failed to start")
                try:
                    if request("GET", "/status")["ready"]:
                        break
                except ConnectionError:
                    pass
                time.sleep(.1)
            caps = {"browserName": "chrome", "goog:chromeOptions": options}
            result = request("POST", "/session", {"capabilities": {"alwaysMatch": caps}})
            session = "/session/" + result["sessionId"]
            request("POST", "/goog/cdp/execute", {"cmd": "Emulation.setDeviceMetricsOverride",
                    "params": {"width": width, "height": height, "deviceScaleFactor": 1,
                               "mobile": False}})
            yield request
        finally:
            try:
                if session:
                    request("DELETE", "")
            finally:
                stop(driver)


def raster(png):
    # Compare decompressed scanlines without PNG metadata or compression changes.
    image(png)
    width, height, depth, kind = struct.unpack_from(">IIBB", png, 16)
    if depth != 8 or kind not in (2, 6) or png[28] or width < 64 or height < 64:
        raise ValueError("Expected an 8-bit RGB or RGBA browser viewport")
    data = bytearray()
    pos = 8
    while pos < len(png):
        size, tag = struct.unpack_from(">I4s", png, pos)
        if tag == b"IDAT":
            data.extend(png[pos + 8:pos + 8 + size])
        pos += size + 12
    expected = (width * (4 if kind == 6 else 3) + 1) * height
    decoder = zlib.decompressobj()
    rows = decoder.decompress(data, expected + 1)
    if len(rows) != expected or not decoder.eof:
        raise ValueError("Incomplete PNG scanlines")
    return width, height, rows


def run(root, output, width, height, campaigns=False):
    with tempfile.TemporaryDirectory(prefix="bhd-browser-") as folder:
        tmp = Path(folder)
        with editor(root, tmp) as (url, invoke), browser(tmp, width, height) as request:
            request("POST", "/url", {"url": url})
            script = {"script": "return document.body?.dataset.ready === 'yes'", "args": []}
            limit = time.monotonic() + 60
            while not request("POST", "/execute/sync", script):
                if time.monotonic() > limit:
                    raise TimeoutError("Editor did not report a ready viewport")
                time.sleep(.2)

            def capture(stage):
                data = invoke("viewport_capture")
                w, h, rows = raster(data)
                output.with_name(output.stem + "-" + stage + ".png").write_bytes(data)
                print(f"{stage}: {w} x {h}")
                return w, h, rows

            if invoke("editor_status")["code"] != "BH01":
                raise RuntimeError("Wrong initial mission")
            screen = base64.b64decode(request("GET", "/screenshot"))
            if raster(screen)[:2] != (width, height):
                raise RuntimeError("Unexpected browser dimensions")
            output.write_bytes(screen)
            before = capture("start")
            obj = invoke("object_inspect", ssn=5)
            invoke("viewport_focus", ssn=5)
            focused = capture("focus")
            invoke("viewport_camera", x=obj["x"] - 8, y=obj["y"], z=obj["z"] + 5,
                   yaw=90, pitch=-26)
            moved = capture("camera")
            if before[:2] != focused[:2] or focused[:2] != moved[:2]:
                raise RuntimeError("Viewport size changed during the camera checks")
            if before == focused or focused == moved or moved == before:
                raise RuntimeError("Expected distinct start, focus and camera renders")
            if invoke("editor_status")["dirty"]:
                raise RuntimeError("Camera commands modified the mission")
            if campaigns:
                sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
                from mission import catalog
                for code in catalog(root):
                    mission = invoke("mission_open", code=code)
                    if mission["code"] != code:
                        raise RuntimeError("Incorrect mission on switch")
                    png = invoke("viewport_capture")
                    if raster(png)[:2] != before[:2]:
                        raise RuntimeError("Unexpected capture size on "+code)
                    current = request("POST", "/execute/sync", {
                        "script": "return document.querySelector('#mission b').textContent", "args": []})
                    if current != code:
                        raise RuntimeError("Browser failed to switch to "+code)
                    output.with_name(output.stem+"-"+code+".png").write_bytes(png)
                    print(code, mission["objectCount"], len(png), flush=True)
            print("Browser and MCP viewport checks passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--width", type=int, default=1600)
    parser.add_argument("--height", type=int, default=1000)
    parser.add_argument("--campaigns", action="store_true", help="Also capture every installed map")
    args = parser.parse_args()
    if args.output.suffix.lower() != ".png":
        parser.error("Choose a PNG output path")
    if not 320 <= args.width <= 4096 or not 240 <= args.height <= 4096:
        parser.error("Choose dimensions between 320 x 240 and 4096 x 4096")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    run(args.game.resolve(), args.output, args.width, args.height, args.campaigns)

"""Exercise the browser UI against a disposable project, then verify the saved mission."""
import base64
import http.client
from pathlib import Path
import sys
import tempfile
import time
from urllib.parse import urlsplit

if __package__:
    from . import test_browser
else:
    import test_browser
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor import editor as app


def run(game, output):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder)
        with test_browser.editor(game, path) as (url, tool), test_browser.browser(path, 1440, 900) as driver:
            endpoint = urlsplit(url)
            for origin, token in [("http://localhost", endpoint.fragment), ("http://"+endpoint.netloc, "")]:
                connection = http.client.HTTPConnection(endpoint.netloc)
                connection.request("POST", "/api", '{"op":"state"}', {"Origin": origin, "X-Session": token})
                if connection.getresponse().status != 403:
                    raise RuntimeError("Untrusted request accepted")
                connection.close()

            def js(script):
                return driver("POST", "/execute/sync", {"script": script, "args": []})

            def wait(expr):
                for _ in range(250):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr + " timed out: " + js("return document.body.innerText.slice(-650)"))

            def click(name):
                js(f"document.getElementById('{name}').click()")

            def apply():
                click("apply")
                wait("!document.querySelector('dialog[open]')")

            def screenshot(name):
                (output / (name+".png")).write_bytes(base64.b64decode(driver("GET", "/screenshot")))

            driver("POST", "/url", {"url": url})
            wait("document.body.dataset.ready==='yes'")
            opening = tool("mission_trace", ssn=5, seconds=5)
            if not opening["changes"] or opening["samples"][-1]["seconds"] != 5:
                raise RuntimeError("Invalid neutral simulation")
            frame = tool("playtest_capture", seconds=5)
            if test_browser.raster(frame)[:2] != (960, 540):
                raise RuntimeError("Invalid native frame")
            bench = tool("benchmark", width=320, height=180, frames=10)
            if bench["measured"] != 10 or bench["meanFps"] <= 0:
                raise RuntimeError("Invalid native benchmark")
            original = tool("viewport_capture")
            click("plan")
            plan = tool("viewport_capture")
            click("wire")
            wire = tool("viewport_capture")
            if len({original, plan, wire}) != 3:
                raise RuntimeError("Plan and wireframe must change the preview")
            click("wire")
            click("focus")
            click("new")
            js("document.querySelector('#field-title').value='Patrol'")
            apply()
            if tool("mission_inspect")["objectCount"] != 1:
                raise RuntimeError("Blank mission has extra objects")
            js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Mission').click(); document.querySelector('.pop button').click()")
            js("document.querySelector('#field-starts').value='4'")
            apply()
            wait("document.querySelector('#slot').length===4")
            click("library")
            wait("document.querySelector('#library').classList.contains('active')")
            js("document.querySelector('#search').value='fhum2';document.querySelector('#search').oninput()")
            wait("document.querySelector('#list .row')!=null")
            js("document.querySelector('#list .row').click()")
            driver("POST", "/actions", {"actions": [{"type": "pointer", "id": "mouse", "actions": [
                {"type": "pointerMove", "origin": "viewport", "x": 680, "y": 540, "duration": 80},
                {"type": "pointerDown", "button": 0}, {"type": "pointerUp", "button": 0}]}]})
            wait("document.querySelector('#detail strong').textContent==='fhum2'")
            js("window.changed=document.querySelector('#prop-heading'); changed.value='35';changed.onchange()")
            wait("!changed.isConnected && document.querySelector('#prop-heading').value==='35'")
            assert js("return document.querySelector('#paste').disabled")
            js("""
              window.clipKey=(target,key,shiftKey=false)=>target.dispatchEvent(new KeyboardEvent(
                'keydown',{key,code:'Key'+key,ctrlKey:true,shiftKey,cancelable:true,bubbles:true}))
              window.sourceX=document.querySelector('#prop-x').valueAsNumber
            """)
            assert js("return clipKey(document.querySelector('#prop-heading'),'C')")
            assert not js("return clipKey(document.body,'C')")
            wait("!document.querySelector('#paste').disabled")
            assert js("return clipKey(document.querySelector('#prop-heading'),'V')")
            for count in (6, 7):
                assert not js("return clipKey(document.body,'V')")
                wait(f"document.querySelectorAll('#list button').length==={count}")
                assert js(f"return Math.abs(document.querySelector('#prop-x').valueAsNumber-sourceX-{2*(count-5)})<.001")
            click("plan")
            assert not js("return clipKey(document.body,'V',true)")
            wait("document.querySelectorAll('#list button').length===8")
            assert js("return document.querySelector('#prop-heading').value==='35'")
            for count in (7, 6, 5):
                click("undo")
                wait(f"document.querySelectorAll('#list button').length==={count}")
            click("focus")
            click("duplicate")
            wait("document.querySelectorAll('#list button').length===6")
            click("undo")
            wait("document.querySelectorAll('#list button').length===5")
            click("redo")
            wait("document.querySelectorAll('#list button').length===6")
            click("script")
            wait("!!document.querySelector('dialog textarea')")
            assert js("""
                const dialog=document.querySelector('dialog[open]')
                const field=dialog.querySelector('textarea')
                field.value='; Patrol'
                field.dispatchEvent(new Event('input',{bubbles:true}))
                const height=field.offsetHeight
                dialog.querySelector('[data-size=maximize]').click()
                if(field.offsetHeight<=height||dialog.offsetWidth!==innerWidth)return false
                dialog.querySelector('h2').dispatchEvent(new MouseEvent('dblclick'))
                if(field.offsetHeight!==height||dialog.classList.contains('maximized'))return false
                const button=dialog.querySelector('h2 .window-close')
                const box=button.getBoundingClientRect()
                const title=button.parentElement.getBoundingClientRect()
                if(button.type!=='button'||button.getAttribute('aria-label')!=='Close'||
                   button.textContent||box.width<16||title.right-box.right>8)return false
                let prompted=false
                const confirm=window.confirm
                window.confirm=()=>{prompted=true;return false}
                try { button.click() } finally { window.confirm=confirm }
                return prompted && dialog.open && field.value==='; Patrol'
            """)
            js("document.querySelector('dialog form').requestSubmit()")
            wait("!document.querySelector('dialog[open]')")
            for name in ("events", "zones"):
                if name == "zones":
                    js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Mission').click();document.querySelectorAll('.pop button')[2].click()")
                else:
                    click(name)
                wait("!!document.querySelector('dialog form')")
                screenshot(name)
                js("document.querySelector('dialog form').requestSubmit()")
                wait("!document.querySelector('dialog[open]')")
            click("save")
            js("document.querySelector('#field-name').value='patrol'")
            apply()
            click("open")
            js("document.querySelector('#field-name').value='patrol'")
            apply()
            doc = app.mission.load(game, path / "workspace/patrol/mission.bms")
            if (doc.title, len(doc.objects), doc.wac, len(doc.areas), doc.objects[0].heading) != (
                    "Patrol", 6, "; Patrol", 1, 35):
                raise RuntimeError("Saved document differs from edits")
            if tool("mission_inspect")["starts"] != 4:
                raise RuntimeError("Incorrect start count")
            tool("mission_open", code="TS01")
            wait("document.querySelector('#mission b').textContent==='TS01'")
            screenshot("TeamSabre")
            click("events")
            wait("!!document.querySelector('dialog form')")
            screenshot("TeamEvents")
            print("Origin checks, project creation, placement, editing, undo, redo, save and reload passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())

"""Scene tool integration on a disposable BH01 copy."""
import base64
from pathlib import Path
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor import test_browser


def run(root, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        with test_browser.editor(root, tmp) as (url, tool), test_browser.browser(tmp, 1440, 900) as request:
            request("POST", "/url", {"url": url})

            def js(script, *args):
                return request("POST", "/execute/sync", {"script": script, "args": args})

            def wait(expr):
                for _ in range(200):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" failed "+js("return document.body.innerText.slice(-700)"))

            def button(label):
                js("Array.from(document.querySelectorAll('button')).find(b=>b.offsetWidth && "
                   "b.innerText.trim()===arguments[0]).click()", label)

            def menu(label, item):
                js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent===arguments[0]).click()", label)
                js("Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith(arguments[0])).click()", item)

            def capture(name):
                (output/(name+'.png')).write_bytes(base64.b64decode(request("GET", "/screenshot")))

            wait("document.body.dataset.ready==='yes'")
            menu("Scene", "Scene tools")
            wait("!!document.querySelector('#scene-tools [name=item] option')")

            js("document.querySelector('#scene-tools [data-size=minimize]').click()")
            assert js("return document.querySelector('#scene-body').hidden && document.querySelector('#scene-guides').hidden")
            js("document.querySelector('#tools #focus').click()")
            js("document.querySelector('#scene-tools h2').dispatchEvent(new MouseEvent('dblclick'))")
            assert js("return !document.querySelector('#scene-body').hidden && !document.querySelector('#scene-guides').hidden")

            def action(key):
                js("document.querySelector('#scene-tools [data-action='+arguments[0]+']').click()", key)

            def set_field(key, value):
                js("const f=document.querySelector('#scene-tools [name='+arguments[0]+']');"
                   "f.value=arguments[1];f.dispatchEvent(new Event('input'))", key, value)

            def drag(start, end):
                def move(point):
                    return dict(type="pointerMove", origin="viewport", x=point[0], y=point[1], duration=100)
                request("POST", "/actions", {"actions": [{"type":"pointer","id":"mouse","actions":[
                    move(start), {"type":"pointerDown","button":0}, move(end), {"type":"pointerUp","button":0}]}]})

            def commit(key):
                before=tool("editor_status")["revision"]
                action(key)
                for _ in range(100):
                    time.sleep(.1)
                    if tool("editor_status")["revision"]>before:
                        time.sleep(.5)
                        return
                raise RuntimeError(js("return document.querySelector('#scene-tools p').textContent"))

            drag((490,395),(1050,665))
            assert int(js("return document.querySelector('#scene-tools strong').textContent.split(' ')[0]"))>1
            action("clear")
            set_field("search", "fhum50")
            wait("document.querySelectorAll('.scene-tree input').length>=2")
            js("for(const c of [...document.querySelectorAll('.scene-tree input')].slice(0,2))c.click()")
            before = tool("mission_inspect")["objectCount"]
            js("document.getElementById('copy').click()")
            wait("!document.getElementById('paste').disabled")
            js("document.getElementById('paste').click()")
            wait("document.getElementById('notice').textContent==='Pasted 2 objects'")
            assert tool("mission_inspect")["objectCount"] == before+2
            assert js("return document.querySelector('#scene-tools strong').textContent==='2 selected'")
            commit("undo")
            assert tool("mission_inspect")["objectCount"] == before
            js("for(const c of [...document.querySelectorAll('.scene-tree input')].slice(0,2))c.click()")
            set_field("name", "Escort")
            commit("save")
            set_field("angle", 45)
            set_field("scale", 1.4)
            set_field("x", 5)
            commit("duplicate")
            commit("undo")
            action("path")
            set_field("filter", "fence")
            assert js("return !!document.querySelector('#scene-tools [name=item] option')")
            for p in [(703,827),(884,737),(1064,709)]:
                drag(p,p)
            capture("Scene")
            commit("build")
            commit("undo")
            print("Box select, tree, formation, compound, polyline and undo passed.")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

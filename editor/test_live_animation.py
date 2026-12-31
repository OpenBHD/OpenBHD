"""Use the installed BH01 Humvee to verify the editor timeline and project library."""
import base64
import json
from pathlib import Path
import sys
import tempfile
import time

if __package__:
    from . import test_browser
else:
    import test_browser


def run(root, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        with test_browser.editor(root, tmp) as (url, tool), test_browser.browser(tmp, 1440, 960) as request:
            request("POST", "/url", {"url": url})

            def js(script, *args):
                return request("POST", "/execute/sync", {"script": script, "args": args})

            def wait(expr):
                for _ in range(120):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" failed "+js("return document.body.innerText.slice(-700)"))

            def menu(label, item):
                js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent===arguments[0]).click()", label)
                js("Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith(arguments[0])).click()", item)

            wait("document.body.dataset.ready==='yes'")
            menu("Assets","Animation editor")
            wait("!!document.querySelector('.animation [name=type] option')")
            js("""
            window.anim=n=>document.querySelector('dialog.animation [name="'+n+'"]')
            window.setAnim=(n,v)=>{anim(n).value=v;anim(n).onchange()}
            """)
            js("""
            setAnim('type',1276)
            setAnim('ease','smooth')
            setAnim('frame',30);setAnim('rz',35);setAnim('ease','smooth')
            setAnim('frame',60);setAnim('rz',0)
            anim('name').value='Turn'
            anim('save').click()
            """)
            wait("anim('files').value==='Turn'")
            js("anim('close').click()")
            wait("!document.querySelector('.animation')")
            assert tool("editor_status")["dirty"]
            menu("Assets","Animation editor")
            wait("!!anim('open')")
            js("anim('open').click()")
            wait("anim('keys').length===3")
            js("setAnim('frame',15)")
            assert js("return +anim('rz').value") == 17.5
            assert js("return +anim('type').value") == 1276
            js("document.querySelector('.animation .screen canvas').dispatchEvent(new WheelEvent('wheel',{deltaY:-550}))")
            time.sleep(.5)
            (output/'Animation.png').write_bytes(base64.b64decode(request("GET", "/screenshot")))
            js("anim('close').click()")
            menu("File","Save project")
            js("document.querySelector('#field-name').value='Trial';document.querySelector('#apply').click()")
            wait("!document.querySelector('dialog')")
            track = json.loads((tmp/'workspace/Trial/mission.studio').read_text())['animations']['Turn']
            assert track["type"] == 1276 and track["keys"][1]["rz"] == 35
            print("BH01 Humvee timeline, save, reopen, interpolate and project persistence passed")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

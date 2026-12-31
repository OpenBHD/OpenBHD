"""Interact with native frame traces in the browser and through MCP."""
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
            result = tool("benchmark", width=320, height=180, frames=10)
            assert result["passesMs"]["ground"]["mean"] > 0
            assert result["budgets"][1]["fps"] == 60
            menu("Tools","Benchmark")
            wait("!!document.querySelector('#benchTitle')")
            js("document.querySelector('dialog input[name=frames]').value=120;"
               "document.querySelector('dialog input[name=enhanced]').checked=true;"
               "document.querySelector('dialog form').requestSubmit()")
            wait("!!document.querySelector('dialog table')")
            capture("Frame")
            js("const mode=document.querySelector('.bench-controls select');"
               "mode.value='scene';mode.onchange()")
            assert js("return document.querySelector('dialog table').tBodies[0].rows.length")==7
            capture("Profiler")
            js("document.querySelector('dialog canvas').dispatchEvent("
               "new KeyboardEvent('keydown',{key:'Home'}))")
            wait("document.querySelector('dialog canvas').getAttribute('aria-valuenow')==='1'")
            js("const target=document.querySelectorAll('.bench-controls select')[1];"
               "target.value='30';target.onchange()")
            wait("document.querySelector('.bench-controls span').textContent.includes('33.33')")
            button("Slowest")
            button("Set baseline")
            wait("document.querySelectorAll('dialog section > table').length===1")
            print("Native render pass profile, MCP, frame selector, budget and baseline passed.")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())

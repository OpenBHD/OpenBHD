"""Browser integration for terrain, camera cues, markers and persistent preferences."""
import base64
from pathlib import Path
import sys
import tempfile
import time
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from editor import extensions, mission, test_browser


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

            def place(x,y):
                revision=tool('editor_status')['revision']
                request("POST", "/actions", {"actions": [{"type":"pointer","id":"mouse","actions":[
                    {"type":"pointerMove","origin":"viewport","x":x,"y":y,"duration":150},
                    {"type":"pointerDown","button":0},{"type":"pointerUp","button":0}]}]})
                for _ in range(100):
                    time.sleep(.1)
                    if tool('editor_status')['revision']>revision:
                        time.sleep(.4)
                        return
                raise RuntimeError("No edit at cursor "+js("return document.querySelector('#notice').textContent"))

            wait("document.body.dataset.ready==='yes'")
            capture("Classic")
            menu("Tools","Preferences")
            js("const b=document.getElementById('pref-theme');b.value='dark';b.onchange()")
            button("Apply")
            wait("!document.querySelector('dialog')")
            capture("Dark")
            menu("Tools","Terrain and water")
            js("document.querySelector('#brush-amount').value=6; document.querySelector('#brush-radius').value=12")
            place(740,620)
            capture("Brush")
            menu("Edit","Undo")
            wait("!document.querySelector('#redo').disabled")
            menu("Edit","Redo")
            wait("document.querySelector('#redo').disabled")
            menu("Edit","Undo")
            wait("!document.querySelector('#redo').disabled")
            js("const p=document.querySelector('#brush-tool');p.value='Texture';p.onchange();"
               "document.querySelector('#brush-amount').value=1;document.querySelector('#brush-radius').value=7;"
               "document.querySelector('#brush-material').value='Grass'")
            button("Use preset")
            wait("!document.querySelector('.terrain-actions button:last-child').disabled")
            place(1080,535)
            place(1050,580)
            assert tool("terrain_read")["repeats"] == [8,0,0]
            capture("Ground")
            menu("Edit","Undo")
            wait("!document.querySelector('#redo').disabled")
            menu("Edit","Redo")
            wait("document.querySelector('#redo').disabled")
            js("document.querySelector('#brush-level').value=18.5")
            button("Set water level")
            time.sleep(.5)
            js("document.querySelector('#sculpt .window-close').click()")
            menu("Tools","Markers")
            button("Place")
            place(820,510)
            if tool('mission_inspect')['starts']!=2:
                raise RuntimeError("New spawn was not added")
            menu("Tools","Markers")
            js("const s=document.querySelector('#field-kind');s.selectedIndex=1;s.onchange()")
            button("Place")
            place(740,590)
            place(785,560)
            js("document.body.dispatchEvent(new KeyboardEvent('keydown',{bubbles:true,key:'Escape',code:'Escape'}))")
            menu("Mission","Cinematics")
            wait("!!document.querySelector('.cinematics')")
            button("Add camera")
            with wave.open(str(tmp/'silence.wav'),'wb') as stream:
                stream.setparams((1,2,16000,0,'NONE',''))
                stream.writeframes(bytes(3200))
            file = js("return document.querySelector('.cinematics input[type=file]')")
            request("POST","/element/"+next(iter(file.values()))+"/value",{"text":str(tmp/'silence.wav')})
            wait("document.querySelector('.cinematics').innerText.includes('Imported silence.wav')")
            capture('Cinematic')
            button("Apply")
            wait("!document.querySelector('dialog')")
            menu("File","Save project")
            js("document.querySelector('#field-name').value='Trial'")
            js("document.querySelector('#apply').click()")
            wait("!document.querySelector('dialog')")
            path=tmp/"workspace/Trial/mission.bms"
            doc=mission.load(root,path)
            land, film, voices=extensions.read(path)
            layers, samples = extensions.unpack_land(land)
            assert layers[0][0]==8 and any(w==255 for _,_,w in samples.values())
            assert len(land)>120 and len(voices)==1
            assert extensions.decode(film)['intro'][0]['voice']=='silence.wav'
            assert len(doc.objects)==len(mission.load(root,'BH01').objects)+3
            assert tool('benchmark',width=320,height=180,frames=10)['waterMetres']==18.5
            menu("Tools","Benchmark")
            wait("!!document.querySelector('#benchTitle')")
            js("document.querySelector('dialog input[name=frames]').value=15;document.querySelector('dialog form').requestSubmit()")
            wait("!!document.querySelector('dialog table')")
            capture('Benchmark')
            print("Dark mode, brush, undo, water, markers, WAV import, shots and native benchmark passed.")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

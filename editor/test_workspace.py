"""Exercise two independent cameras, map, docking and separate tools windows."""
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

            wait("document.body.dataset.ready==='yes'")
            menu("Tools","Appearance")
            button("Graphite")
            wait("document.documentElement.dataset.skin==='modern'")
            capture("Graphite")
            button("Cancel")
            wait("document.documentElement.dataset.skin==='classic'")
            menu("Tools","Appearance")
            button("Maritime")
            js("""
                const d=document.querySelector('.appearance')
                const name=d.querySelector('input:not([type])')
                name.value='Custom blue'
                name.oninput()
                const accent=d.querySelectorAll('input[type=color]')[2]
                accent.value='#1e2a39'
                accent.oninput()
            """)
            assert js("return document.querySelector('.appearance .buttons button:last-child').disabled")
            js("""
                const d=document.querySelector('.appearance')
                const accent=d.querySelectorAll('input[type=color]')[2]
                accent.value='#86edcc'
                accent.oninput()
                d.querySelector('input[type=checkbox]').click()
            """)
            button("Save and apply")
            wait("!document.querySelector('dialog')")
            request("POST","/refresh",{})
            wait("document.body.dataset.ready==='yes' && document.documentElement.dataset.density==='compact'")
            assert js("return document.documentElement.style.getPropertyValue('--skin-accent')==='#86edcc'")
            capture("Custom")
            menu("Window","Separate tools")
            wait("!document.querySelector('#browser')")
            js("import('/workspace.js').then(w=>window.toolsPanel=w.element('browser').ownerDocument)")
            wait("window.toolsPanel?.documentElement.style.getPropertyValue('--skin-accent')==='#86edcc'")
            menu("Tools","Appearance")
            button("Woodland")
            wait("window.toolsPanel.documentElement.style.getPropertyValue('--skin-accent')==='#b8d482'")
            button("Cancel")
            wait("window.toolsPanel.documentElement.style.getPropertyValue('--skin-accent')==='#86edcc'")
            menu("Window","Separate tools")
            wait("!!document.querySelector('#browser')")
            menu("Tools","Appearance")
            button("Remove")
            button("Cancel")
            wait("!document.querySelector('dialog')")
            menu("Tools","Appearance")
            button("Custom blue")
            js("""
              const create=URL.createObjectURL
              URL.createObjectURL=blob=>{
                blob.text().then(text=>window.exported=text)
                URL.createObjectURL=create
                return create(blob)
              }
              const click=HTMLAnchorElement.prototype.click
              HTMLAnchorElement.prototype.click=function(){
                HTMLAnchorElement.prototype.click=click
                if(!this.download)throw Error('Expected theme download')
              }
            """)
            button("Export...")
            wait("!!window.exported")
            js("""
                const file=document.querySelector('.appearance input[type=file]')
                const transfer=new DataTransfer()
                transfer.items.add(new File([window.exported],'custom.json'))
                file.files=transfer.files
                file.onchange()
            """)
            wait("document.querySelector('.appearance input:not([type])').value==='Custom blue 2'")
            button("Reset")
            button("Apply")
            wait("!document.querySelector('dialog') && document.documentElement.dataset.skin==='classic'")

            def shortcut(code):
                js("document.body.dispatchEvent(new KeyboardEvent('keydown',{code:arguments[0],ctrlKey:true,bubbles:true}))", code)

            shortcut("KeyK")
            wait("document.activeElement.matches('.find-command input')")
            def search(text):
                js("const q=document.querySelector('.find-command input'); q.value=arguments[0]; q.oninput()", text)

            search("paste")
            assert js("return document.querySelector('.find-command .buttons button').disabled")
            search("no such command")
            assert js("return document.querySelector('.find-command select').length===0")
            search("view")
            capture("Commands")
            search("show grid")
            js("window.wasGrid=document.getElementById('grid').checked;document.activeElement.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true}))")
            wait("!document.querySelector('.find-command') && document.getElementById('grid').checked!==wasGrid")
            menu("View","Show grid")
            shortcut("KeyF")
            wait("document.activeElement.id==='search'")
            js("const q=document.activeElement;q.value='hum';q.oninput();q.dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowDown',bubbles:true}))")
            wait("document.activeElement.matches('#list .row:first-child')")
            js("document.activeElement.dispatchEvent(new KeyboardEvent('keydown',{key:'Escape',bubbles:true}))")
            wait("document.activeElement.id==='search'")
            js("document.getElementById('infoTab').click()")
            menu("Tools","Preferences")
            js("const b=document.getElementById('pref-theme');b.value='dark';b.onchange()")
            button("Apply")
            wait("!document.querySelector('dialog')")
            menu("Camera","Save position 1")
            menu("Window","Mission map")
            wait("document.querySelector('#missionMap').width>320")
            js("document.querySelector('#routes').click()")
            time.sleep(.5)
            capture("Map")
            js("document.querySelector('#routes').click()")
            menu("Window","Dual cameras")
            wait("document.querySelector('#cameraB').width>320")
            menu("Window","Toggle minimap")
            wait("document.querySelector('#mini').width===176")
            js("document.querySelector('#swap').click()")
            time.sleep(.6)
            capture("Dual")
            menu("Camera","Recall position 1")
            menu("Window","Move tools")
            menu("Window","Split direction")
            wait("document.querySelector('#browser').getBoundingClientRect().x>900")
            menu("Window","Separate tools")
            wait("!document.querySelector('#browser')")
            assert len(request('GET','/window/handles'))==2
            menu("Window","Separate tools")
            wait("!!document.querySelector('#prop-x')")
            menu("Window","Separate view")
            wait("!document.querySelector('#other')")
            menu("Window","Reset layout")
            wait("document.querySelector('#other').hidden && !!document.querySelector('#prop-x')")
            menu("Assets","Sound editor")
            wait("!!document.querySelector('dialog [data-save]')")
            audio = tmp / 'radio.wav'
            with wave.open(str(audio), 'wb') as wav:
                wav.setparams((1, 2, 16000, 0, "NONE", ""))
                wav.writeframes(bytes(32000))
            field = js("return document.querySelector('dialog.sound input[type=file]')")
            request("POST", "/element/"+next(iter(field.values()))+"/value", {"text": str(audio)})
            wait("!document.querySelector('dialog.sound [data-save]').disabled")
            js("document.querySelector('dialog.sound [data-save]').click()")
            wait("document.querySelector('dialog.sound select').value==='radio.wav'")
            capture("Sound")
            js("""
                const d=document.querySelector('dialog.sound')
                window.oldWidth=d.offsetWidth
                window.oldHeight=d.querySelector('canvas').offsetHeight
                d.querySelector('[data-size=maximize]').click()
            """)
            wait("document.querySelector('dialog.sound').offsetWidth===innerWidth && document.querySelector('dialog.sound canvas').offsetHeight>oldHeight")
            capture("SoundMaximized")
            js("document.querySelector('dialog.sound [data-size=restore]').click()")
            wait("document.querySelector('dialog.sound').offsetWidth===oldWidth && document.querySelector('dialog.sound canvas').offsetHeight===oldHeight")
            assert js("return document.querySelector('dialog.sound select').value==='radio.wav'")
            js("document.querySelector('dialog h2 .window-close').click()")
            print('Map, dual cameras, bookmarks, layout, separate windows and sound dialog passed.')


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

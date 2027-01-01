"""Isolated browser checks with generated preview geometry and a temporary project."""
import base64
from functools import partial
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
import json
from pathlib import Path
import shutil
import tempfile
import threading

if __package__:
    from . import studio, test_browser
else:
    import studio, test_browser


class Local(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def run():
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        web = Path(__file__).with_name("web")
        for file in ("titlebar.js", "classic.css", "asset_mesh.js", "asset_pbr.js", "animation.js", "animation_math.js", "animation.css", "style.css"):
            shutil.copyfile(web / file, root / file)
        (root / "index.html").write_text('<link rel="stylesheet" href="style.css">'
                                         '<link rel="stylesheet" href="animation.css"><link rel="stylesheet" href="classic.css"><body></body>')
        with ThreadingHTTPServer(("127.0.0.1", 0), partial(Local, directory=name)) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                with test_browser.browser(root, 1280, 820) as request:
                    request("POST", "/url", {"url": "http://127.0.0.1:%d" % server.server_port})
                    result = request("POST", "/execute/async", {"script": SCRIPT, "args": []})
            finally:
                server.shutdown()
        if "error" in result:
            raise RuntimeError(result["error"])
        track = result["track"]
        assert len(track["keys"]) == 3 and result["mid"] == 45
        assert result["advanced"] and result["first"] != result["last"]
        for frame in ("first", "last"):
            png = base64.b64decode(result[frame].split(",")[1])
            assert png[:8] == b"\x89PNG\r\n\x1a\n" and int.from_bytes(png[16:20], "big") == 960
        (root / "mission.studio").write_bytes(studio.encode({"test": studio.encode_track(track)}, {}))
        assert json.loads(studio.read(root)[0]["test"]) == track
        print("Animation transforms, history, playback, PNG capture and project track round trip passed")


SCRIPT = """
const done=arguments[0]
;(async()=>{
 const {animation,animationCapture}=await import('/animation.js')
 const {model,sample}=await import('/animation_math.js')
 const data=new Float32Array([0,0,0,0,0,-1,0xff0000,1,1,0,0,0,0,-1,0xff0000,1,0,0,1,0,0,-1,0xff0000,1,
  0,0,0,0,0,0,0xffffff,1,0,1,0,0,0,0,0xffffff,1,0,0,1,0,0,0,0xffffff,1])
 const view={objects:[{type:1,name:'Test'}],selected:0,mesh:new Map([[1,{data}]]),tiles:[new Uint8Array(65536).fill(255)]}
 let track
 const api=async(op,args)=>{
  if(op==='animation_read')return track
  track=args.track
  return {animations:['test']}
 }
 await animation({animations:[]},view,api)
 const el=n=>document.querySelector('[name="'+n+'"]')
 const set=(n,v)=>{el(n).value=v;el(n).onchange()}
 const click=n=>el(n).click()
 el('name').value='test'
 click('end');set('rz',90)
 set('frame',30)
 const mid=+el('rz').value
 click('copy');set('group','1');click('paste')
 el('target').value=40;click('move')
 if(+el('frame').value!==40)throw Error('Move')
 click('delete');click('undo');click('redo');click('undo')
 click('first');click('play')
 await new Promise(resolve=>setTimeout(resolve,350))
 const advanced=+el('frame').value>0
 click('play');click('save')
 await new Promise(resolve=>setTimeout(resolve,10))
 click('close')
 await animation({animations:['test']},view,api,'test')
 const first=animationCapture(view,track,0),last=animationCapture(view,track,60)
 const pose=model(view,1).at(track,0)
 if(pose[0]!==0||pose[8]!==1||pose[24]===0||data[24]!==0)throw Error('Local pose affected other groups')
 track.keys[0].ease='hold'
 if(sample(track.keys,'all',30).rz!==0)throw Error('Hold')
 track.keys[0].ease='smooth'
 if(sample(track.keys,'all',15).rz!==14.0625)throw Error('Smooth')
 done({track,mid,advanced,first,last})
})().catch(e=>done({error:e.message+' '+e.stack}))
"""


if __name__ == "__main__":
    run()

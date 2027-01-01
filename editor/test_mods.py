"""Check dependency pinning, conflict handling, private assets and a playable ZIP."""
import base64
from pathlib import Path
import sys
import tempfile
import time
import struct
import zlib
import zipfile

import test_browser


def png():
    def chunk(k,data):
        return struct.pack(">I",len(data))+k+data+struct.pack(">I",zlib.crc32(k+data))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b'IHDR',struct.pack(">IIBBBBB",2,2,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress((b'\0'+bytes([217,126,39,87,92,53]))*2))+chunk(b'IEND',b''))


def run(root,output):
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        with test_browser.editor(root,tmp) as (url,tool), test_browser.browser(tmp,1440,900) as request:
            request("POST","/url",{"url":url})

            def js(script):
                return request("POST","/execute/sync",{"script":script,"args":[]})

            def wait(expr):
                for _ in range(180):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" "+js("return document.body.innerText.slice(-350)"))

            def reject(name,problem,**args):
                try:
                    tool(name,**args)
                except RuntimeError as exc:
                    assert problem in str(exc),str(exc)
                else:
                    raise AssertionError("expected rejection: "+problem)

            wait("document.body.dataset.ready==='yes'")
            tool("asset_add",name="sand.png",data=base64.b64encode(png()).decode())
            cfg=dict(version="1.2.0",enabled=True,dependencies=[],
                     overrides=[dict(type=1276,model="",texture="sand.png")])
            tool("mod_set",**cfg)
            assert tool("mod_check")["compiledBytes"]>12
            tool("mission_save",name="Desert")
            reject("mod_check","cycle",config=dict(cfg,dependencies=[dict(name="Desert",version="1.2.0")]))
            tool("mission_open",code="BH01")
            tool("model_copy",type=1276,output="body.glb")
            tool("material_export",name="body.glb",output="truck.glb",metallic=.6,roughness=.35)
            base=dict(cfg,dependencies=[dict(name="Desert",version="1.2.0")],
                      overrides=[dict(type=1276,model="truck.glb",texture="")])
            reject("mod_check","requires",config=dict(base,dependencies=[dict(name="Desert",version="1.1.0")]))
            reject("mod_check","Missing dependency",config=dict(base,dependencies=[dict(name="Motor",version="1.0.0")]))
            tool("mod_set",**base)
            report=tool("mod_check")
            assert report["notes"] and report["compiledBytes"]>10000,report
            reject("mod_package","Save")
            tool("mission_save",name="Escort")
            tool("project_open",name="Escort")
            assert tool("mod_info")["config"]==base
            path=tmp/"workspace"/tool("mod_package")["file"]
            reject("mod_package","exists")
            with zipfile.ZipFile(path) as z:
                assert z.testzip() is None
                files={n.split('/')[-1] for n in z.namelist()}
                assert files=={'mission.bms','mission.wac','mission.cine','mission.land','mission.models','manifest.json','Play.txt'},files
                assert len(z.read('Escort/mission.models'))==report["compiledBytes"]
                if len(sys.argv)>3:
                    z.extractall(sys.argv[3])
            wait("document.querySelector('#mission b')?.textContent==='BH01'")
            time.sleep(.7)
            js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Assets').click()")
            js("Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith('Mod manager')).click()")
            wait("!!document.querySelector('.modManager [name=check]')")
            js("document.querySelector('.modManager [name=check]').click()")
            wait("document.querySelector('.modManager output').textContent.includes('active types')")
            (output/"ModManager.png").write_bytes(base64.b64decode(request("GET","/screenshot")))
            js("document.querySelector('.modManager .window-close').click()")
            watch=tool("debug_start",start=1)
            assert watch['tick']==0
            row=tool("debug_step",ticks=300,event=8,breakpoint=8,ssn=4)
            assert row["breakpoint"]==8 and row["tick"]<300 and row["watched"]["ssn"]==4, row
            assert tool("debug_capture").startswith(b"\x89PNG")
            tool("debug_stop")
            tool("scene_edit",action="save",name="Column",ssns=[4,9])
            tool("scene_edit",action="stamp",name="Column",x=1555,y=-200,z=31)
            tool("mission_save",name="Convoy")
            tool("project_open",name="Convoy")
            assert tool("scene_groups")["groups"]["Column"]==2
            print("Mod dependency, conflict, packaging, debug breakpoint, capture, compound and reopen passed")


if __name__=="__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

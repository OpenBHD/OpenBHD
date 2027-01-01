"""Exercise a standard first run and a real MCP project from an empty workspace."""
import base64
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import test_browser
from test_mcp import PNG


def run(root, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        with test_browser.browser(tmp,1440,900) as request:
            def js(script):
                return request("POST","/execute/sync",{"script":script,"args":[]})

            def wait(expr):
                for _ in range(150):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" "+js("return document.body.innerText.slice(-350)"))

            def capture(name):
                time.sleep(.25)
                (output/(name+'.png')).write_bytes(base64.b64decode(request("GET","/screenshot")))

            cmd=[sys.executable,"-B",str(Path(__file__).with_name("editor.py")),str(root),
                 "--workspace",str(tmp/"workspace"),"--no-browser"]
            proc=subprocess.Popen(cmd,stderr=subprocess.PIPE)
            try:
                url=proc.stderr.readline().decode().strip()
                request("POST","/url",{"url":url})
                wait("!!document.querySelector('dialog.learn[open]')")
                capture("Welcome")
                js("document.querySelector('dialog.learn button:not(.window-close)').click()")
                wait("!!document.querySelector('#plan.guided')")
                js("document.querySelector('#plan').click(); document.querySelector('#coach button:last-child').click()")
                wait("!!document.querySelector('#focus.guided')")
                capture("Tutorial")
                js("document.querySelector('#coach button').click()")
                time.sleep(.4)
                guide=json.loads((tmp/'workspace/.editor-settings.json').read_bytes())["guide"]
                assert guide["seen"] and guide["step"]==1
                request("POST","/refresh",{})
                wait("document.body.dataset.ready==='yes'")
                time.sleep(.4)
                assert js("return !document.querySelector('dialog')")
                js("document.querySelector('#menu button:last-child').click();document.querySelector('.pop button').click()")
                wait("document.querySelector('dialog.learn button:not(.window-close)')?.textContent==='Resume lesson'")
                js("document.querySelector('dialog.learn h2 .window-close').click()")
                wait("!document.querySelector('dialog.learn')")
            finally:
                test_browser.stop(proc)
            print("First run, tutorial, pause, reload and resume passed",flush=True)
            with test_browser.editor(root,tmp) as (url,tool):
                request("POST","/url",{"url":url})
                wait("document.body.dataset.ready==='yes'")
                assert tool("mission_settings",title="Patrol")["title"]=="Patrol"
                assert tool("map_capture").startswith(b"\x89PNG")
                assert tool("lighting_capture",sky="Sunrise") != tool("lighting_capture",sky="Moonlight")
                tool("model_copy",type=1276,output="humvee.glb")
                assert tool("model_inspect",name="humvee.glb")["triangles"]>100
                model=b"v 0 0 0\nv 2 0 0\nv 0 1 2\nf 1 2 3\n"
                for name,data in [('plate.obj',model),('map.png',PNG)]:
                    tool("asset_add",name=name,data=base64.b64encode(data).decode())
                assert tool("texture_capture",name="map.png")==PNG
                assert tool("model_inspect",name="plate.obj")['triangles']==1
                tool("material_export",name="plate.obj",output="metal.glb",metallic=.78,roughness=.3,baseMap="map.png")
                m=tool("model_inspect",name="metal.glb")["materials"][0]
                assert abs(m["metallic"]-.78)<.001 and "baseMap" in m["maps"]
                assert tool("model_capture",name="metal.glb").startswith(b"\x89PNG")
                key=dict(group="all",frame=0,ease="smooth",x=0,y=0,z=0,rx=0,ry=0,rz=0,scale=1)
                track=dict(type=1276,version=1,frames=30,fps=30,loop=False,keys=[key,dict(key,frame=30,rz=90)])
                tool("animation_save",name="turn",track=track)
                assert tool("animation_capture",name="turn",frame=15)!=tool("animation_capture",name="turn",frame=0)
                tool("terrain_edit",samples=[dict(x=1576,y=-240,height=31.5,color=-1)],water=10.25)
                tool("marker_place",kind="waypoint",x=1577,y=-240,z=30,route=120)
                tool("mission_save",name="Review")
                tool("mission_open",code="BH02")
                assert not tool("asset_list")["assets"]
                tool("project_open",name="Review")
                assert tool("animation_read",name="turn")==track
                assert tool("terrain_read")["samples"][0]["height"]==31.5
                assert base64.b64decode(tool("asset_read",name="metal.glb")["data"])[:4]==b"glTF"
                tool("asset_remove",name="metal.glb")
                tool("history_undo")
                assert "metal.glb" in tool("asset_list")["assets"]
                print("MCP PBR conversion, image capture, animation, terrain, marker, undo and reopen passed")


if __name__=="__main__":
    run(Path(sys.argv[1]).resolve(),Path(sys.argv[2]).resolve())

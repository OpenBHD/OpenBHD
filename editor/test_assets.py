"""Exercise the model editor against a temporary BH01 session."""
import base64
from pathlib import Path
import sys
import tempfile
import time
import test_browser


def run(game, screenshot):
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        with test_browser.editor(game, tmp) as (url, tool), test_browser.browser(tmp, 1440, 900) as request:
            request("POST", "/url", {"url": url})

            def js(script):
                return request("POST", "/execute/sync", {"script": script, "args": []})

            def wait(expr):
                for _ in range(180):
                    if js("return "+expr):
                        return
                    time.sleep(.1)
                raise RuntimeError(expr+" failed "+js("return document.body.innerText.slice(-500)"))

            wait("document.body.dataset.ready==='yes'")
            revision = tool('editor_status')['revision']
            js("Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Assets').click()")
            js("Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith('Model viewer')).click()")
            wait("document.querySelector('dialog.assets .stats')?.textContent.includes('triangles')")
            prefix = "const get=k=>document.querySelector('dialog.assets [name='+k+']');"
            js(prefix+"""
              const list=get('object')
              const vehicle=Array.from(list.options).find(o=>o.value==='1276'||/fhum50/i.test(o.textContent))
              if(vehicle){list.value=vehicle.value;list.onchange()}
              get('uv').click()
            """)
            time.sleep(.5)
            screenshot.write_bytes(base64.b64decode(request("GET", "/screenshot")))
            assert js(prefix+"""
              const image=()=>document.querySelector('.assets .model').toDataURL()
              const original=image()
              get('wire').click()
              const wire=image()
              get('wire').click()
              get('z').value=2
              get('transform').click()
              const scaled=image()
              get('undo').click()
              return original!==wire && original!==scaled && image()===original
            """)
            assert js(prefix+"""
              const image=()=>document.querySelector('.assets .paint canvas').toDataURL()
              const original=image()
              get('flip').click()
              const flipped=image()
              get('undo').click()
              return flipped!==original && image()===original
            """)
            js(prefix+"get('redo').click();get('undo').click();get('apply').click();get('glb').click()")
            wait("document.querySelectorAll('dialog.assets').length===2")
            time.sleep(.3)
            screenshot.with_name('PBR.png').write_bytes(base64.b64decode(request('GET','/screenshot')))
            js("document.querySelectorAll('dialog.assets').forEach(d=>d.close())")
            wait("!document.querySelector('dialog.assets')")
            assert tool('editor_status')['revision']==revision
            js("""import('/asset_mesh.js').then(({obj,parseOBJ})=>{
               const sample='v 0 0 0\\nv 1 0 0\\nv 0 1 0\\nf -3 -2 -1'
               const a=parseOBJ(sample,8,[8])
               const b=parseOBJ(obj(a),8,[8])
               window.roundtrip=a.length===24&&a.toString()===b.toString()
            })""")
            wait("window.roundtrip")
            js("""(async()=>{
              const {openAsset,captureAsset,editAsset}=await import('/assets.js')
              const {importAsset}=await import('/asset_import.js')
              const bytes=s=>new TextEncoder().encode(s).buffer
              const obj=bytes('v -1 0 0\\nv 1 0 0\\nv 0 0 2\\nf 1 2 3')
              const stl=bytes('solid t\\nvertex 0 0 0\\nvertex 1 0 0\\nvertex 0 0 1')
              const ply=bytes(['ply','format ascii 1.0','element vertex 3','property float x',
                'property float y','property float z','element face 1','property list uchar int vertex_indices',
                'end_header','0 0 0','1 0 0','0 0 1','3 0 1 2'].join('\\n'))
              for(const [a,n] of [[obj,'a.obj'],[stl,'a.stl'],[ply,'a.ply']]){
                if((await importAsset(a,n)).data.length!==24)throw Error(n)
              }
              const bin=new Float32Array([-1,0,0,1,0,0,0,2,0,0,0,1,0,0,1,0,0,1,0,0,1,0,0,1])
              const b=new Uint8Array(102)
              b.set(new Uint8Array(bin.buffer));b.set([0,0,1,0,2,0],96)
              const gltf={asset:{version:'2.0'},buffers:[{byteLength:102,uri:'data:application/octet-stream;base64,'+
                btoa(String.fromCharCode(...b))}],bufferViews:[{buffer:0,byteLength:102}],
                accessors:['VEC3','VEC3','VEC2','SCALAR'].map((type,i)=>({type,count:3,
                 componentType:i===3?5123:5126,bufferView:0,byteOffset:[0,36,72,96][i]})),
                meshes:[{primitives:[{attributes:{POSITION:0,NORMAL:1,TEXCOORD_0:2},indices:3}]}],
                scenes:[{nodes:[0]}],nodes:[{mesh:0,translation:[1,0,0]}]}
              const image=await createImageBitmap(new ImageData(new Uint8ClampedArray([225,193,170,255]),1,1))
              const normal=await createImageBitmap(new ImageData(new Uint8ClampedArray([128,128,255,255]),1,1))
              const options={roughness:.4,metallic:.25,baseMap:image,ormMap:image,normalMap:normal}
              const glb=await editAsset(bytes(JSON.stringify(gltf)),'test.gltf',options)
              const a=await importAsset(glb.buffer,'test.glb')
              if(a.data[0]!==0||a.data[18]!==2||a.normals[1]!==-1||!a.materials[0].normalMap||
                !a.materials[0].ormMap||a.materials[0].roughness!==.4)throw Error('GLB lost model data')
              const preview=color=>captureAsset(glb.buffer,'test.glb',{yaw:0,baseColor:color})
              if(await preview('#ffffff')===await preview('#ff0000'))throw Error('PBR color unchanged')
              await openAsset(null,glb.buffer,'test.glb')
              window.pbr='pass'
            })().catch(e=>window.pbr=e.stack)""")
            wait("window.pbr")
            assert js("return window.pbr") == "pass", js("return window.pbr")
            assert js(prefix+"""
              const image=()=>document.querySelector('.assets .model').toDataURL()
              const before=image()
              get('roughness').value=.95;get('roughness').onchange()
              const after=image()
              get('undo').click()
              return before!==after&&image()===before
            """)
            print('PBR maps, indexed glTF, GLB export, STL, ASCII PLY and image capture passed')
            print('Model transforms, wireframe, texture flip, undo, apply and OBJ round trip passed')


if __name__ == '__main__':
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))

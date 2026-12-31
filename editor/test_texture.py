"""Exercise project texture editing against a temporary BH01 session."""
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
            raw = js("""
              const tile=document.querySelector('.assets .paint canvas').toDataURL().split(',')[1]
              document.querySelector('dialog.assets').close()
              return tile
            """)
            tool('asset_add',name='vehicle.png',data=raw)
            tool('texture_filter',name='vehicle.png',output='normal.png',action='Normal',amount=200)
            assert tool('texture_capture',name='normal.png') != base64.b64decode(raw)
            time.sleep(1)
            js("""
              Array.from(document.querySelectorAll('#menu>button')).find(b=>b.textContent==='Assets').click()
              Array.from(document.querySelectorAll('.pop button')).find(b=>b.textContent.startsWith('Project assets')).click()
            """)
            wait("!!document.querySelector('.studio select')")
            js("""
              const list=document.querySelector('.studio select')
              list.value='vehicle.png'
              document.querySelector('.studio [name=open]').click()
            """)
            wait("!!document.querySelector('.textureLab .paper canvas')")
            prefix = """
              const get=k=>document.querySelector('.textureLab [name='+k+']')
              const c=document.querySelector('.textureLab .paper canvas')
              const ctx=c.getContext('2d')
            """
            js(prefix+"""
              window.original=c.toDataURL()
              get('apply').click()
              import('/texture.js').then(async({targa,exportTGA,readImage})=>{
               const file=new Uint8Array(await exportTGA(ctx).arrayBuffer())
               const copy=targa(file)
               if(copy.canvas.toDataURL()!==c.toDataURL())throw Error('TGA mismatch')
               try{targa(file.slice(0,23));return}catch{}
               const alpha=Uint8Array.of(0,0,2,0,0,0,0,0,0,0,0,0,1,0,2,0,32,8,0,0,255,128,255,0,0,255)
               const tile=targa(alpha)
               const bytes=new Uint8Array(await exportTGA(tile).arrayBuffer())
               const decoded=targa(bytes)
               if(decoded.getImageData(0,0,1,2).data.join(',')!=='0,0,255,255,255,0,0,128')return
               const jpeg=await new Promise(resolve=>c.toBlob(resolve,'image/jpeg'))
               if((await readImage(new Uint8Array(await jpeg.arrayBuffer()),'test.jpg')).canvas.width!==c.width)return
               window.verified=true
              })
            """)
            wait("window.verified")
            screenshot.write_bytes(base64.b64decode(request("GET", "/screenshot")))
            assert js(prefix+"""
              get('undo').click()
              if(c.toDataURL()!==original)return false
              get('redo').click()
              if(c.toDataURL()===original)return false
              get('offset').click();get('offset').click()
              get('size').value='20';get('ink').value='#dd2211'
              return true
            """)
            x,y=js(prefix+"const r=c.getBoundingClientRect();return [Math.ceil(r.x)+1,Math.ceil(r.y)+1]")
            request('POST','/actions',{'actions':[dict(type='pointer',id='brush',parameters={'pointerType':'mouse'},
              actions=[dict(type='pointerMove',x=x,y=y,duration=0),dict(type='pointerDown',button=0),
                       dict(type='pointerMove',x=x+55,y=y+55,duration=80),dict(type='pointerUp',button=0)])]})
            assert js(prefix+"return ctx.getImageData(127,127,1,1).data.join(',')")== '221,34,17,255'
            result=js(prefix+"get('save').click();return c.toDataURL().split(',')[1]")
            wait("document.querySelector('.textureLab [name=message]').textContent.includes('added')")
            js(prefix+"get('close').click();document.querySelector('.studio [name=new]').click()")
            wait("!!document.querySelector('dialog [name=clear]')")
            js("const f=document.querySelector('dialog [name=clear]').form;f.elements.clear.click();f.requestSubmit()")
            assert js(prefix+"return c.width===1024&&ctx.getImageData(0,0,1,1).data[3]===0")
            js(prefix+"get('close').click()")
            tool('mission_save',name='Paint')
            tool('project_open',name='Paint')
            assert tool('texture_capture',name='vehicle_edit.png')==base64.b64decode(result)
            assert tool('texture_capture',name='vehicle.png')==base64.b64decode(raw)
            print('Texture painting, edge wrapping, undo, filter, TGA and project reopen passed')


if __name__ == '__main__':
    run(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))

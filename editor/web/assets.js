import {geometry} from './surface.js'
import {renderer,obj,parseOBJ} from './asset_mesh.js'
import {importAsset,bitmap} from './asset_import.js'
import {exportGLB} from './asset_pbr.js'

function download(name,blob){
 const link=document.createElement('a')
 link.href=URL.createObjectURL(blob);link.download=name;link.click()
 setTimeout(()=>URL.revokeObjectURL(link.href),30000)
}

export function assets(view,type,texture=false,source=view){
 const objects=new Map(source.objects.map(o=>[o.type,o]))
 const types=[...source.mesh.keys()].filter(k=>source.mesh.get(k).data.length)
 if(!types.length)throw Error('No preview geometry for this object')
 const d=document.createElement('dialog')
 d.className='assets'
 d.innerHTML=`<h2>Model and texture editor</h2>
 <div class="workspace">
 <div class="column">
  <div class="strip"><select name="object" aria-label="Object type"></select><button name="load">Import model...</button><button name="save">Export OBJ</button><button name="glb">Export GLB</button></div>
  <div class="strip"><button name="fit">Fit</button><button name="front">Front</button><button name="side">Side</button><button name="top">Top</button>
   <label><input type="checkbox" name="wire">Wireframe</label><label><input type="checkbox" name="solo">Isolate material</label></div>
  <div class="stage"><canvas class="model"></canvas></div>
  <div class="strip"><span class="stats"></span><span class="end">Drag to orbit. Wheel to zoom.</span></div>
  <fieldset><legend>Geometry</legend>
   <div class="strip"><select name="action" aria-label="Transform"><option>Scale</option><option>Move (m)</option><option>Rotate (degrees)</option></select>
    <label>X<input type="number" name="x" step="any" value="1"></label>
    <label>Y<input type="number" name="y" step="any" value="1"></label>
    <label>Z<input type="number" name="z" step="any" value="1"></label>
    <button name="transform">Transform</button></div>
   <div class="strip"><label><input type="checkbox" name="part">Selected material only</label>
    <button class="end" name="undo">Undo</button><button name="redo">Redo</button><button name="reset">Restore</button></div>
  </fieldset>
 </div>
 <div class="column">
  <div class="strip"><select name="tile" aria-label="Material"></select><button name="larger">Enlarge</button></div>
  <div class="paint"><canvas width="128" height="128"></canvas><canvas width="512" height="512"></canvas></div>
  <div class="strip"><label><input type="checkbox" name="uv">UV overlay</label><button name="image" class="end">Import PNG...</button><button name="png">Export PNG</button></div>
  <fieldset><legend>Texture brush</legend>
   <div class="strip"><select name="tool" aria-label="Brush"><option>Paint</option><option>Erase</option><option>Sample</option></select>
    <input type="color" name="color" aria-label="Color" value="#82765d"><label>Size<input type="number" name="size" min="1" max="64" value="4"></label></div>
   <div class="strip"><button name="flip">Flip U</button><button name="vflip">Flip V</button><button name="rotate">Rotate 90°</button></div>
   <span>Shift-click to sample. Tiles are shared by models.</span>
  </fieldset>
  <div>Preview edits last until the world reloads. Export OBJ and PNG to keep copies.</div>
  <div class="strip"><button name="apply">Apply to viewport</button><button name="close" class="end">Close</button></div>
 </div></div><div class="status" role="status"></div>`
 const $=name=>d.querySelector('[name="'+name+'"]')
 const status=d.querySelector('.status')
 function info(msg,error=false){
  status.textContent=msg
  status.classList.toggle('warning',error)
 }
 const model=d.querySelector('.model'),gpu=renderer(model)
 const [paint,overlay]=d.querySelectorAll('.paint canvas')
 const ctx=paint.getContext('2d',{willReadFrequently:true}),uv=overlay.getContext('2d')
 const pbr=source.asset
 let materials,normals,refreshMaterial
 if(pbr){
  const column=d.querySelectorAll('.column')[1]
  for(const el of [...column.children].slice(1,-1))el.remove()
  $('larger').hidden=$('apply').hidden=true
  refreshMaterial=materialsPanel(column,()=>materials[id],options=>{
   const material={...materials[id]}
   updateMaterial(material,options)
   const images=new Set()
   for(const m of [...materials,material,...past.map(e=>e.material)])if(m){
    for(const k of Object.keys(maps))if(m[k])images.add(m[k])
   }
   let pixels=0
   for(const image of images)pixels+=image.width*image.height
   if(pixels>67108864)throw Error('Export and reopen the GLB to clear texture history')
   change({id,material})
  },info)
  column.append($('close').parentNode)
 }else $('glb').textContent='Edit PBR copy'
 const atlas=source.tiles
 const tiles=atlas.slice()
 const names=k=>[objects.get(k)?.name||'Object',objects.get(k)?.model,k].filter(Boolean).join('   ')
 for(const k of types.sort((a,b)=>names(a).localeCompare(names(b))))$('object').add(new Option(names(k),k))
 let mesh,data,ids,id,center,size,zoom,yaw,pitch,drag,stroke,dirty=false
 const past=[],future=[]
 function draw(){
  gpu.draw(center,size,yaw,pitch,zoom,$('wire').checked,tiles,$('solo').checked?id:null,materials)
 }
 function redraw(){
  const b=geometry(data).bounds
  center=[0,2,4].map(k=>(b[k]+b[k+1])/2)
  const dims=[0,2,4].map(k=>b[k+1]-b[k])
  size=Math.max(.01,Math.hypot(...dims))
  d.querySelector('.stats').textContent=data.length/24+' triangles     '+dims.map(n=>n.toFixed(2)).join(' × ')+' m'
  ids=[...new Set(Array.from({length:data.length/24},(_,i)=>data[i*24+5]))]
  $('tile').replaceChildren(...ids.map(n=>new Option(pbr?materials[n].name:n<0?'Solid color':'Tile '+n+'   128 × 128',n)))
  if(!ids.includes(id))id=ids.find(n=>n>=0)??-1
  $('tile').value=id
  gpu.load(data,$('wire').checked,normals)
  showTile()
 }
 function showTile(){
  id=Number($('tile').value)
  if(pbr){refreshMaterial();draw();return}
  ctx.clearRect(0,0,128,128);uv.clearRect(0,0,512,512)
  for(const key of ['image','png','flip','vflip','rotate','tool','size','color','uv'])$(key).disabled=id<0
  if(id>=0){
   ctx.putImageData(new ImageData(new Uint8ClampedArray(tiles[id]),128),0,0)
   if($('uv').checked){
    uv.beginPath()
    for(let i=0;i<data.length;i+=24)if(data[i+5]===id){
     for(let j=i;j<i+24;j+=8)uv[j===i?'moveTo':'lineTo'](data[j+3]*512,data[j+4]*512)
     uv.closePath()
    }
    uv.strokeStyle='#ffef58';uv.stroke()
   }
  }
  draw()
 }
 function history(){
  $('undo').disabled=!past.length;$('redo').disabled=!future.length
 }
 function replace(entry,from=past){
  const old=entry.data?{data,normals}:entry.material?{id:entry.id,material:materials[entry.id]}:{id:entry.id,pixels:tiles[entry.id]}
  from.push(old)
  if(from.length>16)from.shift()
  if(entry.data){data=entry.data;normals=entry.normals}
  else if(entry.material){id=entry.id;materials[id]=entry.material}
  else tiles[entry.id]=entry.pixels
  dirty=true
  history();redraw()
 }
 function change(entry){
  future.length=0;replace(entry)
 }
 $('undo').onclick=()=>replace(past.pop(),future)
 $('redo').onclick=()=>replace(future.pop())
 function init(k){
  type=k;mesh=source.mesh.get(k);data=mesh.data
  normals=mesh.normals;materials=mesh.materials?.slice()
  $('object').value=type
  for(let n=0;n<atlas.length;n++)tiles[n]=atlas[n]
  past.length=future.length=0
  history();dirty=false;id=null
  zoom=1.08;yaw=2.25;pitch=.26
  redraw()
  info('Static preview    •    '+names(type))
 }
 function discard(){return !dirty||confirm('Discard pending preview edits?')}
 $('object').onchange=()=>{if(discard())init(+$('object').value);else $('object').value=type}
 $('tile').onchange=showTile
 if(!pbr)$('uv').onchange=showTile
 $('wire').onchange=redraw
 $('solo').onchange=draw
 $('fit').onclick=()=>{zoom=1;draw()}
 for(const [name,a,b] of [['front',0,0],['side',Math.PI/2,0],['top',0,Math.PI/2]]){
  $(name).onclick=()=>{yaw=a;pitch=b;draw()}
 }
 model.onpointerdown=e=>{model.setPointerCapture(e.pointerId);drag=e}
 model.onlostpointercapture=()=>drag=null
 model.onpointermove=e=>{
  if(!drag)return
  yaw+=(e.clientX-drag.clientX)*.01
  pitch=Math.max(-1.57,Math.min(1.57,pitch+(e.clientY-drag.clientY)*.01))
  drag=e;draw()
 }
 model.onwheel=e=>{e.preventDefault();zoom=Math.max(.1,Math.min(20,zoom*Math.exp(-e.deltaY*.001)));draw()}
 $('action').onchange=()=>{for(const k of 'xyz')$(k).value=$('action').selectedIndex?0:1}
 $('transform').onclick=()=>{
  const op=$('action').selectedIndex,v=[...'xyz'].map(k=>$(k).valueAsNumber)
  if(v.some(n=>!Number.isFinite(n)||Math.abs(n)>32768||(!op&&Math.abs(n)<.00001)))return info('Check each axis value.',true)
  const out=data.slice(),newNormals=normals?.slice()
  for(let i=0;i<data.length;i+=8){
   if($('part').checked&&data[i+5]!==id)continue
   const p=center.map((n,k)=>data[i+k]-n)
   const offset=3*i/8
   const normal=normals?.slice(offset,offset+3)
   for(let k=0;k<3;k++){
    if(op===0){
     p[k]*=v[k]
     if(normal)normal[k]/=v[k]
    }
    if(op===1)p[k]+=v[k]
    if(op===2){
     const a=(k+1)%3,b=(k+2)%3,t=v[k]*Math.PI/180,c=Math.cos(t),s=Math.sin(t)
     const x=p[a],y=p[b]
     p[a]=x*c-y*s;p[b]=x*s+y*c
     if(normal){
      const u=normal[a],w=normal[b]
      normal[a]=u*c-w*s;normal[b]=u*s+w*c
     }
    }
   }
   if(normal){
    const length=Math.hypot(...normal)||1
    for(let j=0;j<3;j++)newNormals[offset+j]=normal[j]/length
   }
   for(let j=0;j<3;j++){
    out[i+j]=center[j]+p[j]
    if(Math.abs(out[i+j])>32768)return info('Model exceeds world bounds.',true)
   }
  }
  change({data:out,normals:newNormals})
 }
 let commitPixels
 if(!pbr){
  commitPixels=()=>{
   change({id,pixels:new Uint8Array(ctx.getImageData(0,0,128,128).data.buffer)})
  }
  function coords(e){
   const rect=overlay.getBoundingClientRect()
   return [(e.clientX-rect.left)*128/rect.width,(e.clientY-rect.top)*128/rect.height]
  }
  overlay.onpointerdown=e=>{
   if(id<0)return
   const [x,y]=coords(e)
   if(e.shiftKey||$('tool').selectedIndex===2){
    const [r,g,b]=ctx.getImageData(x,y,1,1).data
    $('color').value='#'+[r,g,b].map(k=>k.toString(16).padStart(2,'0')).join('')
    return
   }
   overlay.setPointerCapture(e.pointerId)
   stroke=[x,y];overlay.onpointermove(e)
  }
  overlay.onpointermove=e=>{
   if(!stroke)return
   ctx.save()
   ctx.lineWidth=Math.min(64,Math.max(1,+$('size').value))
   ctx.lineCap='round';ctx.strokeStyle=$('color').value
   if($('tool').selectedIndex===1)ctx.globalCompositeOperation='destination-out'
   ctx.beginPath();ctx.moveTo(...stroke);stroke=coords(e);ctx.lineTo(...stroke);ctx.stroke()
   ctx.restore()
  }
  overlay.onlostpointercapture=()=>{if(stroke){stroke=null;commitPixels()}}
  for(const name of ['flip','vflip','rotate'])$(name).onclick=()=>{
   const src=document.createElement('canvas')
   src.width=src.height=128;src.getContext('2d').drawImage(paint,0,0)
   ctx.clearRect(0,0,128,128);ctx.save();ctx.translate(64,64)
   if(name==='rotate')ctx.rotate(Math.PI/2)
   else ctx.scale(name==='flip'?-1:1,name==='vflip'?-1:1)
   ctx.drawImage(src,-64,-64);ctx.restore();commitPixels()
  }
  $('image').onclick=()=>load(true)
  $('png').onclick=()=>paint.toBlob(blob=>download('tile_'+id+'.png',blob))
 }
 function load(png){
  const input=document.createElement('input')
  input.type='file';input.accept=png?'.png':'.glb,.gltf,.obj,.stl,.ply'
  input.onchange=async()=>{
   const file=input.files[0]
   if(!file)return
   try{
    if(file.size>32*1024*1024)throw Error('Choose a file under 32 MiB')
    if(png){
     const head=new DataView(await file.slice(0,24).arrayBuffer())
     if(head.byteLength!==24||head.getUint32(0)!==0x89504e47||head.getUint32(16)>4096||head.getUint32(20)>4096)
      throw Error('Choose a PNG up to 4096 × 4096')
     const image=await createImageBitmap(file)
     ctx.clearRect(0,0,128,128);ctx.drawImage(image,0,0,128,128)
     image.close();commitPixels()
    }else if(!pbr&&file.name.toLowerCase().endsWith('.obj'))change({data:parseOBJ(await file.text(),id,ids)})
    else if(discard()){
     await openAsset(view,await file.arrayBuffer(),file.name)
     d.close()
    }
   }catch(e){info(e.message,true)}
  }
  input.click()
 }

 $('load').onclick=()=>load(false)
 $('save').onclick=()=>download('type_'+type+'.obj',new Blob([obj(data)],{type:'text/plain'}))
 $('glb').onclick=async()=>{
  try{
   if(pbr)download('model.glb',await exportGLB(data,normals,materials))
   else{
    const asset=await pbrCopy(data,tiles)
    assets(view,type,false,{objects:[objects.get(type)??{type,name:'Copy'}],mesh:new Map([[type,asset]]),tiles:[],asset})
   }
  }
  catch(e){info(e.message,true)}
 }
 $('reset').onclick=()=>init(type)
 $('larger').onclick=()=>{
  const large=d.querySelector('.paint').classList.toggle('large')
  d.classList.toggle("enlarged",large)
  $("larger").textContent=large?'Reduce':'Enlarge'
 }
 $('apply').disabled=source!==view
 $('apply').onclick=()=>{
  if(view.tiles!==atlas||view.mesh.get(type)!==mesh)return info('World changed. Reopen the model.',true)
  const gl=view.g
  gl.bindTexture(gl.TEXTURE_2D,view.texture)
  for(let k=0;k<tiles.length;k++)if(tiles[k]!==atlas[k]){
   atlas[k]=tiles[k]
   gl.texSubImage2D(gl.TEXTURE_2D,0,k%32*128,(k>>5)*128,128,128,gl.RGBA,gl.UNSIGNED_BYTE,tiles[k])
  }
  const next={...view.buffer(data),...geometry(data)}
  gl.deleteBuffer(mesh.b)
  view.mesh.set(type,next);mesh=next
  view.draw();dirty=false
  info('Applied to this viewport. Reopen the mission to reload original assets.')
 }
 d.oncancel=e=>{if(!discard())e.preventDefault()}
 $('close').onclick=()=>{if(discard())d.close()}
 const resize=new ResizeObserver(draw)
 d.onclose=()=>{resize.disconnect();gpu.close();d.remove()}
 document.body.append(d);d.showModal()
 if(texture)$('larger').click()
 init(types.includes(type)?type:types[0])
 resize.observe(model)
}

const maps={baseMap:'Base color',normalMap:'Normal',ormMap:'Roughness G, metal B',occlusionMap:'Occlusion'}
function updateMaterial(m,options){
 if(!m)throw Error('Unknown material')
 for(const k of ['metallic','roughness'])if(options[k]!=null){
  const n=Number(options[k])
  if(!(n>=0&&n<=1))throw Error('Use values between 0 and 1')
  m[k]=n
 }
 if(options.baseColor!=null){
  let c=options.baseColor
  if(typeof c==='string'&&/^#[0-9a-f]{6}$/i.test(c))
   c=[...c.slice(1).match(/../g).map(v=>(parseInt(v,16)/255)**2.2),m.baseColor[3]]
  if(!Array.isArray(c)||c.length!==4||!c.every(n=>Number.isFinite(n)&&n>=0&&n<=1))throw Error('Invalid base color')
  m.baseColor=c
 }
 for(const k of Object.keys(maps))if(k in options)m[k]=options[k]
}
function rgbHex(m){
 return '#'+m.baseColor.slice(0,3).map(n=>Math.round(n**(1/2.2)*255).toString(16).padStart(2,'0')).join('')
}
export async function editAsset(buffer,filename,options={}){
 const asset=await importAsset(buffer,filename)
 updateMaterial(asset.materials[options.material??0],options)
 const blob=await exportGLB(asset.data,asset.normals,asset.materials)
 return new Uint8Array(await blob.arrayBuffer())
}
export async function captureAsset(buffer,filename,options={}){
 const asset=await importAsset(buffer,filename)
 updateMaterial(asset.materials[options.material??0],options)
 const canvas=document.createElement('canvas')
 canvas.width=960;canvas.height=720
 const gpu=renderer(canvas)
 try{
  const b=geometry(asset.data).bounds
  const center=[0,2,4].map(k=>(b[k]+b[k+1])/2)
  const size=Math.max(.01,Math.hypot(...[0,2,4].map(k=>b[k+1]-b[k])))
  const angle=n=>n*Math.PI/180
  gpu.load(asset.data,false,asset.normals)
  gpu.draw(center,size,angle(options.yaw??129),angle(options.pitch??15),1,false,[],null,asset.materials)
  return canvas.toDataURL()
 }finally{gpu.close()}
}
export async function openAsset(view,buffer,filename){
 const asset=await importAsset(buffer,filename)
 const source={objects:[{type:1,name:filename}],mesh:new Map([[1,asset]]),tiles:[],asset}
 assets(view,1,false,source)
 return {vertices:asset.data.length/8,triangles:asset.data.length/24,groups:asset.groups,
  materials:asset.materials.map(m=>({name:m.name,baseColor:m.baseColor,metallic:m.metallic,roughness:m.roughness,
   ...Object.fromEntries(Object.keys(maps).map(k=>[k,Boolean(m[k])]))}))}
}
function materialsPanel(column,get,apply,status){
 const panel=document.createElement('fieldset')
 panel.innerHTML=`<legend>Physically based material</legend>
 <label>Base color<input type="color" name="baseColor"></label>
 <label>Metallic<input type="number" name="metallic" step=".01" min="0" max="1"></label>
 <label>Roughness<input type="number" name="roughness" step=".01" min="0" max="1"></label>`
 const rows={}
 for(const [key,title] of Object.entries(maps)){
  const row=document.createElement('div')
  row.className='strip'
  row.innerHTML=`<canvas width="48" height="48"></canvas><div>${title}<br><span></span></div>
   <button class="end">Set...</button><button title="Remove map">×</button>`
  rows[key]=row
  const [add,clear]=row.querySelectorAll('button')
  add.onclick=()=>{
   const input=document.createElement('input')
   input.type='file';input.accept='.png,.jpg,.jpeg'
   input.onchange=async()=>{
    const file=input.files[0]
    if(!file)return
    try{
     if(file.size>16777216)throw Error('Use an image under 16 MiB')
     const image=await bitmap(new Uint8Array(await file.arrayBuffer()))
     apply({[key]:image})
    }catch(e){status(e.message,true)}
   }
   input.click()
  }
  clear.onclick=()=>apply({[key]:null})
  panel.append(row)
 }
 for(const el of panel.querySelectorAll('input'))el.onchange=()=>{
  try{apply({[el.name]:el.value})}catch(e){status(e.message,true)}
 }
 column.append(panel)
 return ()=>{
  const m=get()
  for(const el of panel.querySelectorAll('input'))el.value=el.name==='baseColor'?rgbHex(m):m[el.name]
  for(const [k,row] of Object.entries(rows)){
   const image=m[k],ctx=row.querySelector('canvas').getContext('2d')
   ctx.clearRect(0,0,48,48)
   if(image)ctx.drawImage(image,0,0,48,48)
   row.querySelector('span').textContent=image?image.width+' × '+image.height:'No map'
   row.lastElementChild.disabled=!image
  }
 }
}

export async function pbrCopy(data,tiles){
    const copy=data.slice(),used=new Map(),converted=[]
    for(let i=0;i<copy.length;i+=24){
     const tile=copy[i+5],color=copy[i+6],key=tile<0?-1-color:tile
     if(!used.has(key)){
      if(converted.length>=128)throw Error('This mesh contains more than 128 materials')
      const baseColor=tile<0?[16,8,0].map(shift=>(((color>>shift)&255)/255)**2.2):[1,1,1]
      const baseMap=tile<0?null:await createImageBitmap(new ImageData(new Uint8ClampedArray(tiles[tile]),128))
      const name=tile<0?'Color '+color.toString(16):'Tile '+tile
      used.set(key,converted.length)
      converted.push({name,baseMap,baseColor:[...baseColor,1],roughness:.72,metallic:0})
     }
     for(const j of [5,13,21])copy[i+j]=used.get(key)
    }
    return {data:copy,materials:converted,normals:null}
}

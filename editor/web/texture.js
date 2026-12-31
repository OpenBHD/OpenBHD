// Work at project image resolution. Atlas preview tiles stay separate.
import {bitmap} from './asset_import.js'

function surface(w,h){
 if(!(w>0&&h>0&&w<=8192&&h<=8192&&w*h<=16777216))throw Error('Choose an image up to 16 megapixels with sides up to 8192.')
 const c=document.createElement('canvas')
 c.width=w;c.height=h
 return c.getContext('2d',{willReadFrequently:true})
}

export function targa(bytes){
 const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.length)
 if(bytes.length<18||bytes[1]||bytes[2]!==2||![24,32].includes(bytes[16])||bytes[17]&192)
  throw Error('Choose an uncompressed 24 or 32 bit true color TGA.')
 const w=v.getUint16(12,true),h=v.getUint16(14,true),stride=bytes[16]/8
 let at=18+bytes[0]
 if(at+w*h*stride>bytes.length)throw Error('Truncated TGA')
 const ctx=surface(w,h),image=ctx.createImageData(w,h)
 for(let y=0;y<h;y++)for(let x=0;x<w;x++,at+=stride){
  const row=bytes[17]&32?y:h-1-y,col=bytes[17]&16?w-1-x:x
  const i=(row*w+col)*4
  image.data[i]=bytes[at+2];image.data[i+1]=bytes[at+1];image.data[i+2]=bytes[at]
  image.data[i+3]=stride===4?bytes[at+3]:255
 }
 ctx.putImageData(image,0,0)
 return ctx
}

export function exportTGA(ctx){
 const {width:w,height:h}=ctx.canvas
 const header=new Uint8Array(18)
 header[2]=2;header[12]=w;header[13]=w>>8;header[14]=h;header[15]=h>>8;header[16]=32;header[17]=40
 const {data:p}=ctx.getImageData(0,0,w,h)
 for(let i=0;i<p.length;i+=4){
  const r=p[i];p[i]=p[i+2];p[i+2]=r
 }
 return new Blob([header,p],{type:'image/x-tga'})
}

export async function readImage(data,name){
 if(/\.tga$/i.test(name))return targa(data)
 let ctx,img
 if(/\.png$/i.test(name)){
  const v=new DataView(data.buffer,data.byteOffset,data.length)
  if(v.getUint32(0)!==0x89504e47)throw Error('Invalid PNG')
  ctx=surface(v.getUint32(16),v.getUint32(20))
  img=await createImageBitmap(new Blob([data]))
 }else{
  img=await bitmap(data)
  ctx=surface(img.width,img.height)
 }
 ctx.drawImage(img,0,0);img.close()
 return ctx
}

export function filter(ctx,{action,amount=100}){
 const {width:w,height:h}=ctx.canvas
 const image=ctx.getImageData(0,0,w,h),p=image.data,k=amount/100
 if(action==='Offset'){
  for(const x of [w>>1,(w>>1)-w])for(const y of [h>>1,(h>>1)-h])ctx.putImageData(image,x,y)
  return
 }
 const gray=i=>.2126*p[i]+.7152*p[i+1]+.0722*p[i+2]
 if(action==='Normal'){
  const height=new Uint8ClampedArray(w*h)
  for(let i=0;i<height.length;i++)height[i]=gray(i*4)
  for(let y=0;y<h;y++)for(let x=0;x<w;x++){
   const i=y*w+x
   const dx=(height[x?i-1:i+w-1]-height[x+1<w?i+1:i-w+1])*k/64
   const dy=(height[y+1<h?i+w:i+w-w*h]-height[y?i-w:i-w+w*h])*k/64
   const scale=127.5/Math.hypot(dx,dy,1)
   p[i*4]=128+dx*scale;p[i*4+1]=128+dy*scale;p[i*4+2]=128+scale;p[i*4+3]=255
  }
 }else{
  if(!['Exposure','Contrast','Saturation','Invert','Alpha'].includes(action))throw Error('Invalid filter')
  for(let i=0;i<p.length;i+=4){
   const pivot=action==='Saturation'?gray(i):128
   for(let j=i;j<i+3;j++){
    if(action==='Alpha')p[j]=p[i+3]
    else if(action==='Invert')p[j]=255-p[j]
    else if(action==='Exposure')p[j]*=k
    else p[j]=pivot+(p[j]-pivot)*k
   }
   if(action==='Alpha')p[i+3]=255
  }
 }
 ctx.putImageData(image,0,0)
}

export function newTexture(save){
 const d=document.createElement('dialog')
 d.innerHTML=`<h2>New texture</h2>
 <form><label>Width<input type="number" name="width" min="1" max="4096" value="1024" required></label>
 <label>Height<input type="number" name="height" min="1" max="4096" value="1024" required></label>
 <label>Background<input type="color" name="fill" value="#808080"></label>
 <label>Transparent<input type="checkbox" name="clear"></label>
 <div class="buttons"><button>Create</button><button type="button">Cancel</button></div></form>`
 const f=d.querySelector('form')
 f.onsubmit=e=>{
  e.preventDefault()
  const {width,height,fill,clear}=f.elements
  const ctx=surface(width.valueAsNumber,height.valueAsNumber)
  if(!clear.checked){
   ctx.fillStyle=fill.value
   ctx.fillRect(0,0,ctx.canvas.width,ctx.canvas.height)
  }
  d.close()
  texture(ctx,'texture.png',save)
 }
 f.querySelector('button[type=button]').onclick=()=>d.close()
 d.onclose=()=>d.remove()
 document.body.append(d);d.showModal()
}

export function texture(ctx,name,save){
 const d=document.createElement('dialog'),c=ctx.canvas,{width:w,height:h}=c
 d.className='textureLab'
 d.innerHTML=`<h2>Texture editor</h2>
 <div class="bar"><button name="undo">Undo</button><button name="redo">Redo</button>
 <select name="zoom" aria-label="Zoom"><option value="0">Fit</option><option value=".5">50%</option><option value="1">100%</option><option value="2">200%</option><option value="4">400%</option><option value="8">800%</option></select>
 <button name="offset" title="Move the tile seams to the center">Offset half</button>
 <output name="pixel">Move the pointer over the image to read a pixel.</output></div>
 <div class="sheet"><div class="paper"></div>
 <div class="palette">
 <fieldset><legend>Brush</legend>
 <div class="bar"><select name="tool" aria-label="Tool"><option>Paint</option><option>Erase</option><option>Sample</option></select>
 <input type="color" name="ink" value="#847454" aria-label="Paint color"></div>
 <label>Diameter (px)<input type="number" min="1" max="512" value="16" name="size"></label>
 <label>Opacity (%)<input type="number" min="1" max="100" value="100" name="alpha"></label>
 <label><input type="checkbox" name="wrap" checked>Wrap at edges</label>
 Shift-click to sample.</fieldset>
 <fieldset><legend>Image</legend>
 <select name="action" aria-label="Filter"><option>Contrast</option><option>Saturation</option><option>Exposure</option><option>Invert</option><option value="Normal">Height to normal</option><option value="Alpha">Extract alpha</option></select>
 <label>Amount (%)<input type="number" name="amount" value="120" min="0" max="800"></label>
 <button name="apply">Apply filter</button></fieldset>
 <fieldset><legend>Luminance</legend><canvas width="256" height="80"></canvas></fieldset>
 <fieldset><legend>Save copy</legend><label><input name="name" maxlength="48" aria-label="Copy name">.png</label>
 <button name="save">Add to project</button>
 <div class="bar"><button name="png">Export PNG</button><button name="tga">Export TGA</button></div></fieldset>
 </div></div>
 <div class="bar"><output name="message"></output><button name="close">Close</button></div>`
 const $=k=>d.querySelector('[name="'+k+'"]'),paper=d.querySelector('.paper')
 const hist=d.querySelector('canvas').getContext('2d')
 d.querySelector('h2').textContent='Texture editor     '+name+'     '+w+' × '+h
 $('name').value=name.slice(0,-4).slice(0,43)+'_edit'
 paper.append(c)
 const past=[],future=[],limit=Math.min(16,Math.floor(128*1024**2/(4*w*h)))
 let stroke,revision=0,saved=0
 const message=text=>$('message').textContent=text
 function resize(){
  const scale=+$('zoom').value||Math.min((paper.clientWidth-12)/w,(paper.clientHeight-12)/h)
  c.style.width=Math.max(1,w*scale)+'px';c.style.height=Math.max(1,h*scale)+'px'
  c.style.imageRendering=scale>1?'pixelated':'auto'
 }
 const observer=new ResizeObserver(resize)
 $('zoom').onchange=resize
 const snapshot=()=>ctx.getImageData(0,0,w,h)
 function update(){
  $('undo').disabled=!past.length;$('redo').disabled=!future.length
  const bins=new Uint32Array(256),data=snapshot().data
  for(let i=0;i<data.length;i+=4)if(data[i+3])bins[(54*data[i]+183*data[i+1]+19*data[i+2])>>8]++
  const peak=Math.max(...bins,1)
  hist.fillStyle='#191c19';hist.fillRect(0,0,256,80)
  hist.fillStyle='#374037'
  for(let i=1;i<4;i++){hist.fillRect(i*64,0,1,80);hist.fillRect(0,i*20,256,1)}
  hist.fillStyle='#d9dfbb'
  bins.forEach((n,i)=>hist.fillRect(i,80,1,-Math.sqrt(n/peak)*78))
  message(past.length+' of '+limit+' undo steps used.')
 }
 function remember(){
  if(past.length>=limit)past.shift()
  future.length=0;past.push(snapshot());revision++
 }
 function rewind(from,to){
  if(stroke||!from.length)return
  const data=from.pop()
  to.push(snapshot());ctx.putImageData(data,0,0);revision++;update()
 }
 $('undo').onclick=()=>rewind(past,future)
 $('redo').onclick=()=>rewind(future,past)
 d.onkeydown=e=>{
  if((e.ctrlKey||e.metaKey)&&e.target.tagName!=='INPUT'&&['z','y'].includes(e.key.toLowerCase())){
   e.preventDefault();e.stopPropagation()
   $(e.shiftKey||e.key.toLowerCase()==='y'?'redo':'undo').click()
  }
 }
 $('action').onchange=()=>$('amount').disabled=['Alpha','Invert'].includes($('action').value)
 function apply(action){
  if(stroke)return
  if(!['Offset','Alpha','Invert'].includes(action)&&!$('amount').checkValidity())return $('amount').reportValidity()
  remember();filter(ctx,{action,amount:+$('amount').value});update()
 }
 $('apply').onclick=()=>apply($('action').value)
 $('offset').onclick=()=>apply('Offset')
 function point(e){
  const r=c.getBoundingClientRect()
  const x=Math.min(w-1,Math.max(0,Math.floor((e.clientX-r.left)*w/r.width)))
  const y=Math.min(h-1,Math.max(0,Math.floor((e.clientY-r.top)*h/r.height)))
  const rgba=ctx.getImageData(x,y,1,1).data
  const color='#'+Array.from(rgba.slice(0,3),n=>n.toString(16).padStart(2,'0')).join('')
  $('pixel').textContent='X '+x+'   Y '+y+'    '+color+'    Alpha '+rgba[3]
  return {x:x+.5,y:y+.5,color}
 }
 function line(p){
  const r=ctx.lineWidth/2
  function shifts(a,b,len){
   const shifts=[0]
   if($('wrap').checked){
    if(Math.min(a,b)<r)shifts.push(len)
    if(Math.max(a,b)>len-r)shifts.push(-len)
   }
   return shifts
  }
  ctx.beginPath()
  for(const x of shifts(p.x,stroke.x,w))for(const y of shifts(p.y,stroke.y,h)){
   ctx.moveTo(stroke.x+x,stroke.y+y);ctx.lineTo(p.x+x,p.y+y)
  }
  ctx.stroke();stroke=p
 }
 c.onpointerdown=e=>{
  if(e.button!==0||stroke||!e.isPrimary)return
  const p=point(e)
  if(e.shiftKey||$('tool').value==='Sample'){$('ink').value=p.color;return}
  c.setPointerCapture(e.pointerId);remember()
  ctx.save()
  ctx.globalCompositeOperation=$('tool').value==='Erase'?'destination-out':'source-over'
  ctx.strokeStyle=$('ink').value
  ctx.lineWidth=Math.min(512,Math.max(1,+$('size').value))
  ctx.lineCap='round';ctx.globalAlpha=Math.min(1,Math.max(.01,$('alpha').value/100))
  stroke=p;line(p)
 }
 c.onpointermove=e=>{
  if(!e.isPrimary)return
  const p=point(e)
  if(stroke)line(p)
 }
 c.onlostpointercapture=()=>{if(stroke){ctx.restore();stroke=null;update()}}
 $('save').onclick=async()=>{
  const output=$('name').value+'.png',version=revision
  $('save').disabled=true
  try{
   await save(output,c.toDataURL().split(',')[1])
   saved=version;message(output+' added. Save the project to keep it.')
  }catch(e){message(e.message)}
  finally{$('save').disabled=false}
 }
 for(const ext of ['png','tga'])$(ext).onclick=()=>{
  const link=document.createElement('a')
  link.download=$('name').value+'.'+ext
  function send(blob){
   if(!blob)return message('Export failed')
   link.href=URL.createObjectURL(blob);link.click()
   setTimeout(()=>URL.revokeObjectURL(link.href),30000)
  }
  if(ext==='png')c.toBlob(send)
  else send(exportTGA(ctx))
 }
 const discard=()=>saved===revision||confirm('Close without adding the latest edits to the project?')
 $('close').onclick=()=>{if(discard())d.close()}
 d.oncancel=e=>{if(!discard())e.preventDefault()}
 d.onclose=()=>{observer.disconnect();d.remove()}
 document.body.append(d);d.showModal();observer.observe(paper);resize();update()
}

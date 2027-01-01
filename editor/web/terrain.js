import {closeButton} from './titlebar.js'
// Project terrain samples are indexed by signed world metres, independent of TRN tiling.
export const key=(x,y)=>(x&65535)|(y<<16)
export function patch(view,state){
 if(view.patchData===state.land)return
 const raw=Uint8Array.from(atob(state.land),c=>c.charCodeAt(0))
 const data=new DataView(raw.buffer)
 view.patchData=state.land
 view.edits=new Map()
 const layered=raw[7]===50
 let i=12
 const tiles=[null,null,null]
 if(layered)for(let k=0;k<3;k++){
  const repeat=data.getUint32(i,true);i+=4
  if(repeat){
   tiles[k]={repeat,rgb:raw.slice(i,i+49152)}
   i+=49152
  }
 }
 view.setTiles(tiles)
 for(;i<data.byteLength;i+=layered?16:12)
  view.edits.set(data.getInt32(i,true),[data.getInt32(i+4,true),data.getInt32(i+8,true),layered?data.getInt32(i+12,true):0])
 const level=data.getInt32(8,true)
 view.water=level<0?(state.waterLevel?state.waterLevel*.5:view.defaultWater):level/256
 view.center=null
}

// Make a seamless, repeatable tile from several scales of wrapped value noise.
function material(name){
 const [r,g,b]={
  Sand:[190,157,108],Gravel:[127,119,107],Grass:[98,111,53],Clay:[151,90,60],
  Asphalt:[70,69,65],Mud:[93,76,57]
 }[name]
 let seed=469
 const random=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)-.5
 const noise=size=>{
  const grid=Float32Array.from({length:size*size},random)
  const sample=(x,y)=>grid[(y%size)*size+(x%size)]
  return (x,y)=>{
   const a=x*size/128,b=y*size/128,i=Math.floor(a),j=Math.floor(b)
   const row=k=>sample(i,k)*(1-a+i)+sample(i+1,k)*(a-i)
   return row(j)*(1-b+j)+row(j+1)*(b-j)
  }
 }
 const broad=noise(4),mid=noise(24),grain=noise(64)
 const rgb=new Uint8ClampedArray(128*128*3)
 for(let y=0;y<128;y++)for(let x=0;x<128;x++){
  const n=mid(x,y),k=grain(x,y)
  let light=broad(x,y)*36+n*28+k*12+random()*23
  if(name==='Gravel')light+=Math.round(k*4)*22
  if(name==='Sand')light+=Math.cos((y+5*n)*Math.PI/8)*6
  if(name==='Grass')light+=k*76+random()*39
  if(name==='Asphalt')light=light*.35+random()*48
  rgb.set([r+light,g+light,b+light],(y*128+x)*3)
 }
 return rgb
}
function surfaces({fields,view,make,input,dock,change}){
 const group=make('div')
 group.className='terrain-slots'
 dock.append(group)
 let k=0
 const slots=[0,1,2].map(i=>{
  const b=make('button'),c=make('canvas')
  c.width=c.height=128
  b.append(c,make('span','Layer '+(i+1)))
  b.onclick=()=>{k=i;refresh()}
  group.append(b)
  return b
 })
 input('repeat','Repeat (m)',8,'number',1,128)
 fields.repeat.step='1'
 input('material','Preset',['Sand','Gravel','Grass','Clay','Asphalt','Mud'])
 const actions=make('div')
 actions.className='terrain-actions'
 dock.append(actions)
 function btn(label,fn){
  const b=make('button',label)
  b.onclick=fn;actions.append(b)
  return b
 }
 const refresh=()=>{
  slots.forEach((b,i)=>{
   b.setAttribute('aria-pressed',i===k)
   const ctx=b.firstChild.getContext('2d'),tile=view.paintTiles[i]
   if(!tile){
    ctx.clearRect(0,0,128,128)
    ctx.font='29px sans-serif';ctx.textAlign='center';ctx.fillStyle='#838383';ctx.fillText('Empty',64,74)
    return
   }
   const image=ctx.createImageData(128,128)
   for(let j=0;j<128*128;j++)image.data.set([tile.rgb[j*3],tile.rgb[j*3+1],tile.rgb[j*3+2],255],j*4)
   ctx.putImageData(image,0,0)
  })
  fields.repeat.value=view.paintTiles[k]?.repeat||8
  scale.disabled=remove.disabled=!view.paintTiles[k]
 }
 function apply(rgb){
  if(!fields.repeat.value||!fields.repeat.reportValidity())return
  const tile={slot:k+1,repeat:+fields.repeat.value}
  if(rgb){
   if(view.paintTiles[k]&&!confirm('Replace the texture everywhere on layer '+(k+1)+'?'))return
   tile.rgb=btoa(String.fromCharCode(...rgb))
  }
  return change('terrain',{tile})
 }
 const file=make('input')
 file.type='file';file.accept='image/png,image/jpeg,image/webp'
 file.onchange=async()=>{
  const image=file.files[0]
  if(!image)return
  file.value=''
  if(image.size>16*1024**2||!['image/png','image/jpeg','image/webp'].includes(image.type))
   throw Error('Choose a PNG, JPEG or WebP up to 16 MiB')
  const bitmap=await createImageBitmap(image,{resizeWidth:128,resizeHeight:128,resizeQuality:'high'})
  const c=make('canvas')
  c.width=c.height=128
  const ctx=c.getContext('2d')
  ctx.drawImage(bitmap,0,0);bitmap.close()
  const rgba=ctx.getImageData(0,0,128,128).data
  await apply(rgba.filter((_,i)=>i%4!==3))
 }
 btn('Use preset',()=>apply(material(fields.material.value)))
 btn('Import...',()=>file.click())
 const scale=btn('Set repeat',()=>apply())
 const remove=btn('Remove',()=>{
  if(confirm('Remove this layer and all of its painted coverage?'))return change('terrain',{tile:{slot:k+1,repeat:0}})
 })
 view.refreshTiles=refresh;refresh()
 fields.tool.onchange=()=>{
  const texture=['Texture','Erase layer'].includes(fields.tool.value)
  for(const el of [actions,group,fields.repeat.parentNode,fields.material.parentNode])el.hidden=!texture
  fields.height.parentNode.hidden=fields.tool.value!=='Flatten'
  fields.color.parentNode.hidden=fields.tool.value!=='Paint'
 }
 fields.tool.onchange()
 return ()=>k
}

export function terrain({$,make,view,change,close}){
 const dock=$('sculpt')
 dock.hidden=false;dock.replaceChildren()
 const fields={}
 function input(id,label,value,kind='number',min=0,max=255.99){
  const l=make('label',label),el=make(Array.isArray(value)?'select':'input')
  if(Array.isArray(value)){
   value.forEach(v=>el.add(new Option(v,v)))
  }else{
   el.type=kind;el.min=min;el.max=max;el.step='any';el.value=value
  }
  fields[id]=el;el.id='brush-'+id
  l.append(el);dock.append(l)
 }
 function action(label,fn){
  const b=make('button',label)
  b.onclick=fn;dock.append(b)
 }
 const title=make('strong','Terrain brush')
 title.append(closeButton(close,'Close terrain brush'))
 dock.append(title)
 input('tool','Operation',['Raise','Lower','Smooth','Flatten','Paint','Texture','Erase layer','Clear color','Restore'])
 input('radius','Radius (m)',7,'number',1,64)
 input('amount','Strength',.75,'number',.01,20)
 input('hardness','Hardness (%)',25,'number',0,100)
 input('shape','Shape',['Round','Square'])
 input('height','Target (m)',view.height(view.camera.x,view.camera.y).toFixed(2))
 input('color','Ground color','#967351','color')
 const layer=surfaces({fields,view,make,input,dock,change})
 dock.append(make('small','Drag to sculpt. Shift-click to sample the height and color. Each stroke is one undo step.'))
 dock.append(make('strong','Water plane'))
 input('level','Level (m)',view.water.toFixed(3))
 action('Set water level',()=>{
  const level=fields.level.valueAsNumber
  if(!fields.level.checkValidity()||!Number.isFinite(level))throw Error('Enter a water level from 0 to 255.99 m')
  return change('terrain',{water:Math.round(level*256)})
 })
 action('Use terrain default',async()=>{
  await change('terrain',{water:-1,baseLevel:0})
  fields.level.value=view.water
 })
 action('Clear brush edits',()=>{if(confirm('Clear the height, color and texture changes?'))return change('terrain',{clear:true})})
 let samples,last
 const read=(x,y)=>view.edits.get(key(x,y))||[-1,-1,0]
 const clamp=(v,a,b)=>Math.min(b,Math.max(a,v))
 const fixed=v=>clamp(Math.round(v*256),0,65535)
 const restore=()=>{for(const [k,entry] of samples)if(entry.old)view.edits.set(k,entry.old);else view.edits.delete(k)}
 function paint(p){
  if(!p)return
  if(last){
   const {x,y}=last
   const d=Math.hypot(p.x-x,p.y-y)
   const spacing=Math.max(.5,+fields.radius.value*.2)
   if(d<spacing)return
   const n=Math.min(256,Math.ceil(d/spacing))
   for(let j=1;j<n;j++)dab({x:x+(p.x-x)*j/n,y:y+(p.y-y)*j/n})
  }
  last=p
  dab(p)
 }
 function dab(p){
  const r=+fields.radius.value,op=fields.tool.value,force=+fields.amount.value
  const updates=[]
  for(let x=Math.floor(p.x-r);x<=p.x+r;x++)for(let y=Math.floor(p.y-r);y<=p.y+r;y++){
   const d=fields.shape.value==='Round'?Math.hypot(x-p.x,y-p.y):Math.max(Math.abs(x-p.x),Math.abs(y-p.y))
   const t=Math.min(1,(1-d/r)/Math.max(.00001,1-fields.hardness.value*.01))
   if(t<=0||x< -32768||x>32767||y< -32768||y>32767)continue
   const weight=t*t*(3-2*t)
   const z=view.soil(x,y)
   let [height,color,opacity]=read(x,y)
   if(op==='Raise'||op==='Lower')height=fixed(z+(op==='Raise'?1:-1)*force*weight)
   if(op==='Smooth'){
    const mean=(view.soil(x-1,y)+view.soil(x+1,y)+view.soil(x,y-1)+view.soil(x,y+1))*.25
    height=fixed(z+(mean-z)*Math.min(1,force*weight))
   }
   if(op==='Flatten')height=fixed(z+(+fields.height.value-z)*Math.min(1,force*weight))
   if(op==='Paint'){
    const from=view.color(x,y),to=parseInt(fields.color.value.slice(1),16),alpha=Math.min(1,weight*force)
    color=0
    for(const shift of [0,8,16])
     color|=Math.round(((from>>shift)&255)*(1-alpha)+((to>>shift)&255)*alpha)<<shift
   }
   if(op==='Texture'||op==='Erase layer'){
    const shift=8*layer(),old=(opacity>>shift)&255,amount=Math.min(1,force*weight)
    const value=Math.round(old+((op==='Texture'?255:0)-old)*amount)
    opacity=(opacity&~(255<<shift))|(value<<shift)
   }
   if(op==='Clear color')color=-1
   if(op==='Restore'){height=color=-1;opacity=0}
   updates.push([x,y,height,color,opacity])
  }
  for(const row of updates){
   const [x,y,a,b,w]=row,k=key(x,y)
   if(!samples.has(k))samples.set(k,{old:view.edits.get(k)})
   samples.get(k).row=row
   if(a<0&&b<0&&!w)view.edits.delete(k)
   else view.edits.set(k,[a,b,w])
  }
  view.center=null
 }
 return {
  start(point,sample){
   if(!point)return false
   if(sample){
    const x=Math.round(point.x),y=Math.round(point.y)
    fields.height.value=view.soil(x,y).toFixed(3)
    fields.color.value='#'+view.color(x,y).toString(16).padStart(6,'0')
    return false
   }
   if(['Texture','Erase layer'].includes(fields.tool.value)&&!view.paintTiles[layer()])
    throw Error('Use a preset or import a ground texture first')
   for(const k of ['radius','amount','height','hardness']){
    if(!fields[k].value||!fields[k].reportValidity())return false
   }
   last=null;samples=new Map()
   paint(point)
   return true
  },
  move:paint,
  hover(point){view.brush=point?{...point,square:fields.shape.value==="Square",radius:+fields.radius.value}:null},
  async end(commit){
   const edits=[...samples.values()].map(s=>s.row)
   restore();samples=null;view.center=null
   if(commit&&edits.length)await change('terrain',{cells:edits})
   view.draw()
  }
 }
}

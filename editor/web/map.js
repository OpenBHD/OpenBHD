// Orthographic mission overview. Reuse a shaded terrain raster while the camera moves.
export function overview(canvas,view,select,position){
 const c=canvas.getContext('2d'),land=document.createElement('canvas')
 const size=640
 land.width=land.height=size
 let cached,water,frame,base,zoom,center,drag,points=[]
 function fit(){
  const items=view.objects.filter(o=>o.type===6001||o.partition!==1)
  const coords=k=>(items.length?items:view.objects).map(o=>o[k]).sort((a,b)=>a-b)
  const x=coords('x'),y=coords('y')
  center={x:(x[0]+x.at(-1))/2,y:(y[0]+y.at(-1))/2}
  zoom=base=Math.max(200,x.at(-1)-x[0]+80,y.at(-1)-y[0]+80)
  cached=null
 }
 function raster(){
  const g=land.getContext('2d'),image=g.createImageData(size,size)
  for(let y=0,i=0;y<size;y++)for(let x=0;x<size;x++){
   const a=Math.round(center.x+zoom*(x/size-.5)),b=Math.round(center.y-zoom*(y/size-.5))
   const h=view.soil(a,b),depth=view.water-h
   const col=depth>0?0x3b7888:view.color(a,b)
   const shade=depth>0?Math.max(.55,1-depth*.1):Math.max(.5,Math.min(1.25,1+(h-view.soil(a-1,b+1))*.24))
   for(const shift of [16,8,0])image.data[i++]=((col>>shift)&255)*shade
   image.data[i++]=255
  }
  g.putImageData(image,0,0)
  cached=view.edits;water=view.water
 }
 function draw(){
  if(!canvas.clientWidth||!view.camera||!view.objects?.length)return
  if(frame!==view.sceneID){fit();frame=view.sceneID}
  if(!cached||cached!==view.edits||water!==view.water)raster()
  const w=canvas.width=canvas.clientWidth,h=canvas.height=canvas.clientHeight
  const s=Math.min(w,h),ratio=s/zoom,x=a=>w/2+(a-center.x)*ratio,y=b=>h/2-(b-center.y)*ratio
  c.fillStyle='#232425';c.fillRect(0,0,w,h)
  c.drawImage(land,(w-s)/2,(h-s)/2,s,s)
  c.beginPath();c.rect((w-s)/2,(h-s)/2,s,s);c.clip()
  const big=s>230
  if(big){
   const step=10**Math.ceil(Math.log10(zoom*48/s))
   c.fillStyle="#fff";c.strokeStyle="#10101055";c.font="11px monospace"
   for(let i=0;i<=zoom/step;i++){
    const a=step*(Math.ceil((center.x-zoom/2)/step)+i),b=step*(Math.ceil((center.y-zoom/2)/step)+i)
    c.beginPath();c.moveTo(x(a),0);c.lineTo(x(a),h);c.moveTo(0,y(b));c.lineTo(w,y(b));c.stroke()
    if(x(a)>(w-s)/2+32)c.fillText(a,x(a)+2,(h-s)/2+13)
    if(y(b)>(h-s)/2+26)c.fillText(b,(w-s)/2+2,y(b)-3)
   }
  }
  points=[]
  const routes=new Map()
  for(const [i,o] of view.objects.entries()){
   if(!view.visible(o)&&i!==view.selected)continue
   if(!big&&o.partition===1&&i!==view.selected)continue
   const a=x(o.x),b=y(o.y)
   points.push({a,b,i})
   if(o.type===6005){
    if(!routes.has(o.route))routes.set(o.route,[])
    routes.get(o.route).push(o)
   }
   c.fillStyle=o.type===6001?'#9aff84':o.partition===1?'#433729':['#ffde74','#1549d0','#cf1709','#127537'][o.team]||'#f7d678'
   const r=o.type===6001?4:o.partition===1?1:big?2:1.5
   c.fillRect(a-r,b-r,2*r,2*r)
   if(r>=2){c.strokeStyle='#191917';c.strokeRect(a-r,b-r,2*r,2*r)}
  }
  c.strokeStyle='#ffdb66'
  for(const route of routes.values()){
   c.beginPath()
   for(const o of route.sort((a,b)=>a.waypoint-b.waypoint))c.lineTo(x(o.x),y(o.y))
   c.stroke()
  }
  const o=view.objects[view.selected]
  if(o){c.strokeStyle='#fff';c.strokeRect(x(o.x)-6,y(o.y)-6,12,12)}
  c.save();c.translate(x(view.camera.x),y(view.camera.y));c.rotate(view.camera.yaw*Math.PI/180)
  c.beginPath();c.moveTo(0,-11);c.lineTo(6,7);c.lineTo(0,4);c.lineTo(-6,7);c.closePath()
  c.fillStyle='white';c.fill();c.strokeStyle='black';c.stroke();c.restore()
  const length=10**Math.floor(Math.log10(zoom*.45))
  c.fillStyle='#121212bb';c.fillRect((w-s)/2,(h+s)/2-20,Math.max(length*ratio+12,64),20)
  c.fillStyle='#fff';c.fillText(length+' m',(w-s)/2+6,(h+s)/2-8);c.fillRect((w-s)/2+6,(h+s)/2-5,length*ratio,2)
 }
 function world(e){
  const scale=zoom/Math.min(canvas.width,canvas.height)
  const x=center.x+(e.offsetX-canvas.width/2)*scale,y=center.y-(e.offsetY-canvas.height/2)*scale
  return {x,y,z:view.height(x,y)}
 }
 canvas.oncontextmenu=e=>e.preventDefault()
 canvas.onpointerdown=e=>{
  canvas.setPointerCapture(e.pointerId)
  drag={x:e.offsetX,y:e.offsetY,center,pan:!!e.button}
 }
 canvas.onpointermove=e=>{
  if(!center)return
  position(world(e))
  if(!drag)return
  const dx=drag.x-e.offsetX,dy=drag.y-e.offsetY
  if(!drag.pan&&Math.hypot(dx,dy)<4)return
  drag.pan=true
  const factor=zoom/Math.min(canvas.width,canvas.height)
  center={x:drag.center.x+dx*factor,y:drag.center.y-dy*factor}
  cached=null;draw()
 }
 canvas.onpointercancel=()=>drag=null
 canvas.onpointerup=e=>{
  const click=drag&&!drag.pan
  drag=null
  if(!click)return
  const p=world(e)
  const item=points.findLast(q=>Math.hypot(q.a-e.offsetX,q.b-e.offsetY)<5)
  if(item)select(item.i,true)
  const camera=view.camera
  const height=Math.max(6,camera.z-view.height(camera.x,camera.y))
  Object.assign(camera,p,{z:p.z+height})
  view.draw()
 }
 canvas.onwheel=e=>{
  e.preventDefault()
  const p=world(e)
  zoom=Math.min(base*3,Math.max(40,zoom*Math.pow(1.25,Math.sign(e.deltaY))))
  const q=world(e)
  center={x:center.x+p.x-q.x,y:center.y+p.y-q.y}
  cached=null;draw()
 }
 return {draw,fit(){fit();draw()}}
}

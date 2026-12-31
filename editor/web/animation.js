import {renderer} from './asset_mesh.js'
import {channels,rest,validate,sample,model} from './animation_math.js'

export function animationCapture(view,track,frame){
 validate(track)
 if(!Number.isFinite(frame)||frame<0||frame>track.frames)throw Error('Frame outside clip.')
 const mesh=model(view,track.type),canvas=document.createElement('canvas')
 canvas.style.cssText='position:fixed;left:-2000px;width:960px;height:540px;visibility:hidden'
 document.body.append(canvas)
 let gpu
 try{
  gpu=renderer(canvas)
  gpu.load(mesh.at(track,frame),false)
  gpu.draw(mesh.center,mesh.size,2.25,.26,.95,false,view.tiles,null)
  return canvas.toDataURL()
 }finally{gpu?.close();canvas.remove()}
}

export async function animation(state,view,api,name){
 const names=new Map(view.objects.map(o=>[o.type,o.name]))
 const types=[...view.mesh].filter(([k,m])=>k>0&&m.data.length).map(([k])=>k)
 if(!types.length)throw Error('Load a mission with model previews first.')
 const selected=view.objects[view.selected]?.type
 const d=document.createElement('dialog')
 d.className='animation'
 d.innerHTML=`<h2>Model animation</h2>
 <div class="panes">
 <div class="pane">
  <div class="bar">Model<select name="type" aria-label="Model"></select><button name="new">New clip</button>
  <button name="fit">Fit</button><label><input name="wire" type="checkbox">Wireframe</label></div>
  <div class="screen"><canvas aria-label="Model preview"></canvas></div>
  <div class="bar">Drag to orbit. Wheel to zoom.<time class="end"></time></div>
  <canvas class="ruler" aria-label="Drag to scrub, double-click to add a key"></canvas>
  <div class="bar"><button name="first">Start</button><button name="prev">Prev key</button>
  <button name="play">Play</button><button name="next">Next key</button><button name="end">End</button>
  <label>Frame<input type="number" name="frame" min="0"></label>
  <select name="speed" aria-label="Playback speed"><option value=".25">0.25×</option><option value=".5">0.5×</option><option value="1" selected>1×</option><option value="2">2×</option></select></div>
 </div>
 <div class="pane">
  <fieldset><legend>Clip</legend><div class="bar">
   <label>End<input name="frames" type="number" min="1" max="3600"></label>
   <label>FPS<input name="fps" type="number" min="1" max="60"></label>
   <label><input name="loop" type="checkbox">Loop</label>
  </div></fieldset>
  <div class="bar">Track<select name="group" aria-label="Track"></select>
   <label><input type="checkbox" name="isolate">Isolate</label></div>
  <select class="keys" size="6" name="keys" aria-label="Keyframes"></select>
  <div class="bar"><button name="add">Insert key</button><button name="delete">Delete</button>
  <button name="copy">Copy</button><button name="paste">Paste</button></div>
  <div class="bar"><label>Move key to frame<input name="target" type="number" min="0"></label><button name="move">Move</button></div>
  <fieldset><legend>Key properties</legend>
   <div class="props"><label>Motion<select name="ease"><option value="linear">Linear</option><option value="smooth">Smooth</option><option value="hold">Hold</option></select></label></div>
   <div class="bar"><button name="reset">Reset pose</button><button class="end" name="undo">Undo</button><button name="redo">Redo</button></div>
  </fieldset>
 </div></div>
 <div class="bar project">Clips<select name="files" aria-label="Project clips"></select><button name="open">Open</button>
 <input type="text" name="name" placeholder="Clip name" maxlength="48" aria-label="Clip name">
 <button name="save">Save clip</button><input hidden type="file" name="file" accept=".json">
 <button name="import">Import JSON...</button><button name="export">Export JSON...</button>
 <button name="close">Close</button></div>
 <output role="status"></output>`
 const $=n=>d.querySelector('[name="'+n+'"]'),status=d.querySelector('output')
 const canvas=d.querySelector('.screen canvas'),ruler=d.querySelector('.ruler')
 const gpu=renderer(canvas),ctx=ruler.getContext('2d')
 const undo=[],redo=[]
 let track,mesh,frame=0,group='all',saved,copy,playing=0,drag,busy=false
 let ready=false
 let zoom=.95,yaw=2.25,pitch=.26
 const keys=()=>track.keys.filter(k=>k.group===group).sort((a,b)=>a.frame-b.frame)
 const current=()=>keys().find(k=>k.frame===frame)
 const dirty=()=>saved!==JSON.stringify(track)
 const discard=()=>!dirty()||confirm('Discard unsaved keyframe edits?')
 function info(message,error=false){
  status.textContent=message
  status.classList.toggle('failure',error)
 }
 function stop(){
  cancelAnimationFrame(playing);playing=0
  $('play').textContent='Play'
 }
 function draw(){
  gpu.draw(mesh.center,mesh.size,yaw,pitch,zoom,$('wire').checked,view.tiles,
   $('isolate').checked&&group!=='all'?[...mesh.tiles.keys()][+group]:null)
 }
 function timeline(){
  const w=ruler.width=ruler.clientWidth,h=ruler.height=ruler.clientHeight
  ctx.fillStyle='#1c2329';ctx.fillRect(0,0,w,h)
  const x=f=>8+(w-16)*f/track.frames
  const step=[1,2,5,10,20,30,60,120,240,480,960].find(n=>n*(w-16)>34*track.frames)||960
  for(let n=0;n<=track.frames;n+=step){
   ctx.fillStyle='#687785';ctx.fillRect(x(n),17,1,h)
   ctx.fillStyle='#d0d8e1';ctx.fillText(n,Math.min(w-24,x(n)-3),13)
  }
  for(const k of keys()){
   ctx.save();ctx.translate(x(k.frame),35);ctx.rotate(Math.PI/4)
   ctx.fillStyle=k.frame===frame?'#fff':'#e8b74b';ctx.fillRect(-4,-4,8,8);ctx.restore()
  }
  ctx.fillStyle='#ff7958';ctx.fillRect(x(frame)-1,16,2,h)
 }
 function seek(n){
  frame=Math.min(track.frames,Math.max(0,Math.round(n)))
  const pose=sample(track.keys,group,frame)
  for(const k of channels)$(k).value=+pose[k].toFixed(6)
  $('ease').value=pose.ease
  $('frame').value=frame
  $('keys').value=frame
  $('target').max=track.frames
  $('target').value=frame
  $('move').disabled=$('target').disabled=!current()
  $('add').disabled=!!current()
  $('delete').disabled=!current()||track.keys.length<=1
  $('paste').disabled=!copy
  $('prev').disabled=!keys().some(k=>k.frame<frame)
  $('next').disabled=!keys().some(k=>k.frame>frame)
  d.querySelector('time').textContent=(frame/track.fps).toFixed(3)+' s   of   '+(track.frames/track.fps).toFixed(3)+' s'
  gpu.load(mesh.at(track,frame),$('wire').checked,null,ready);ready=true
  draw();timeline()
 }
 function refresh(){
  $('keys').replaceChildren(...keys().map(k=>new Option(String(k.frame).padStart(4,'0')+'   '+(k.frame/track.fps).toFixed(3)+' s   '+k.ease,k.frame)))
  $('group').value=group;$('isolate').disabled=group==='all'
  $('frames').value=$('frame').max=track.frames
  $('fps').value=track.fps;$('loop').checked=track.loop
  $('undo').disabled=!undo.length;$('redo').disabled=!redo.length
  seek(frame)
 }
 function snapshot(){return {track,frame,group}}
 function history(from,to){
  stop();to.push(snapshot())
  const s=from.pop();track=s.track;frame=s.frame;group=s.group
  refresh()
 }
 function edit(next,destination=frame){
  stop()
  try{
   validate(next)
   undo.push(snapshot());if(undo.length>64)undo.shift()
   redo.length=0;track=next;frame=destination
   info('Unsaved changes. Save the clip, then save the mission.')
  }catch(e){info(e.message,true)}
  refresh()
 }
 function put(pose){
  const remaining=track.keys.filter(k=>k.group!==group||k.frame!==frame)
  edit({...track,keys:[...remaining,{...pose,group,frame}]})
 }
 function load(t,title,imported=false){
  stop()
  validate(t)
  const m=model(view,t.type)
  m.at(t,0)
  ready=false;track=t;mesh=m;group='all';frame=0;undo.length=redo.length=0
  saved=imported?'':JSON.stringify(track)
  $('name').value=title;$('type').value=t.type
  $('group').replaceChildren(new Option('Whole model','all'))
  for(const [tile,g] of mesh.tiles)$('group').add(new Option('Part '+g+'   '+(tile<0?'Solid':'Tile '+tile),g))
  refresh()
  info('Editing a property inserts a key at this frame. Preview tracks do not change game animations.')
 }
 function blank(type){
  load({version:1,type,fps:30,frames:60,loop:true,keys:[{group:'all',frame:0,...rest}]},'')
 }
 function files(list){
  $('files').replaceChildren(...list.map(n=>new Option(n,n)))
  $('open').disabled=!list.length
 }
 async function run(fn){
  if(busy)return
  stop();busy=true
  for(const node of d.children)node.inert=true
  try{await fn()}catch(e){info(e.message,true)}
  finally{busy=false;for(const node of d.children)node.inert=false}
 }
 async function open(n){
  const t=await api('animation_read',{name:n})
  load(t,n);$('files').value=n
 }
 for(const k of channels){
  const label=document.createElement('label'),input=document.createElement('input')
  input.type='number';input.name=k;input.step=k==='scale' ? .05 : k.length===1 ? .1 : 5
  input.onchange=()=>put({...sample(track.keys,group,frame),[k]:input.valueAsNumber})
  label.append(k==='scale'?'Scale':k.length===1?k.toUpperCase()+' m':k[1].toUpperCase()+' °',input)
  d.querySelector('.props').append(label)
 }
 for(const k of types.sort((a,b)=>a-b))$('type').add(new Option(k+'   '+(names.get(k)||'Object'),k))
 $('new').onclick=()=>{if(discard())blank(track.type)}
 $('type').onchange=()=>{if(discard())blank(+$('type').value);else $('type').value=track.type}
 $('group').onchange=()=>{stop();group=$('group').value;refresh()}
 $('keys').onchange=()=>{stop();seek(+$('keys').value)}
 $('frame').onchange=()=>{stop();seek(+$('frame').value)}
 for(const k of ['fps','frames','loop'])$(k).onchange=()=>edit({...track,[k]:k==='loop'?$(k).checked:+$(k).value})
 $('ease').onchange=()=>put({...sample(track.keys,group,frame),ease:$('ease').value})
 $('copy').onclick=()=>{stop();copy=sample(track.keys,group,frame);$('paste').disabled=false;info('Pose copied. Choose a frame and paste.')}
 $('paste').onclick=()=>put(copy)
 $('add').onclick=()=>put(sample(track.keys,group,frame))
 $('reset').onclick=()=>put(rest)
 $('target').onfocus=stop
 $('move').onclick=()=>{
  const n=$('target').valueAsNumber,key=current()
  if(n!==frame&&key)edit({...track,keys:track.keys.map(k=>k===key?{...k,frame:n}:k)},n)
 }
 $('delete').onclick=()=>edit({...track,keys:track.keys.filter(k=>k!==current())})
 $('undo').onclick=()=>history(undo,redo)
 $('redo').onclick=()=>history(redo,undo)
 $('first').onclick=()=>{stop();seek(0)}
 $('end').onclick=()=>{stop();seek(track.frames)}
 $('next').onclick=()=>{stop();seek(keys().find(k=>k.frame>frame)?.frame??track.frames)}
 $('prev').onclick=()=>{stop();seek(keys().reverse().find(k=>k.frame<frame)?.frame??0)}
 $('play').onclick=()=>{
  if(playing)return stop()
  if(frame===track.frames)seek(0)
  const base=frame,start=performance.now(),speed=+$('speed').value
  function tick(now){
   const n=base+Math.max(0,Math.floor((now-start)*speed*track.fps/1000))
   if(!track.loop&&n>=track.frames){stop();seek(track.frames);return}
   const next=n%(track.frames+1)
   if(next!==frame)seek(next)
   playing=requestAnimationFrame(tick)
  }
  $('play').textContent='Pause'
  playing=requestAnimationFrame(tick)
 }
 $('speed').onchange=()=>{if(playing){stop();$('play').click()}}
 for(const k of ['frame','frames','fps','ease',...channels])$(k).onfocus=stop
 $('wire').onchange=()=>seek(frame)
 $('isolate').onchange=draw
 $('fit').onclick=()=>{zoom=.95;yaw=2.25;pitch=.26;draw()}
 canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);drag=[e.clientX,e.clientY,yaw,pitch]}
 canvas.onpointermove=e=>{
  if(!drag)return
  yaw=drag[2]+(e.clientX-drag[0])*.01;pitch=Math.max(-1.57,Math.min(1.57,drag[3]+(e.clientY-drag[1])*.01));draw()
 }
 canvas.onlostpointercapture=()=>drag=null
 canvas.onwheel=e=>{e.preventDefault();zoom=Math.max(.01,Math.min(30,zoom*Math.exp(-e.deltaY*.001)));draw()}
 ruler.onpointerdown=e=>{stop();ruler.setPointerCapture(e.pointerId);ruler.onpointermove(e)}
 ruler.onpointermove=e=>{if(ruler.hasPointerCapture(e.pointerId))seek((e.offsetX-8)/(ruler.width-16)*track.frames)}
 ruler.ondblclick=()=>$('add').click()
 $('open').onclick=()=>{if(discard())run(()=>open($('files').value))}
 $('save').onclick=()=>run(async()=>{
  const name=$('name').value.trim()
  if(!/^[A-Za-z0-9_-]{1,48}$/.test(name))throw Error('Use 1 to 48 letters, digits, underscores or hyphens.')
  if([...$('files').options].some(o=>o.value===name)&&!confirm('Replace clip '+name+'?'))return
  const result=await api('animation_save',{name,track})
  files(result.animations);$('files').value=name;saved=JSON.stringify(track)
  info('Clip saved in memory. Save the mission to keep this change.')
 })
 $('import').onclick=()=>$('file').click()
 $('file').onchange=()=>run(async()=>{
  const f=$('file').files[0];$('file').value=''
  if(!f||!discard())return
  if(f.size>1024*1024)throw Error('Animation JSON must be under 1 MiB.')
  load(JSON.parse(await f.text()),f.name.replace(/\.json$/i,''),true)
 })
 $('export').onclick=()=>{
  const a=document.createElement('a')
  a.href=URL.createObjectURL(new Blob([JSON.stringify(track)],{type:'application/json'}))
  a.download=($('name').value.trim()||'clip')+'.json';a.click()
  setTimeout(()=>URL.revokeObjectURL(a.href),30000)
 }
 $('close').onclick=()=>{if(!busy&&discard())d.close()}
 d.oncancel=e=>{if(busy||!discard())e.preventDefault()}
 d.onkeydown=e=>{
  e.stopPropagation()
  if(e.target.matches('input,select')||busy)return
  const action=e.ctrlKey?{KeyC:'copy',KeyV:'paste',KeyZ:'undo',KeyY:'redo',KeyS:'save'}[e.code]:
   {Space:'play',Insert:'add',Delete:'delete',Home:'first',End:'end'}[e.code]
  if(action){e.preventDefault();if(!e.repeat)$(action).click()}
  if(['ArrowLeft','ArrowRight'].includes(e.code)){e.preventDefault();stop();seek(frame+(e.code==='ArrowLeft'?-1:1))}
 }
 const observer=new ResizeObserver(()=>{draw();timeline()})
 d.onclose=()=>{stop();observer.disconnect();gpu.close();d.remove()}
 document.body.append(d);d.showModal()
 files(state.animations||[])
 blank(types.includes(selected)?selected:types[0])
 observer.observe(canvas);observer.observe(ruler)
 if(name)await run(()=>open(name))
}

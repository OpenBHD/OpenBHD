import {showDialog} from './titlebar.js'
import {patch,terrain} from './terrain.js'
import {motion,preference,shortcut} from './preferences.js'
import {tools} from './controls.js'
import {View} from './view.js'
import {workspace,element as $} from './workspace.js'
let layout,clipboard
const make=(tag,text='')=>Object.assign(document.createElement(tag),{textContent:text})
const paths={
 open:'M2 19V5h7l3 3h9v3M2 19l3-8h18l-3 8z',
 save:'M4 21V3h13l4 4v14z M8 3v6h8V3M8 21v-8h9v8',
 undo:'M9 5L3 11l6 6M4 11h10q7 0 7 9',
 redo:'M15 5l6 6-6 6M20 11H10q-7 0-7 9',
 select:'M5 2l15 12-7 1-4 6z',
 move:'M12 2v20M2 12h20M9 5l3-3 3 3M9 19l3 3 3-3M5 9l-3 3 3 3M19 9l3 3-3 3',
 rotate:'M4 10a8 8 0 1 1 2 8M4 4v7h7',
 height:'M12 2v16M8 6l4-4 4 4M4 15l-2 6h20l-2-6',
 grid:'M3 3h18v18H3zM9 3v18M15 3v18M3 9h18M3 15h18',
 markers:'M12 22q-14-13-5-18a9 9 0 0 1 10 0q9 5-5 18M12 8v4M10 10h4',
 routes:'M3 20h4v-4H3zM17 8h4V4h-4zM7 18h9a3 3 0 0 0 0-6H8a3 3 0 0 1 0-6h9',
 areas:'M4 4h16v16H4zM1 8h7V1M16 23v-7h7',
 focus:'M3 8V3h5M16 3h5v5M21 16v5h-5M8 21H3v-5M8 12h8M12 8v8',
 plan:'M2 6l7-3 6 3 7-3v15l-7 3-6-3-7 3zM9 3v15M15 6v15',
 play:'M6 3l14 9-14 9z',
 check:'M3 12l6 6L21 5',
 box:'M3 7l9-5 9 5v10l-9 5-9-5zM3 7l9 5 9-5M12 12v10',
 unit:'M8 8a4 4 0 1 1 8 0a4 4 0 1 1-8 0M4 21v-2q0-6 8-6t8 6v2z',
 start:'M6 22V3h14l-4 5 4 5H6',
 car:'M2 17v-6l4-1 3-5h9l2 6h2v6h-3M14 17H9M4 17a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0M14 17a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0M6 10h13',
 script:'M8 6l-6 6 6 6M16 6l6 6-6 6M14 3l-4 18',
 events:'M4 4h5v5H4zM15 15h5v5h-5zM7 9v8h8M12 6h8M17 3l3 3-3 3',
 settings:'M3 6h18M3 12h18M3 18h18M8 4v4M16 10v4M9 16v4',
 new:'M4 3h11l5 5v13H4zM8 13h8M12 9v8'
}
function icon(key){
 const svg=document.createElementNS('http://www.w3.org/2000/svg','svg')
 svg.setAttribute('viewBox','0 0 24 24')
 svg.innerHTML='<path fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round" d="'+paths[key]+'"/>'
 return svg
}
let brush,state,view,index,library,placing,mode='select',drag,busy=false,timer
const current=()=>state.objects[index]
function notice(msg,delay=4500){
 clearTimeout(timer);$('notice').hidden=false;$('notice').textContent=msg
 if(delay)timer=setTimeout(()=>$('notice').hidden=true,delay)
}
function error(e){notice(e.message||String(e),0)}
window.addEventListener('unhandledrejection',e=>error(e.reason))
window.addEventListener('error',e=>error(e.error||e.message))
async function api(op,args={}){
 const res=await fetch('/api',{method:'POST',headers:{'X-Session':location.hash.slice(1),'Content-Type':'application/json'},body:JSON.stringify({op,args,revision:state?.revision})})
 if(!res.ok)throw Error((await res.json()).error)
 return op==='world'||['playtest_capture','debug_capture','mod_download'].includes(op)?res.arrayBuffer():res.json()
}
function button(id,label,fn,parent,show=true){
 const b=make('button')
 b.id=id;b.title=label;b.onclick=fn
 if(paths[id])b.append(icon(id))
 if(show)b.append(make('span',label))
 parent.append(b)
 return b
}
function kind(o){
 if(o.type===6001)return 'start'
 if(o.type===6005)return 'routes'
 if(o.partition===0)return "car"
 if(o.partition===3)return 'unit'
 return 'box'
}
function list(){
 const query=$('search').value.toLowerCase(),filter=$('filter').value
 const frag=document.createDocumentFragment()
 let n=0
 ;(library||state.objects).forEach((o,i)=>{
  const k=kind(o)
  if(filter&&filter!==k||![o.name,o.model,o.id,o.type].join(' ').toLowerCase().includes(query))return
  n++
  const b=make('button')
  b.className='row '+k
  b.title=o.model+' • Type '+o.type
  b.append(icon(k),make('span',o.name),make('b',library?o.type:'#'+o.id))
  if(!library){
   b.id='obj'+i;b.classList.toggle('active',i===index)
   b.onclick=()=>select(i);b.ondblclick=()=>{view.focus(o);tab('infoTab')}
  }else b.onclick=()=>{
   placing=o;notice('Click terrain to place '+o.name+'. Esc cancels.',0)
   $('list').querySelector('.active')?.classList.remove('active');b.classList.add('active')
  }
  if(library){
   b.title+='   Double-click for model'
   b.ondblclick=()=>{placing=null;preview(o)}
  }
  frag.append(b)
 })
 $('list').replaceChildren(frag)
 $('count').textContent=(library?'Types':'Mission objects')+'   •   '+n.toLocaleString('en-US')
}
function select(i,scroll=false){
 if(!state.objects[i])return
 $('obj'+index)?.classList.remove('active')
 index=view.selected=i
 const b=$('obj'+index)
 b?.classList.add('active')
 if(scroll)b?.scrollIntoView({block:'nearest'})
 const o=current()
 $('detail').replaceChildren(make('strong',o.name),make('b','SSN '+o.id),make('span','   •   Type '+o.type+'   '+(o.model==='null'?'':o.model)))
 $('properties').replaceChildren()
 const groups={
  Transform:{x:'East  X',y:'North  Y',z:'Height  Z',heading:'Heading °'},
  Assignment:{group:'Group',[o.type===6001?'stance':'team']:o.type===6001?'Stance':'Team',route:'Route',waypoint:'Waypoint',waypointDistance:'Radius'},
  Behavior:{alert:'Alert',fov:'Field of view',attackDistance:'Attack range',advancement:'Advance',attributes:'Flags',removeIfMore:'Max players',removeIfLess:'Min players'}
 }
 for(const [title,fields] of Object.entries(groups)){
  const section=make('section')
  for(const [k,label] of Object.entries(fields)){
   const field=make('label',label),input=make('input')
   input.type='number';input.step='xyz'.includes(k)?'.1':'1'
   input.value=+o[k].toFixed(4);input.id='prop-'+k
   input.onchange=()=>change('edit',{index:i,fields:{[k]:input.valueAsNumber}}).catch(e=>{input.value=o[k];error(e)})
   field.append(input);section.append(field)
  }
  $('properties').append(make('h3',title),section)
 }
 view.draw()
}
function tab(id){
 brush=null;view.brush=null;$('sculpt').hidden=true
 for(const key of ['scene','library','infoTab'])$(key).classList.toggle('active',key===id)
 $('inventory').hidden=id==='infoTab'
 $('inspector').hidden=id!=='infoTab'
}
function scene(){
 tab('scene')
 library=placing=null
 $('library').classList.remove('active');$('scene').classList.add('active')
 $('hint').textContent='Double-click to focus'
 $('search').value='';$('filter').value=''
 list()
}
async function refresh(next,op){
 const reset=next.scene!==state?.scene
 state=next
 if(reset||state.objects.some(o=>!view.types?.has(o.type))){
  view.types=new Set(state.objects.map(o=>o.type))
  notice('Reading terrain and objects…',0)
  const raw=await api('world')
  view.load(raw);layout.load(raw)
  $('notice').hidden=true
 }
 patch(view,state)
 view.objects=state.objects;view.areas=state.areas;layout.sync(state)
 if(reset){
  clipboard=null
  $('paste').disabled=$('pasteCenter').disabled=true
 }
 if(reset||op==='place'||op==='paste'){scene();tab('infoTab')}
 else list()
 $('mission').replaceChildren(make('b',state.code),make('span',state.title+(state.dirty?' *':'')))
 document.title=state.title+(state.dirty?' *':'')+' - DFBHD Mission Editor'
 const slot=reset?1:+$('slot').value
 $('slot').replaceChildren(...Array.from({length:state.starts},(_,i)=>new Option('Start '+(i+1),i+1)))
 $('slot').value=Math.min(slot,state.starts)
 $('undo').disabled=!state.undo;$('redo').disabled=!state.redo
 $('mcp').textContent=state.mcp?'MCP ON':'MCP OFF'
 $('info').textContent=state.objectCount+' objects     '+state.eventCount+' events     '+state.starts+' start'+(state.starts===1?'':'s')
 select(reset||!['save','event','area','script_replace'].includes(op)?state.selected:index)
 if(reset){view.focus(current(),true);position(current())}
 document.body.dataset.ready='yes'
}
async function change(op,args={}){
 if(busy)throw Error('Wait for the previous edit')
 busy=true
 try{await refresh(await api(op,args),op)}
 catch(e){if(current())view.draw();throw e}
 finally{busy=false}
}
async function poll(){
 try{
  if(busy||drag)return
  const {revision,request:r}=await api('status')
  if(busy||drag)return
  if(state.revision!==revision)await refresh(await api('state'))
  if(!r)return
  const reply={id:r.id}
  try{
   if(r.revision!==state.revision)throw Error('Mission changed')
   if(r.op==='viewport_focus'){select(r.args.index,true);view.focus(current())}
   if(r.op==='viewport_camera'){view.camera=r.args;view.draw()}
   if(!r.op.startsWith('viewport_'))Object.assign(reply,await (await import('./studio.js')).studioRequest(r.op,r.args,api,view))
   else if(r.op==='viewport_capture')reply.png=view.capture()
   else reply.camera=view.camera
  }catch(e){reply.error=e.message}
  await api('reply',reply)
 }catch(e){error(e)}
 finally{setTimeout(poll,350)}
}
async function controls(){
 function choose(key){
  if(brush)tab('infoTab')
  $(mode).classList.remove('active');mode=key;$(key).classList.add('active');placing=null
 }
 await tools({api,$,make,button,view,choose,file,change,focus,panel,layout:k=>layout.command(k)})
 layout=workspace({view,select,position,make})
 $('infoTab').onclick=()=>{tab('infoTab');placing=null}
 $('play').onclick=async()=>{notice('Validating playtest…',0);const result=await api('play',{start:+$('slot').value});notice(result.updated?'Press F6 in the playtest to load your changes':'Playtest started')}
 for(const [k,title] of Object.entries({'':'All objects',unit:'Units',car:'Vehicles',box:'Other objects',routes:'Waypoints',start:'Player starts'}))$('filter').add(new Option(title,k))
 $('search').oninput=$('filter').onchange=list
 $('scene').onclick=scene
 $('library').onclick=async()=>{
  notice('Indexing installed missions…',0)
  library=await api('library')
  $('notice').hidden=true
  tab('library')
  $('hint').textContent='Choose a type, then click terrain'
  $('search').value='';$('filter').value='';list()
 }
 for(const [k,title] of Object.entries({center:'Focus',drop:'Ground',copy:'Copy',paste:'Paste',duplicate:'Duplicate',remove:'Delete',replace:'Replace...',markerTool:'Marker...'}))
  button(k,title,()=>k==='markerTool'?panel('markers'):operation(k),$('actions'))
 button('pasteCenter','Paste at view center',()=>operation('pasteCenter'),document.body).hidden=true
 $('copy').title='Copy the selected objects'
 $('paste').title='Paste a copy two metres farther east each time'

}
async function init(){
 view=new View($('world'),$('overlay'))
 await controls()
 await refresh(await api('state'))
 if(state.mcp)poll()
 input()
 const guide=preference('guide')
 if(!state.mcp&&(!guide.seen||guide.again))panel('welcome')
}
init().catch(error)
function focus(key){
 const o=current()
 if(key==='plan'){
  view.camera={x:o.x,y:o.y,z:o.z+350,yaw:0,pitch:-90,span:110}
  view.draw()
 }else view.focus(o)
}
async function replaceObject(o){
 if(o.partition===2)throw Error('Edit a marker in its properties')
 const items=(await api('library')).filter(item=>item.partition===o.partition).sort((a,b)=>a.name.localeCompare(b.name))
 const add=dialog('Replace '+o.name,'Replace',d=>change('replace',{index,type:+d.item.value}))
 const pick=add('item','New type',items.map(item=>item.type))
 Array.from(pick.options).forEach((opt,i)=>opt.textContent=items[i].name+' ('+items[i].type+')')
 pick.value=o.type
 add('','Keeps the serial number, position, heading and orders.')
}
async function clipboardCommand(k){
 if(busy||drag)return
 const panel=document.getElementById('scene-tools')
 const group=panel&&!panel.querySelector('.scene-body').hidden?panel:null
 if(k==='duplicate'){
  if(group)return group.duplicateSelection()
  return change(k,{index,fields:{x:current().x+2}})
 }
 if(k==='copy'){
  busy=true
  try{
   const indices=group?group.selection():[index]
   const result=await api('copy',{indices})
   clipboard={...result,offset:0}
   $('paste').disabled=$('pasteCenter').disabled=false
   notice('Copied '+result.count+(result.count===1?' object':' objects'))
  }finally{busy=false}
  return
 }
 if(!clipboard)return
 const clip=clipboard,center=k==='pasteCenter'
 const args={id:clip.id,center,x:clip.offset+2}
 if(center){
  const hit=view.ground(view.canvas.width/2,view.canvas.height/2)
  if(!hit)return notice('Aim the center of the view at terrain')
  args.x=snap(hit.x);args.y=snap(hit.y)
  args.z=view.support(args.x,args.y)
 }
 if(group)await group.pasteSelection(args)
 else await change('paste',args)
 if(!center)clip.offset=args.x
 notice('Pasted '+clip.count+(clip.count===1?' object':' objects'))
}
function operation(k){
 if(['copy','paste','pasteCenter','duplicate'].includes(k))
  return clipboardCommand(k)
 const o=current()
 if(k==='replace')return replaceObject(o)
 if(k==='center')return view.focus(o)
 if(k==='drop')return change('edit',{index,fields:{z:view.support(o.x,o.y,o)}})
 if(k==='remove'&&confirm('Delete '+o.name+' #'+o.id+'? Script references will need review.'))return change(k,{index})
}
function snap(n){
 const unit=$('snapping').checked?+$('snap').value:0
 return unit?Math.round(n/unit)*unit:n
}
function position(o){
 $('pos').textContent=['x','y','z'].map(k=>k.toUpperCase()+': '+o[k].toFixed(2)).join('   ')+' m'
}
function input(){
 const el=$('overlay'),keys=view.keys
 const ground=e=>view.ground(e.offsetX,e.offsetY)
 const scale=(axis,n)=>{
  const c=view.camera,[x,y,z]=view.axes[axis]
  c.x+=n*x;c.y+=n*y;c.z+=n*z
 }
 let frame
 function redraw(){if(!frame)frame=requestAnimationFrame(()=>{frame=0;view.draw()})}
 el.oncontextmenu=e=>e.preventDefault()
 el.onwheel=e=>{
  e.preventDefault()
  const cam=view.camera
  if(cam.span){
   const before=ground(e)
   cam.span=Math.min(440,Math.max(3,cam.span*Math.pow(1.2,Math.sign(e.deltaY))))
   const after=ground(e)
   cam.x+=before.x-after.x;cam.y+=before.y-after.y
  }else scale(2,-Math.sign(e.deltaY)*(e.shiftKey?15:2))
  redraw()
 }
 el.onpointerdown=e=>{
  if(busy||drag)return
  el.setPointerCapture(e.pointerId)
  const hit=ground(e)
  if(brush&&e.button===0){
   if(brush.start(hit,e.shiftKey)){drag={action:'brush'};redraw()}
   return
  }
  if(placing&&e.button===0){
   if(!hit)return notice('Aim at the ground')
   const x=snap(hit.x),y=snap(hit.y)
   const fields={x,y,z:view.support(x,y),heading:placing.heading||0}
   if(placing.marker){
    const args=placing.marker
    if(args.kind!=='waypoint'){placing=null;$('notice').hidden=true}
    return change('marker',{...args,fields})
   }
   return change('place',{type:placing.type,fields})
  }
  if(!e.button){
   const picked=view.pick(e.offsetX,e.offsetY)
   if(picked>=0){select(picked,true);tab('infoTab')}
   if(mode==='select'||picked<0)return
  }
  drag={x:e.clientX,y:e.clientY,action:e.button===2&&!view.camera.span?'look':e.button?'pan':mode,hit,o:{...current()},cam:{...view.camera}}
 }
 el.onpointermove=e=>{
  if(!view.camera)return
  const hit=ground(e)
  if(hit)position(hit)
  if(brush){
   brush.hover(hit)
   if(drag?.action==='brush'){brush.move(hit);redraw();return}
   if(!drag)view.paint(el.width,el.height)
  }
  if(!drag)return
  const dx=e.clientX-drag.x,dy=e.clientY-drag.y,{action,o,cam}=drag
  if(action==='look'){
   view.camera.yaw=cam.yaw+dx*.25*preference('look')
   view.camera.pitch=Math.max(-90,Math.min(89,cam.pitch-dy*.25*preference('look')))
  }else if(action==='pan'){
   view.camera={...cam}
   const m=cam.span?2*cam.span/(el.height*1.62):.08
   scale(0,-dx*m);scale(1,dy*m)
  }else{
   if(action==='rotate')drag.fields={heading:Math.round(o.heading+dx)}
   if(action==='height')drag.fields={z:snap(o.z-dy*.06)}
   if(action==='move'&&hit&&drag.hit){
    const x=snap(o.x+hit.x-drag.hit.x),y=snap(o.y+hit.y-drag.hit.y)
    drag.fields={x,y,z:o.z+view.support(x,y,current())-view.support(o.x,o.y,current())}
   }
   Object.assign(current(),drag.fields)
  }
  redraw()
 }
 function finish(commit){
  if(!drag)return
  if(drag.action==='brush'){drag=null;return brush.end(commit)}
  const {o,fields}=drag
  drag=null
  if(fields){
   Object.assign(current(),o)
   if(commit)return change('edit',{index,fields})
   view.draw()
  }
 }
 el.onpointerup=()=>finish(true)
 el.onpointercancel=()=>finish(false)
 el.ondblclick=()=>{if(!placing)view.focus(current())}
 let last=0
 function fly(now){
  if(!keys.size)return
  const d=Math.min(.08,(now-last)*.001)*(keys.has('ShiftLeft')?55:12)*preference('speed')
  last=now
  const axis=(a,b)=>Number(keys.has('Key'+a))-Number(keys.has('Key'+b))
  scale(0,d*axis('D','A'));scale(view.camera.span?1:2,d*axis('W','S'))
  view.camera.z+=d*axis('E','Q')
  view.draw();requestAnimationFrame(fly)
 }
 window.onblur=()=>{keys.clear();finish(false)}
 window.onkeyup=e=>keys.delete(motion(e.code))
 window.onkeydown=e=>{
  if(document.querySelector('dialog[open]')||e.target.isContentEditable||e.target.matches('input:not([type=checkbox]),textarea,select'))return
  const key=e.key.toLowerCase()
  if(key==='escape'){finish(false);placing=null;$('notice').hidden=true;return}
  if(busy||drag)return
  const command=shortcut(e)
  if(command==='copy'&&window.getSelection()?.toString())return
  if(command){e.preventDefault();if(!e.repeat)$(command)?.click();return}
  if(e.ctrlKey||e.metaKey||e.altKey)return
  const code=motion(e.code)
  if(['KeyW','KeyA','KeyS','KeyD','KeyQ','KeyE','ShiftLeft'].includes(code)){
   if(!keys.size){last=performance.now();requestAnimationFrame(fly)}
   keys.add(code)
  }
 }
 window.onbeforeunload=e=>{if(state.dirty||document.querySelector('dialog[open]')){e.preventDefault();e.returnValue=true}}
}
function dialog(title,action,apply){
 const d=make('dialog'),data={},rev=state.revision
 const warning=make('p'),buttons=make('div')
 buttons.className='buttons'
 d.append(make('h2',title),warning,buttons)
 if(apply)button('cancel','Cancel',()=>d.close(),buttons)
 else buttons.remove()
 if(apply)button('apply',action,async()=>{
  try{
   if(rev!==state.revision)throw Error('Document changed. Reopen this panel.')
   await apply(data)
   d.close()
  }catch(e){warning.textContent=e.message}
 },buttons).className='primary'
 document.body.append(d)
 d.onclose=()=>d.remove()
 showDialog(d)
 return (name,title,value,kind='text')=>{
  if(!name){warning.before(make('pre',title));return}
  const label=make('label',title),el=make(Array.isArray(value)?'select':'input')
  if(Array.isArray(value)){
   for(const opt of value)el.add(new Option(opt||'Installed campaign',opt))
  }else{
   el.type=kind;el.value=value
  }
  el.id='field-'+name;data[name]=el
  label.append(el);warning.before(label)
  return el
 }
}
async function encoded(el){
 const file=el.files[0]
 if(!file)return ''
 if(file.size>12*1024**2)throw Error('Import exceeds 12 MiB')
 const bytes=new Uint8Array(await file.arrayBuffer())
 let raw=''
 for(let i=0;i<bytes.length;i+=4096)raw+=String.fromCharCode(...bytes.subarray(i,i+4096))
 return btoa(raw)
}
function file(k){
 if(k==='save'){
  const add=dialog('Save project','Save',async d=>{
   const name=d.name.value,replace=name===state.name
   if(replace&&!confirm('Replace the saved project?'))return Promise.reject(Error('Choose a new name to save a copy.'))
   await change('save',{name,replace})
   notice('Saved '+name)
  })
  add('name','Project name',state.name||state.code+'_01').select()
  return
 }
 const blank=k==='new'
 const add=dialog(blank?'New mission':'Open mission',blank?'Create':'Open',async d=>{
  if(state.dirty&&!confirm('Discard unsaved edits?'))throw Error('Open cancelled')
  const args={code:d.code.value}
  if(blank){
   args.blank=d.title.value.trim()
   if(!args.blank)throw Error('Enter a mission title')
  }else{
   args.name=d.name.value
   args.bms=await encoded(d.bms);args.wac=await encoded(d.wac)
   if(args.wac&&!args.bms||args.bms&&args.name)throw Error('Choose a BMS and its matching base campaign')
  }
  await change('open',args)
 })
 if(blank)add('title','Title','New mission')
 else add('name','Project',['',...state.projects])
 const codes=add('code','Base mission',state.codes)
 for(const option of codes.options)option.textContent=option.value+'   '+state.titles[option.value]
 codes.value=state.code
 if(!blank){
  add('bms','Import BMS','','file').accept='.bms'
  add('wac','Optional WAC','','file').accept='.wac'
 }
}
async function preview(o,textures=false){
 const {assets}=await import('./assets.js')
 if(textures||!o||o.partition===2||view.mesh.has(o.type))return assets(view,o?.type,textures)
 notice('Loading '+o.name+'…',0)
 const data=await api('world',{type:o.type})
 const memory=new DataView(data),read=i=>memory.getInt32(i,true)
 const side=read(4),images=read(28),count=read(32)
 let offset=36+4*side*side+6*1024*1024
 const tiles=Array.from({length:images},()=>{offset+=65536;return new Uint8Array(data,offset-65536,65536)})
 const mesh=new Map()
 for(let i=0;i<count;i++){
  const type=read(offset),n=read(offset+4)
  mesh.set(type,{data:new Float32Array(data,offset+8,n*8)})
  offset+=8+n*32
 }
 $('notice').hidden=true
 if(!mesh.has(o.type))throw Error('No preview geometry for '+o.name)
 assets(view,o.type,false,{objects:[o],tiles,mesh})
}
async function panel(k){
 if(k==='batch'){
  placing=null;tab('infoTab')
  return (await import('./scene_edit.js')).sceneEdit({view,get:()=>state,change,api,select,make,snap})
 }
 if(k==='mods')return (await import('./mods.js')).manager({get:()=>state,view,api,change,file,panel,notice})
 if(k==='debug')return (await import('./debug.js')).debuggerPanel(state,api)
 if(k==='welcome'||k==='lessons')return (await import('./learn.js')).learn({view,notice},k==='welcome')
 if(k==='animation'||k==='studio'){
  const doc=state
  const submit=async(op,args)=>{
   if(doc!==state)throw Error('Document changed. Reopen this editor.')
   const result=await api(op,args)
   if(['animation_save','asset_add','asset_remove'].includes(op)){
    Object.assign(doc,result,{dirty:true,undo:true,redo:false})
    $('undo').disabled=false;$('redo').disabled=true
    $('mission').querySelector('span').textContent=state.title+' *'
   }
   return result
  }
  if(k==='animation')return (await import('./animation.js')).animation(state,view,submit)
  return (await import('./studio.js')).studio(state,view,submit)
 }
 if(k==='models'||k==='textures')return preview(placing?.type?placing:current(),k==='textures')
 if(k==='environment')return (await import('./environment.js')).environment(view)
 if(k==='markers'){
  const next=Array.from({length:255},(_,i)=>i+1).find(n=>!state.objects.some(o=>o.type===6088&&o.waypoint===n))
  const add=dialog('Place marker','Place',async d=>{
   const kind=d.kind.selectedIndex
   const layer=['starts','routes','markers'][kind]
   if(!$(layer).checked)$(layer).click()
   tab('infoTab')
   placing={marker:{kind:['spawn','waypoint','destination'][kind],slot:+d.slot.value,route:+d.route.value,
    radius:+d.radius.value,loop:d.loop.selectedIndex===1,number:+d.number.value,effect:d.effect.value},heading:+d.heading.value}
   notice(kind===1?'Click to append waypoints. Esc finishes the route.':'Click to place the marker. Esc cancels.',0)
  })
  const kind=add('kind','Type',['Player start','Waypoint','Effect or teleport target'])
  add('slot','Player slot',Array.from({length:Math.min(4,state.starts+1)},(_,i)=>i+1)).value=Math.min(4,state.starts+1)
  const route=Array.from({length:124},(_,i)=>i+1).find(n=>!state.objects.some(o=>o.type===6005&&o.route===n))
  add('route','Route',route||1,'number')
  add('radius','Arrival radius (m)',5,'number')
  add('loop','At route end',['Stop','Loop'])
  add('number','Destination number',next||1,'number')
  add('effect','Effect name','')
  add('heading','Heading (degrees)',0,'number')
  kind.onchange=()=>['slot','route','radius','loop','number','effect'].forEach((key,i)=>{
   $('field-'+key).parentElement.hidden=kind.selectedIndex!==[0,1,1,1,2,2][i]
  })
  kind.onchange()
 }else if(k==='terrain'){
  document.querySelector('main').classList.remove('full')
  placing=null;tab('sculpt');$('inventory').hidden=true
  brush=terrain({$,make,view,change,close:()=>{tab('infoTab');view.draw()}})
 }else if(k==='cinematics'||k==='sound'){
  const {cinematics}=await import('./cinematics.js')
  const doc=state
  const submit=(op,args)=>{
   if(doc!==state)throw Error('Document changed. Reopen the cinematic editor.')
   return change(op,args)
  }
  const voice=async(op,args)=>{
   if(doc!==state)throw Error('Document changed. Reopen the cinematic editor.')
   const result=await api(op,args)
   if(op==='voice')Object.assign(doc,result,{dirty:true,undo:true})
   return result
  }
  if(k==='sound')return (await import('./sound.js')).sound(state,voice)
  cinematics(state,view,submit,voice)
 }else if(k==='benchmark'){
  const {benchmark}=await import('./benchmark.js')
  benchmark(state,view,api)
 }else if(k==='trace'){
  const add=dialog('Test mission opening','Run',async d=>{
   const args={start:+$('slot').value,seconds:+d.seconds.value}
   if(d.watch.value)args.ssn=+d.watch.value
   notice('Running neutral input simulation…',0)
   try{
    const result=await api('mission_trace',args)
    const {ssn,...camera}=args
    const data=await api('playtest_capture',camera)
    const bitmap=await createImageBitmap(new Blob([data],{type:'image/png'}))
    const screen=make('canvas')
    screen.width=bitmap.width;screen.height=bitmap.height
    screen.getContext('2d').drawImage(bitmap,0,0);bitmap.close()
    const lines=result.samples.map(s=>[s.seconds.toFixed(2).padStart(6),s.health.toString().padStart(4),s.carrier.toString().padStart(7),s.fired.toString().padStart(6),s.result,...(s.watched?.position||[]).map(n=>n.toFixed(2))].join('  '))
    const log=result.changes.map(c=>c.seconds.toFixed(2)+' s    Event '+c.event+'    '+c.state)
    const show=dialog('Simulation results')
    const report=document.querySelector('dialog:last-of-type')
    report.classList.add('trace')
    report.querySelector('h2').after(screen)
    show('',['  Time    HP  Vehicle   Fired  Result'+(ssn?'    Watched position':''),...lines,'',...log,result.omitted?result.omitted+' further changes omitted':''].join('\n'))
   }finally{$('notice').hidden=true}
  })
  add('seconds','Duration in seconds',5,'number')
  add('watch','Watch SSN (optional)','','number')
  add('','Simulate up to 30 seconds with no player input.\nUses the selected start and current unsaved changes.')
 }else if(k==='lan'){
  const add=dialog('LAN playtest','Start',async d=>{
   const mode=d.mode.value==='Host'?'host':'join'
   await api('play',{start:1,mode,revive:mode==='host'&&d.revive.value==='Enabled',players:+d.players.value,host:d.host.value,port:+d.port.value})
   notice('Co-op client launched')
  })
  const mode=add('mode','Session',['Host','Join'])
  const count=add('players','Players',[2,3,4])
  const revive=add('revive','Revive teammates',['Disabled','Enabled'])
  const host=add('host','Host IPv4','127.0.0.1')
  add('port','TCP port',17480,'number')
  add('','Use a trusted LAN. Each player needs the same mission files\nand native build. Close the current playtest before joining.')
  mode.onchange=()=>{host.disabled=mode.value==='Host';count.disabled=revive.disabled=!host.disabled}
  mode.onchange()
 }else if(k==='settings'){
  const add=dialog('Mission settings','Apply',d=>change('settings',{title:d.title.value,environment:d.env.value,saves:+d.saves.value,starts:+d.starts.value,fog:+d.fog.value,zoom:+d.zoom.value,reverse:d.reverse.selectedIndex===1}))
  add('title','Title',state.title)
  add('env','Environment',state.environment)
  add('fog','Fog level',state.fog,'number')
  add('zoom','Map zoom',state.zoom,'number')
  add('reverse','North marker',['Normal','Reverse']).selectedIndex=+state.reverse
  add('saves','Save limit',state.saveLimit,'number')
  add('starts','Player starts',[1,2,3,4]).value=state.starts
 }else if(k==='check'){
  const result=await api('validate')
  dialog('Mission validation')('',result.warnings.join('\n')+'\n'+result.report)
 }else{
  const {records}=await import('./records.js')
  const rev=state.revision
  records(k==='zones'?'areas':k,state,view,(op,args)=>{
   if(state.revision!==rev)throw Error('Mission changed. Reopen this panel.')
   return change(op,args)
  })
 }
}

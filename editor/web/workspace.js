import {showDialog, closeButton} from './titlebar.js'
import {overview} from './map.js'
import {View} from './view.js'
import {patch} from './terrain.js'
import {preference,saveWorkspace} from './preferences.js'

const children=new Map()
export function element(id){
 const found=document.getElementById(id)
 if(found)return found
 for(const {win} of children.values())if(!win.closed){
  try{const el=win.document.getElementById(id);if(el)return el}catch{}
 }
 return null
}
function restore(el){
 const child=children.get(el)
 if(!child)return
 children.delete(el)
 child.anchor.replaceWith(el)
 child.win.close()
}
function detach(el,title,width){
 if(children.has(el))return restore(el)
 const win=window.open('','','popup,width='+width+',height=740')
 if(!win)throw Error('Allow popup windows for this editor first.')
 const doc=win.document
 doc.title=title
 for(const sheet of document.querySelectorAll('link[rel=stylesheet]'))doc.head.append(sheet.cloneNode())
 const theme=()=>{
  const root=document.documentElement
  Object.assign(doc.documentElement.dataset,root.dataset)
  for(const key of ['surface','field','ink','accent','onAccent']){
   const name='--skin-'+key
   doc.documentElement.style.setProperty(name,root.style.getPropertyValue(name))
  }
 }
 const observer=new MutationObserver(theme)
 observer.observe(document.documentElement,{attributes:true});theme()
 doc.body.className='floating'
 const anchor=document.createComment(title)
 el.replaceWith(anchor);doc.body.append(el)
 children.set(el,{win,anchor})
 win.addEventListener('pagehide',()=>{
  observer.disconnect()
  if(children.delete(el))anchor.replaceWith(el)
 },{once:true})
}
window.addEventListener('pagehide',()=>{for(const {win} of children.values())win.close()})

function layoutOptions(raw={}){
 const limit=(k,lo,hi,fallback)=>Number.isFinite(raw?.[k])?Math.round(Math.max(lo,Math.min(hi,raw[k]))):fallback
 const result={side:raw?.side==='right'?'right':'left',size:limit('size',202,500,222),
  mode:['map','dual'].includes(raw?.mode)?raw.mode:'single',ratio:limit('ratio',20,80,50),
  corner:limit('corner',0,3,1),miniSize:limit('miniSize',96,360,180)}
 for(const k of ['order','mini','horizontal','reverse','gridCollapsed','showCollapsed'])result[k]=raw?.[k]===true
 return result
}

function customize(make,config,layout,persist,detached){
 const d=make('dialog'),rows={},status=make('span')
 d.className='layout-editor'
 d.setAttribute('aria-label','Customize layout')
 d.append(make('h2','Customize layout'))
 const previous=layoutOptions(config),slots=config.slots.slice()
 let applied=false
 function preview(){
  for(const [k,update] of Object.entries(rows))update(config[k])
  layout(false)
 }
 function group(title){
  const box=make('fieldset')
  box.append(make('legend',title));d.append(box)
  return box
 }
 function option(box,title,key,choices){
  const label=make('label',title),input=make('select')
  const values=Object.values(choices)
  input.name=key
  for(const text of Object.keys(choices))input.add(new Option(text,text))
  input.onchange=()=>{config[key]=values[input.selectedIndex];preview()}
  rows[key]=v=>input.selectedIndex=values.indexOf(v)
  label.append(input);box.append(label)
 }
 function range(box,title,key,min,max,units){
  const label=make('label',title),input=make('input'),output=make('output')
  Object.assign(input,{type:'range',min,max,name:key})
  rows[key]=v=>{input.value=v;output.textContent=Math.round(v)+units}
  input.oninput=()=>{config[key]=+input.value;preview()}
  label.append(input,output);box.append(label)
 }
 const panel=group('Tool panel')
 option(panel,'Dock side','side',{Left:'left',Right:'right'})
 range(panel,'Panel width','size',202,500,' px')
 option(panel,'First section','order',{Grid:false,Show:true})
 option(panel,'Grid','gridCollapsed',{Expanded:false,Collapsed:true})
 option(panel,'Show','showCollapsed',{Expanded:false,Collapsed:true})
 const view=group('Viewports')
 option(view,'Second view','mode',{Off:'single','Mission map':'map','Camera B':'dual'})
 option(view,'Split','horizontal',{'Side by side':false,Stacked:true})
 option(view,'First pane','reverse',{'Main view':false,'Second view':true})
 range(view,'First pane size','ratio',20,80,'%')
 option(view,'Minimap','mini',{Hidden:false,Visible:true})
 option(view,'Corner','corner',{'Top right':0,'Bottom right':1,'Bottom left':2,'Top left':3})
 range(view,'Minimap size','miniSize',96,360,' px')
 const shelf=group('Saved layouts'),line=make('div'),pick=make('select')
 line.className='slot'
 pick.setAttribute('aria-label','Saved layouts')
 const load=make('button','Recall'),store=make('button','Store')
 function labels(){
  const index=pick.selectedIndex
  pick.replaceChildren()
  for(let i=0;i<3;i++){
   const v=config.slots[i]
   const detail=v?({single:'Single view',map:'Map',dual:'Dual cameras'}[v.mode]+', '+v.side+' panel'):'Empty'
   pick.add(new Option((i+1)+'   '+detail))
  }
  pick.selectedIndex=Math.max(index,0)
  load.disabled=!config.slots[pick.selectedIndex]
 }
 labels()
 pick.onchange=labels
 store.onclick=()=>{
  config.slots[pick.selectedIndex]=layoutOptions(config)
  status.textContent='Press Apply to save layout '+(pick.selectedIndex+1)+'.'
  labels()
 }
 load.onclick=()=>{Object.assign(config,config.slots[pick.selectedIndex]);preview()}
 line.append(pick,store,load);shelf.append(line)
 status.setAttribute('role','status')
 if(detached)status.textContent='Separate windows stay open until you dock them.'
 const actions=make('div'),reset=make('button','Defaults'),cancel=make('button','Cancel'),ok=make('button','Apply')
 actions.className='buttons'
 reset.onclick=()=>{Object.assign(config,layoutOptions());preview()}
 cancel.onclick=()=>d.close()
 ok.onclick=async()=>{
  d.inert=true
  try{
   await persist()
   applied=true;d.close()
  }catch{
   status.textContent='Could not save the layout.'
  }finally{d.inert=false}
 }
 d.onclose=()=>{
  if(!applied)Object.assign(config,previous,{slots})
  d.remove();layout(false)
 }
 actions.append(reset,cancel,ok)
 d.append(status,actions);document.body.append(d);preview();showDialog(d)
}

export function workspace({view,select,position,make}){
 const main=document.querySelector('main'),side=element('browser'),views=element('views')
 const other=element('other'),viewport=element('viewport'),map=element('missionMap')
 const mini=element('mini'),bar=element('auxBar'),split=element('splitter')
 const radar=overview(mini,view,select,position),atlas=overview(map,view,select,position)
 const old=preference('workspace')
 const clamp=(n,min,max,def)=>Number.isFinite(n)?Math.min(max,Math.max(min,n)):def
 const slots=Array.from({length:3},(_,i)=>old.slots?.[i]?layoutOptions(old.slots[i]):null)
 const config={...layoutOptions(old),saved:{},slots}
 for(const key of ['grid','show']){
  const section=element(key+'box'),button=make('button')
  button.title='Collapse or expand '+key
  button.setAttribute('aria-label',button.title)
  button.onclick=()=>{
   config[key+'Collapsed']=!config[key+'Collapsed']
   layout()
  }
  section.querySelector('legend').prepend(button)
 }
 for(const [key,camera] of Object.entries(old.saved||{}).slice(-10)){
  if(/^(BH|TS)\d\d-[123]$/.test(key)&&['x','y','z','yaw','pitch'].every(k=>Number.isFinite(camera?.[k])))
   config.saved[key]=camera
 }
 const persist=()=>saveWorkspace({...config,saved:{...config.saved},slots:config.slots.slice()})
 let second,world,state,dirty,cam
 function update(){
  if(!state||!view.camera)return
  if(config.mini)radar.draw()
  if(config.mode==='map')atlas.draw()
  if(config.mode!=='dual')return
  if(!second)second=new View(element('cameraB'),element('overlayB'))
  if(second.world!==world){second.load(world);second.world=world}
  if(second.sceneID!==state.scene){
   second.sceneID=state.scene;second.camera={...view.camera,yaw:view.camera.yaw+90}
  }
  patch(second,state)
  for(const key of ['objects','areas','flags','selected','spacing'])second[key]=view[key]
  second.draw()
 }
 function refresh(){
  if(!dirty)dirty=requestAnimationFrame(()=>{dirty=0;update()})
 }
 view.onDraw=refresh
 const observe=new ResizeObserver(refresh)
 observe.observe(map);observe.observe(mini)
 function layout(save=true){
  main.dataset.side=config.side
  main.style.setProperty('--side',config.size+'px')
  const first=element(config.order?'showbox':'gridbox')
  if(side.firstElementChild!==first)side.prepend(first)
  for(const key of ['grid','show']){
   const section=element(key+'box'),button=section.querySelector('legend button'),collapsed=config[key+'Collapsed']
   section.classList.toggle('collapsed',collapsed)
   button.setAttribute('aria-expanded',String(!collapsed))
   button.textContent=collapsed?'+':'−'
  }
  mini.style.setProperty('--minimap',config.miniSize+'px')
  views.dataset.reverse=String(config.reverse)
  split.setAttribute('aria-orientation',config.horizontal?'horizontal':'vertical')
  split.setAttribute('aria-valuenow',Math.round(config.ratio))
  element('sideGrip').setAttribute('aria-valuenow',Math.round(config.size))
  mini.hidden=!config.mini;mini.dataset.corner=config.corner
  views.dataset.arrangement=config.horizontal?'rows':'columns'
  views.style.setProperty('--ratio',config.ratio+'%')
  views.classList.toggle('pair',config.mode!=='single'&&!children.has(other))
  other.hidden=config.mode==='single'
  map.hidden=config.mode!=='map'
  element('cameraB').hidden=element('overlayB').hidden=config.mode!=='dual'
  element('mapLabel').textContent=config.mode==='map'?'Mission map':'Camera B'
  element('fitMap').hidden=map.hidden
  element('swap').hidden=!map.hidden
  refresh()
  if(save)persist()
 }
 function setMode(mode){
  if(mode==='single')restore(other)
  config.mode=mode;layout()
 }
 function control(id,label,action){
  const b=make('button',label);b.id=id;b.onclick=action;bar.append(b)
 }
 control('fitMap','Fit',()=>atlas.fit())
 control('swap','Swap',()=>{
  if(!second?.camera)return
  ;[view.camera,second.camera]=[second.camera,view.camera];view.draw()
 })
 control('detachView','Window',()=>command('detachView'))
 const closeView=closeButton(()=>setMode('single'),'Close second view')
 closeView.id='closeView';bar.append(closeView)
 const overlay=element('overlayB')
 overlay.oncontextmenu=e=>e.preventDefault()
 overlay.onpointerdown=e=>{
  overlay.setPointerCapture(e.pointerId)
  cam={x:e.clientX,y:e.clientY,button:e.button,c:{...second.camera}}
 }
 overlay.onpointermove=e=>{
  if(!cam)return
  const dx=e.clientX-cam.x,dy=e.clientY-cam.y,c=second.camera
  if(cam.button===2&&!c.span){
   c.yaw=cam.c.yaw+dx*.25;c.pitch=clamp(cam.c.pitch-dy*.25,-89,89,0)
  }else{
   const factor=c.span?2*c.span/(overlay.height*1.62):.09
   for(const [i,k] of ['x','y','z'].entries())c[k]=cam.c[k]+factor*(dy*second.axes[1][i]-dx*second.axes[0][i])
  }
  second.draw()
 }
 overlay.onpointerup=e=>{
  if(cam?.button===0&&Math.hypot(cam.x-e.clientX,cam.y-e.clientY)<4){
   const i=second.pick(e.offsetX,e.offsetY)
   if(i>=0)select(i,true)
  }
  cam=null
 }
 overlay.onpointercancel=()=>cam=null
 overlay.onwheel=e=>{
  e.preventDefault()
  const c=second.camera
  if(c.span)c.span=clamp(c.span*Math.pow(1.2,Math.sign(e.deltaY)),3,440,100)
  else for(const [i,k] of ['x','y','z'].entries())c[k]-=second.axes[2][i]*Math.sign(e.deltaY)*(e.shiftKey?15:2)
  second.draw()
 }
 overlay.ondblclick=()=>second.focus(view.objects[view.selected])
 function resize(handle,move){
  const panel=handle!==split,key=panel?'size':'ratio'
  handle.tabIndex=0
  handle.title=(panel?'Tool panel width':'View split')+'. Drag or use arrow keys. Double-click to reset.'
  handle.setAttribute('role','separator')
  handle.setAttribute('aria-label',panel?'Tool panel width':'View split')
  handle.setAttribute('aria-orientation','vertical')
  handle.setAttribute('aria-valuemin',panel?202:20)
  handle.setAttribute('aria-valuemax',panel?500:80)
  handle.ondblclick=()=>{config[key]=panel?222:50;layout()}
  handle.onkeydown=e=>{
   const axis=panel||!config.horizontal?['ArrowLeft','ArrowRight']:['ArrowUp','ArrowDown']
   if(!axis.includes(e.key))return
   e.preventDefault();e.stopPropagation()
   const delta=(e.key===axis[0]?-1:1)*(panel&&config.side==='right'?-1:1)
   config[key]+=delta*(e.shiftKey?1:panel?10:5)
   config[key]=layoutOptions(config)[key]
   layout()
  }
  handle.onpointerdown=e=>handle.setPointerCapture(e.pointerId)
  handle.onpointermove=e=>{
   if(!handle.hasPointerCapture(e.pointerId))return
   move(e);layout(false)
  }
  handle.onpointerup=persist
 }
 resize(split,e=>{
  const r=views.getBoundingClientRect()
  config.ratio=clamp(100*(config.horizontal?(e.clientY-r.top)/r.height:(e.clientX-r.left)/r.width),20,80,50)
 })
 resize(element('sideGrip'),e=>config.size=clamp(config.side==='right'?innerWidth-e.clientX:e.clientX,202,500,222))
 function command(k){
  if(k==='customize')return customize(make,config,layout,persist,children.has(other)||children.has(side))
  if(['map','dual','single'].includes(k))return setMode(k)
  if(k==='detachView'){
   if(other.hidden)setMode('map')
   detach(other,'Mission view',820)
   if(children.has(other))children.get(other).win.addEventListener('pagehide',()=>layout(false),{once:true})
  }
  if(k==='detachSide'){
   main.classList.remove('full')
   detach(side,'Mission tools',320)
   main.classList.toggle('undocked',children.has(side))
   if(children.has(side))children.get(side).win.addEventListener('pagehide',()=>main.classList.remove('undocked'),{once:true})
  }
  if(k==='side')config.side=config.side==='left'?'right':'left'
  if(k==='order')config.order=!config.order
  if(k==='mini')config.mini=!config.mini
  if(k==='corner'){config.corner=(config.corner+1)%4;config.mini=true}
  if(k==='orientation')config.horizontal=!config.horizontal
  if(k==='reset'){
   restore(side);restore(other);main.classList.remove('full','undocked')
   Object.assign(config,layoutOptions())
  }
  if(/^(store|recall)/.test(k)){
   const id=state.code+'-'+k.at(-1)
   if(k.startsWith('store')){
    config.saved[id]={...view.camera}
    if(Object.keys(config.saved).length>10)delete config.saved[Object.keys(config.saved)[0]]
   }else{
    if(!config.saved[id])throw Error('Save this camera position first.')
    view.camera={...config.saved[id]};view.draw()
   }
  }
  layout()
 }
 layout(false)
 return {command,load(data){world=data},sync(next){state=next;view.sceneID=next.scene;refresh()}}
}

// Keep the title bar reachable when a dialog is dragged to the screen edge.
document.addEventListener('pointerdown',e=>{
 const title=e.target.closest('dialog h2')
 if(!title||e.button||e.target.closest('button,input,select'))return
 const dialog=title.closest('dialog')
 if(dialog.classList.contains('maximized'))return
 const box=dialog.getBoundingClientRect()
 const dx=e.clientX-box.x,dy=e.clientY-box.y
 title.setPointerCapture(e.pointerId)
 title.onpointermove=event=>{
  if(!title.hasPointerCapture(event.pointerId))return
  Object.assign(dialog.style,{margin:'0',right:'auto',bottom:'auto',width:box.width+'px',
   left:Math.max(0,Math.min(innerWidth-box.width,event.clientX-dx))+'px',
   top:Math.max(0,Math.min(innerHeight-box.height,event.clientY-dy))+'px'})
 }
 title.onlostpointercapture=()=>title.onpointermove=null
})

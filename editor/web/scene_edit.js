import {closeButton, sizeButton} from './titlebar.js'
// Selections are revision-local row numbers. Retail missions can reuse SSNs.
const rad=Math.PI/180

export function samples(points,spacing){
 if(!Number.isFinite(spacing)||spacing<.1||spacing>1000)throw Error('Spacing must be 0.1 to 1000 m.')
 let distance=0
 const out=[]
 for(let i=1;i<points.length;i++){
  const a=points[i-1],b=points[i],dx=b.x-a.x,dy=b.y-a.y,len=Math.hypot(dx,dy)
  if(len<.001)throw Error('Consecutive points must be distinct.')
  while(out.length*spacing<distance+len-1e-7){
   if(out.length>=256)throw Error('Increase spacing. Maximum 256 placements.')
   const t=(out.length*spacing-distance)/len
   out.push({x:a.x+dx*t,y:a.y+dy*t})
  }
  distance+=len
 }
 return out
}

export async function sceneEdit({view,get,change,api,select,make,snap}){
 const existing=document.getElementById('scene-tools')
 if(existing){
  existing.querySelector('[data-size=restore]')?.click()
  existing.focus()
  return
 }
 const panel=make('section'),overlay=view.overlay,canvas=make('canvas')
 panel.id='scene-tools';panel.tabIndex=-1
 panel.innerHTML=`
 <h2>Scene tools</h2>
 <div class="scene-body">
 <div class="scene-row"><select name="mode" aria-label="Selection mode">
 <option value="box">Box select</option><option value="move">Move selection</option>
 <option value="stamp">Place compound</option><option value="path">Road or fence</option>
 </select><button data-action="undo">Undo</button><button data-action="redo">Redo</button></div>
 <p role="status"></p>
 <fieldset><legend>Mission objects</legend>
 <input type="search" name="search" placeholder="Name, model, group or SSN" aria-label="Search objects">
 <div class="scene-tree"></div>
 <div class="scene-row"><strong></strong><button data-action="focus">Focus</button><button data-action="clear">Clear</button></div>
 </fieldset>
 <fieldset><legend>Formation</legend>
 <div class="scene-grid">
 <label>East<input type="number" name="x" step=".5" value="0"></label>
 <label>North<input type="number" name="y" step=".5" value="0"></label>
 <label>Lift<input type="number" name="z" step=".5" value="0"></label>
 <label>Turn °<input type="number" name="angle" step="5" value="0"></label>
 <label>Scale<input type="number" name="scale" step=".1" min=".01" max="100" value="1" title="Scale spacing around the center"></label>
 <button data-action="reset">Reset values</button></div>
 <div class="scene-row"><button data-action="transform">Apply</button><button data-action="duplicate">Duplicate</button></div>
 </fieldset>
 <fieldset><legend>Compounds</legend>
 <div class="scene-row"><input name="name" maxlength="48" placeholder="New compound name" aria-label="New compound name"><button data-action="save">Store</button></div>
 <div class="scene-row"><select name="compound" aria-label="Saved compound"></select><button data-action="stamp">Place</button><button data-action="remove">Delete</button></div>
 </fieldset>
 <fieldset><legend>Road or fence</legend>
 <div class="scene-row"><input name="filter" type="search" placeholder="Filter static models" aria-label="Filter static models"><button data-action="path">Draw</button></div>
 <select name="item" aria-label="Line object"></select>
 <div class="scene-grid"><label>Step m<input name="spacing" type="number" step=".1" min=".1" max="1000" value="4"></label>
 <label>Offset °<input name="offset" type="number" step="5" value="0"></label></div>
 <div class="scene-row"><button data-action="back">Back</button><button data-action="erase">Clear line</button><button data-action="build">Place line</button></div>
 </fieldset></div>`
 document.body.append(panel)
 const el=selector=>panel.querySelector(selector)
 const f=Object.fromEntries([...panel.querySelectorAll('[name]')].map(i=>[i.name,i]))
 const status=el('p'),tree=el('.scene-tree')
 const message=(text,bad=false)=>{status.textContent=text;status.classList.toggle('bad',bad)}
 const abort=new AbortController(),listen=(target,key,fn)=>target.addEventListener(key,fn,{signal:abort.signal,capture:true})
 const selected=new Set([view.selected]),points=[],checks=new Map()
 let state=get(),drag,pending=false,models=[]
 canvas.id='scene-guides'
 overlay.after(canvas)
 const previous=view.onDraw
 function close(){
  abort.abort();view.onDraw=previous;canvas.remove();panel.remove()
 }
 const title=el('h2')
 const body=el('.scene-body')
 const minimize=sizeButton(title,'Minimize',hidden=>{
  body.hidden=canvas.hidden=hidden
  if(hidden)drag=null
  else{
   const box=panel.getBoundingClientRect()
   if(box.bottom>innerHeight)panel.style.top=Math.max(0,innerHeight-box.height)+'px'
   paint()
  }
 })
 minimize.setAttribute('aria-controls','scene-body')
 body.id='scene-body'
 title.append(closeButton(close,'Close scene tools'))
 title.onpointerdown=e=>{
  if(e.target!==title||e.button)return
  const box=panel.getBoundingClientRect()
  title.setPointerCapture(e.pointerId)
  title.onpointermove=m=>{
   panel.style.right='auto'
   panel.style.left=Math.max(0,Math.min(innerWidth-box.width,box.left+m.clientX-e.clientX))+'px'
   panel.style.top=Math.max(0,Math.min(innerHeight-box.height,box.top+m.clientY-e.clientY))+'px'
  }
  title.onlostpointercapture=()=>title.onpointermove=null
 }
 function hint(){
  message({box:'Drag a box. Shift adds, Ctrl toggles. Right drag looks around.',
   path:'Click ground to add points. Place line commits all pieces.',
   move:'Drag across the ground to move selected objects.',
   stamp:'Click ground to place a copy. Esc returns to box select.'}[f.mode.value])
 }
 function showSelection(){
  el('strong').textContent=selected.size+' selected'
  for(const [i,c] of checks)c.checked=selected.has(i)
  paint()
 }
 function treeList(){
  const lists=new Map(),q=f.search.value.trim().toLowerCase()
  checks.clear()
  state.objects.forEach((o,i)=>{
   if(q&&![o.name,o.model,'#'+o.id,o.type,'group '+o.group].join(' ').toLowerCase().includes(q))return
   const key=['Vehicles','Scenery','Markers','People'][o.partition]+'   ·   '+o.name+'   ('+o.type+')'
   if(!lists.has(key))lists.set(key,[])
   lists.get(key).push(i)
  })
  const fragment=document.createDocumentFragment()
  for(const [label,ids] of [...lists].sort(([a],[b])=>a.localeCompare(b))){
   const node=make('details'),summary=make('summary',label+'   ['+ids.length+']')
   node.append(summary);fragment.append(node)
   summary.title='Expand to select objects. Shift-click to add this group.'
   summary.onclick=e=>{
    if(!e.shiftKey)return
    e.preventDefault();for(const i of ids)selected.add(i);showSelection()
   }
   function fill(){
    if(node.children.length>1)return
    for(const i of ids){
     const o=state.objects[i],row=make('div'),check=make('input'),focus=make('button','#'+o.id+'   Group '+o.group)
     check.type='checkbox';check.checked=selected.has(i);check.setAttribute('aria-label','Select #'+o.id)
     checks.set(i,check)
     check.onchange=()=>{if(check.checked)selected.add(i);else selected.delete(i);showSelection()}
     focus.title='Focus object'
     focus.onclick=()=>{select(i,true);view.focus(o)}
     row.append(check,focus);node.append(row)
    }
   }
   node.ontoggle=fill
   if((q&&lists.size<8)||ids.some(i=>selected.has(i))){node.open=true;fill()}
  }
  tree.replaceChildren(fragment)
  showSelection()
 }
 function options(){
  const old=f.compound.value
  f.compound.replaceChildren(...state.compounds.map(n=>new Option(n,n)))
  if(state.compounds.includes(old))f.compound.value=old
  el('[data-action=undo]').disabled=!state.undo
  el('[data-action=redo]').disabled=!state.redo
 }
 function filter(){
  const q=f.filter.value.toLowerCase()
  f.item.replaceChildren(...models.filter(o=>[o.name,o.model,o.type].join(' ').toLowerCase().includes(q))
   .map(o=>new Option(o.name+' ('+o.type+')',o.type)))
 }
 function numeric(k){
  const n=f[k].valueAsNumber
  if(!Number.isFinite(n))throw Error('Enter a number for '+k)
  return n
 }
 function paint(){
  if(body.hidden)return
  if(canvas.width!==overlay.width||canvas.height!==overlay.height){
   canvas.width=overlay.width;canvas.height=overlay.height
  }
  const c=canvas.getContext('2d')
  c.clearRect(0,0,canvas.width,canvas.height)
  c.strokeStyle='#ffdf63';c.fillStyle='#ffe67533';c.lineWidth=1.5
  function mark(o,r){
   const p=view.project(o)
   if(p.d<=0)return
   c.fillRect(p.x-r,p.y-r,2*r,2*r)
   c.strokeRect(p.x-r,p.y-r,2*r,2*r)
  }
  for(const i of selected)if(state.objects[i])mark(state.objects[i],7)
  if(drag?.mode==='box'){
   c.fillRect(drag.x,drag.y,drag.dx,drag.dy)
   c.strokeRect(drag.x,drag.y,drag.dx,drag.dy)
  }
  if(drag?.mode==='move'&&drag.hit&&drag.to){
   c.strokeStyle='#84edff'
   for(const i of selected){
    const o=state.objects[i]
    mark({...o,x:o.x+drag.to.x-drag.hit.x,y:o.y+drag.to.y-drag.hit.y},6)
   }
  }
  if(points.length){
   let last
   for(const o of points){
    mark(o,5)
    const p=view.project(o)
    if(last?.d>0&&p.d>0){c.beginPath();c.moveTo(last.x,last.y);c.lineTo(p.x,p.y);c.stroke()}
    last=p
   }
   c.strokeStyle='#84edff'
   try{
    const items=samples(points,numeric('spacing'))
    for(const p of items)mark({...p,z:view.height(p.x,p.y)},3)
    el('[data-action=build]').textContent='Place line ('+items.length+')'
   }catch(e){message(e.message,true)}
  }else el('[data-action=build]').textContent='Place line'
 }
 view.onDraw=()=>{
  previous?.()
  if(state.scene!==get().scene)return close()
  if(!pending&&state.revision!==get().revision){
   state=get();selected.clear();options();treeList()
  }else paint()
 }
 async function apply(action,args={}){
  if(pending)return
  const oldIDs=new Set(state.objects.map(o=>o.id))
  pending=true
  try{
   if(action==='undo'||action==='redo')await change(action)
   else if(action==='paste')await change('paste',args)
   else await change('scene_edit',{action,...args})
   state=get()
   if(['duplicate','paste','stamp','path','undo','redo'].includes(action)){
    selected.clear()
    state.objects.forEach((o,i)=>{if(!oldIDs.has(o.id))selected.add(i)})
   }
   if(action==='path')points.length=0
   options();treeList()
   if(action==='save'){f.compound.value=args.name;f.name.value=''}
   if(action==='duplicate'||action==='transform')reset()
   message('Done. '+selected.size+' selected.')
  }finally{pending=false}
 }
 function reset(){
  for(const key of ['x','y','z','angle','scale'])f[key].value=key==='scale'?1:0
 }
 function mode(k){f.mode.value=k;hint();paint()}
 async function command(action){
  if(['path','stamp'].includes(action))return mode(action)
  if(action==='clear'){selected.clear();showSelection();return}
  if(action==='focus'){
   const i=selected.values().next().value
   if(i!==undefined){select(i,true);view.focus(state.objects[i])}
   return
  }
  if(action==='reset')return reset()
  if(action==='back'||action==='erase'){
   if(action==='back')points.pop();else points.length=0
   hint();paint();return
  }
  const indices=[...selected]
  if(action==='remove'){
   if(f.compound.value&&confirm('Delete stored compound '+f.compound.value+'? Placed objects will stay.'))
    await apply('remove',{name:f.compound.value})
   return
  }
  if(action==='save')return apply(action,{name:f.name.value.trim(),indices})
  if(action==='build'){
   const spacing=numeric('spacing')
   const zValues=samples(points,spacing).map(p=>view.height(p.x,p.y))
   return apply('path',{points:points.map(p=>[p.x,p.y,p.z]),spacing,type:+f.item.value,angle:numeric('offset'),zValues})
  }
  if(action==='transform'||action==='duplicate'){
   const args=Object.fromEntries(['x','y','z','angle','scale'].map(k=>[k,numeric(k)]))
   if(action==='duplicate'&&!args.x&&!args.y&&!args.z&&!args.angle&&args.scale===1)args.x=2
   return apply(action,{indices,...args})
  }
  return apply(action)
 }
 const fail=e=>message(e.message,true)
 for(const b of panel.querySelectorAll('[data-action]'))b.onclick=()=>command(b.dataset.action).catch(fail)
 f.mode.onchange=hint;f.search.oninput=treeList;f.filter.oninput=filter
 f.spacing.oninput=()=>{hint();paint()}
 function ground(e){
  const hit=view.ground(e.offsetX,e.offsetY)
  if(!hit)return
  const x=snap(hit.x),y=snap(hit.y)
  return {x,y,z:view.height(x,y)}
 }
 function cancel(){drag=null;paint()}
 listen(overlay,'pointerdown',e=>{
  if(body.hidden||e.button!==0||drag)return
  e.stopImmediatePropagation()
  if(pending)return
  const hit=ground(e)
  if(f.mode.value==='path'||f.mode.value==='stamp'){
   if(!hit)return message('Aim at the ground.',true)
   if(f.mode.value==='path'){
    if(points.length===128)return message('Maximum 128 line points.',true)
    points.push(hit);paint()
   }else{
    try{
     apply('stamp',{...hit,z:hit.z+numeric('z'),name:f.compound.value,angle:numeric('angle'),scale:numeric('scale')}).catch(fail)
    }catch(err){fail(err)}
   }
   return
  }
  overlay.setPointerCapture(e.pointerId)
  drag={id:e.pointerId,x:e.offsetX,y:e.offsetY,dx:0,dy:0,hit,mode:f.mode.value}
 })
 listen(overlay,'pointermove',e=>{
  if(drag?.id!==e.pointerId)return
  e.stopImmediatePropagation()
  drag.dx=e.offsetX-drag.x;drag.dy=e.offsetY-drag.y;drag.to=ground(e)
  paint()
 })
 listen(overlay,'pointerup',e=>{
  if(drag?.id!==e.pointerId)return
  e.stopImmediatePropagation()
  const d=drag;drag=null
  if(d.mode==='move'){
   const end=ground(e)
   if(d.hit&&end)apply('transform',{indices:[...selected],x:end.x-d.hit.x,y:end.y-d.hit.y}).catch(fail)
   else message('Start and finish on terrain.',true)
   paint();return
  }
  if(!e.shiftKey&&!e.ctrlKey)selected.clear()
  const toggle=i=>{if(e.ctrlKey&&selected.has(i))selected.delete(i);else selected.add(i)}
  if(Math.hypot(d.dx,d.dy)<4){
   const i=view.pick(e.offsetX,e.offsetY)
   if(i>=0)toggle(i)
  }else{
   state.objects.forEach((o,i)=>{
    if(!view.visible(o))return
    const p=view.project(o)
    if(p.d>0&&(p.x-d.x)*(p.x-e.offsetX)<=0&&(p.y-d.y)*(p.y-e.offsetY)<=0)toggle(i)
   })
  }
  showSelection()
 })
 listen(overlay,'pointercancel',cancel)
 listen(overlay,'dblclick',e=>{if(!body.hidden)e.stopImmediatePropagation()})
 listen(window,'keydown',e=>{
  if(body.hidden||document.querySelector('dialog[open]')||e.key!=='Escape')return
  e.stopImmediatePropagation()
  if(drag)cancel()
  else if(f.mode.value!=='box')mode('box')
  else close()
 })
 panel.selection=()=>{
  if(pending||drag)throw Error('Finish the scene edit first')
  return [...selected]
 }
 panel.pasteSelection=args=>{
  if(pending||drag)throw Error('Finish the scene edit first')
  return apply('paste',args)
 }
 panel.duplicateSelection=()=>command('duplicate')
 listen(document,'click',e=>{
  const button=e.target.closest('button')
  if(button&&['copy','paste','pasteCenter','duplicate','findCommand'].includes(button.dataset.command||button.id))return
  if(!body.hidden&&e.target.closest('#tools button,.tabs button,#actions button,nav .pop button')&&!pending)close()
 })
 hint();treeList();options()
 try{
  models=(await api('library')).filter(o=>o.partition===1).sort((a,b)=>a.name.localeCompare(b.name))
  filter()
 }catch(err){fail(err)}
}

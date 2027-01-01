import {findCommand, objectSearch} from './find.js'
import {appearanceSettings, help, loadPreferences, remember, preference, preferences, keysFor, steps, snaps} from './preferences.js'

export async function tools({api,$,make,button,view,choose,file,change,focus,panel,layout}){
 await loadPreferences(api, view)
 const bar=$('tools')
 const saveView=()=>remember(view,snap)
 function refreshKeys(){
  for(const b of bar.querySelectorAll('button')){
   b.dataset.label??=b.title
   b.setAttribute('aria-label',b.dataset.label)
   const key=keysFor(b.id)
   b.title=b.dataset.label+(key?' ('+key+')':'')
  }
  const findKey=keysFor('findCommand')
  find.title='Find command'+(findKey?' ('+findKey+')':'')
  find.querySelector('kbd').textContent=findKey
  const fly=['KeyW','KeyA','KeyS','KeyD'].map(keysFor).join(' ')
  const height=['KeyQ','KeyE'].map(keysFor).join(' ')
  $('status').textContent='RMB Look    '+fly+' Fly    '+height+' Height'+(keysFor('focus')?'    '+keysFor('focus')+' Focus':'')
 }

 const tool=(id,label,fn)=>button(id,label,fn,bar,false).classList.add('icon')
 for(const [k,label] of Object.entries({new:'New mission',open:'Open',save:'Save',undo:'Undo',redo:'Redo'})){
  if(k==='undo')bar.append(make('i'))
  tool(k,label,()=>['undo','redo'].includes(k)?change(k):file(k))
 }
 bar.append(make('i'))
 const modes=['select','move','rotate','height']
 for(const key of modes){
  const label=key[0].toUpperCase()+key.slice(1)
  const b=button(key,label,()=>{
   choose(key)
   for(const mode of modes)$(mode).setAttribute('aria-pressed',String(mode===key))
  },bar)
  b.classList.add('icon','mode')
  b.setAttribute('aria-pressed',String(key==='select'))
 }
 $('select').classList.add('active')
 const pos=make('span','X: 0.000    Y: 0.000    Z: 0.000 m')
 pos.id='pos'
 bar.append(make('i'),pos,make('i'))
 button('plan','Top View',()=>focus('plan'),bar)
 button('focus','3D View',()=>focus('focus'),bar)
 const wire=button('wire','3D Wireframe',()=>{
  view.flags.wire=!view.flags.wire
  wire.setAttribute('aria-pressed',String(view.flags.wire))
  wire.classList.toggle('active',view.flags.wire);view.draw();saveView()
 },bar)
 bar.append(make('i'))
 wire.setAttribute('aria-pressed',String(!!view.flags.wire))
 wire.classList.toggle('active',!!view.flags.wire)
 for(const [k,label] of Object.entries({events:'Events',script:'Script',check:'Validate'}))button(k,label,()=>panel(k),bar)
 const slot=make('select')
 slot.id='slot';slot.title='Playtest start'
 bar.append(make('i'),slot)
 button('play','Playtest',null,bar)
 button('lan','Co-op',()=>panel('lan'),bar)

 function toggle(parent,id,title){
  const label=make('label'),box=make('input')
  box.type='checkbox';box.id=id
  box.checked=!!view.flags[id]
  box.onchange=()=>{view.flags[id]=box.checked;view.draw();saveView()}
  label.append(box,title);parent.append(label)
  return box
 }
 const line=()=>{const row=make('div');row.className='gridLine';$('gridbox').append(row);return row}
 const row=line()
 toggle(row,'grid','View')
 const size=make('span',view.spacing+' m')
 row.append(size)
 function updateGrid(){
  size.textContent=view.spacing+' m'
  $('less').disabled=view.spacing===steps[0]
  $('more').disabled=view.spacing===steps[steps.length-1]
 }
 function spacing(delta){
  const values=steps
  view.spacing=values[Math.max(0,Math.min(values.length-1,values.indexOf(view.spacing)+delta))]
  updateGrid()
  if(!$('grid').checked)$('grid').click()
  else{view.draw();saveView()}
 }
 button('less','−',()=>spacing(-1),row).setAttribute('aria-label','Decrease grid size')
 button('more','+',()=>spacing(1),row).setAttribute('aria-label','Increase grid size')
 updateGrid()
 const second=line(),enabled=toggle(second,'snapping','Snap')
 const snap=make('select');snap.id='snap';snap.title='Snap distance'
 for(const n of snaps)snap.add(new Option(n+' m',n))
 snap.value=preference('snap')
 snap.onchange=()=>{enabled.checked=view.flags.snapping=true;saveView()}
 second.append(snap)
 const decks=toggle(line(),'decks','Snap to vehicles and roofs')
 decks.title='Use the highest visible surface below the camera at the target coordinates'
 for(const [id,title] of Object.entries({vehicles:'Vehicles',units:'People',objects:'Objects',foliage:'Foliage',markers:'Markers',routes:'Waypoints',areas:'Areas',starts:'Starts',red:'Team Red',blue:'Team Blue',green:'Team Green',compass:'Compass'}))
  toggle($('showbox'),id,title)
 const customize=()=>preferences(make,refreshKeys)
 const menu=$('menu')
 let active,owner
 const headings=[],commands=[]
 const find=button('findCommand','Find command',()=>findCommand(make,$,commands),document.body)
 const objects=button('findObject','Find object',objectSearch($),document.body)
 objects.hidden=true
 find.append(make('kbd'))
 menu.after(find)
 refreshKeys()
 menu.setAttribute('aria-label','Editor menu')
 function close(restore=false){
  active?.remove()
  active=null
  if(owner){
   owner.classList.remove('active')
   owner.setAttribute('aria-expanded','false')
   if(restore)owner.focus()
   owner=null
  }
 }
 function links(){return Array.from(active.querySelectorAll('button:enabled'))}
 function submenu(label,actions){
  const item=make('button')
  for(const [text,action] of actions){
   if(text&&action!=='findCommand')commands.push({group:label,label:text,action})
  }
  const hotkey=label[0]
  item.append(make('u',hotkey),label.slice(1))
  item.setAttribute('aria-haspopup','menu')
  item.setAttribute('aria-expanded','false')
  item.setAttribute('aria-keyshortcuts','Alt+'+hotkey)
  headings.push(item)
  menu.append(item)
  item.onclick=e=>{
   const same=item===owner
   close()
   if(same)return
   owner=item
   item.classList.add('active')
   item.setAttribute('aria-expanded','true')
   active=make('div')
   active.className='pop'
   active.setAttribute('role','menu')
   active.setAttribute('aria-label',label)
   for(const [text,fn] of actions){
    if(!text){active.append(make('hr'));continue}
    const invoke=typeof fn==='string'?()=>$(fn).click():fn
    const b=button('',text,()=>{close(true);return invoke()},active)
    b.setAttribute('role','menuitem')
    const key=typeof fn==='string'?keysFor(fn):''
    if(key)b.append(make('kbd',key))
    if(typeof fn==='string'){
     b.dataset.command=fn
     b.disabled=$(fn).disabled
    }
   }
   menu.append(active)
   active.style.left=Math.max(0,Math.min(item.offsetLeft,innerWidth-active.offsetWidth))+'px'
   if(!e.detail)links()[0]?.focus()
  }
  item.onmouseenter=()=>{if(active&&item!==owner)item.click()}
 }
 submenu('File',[['New...','new'],['Open...','open'],['Save project...','save'],[],['Playtest','play'],['Co-op...','lan']])
 submenu('Edit',[['Undo','undo'],['Redo','redo'],[],['Copy','copy'],['Paste','paste'],['Paste at view center','pasteCenter'],['Duplicate','duplicate'],['Delete','remove'],['Place on ground','drop'],[],['Find object...','findObject'],['Find command...','findCommand']])
 submenu('View',[['Top view','plan'],['Focus selection','focus'],['Wireframe','wire'],['Show grid','grid'],['Toggle side panel',()=>document.querySelector('main').classList.toggle('full')]])
 submenu('Window',[['Mission map',()=>layout('map')],['Dual cameras',()=>layout('dual')],['Single view',()=>layout('single')],['Split direction',()=>layout('orientation')],[],
  ['Toggle minimap',()=>layout('mini')],['Move minimap',()=>layout('corner')],[],
  ['Move tools to other side',()=>layout('side')],['Swap Grid and Show',()=>layout('order')],
  ['Separate tools window',()=>layout('detachSide')],['Separate view window',()=>layout('detachView')],['Customize layout...',()=>layout('customize')],['Reset layout',()=>layout('reset')]])
 submenu('Camera',[...[1,2,3].map(n=>['Save position '+n,()=>layout('store'+n)]),[],...[1,2,3].map(n=>['Recall position '+n,()=>layout('recall'+n)])])
 submenu('Scene',[['Scene tools...',()=>panel('batch')],['Terrain and water...',()=>panel('terrain')],['Markers...',()=>panel('markers')]])
 submenu('Assets',[['Mod manager...',()=>panel('mods')],['Project assets...',()=>panel('studio')],['Animation editor...',()=>panel('animation')],[],['Model viewer...',()=>panel('models')],['Texture viewer...',()=>panel('textures')],['Sound editor...',()=>panel('sound')]])
 submenu('Tools',[['Select','select'],['Move','move'],['Rotate','rotate'],['Adjust height','height'],['Object library','library'],[],
  ['Terrain and water...',()=>panel('terrain')],['Markers...',()=>panel('markers')],[],
  ['Validate mission','check'],['Mission debugger...',()=>panel('debug')],['Test mission opening...',()=>panel('trace')],['Benchmark...',()=>panel('benchmark')],[],
  ['Graphics and weather...',()=>panel('environment')],['Appearance...',()=>appearanceSettings(make)],['Preferences and shortcuts...',customize]])
 submenu('Mission',[['General information...',()=>panel('settings')],['Events...','events'],['Areas...',()=>panel('zones')],['Script...','script'],['Cinematics and voices...',()=>panel('cinematics')]])
 submenu('Help',[['Getting started...',()=>panel('welcome')],['Tutorials...',()=>panel('lessons')],[],['Find command...','findCommand'],['Editor controls...',()=>help(make)]])
 document.addEventListener('pointerdown',e=>{if(!menu.contains(e.target))close()})
 document.addEventListener('keydown',e=>{
  if(document.querySelector('dialog[open]'))return
  const key=e.key
  if(e.altKey&&!e.ctrlKey&&!e.metaKey){
   const item=headings.find(b=>b.textContent[0].toLowerCase()===key.toLowerCase())
   if(item){e.preventDefault();e.stopPropagation();item.click();return}
  }
  if(!active&&!headings.includes(e.target))return
  if(key==='Tab'){close();return}
  if(!active&&!key.startsWith('Arrow'))return
  e.stopPropagation()
  if(['ArrowLeft','ArrowRight','ArrowDown','ArrowUp','Home','End','Escape'].includes(key))e.preventDefault()
  if(key==='Escape'){close(true);return}
  if(key==='ArrowLeft'||key==='ArrowRight'){
   const index=headings.indexOf(owner||e.target)
   const next=headings[(index+(key==='ArrowRight'?1:-1)+headings.length)%headings.length]
   if(active)next.click()
   else next.focus()
  }else if(['ArrowDown','ArrowUp','Home','End'].includes(key)){
   if(!active){e.target.click();return}
   const entries=links(),index=entries.indexOf(e.target)
   const next=key==='Home'?0:key==='End'||(index<0&&key==='ArrowUp')?entries.length-1:
     (index+(key==='ArrowDown'?1:-1)+entries.length)%entries.length
   entries[next]?.focus()
  }
 })
}

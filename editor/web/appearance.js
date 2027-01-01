import {showDialog} from './titlebar.js'

const presets=[
 {name:'Classic light',mode:'light'}, {name:'Classic dark',mode:'dark'},
 {name:'Graphite',surface:'#24272b',field:'#191c20',accent:'#ffb649'},
 {name:'Maritime',surface:'#1e2a39',field:'#131e2a',accent:'#6dccfd'},
 {name:'Woodland',surface:'#272e27',field:'#1b211c',accent:'#b8d482'},
 {name:'Limestone',surface:'#ebece9',field:'#ffffff',accent:'#006a66'}
]
const colors=['surface','field','accent']
const limit=8
function luminance(hex){
 const rgb=hex.slice(1).match(/../g).map(pair=>{
  const c=parseInt(pair,16)/255
  return c<=.04045?c/12.92:((c+.055)/1.055)**2.4
 })
 return .2126*rgb[0]+.7152*rgb[1]+.0722*rgb[2]
}
function contrast(a,b){
 const x=luminance(a),y=luminance(b)
 return (Math.max(x,y)+.05)/(Math.min(x,y)+.05)
}
function mode(p){return p.mode||(luminance(p.surface)<.18?'dark':'light')}
function ink(p){return mode(p)==='dark'?'#f2f4f6':'#161b21'}
function valid(p){
 return p&&colors.every(k=>typeof p[k]==='string'&&/^#[0-9a-f]{6}$/i.test(p[k]))&&
  contrast(p.surface,ink(p))>=4.5&&contrast(p.field,ink(p))>=4.5&&contrast(p.surface,p.accent)>=3
}
function palette(p){
 if(!p||'object'!==typeof p||p.mode!==undefined||!valid(p)||typeof p.name!=='string'||!p.name.trim()||p.name.length>32||/[\x00-\x1f]/.test(p.name))return null
 return {name:p.name.trim(),surface:p.surface,field:p.field,accent:p.accent}
}
export function cleanLook(raw){
 const custom=Array.isArray(raw.custom)?raw.custom.slice(0,limit).map(palette).filter(Boolean):[]
 const index=Number.isInteger(raw.lookIndex)&&raw.lookIndex>=0&&raw.lookIndex<presets.length+custom.length?
  raw.lookIndex:Number(raw.theme==='dark')
 return {custom,lookIndex:index,compact:raw.compact===true,theme:mode([...presets,...custom][index])}
}
export function paint(settings,preview){
 const p=preview||[...presets,...settings.custom][settings.lookIndex]
 const root=document.documentElement
 Object.assign(root.dataset,{skin:p.mode?'classic':'modern',theme:mode(p),font:settings.font,
  density:settings.compact?'compact':'normal'})
 const values=p.mode?{}:{...p,ink:ink(p),onAccent:luminance(p.accent)>.18?'#101215':'#ffffff'}
 for(const key of [...colors,'ink','onAccent']){
  const value=values[key]
  root.style.setProperty('--skin-'+key,p.mode?'':value)
 }
}

export function appearance(make,settings,fonts,save){
 const d=make('dialog'),draft={...settings,custom:settings.custom.slice()}
 d.className='appearance'
 d.setAttribute('aria-label','Appearance')
 const gallery=make('div'),fields=make('div'),actions=make('div'),buttons=make('div')
 gallery.className='palettes';fields.className='swatches'
 actions.className='theme-actions';buttons.className='buttons'
 const name=make('input'),size=make('select'),compact=make('input'),file=make('input')
 const message=make('div'),inputs={}
 message.className='theme-message';message.setAttribute('role','alert')
 name.maxLength=32;name.placeholder='New theme name'
 for(const n of fonts)size.add(new Option(n+' px',n))
 size.value=draft.font;compact.type='checkbox';compact.checked=draft.compact
 file.type='file';file.accept='.json';file.hidden=true
 function label(text,control){
  const l=make('label',text);l.append(control);return l
 }
 function button(parent,text,fn){
  const b=make('button',text)
  b.type='button';b.onclick=fn;parent.append(b);return b
 }
 const options=make('div')
 options.className='theme-options'
 const dense=make('label')
 dense.append(compact,'Compact controls')
 options.append(label('Text size',size),dense)
 for(const key of colors){
  const input=make('input')
  input.type='color';input.oninput=preview;inputs[key]=input
  fields.append(label(key[0].toUpperCase()+key.slice(1),input))
 }
 const all=()=>[...presets,...draft.custom]
 const read=()=>({name:name.value.trim(),...Object.fromEntries(colors.map(k=>[k,inputs[k].value]))})
 let editing=false
 function status(){
  const p=read()
  let error=''
  if(editing){
   if(!valid(p))error='Use similar surface and field brightness and a contrasting accent.'
   else if(!p.name)error='Enter a name to keep these colors.'
   else if(all().some((t,i)=>t.name.toLowerCase()===p.name.toLowerCase()&&(i<presets.length||i!==draft.lookIndex)))error='Choose a different theme name.'
   else if(draft.lookIndex<presets.length&&draft.custom.length>=limit)error='Remove a custom theme to add another.'
  }
  message.textContent=error
  apply.textContent=editing?'Save and apply':'Apply'
  apply.disabled=!!error
  download.disabled=!!error||(!editing&&draft.lookIndex<2)
 }
 function preview(){
  editing=true
  compact.disabled=false
  gallery.querySelectorAll('button').forEach(b=>b.setAttribute('aria-pressed','false'))
  const p=read()
  if(valid(p))paint(draft,p)
  status()
 }
 function select(index){
  editing=false
  draft.lookIndex=index
  const theme=all()[index],custom=index>=presets.length
  name.value=custom?theme.name:''
  compact.disabled=!!theme.mode
  remove.disabled=!custom
  const base=theme.mode?presets[theme.mode==='dark'?2:5]:theme
  for(const k of colors)inputs[k].value=base[k]
  gallery.replaceChildren()
  all().forEach((p,i)=>{
   const b=button(gallery,p.name,()=>{select(i);gallery.children[i].focus()})
   b.setAttribute('aria-pressed',String(i===index))
   const swatch=make('span')
   const values=p.mode?(i?['#373b40','#202326','#306ea2']:['#c6c6c6','#ffffff','#000080']):colors.map(k=>p[k])
   for(const value of values){
    const chip=make('i');chip.style.backgroundColor=value;swatch.append(chip)
   }
   b.prepend(swatch);b.title=p.name
  })
  paint(draft);status()
 }
 name.oninput=preview
 size.onchange=compact.onchange=()=>{
  draft.font=Number(size.value);draft.compact=compact.checked
  paint(draft,editing&&valid(read())?read():undefined)
 }
 button(actions,'Import...',()=>file.click())
 file.onchange=async()=>{
  const f=file.files[0];file.value=''
  if(!f)return
  try{
   if(f.size>4096)throw Error()
   const p=palette(JSON.parse(await f.text()))
   if(!p)throw Error()
   if(!d.open)return
   select(2)
   const used=all().map(t=>t.name.toLowerCase())
   let unique=p.name
   for(let n=2;used.includes(unique.toLowerCase());n++)unique=p.name.slice(0,29)+' '+n
   name.value=unique
   for(const k of colors)inputs[k].value=p[k]
   preview()
  }catch{message.textContent='Choose a valid theme JSON file up to 4 KB.'}
 }
 const download=button(actions,'Export...',()=>{
  const p=editing?read():all()[draft.lookIndex]
  const link=make('a')
  link.href=URL.createObjectURL(new Blob([JSON.stringify(p,null,2)],{type:'application/json'}))
  link.download='openbhd-theme.json';link.click()
  setTimeout(()=>URL.revokeObjectURL(link.href),1000)
 })
 const remove=button(actions,'Remove',()=>{
  draft.custom.splice(draft.lookIndex-presets.length,1)
  select(2)
 })
 button(buttons,'Reset',()=>{size.value=draft.font=12;compact.checked=draft.compact=false;select(0)})
 button(buttons,'Cancel',()=>d.close())
 const apply=button(buttons,'Apply',async()=>{
  const next={...draft,custom:draft.custom.slice()}
  if(editing){
   const p=palette(read())
   if(!p)return
   if(next.lookIndex<presets.length)next.lookIndex=presets.length+next.custom.length
   next.custom[next.lookIndex-presets.length]=p
  }
  d.inert=true;d.oncancel=e=>e.preventDefault()
  try{
   await save(next)
   d.onclose=()=>d.remove()
   d.close()
  }catch{message.textContent='Could not save appearance. Check workspace permissions.'}
  finally{d.inert=false;d.oncancel=null}
 })
 d.onclose=()=>{paint(settings);d.remove()}
 d.append(make('h2','Appearance'),gallery,options,make('strong','Custom theme'),fields,
  label('Name',name),actions,file,message,buttons)
 select(draft.lookIndex)
 document.body.append(d);showDialog(d)
}

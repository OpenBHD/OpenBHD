import {showDialog} from './titlebar.js'
// Settings describe the editor cameras. Never write them into the mission.
import {preference, saveEnvironment} from './preferences.js'

const sky = {
  'Noon': ['#548ec7','#ebddc6','#fff2d8',54],
  'Sunrise': ['#677594','#ffbd88','#ffd080',12],
  'Dusk': ['#425477','#e79476','#ff975c',5],
  'Moonlight': ['#07132c','#324363','#a4bbf6',30]
}
const weather = {
  'Clear': [12,620,14],
  'Haze': [18,370,10],
  'Sandstorm': [75,100,88],
  'Overcast': [92,410,48],
  'Fog': [100,130,3]
}
const defaults = {
  sky:'Noon', weather:'Clear', clouds:12, visibility:620, bearing:235, altitude:54,
  direct:58, ambient:72, exposure:100, tint:'#20595c', waves:14, filter:'Linear', water:'Detailed'
}
const groups = {
 'Sky and weather':[
   ['sky','Sky',Object.keys(sky)],['weather','Weather',Object.keys(weather)],
   ['clouds','Cloud cover',0,100,'%'],['visibility','Visibility',40,760,' m']
 ],
 'Lighting':[
   ['bearing','Sun bearing',0,359,'°'],['altitude','Elevation',1,90,'°'],
   ['ambient','Ambient',0,150,'%'],['direct','Direct',0,150,'%'],['exposure','Exposure',20,180,'%']
 ],
 'Rendering':[
   ['filter','Filter',['Linear','Nearest']],['water','Water',['Detailed','Flat']],
   ['tint','Water tint','color'],['waves','Wind',0,100,'%']
 ]
}
function checked(raw) {
 const out={...defaults}
 for(const [key,,kind,max] of Object.values(groups).flat()){
  const v=raw[key]
  if(Array.isArray(kind)?kind.includes(v):kind==='color'?typeof v==='string'&&/^#[0-9a-f]{6}$/i.test(v):
     Number.isInteger(v)&&v>=kind&&v<=max)out[key]=v
 }
 return out
}

let draft
const rgb=hex=>[1,3,5].map(i=>parseInt(hex.slice(i,i+2),16)/255)
export function lighting(view) {
 const {g,u}=view
 const p=draft||checked(preference('environment'))
 const [zenith,horizon,sun]=sky[p.sky].map((x,i)=>i<3?rgb(x):x)
 const a=p.bearing*Math.PI/180, b=p.altitude*Math.PI/180
 const dust=p.weather==='Sandstorm', grey=p.weather==='Overcast'||p.weather==='Fog'
 const greyMix=grey?.75:dust?.95:0
 const air=dust?[.78,.56,.34]:[.73,.76,.8]
 const night=p.sky==='Moonlight'
 const haze=horizon.map((x,i)=>x+(air[i]*(night?.32:1)-x)*greyMix)
 g.uniform3fv(u.haze,haze)
 g.uniform3fv(u.zenith,zenith.map((x,i)=>x+(haze[i]*.85-x)*greyMix))
 g.uniform3fv(u.sunColor,sun)
 g.uniform3f(u.sun,Math.sin(a)*Math.cos(b),Math.cos(a)*Math.cos(b),Math.sin(b))
 g.uniform4f(u.atmosphere,p.clouds/100,p.visibility,p.waves/100,+(p.water==='Detailed'))
 g.uniform4f(u.lamp,p.ambient/100,p.direct/100*(1-greyMix*.9),p.exposure/100*(night?.45:1),+night)
 g.uniform3fv(u.tint,rgb(p.tint))
 const filter=p.filter==='Linear'?g.LINEAR:g.NEAREST
 for(const param of [g.TEXTURE_MAG_FILTER,g.TEXTURE_MIN_FILTER])g.texParameteri(g.TEXTURE_2D,param,filter)
 g.clearColor(...haze,1)
}

export function environment(view) {
 const make=(tag,text='')=>Object.assign(document.createElement(tag),{textContent:text})
 const d=make('dialog'), controls={}, buttons=make('div')
 d.className='environment'
 d.setAttribute('aria-label','Graphics and weather')
 d.append(make('h2','Graphics and weather'),make('p','Editor preview only. Playtests use the mission environment.'))
 draft=checked(preference('environment'))
 let frame
 function update(){
  for(const [key,fn] of Object.entries(controls))fn(draft[key])
  if(!frame)frame=requestAnimationFrame(()=>{frame=null;view.draw()})
 }
 for(const [title,rows] of Object.entries(groups)){
  const box=make('fieldset')
  box.append(make('legend',title))
  for(const [key,name,kind,max,unit] of rows){
   const label=make('label',name),list=Array.isArray(kind)
   const input=make(list?'select':'input'), value=make('output')
   input.name=key
   if(list)for(const item of kind)input.add(new Option(item,item))
   else if(kind==='color')input.type='color'
   else Object.assign(input,{type:'range',min:kind,max})
   controls[key]=v=>{
    input.value=v
    if(unit)value.textContent=v+unit
   }
   input.oninput=()=>{
    draft[key]=unit?+input.value:input.value
    if(key==='sky')draft.altitude=sky[draft.sky][3]
    if(key==='weather')[draft.clouds,draft.visibility,draft.waves]=weather[draft.weather]
    update()
   }
   label.append(input)
   if(unit)label.append(value)
   box.append(label)
  }
  d.append(box)
 }
 const apply=make('button','Apply'),cancel=make('button','Cancel'),reset=make('button','Defaults')
 buttons.className='buttons'
 buttons.append(reset,cancel,apply)
 reset.onclick=()=>{draft={...defaults};update()}
 cancel.onclick=()=>d.close()
 apply.onclick=async()=>{
  d.inert=true
  try{
   await saveEnvironment({...draft})
   d.close()
  }catch{
   d.querySelector('p').textContent='Could not save settings. Changes are temporary.'
  }finally{d.inert=false}
 }
 d.onclose=()=>{cancelAnimationFrame(frame);draft=null;d.remove();view.draw()}
 d.append(buttons)
 document.body.append(d)
 showDialog(d)
 update()
}

export function previewLighting(view,options){
 if(draft)throw Error('Close Graphics and weather before capturing a preset.')
 const original=checked(preference('environment'))
 if(options.weather)[original.clouds,original.visibility,original.waves]=weather[options.weather]
 if(options.sky)original.altitude=sky[options.sky][3]
 draft=checked({...original,...options})
 try{return view.capture()}finally{draft=null;view.draw()}
}

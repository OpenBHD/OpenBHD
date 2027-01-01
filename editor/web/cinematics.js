import {showDialog} from './titlebar.js'
// Authored shots use the same world coordinates as the editor camera.
function element(tag, text, cls) {
 const node = document.createElement(tag)
 if (text) node.textContent = text
 if (cls) node.className = cls
 return node
}
function position(camera) {
 const {x,y,z,yaw,pitch} = camera
 return {x,y,z,yaw:((yaw%360)+360)%360,pitch:Math.max(-89, Math.min(89,pitch))}
}

function blend(a,b,u) {
 if(a.ease==='hold')u=0
 if(a.ease==='smooth')u=u*u*(3-2*u)
 const pose=position(a)
 for(const k of ['x','y','z','pitch'])pose[k]=a[k]+(b[k]-a[k])*u
 const delta=b.yaw-a.yaw
 pose.yaw=a.yaw+(delta-360*Math.round(delta/360))*u
 return pose
}

export function cinematics(state,view,change,api) {
 const dialog=element('dialog',null,'cinematics')
 const original={...view.camera}, tracks=structuredClone(state.cinematics)
 const pages={intro:'Introduction',outro:'Victory',cues:'Mission cues'}
 const bar=element('div',null,'cineBar'), panes=element('div',null,'cinePanes')
 const left=element('div'), right=element('div')
 const list=element('select',null,'cineList'), form=element('div',null,'cineFields')
 const preview=element('canvas'), caption=element('div',null,'cineCaption')
 const timeline=element('div',null,'cineBar'), controls=element('div',null,'cineBar')
 const status=element('div',null,'cineStatus'), actions=element('div',null,'buttons')
 const audio=new Audio(), input=element('input')
 input.type='file'; input.accept='.wav'; input.hidden=true
 status.role='status'
 list.size=8;list.setAttribute('aria-label','Sequence')
 const tabs={}
 let page='intro', index=0, names=state.voices, frame=0, token=0, url, loading=false
 const rows=()=>tracks[page]
 const current=()=>rows()[index]
 const cue=()=>page==='cues'
 function report(error) {status.textContent=error.message||String(error)}
 function button(parent,text,fn) {
  const b=element('button',text)
  b.type='button'
  b.onclick=async()=>{try{status.textContent='';await fn()}catch(e){report(e)}}
  parent.append(b)
  return b
 }
 function stopAudio() {
  ++token
  audio.pause()
  if(url)URL.revokeObjectURL(url)
  url=null
 }
 function stop() {
  cancelAnimationFrame(frame)
  frame=0
  stopAudio()
 }
 async function play(name) {
  stopAudio()
  if(!name)return
  const id=token, result=await api('voice_read',{name})
  if(token!==id)return
  const bytes=Uint8Array.from(atob(result.data),s=>s.charCodeAt(0))
  audio.src=url=URL.createObjectURL(new Blob([bytes],{type:'audio/wav'}))
  await audio.play()
 }
 function draw(pose,row) {
  view.camera={...pose}
  view.draw()
  const c=preview.getContext('2d')
  c.fillStyle='#101010'; c.fillRect(0,0,preview.width,preview.height)
  const scale=Math.min(preview.width/view.canvas.width,preview.height/view.canvas.height)
  const w=view.canvas.width*scale,h=view.canvas.height*scale
  c.drawImage(view.canvas,(preview.width-w)/2,(preview.height-h)/2,w,h)
  caption.textContent=row?.subtitle||''
 }
 function redraw() {
  const row=current()
  draw(row&&!cue()?position(row):original,row)
 }
 function title(row,i) {
  const when=cue()?(row.event<0?row.time+' s':'Event '+row.event+' + '+row.time+' s'):row.duration+' s'
  return (i+1)+'.   '+when+'   '+(row.subtitle||row.voice||row.ease||'')
 }
 function stamp() {
  stop()
  list.options[index].textContent=title(current(),index)
  redraw()
 }
 function field(row,key,label,low,high) {
  const wrap=element('label',label), box=element('input')
  box.type='number';box.min=low;box.max=high;box.step=key==='event'?1:'any'
  box.value=Number(row[key].toFixed(4))
  box.onchange=()=>{
   if(box.value===''||!box.checkValidity()){
    box.value=row[key];report(label+' must be between '+low+' and '+high);return
   }
   row[key]=Number(box.value);status.textContent='';stamp()
  }
  wrap.append(box);form.append(wrap)
 }
 function combo(row,key,label,options) {
  const wrap=element('label',label), box=element('select')
  for(const [value,text] of options)box.add(new Option(text,value))
  box.value=row[key];box.onchange=()=>{row[key]=box.value;if(key==='voice')listen.disabled=!row.voice;stamp()}
  wrap.append(box);form.append(wrap)
 }
 function render() {
  stop()
  for(const [key,b] of Object.entries(tabs))b.classList.toggle('active',page===key)
  list.replaceChildren(...rows().map((v,i)=>new Option(title(v,i),i)))
  list.selectedIndex=index
  form.replaceChildren()
  const row=current()
  add.textContent=cue()?'Add cue':'Add camera'
  add.disabled=rows().length>=(cue()?128:64)
  remove.disabled=!row;up.disabled=!row||!index;down.disabled=!row||index===rows().length-1
  previewButton.disabled=!row||cue();listen.disabled=!row||!row.voice
  capture.disabled=!row||cue()
  if(!row){
   form.append(element('p',cue()?'Add a spoken line or subtitle during play.':'Add the current viewport camera to start a sequence.'))
   redraw();return
  }
  if(cue()){
   field(row,'event','Event',-1,state.events.length-1)
   field(row,'time','Delay (s)',0,3600)
  }else{
   for(const k of ['x','y','z'])field(row,k,k.toUpperCase(),-32768,32768)
   field(row,'yaw','Yaw',-360,360);field(row,'pitch','Pitch',-89,89)
   combo(row,'ease','Motion',[['smooth','Ease in and out'],['linear','Linear'],['hold','Hold then cut']])
  }
  field(row,'duration','Duration (s)',.25,120)
  combo(row,'voice','Voice',[['','None'],...names.map(n=>[n,n])])
  const label=element('label','Subtitle','cineWide'), text=element('input')
  text.value=row.subtitle;text.maxLength=240
  text.oninput=()=>{row.subtitle=text.value;stamp()}
  label.append(text);form.append(label)
  form.append(element('p',cue()?'Use event −1 for mission time. Other delays start when the event fires.':
   'Motion goes to the next camera. The final shot holds. Space skips the sequence in playtest.'))
  redraw()
 }
 function move(by) {
  rows().splice(index+by,0,rows().splice(index,1)[0])
  index+=by;render()
 }
 function run() {
  stop()
  let start=performance.now(), at=0, last=-1
  const tick=now=>{
   while(at<rows().length&&now-start>=rows()[at].duration*1000){
    start+=rows()[at].duration*1000;at++
   }
   if(at===rows().length){render();return}
   const row=rows()[at]
   if(last!==at){
    last=at;list.selectedIndex=at;play(row.voice).catch(report)
   }
   draw(blend(row,rows()[at+1]||row,(now-start)/1000/row.duration),row)
   frame=requestAnimationFrame(tick)
  }
  frame=requestAnimationFrame(tick)
 }
 for(const [key,name] of Object.entries(pages))
  tabs[key]=button(bar,name,()=>{page=key;index=0;render()})
 const add=button(timeline,'Add camera',()=>{
  const pose=cue()?{time:0,event:-1}:{...position(original),ease:'smooth'}
  rows().push({...pose,duration:4,voice:'',subtitle:''});index=rows().length-1;render()
 })
 const up=button(timeline,'Up',()=>move(-1)),down=button(timeline,'Down',()=>move(1))
 const remove=button(timeline,'Remove',()=>{
  rows().splice(index,1);index=Math.max(0,Math.min(index,rows().length-1));render()
 })
 list.onchange=()=>{index=list.selectedIndex;render()}
 const previewButton=button(controls,'Preview',run)
 button(controls,'Stop',render)
 const capture=button(controls,'Use viewport',()=>{
  Object.assign(current(),position(original));render()
 })
 const listen=button(controls,'Listen',()=>play(current().voice))
 const upload=button(controls,'Import WAV',()=>input.click())
 input.onchange=async()=>{
  const file=input.files[0];input.value=''
  if(!file)return
  const row=current()
  try{
   if(file.size>8*1024**2)throw Error('Use a PCM WAV up to 8 MiB.')
   loading=upload.disabled=apply.disabled=true
   const bytes=new Uint8Array(await file.arrayBuffer())
   let raw=''
   for(let i=0;i<bytes.length;i+=16384)raw+=String.fromCharCode(...bytes.subarray(i,i+16384))
   const result=await api('voice',{name:file.name,data:btoa(raw)})
   names=result.voices
   if(row)row.voice=file.name
   render();report('Imported '+file.name+' into the project.')
  }catch(e){report(e)}
  finally{loading=upload.disabled=apply.disabled=false}
 }
 const apply=button(actions,'Apply',async()=>{
  if(loading)return
  await change('cinematics',tracks)
  dialog.close()
 })
 button(actions,'Cancel',()=>dialog.close())
 preview.width=560;preview.height=315
 left.append(list,timeline,form)
 right.append(preview,caption,controls,element('p','Import 16-bit PCM at 8 to 48 kHz. Imports stay in the project when you cancel.'))
 panes.append(left,right)
 dialog.append(element('h2','Cinematics and voices'),bar,panes,input,status,actions)
 dialog.onclose=()=>{stop();view.camera=original;view.draw();dialog.remove()}
 document.body.append(dialog);showDialog(dialog);render()
}

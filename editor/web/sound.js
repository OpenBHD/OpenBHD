// Preserve sample rate and channel order. Browser decoding can silently resample audio.
const maxBytes = 8 * 1024 * 1024
function decode(bytes) {
 const data = new DataView(bytes.buffer,bytes.byteOffset,bytes.length)
 const tag = i => String.fromCharCode(...bytes.subarray(i,i+4))
 const u16 = i => data.getUint16(i,true)
 const u32 = i => data.getUint32(i,true)
 if (tag(0)!=='RIFF'||tag(8)!=='WAVE'||u32(4)+8>bytes.length) throw Error('Invalid WAV header')
 let channels,rate
 for(let i=12;i+8<=u32(4)+8;){
  const id=tag(i), n=u32(i+4)
  i+=8
  if(i+n>u32(4)+8)break
  if(id==='fmt '){
   channels=u16(i+2);rate=u32(i+4)
   if(n<16||u16(i)!==1||u16(i+14)!==16||![1,2].includes(channels)||rate<8000||rate>48000)
    throw Error('Use 16-bit PCM WAV, mono or stereo at 8 to 48 kHz.')
  }
  if(id==='data'&&channels&&n&&n%(2*channels)===0){
   const samples=new Int16Array(n/2)
   for(let j=0;j<samples.length;j++)samples[j]=data.getInt16(i+2*j,true)
   return {samples,channels,rate,a:0,b:samples.length/channels}
  }
  i+=n+n%2
 }
 throw Error('No complete PCM data in WAV.')
}

function encode({samples,channels,rate}){
 const bytes=new Uint8Array(44+samples.byteLength), data=new DataView(bytes.buffer)
 const tag=(i,s)=>bytes.set(new TextEncoder().encode(s),i)
 const u16=(i,n)=>data.setUint16(i,n,true)
 const u32=(i,n)=>data.setUint32(i,n,true)
 tag(0,'RIFF');u32(4,bytes.length-8);tag(8,'WAVEfmt ');u32(16,16)
 u16(20,1);u16(22,channels);u32(24,rate);u32(28,rate*channels*2)
 u16(32,channels*2);u16(34,16);tag(36,'data');u32(40,samples.byteLength)
 for(let i=0;i<samples.length;i++)data.setInt16(44+i*2,samples[i],true)
 return bytes
}

function peak(samples,start,end){
 let level=0
 for(let i=start;i<end;i++)level=Math.max(level,Math.abs(samples[i]))
 return level
}

function edit(clip,op,db){
 const {channels,a,b,samples}=clip,lo=a*channels,hi=b*channels
 if(op==='trim')return {...clip,samples:samples.slice(lo,hi),a:0,b:b-a}
 const next=samples.slice()
 const gain=op==='normalize'?29204/(peak(samples,lo,hi)||1):Math.pow(10,db/20)
 for(let i=a;i<b;i++){
  const t=(i-a)/Math.max(1,b-a-1)
  const factor=op==='in'?t:op==='out'?1-t:op==='mute'?0:gain
  for(let j=i*channels;j<(i+1)*channels;j++)
   next[j]=Math.min(32767,Math.max(-32768,Math.round(samples[j]*factor)))
 }
 return {...clip,samples:next}
}

export function sound(state,api){
 const dialog=document.createElement('dialog')
 dialog.className='sound'
 dialog.innerHTML=`
 <h2>Sound editor</h2>
 <div class="strip">Project voice
 <select aria-label="Project voice"></select><button data-open>Open</button>
 <input type="file" accept=".wav" hidden><button data-import>Import WAV...</button>
 <i></i><button data-undo>Undo</button><button data-redo>Redo</button></div>
 <div class="scope"><canvas aria-label="Waveform. Drag to select a range."></canvas></div>
 <div class="info">16-bit PCM WAV, mono or stereo, 8 to 48 kHz, up to 8 MiB</div>
 <div class="strip"><button data-play>Play selection</button><button data-stop>Stop</button>
 <label><input type="checkbox">Loop</label><i></i>
 <label>Start (s)<input data-a type="number" min="0" step="any"></label>
 <label>End (s)<input data-b type="number" min="0" step="any"></label>
 <button data-all>Select all</button><span data-time></span></div>
 <div class="strip"><button data-trim>Trim to selection</button><button data-mute>Silence</button>
 <button data-in>Fade in</button><button data-out>Fade out</button>
 <button data-normalize title="Set peak to −1 dBFS">Normalize</button><i></i>
 <label>Gain (dB)<input data-db type="number" min="-60" max="30" value="-3" step="any"></label><button data-gain>Apply</button></div>
 <div class="strip">Save as<input type="text" maxlength="52" aria-label="New WAV filename">
 <button data-save>Add to project</button><button data-export>Export WAV...</button><button data-close>Close</button></div>
 <output role="status">Open a voice or import a WAV file. Drag on the waveform to select audio.</output>`
 const q=s=>dialog.querySelector(s),field=k=>q('[data-'+k+']')
 const canvas=q('canvas'),ctx=canvas.getContext('2d'),status=q('output')
 const list=q('select'),input=q('[type=file]'),filename=q('[type=text]'),loop=q('[type=checkbox]')
 const undo=[],redo=[]
 let clip,saved,source,audio,timer,busy=false,anchor=null,trace,level
 const count=()=>clip.samples.length/clip.channels
 function report(message,error=false){
  status.textContent=message
  status.toggleAttribute('data-error',error)
 }
 function voices(names){
  list.replaceChildren(...names.map(name=>new Option(name,name)))
 }
 function draw(cursor){
  const w=canvas.width,h=canvas.height
  ctx.fillStyle='#0c1416';ctx.fillRect(0,0,w,h)
  if(!clip)return
  const {samples,channels,a,b,rate}=clip,frames=count(),height=(h-19)/channels
  ctx.fillStyle='#264d6d';ctx.fillRect(w*a/frames,19,w*(b-a)/frames,h-19)
  for(let i=0;i<10;i++){
   const x=Math.floor(i*w/10)
   ctx.fillStyle='#38464a';ctx.fillRect(x,16,1,h)
   ctx.fillStyle='#c5d5d8';ctx.fillText((frames*i/10/rate).toFixed(2)+' s',x+3,13)
  }
  if(!trace){
   trace=[]
   for(let ch=0;ch<channels;ch++){
    const mid=19+height*(ch+.5)
    for(let x=0;x<w;x++){
     let lo=0,hi=0
     const end=Math.ceil((x+1)*frames/w)*channels
     for(let i=Math.floor(x*frames/w)*channels+ch;i<end;i+=channels){
      lo=Math.min(lo,samples[i]);hi=Math.max(hi,samples[i])
     }
     trace.push([x,mid-height*hi/65536,Math.max(1,height*(hi-lo)/65536),hi===32767||lo===-32768])
    }
   }
  }
  for(const [x,y,n,clipped] of trace){
   ctx.fillStyle=clipped?'#ff735f':'#80ddb2';ctx.fillRect(x,y,1,n)
  }
  ctx.fillStyle='#ffe491'
  for(const x of [a,b])ctx.fillRect(Math.min(w-1,Math.floor(x*w/frames)),19,1,h)
  if(cursor!=null){ctx.fillStyle='white';ctx.fillRect(cursor*w/frames,0,2,h)}
 }
 function refresh(){
  for(const el of dialog.querySelectorAll('button,input,select')){
   el.disabled=busy||(!clip&&!el.matches('[data-open],[data-import],[data-close],select,[type=file]'))
  }
  field('open').disabled=busy||!list.value
  field('undo').disabled=busy||!undo.length
  field('redo').disabled=busy||!redo.length
  field('stop').disabled=!source
  if(clip){
   const {rate,channels,a,b}=clip
   field('a').value=(a/rate).toFixed(6);field('b').value=(b/rate).toFixed(6)
   field('time').textContent=((b-a)/rate).toFixed(3)+' s'
   const db=level?(20*Math.log10(level/32768)).toFixed(1)+' dBFS':'silent'
   q('.info').textContent=rate+' Hz   '+(channels===1?'Mono':'Stereo')+'   '+count()+' frames   '+(count()/rate).toFixed(3)+' s   Peak '+db
  }
  draw()
 }
 function stop(){
  cancelAnimationFrame(timer)
  if(source){source.onended=null;source.stop();source.disconnect();source=null}
  field('stop').disabled=true
  draw()
 }
 function set(next){
  stop();clip=next;trace=null
  level=peak(clip.samples,0,clip.samples.length)
  refresh()
 }
 function select(a,b){
  stop()
  clip.a=Math.min(count()-1,Math.max(0,a))
  clip.b=Math.max(clip.a+1,Math.min(count(),b))
  refresh()
 }
 function discard(){return !clip||clip.samples===saved||confirm('Discard unsaved audio edits?')}
 function load(bytes,name){
  const next=decode(bytes)
  undo.length=redo.length=0
  saved=next.samples
  filename.value=name.replace(/\.wav$/i,'').replace(/[^A-Za-z0-9_-]/g,'_').slice(0,43)+(list.value===name?'_edit':'')+'.wav'
  set(next)
  report('Drag to select audio. Space plays or stops the selection.')
 }
 async function run(fn){
  if(busy)return
  busy=true;refresh()
  try{await fn()}catch(e){report(e.message,true)}finally{busy=false;refresh()}
 }
 const on=(k,fn)=>field(k).onclick=()=>run(fn)
 on('open',async()=>{
  if(!discard())return
  const name=list.value,result=await api('voice_read',{name})
  load(Uint8Array.from(atob(result.data),x=>x.charCodeAt(0)),name)
 })
 field('import').onclick=()=>input.click()
 input.onchange=()=>run(async()=>{
  const file=input.files[0];input.value=''
  if(!file||!discard())return
  if(file.size>maxBytes)throw Error('Choose a WAV up to 8 MiB.')
  load(new Uint8Array(await file.arrayBuffer()),file.name)
 })
 on('all',()=>select(0,count()))
 for(const key of ['a','b'])field(key).onchange=()=>{
  const n=Math.round(field(key).valueAsNumber*clip.rate)
  if(!Number.isFinite(n))return refresh()
  if(key==='a')select(Math.min(n,clip.b-1),clip.b)
  else select(clip.a,n)
 }
 const frame=e=>Math.round(count()*e.offsetX/canvas.clientWidth)
 canvas.onpointerdown=e=>{
  if(!clip||busy||e.button)return
  canvas.setPointerCapture(e.pointerId)
  anchor=frame(e);select(anchor,count())
 }
 canvas.onpointermove=e=>{
  if(anchor!==null&&!busy)select(Math.min(anchor,frame(e)),Math.max(anchor,frame(e)))
 }
 canvas.onlostpointercapture=()=>anchor=null
 for(const op of ['trim','mute','in','out','normalize','gain'])on(op,()=>{
  const db=field('db').valueAsNumber
  if(op==='gain'&&(!Number.isFinite(db)||!field('db').checkValidity()))throw Error('Choose gain from −60 to +30 dB.')
  undo.push(clip);if(undo.length>10)undo.shift()
  redo.length=0;set(edit(clip,op,db))
  report(level>=32767?'Full scale reached. Check red peaks for clipping.':'Edited selection. Add to project under a new name or export a WAV.')
 })
 on('undo',()=>{redo.push(clip);set(undo.pop())})
 on('redo',()=>{undo.push(clip);set(redo.pop())})
 on('play',async()=>{
  stop()
  audio??=new AudioContext()
  await Promise.race([audio.resume(),new Promise((_,reject)=>setTimeout(()=>reject(Error('Audio unavailable. Check browser playback permissions.')),3000))])
  const {a,b,channels,rate,samples}=clip
  const buffer=audio.createBuffer(channels,b-a,rate)
  for(let ch=0;ch<channels;ch++){
   const out=buffer.getChannelData(ch)
   for(let i=a;i<b;i++)out[i-a]=samples[i*channels+ch]/32768
  }
  source=audio.createBufferSource();source.buffer=buffer;source.loop=loop.checked
  source.connect(audio.destination)
  const start=audio.currentTime
  source.onended=stop;source.start()
  function tick(){draw(a+((audio.currentTime-start)*rate)%(b-a));timer=requestAnimationFrame(tick)}
  tick()
 })
 loop.onchange=()=>{if(source)source.loop=loop.checked}
 on('stop',stop)
 function name(){
  const n=filename.value.trim().replace(/\.wav$/i,'')
  if(!/^[A-Za-z0-9_-]{1,48}$/.test(n))throw Error('Use letters, digits, underscores and hyphens in the filename.')
  return n+'.wav'
 }
 on('save',async()=>{
  const bytes=encode(clip),file=name()
  let raw=''
  for(let i=0;i<bytes.length;i+=16384)raw+=String.fromCharCode(...bytes.subarray(i,i+16384))
  const result=await api('voice',{name:file,data:btoa(raw)})
  voices(result.voices);list.value=file;saved=clip.samples
  report('Added '+file+'. Assign it in Cinematics and voices, then save the mission.')
 })
 on('export',()=>{
  const link=document.createElement('a')
  link.download=name();link.href=URL.createObjectURL(new Blob([encode(clip)],{type:'audio/wav'}))
  link.click();setTimeout(()=>URL.revokeObjectURL(link.href),30000)
  saved=clip.samples;report('Exported '+link.download)
 })
 field('close').onclick=()=>{if(!busy&&discard())dialog.close()}
 dialog.oncancel=e=>{if(busy||!discard())e.preventDefault()}
 dialog.onkeydown=e=>{
  e.stopPropagation()
  if(e.target.matches('input,select'))return
  const action=e.code==='Space'?(source?'stop':'play'):e.ctrlKey?({KeyZ:'undo',KeyY:'redo',KeyA:'all'})[e.code]:null
  if(action){e.preventDefault();if(!e.repeat)field(action).click()}
 }
 const resize=new ResizeObserver(()=>{
  canvas.width=canvas.clientWidth;canvas.height=canvas.clientHeight;trace=null;draw()
 })
 dialog.onclose=()=>{resize.disconnect();stop();audio?.close();dialog.remove()}
 document.body.append(dialog);voices(state.voices);dialog.showModal();resize.observe(canvas);refresh()
}

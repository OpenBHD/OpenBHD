export function debuggerPanel(state,api){
 const d=document.createElement('dialog')
 d.className='debugger'
 d.innerHTML=`<h2>Mission debugger</h2>
 <div class="strip">
 <label>Start<select name="start"></select></label><button name="restart">Restart</button>
 <button name="play">Resume</button><button name="step">Step 50 ms</button>
 <label>Ticks<input name="ticks" type="number" value="20" min="1" max="600"></label><button name="advance">Advance</button>
 <label>Speed<select name="speed"><option value="1">1×</option><option value="4">4×</option><option value="16">16×</option></select></label>
 <time data-clock></time><button name="close">Close</button>
 </div>
 <div class="panes">
 <div>
 <div class="tray"><canvas width="960" height="540" aria-label="Native camera"></canvas></div>
 <div class="strip"><label>Watch SSN<input type="number" min="1" max="65535" name="ssn"></label>
 <button name="watch">Inspect</button><button name="clear">Clear</button>
 <button class="end" name="capture">Save frame...</button></div>
 <div class="stats tray"></div></div>
 <div>
 <fieldset><legend>Mission events</legend>
 <select class="events" size="7" aria-label="Events"></select>
 <div class="strip"><button name="break">Break on event</button><button name="remove">Clear</button><span data-break></span></div>
 <div class="inspect tray"></div></fieldset>
 <fieldset><legend>Objectives</legend><div data-objectives></div></fieldset>
 </div></div>
 <div class="strip"><b>Firing history</b><span>Choose a row to inspect its event.</span><span class="end" data-count></span></div>
 <select class="log" size="5" aria-label="Fired events"></select>
 <output role="status">Starting an isolated simulation with neutral input...</output>`
 const q=s=>d.querySelector(s),$=n=>q('[name="'+n+'"]')
 const events=q('.events'),log=q('.log'),canvas=q('canvas'),status=q('output')
 let busy=false,running=false,timer,latest,shot,breakpoint=null,ssn=null,focus=state.events.length?0:null
 const position=p=>p.map(n=>n.toFixed(2)).join('   ')
 function notice(text,error=false){status.textContent=text;status.classList.toggle('failed',error)}
 function buttons(){
  for(const k of ['advance','step','ticks','restart','start','watch','clear','ssn','break','remove'])
   $(k).disabled=busy||running
  $('play').textContent=running?'Pause':'Resume'
  $('play').disabled=!running&&(busy||!latest||latest.ended)
  $('step').disabled||=!latest||latest.ended
  $('advance').disabled||=!latest||latest.ended
  $('break').disabled||=focus===null
  $('remove').disabled||=breakpoint===null
  $('capture').disabled=!shot||busy
  events.disabled=log.disabled=busy||running
  q('[data-break]').textContent=breakpoint===null?'No breakpoint':'Break at event '+breakpoint
 }
 function pause(){
  running=false;clearTimeout(timer);buttons()
 }
 function inspect(row){
  const target=q('.inspect')
  target.replaceChildren()
  function line(text,failed=false){
   const p=document.createElement('div');p.textContent=text
   if(failed)p.className='failed'
   target.append(p)
  }
  if(!row)return line('No BMS events')
  line('Event '+row.index+'   '+row.state+'   Delay '+row.delay.toFixed(2)+' s')
  if(row.state==='unsupported')line('The native interpreter skipped this rule.',true)
  if(row.due!==null)line('Waiting for '+row.due.toFixed(2)+' s or order dispatch.')
  if(row.checked!==null)line('Last tested at '+row.checked.toFixed(2)+' s')
  for(const p of row.predicates)
   line([p.join,p.passed===null?'Untested':p.passed?'Pass':'Fail',p.label].filter(Boolean).join('   '),p.passed===false)
  if(!row.predicates.length)line('No conditions')
  for(const a of row.actions)line('Then   '+a)
  if(row.omitted)line(row.omitted+' records omitted.')
 }
 function render(s){
  q('[data-clock]').textContent=s.seconds.toFixed(2)+' s   Tick '+s.tick
  const actor=s.watched
  const watch=actor?'SSN '+actor.ssn+'   '+position(actor.position)+'   '+(actor.alive?'Alive':'Inactive')+
    (actor.health!==null?'   HP '+actor.health:'')+
    (actor.group==null?'':'\nTeam '+actor.team+'   Group '+actor.group+'   Route '+actor.route+'   Point '+actor.waypoint):'No watch selected'
  q('.stats').textContent='Player   '+position(s.position)+'   HP '+s.health+'   Carrier '+s.carrier+'\n'+watch
  const tags=['visible','complete','failed']
  q('[data-objectives]').textContent=tags.map(k=>{
   const indices=Array.from({length:8},(_,i)=>s.objectiveMasks[k]&(1<<i)?i+1:0).filter(Boolean)
   return k[0].toUpperCase()+k.slice(1)+' '+(indices.join(', ')||'none')
  }).join('     ')
  s.states.forEach((phase,i)=>{
   const o=events.options[i]
   const text=(i===breakpoint?'● ':'')+i+'   '+phase+'   '+o.dataset.summary
   if(o.textContent!==text)o.textContent=text
  })
  if(events.value!==String(focus)){
   events.value=focus
   events.selectedOptions[0]?.scrollIntoView({block:'nearest'})
  }
  for(const entry of s.log){
   log.add(new Option(entry.seconds.toFixed(2)+' s    Event '+entry.event+'    '+entry.actions.join(', '),entry.event))
   if(log.length>512)log.remove(0)
  }
  if(s.omitted)log.add(new Option(s.omitted+' additional events omitted',''))
  if(s.log.length)log.scrollTop=log.scrollHeight
  q('[data-count]').textContent=s.fired+' fired     '+s.unsupported+' unsupported'
  inspect(s.event)
  if(s.ended||s.breakpoint!==null)pause()
  notice(s.ended?'Stopped. '+(s.health<=0?'Player died':s.tick>=72000?'One hour limit':s.result):
   s.breakpoint!==null?'Breakpoint hit. Event '+s.breakpoint+' fired at '+s.seconds.toFixed(2)+' s.':
   (running?'Running':'Paused')+'. Neutral player input. Conditions are shown at their last evaluation.')
 }
 async function step(ticks=0,restart=false){
  if(busy)return
  busy=true;buttons()
  const start=performance.now()
  try{
   if(restart){
    latest=shot=null;log.replaceChildren()
    render(await api('debug_start',{start:+$('start').value}))
   }
   const args={ticks}
   if(focus!==null)args.event=focus
   if(breakpoint!==null)args.breakpoint=breakpoint
   if(ssn!==null)args.ssn=ssn
   latest=await api('debug_step',args)
   if(!d.open)return
   render(latest)
   shot=new Blob([await api('debug_capture')],{type:'image/png'})
   const image=await createImageBitmap(shot)
   canvas.getContext('2d').drawImage(image,0,0);image.close()
  }catch(e){pause();notice(e.message,true)}
  finally{
   busy=false;buttons()
   if(running&&d.open)timer=setTimeout(()=>step(5*+$('speed').value),Math.max(0,250-(performance.now()-start)))
  }
 }
 for(let i=1;i<=state.starts&&i<=4;i++)$('start').add(new Option(i,i))
 for(const event of state.events){
  const o=new Option('',events.length)
  const count=(n,label)=>n+' '+label+(n===1?'':'s')
  o.dataset.summary=count(event.triggers.length,'condition')+', '+count(event.actions.length,'action')
  events.add(o)
 }
 $('start').onchange=$('restart').onclick=()=>step(0,true)
 $('play').onclick=()=>{
  if(running){pause();notice('Paused after the current batch.');return}
  running=true;step(5*+$('speed').value)
 }
 $('step').onclick=()=>step(1)
 $('advance').onclick=()=>step(+$('ticks').value)
 $('watch').onclick=()=>{ssn=+$('ssn').value;step()}
 $('clear').onclick=()=>{ssn=null;$('ssn').value='';step()}
 events.onchange=()=>{focus=+events.value;step()}
 log.onchange=()=>{if(log.value){focus=+log.value;step()}}
 $('break').onclick=()=>{breakpoint=focus;step()}
 $('remove').onclick=()=>{breakpoint=null;step()}
 $('capture').onclick=()=>{
  const link=document.createElement('a')
  link.href=URL.createObjectURL(shot);link.download=latest.code+'-tick-'+latest.tick+'.png'
  link.click();setTimeout(()=>URL.revokeObjectURL(link.href),30000)
 }
 $('close').onclick=()=>d.close()
 d.onclose=()=>{pause();d.remove();api('debug_stop').catch(()=>{})}
 document.body.append(d);d.showModal();step(0,true)
}

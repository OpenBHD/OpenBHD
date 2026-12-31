// An ordered list of project dependencies, then local type bindings.
export async function manager({get,api,change,file,panel,notice,view}){
 const original=get(),info=await api('mod_info')
 if(original!==get())throw Error('Mission changed. Reopen the mod manager.')
 let doc=original
 const config=info.config
 const d=document.createElement('dialog')
 d.className='modManager'
 d.innerHTML=`<h2>Mod manager</h2>
 <section><strong></strong><label>Version <input name="version" size="10"></label>
 <label><input name="enabled" type="checkbox"> Enabled</label></section>
 <fieldset><legend>Dependencies in load order</legend>
 <div class="modRow"><select name="dependency" aria-label="Saved projects"></select><button name="add">Add</button>
 <button name="up">Up</button><button name="down">Down</button><button name="drop">Remove</button></div>
 <select name="deps" size="3" aria-label="Dependencies"></select></fieldset>
 <fieldset><legend>Local replacements</legend>
 <div class="modRow"><select name="target" aria-label="Object type"></select>
 <button name="assets">Project assets...</button></div>
 <div class="modRow">
 <label>Model<select name="model"></select></label><label>Texture<select name="texture"></select></label>
 <button name="bind">Set</button><button name="remove">Remove</button></div>
 <select name="rules" size="5" aria-label="Replacements"></select>
 <p>Applies to every object of this type in the x64 client. Original collision geometry stays in use.</p>
 </fieldset>
 <output role="status"></output>
 <div class="modRow"><button name="check">Check</button><button name="play">Playtest</button><button name="zip">Export ZIP...</button>
 <button name="save">Save project...</button><button name="apply">Apply</button><button name="close">Close</button></div>`
 const $=name=>d.querySelector('[name="'+name+'"]')
 const output=d.querySelector('output')
 d.querySelector('strong').textContent=doc.name||doc.title
 $('version').value=config.version
 $('enabled').checked=config.enabled
 const choices=Object.entries(info.available).filter(([n])=>n!==doc.name)
 for(const [name,version] of choices)$('dependency').add(new Option(name+'   '+version,name))
 if(!choices.length)$('dependency').add(new Option('No other saved projects',''))
 $('add').disabled=!choices.length
 const types=new Map()
 for(const o of doc.objects)if(info.types.includes(o.type))types.set(o.type,o.name)
 for(const row of config.overrides)if(!types.has(row.type))types.set(row.type,'Unused')
 for(const [type,name] of [...types].sort((a,b)=>a[1].localeCompare(b[1])))$('target').add(new Option(name+'   ('+type+')',type))
 const current=doc.objects[view.selected]
 if(types.has(current?.type))$('target').value=current.type
 else if(config.overrides.length)$('target').value=config.overrides[0].type
 for(const [label,ext] of [['model','.glb'],['texture','.png']]){
  $(label).add(new Option(label==='model'?'Original':'Model textures',''))
  for(const name of Object.keys(doc.assets))if(name.endsWith(ext))$(label).add(new Option(name,name))
 }
 function status(msg,err=false){output.textContent=msg;output.classList.toggle('error',err)}
 function active(){
  const i=config.overrides.findIndex(row=>row.type===+$('target').value)
  $('rules').selectedIndex=i;$('remove').disabled=i<0
  for(const k of ['model','texture']){
   const value=config.overrides[i]?.[k]||''
   if(value&&!(value in doc.assets)&&![...$(k).options].some(o=>o.value===value))
    $(k).add(new Option('Missing '+value,value))
   $(k).value=value
  }
 }
 function rows(index=0){
  $('deps').replaceChildren(...config.dependencies.map((dep,i)=>new Option((i+1)+'.   '+dep.name+'    '+dep.version)))
  $('deps').selectedIndex=Math.min(index,config.dependencies.length-1)
  $('deps').onchange()
  $('rules').replaceChildren(...config.overrides.map(row=>new Option(
   row.type+'   '+types.get(row.type)+'     '+(row.model||'Original mesh')+'     '+(row.texture||'Model textures'))))
  active()
 }
 $('deps').onchange=()=>{
  const i=$('deps').selectedIndex
  $('up').disabled=i<1;$('down').disabled=i<0||i===config.dependencies.length-1
  $('drop').disabled=i<0
 }
 $('target').onchange=active
 $('rules').onchange=()=>{
  const row=config.overrides[$('rules').selectedIndex]
  if(row){$('target').value=row.type;active()}
 }
 function changed(){status('Changes pending. Check the load order before playtesting.')}
 $('add').onclick=()=>{
  const name=$('dependency').value
  if(config.dependencies.some(v=>v.name===name))return status('Already in load order.',true)
  config.dependencies.push({name,version:info.available[name]});rows(config.dependencies.length-1);changed()
 }
 for(const [key,delta] of [['up',-1],['down',1],['drop',0]])$(key).onclick=()=>{
  const i=$('deps').selectedIndex
  if(i<0)return
  const [item]=config.dependencies.splice(i,1)
  if(delta)config.dependencies.splice(i+delta,0,item)
  rows(i+delta);changed()
 }
 $('remove').onclick=()=>{config.overrides=config.overrides.filter(o=>o.type!==+$('target').value);rows();changed()}
 $('bind').onclick=()=>{
  const row={type:+$('target').value,model:$('model').value,texture:$('texture').value}
  if(!row.type||!row.model&&!row.texture)return status('Select an object type and a GLB or PNG in Project assets.',true)
  const i=config.overrides.findIndex(o=>o.type===row.type)
  config.overrides[i<0?config.overrides.length:i]=row
  rows();changed()
 }
 function sync(){
  config.enabled=$('enabled').checked;config.version=$('version').value
  if(doc!==get())throw Error('Document changed. Reopen this window.')
  return JSON.stringify(config)!==JSON.stringify(doc.mod)
 }
 async function apply(){
  if(sync()){
   await change('mod_set',config)
   doc=get()
  }
 }
 function task(name,fn){
  $(name).onclick=async()=>{
   d.inert=true
   try{await fn()}catch(e){status(e.message,true)}
   finally{d.inert=false}
  }
 }
 task('check',async()=>{
  sync();status('Resolving dependencies and building replacements…')
  const r=await api('mod_check',{config})
  status([r.enabled?'Load order   '+r.order.map(x=>x.name+' '+x.version).join(',   '):'Disabled',
   Object.keys(r.owners).length+' active types      '+Math.ceil(r.compiledBytes/1024)+' KB compiled',...r.notes].join('\n'))
 })
 task('apply',async()=>{await apply();status('Applied in memory. Save the project to keep the configuration.')})
 task('play',async()=>{
  await apply()
  status('Building native playtest…')
  const result=await api('play',{start:+document.getElementById('slot').value})
  d.close();notice(result.updated?'Press F6 in the client to reload replacements.':'Playtest started')
 })
 task('assets',async()=>{await apply();d.close();await panel('studio')})
 task('save',async()=>{await apply();d.close();file('save')})
 task('zip',async()=>{
  if(sync()||doc.dirty||!doc.name)throw Error('Save the project before exporting.')
  status('Building package…')
  const zip=await api('mod_download'),a=document.createElement('a')
  a.href=URL.createObjectURL(new Blob([zip],{type:'application/zip'}))
  a.download=doc.name+'-'+config.version+'.zip';a.click()
  setTimeout(()=>URL.revokeObjectURL(a.href),30000)
  status('Exported '+a.download+'   '+Math.ceil(zip.byteLength/1024)+' KB')
 })
 function discard(){return doc!==get()||!sync()||confirm('Discard pending changes to the mod configuration?')}
 $('close').onclick=()=>{if(discard())d.close()}
 d.oncancel=e=>{if(!discard())e.preventDefault()}
 d.onclose=()=>d.remove()
 $('version').oninput=$('enabled').onchange=changed
 status('Later projects replace earlier bindings for the same type. Local replacements load last.')
 rows();document.body.append(d);d.showModal()
}

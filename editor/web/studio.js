// Browser bridge for the project library. Never resolve filenames as URLs.
function bytes(data){
 const raw=atob(data),u=new Uint8Array(raw.length)
 for(let i=0;i<raw.length;i++)u[i]=raw.charCodeAt(i)
 return u
}
function encode(data){
 let raw=''
 for(let i=0;i<data.length;i+=16384)raw+=String.fromCharCode(...data.subarray(i,i+16384))
 return btoa(raw)
}
async function read(api,name){
 return bytes((await api('asset_read',{name})).data)
}

export async function studioRequest(op,args,api,view){
 const {name,output,...options}=args
 if(op==='animation_capture'){
  const track=await api('animation_read',{name})
  const {animationCapture}=await import('./animation.js')
  return {png:animationCapture(view,track,args.frame).split(',')[1]}
 }
 if(op==='lighting_capture'){
  const {previewLighting}=await import('./environment.js')
  return {png:previewLighting(view,args)}
 }
 if(op==='map_capture'){
  const {overview}=await import('./map.js')
  const canvas=document.createElement('canvas')
  canvas.style.cssText='position:fixed;left:-1200px;width:1024px;height:1024px;visibility:hidden'
  document.body.append(canvas)
  try{
   overview(canvas,view,()=>{},()=>{}).draw()
   return {png:canvas.toDataURL().split(',')[1]}
  }finally{canvas.remove()}
 }
 if(op==='model_copy'){
  const data=view.mesh.get(args.type)?.data
  if(!data)throw Error('Choose a mesh loaded in the current mission.')
  const {pbrCopy}=await import('./assets.js')
  const {exportGLB}=await import('./asset_pbr.js')
  const asset=await pbrCopy(data,view.tiles)
  try{
   const file=await exportGLB(asset.data,null,asset.materials)
   return {data:encode(new Uint8Array(await file.arrayBuffer()))}
  }finally{for(const m of asset.materials)m.baseMap?.close()}
 }
 const data=await read(api,name)
 if(op==='texture_filter'){
  const {readImage,filter}=await import('./texture.js')
  const ctx=await readImage(data,name)
  filter(ctx,options)
  return {data:ctx.canvas.toDataURL().split(',')[1]}
 }
 if(op==='model_inspect'){
  const {importAsset}=await import('./asset_import.js')
  const model=await importAsset(data.buffer,name)
  try{
   return {result:{triangles:model.data.length/24,groups:model.groups,materials:model.materials.map(m=>({
    name:m.name,baseColor:m.baseColor,roughness:m.roughness,metallic:m.metallic,
    maps:['baseMap','normalMap','ormMap','occlusionMap'].filter(k=>m[k])}))}}
  }finally{for(const m of model.materials)for(const v of Object.values(m))if(v instanceof ImageBitmap)v.close()}
 }
 const {captureAsset,editAsset}=await import('./assets.js')
 try{
  for(const k of ['baseMap','normalMap','ormMap','occlusionMap'])if(options[k]){
   const png=await read(api,options[k])
   options[k]=await createImageBitmap(new Blob([png],{type:'image/png'}))
  }
  if(op==='model_capture')return {png:(await captureAsset(data.buffer,name,options)).split(',')[1]}
  if(op==='material_export'){
   const glb=await editAsset(data.buffer,name,options)
   return {data:encode(glb)}
  }
  throw Error('Unknown asset operation')
 }finally{for(const v of Object.values(options))if(v instanceof ImageBitmap)v.close()}
}

export function studio(state,view,api){
 const d=document.createElement('dialog')
 d.className='studio'
 d.innerHTML=`<h2>Project assets</h2>
 <div><div><select size="12" aria-label="Project files"></select>
 <p>GLB, embedded glTF, OBJ, STL, PLY and PNG. JPEG and uncompressed TGA convert to PNG. Save the project to keep these files.</p></div>
 <section><button name="add">Import...</button><button name="new">New texture...</button><button name="open">View...</button>
 <button name="export">Export...</button><button name="remove">Remove</button>
 <button name="close">Close</button></section></div><output></output>`
 const list=d.querySelector('select'),status=d.querySelector('output')
 const btn=id=>d.querySelector('[name="'+id+'"]')
 function refresh(pick){
  list.replaceChildren(...Object.entries(state.assets).map(([name,size])=>new Option(name+'    '+Math.ceil(size/1024)+' KB',name)))
  if(pick)list.value=pick
  else if(list.length)list.selectedIndex=0
  for(const id of ['open','remove','export'])btn(id).disabled=!list.length
  status.textContent=list.length+' files. Choose View to edit a model or paint a texture.'
 }
 function run(fn){return async()=>{try{await fn()}catch(e){status.textContent=e.message}}}
 btn('add').onclick=()=>{
  const file=document.createElement('input')
  file.type='file';file.multiple=true;file.accept='.glb,.gltf,.obj,.stl,.ply,.png,.jpg,.jpeg,.tga'
  file.onchange=run(async()=>{
   for(const f of file.files){
    if(f.size>32*1024**2)throw Error('Maximum file size is 32 MiB.')
    let name=f.name.replace(/\.[^.]+$/,s=>s.toLowerCase()).replaceAll(' ','_')
    const raw=new Uint8Array(await f.arrayBuffer())
    let data
    if(/\.(jpe?g|tga)$/.test(name)){
     const {readImage}=await import('./texture.js')
     data=(await readImage(raw,name)).canvas.toDataURL().split(',')[1]
     name=name.replace(/\.[^.]+$/,'.png')
    }else data=encode(raw)
    await api('asset_add',{name,data})
    refresh(name)
   }
  })
  file.click()
 }
 const store=async(name,data)=>{
  await api('asset_add',{name,data})
  refresh(name)
 }
 btn('new').onclick=run(async()=>{
  const {newTexture}=await import('./texture.js')
  newTexture(store)
 })
 list.ondblclick=btn('open').onclick=run(async()=>{
  const name=list.value,data=await read(api,name)
  if(name.endsWith('.png')){
   const {readImage,texture}=await import('./texture.js')
   texture(await readImage(data,name),name,store)
   return
  }
  const {openAsset}=await import('./assets.js')
  await openAsset(view,data.buffer,name)
 })
 btn('remove').onclick=run(async()=>{
  if(!confirm('Remove '+list.value+' from the project?'))return
  await api('asset_remove',{name:list.value});refresh()
 })
 btn('export').onclick=run(async()=>{
  const a=document.createElement('a')
  a.download=list.value;a.href=URL.createObjectURL(new Blob([await read(api,a.download)]))
  a.click();setTimeout(()=>URL.revokeObjectURL(a.href),30000)
 })
 btn('close').onclick=()=>d.close()
 d.onclose=()=>d.remove()
 refresh();document.body.append(d);d.showModal()
}

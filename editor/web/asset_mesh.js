import {fragment} from './asset_pbr.js'
// Static Z-up preview triangles. OBJ has no BHD rig, LOD or collision records.
export function obj(data){
 const lines=['# BHD editor preview, Z up']
 let last
 for(let i=0;i<data.length;i+=24){
  const tile=data[i+5]
  if(last!==tile)lines.push('usemtl '+(tile<0?'plain':'tile_'+tile))
  last=tile
  const face=[]
  for(let j=i;j<i+24;j+=8){
   lines.push('v '+data.slice(j,j+3).join(' '),'vt '+data[j+3]+' '+(1-data[j+4]))
   const n=j/8+1
   face.push(n+'/'+n)
  }
  lines.push('f '+face.join(' '))
 }
 return lines.join('\n')+'\n'
}
export function parseOBJ(text,fallback,allowed){
 const positions=[],coords=[],data=[]
 const bad=()=>{throw Error('Invalid or oversized OBJ geometry')}
 function lookup(a,n){
  const v=a[n<0?a.length+Number(n):Number(n)-1]
  return v||bad()
 }
 let tile=fallback
 for(const line of text.split('\n')){
  const [kind,...args]=line.split('#')[0].trim().split(/\s+/)
  if(kind==='v'||kind==='vt'){
   const n=kind==='v'?3:2,values=args.slice(0,n).map(Number)
   if(values.length!==n||values.some(x=>!Number.isFinite(x)||Math.abs(x)>32768))bad()
   const list=n===3?positions:coords
   if(list.push(values)>300000)bad()
  }else if(kind==='usemtl'){
   const id=Number(args[0]?.match(/^tile_(\d+)$/)?.[1])
   tile=args[0]==='plain'?-1:allowed.includes(id)?id:fallback
  }else if(kind==='f'){
   if(args.length<3||args.length>256)bad()
   const face=args.map(word=>{
    const [p,t]=word.split('/')
    const [u,v]=t?lookup(coords,t):[0,1]
    return [...lookup(positions,p),u,1-v,tile,0xbebeb8,1]
   })
   for(let j=2;j<face.length;j++){
    if(data.length>=2400000)bad()
    data.push(...face[0],...face[j-1],...face[j])
   }
  }
 }
 if(!data.length)bad()
 return new Float32Array(data)
}

export function renderer(canvas){
 const gl=canvas.getContext('webgl',{antialias:true,preserveDrawingBuffer:true})
 if(!gl)throw Error('Model preview requires WebGL')
 gl.getExtension('OES_standard_derivatives')
 const program=gl.createProgram()
 for(const [kind,src] of [[gl.VERTEX_SHADER,`
 attribute vec3 pos,mat,normal;
 attribute vec2 uv;
 uniform vec3 center,right,up,forward;
 uniform vec2 scale;
 varying vec2 tex;
 varying vec3 color,norm,world;
 varying float light;
 void main(){
  world=pos; norm=normal;
  vec3 p=pos-center;
  gl_Position=vec4(vec2(dot(p,right),dot(p,up))*scale,dot(p,forward)*0.00001,1.);
  tex=uv;
  color=mod(floor(mat.y/vec3(65536.,256.,1.)),256.)/255.;
  light=mat.z;
 }`],[gl.FRAGMENT_SHADER,fragment]]){
  const s=gl.createShader(kind)
  gl.shaderSource(s,src);gl.compileShader(s);gl.attachShader(program,s);gl.deleteShader(s)
 }
 gl.linkProgram(program)
 if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program))
 gl.useProgram(program)
 const uniform=n=>gl.getUniformLocation(program,n)
 gl.enable(gl.DEPTH_TEST)
 gl.clearColor(.14,.17,.2,1)
 gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer())
 for(const [name,n,offset] of [['pos',3,0],['uv',2,12],['mat',3,20],['normal',3,32]]){
  const k=gl.getAttribLocation(program,name)
  gl.enableVertexAttribArray(k)
  gl.vertexAttribPointer(k,n,gl.FLOAT,false,44,offset)
 }
 const units=['image','orm','normalMap','ao']
 const textures=units.map((n,i)=>{
  gl.uniform1i(uniform(n),i)
  gl.activeTexture(gl.TEXTURE0+i)
  const t=gl.createTexture()
  gl.bindTexture(gl.TEXTURE_2D,t)
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR)
  for(const param of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])
   gl.texParameteri(gl.TEXTURE_2D,param,gl.CLAMP_TO_EDGE)
  const fallback=new Uint8Array(i===2?[128,128,255,255]:[255,255,255,255])
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,fallback)
  return {t,fallback}
 })
 function bind(i,image){
  const state=textures[i]
  if(image===state.image)return
  gl.activeTexture(gl.TEXTURE0+i)
  gl.bindTexture(gl.TEXTURE_2D,state.t)
  if(image instanceof Uint8Array)
   gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,128,128,0,gl.RGBA,gl.UNSIGNED_BYTE,image)
  else if(image)gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image)
  else gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,state.fallback)
  state.image=image
 }
 let groups=[],packed,order,lastWire,lastLength
 function load(data,wire,normals=null,fixed=false){
  const reuse=fixed&&lastLength===data.length&&lastWire===wire
  if(!reuse){
   const counts=new Map()
   for(let i=5;i<data.length;i+=24)counts.set(data[i],(counts.get(data[i])||0)+(wire?6:3))
   groups=[...counts]
   let offset=0
   for(const [id,n] of groups){counts.set(id,offset);offset+=n}
   order=new Uint32Array(offset)
   const indices=wire?[0,1,1,2,2,0]:[0,1,2]
   for(let i=0;i<data.length;i+=24){
    const id=data[i+5]
    let index=counts.get(id)
    for(const j of indices)order[index++]=i/8+j
    counts.set(id,index)
   }
   packed=new Float32Array(offset*11)
   lastLength=data.length;lastWire=wire
  }
  for(let i=0;i<order.length;i++){
   const index=order[i]
   for(let j=0;j<8;j++)packed[i*11+j]=data[index*8+j]
   if(normals)for(let j=0;j<3;j++)packed[i*11+8+j]=normals[index*3+j]
  }
  if(reuse)gl.bufferSubData(gl.ARRAY_BUFFER,0,packed)
  else gl.bufferData(gl.ARRAY_BUFFER,packed,gl.DYNAMIC_DRAW)
 }
 function draw(center,size,yaw,pitch,zoom,wire,tiles,only,materials=null){
  const w=canvas.clientWidth||canvas.width,h=canvas.clientHeight||canvas.height
  if(canvas.width!==w)canvas.width=w
  if(canvas.height!==h)canvas.height=h
  gl.viewport(0,0,w,h)
  gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT)
  const a=Math.cos(yaw),b=Math.sin(yaw),c=Math.cos(pitch),d=Math.sin(pitch),s=zoom*1.85*Math.min(w,h)/size
  gl.uniform3fv(uniform('center'),center)
  gl.uniform3f(uniform('right'),a,-b,0)
  gl.uniform3f(uniform('up'),b*d,a*d,c)
  gl.uniform3f(uniform('forward'),b*c,a*c,-d)
  gl.uniform2f(uniform('scale'),s/w,s/h)
  let start=0
  for(const [id,count] of groups){
   if(only===null||only===id){
    const m=materials?.[id]
    if(!wire){
     bind(0,m?m.baseMap:tiles[id])
     if(m){bind(1,m.ormMap);bind(2,m.normalMap);bind(3,m.occlusionMap)}
    }
    gl.uniform4fv(uniform('tint'),m?.baseColor||[1,1,1,1])
    gl.uniform1f(uniform('metal'),m?.metallic??0)
    gl.uniform1f(uniform('rough'),m?.roughness??1)
    gl.uniform1f(uniform('mode'),wire?-1:m?2:id>=0?1:0)
    gl.drawArrays(wire?gl.LINES:gl.TRIANGLES,start,count)
   }
   start+=count
  }
 }
 return {load,draw,close:()=>gl.getExtension('WEBGL_lose_context')?.loseContext()}
}

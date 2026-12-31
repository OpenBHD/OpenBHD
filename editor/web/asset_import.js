// Read local, self-contained static models. Never resolve uploaded URI paths.
import {parseOBJ} from './asset_mesh.js'
const decoder=new TextDecoder(),limit=32*1024*1024
function check(ok,msg='Invalid or unsupported model data'){
 if(!ok)throw Error(msg)
}
function integer(n,max=limit){
 check(Number.isInteger(n)&&n>=0&&n<=max)
 return n
}
function vector(v,n,type){
 check(Array.isArray(v)&&v.length===n&&v.every(k=>Number.isFinite(k)&&Math.abs(k)<=(type==="SCALAR"?1000000:32768)))
 return v
}
function embedded(uri){
 check(typeof uri==='string'&&/^data:[^,]*;base64,/.test(uri),'Embed all buffers and images before importing')
 return Uint8Array.from(atob(uri.slice(uri.indexOf(',')+1)),c=>c.charCodeAt(0))
}
function unpack(bytes){
 const reader=new DataView(bytes.buffer)
 if(reader.getUint32(0,true)!==0x46546c67)return [JSON.parse(decoder.decode(bytes))]
 check(reader.getUint32(4,true)===2&&reader.getUint32(8,true)===bytes.length)
 let doc,bin
 for(let i=12;i<bytes.length;){
  const length=reader.getUint32(i,true),kind=reader.getUint32(i+4,true)
  i+=8;check(length%4===0&&length<=bytes.length-i)
  const chunk=bytes.subarray(i,i+length)
  if(kind===0x4e4f534a)doc=JSON.parse(decoder.decode(chunk))
  if(kind===0x004e4942)bin=chunk
  i+=length
 }
 return [doc,bin]
}
function multiply(a,b){
 return a.map((_,i)=>{
  const c=i&12,r=i%4
  return a[r]*b[c]+a[4+r]*b[c+1]+a[8+r]*b[c+2]+a[12+r]*b[c+3]
 })
}
function transform(n){
 if(n.matrix)return vector(n.matrix,16)
 const [a,b,c]=vector(n.translation??[0,0,0],3),[u,v,t]=vector(n.scale??[1,1,1],3)
 const [x,y,z,w]=vector(n.rotation??[0,0,0,1],4)
 return [u*(1-2*(y*y+z*z)),u*2*(x*y+w*z),u*2*(x*z-w*y),0,
  v*2*(x*y-w*z),v*(1-2*(x*x+z*z)),v*2*(y*z+w*x),0,
  t*2*(x*z+w*y),t*2*(y*z-w*x),t*(1-2*(x*x+y*y)),0,a,b,c,1]
}
function cross(a,b){return a.map((_,k)=>a[(k+1)%3]*b[(k+2)%3]-a[(k+2)%3]*b[(k+1)%3])}
function unit(v){const d=Math.hypot(...v)||1;return v.map(x=>x/d)}
function name(s,fallback){return typeof s==='string'?s.slice(0,100):fallback}
export async function bitmap(bytes){
 const v=new DataView(bytes.buffer,bytes.byteOffset,bytes.length)
 let w,h
 if(v.getUint32(0)===0x89504e47){
  w=v.getUint32(16);h=v.getUint32(20)
 }else if(v.getUint16(0)===0xffd8){
  for(let i=2;i+9<bytes.length&&bytes[i]===255;){
   const marker=bytes[i+1]
   if([192,193,194].includes(marker)){h=v.getUint16(i+5);w=v.getUint16(i+7);break}
   const n=v.getUint16(i+2);check(n>=2);i+=2+n
  }
 }
 check(w&&h&&w<=4096&&h<=4096,'Use a PNG or JPEG up to 4096 × 4096')
 return createImageBitmap(new Blob([bytes]),{premultiplyAlpha:'none',colorSpaceConversion:'none'})
}
async function gltf(bytes){
 const [doc,bin]=unpack(bytes)
 check(doc?.asset?.version==='2.0'&&!doc.extensionsRequired?.length,'Use uncompressed glTF 2.0 without required extensions')
 const buffers=doc.buffers.map((b,i)=>{
  const data=i===0&&!b.uri?bin:embedded(b.uri)
  check(data&&integer(b.byteLength)<=data.length)
  return data
 })
 function block(id){
  const b=doc.bufferViews[integer(id)],data=buffers[integer(b.buffer)]
  const start=integer(b.byteOffset??0),end=start+integer(b.byteLength)
  check(end<=data.length)
  return data.subarray(start,end)
 }
 function accessor(id,type){
  const a=doc.accessors[integer(id)],count=integer(a.count,1000000)
  check(a.type===type&&!a.sparse,'Sparse or mismatched accessor')
  check(typeof a.componentType==='number')
  const [method,width,scale]=({5126:['getFloat32',4,1],5125:['getUint32',4,4294967295],
   5123:['getUint16',2,65535],5121:['getUint8',1,255],5120:['getInt8',1,127],5122:['getInt16',2,32767]})[a.componentType]||[]
  check(method&&count>0)
  const bytes=block(a.bufferView),reader=new DataView(bytes.buffer,bytes.byteOffset,bytes.length)
  const n=type==='VEC3'?3:type==='VEC2'?2:1,start=integer(a.byteOffset??0)
  const stride=integer(doc.bufferViews[a.bufferView].byteStride??width*n,252)
  check(stride>=width*n&&start+stride*(count-1)+n*width<=bytes.length)
  return {count,read(i){
   const p=start+integer(i,count-1)*stride
   return vector(Array.from({length:n},(_,k)=>{
    const v=reader[method](p+k*width,true)
    return a.normalized?Math.max(-1,v/scale):v
   }),n,type)
  }}
 }
 const materials=[],lookup=new Map(),images=new Map()
 let pixels=0
 async function texture(t){
  if(!t)return null
  check(!t.texCoord,'Only the first UV channel is supported')
  const i=integer(doc.textures[integer(t.index)].source)
  if(!images.has(i)){
   const image=doc.images[i],result=await bitmap(image.uri?embedded(image.uri):block(image.bufferView))
   pixels+=result.width*result.height
   check(pixels<=33554432,'Texture memory limit reached')
   images.set(i,result)
  }
  return images.get(i)
 }
 async function material(i){
  if(lookup.has(i))return lookup.get(i)
  const m=i===undefined?{}:doc.materials[integer(i)],p=m.pbrMetallicRoughness||{}
  const baseColor=vector(p.baseColorFactor??[1,1,1,1],4)
  const metallic=p.metallicFactor??1,roughness=p.roughnessFactor??1
  check(materials.length<128&&[...baseColor,metallic,roughness].every(n=>Number.isFinite(n)&&n>=0&&n<=1))
  lookup.set(i,materials.length)
  materials.push({name:name(m.name,'Material '+materials.length),baseColor,metallic,roughness,
   baseMap:await texture(p.baseColorTexture),ormMap:await texture(p.metallicRoughnessTexture),
   normalMap:await texture(m.normalTexture),occlusionMap:await texture(m.occlusionTexture)})
  return lookup.get(i)
 }
 const data=[],normals=[],groups=[],seen=new Set()
 async function visit(id,parent,depth){
  const node=doc.nodes[integer(id)]
  check(depth<64&&!seen.has(id)&&seen.size<4096)
  seen.add(id)
  const m=multiply(parent,transform(node))
  const [a,b,c]=[0,4,8].map(i=>m.slice(i,i+3))
  const cof=[cross(b,c),cross(c,a),cross(a,b)]
  const sign=cof[0].reduce((t,v,k)=>t+v*a[k],0)<0?-1:1
  const start=data.length/8
  if(node.mesh!=null)for(const p of doc.meshes[integer(node.mesh)].primitives){
   check((p.mode??4)===4,'Triangulate the model before import')
   const pos=accessor(p.attributes.POSITION,'VEC3')
   const uv=p.attributes.TEXCOORD_0!=null&&accessor(p.attributes.TEXCOORD_0,'VEC2')
   const normal=p.attributes.NORMAL!=null&&accessor(p.attributes.NORMAL,'VEC3')
   const indices=p.indices!=null&&accessor(p.indices,'SCALAR')
   const count=indices?indices.count:pos.count,tile=await material(p.material)
   check(count%3===0&&data.length/8+count<=300000,'Limit models to 100,000 triangles')
   for(let j=0;j<count;j++){
    const k=sign<0?[0,2,1][j%3]+j-j%3:j
    const i=indices?indices.read(k)[0]:k,[x,y,z]=pos.read(i)
    const v=vector([0,1,2].map(l=>x*a[l]+y*b[l]+z*c[l]+m[12+l]),3)
    data.push(...v,...(uv?uv.read(i):[0,0]),tile,0xffffff,1)
    if(normal){
     const n=normal.read(i)
     normals.push(...unit([0,1,2].map(l=>sign*(cof[0][l]*n[0]+cof[1][l]*n[1]+cof[2][l]*n[2]))))
    }else normals.push(0,0,0)
   }
  }
  if(data.length/8>start)groups.push({node:id,name:name(node.name,'Node '+id),start,count:data.length/8-start})
  for(const child of node.children||[])await visit(child,m,depth+1)
 }
 const roots=doc.scenes?.[integer(doc.scene??0)]?.nodes
 check(Array.isArray(roots),'Choose a default glTF scene')
 for(const root of roots)await visit(root,[1,0,0,0,0,0,1,0,0,-1,0,0,0,0,0,1],0)
 check(data.length,'No model triangles in scene')
 return {data:new Float32Array(data),normals:new Float32Array(normals),materials,groups}
}

function simpleMesh(bytes,ext){
 if(ext==='obj')return parseOBJ(decoder.decode(bytes),0,[])
 const out=[]
 function vertex(v){
  check(out.length<2400000,'Limit models to 100,000 triangles')
  out.push(...vector(v,3),0,0,0,0xffffff,1)
 }
 if(ext==='ply'){
  const rows=decoder.decode(bytes).split(/\r?\n/),end=rows.indexOf('end_header')
  check(rows[0]==='ply'&&rows[1]?.startsWith('format ascii ')&&end>0,'Use ASCII PLY')
  const header=rows.slice(0,end)
  const count=kind=>integer(Number(header.find(s=>s.startsWith('element '+kind+' '))?.split(' ')[2]),300000)
  const verts=count('vertex'),faces=count('face')
  const fields=header.filter(s=>s.startsWith('property ')).map(s=>s.split(' ').pop())
  const indices=['x','y','z'].map(s=>fields.indexOf(s))
  const read=i=>rows[end+1+i].trim().split(/\s+/).map(Number)
  const points=Array.from({length:verts},(_,i)=>{const v=read(i);return indices.map(k=>v[k])})
  for(let j=0;j<faces;j++){
   const [n,...f]=read(verts+j)
   check(n>=3&&n<=256&&n===f.length)
   for(let i=2;i<n;i++)for(const k of [0,i-1,i])vertex(points[f[k]])
  }
 }else if(ext==='stl'){
  const v=new DataView(bytes.buffer)
  if(bytes.length>=84&&84+50*v.getUint32(80,true)===bytes.length){
   for(let i=84;i<bytes.length;i+=50)
    for(const offset of [12,24,36])vertex([0,4,8].map(k=>v.getFloat32(i+offset+k,true)))
  }else for(const line of decoder.decode(bytes).split('\n')){
   if(line.trim().startsWith('vertex '))vertex(line.trim().split(/\s+/).slice(1).map(Number))
  }
 }else throw Error('Choose GLB, glTF, OBJ, STL or ASCII PLY')
 check(out.length>0&&out.length%24===0)
 return new Float32Array(out)
}
export async function importAsset(buffer,filename){
 check(buffer instanceof ArrayBuffer&&buffer.byteLength<=limit,'Choose a model up to 32 MiB')
 const bytes=new Uint8Array(buffer),ext=filename.split('.').pop().toLowerCase()
 if(ext==='glb'||ext==='gltf')return gltf(bytes)
 const data=simpleMesh(bytes,ext)
 for(let i=5;i<data.length;i+=8)data[i]=0
 return {data,normals:null,groups:[{node:0,name:filename,start:0,count:data.length/8}],
  materials:[{name:'Default',baseColor:[.65,.65,.65,1],metallic:0,roughness:.6}]}
}

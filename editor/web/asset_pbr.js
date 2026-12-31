// A fixed studio light and hemispherical ambient term for the model window.
export const fragment=`
#extension GL_OES_standard_derivatives : enable
precision highp float;
varying vec2 tex;
varying vec3 color,world,norm;
varying float light;
uniform vec3 forward;
uniform sampler2D image,orm,normalMap,ao;
uniform float mode,metal,rough;
uniform vec4 tint;
void main(){
 vec4 t=mode>0.5?texture2D(image,fract(tex)):vec4(color,1.);
 if(t.a*tint.a<.45)discard;
 if(mode<1.5){
  gl_FragColor=vec4(mode<-.5?vec3(.94,.84,.5):t.rgb*light,1.);
  return;
 }
 vec3 dx=dFdx(world),dy=dFdy(world);
 vec2 ux=dFdx(tex),uy=dFdy(tex);
 vec3 n=length(norm)<.00001?normalize(cross(dx,dy)):normalize(norm);
 vec3 v=-forward;
 if(dot(n,v)<0.)n=-n;
 vec3 tangent=dx*uy.y-dy*ux.y;
 float det=ux.x*uy.y-ux.y*uy.x;
 if(abs(det)>1e-10&&length(tangent)>.000001){
  vec3 ts=normalize(tangent)*sign(det);
  vec3 mapped=texture2D(normalMap,fract(tex)).xyz*2.-1.;
  n=normalize(mat3(ts,normalize(cross(n,ts))*sign(det),n)*mapped);
 }
 vec3 packedMap=texture2D(orm,fract(tex)).rgb;
 float m=metal*packedMap.b,r=max(.075,rough*packedMap.g);
 vec3 base=pow(t.rgb,vec3(2.2))*tint.rgb;
 vec3 l=normalize(vec3(-.5,-.6,1.)+v*.35),h=normalize(v+l);
 float nl=max(dot(n,l),0.),nv=max(dot(n,v),.001),nh=max(dot(n,h),0.);
 vec3 f0=mix(vec3(.04),base,m),f=f0+(1.-f0)*pow(1.-clamp(dot(v,h),0.,1.),5.);
 float a=r*r*r*r,k=(r+1.)*(r+1.)*.125,d=nh*nh*(a-1.)+1.;
 float g=1./((nv*(1.-k)+k)*(nl*(1.-k)+k));
 vec3 spec=a*g*f/max(4.*d*d,.000001);
 vec3 diffuse=(1.-m)*(1.-f)*base;
 float occlusion=texture2D(ao,fract(tex)).r;
 vec3 ambient=(.27+.12*n.z)*(diffuse+f0*(1.2-r*.6))*occlusion;
 vec3 rgb=ambient+nl*(diffuse+spec)*1.25;
 gl_FragColor=vec4(pow(rgb/(1.+rgb*.55),vec3(1./2.2)),t.a);
}`

export async function exportGLB(data,normals,materials){
 const doc={asset:{version:'2.0'},scene:0,scenes:[{nodes:[0]}],nodes:[{mesh:0}],
  meshes:[{primitives:[]}],accessors:[],bufferViews:[],materials:[]}
 const chunks=[]
 let length=0
 function append(bytes){
  const id=doc.bufferViews.push({buffer:0,byteOffset:length,byteLength:bytes.byteLength})-1
  chunks.push(bytes);length+=bytes.byteLength
  const padding=(4-length%4)%4
  if(padding){chunks.push(new Uint8Array(padding));length+=padding}
  return id
 }
 function accessor(values,n){
  const a={bufferView:append(new Float32Array(values)),componentType:5126,count:values.length/n,type:'VEC'+n}
  if(n===3){
   a.min=[Infinity,Infinity,Infinity];a.max=a.min.map(x=>-x)
   values.forEach((v,i)=>{a.min[i%3]=Math.min(a.min[i%3],v);a.max[i%3]=Math.max(a.max[i%3],v)})
  }
  return doc.accessors.push(a)-1
 }
 const cache=new Map()
 async function texture(image){
  if(!image)return undefined
  if(cache.has(image))return cache.get(image)
  const canvas=document.createElement('canvas')
  canvas.width=image.width;canvas.height=image.height
  canvas.getContext('2d').drawImage(image,0,0)
  const blob=await new Promise(resolve=>canvas.toBlob(resolve))
  const bufferView=append(new Uint8Array(await blob.arrayBuffer()))
  const source=(doc.images??=[]).push({bufferView,mimeType:'image/png'})-1
  const result={index:(doc.textures??=[]).push({source})-1}
  cache.set(image,result)
  return result
 }
 const groups=new Map()
 for(let i=0;i<data.length;i+=8){
  const id=data[i+5]
  if(!groups.has(id))groups.set(id,{pos:[],uv:[],normal:[]})
  const part=groups.get(id)
  part.pos.push(data[i],data[i+2],-data[i+1])
  part.uv.push(data[i+3],data[i+4])
  const j=i/8*3
  if(normals)part.normal.push(normals[j],normals[j+2],-normals[j+1])
 }
 for(const [id,part] of groups){
  const m=materials[id]
  const material=doc.materials.push({name:m.name,doubleSided:true,alphaMode:'MASK',
   pbrMetallicRoughness:{baseColorFactor:m.baseColor,metallicFactor:m.metallic,roughnessFactor:m.roughness,
    baseColorTexture:await texture(m.baseMap),metallicRoughnessTexture:await texture(m.ormMap)},
   normalTexture:await texture(m.normalMap),occlusionTexture:await texture(m.occlusionMap)})-1
  const attributes={POSITION:accessor(part.pos,3),TEXCOORD_0:accessor(part.uv,2)}
  if(part.normal.some(x=>x!==0))attributes.NORMAL=accessor(part.normal,3)
  doc.meshes[0].primitives.push({material,attributes})
 }
 doc.buffers=[{byteLength:length}]
 const text=new TextEncoder().encode(JSON.stringify(doc))
 const pad=new Uint8Array((4-text.length%4)%4).fill(32),size=text.length+pad.length
 const header=new Uint32Array([0x46546c67,2,28+size+length,size,0x4e4f534a])
 return new Blob([header,text,pad,new Uint32Array([length,0x004e4942]),...chunks],{type:'model/gltf-binary'})
}

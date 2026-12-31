// Project tracks animate the whole preview or a local material group, in metres.
export const channels=['x','y','z','rx','ry','rz','scale']
export const rest={x:0,y:0,z:0,rx:0,ry:0,rz:0,scale:1,ease:'linear'}
export function validate(track){
 const integer=(n,limit,min=0)=>Number.isInteger(n)&&n>=min&&n<=limit
 if(track?.version!==1||!integer(track.type,65535,1)||!integer(track.fps,60,1)||
    !integer(track.frames,3600,1)||typeof track.loop!=='boolean'||
    !Array.isArray(track.keys)||!integer(track.keys.length,2048,1))throw Error('Invalid animation settings.')
 const ids=new Set()
 for(const key of track.keys){
  if(!key||typeof key.group!=='string'||key.group!=='all'&&
     (!integer(+key.group,65535)||String(+key.group)!==key.group)||
     !integer(key.frame,track.frames)||!['smooth','linear','hold'].includes(key.ease))
   throw Error('Check the keyframe range, group and interpolation.')
  for(const name of channels){
   const n=key[name]
   if(!Number.isFinite(n)||(name==='scale'?n<.01||n>100:Math.abs(n)>(name.startsWith('r')?3600:1000)))
    throw Error('Out of range keyframe value for '+name)
  }
  const id=key.group+':'+key.frame
  if(ids.has(id))throw Error('A key already exists here.')
  ids.add(id)
 }
 return track
}

export function sample(keys,group,frame){
 let a,b
 for(const key of keys){
  if(key.group!==group)continue
  if(key.frame<=frame&&(!a||a.frame<key.frame))a=key
  if(key.frame>frame&&(!b||b.frame>key.frame))b=key
 }
 const result={...(a||b||rest),frame,group}
 if(a&&b&&a.ease!=='hold'){
  let t=(frame-a.frame)/(b.frame-a.frame)
  if(a.ease==='smooth')t=t*t*(3-2*t)
  for(const c of channels)result[c]=a[c]+(b[c]-a[c])*t
 }
 return result
}

function transform(pose,pivot){
 const {x,y,z,rx,ry,rz,scale}=pose
 const [u,v,w]=pivot,rad=Math.PI/180
 const [a,b,c]=[rx,ry,rz].map(v=>Math.cos(v*rad))
 const [s,t,r]=[rx,ry,rz].map(v=>Math.sin(v*rad))
 return (data,i)=>{
  const X=(data[i]-u)*scale,Y=(data[i+1]-v)*scale,Z=(data[i+2]-w)*scale
  const y1=Y*a-Z*s,z1=Y*s+Z*a,x2=X*b+z1*t
  data[i]=u+x+x2*c-y1*r
  data[i+1]=v+y+x2*r+y1*c
  data[i+2]=w+z+z1*b-X*t
 }
}

export function model(view,type){
 const data=view.mesh.get(type)?.data
 if(!data?.length)throw Error('Load a mission containing model '+type+' first.')
 const tiles=new Map(),indices=[],bounds=new Map()
 for(let i=0;i<data.length;i+=8){
  const tile=data[i+5]
  if(!tiles.has(tile))tiles.set(tile,String(tiles.size))
  const group=tiles.get(tile)
  indices.push(group)
  for(const id of ['all',group]){
   if(!bounds.has(id))bounds.set(id,[Infinity,-Infinity,Infinity,-Infinity,Infinity,-Infinity])
   const box=bounds.get(id)
   for(let k=0;k<3;k++){
    box[2*k]=Math.min(box[2*k],data[i+k]);box[2*k+1]=Math.max(box[2*k+1],data[i+k])
   }
  }
 }
 const pivot=id=>[0,2,4].map(i=>(bounds.get(id)[i]+bounds.get(id)[i+1])/2)
 const box=bounds.get('all'),center=pivot('all'),out=data.slice()
 const size=Math.max(.01,Math.hypot(...[0,2,4].map(i=>box[i+1]-box[i])))
 function at(track,frame){
  const groups=new Set(track.keys.map(k=>k.group))
  const root=transform(sample(track.keys,'all',frame),center),parts=new Map()
  groups.delete('all')
  for(const group of groups){
   if(!bounds.has(group))throw Error('Missing material group '+group)
   parts.set(group,transform(sample(track.keys,group,frame),pivot(group)))
  }
  out.set(data)
  for(let i=0;i<data.length;i+=8){
   parts.get(indices[i/8])?.(out,i)
   root(out,i)
  }
  return out
 }
 return {center,size,tiles,at}
}

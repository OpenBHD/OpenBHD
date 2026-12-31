// Intersect the same local triangles and heading transform used by the viewport.
const rad=Math.PI/180
export function geometry(data){
 const bounds=[Infinity,-Infinity,Infinity,-Infinity,Infinity,-Infinity]
 for(let i=0;i<data.length;i+=8){
  for(let k=0;k<3;k++){
   bounds[k*2]=Math.min(bounds[k*2],data[i+k])
   bounds[k*2+1]=Math.max(bounds[k*2+1],data[i+k])
  }
 }
 return {bounds,data}
}

function hit(shape,o,p,d,best){
 const c=Math.cos(o.heading*rad),s=Math.sin(o.heading*rad)
 const x=c*(p.x-o.x)-s*(p.y-o.y),y=s*(p.x-o.x)+c*(p.y-o.y),z=p.z-o.z
 const a=c*d.x-s*d.y,b=s*d.x+c*d.y,h=d.z
 const {bounds,data:v}=shape
 let enter=0,exit=best
 for(let k=0;k<3;k++){
  const origin=[x,y,z][k],dir=[a,b,h][k]
  const lo=bounds[k*2],hi=bounds[k*2+1]
  if(Math.abs(dir)<1e-9){
   if(origin<lo||origin>hi)return best
  }else{
   const t=(lo-origin)/dir,u=(hi-origin)/dir
   enter=Math.max(enter,Math.min(t,u))
   exit=Math.min(exit,Math.max(t,u))
   if(enter>exit)return best
  }
 }
 for(let i=0;i<v.length;i+=24){
  const ex=v[i+8]-v[i],ey=v[i+9]-v[i+1],ez=v[i+10]-v[i+2]
  const fx=v[i+16]-v[i],fy=v[i+17]-v[i+1],fz=v[i+18]-v[i+2]
  const px=b*fz-h*fy,py=h*fx-a*fz,pz=a*fy-b*fx
  const det=ex*px+ey*py+ez*pz
  if(Math.abs(det)<1e-8)continue
  const rx=x-v[i],ry=y-v[i+1],rz=z-v[i+2]
  const u=(rx*px+ry*py+rz*pz)/det
  if(u<0||u>1)continue
  const qx=ry*ez-rz*ey,qy=rz*ex-rx*ez,qz=rx*ey-ry*ex
  const w=(a*qx+b*qy+h*qz)/det
  if(w<0||u+w>1)continue
  const t=(fx*qx+fy*qy+fz*qz)/det
  if(t>.01&&t<best)best=t
 }
 return best
}

export function trace(view,p,d,distance,ignore){
 let result=distance
 for(const o of view.objects){
  if(o===ignore||o.partition>1||!view.visible(o))continue
  const shape=view.mesh.get(o.type)
  if(shape)result=hit(shape,o,p,d,result)
 }
 return result
}

export function focusCamera(view,o,wide){
 const target={x:o.x,y:o.y,z:o.z+1.5}
 let best,score=-Infinity
 for(const [dist,tilt] of [[wide?34:12,29],[15,52],[6,16],[3,5]]){
  for(const turn of [0,45,-45,90,-90,135,-135,180]){
   const yaw=o.heading+turn
   const dx=-Math.sin(yaw*rad),dy=-Math.cos(yaw*rad),dz=Math.tan(tilt*rad)
   const eye={x:o.x+dx*dist,y:o.y+dy*dist,z:target.z+dz*dist,yaw,pitch:-tilt}
   if(eye.z<view.height(eye.x,eye.y)+1)continue
   const clear=trace(view,eye,{x:-dx,y:-dy,z:-dz},dist,o)
   if(clear>=dist-2.2)return eye
   const quality=clear/dist-.002*Math.abs(turn)
   if(quality>score){score=quality;best=eye}
  }
 }
 return best||{...target,z:o.z+60,yaw:0,pitch:-90}
}

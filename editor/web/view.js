import {lighting} from './environment.js'
import {key} from './terrain.js'
import {geometry,trace,focusCamera} from './surface.js'
const rad=Math.PI/180, f=1.62
const vertex=`
attribute vec3 position;
attribute vec2 uv;
attribute vec3 material;
uniform vec3 eye, right, up, forward, origin;
uniform vec2 rotation, scale;
uniform float span, plane, water;
varying vec2 tex;
varying vec3 color, pos, weights;
varying float tile, depth, light;
void main(){
 vec2 d=position.xy;
 pos=origin+vec3(rotation.x*d+rotation.y*vec2(d.y,-d.x),position.z);
 if(plane>.5)pos.z=water;
 vec3 p=pos-eye;
 depth=dot(p,forward);
 vec2 screen=vec2(dot(p,right),dot(p,up))*scale;
 if(span>0.){
   gl_Position=vec4(screen/span,depth/1024.-1.,1.);
   depth=span*.25;
 }else gl_Position=vec4(screen,depth*1.0001-.16,depth);
 tex=uv;
 tile=material.x;
 color=mod(floor(material.y/vec3(65536.,256.,1.)),256.)/255.;
 weights=vec3(0.);
 light=material.z;
 if(tile== -2.){
  weights=mod(floor(material.z/vec3(1.,256.,65536.)),256.)/255.;
  light=1.;
 }
 if(plane>.5){tile=-3.;tex.x=water-position.z;}
 if(material.x< -3.5){
   gl_Position=vec4(position.xy,.999999,1.);
   pos=forward+right*position.x/scale.x+up*position.y/scale.y;
 }
}`
const fragment=`
precision highp float;
varying vec2 tex;
varying vec3 color, pos, weights;
varying float tile, depth, light;
uniform sampler2D atlas, soil0, soil1, soil2;
uniform vec3 periods;
uniform float rows, grid, selected, water;
uniform vec3 pick, eye, haze, zenith, sun, sunColor, tint;
uniform vec4 atmosphere, lamp;
float hash(vec2 p){
 vec3 a=fract(p.xyx*vec3(.1031,.103,.0973));
 a+=dot(a,a.yzx+33.33);
 return fract((a.x+a.y)*a.z);
}
float noise2d(vec2 p){
 vec2 i=floor(p),u=fract(p);
 u=u*u*(3.-2.*u);
 return mix(mix(hash(i),hash(i+vec2(1.,0.)),u.x),
            mix(hash(i+vec2(0.,1.)),hash(i+vec2(1.)),u.x),u.y);
}
vec3 sky(vec3 ray){
 float height=max(0.,ray.z);
 float angle=max(0.,dot(ray,sun));
 vec3 c=mix(haze,zenith,smoothstep(0.,.85,sqrt(height)));
 c+=sunColor*lamp.y*(pow(angle,18.)*.29+pow(angle,420.)*.6+smoothstep(.9997,.9999,angle));
 if(atmosphere.x>0.&&height>.01){
   vec2 uv=ray.xy/(height+.07)*vec2(2.,3.);
   float shape=noise2d(uv)*.52+noise2d(uv*2.13)*.28+noise2d(uv*5.12)*.14+noise2d(uv*12.24)*.06;
   float cover=smoothstep(.80-atmosphere.x*.67,1.-atmosphere.x*.67,shape);
   vec3 cloud=mix(haze*.72,sunColor,.18+shape*.58);
   c=mix(c,cloud,smoothstep(.01,.20,height)*cover);
 }
 return c;
}
vec3 lake(vec3 bed){
 float waterDepth=max(0.,tex.x);
 vec3 body=mix(tint*1.3,tint*.74,smoothstep(.2,5.,waterDepth));
 if(atmosphere.w<.5)return body;
 vec3 ray=normalize(pos-eye);
 vec2 p=pos.xy;
 float wind=atmosphere.z;
 // Stretch the ripples along the wind and fade out unresolved detail.
 vec2 q=vec2(.86*p.x-.51*p.y,.51*p.x+.86*p.y);
 vec2 wobble=vec2(noise2d(p*.23),noise2d(p*.4+13.));
 vec2 swell=q*vec2(.25,1.)+wobble;
 vec2 slope=vec2(noise2d(swell),noise2d(swell+vec2(2.1,7.65)))-.5;
 float detail=1.-smoothstep(16.,105.,depth);
 vec2 small=swell*vec2(3.25,6.4)+wobble*4.;
 slope+=detail*(vec2(noise2d(small),noise2d(small+vec2(4.1,3.4)))-.5);
 slope*=2.7*(1.-smoothstep(85.,270.,depth));
 vec3 normal=normalize(vec3(slope*(.013+.095*wind),1.));
 vec3 reflected=reflect(ray,normal);
 vec3 skyColor=mix(haze,zenith,smoothstep(0.,.8,reflected.z));
 float fresnel=.04+.8*pow(1.-clamp(dot(-ray,normal),0.,1.),4.);
 float glitter=pow(max(0.,dot(reflected,sun)),340.);
 vec3 shallow=mix(bed*.84,body,smoothstep(0.,1.8,waterDepth));
 vec3 c=mix(shallow,skyColor,fresnel)+glitter*sunColor*lamp.y;
 float foam=(1.-smoothstep(.01,.18,waterDepth))*(.18+wind*.32)*noise2d(p*6.);
 return mix(c,vec3(.94,.94,.85),foam);
}
void main(){
 if(tile< -3.5){
   gl_FragColor=vec4(sky(normalize(pos))*lamp.z,1.);
   return;
 }
 vec3 c=color;
 if(tile>-.5){
   float id=floor(tile+.5);
   vec4 sampleColor=texture2D(atlas,(vec2(mod(id,32.),floor(id/32.))+(fract(tex)*127.+.5)/128.)/vec2(32.,rows));
   if(sampleColor.a<.45) discard;
   c=sampleColor.rgb;
 }
 if(tile== -2.){
   vec2 map=pos.xy*vec2(1.,-1.);
   c=mix(c,texture2D(soil0,map/periods.x).rgb,weights.x);
   c=mix(c,texture2D(soil1,map/periods.y).rgb,weights.y);
   c=mix(c,texture2D(soil2,map/periods.z).rgb,weights.z);
 }
 c*=light;
 vec3 normal=tile< -1.5?normalize(vec3(tex,1.)):vec3(0.,0.,.65);
 if(tile< -2.5)c=lake(c);
 else {
   if(tile< -1.5)c*=1.+(hash(floor(pos.xy*6.))-.5)*.08;
   vec3 ambient=mix(vec3(1.),vec3(.53,.69,.94),lamp.w);
   c*=ambient*lamp.x+sunColor*lamp.y*max(0.,dot(normal,sun))*.74;
 }
 if(tile< -1.5&&grid>0.){
   vec2 l=abs(fract(pos.xy/grid+.5)-.5);
   if(min(l.x,l.y)<min(.04,.001*depth/grid))c=mix(c,vec3(.96,.85,.55),.5);
 }
 c=mix(c,haze,smoothstep(.04,1.,depth/atmosphere.y))*lamp.z;
 gl_FragColor=vec4(pick.r>=0.?pick:mix(c,vec3(1.,.76,.18),selected*.28),1.);
}`

export class View {
 constructor(canvas,overlay){
  this.canvas=canvas
  this.overlay=overlay
  this.ctx=overlay.getContext('2d')
  this.mesh=new Map()
  this.keys=new Set()
  const g=this.g=canvas.getContext('webgl',{preserveDrawingBuffer:true,antialias:false})
  if(!g) throw Error('WebGL unavailable. Enable browser hardware acceleration.')
  const program=g.createProgram()
  for(const [kind,src] of [[g.VERTEX_SHADER,vertex],[g.FRAGMENT_SHADER,fragment]]){
   const s=g.createShader(kind)
   g.shaderSource(s,src);g.compileShader(s)
   if(!g.getShaderParameter(s,g.COMPILE_STATUS))throw Error(g.getShaderInfoLog(s))
   g.attachShader(program,s)
  }
  g.linkProgram(program)
  if(!g.getProgramParameter(program,g.LINK_STATUS))throw Error(g.getProgramInfoLog(program))
  g.useProgram(program)
  this.u={}
  for(const k of 'periods eye right up forward origin rotation scale span rows grid water selected pick plane haze zenith sun sunColor tint atmosphere lamp'.split(' '))this.u[k]=g.getUniformLocation(program,k)
  this.attrs=['position','uv','material'].map(k=>g.getAttribLocation(program,k))
  this.attrs.forEach(i=>g.enableVertexAttribArray(i))
  // One reusable 16-bit index buffer covers a batch of complete triangles.
  const edges=new Uint16Array(65535*2)
  for(let i=0;i<65535;i+=3)edges.set([i,i+1,i+1,i+2,i+2,i],i*2)
  g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,g.createBuffer())
  g.bufferData(g.ELEMENT_ARRAY_BUFFER,edges,g.STATIC_DRAW)
  g.enable(g.DEPTH_TEST)
  g.disable(g.DITHER)
  this.texture=g.createTexture()
  g.bindTexture(g.TEXTURE_2D,this.texture)
  for(const param of [g.TEXTURE_MAG_FILTER,g.TEXTURE_MIN_FILTER])g.texParameteri(g.TEXTURE_2D,param,g.LINEAR)
  for(const param of [g.TEXTURE_WRAP_S,g.TEXTURE_WRAP_T])g.texParameteri(g.TEXTURE_2D,param,g.CLAMP_TO_EDGE)
  this.groundTextures=[0,1,2].map(k=>{
   g.uniform1i(g.getUniformLocation(program,'soil'+k),1+k)
   return g.createTexture()
  })
  this.setTiles([null,null,null])
  this.sky=this.buffer(new Float32Array([-1,-1,0,0,0,-4,0,1, 3,-1,0,0,0,-4,0,1, -1,3,0,0,0,-4,0,1]))
  this.spacing=10
  this.flags={units:true,vehicles:true,objects:true,foliage:true,starts:true,red:true,blue:true,green:true,compass:true,markers:false,grid:false,routes:false,areas:false}
  new ResizeObserver(()=>this.draw()).observe(canvas)
 }
 setTiles(tiles){
  const g=this.g
  g.uniform3fv(this.u.periods,tiles.map(t=>t?.repeat||1))
  tiles.forEach((t,k)=>{
   const tex=this.groundTextures[k]
   g.activeTexture(g.TEXTURE1+k)
   g.bindTexture(g.TEXTURE_2D,tex)
   const size=t?128:1
   g.texImage2D(g.TEXTURE_2D,0,g.RGB,size,size,0,g.RGB,g.UNSIGNED_BYTE,t?.rgb||new Uint8Array(3))
   g.generateMipmap(g.TEXTURE_2D)
   g.texParameteri(g.TEXTURE_2D,g.TEXTURE_MIN_FILTER,g.LINEAR_MIPMAP_LINEAR)
  })
  g.activeTexture(g.TEXTURE0)
  this.paintTiles=tiles
  this.refreshTiles?.()
 }
 buffer(data){
  const g=this.g, b=g.createBuffer()
  g.bindBuffer(g.ARRAY_BUFFER,b)
  g.bufferData(g.ARRAY_BUFFER,data,g.STATIC_DRAW)
  return {b,n:data.length/8}
 }
 load(data){
  let offset=0
  function take(kind,n){
   const a=new kind(data,offset,n)
   offset+=a.byteLength
   return a
  }
  const [magic,side,ox,oy,wx,wy]=take(Int32Array,6)
  if(magic!==0x31444842)throw Error('Invalid world data')
  const [water]=take(Float32Array,1),[images,meshes]=take(Int32Array,2)
  const sectors=take(Int32Array,side*side),heights=take(Uint16Array,1024**2),colors=take(Uint32Array,1024**2)
  function cell(k,wrap){return wrap?((k%side)+side)%side:Math.min(side-1,Math.max(0,k))}
  const index=(x,y)=>{
   const q=sectors[cell((y>>9)-oy,wy)*side+cell((x>>9)-ox,wx)]-1
   return q<0?-1:((y&511)+512*(q%2))*1024+(x&511)+512*(q>>1)
  }
  this.water=this.defaultWater=water
  this.patchData=null
  this.edits=new Map()
  this.soil=(x,y)=>{
   const value=this.edits.get(key(x,y))?.[0]
   return value>=0?value/256:(heights[index(x,-y)]||0)/256
  }
  const sample=(x,y)=>this.soil(x,-y)
  this.height=(x,y)=>{
   const i=Math.floor(x),j=Math.floor(-y),u=x-i,v=-y-j
   return Math.max(this.water,(1-v)*((1-u)*sample(i,j)+u*sample(i+1,j))+v*((1-u)*sample(i,j+1)+u*sample(i+1,j+1)))
  }
  this.color=(x,y)=>{
   const value=this.edits.get(key(x,y))?.[1]
   return value>=0?value:colors[index(x,-y)]||0x95836c
  }
  const g=this.g,rows=Math.max(1,Math.ceil(images/32))
  g.uniform1f(this.u.rows,rows)
  g.uniform1f(this.u.water,water)
  g.texImage2D(g.TEXTURE_2D,0,g.RGBA,4096,rows*128,0,g.RGBA,g.UNSIGNED_BYTE,null)
  this.tiles=[]
  for(let i=0;i<images;i++)g.texSubImage2D(g.TEXTURE_2D,0,i%32*128,(i>>5)*128,128,128,g.RGBA,g.UNSIGNED_BYTE,(this.tiles[i]=take(Uint8Array,65536)))
  this.mesh.forEach(m=>g.deleteBuffer(m.b))
  this.mesh.clear()
  for(let i=0;i<meshes;i++){
   const [type,count]=take(Int32Array,2)
   const data=take(Float32Array,count*8)
   this.mesh.set(type,{data,...this.buffer(data),...geometry(data)})
  }
  this.center=null
 }
 terrain(x,y){
  if(this.center&&Math.hypot(x-this.center.x,y-this.center.y)<64)return
  this.center={x,y}
  if(this.land)this.g.deleteBuffer(this.land.b)
  const data=new Float32Array(6*8*(192**2+3*96**2))
  let i=0
  // Dense grid near the camera. Keep outer rings cheap on software WebGL.
  const cx=Math.round(x/32)*32,cy=Math.round(y/32)*32
  this.hasWater=false
  for(const [r,step,inner] of [[96,1,0],[192,4,96],[384,8,192],[768,16,384]]){
   for(let a=cx-r;a<cx+r;a+=step)for(let b=cy-r;b<cy+r;b+=step){
    if(Math.max(Math.abs(a+.5*step-cx),Math.abs(b+.5*step-cy))<inner)continue
    for(const bit of [0,1,3,3,2,0]){
     const X=a+(bit&1)*step,Y=b+(bit>>1)*step
     let Z=this.soil(X,Y)
     const edge=step===1?4:step*2
     if(r<768&&Math.abs(X-cx)===r){const t=Y-Math.floor(Y/edge)*edge;Z=(1-t/edge)*this.soil(X,Y-t)+t/edge*this.soil(X,Y-t+edge)}
     if(r<768&&Math.abs(Y-cy)===r){const t=X-Math.floor(X/edge)*edge;Z=(1-t/edge)*this.soil(X-t,Y)+t/edge*this.soil(X-t+edge,Y)}
     data[i++]=X;data[i++]=Y;data[i++]=Z
     data[i++]=(this.soil(X-1,Y)-this.soil(X+1,Y))*.5
     data[i++]=(this.soil(X,Y-1)-this.soil(X,Y+1))*.5
     if(Z<this.water)this.hasWater=true
     data[i++]=-2;data[i++]=this.color(X,Y);data[i++]=this.edits.get(key(X,Y))?.[2]||0
    }
   }
  }
  this.land=this.buffer(data.subarray(0,i))
 }
 focus(o,wide=false){
  this.camera=focusCamera(this,o,wide)
  this.draw()
 }
 basis(){
  const {yaw,pitch}=this.camera,a=yaw*rad,b=pitch*rad
  const s=Math.sin(a),c=Math.cos(a),t=Math.sin(b),l=Math.cos(b)
  this.axes=[[c,-s,0],[-s*t,-c*t,l],[s*l,c*l,t]]
 }
 visible(o){
  const f=this.flags
  if(o.partition===3||o.partition===0){
   if([false,!f.blue,!f.red,!f.green][o.team])return false
   return o.partition===3?f.units:f.vehicles
  }
  if(o.partition===1)return /^(db|gb|dp|gp|gt|dt|palm|tree|bush|grass)\d/i.test(o.name)?f.foliage:f.objects
  if(o.type===6001)return f.starts
  if(o.type===6005)return f.routes
  return f.markers
 }
 draw(picking=false){
  if(!this.camera||!this.height)return
  const g=this.g,u=this.u,w=this.canvas.clientWidth,h=this.canvas.clientHeight
  if(!w||!h)return
  if(this.canvas.width!==w||this.canvas.height!==h){
   for(const el of [this.canvas,this.overlay]){el.width=w;el.height=h}
   g.viewport(0,0,w,h)
  }
  this.basis()
  const {x,y,z}=this.camera
  this.terrain(x,y)
  if(picking||this.flags.wire)g.clearColor(0,0,0,1)
  else lighting(this)
  g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT)
  g.uniform3f(u.eye,x,y,z)
  g.uniform2f(u.scale,f*h/w,f)
  g.uniform1f(u.water,this.water)
  g.uniform1f(u.span,this.camera.span||0)
  g.uniform1f(u.grid,this.flags.grid?this.spacing:0)
  for(const [i,k] of ['right','up','forward'].entries())g.uniform3fv(u[k],this.axes[i])
  const render=(mesh,o,i)=>{
   const a=o.heading*rad,id=i+1
   g.uniform3f(u.origin,o.x,o.y,o.z)
   g.uniform2f(u.rotation,Math.cos(a),Math.sin(a))
   g.uniform1f(u.selected,+(i===this.selected))
   g.uniform3f(u.pick,picking?(id&255)/255:-1,((id>>8)&255)/255,(id>>16)/255)
   g.bindBuffer(g.ARRAY_BUFFER,mesh.b)
   this.attrs.forEach((n,k)=>g.vertexAttribPointer(n,[3,2,3][k],g.FLOAT,false,32,[0,12,20][k]))
   if(this.flags.wire&&!picking){
    g.uniform3f(u.pick,.4,.97,.57)
    for(let start=0;start<mesh.n;start+=65535){
     if(start)this.attrs.forEach((n,k)=>g.vertexAttribPointer(n,[3,2,3][k],g.FLOAT,false,32,start*32+[0,12,20][k]))
     g.drawElements(g.LINES,Math.min(mesh.n-start,65535)*2,g.UNSIGNED_SHORT,0)
    }
   }else g.drawArrays(g.TRIANGLES,0,mesh.n)
  }
  const world={x:0,y:0,z:0,heading:0}
  render(this.land,world,-1)
  // The plane and the terrain intersect at the shoreline in the depth buffer.
  if(this.hasWater){
   g.uniform1f(u.plane,1)
   render(this.land,world,-1)
   g.uniform1f(u.plane,0)
  }
  if(!picking&&!this.flags.wire&&!this.camera.span)render(this.sky,world,-1)
  this.objects.forEach((o,i)=>{
   const mesh=this.mesh.get(o.type)
   if(!this.visible(o)||!mesh||Math.abs(o.x-x)>520||Math.abs(o.y-y)>520)return
   const p=this.project(o)
   if(p.d< -60||Math.abs(p.x-w/2)>w*.55+60*h/Math.max(p.d,.1))return
   render(mesh,o,i)
  })
  if(!picking){this.paint(w,h);this.onDraw?.()}
 }
 project(o){
  const {x,y,z}=this.camera,h=this.canvas.height
  const [a,b,d]=this.axes.map(([i,j,k])=>i*(o.x-x)+j*(o.y-y)+k*(o.z-z))
  const scale=h*.5*f/(this.camera.span||d)
  return {x:this.canvas.width*.5+a*scale,y:h*.5-b*scale,d}
 }
 support(x,y,ignore){
  const ground=this.height(x,y)
  if(!this.flags.decks||this.camera.z<=ground)return ground
  return this.camera.z-trace(this,{x,y,z:this.camera.z},{x:0,y:0,z:-1},this.camera.z-ground,ignore)
 }
 ground(x,y){
  const c=this.camera,h=this.canvas.height
  if(c.span){
   const X=c.x+(2*x-this.canvas.width)*c.span/(f*h)
   const Y=c.y+(h-2*y)*c.span/(f*h)
   return {x:X,y:Y,z:this.height(X,Y)}
  }
  const [a,b,d]=this.axes[2].map((v,i)=>v+this.axes[0][i]*(2*x-this.canvas.width)/h/f+this.axes[1][i]*(1-2*y/h)/f)
  for(let t=.1;t<700;){
   const X=c.x+t*a,Y=c.y+t*b,Z=this.height(X,Y),e=c.z+d*t-Z
   if(e<.01)return {x:X,y:Y,z:Z}
   t+=Math.max(.05,Math.min(4,e*.45))
  }
 }
 pick(x,y){
  const marker=this.markers.find(m=>Math.hypot(m.x-x,m.y-y)<9)
  if(marker)return marker.i
  this.draw(true)
  const g=this.g,c=new Uint8Array(4)
  g.readPixels(Math.floor(x),this.canvas.height-1-Math.floor(y),1,1,g.RGBA,g.UNSIGNED_BYTE,c)
  this.draw()
  return c[0]+256*c[1]+65536*c[2]-1
 }
 paint(w,h){
  const c=this.ctx
  c.clearRect(0,0,w,h)
  c.font='bold 12px monospace'
  const line=(p,q,color)=>{
   if(p.d<=0||q.d<=0)return
   c.beginPath();c.moveTo(p.x,p.y);c.lineTo(q.x,q.y);c.strokeStyle=color;c.stroke()
  }
  this.markers=[]
  const routes={},labels=[]
  let slot=0
  if(this.flags.areas)for(const row of this.areas){
   const points=[1,2,2,1].map((k,i)=>{
    const x=row[k]/65536,y=row[i<2?3:4]/65536
    return this.project({x,y,z:this.height(x,y)+.2})
   })
   points.forEach((p,i)=>line(p,points[(i+1)%4],'#ffd579'))
  }
  this.objects.forEach((o,i)=>{
   if(o.type===6001)slot++
   if(this.flags.routes&&o.type===6005)(routes[o.route]??=[]).push(o)
   if(!this.visible(o)||i!==this.selected&&(o.partition!==2||this.mesh.has(o.type)))return
   const p=this.project(o)
   if(p.d<.1||p.x<0||p.y<0||p.x>w||p.y>h||p.d>400&&i!==this.selected)return
   this.markers.push({...p,i})
   const start=o.type===6001,point=o.type===6005,target=o.type===6088
   const tag=start?'P'+slot:point?'R'+o.route+' · '+o.waypoint:target?'T'+o.waypoint:''
   c.save();c.translate(p.x,p.y)
   c.fillStyle=start?'#92ee95':target?'#95e5ff':'#ffd578'
   c.strokeStyle='#211e17'
   c.beginPath()
   if(start){
    const a=o.heading*rad
    const q=this.project({...o,x:o.x+Math.sin(a),y:o.y+Math.cos(a)})
    c.save();c.rotate(Math.atan2(q.y-p.y,q.x-p.x))
    c.moveTo(11,0);c.lineTo(-7,6);c.lineTo(-4,0);c.lineTo(-7,-6);c.restore()
   }else if(point)c.arc(0,0,5,0,2*Math.PI)
   else{
    c.moveTo(0,-6);c.lineTo(6,0);c.lineTo(0,6);c.lineTo(-6,0)
   }
   c.closePath();c.fill();c.stroke()
   if(tag&&(start||i===this.selected||p.d<65&&(!this.camera.span||this.camera.span<160))){
    if(point&&i!==this.selected&&labels.some(q=>Math.abs(q.x-p.x)<50&&Math.abs(q.y-p.y)<16)){c.restore();return}
    labels.push(p)
    c.lineWidth=3;c.strokeText(tag,9,-6);c.fillText(tag,9,-6)
   }
   c.restore()
  })
  c.setLineDash([5,4])
  for(const list of Object.values(routes)){
   list.sort((a,b)=>a.waypoint-b.waypoint)
   list.forEach((o,i)=>{if(i)line(this.project(list[i-1]),this.project(o),'#ffd578')})
  }
  c.setLineDash([])
  const o=this.objects[this.selected]
  if(o&&this.visible(o)){
   const p=this.project(o)
   if(p.d>0){
    c.lineWidth=2
    for(const [key,color] of [['x','#fa7761'],['y','#95df83'],['z','#8ad8ff']]){
     const q=this.project({...o,[key]:o[key]+(this.camera.span||p.d)*65/h})
     line(p,q,color)
     c.fillStyle=color;c.fillRect(q.x-3,q.y-3,6,6)
    }
    c.lineWidth=1
    const title=o.name+'  #'+o.id
    c.fillStyle='#11150eef';c.fillRect(p.x+12,p.y+12,c.measureText(title).width+16,23)
    c.fillStyle='#ffdc87';c.fillText(title,p.x+20,p.y+28)
   }
  }
  if(this.brush){
   const b=this.brush
   let prev
   for(let i=0;i<=48;i++){
    const u=Math.sin(i*Math.PI/24),v=Math.cos(i*Math.PI/24)
    const radius=b.square?b.radius/Math.max(Math.abs(u),Math.abs(v)):b.radius
    const x=b.x+radius*u,y=b.y+radius*v
    const q=this.project({x,y,z:this.height(x,y)})
    if(prev)line(prev,q,'#ffff42')
    prev=q
   }
  }
  if(!this.flags.compass)return
  c.save();c.translate(w-47,48)
  c.fillStyle='#10150eb0';c.strokeStyle='#e5e1bc';c.beginPath();c.arc(0,0,30,0,2*Math.PI);c.fill();c.stroke()
  c.rotate(-this.camera.yaw*rad);c.fillStyle='#ffcc65';c.fillText('N',-4,-17)
  c.beginPath();c.moveTo(0,-14);c.lineTo(-6,11);c.lineTo(0,6);c.lineTo(6,11);c.fill();c.restore()
 }
 capture(){
  this.draw()
  const image=document.createElement('canvas')
  image.width=this.canvas.width;image.height=this.canvas.height
  for(const layer of [this.canvas,this.overlay])image.getContext('2d').drawImage(layer,0,0)
  return image.toDataURL().split(',')[1]
 }
}

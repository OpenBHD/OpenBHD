import {showDialog} from './titlebar.js'
import {preference, saveGuide} from './preferences.js'

const chapters = [
 ['Navigate a mission',[
  ['#plan','Find your position','Choose Top View. Drag with the middle button to pan. Scroll over the map to zoom at the pointer.'],
  ['#focus','Return to the ground','Choose 3D View. Hold the right button and move the mouse to look around. W and S move forward and back.'],
  ['#scene','Find an object','Open Objects and search for a vehicle. Double-click its row to move the camera to it.'],
  ['Window','Compare two views','Choose Window then Mission map. Click the map to move the camera. Drag the divider to resize the panels.']
 ]],
 ['Place a patrol',[
  ['#library','Choose an actor','Open Library. Filter by Units and click a soldier. Click the ground to place it. Esc cancels placement.'],
  ['Tools','Lay out a route','Open Tools then Markers. Choose Waypoint and an unused route. Click successive points on the ground and press Esc.'],
  ['#scene','Assign the route','Select the soldier under Objects. Open Info and enter your route number under Assignment. Set the starting waypoint to 0.'],
  ['#check','Check the mission','Choose Validate to look for unsupported rules. Confirm the actor has movement orders in your mission. Watch its SSN in Test mission opening.']
 ]],
 ['Shape land and water',[
  ['Tools','Open the brush','Choose Terrain and water. Set a small radius and drag with Raise. Each stroke is one undo step.'],
  ['#plan','Work from above','Choose Top View. Shift-click a patch to sample its height. Use Flatten to level nearby ground.'],
  ['Tools','Adjust the shoreline','Set the water level in metres in the brush panel. Use terrain default restores the original plane. Check starts and building foundations.'],
  ['Tools','Check visibility','Use Graphics and weather to preview low sun or fog. For playtests use General information in Mission to set the environment.']
 ]],
 ['Inspect and texture a model',[
  ['#library','Inspect geometry','Double-click a vehicle in Library. Drag to orbit and use the wheel to zoom. Turn on wireframe to check edges.'],
  ['Assets','Inspect a texture','Open Texture viewer and choose a material. Turn on UV overlay to see which faces share the tile. Shift-click to sample a color.'],
  ['Assets','Keep a copy','Export the mesh as OBJ and each painted tile as PNG. Use Project assets to keep files in the mission project. Preview edits alone are temporary.']
 ]],
 ['Animate an object',[
  ['#scene','Choose a mesh','Select an existing vehicle under Objects. Open Animation editor under Assets.'],
  ['Assets','Block out a motion','Start with a key at frame 0. Go to a later frame, change the rotation and add a key. Play the result and compare smooth and linear interpolation.'],
  ['#save','Keep your track','Save the track from the animation editor, then save the project. Tracks are editor previews and do not replace game animation files.']
 ]],
 ['Record dialogue and camera shots',[
  ['Assets','Prepare a recording','Choose Sound editor. Import a 16-bit PCM WAV, select a range, listen and trim. Add it to the project under a new name.'],
  ['Mission','Capture a shot','Frame the view, then open Cinematics and voices. Capture the intro camera, set a duration and assign the recording. Preview the shot.'],
  ['Mission','Time a cue','For dialogue during play, use event -1 to start the delay on mission time. Other event numbers start the delay when the event fires.'],
  ['#play','Review in the client','Save a new project copy. Launch Playtest and verify your camera, voice timing and subtitles. Space skips the intro in solo play.']
 ]],
 ['Check a co-op mission',[
  ['Mission','Set the team size','Use General information to set two to four starts. Check every start on the map and move any inside walls.'],
  ['Tools','Inspect the opening','Choose Test mission opening. Try each start and inspect objective changes and health. A neutral run does not complete the mission for you.'],
  ['Tools','Compare performance','Run Benchmark and set a baseline. Repeat with the same settings after editing. Check the slow frames and export the report.'],
  ['#lan','Play together','Save a project copy and share the folder with the other players. Use Co-op to host or join with matching builds.']
 ]]
]
function node(tag,text=''){
 const n=document.createElement(tag);n.textContent=text;return n
}
function action(label,fn){
 const b=node('button',label);b.onclick=fn;return b
}
export function learn({view,notice},welcome=true){
 document.querySelector('#coach')?.remove()
 document.querySelector('.guided')?.classList.remove('guided')
 const d=node('dialog');d.className='learn'
 d.append(node('h2',welcome?'Welcome to the mission editor':'Tutorials'))
 const body=node('div'),left=node('div'),right=node('div')
 body.append(left,right);d.append(body)
 left.append(node('b','DFBHD'),node('span','Mission Editor'))
 const map=node('canvas')
 map.width=map.height=132
 const ctx=map.getContext('2d'),c=view.camera
 for(let y=0;y<132;y++)for(let x=0;x<132;x++){
  const east=Math.round(c.x)+4*(x-66),north=Math.round(c.y)+4*(66-y)
  const value=view.soil(east,north)<view.water?0x305060:view.color(east,north)
  ctx.fillStyle='#'+(value&0xffffff).toString(16).padStart(6,'0');ctx.fillRect(x,y,1,1)
 }
 ctx.fillStyle='#14211177'
 for(let i=0;i<132;i+=22){ctx.fillRect(i,0,1,132);ctx.fillRect(0,i,132,1)}
 ctx.fillStyle='#fff4c0';ctx.fillRect(59,66,15,1);ctx.fillRect(66,59,1,15)
 left.append(map)
 const list=node('select')
 list.size=chapters.length
 function populate(){
  list.replaceChildren(...chapters.map(([title],i)=>new Option((preference('guide').done.includes(i)?'Done   ':'')+title,i)))
 }
 populate()
 list.selectedIndex=preference('guide').chapter
 const note=node('p')
 const resume=action('Start lesson',()=>{
  const i=list.selectedIndex
  d.close()
  teach(i,i===preference('guide').chapter?preference('guide').step:0)
 })
 function summary(){
  const i=list.selectedIndex,progress=preference('guide')
  note.textContent=chapters[i][1].map(row=>row[1]).join('  •  ')
  resume.textContent=i===progress.chapter&&progress.step?'Resume lesson':'Start lesson'
 }
 list.onchange=summary;list.ondblclick=resume.onclick;summary()
 right.append(node('strong',welcome?'Choose a first task':'Choose a lesson'),list,note)
 const bottom=node('div'),label=node('label'),check=node('input')
 check.type='checkbox';check.checked=preference('guide').again
 label.append(check,' Show on startup')
 bottom.append(label,resume)
 d.append(bottom)
 d.onclose=()=>{d.remove();saveGuide({...preference('guide'),seen:true,again:check.checked})}
 document.body.append(d);showDialog(d)
 function teach(chapter,step){
  const [title,steps]=chapters[chapter]
  const box=node('section');box.id='coach'
  const h=node('h3'),task=node('b'),info=node('p'),buttons=node('div')
  box.append(h,task,info,buttons)
  document.body.append(box)
  let target
  function exit(){target?.classList.remove('guided');box.remove()}
  function show(){
   target?.classList.remove('guided')
   const [selector,heading,text]=steps[step]
   target=selector.startsWith('#')?document.querySelector(selector):
    [...document.querySelectorAll('#menu>button')].find(b=>b.textContent===selector)
   target?.classList.add('guided')
   h.textContent=title+'    ('+(step+1)+' of '+steps.length+')'
   task.textContent=heading;info.textContent=text
   const back=action('Back',()=>{step--;show()})
   back.disabled=!step
   buttons.replaceChildren(action('Pause',exit),back,action(step+1===steps.length?'Finish':'Next',()=>{
    if(++step<steps.length)return show()
    exit()
    const done=[...new Set([...preference('guide').done,chapter])]
    saveGuide({...preference('guide'),chapter:(chapter+1)%chapters.length,step:0,done})
    notice('Lesson complete. Open Help for the next lesson.')
   }))
   saveGuide({...preference('guide'),chapter,step})
  }
  show()
 }
}

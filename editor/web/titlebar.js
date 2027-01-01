// Keep the window control separate from form submission and title-bar dragging.
function captionButton(label, action){
 const button=document.createElement('button')
 button.type='button'
 button.className='caption-button'
 button.title=label
 button.setAttribute('aria-label',label)
 button.onclick=action
 return button
}

export function closeButton(close, label='Close'){
 const button=captionButton(label,close)
 button.classList.add('window-close')
 button.name='close'
 button.dataset.close=''
 return button
}

export function sizeButton(title, label, change){
 let active=false
 const button=captionButton(label,()=>{
  active=!active
  button.title=active?'Restore':label
  button.setAttribute('aria-label',button.title)
  button.dataset.size=active?'restore':label.toLowerCase()
  change(active)
 })
 button.dataset.size=label.toLowerCase()
 title.append(button)
 title.addEventListener('dblclick',event=>{
  if(event.target===title)button.click()
 })
 return button
}

function maximize(dialog,title){
 let scroll=0
 sizeButton(title,'Maximize',full=>{
  if(full)scroll=dialog.scrollTop
  dialog.classList.toggle('maximized',full)
  // Dragging sets inline bounds. Keep those for Restore, even after a resize.
  if(!full&&dialog.style.left){
   const box=dialog.getBoundingClientRect()
   dialog.style.left=Math.max(0,Math.min(innerWidth-box.width,box.left))+'px'
   dialog.style.top=Math.max(0,Math.min(innerHeight-box.height,box.top))+'px'
  }
  dialog.scrollTop=full?0:scroll
 })
}

export function showDialog(dialog){
 const title=dialog.querySelector('h2')
 const close=closeButton(()=>{
  // Use the same cancel handlers as Escape, including busy and discard checks.
  if(dialog.requestClose)dialog.requestClose()
  else if(dialog.dispatchEvent(new Event('cancel',{cancelable:true})))dialog.close()
 })
 // Let the browser focus the original control before adding the title button.
 dialog.showModal()
 if(dialog.matches('.rec-script,.rec-events,.animation,.assets,.textureLab,.debugger,.sound,.cinematics,.benchmark'))
  maximize(dialog,title)
 title.append(close)
}

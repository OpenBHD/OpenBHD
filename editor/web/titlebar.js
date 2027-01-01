// Keep the window control separate from form submission and title-bar dragging.
export function closeButton(close, label='Close'){
 const button=document.createElement('button')
 button.type='button'
 button.name='close'
 button.dataset.close=''
 button.className='window-close'
 button.title=label
 button.setAttribute('aria-label',label)
 button.onclick=close
 return button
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
 title.append(close)
}

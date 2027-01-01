import {showDialog} from './titlebar.js'
import {keysFor} from './preferences.js'

// The menu is the command list. Resolve shortcuts and availability on every open.
export function findCommand(make, $, commands){
 const dialog=make('dialog'),query=make('input'),results=make('select')
 const footer=make('div'),status=make('span'),run=make('button','Run')
 dialog.className='find-command'
 dialog.setAttribute('aria-label','Find command')
 query.type='search'
 query.placeholder='Search menus and shortcuts'
 query.setAttribute('aria-label','Command name')
 results.size=11
 results.setAttribute('aria-label','Matching commands')
 status.setAttribute('role','status')
 footer.className='buttons'
 footer.append(status,run)
 dialog.append(make('h2','Find command'),query,results,footer)
 const entries=commands.map(({group,label,action})=>{
  const id=typeof action==='string'?action:null
  const key=id&&keysFor(id)
  const text=label+(key?' ('+key+')':'')
  return {text,group,invoke:id?()=>$(id).click():action,disabled:id&&$(id).disabled}
 })
 function update(){
  run.disabled=results.selectedIndex<0||results.selectedOptions[0].disabled
  const n=results.length
  status.textContent=n===0?'No matches':n===1?'1 command':n+' commands'
 }
 function filter(){
  const words=query.value.toLowerCase().trim().split(/\s+/)
  results.replaceChildren()
  let section
  entries.forEach(({text,group,disabled},i)=>{
   const target=(group+' '+text).toLowerCase()
   if(!words.every(word=>target.includes(word)))return
   if(section?.label!==group){
    section=make('optgroup')
    section.label=group
    results.append(section)
   }
   const option=new Option(text,String(i))
   option.disabled=!!disabled
   section.append(option)
  })
  results.selectedIndex=Array.from(results.options).findIndex(o=>!o.disabled)
  results.scrollTop=0
  update()
 }
 function execute(){
  if(run.disabled||!dialog.open)return
  const entry=entries[results.value]
  if(!entry||entry.disabled)return
  dialog.close()
  entry.invoke()
 }
 results.onchange=update
 results.ondblclick=e=>{if(e.target.tagName==='OPTION'&&!e.target.disabled)execute()}
 query.oninput=filter
 dialog.onkeydown=e=>{
  if(e.isComposing||e.target.matches('button'))return
  if(e.key==='Enter'){
   e.preventDefault()
   if(!e.repeat)execute()
  }else if(e.target===query&&['ArrowDown','ArrowUp'].includes(e.key)){
   e.preventDefault()
   const step=e.key==='ArrowDown'?1:-1
   for(let i=results.selectedIndex+step;i>=0&&i<results.length;i+=step){
    if(results[i].disabled)continue
    results.selectedIndex=i
    results[i].scrollIntoView({block:'nearest'})
    update()
    break
   }
  }
 }
 run.onclick=execute
 dialog.onclose=()=>dialog.remove()
 filter()
 document.body.append(dialog)
 showDialog(dialog)
}

export function objectSearch($){
 const search=$('search'),list=$('list')
 search.setAttribute('aria-label','Find by model, type or SSN')
 search.onkeydown=e=>{
  if(e.isComposing)return
  const first=list.querySelector('.row')
  if(e.key==='ArrowDown')first?.focus()
  else if(e.key==='Enter'){
   first?.focus()
   first?.click()
  }
  else return
  e.preventDefault()
 }
 list.onkeydown=e=>{
  const row=e.target.closest('.row')
  if(!row||e.ctrlKey||e.altKey||e.metaKey)return
  if(e.key==='ArrowUp')(row.previousElementSibling||search).focus()
  else if(e.key==='ArrowDown')row.nextElementSibling?.focus()
  else if(e.key==='Escape')search.focus()
  else return
  e.preventDefault()
  e.stopPropagation()
 }
 return ()=>{
  document.querySelector('main').classList.remove('full')
  if(!$('inventory').hidden&&!$('library').classList.contains('active')){
   $('filter').value=''
   $('filter').onchange()
  }
  else $('scene').click()
  search.ownerDocument.defaultView.focus()
  search.focus()
  search.select()
 }
}

import {cleanLook,paint,appearance} from './appearance.js'
import {showDialog} from './titlebar.js'
// Settings belong to the editor, not a mission. Each new process uses a fresh
// browser origin, so persist through the authenticated local editor session.
const commands = {
  new: ['New mission', ''], open: ['Open project', 'Ctrl+KeyO'], save: ['Save project', 'Ctrl+KeyS'],
  undo: ['Undo', 'Ctrl+KeyZ'], redo: ['Redo', 'Ctrl+KeyY'], duplicate: ['Duplicate', 'Ctrl+KeyD'],
  copy: ['Copy', 'Ctrl+KeyC'], paste: ['Paste', 'Ctrl+KeyV'], pasteCenter: ['Paste at view center', 'Ctrl+Shift+KeyV'],
  findCommand: ['Find command', 'Ctrl+KeyK'], findObject: ['Find object', 'Ctrl+KeyF'],
  remove: ['Delete selection', 'Delete'], drop: ['Place on ground', ''],
  focus: ['Focus selection', 'KeyF'], plan: ['Top view', ''], wire: ['Wireframe', ''],
  grid: ['Show grid', ''], snapping: ['Snap to grid', ''], select: ['Select', ''],
  move: ['Move', ''], rotate: ['Rotate', ''], height: ['Adjust height', ''],
  library: ['Object library', ''], events: ['Events', ''], script: ['Script', ''],
  check: ['Validate mission', ''], play: ['Playtest', 'F5'], lan: ['Co-op', '']
}
const directions = {KeyW:'Forward', KeyS:'Back', KeyA:'Left', KeyD:'Right', KeyQ:'Descend', KeyE:'Climb'}
const defaults = Object.fromEntries(Object.entries(commands).map(([k, v]) => [k, v[1]]))
for (const code of Object.keys(directions)) defaults[code] = code
const initial = {...cleanLook({}),guide:{seen:false,again:false,chapter:0,step:0,done:[]},font:12, speed:1, look:1, bindings:defaults, environment:{}, workspace:{}, flags:{}, spacing:10, snap:1}
export const steps = [1,2,5,10,20,50,100,200,500]
export const snaps = [.25,.5,1,2,5,10,20,50,100]
const fonts = [11,12,13,14,16]
const rates = [.25,.5,.75,1,1.25,1.5,2,3,4]
let settings = initial
let persist
let writes = Promise.resolve()
const keyPattern = /^(Key[A-Z]|Digit[0-9]|F[1-9]|F10|Delete|Arrow(Up|Down|Left|Right)|Home|End|PageUp|PageDown|Backspace|Minus|Equal|Comma|Period)$/
function human(code) {
  return code ? code.replace(/Key(?=[A-Z]$)|Digit|Arrow/g,'').replace(/Minus$/, '−').replace(/Equal$/, '=') : 'Unassigned'
}

function conflict(keys) {
  const used = new Map()
  for (const id of Object.keys(defaults)) {
    const key = keys[id], label = directions[id] || commands[id][0]
    if (key === '' && !directions[id]) continue
    if (typeof key !== 'string' || !keyPattern.test(key.replace(/^(Ctrl\+)?(Shift\+)?/, '')))
      return 'Choose a valid key for ' + label
    if (directions[id] && key.includes('+')) return 'Camera movement needs a single key'
    if (used.has(key)) return human(key) + ' is assigned to ' + used.get(key) + ' and ' + label
    used.set(key, label)
  }
  for (const id of Object.keys(directions)) {
    const shifted = used.get('Shift+' + keys[id])
    if (shifted) return 'Shift+' + human(keys[id]) + ' conflicts with fast camera movement'
  }
  return ''
}

function clean(raw) {
  const next = {...initial, flags:{}, bindings:{...defaults}}
  if (!raw || typeof raw !== 'object') return next
  for (const key of ["environment", "workspace"])
    if (raw[key] && typeof raw[key] === "object" && !Array.isArray(raw[key])) next[key] = raw[key]
  const g=raw.guide
  const valid=i=>Number.isInteger(i)&&i>=0&&i<7
  if(g&&valid(g.chapter))next.guide={seen:g.seen===true,again:g.again===true,chapter:g.chapter,
    step:Number.isInteger(g.step)&&g.step>=0&&g.step<4&&!(g.step===3&&[3,4].includes(g.chapter))?g.step:0,
    done:Array.isArray(g.done)?g.done.filter(valid).slice(0,7):[]}
  Object.assign(next,cleanLook(raw))
  for (const [k, list] of Object.entries({font:fonts,speed:rates,look:rates,spacing:steps,snap:snaps}))
    if (list.includes(raw[k])) next[k] = raw[k]
  if (raw.bindings && typeof raw.bindings === 'object') {
    const keys = Object.fromEntries(Object.keys(defaults).map(id => [id, raw.bindings[id] ?? defaults[id]]))
    // Keep existing custom bindings when a new editor command uses the same key.
    const assigned = new Set(Object.keys(keys).map(id => raw.bindings[id]).filter(Boolean))
    for (const id of Object.keys(commands)) {
      if (raw.bindings[id] == null && assigned.has(keys[id])) keys[id] = ''
    }
    if (!conflict(keys)) next.bindings = keys
  }
  for (const key of ['grid','snapping','decks','units','vehicles','objects','foliage','starts',
                     'red','blue','green','compass','markers','routes','areas','wire'])
    if (typeof raw.flags?.[key] === 'boolean') next.flags[key] = raw.flags[key]
  return next
}

export function appearanceSettings(make){
  appearance(make,settings,fonts,async draft=>{
    const next=clean({...settings,custom:draft.custom,lookIndex:draft.lookIndex,compact:draft.compact,font:draft.font})
    writes=writes.catch(()=>{}).then(()=>persist(next))
    await writes
    settings=next
    paint(settings)
  })
}

export async function loadPreferences(api, view) {
  persist = preferences => api('preferences_set', {preferences})
  try {
    settings = clean(await api('preferences_get'))
  } catch {
    settings = clean(null)
  }
  paint(settings)
  Object.assign(view.flags, settings.flags)
  view.spacing = settings.spacing
}

function save(next) {
  settings = clean(next)
  const snapshot = settings
  // Keep a rapid sequence of checkbox changes in the order they were made.
  writes = writes.catch(() => {}).then(() => persist(snapshot))
  return writes
}

export function remember(view, snap) {
  return save({...settings, flags:view.flags, spacing:view.spacing, snap:Number(snap.value)})
}
export function saveGuide(guide){return save({...settings,guide})}
export function saveWorkspace(workspace) { return save({...settings, workspace}) }
export function saveEnvironment(environment) { return save({...settings, environment}) }
export function preference(name) { return settings[name] ?? 1 }
export function keysFor(id) {
  const code = settings.bindings[id]
  return code ? human(code) : ''
}
export function shortcut(e) {
  if (e.altKey || e.isComposing || e.defaultPrevented) return null
  const key = (e.ctrlKey || e.metaKey ? 'Ctrl+' : '') + (e.shiftKey ? 'Shift+' : '') + e.code
  return Object.keys(commands).find(id => settings.bindings[id] === key) || null
}
export function motion(code) {
  if (code === 'ShiftRight') return 'ShiftLeft'
  return Object.keys(directions).find(id => settings.bindings[id] === code) || (directions[code] ? '' : code)
}

export function preferences(make, update) {
  const d = make('dialog'), controls = make('div'), buttons = make('div')
  const warning = make('div'), draft = {...settings, bindings:{...settings.bindings}}
  d.className = 'preferences'
  d.setAttribute('aria-label', 'Editor preferences')
  controls.className = 'prefs-fields'
  buttons.className = 'buttons'
  warning.className = 'prefs-warning'
  warning.setAttribute('role', 'alert')
  const keys = make('div'), rows = new Map()
  keys.className = 'prefs-keys'
  let capture = ''
  function action(text, fn, parent) {
    const b = make('button', text)
    b.type = 'button'
    b.onclick = fn
    parent.append(b)
    return b
  }
  function select(id, title, options, format) {
    const label = make('label', title), list = make('select')
    list.id = 'pref-' + id
    for (const value of options) list.add(new Option(format(value), value))
    list.value = draft[id]
    list.onchange = () => {
      draft[id] = id === 'theme' ? list.value : Number(list.value)
      if(id==='theme')draft.lookIndex=Number(list.value==='dark')
      paint(draft)
    }
    label.append(list)
    controls.append(label)
  }
  if(draft.lookIndex<2){
    draft.theme=draft.lookIndex?'dark':'light'
    select('theme', 'Color mode', ['light','dark'], value => value === 'dark' ? 'Classic dark' : 'Classic light')
  }
  select('font', 'Text size', fonts, value => value + ' px')
  select('speed', 'Fly speed', rates, value => value * 100 + '%')
  select('look', 'Look sensitivity', rates, value => value * 100 + '%')
  function refresh() {
    for (const [id, button] of rows) {
      button.textContent = id === capture ? 'Press a key…' : human(draft.bindings[id])
      button.classList.toggle('active', id === capture)
    }
    warning.textContent = conflict(draft.bindings)
    apply.disabled = !!warning.textContent || !!capture
  }
  function row(id, name) {
    const label = make('div')
    label.append(make('span', name))
    const b = action('', () => {
      capture = capture === id ? '' : id
      refresh()
    }, label)
    b.setAttribute('aria-label', 'Set shortcut for ' + name)
    b.onblur = () => {
      if (capture === id) { capture = ''; refresh() }
    }
    rows.set(id, b)
    const reset = action('Reset', () => {
      draft.bindings[id] = defaults[id]
      refresh()
    }, label)
    reset.setAttribute('aria-label', 'Reset shortcut for ' + name)
    keys.append(label)
  }
  for (const [key, name] of Object.entries(directions)) row(key, name)
  for (const [id, [name]] of Object.entries(commands)) row(id, name)
  d.onkeydown = e => {
    e.stopPropagation()
    if (!capture || e.key === 'Tab') return
    e.preventDefault()
    if (e.repeat || ['Control','Shift','Alt','Meta'].includes(e.key)) return
    if (e.key !== 'Escape') {
      if (e.code === 'Backspace' && !directions[capture]) draft.bindings[capture] = ''
      else if (e.altKey || !keyPattern.test(e.code) ||
               (directions[capture] && (e.ctrlKey || e.metaKey || e.shiftKey))) {
        warning.textContent = 'Choose a letter, number, arrow or function key. Movement uses a single key.'
        return
      } else draft.bindings[capture] = (e.ctrlKey || e.metaKey ? 'Ctrl+' : '') +
          (e.shiftKey ? 'Shift+' : '') + e.code
    }
    capture = ''
    refresh()
  }
  action('Reset shortcuts', () => { draft.bindings = {...defaults}; refresh() }, buttons)
  action('Cancel', () => d.close(), buttons)
  const apply = action('Apply', async () => {
    if (capture || conflict(draft.bindings)) return
    controls.inert = keys.inert = buttons.inert = true
    d.oncancel = e => e.preventDefault()
    try {
      await save({...settings, ...draft})
      update()
      d.close()
    } catch {
      update()
      warning.textContent = 'Could not save preferences. Settings apply to this session only.'
    } finally {
      d.oncancel = null
      controls.inert = keys.inert = buttons.inert = false
    }
  }, buttons)
  d.onclose = () => { paint(settings); d.remove() }
  d.append(make('h2', 'Editor preferences'), controls, make('strong','Keyboard shortcuts'),
           make('p','Choose a shortcut and press a key. Backspace clears a command. Hold Shift to fly faster.'),
           keys, warning, buttons)
  document.body.append(d)
  refresh()
  showDialog(d)
}

export function help(make) {
  const d = make('dialog'), controls = make('dl')
  d.className = 'controls-help'
  d.setAttribute('aria-label', 'Editor controls')
  for (const [key, text] of [['Right drag','Look around'],['Middle drag','Pan'],['Wheel','Dolly'],
    ['Left drag','Move, rotate or lift in the active tool'],['Double-click','Focus selection'],
    ['Shift','Fly faster'],['Esc','Cancel placement or drag'],['Alt + menu letter','Open a menu']]) {
    controls.append(make('dt', key), make('dd', text))
  }
  for (const [key, code] of Object.entries(settings.bindings)) {
    if (code) controls.append(make('dt', human(code)), make('dd', directions[key] || commands[key][0]))
  }
  d.append(make('h2','Editor controls'), controls)
  d.onclose = () => d.remove()
  document.body.append(d)
  showDialog(d)
  d.scrollTop = 0
}

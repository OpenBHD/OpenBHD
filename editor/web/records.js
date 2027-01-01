import {showDialog} from './titlebar.js'
// MED event and area values are kept in their original units until the form is read.
const tick = 64 * 65536, fixed = 65536
const maxInt = 2147483647, minInt = -2147483648
const triggers = [
  ['Player in area', [0, 2, 10, 10000, 1, -1, -1, 0]],
  ['Blue team in area', [0, 1, 10, 1, 1, -1, -1, 0]],
  ['Object destroyed', [0, 2, 4, 1, -1, -1, -1, 0]],
  ['Group eliminated', [0, 1, 4, 2, -1, -1, -1, 0]],
  ['Event triggered', [0, 3, 0, 0, -1, -1, -1, 0]]
]
const actions = [
  ['Show objective', [0, 35, 0, 1, 1, -1, -1, 0]],
  ['Complete objective', [0, 14, 0, 1, -1, -1, -1, 0]],
  ['Fail objective', [0, 15, 0, 1, -1, -1, -1, 0]],
  ['Trigger effect', [0, 27, 0, 1, -1, -1, -1, 0]],
  ['Blue wins', [0, 8, 0, -1, -1, -1, -1, 0]],
  ['Red wins', [0, 9, 0, -1, -1, -1, -1, 0]],
  ['Move SSN to group', [0, 25, 0, 1, 2, -1, -1, 0]],
  ['Merge groups', [0, 17, 0, 2, 1, -1, -1, 0]]
]

function el(tag, cls, text) {
  const item = document.createElement(tag)
  if (cls) item.className = cls
  if (text != null) item.textContent = text
  return item
}
function button(text, action, title = text) {
  const b = el('button', '', text)
  b.type = 'button'
  b.title = title
  b.setAttribute('aria-label', title)
  b.onclick = action
  return b
}
function optionList(items, selected = 0) {
  const input = el('select')
  items.forEach((name, i) => input.add(new Option(name, i)))
  input.value = selected
  return input
}
function field(name, input) {
  const label = el('label', 'rec-field', name)
  label.append(input)
  return label
}
function numeric(value, min = minInt, max = maxInt, step = 1) {
  const input = el('input')
  Object.assign(input, {type: 'number', required: true, value, min, max, step})
  return input
}
function invalid(input, message) {
  input.focus()
  throw new Error(message)
}

// Keep arbitrary original records editable, even when the runtime has no decoder.
function table(container, title, records, presets, touch) {
  const heading = el('div', 'rec-bar'), rows = el('div', 'rec-rows')
  const picker = optionList(presets.map(([name]) => name))
  picker.setAttribute('aria-label', title + ' template')
  picker.oninput = e => e.stopPropagation()
  const add = button('Add', () => {
    const row = append(presets[picker.selectedIndex][1])
    refresh()
    row.querySelector('input').focus()
    touch()
  }, 'Add ' + title.toLowerCase().slice(0, -1))
  const count = el('h3')
  heading.append(count, picker, add)
  container.append(heading, rows)
  function refresh() {
    count.textContent = title + ' (' + rows.childElementCount + ')'
    add.disabled = rows.childElementCount >= 255
    for (const [i, row] of Array.from(rows.children).entries()) {
      row.firstChild.textContent = i + 1
      row.querySelector('button').disabled = i === 0
    }
  }
  function append(values) {
    const row = el('div', 'rec-row')
    row.append(el('span'))
    const summary = el('span', 'rec-summary')
    function describe() {
      const words = Array.from(row.querySelectorAll('input'), input => input.valueAsNumber)
      const matched = presets.find(([, pattern]) => words[1] === pattern[1] && words[2] === pattern[2])
      const name = presets === triggers && words[2] === 10 && words[1] === 2 && words[3] !== 10000 ? 'Object in area' :
        presets === triggers && words[2] === 10 && words[1] === 1 && words[3] !== 1 ? 'Group in area' :
        matched ? matched[0] : 'Code ' + words[1] + ' • ' + words[2]
      summary.textContent = name
      const transfer = presets === actions && matched && [17, 25].includes(words[1])
      const source = words[1] === 17 ? 'Source group' : 'Actor SSN'
      summary.title = transfer ? source+' '+words[3]+' to group '+words[4] : name
      const inputs = row.querySelectorAll('input')
      inputs[3].title = transfer ? source : ''
      inputs[4].title = transfer ? 'Destination group' : ''
    }
    values.forEach((value, i) => {
      const input = numeric(value)
      input.setAttribute('aria-label', title + ' word ' + (i + 1))
      row.append(input)
    })
    row.insertBefore(summary, row.children[1])
    row.oninput = describe
    describe()
    row.append(button('Up', () => {
      if (row.previousElementSibling) rows.insertBefore(row, row.previousElementSibling)
      refresh()
      touch()
    }, 'Move up'), button('Remove', () => {
      row.remove()
      refresh()
      touch()
    }, 'Remove row'))
    rows.append(row)
    return row
  }
  records.forEach(append)
  refresh()
  return () => Array.from(rows.children, row =>
    Array.from(row.querySelectorAll('input'), input => input.valueAsNumber))
}

function eventForm(body, original, touch) {
  const data = original || {flags: 0, delay: 0, interval: 0, triggers: [], actions: []}
  const mode = optionList(['Once', 'Repeat', 'Startup'], data.flags)
  if (mode.selectedIndex < 0) mode.add(new Option('Flags ' + data.flags, data.flags, true, true))
  const time = n => numeric(n / tick, 0, 4294967295 / tick, 'any')
  const delay = time(data.delay), interval = time(data.interval)
  const top = el('div', 'rec-fields')
  top.append(field('Schedule', mode), field('Delay (s)', delay), field('Interval (s)', interval))
  body.append(top, el('p', 'rec-note',
    'Each row holds eight signed BMS words. Adjust the IDs in a new template before applying.'))
  const tests = table(body, 'Triggers', data.triggers, triggers, touch)
  const effects = table(body, 'Actions', data.actions, actions, touch)
  return () => {
    const flags = Number(mode.value), period = Math.round(interval.valueAsNumber * tick)
    const condition = tests(), commands = effects()
    if (flags === 1 && !period) invalid(interval, 'Repeating events need a positive interval.')
    if (flags === 2 && (period || condition.length))
      invalid(mode, 'Startup events require an empty trigger list and zero interval.')
    if (!original && !commands.length) invalid(mode, 'Add an action to the new event.')
    return {flags, interval: period, delay: Math.round(delay.valueAsNumber * tick),
            triggers: condition, actions: commands}
  }
}

function areaForm(body, original, state, touch) {
  const used = new Set(state.areas.map(row => row[0]))
  let next = 1
  while (used.has(next)) next++
  const id = numeric(original ? original[0] : next, 1)
  const kind = optionList(['Rectangle', 'Mission boundary', 'Volume'], original?.[7] ?? 0)
  if (kind.selectedIndex < 0) kind.selectedIndex = 0
  const top = el('div', 'rec-fields')
  top.append(field('Area number', id), field('Type', kind))
  const coords = el('div', 'rec-bounds')
  const fields = ['X min', 'X max', 'Y min', 'Y max', 'Z min', 'Z max'].map((name, i) => {
    const input = numeric((original?.[i + 1] ?? 0) / fixed, minInt / fixed, maxInt / fixed, 'any')
    coords.append(field(name + ' (m)', input))
    return input
  })
  function height() {
    fields[4].disabled = fields[5].disabled = kind.value !== '2'
  }
  kind.onchange = height
  height()
  body.append(top, coords, el('p', 'rec-note',
    'Only volumes check elevation. Changing an area number does not update event references.'))
  return {
    center(view) {
      const {x, y} = view.camera
      const z = view.height(x, y)
      const values = [x - 5, x + 5, y - 5, y + 5, z - 1, z + 4]
      values.forEach((v, i) => {
        if (i < 4 || !original || kind.value === '2') fields[i].value = Math.round(v * fixed) / fixed
      })
      touch()
    },
    read() {
      if (id.valueAsNumber !== original?.[0] && used.has(id.valueAsNumber))
        invalid(id, 'That area number is already in use.')
      const values = fields.map(f => Math.round(f.valueAsNumber * fixed))
      for (let i = 0; i < (kind.value === '2' ? 6 : 4); i += 2)
        if (values[i] >= values[i + 1])
          invalid(fields[i], 'Minimum must be below maximum on the ' + 'XYZ'[i / 2] + ' axis.')
      return {row: [id.valueAsNumber, ...values, Number(kind.value)]}
    }
  }
}

function scriptForm(body, text) {
  const editor = el('textarea', 'rec-source')
  editor.setAttribute('aria-label', 'WAC source')
  Object.assign(editor, {spellcheck: false, wrap: 'off', value: text})
  editor.setSelectionRange(0, 0)
  const position = el('span', 'rec-position')
  const bar = el('div', 'rec-bar')
  const line = numeric(1, 1)
  line.setAttribute('aria-label', 'Line number')
  function go() {
    const lines = editor.value.split('\n')
    const n = Math.max(0, Math.min(Math.floor(line.valueAsNumber || 1) - 1, lines.length - 1))
    const start = lines.slice(0, n).join('\n').length + (n ? 1 : 0)
    editor.focus()
    editor.setSelectionRange(start, start + lines[n].length)
    editor.scrollTop = n * parseFloat(getComputedStyle(editor).lineHeight) - editor.clientHeight / 3
  }
  line.onkeydown = e => { if (e.key === 'Enter') { e.preventDefault(); go() } }
  function location() {
    const offset = editor.selectionStart
    const left = editor.value.slice(0, offset)
    position.textContent = 'Line ' + left.split('\n').length + '   Column ' + (offset - left.lastIndexOf('\n'))
  }
  editor.onkeyup = editor.onclick = editor.onselect = editor.oninput = location
  location()
  bar.append(position, line, button('Go to line', go))
  body.append(bar, editor, el('p', 'rec-note', 'WAC source uses Latin-1. Apply with Ctrl+Enter.'))
  const ending = text.match(/\r\n|\r|\n/)?.[0] || '\r\n'
  return () => {
    // A textarea normalizes newlines. Do not rewrite an unchanged script.
    const source = editor.value === text.replace(/\r\n?/g, '\n')
      ? text : editor.value.replace(/\n/g, ending)
    if (/[^\x01-\xff]/.test(source)) invalid(editor, 'Use only Latin-1 characters without NUL.')
    if (new TextEncoder().encode(source).length > 1048576)
      invalid(editor, 'The script exceeds the 1 MiB editor limit.')
    return {text: source}
  }
}

export function records(kind, state, view, change) {
  const script = kind === 'script', event = kind === 'events'
  const items = script ? [] : state[kind]
  const dialog = el('dialog', 'records rec-' + kind)
  const title = script ? 'Mission script' : event ? 'Mission events' : 'Mission areas'
  dialog.setAttribute('aria-label', title)
  const header = el('div', 'rec-bar'), form = el('form', 'rec-form'), body = el('div', 'rec-body')
  const status = el('span', 'rec-status'), footer = el('div', 'rec-bar rec-footer')
  const apply = el('button', 'primary', 'Apply changes')
  status.setAttribute('role', 'status')
  let number = 0, dirty = false, busy = false, read
  function touch() {
    dirty = true
    status.textContent = 'Unapplied changes'
    status.classList.remove('rec-error')
  }
  function discard() { return !dirty || window.confirm('Discard unapplied changes?') }
  function close() { if (!busy && discard()) dialog.close() }
  header.append(el('h2', '', title))
  const picker = optionList(items.map((item, i) => event
    ? 'Event ' + i + ' · ' + item.triggers.length + (item.triggers.length === 1 ? ' trigger' : ' triggers') +
      ' · ' + item.actions.length + (item.actions.length === 1 ? ' action' : ' actions')
    : 'Area ' + item[0] + ' · ' + (['Rectangle', 'Mission boundary', 'Volume'][item[7]] || 'Unknown')))
  picker.setAttribute('aria-label', event ? 'Select event' : 'Select area')
  if (!script) {
    if (event || items.length < 255)
      picker.add(new Option(event ? '+ New event' : '+ New area', items.length))
    picker.value = 0
    picker.onchange = () => {
      if (busy || !discard()) { picker.value = number; return }
      number = Number(picker.value)
      render()
    }
    form.append(picker)
  }
  function render() {
    body.replaceChildren()
    if (script) read = scriptForm(body, state.script)
    else if (event) read = eventForm(body, items[number], touch)
    else {
      const area = areaForm(body, items[number], state, touch)
      const center = button('Use 10 m square at camera', () => area.center(view))
      center.disabled = !view.camera || !view.height
      body.append(center)
      if (!items[number] && !center.disabled) area.center(view)
      read = area.read
    }
    body.scrollTop = 0
    dirty = false
    status.textContent = ''
    status.classList.remove('rec-error')
  }
  body.oninput = e => { if (!script || e.target.tagName === 'TEXTAREA') touch() }
  form.onsubmit = async e => {
    e.preventDefault()
    if (busy) return
    try {
      const args = read()
      if (!script) args.number = number
      busy = true
      form.inert = true
      status.textContent = 'Applying changes…'
      await change(script ? 'script_replace' : event ? 'event' : 'area', args)
      dialog.close()
    } catch (error) {
      status.classList.add('rec-error')
      status.textContent = error.message
    } finally {
      busy = false
      form.inert = false
    }
  }
  dialog.oncancel = e => { e.preventDefault(); close() }
  dialog.onclose = () => dialog.remove()
  dialog.onkeydown = e => {
    e.stopPropagation()
    if (e.key === 'Enter' && (e.ctrlKey || e.metaKey)) {
      e.preventDefault()
      form.requestSubmit()
    }
  }
  footer.append(status, apply)
  form.append(body, footer)
  dialog.append(header, form)
  render()
  document.body.append(dialog)
  showDialog(dialog)
  if (script) body.querySelector('textarea').focus()
  else picker.focus()
}

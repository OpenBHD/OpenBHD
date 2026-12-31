// Baselines live only for the current editor session, including unsaved edits.
let baseline
const el = (tag, text = '') => Object.assign(document.createElement(tag), {textContent: text})
const fmt = (x, digits = 2) => Number.isFinite(x) ? x.toFixed(digits) : 'n/a'
const stageNames = {simulation: 'Simulation', render: 'Scene drawing', hud: 'HUD'}
function download(name, type, data) {
  const link = el('a')
  link.href = URL.createObjectURL(new Blob([data], {type}))
  link.download = name
  link.click()
  setTimeout(() => URL.revokeObjectURL(link.href), 30000)
}
function delta(value, old) {
  if (!Number.isFinite(value) || !Number.isFinite(old)) return ''
  return (value > old ? '+' : '') + fmt(value - old)
}
const passNames = {
  setup:'Setup and shadows', ground:'Ground and sky', geometry:'Models and grass',
  occlusion:'Ambient occlusion', water:'Water and reflections', effects:'World effects',
  foreground:'Foreground and finish'
}
const colors = {
  simulation:'#399565', render:'#3263a3', hud:'#c7861d',
  setup:'#697681', ground:'#9a7643', geometry:'#366bac', occlusion:'#7d539c',
  water:'#25898a', effects:'#bf573a', foreground:'#587e33'
}
function profiler(output, report) {
  const list = report.trace
  const controls = el('div')
  controls.className = 'bench-controls'
  function choice(label, values) {
    const group = el('label', label), select = el('select')
    for (const [key, title] of Object.entries(values)) select.add(new Option(title, key))
    group.append(select)
    controls.append(group)
    return select
  }
  const mode = choice('View', {frame:'Frame stages', scene:'Scene passes', ...stageNames, ...passNames})
  const target = choice('Target', Object.fromEntries(report.budgets.map(b => [b.fps, b.fps + ' FPS'])))
  target.value = '60'
  let index = report.slowest[0].frame - 1
  const summary = el('span'), worst = el('button','Slowest')
  worst.type = 'button'
  controls.append(summary, worst)
  const chart = el('canvas')
  chart.width = 800
  chart.height = 154
  chart.tabIndex = 0
  chart.setAttribute('role','slider')
  chart.setAttribute('aria-label','Frame time in milliseconds. Select a frame with Left or Right.')
  chart.setAttribute('aria-valuemin','1')
  chart.setAttribute('aria-valuemax',list.length)
  const inspection = el('p'), details = el('div')
  output.append(controls, chart, inspection, details)
  const ctx = chart.getContext('2d')
  const x = i => 42 + 524 * i / list.length
  const value = (row,key) => row.passes[key] ?? row[key]
  const stats = key => report.passesMs[key] ?? report.stagesMs[key]
  function draw() {
    const budget = report.budgets.find(b => b.fps === +target.value)
    const keys = mode.value === 'frame' ? Object.keys(stageNames) :
      mode.value === 'scene' ? Object.keys(passNames) : [mode.value]
    const totals = list.map(row => keys.reduce((sum,k) => sum + value(row,k),0))
    const peak = Math.max(...totals)
    const unit = peak > 20 ? 5 : peak > 2 ? 1 : peak > .2 ? .1 : .01
    const top = Math.max(1, Math.ceil(peak / unit)) * unit
    const y = ms => 128 - 102 * ms / top
    const dark = document.documentElement.dataset.theme === 'dark'
    const ink = dark ? '#efefef' : '#212121'
    ctx.fillStyle = dark ? '#191c20' : 'white'
    ctx.fillRect(0,0,800,154)
    ctx.font = '12px Tahoma, sans-serif'
    ctx.fillStyle = ink
    ctx.fillText('Milliseconds', 42, 16)
    ctx.fillText('Frame count by duration', 606, 16)
    const bins = Array(12).fill(0)
    for (const t of totals) bins[Math.min(11,Math.floor(12*t/top))]++
    const maxCount = Math.max(...bins)
    for (const level of [0,.5,1]) {
      ctx.fillStyle = ink
      ctx.textAlign = 'right'
      ctx.fillText(+fmt(level * top, 3), 37, y(level*top)+4)
      if (Number.isInteger(level * maxCount)) ctx.fillText(level * maxCount, 600, y(level*top)+4)
      ctx.textAlign = 'left'
      ctx.fillStyle = dark ? '#40464b' : '#ddd'
      ctx.fillRect(42,y(level*top),524,1)
      ctx.fillRect(606,y(level*top),180,1)
    }
    for (const [i,row] of list.entries()) {
      let sum = 0
      for (const key of keys) {
        const next = sum + value(row,key)
        ctx.fillStyle = colors[key]
        ctx.fillRect(x(i), y(next), x(1)-x(0)-.5, y(sum)-y(next))
        sum = next
      }
    }
    const bin = Math.min(11,Math.floor(12*totals[index]/top))
    for (const [i,n] of bins.entries()) {
      ctx.fillStyle = i === bin ? '#cf8426' : '#697b92'
      ctx.fillRect(606+i*15,128,14,-102*n/maxCount)
    }
    if (mode.value === 'frame' && budget.limitMs <= top) {
      ctx.fillStyle = dark ? '#ff7d77' : '#a00000'
      ctx.fillRect(42,y(budget.limitMs),524,1.5)
      ctx.fillRect(606+180*budget.limitMs/top,26,1.5,102)
    }
    const row = list[index]
    ctx.fillStyle = ink
    ctx.fillText('1',42,146)
    ctx.fillText('Frame ' + row.frame + '     ' + fmt(totals[index],3) + ' ms',230,146)
    ctx.fillText(list.length,544,146)
    ctx.fillText('0 ms',606,146)
    ctx.textAlign = 'right'
    ctx.fillText(+fmt(top,3) + ' ms',786,146)
    ctx.textAlign = 'left'
    ctx.strokeStyle = ink
    ctx.strokeRect(x(index),24,x(1)-x(0),105)
    summary.textContent = budget.over + ' frames' + ' over ' + fmt(budget.limitMs) + ' ms    Longest run ' + budget.longestRun
    inspection.textContent = 'Frame ' + row.frame + ' at ' + fmt(row.seconds) + ' s    Total ' +
      fmt(row.total) + ' ms    Position ' + row.position.map(n=>fmt(n,1)).join(', ') +
      '    Health ' + row.health + '    Events fired ' + row.events
    chart.setAttribute('aria-valuenow',row.frame)
    chart.setAttribute('aria-valuetext',inspection.textContent)
    details.replaceChildren()
    const add = table(details,['CPU stage','Frame share','Selected ms','Mean ms','Median ms','p95 ms','Max ms'])
    for (const key of keys.slice().sort((a,b)=>stats(b).mean-stats(a).mean)) {
      const name = el('span',stageNames[key] || passNames[key])
      name.style.borderLeftColor = colors[key]
      const s = stats(key)
      add(name,fmt(100*s.mean/report.frameMs.mean,1)+'%',fmt(value(row,key),3),
        fmt(s.mean,3),fmt(s.median,3),fmt(s.p95,3),fmt(s.max,3))
    }
  }
  function select(i) {
    index = Math.min(list.length-1,Math.max(0,i))
    draw()
  }
  chart.onpointerdown = e => {
    const pos = (e.offsetX-2)*800/(chart.clientWidth-4)
    if (pos <= 566) select(Math.floor((pos-42)*list.length/524))
  }
  chart.onkeydown = e => {
    const keys = {ArrowLeft:index-1,ArrowRight:index+1,Home:0,End:list.length-1}
    if (Object.hasOwn(keys,e.key)) {
      e.preventDefault()
      select(keys[e.key])
    }
  }
  mode.onchange = target.onchange = draw
  worst.onclick = () => select(report.slowest[0].frame-1)
  draw()
}
function table(parent, labels) {
  const t = el('table')
  parent.append(t)
  const head = t.createTHead().insertRow()
  for (const label of labels) head.append(el('th', label))
  const body = t.createTBody()
  return (...cells) => {
    const row = body.insertRow()
    for (const value of cells) {
      const cell = row.insertCell()
      if (value instanceof Node) cell.append(value)
      else cell.textContent = value
    }
  }
}
export function benchmark(state, view, api) {
  const dialog = el('dialog')
  dialog.className = 'benchmark'
  dialog.setAttribute('aria-labelledby', 'benchTitle')
  dialog.innerHTML = `
    <h2 id="benchTitle">Mission benchmark</h2>
    <form>
      <fieldset><legend>Native CPU renderer</legend>
        <label>Start<select name="start"></select></label>
        <label>Resolution<select name="size">
          <option>320 × 180</option><option selected>640 × 360</option>
          <option>800 × 600</option><option>960 × 540</option><option>1280 × 720</option>
        </select></label>
        <label>Frames<input required type="number" name="frames" min="10" max="300" value="60"></label>
        <label>Warmup frames<input required type="number" name="warmup" min="0" max="30" value="5"></label>
        <label>Lead-in (s)<input required type="number" name="seconds" min="0" max="30" step=".05" value="0"></label>
        <label><input type="checkbox" name="enhanced">Enhanced graphics</label>
      </fieldset>
      <p role="status"></p>
      <section></section>
      <div class="buttons">
        <button type="submit">Run benchmark</button>
        <button type="button" data-pin disabled>Set baseline</button>
        <button type="button" data-export disabled>Export JSON</button>
        <button type="button" data-close>Close</button>
      </div>
    </form>`
  const find = q => dialog.querySelector(q)
  const form = find('form'), fields = form.elements, output = find('section')
  const status = find('[role=status]'), pin = find('[data-pin]'), save = find('[data-export]')
  const run = find('[type=submit]')
  for (let i = 1; i <= (state.starts || 1); ++i) fields.start.add(new Option(i, i))
  status.textContent = state.code + '    Neutral input, 50 ms simulation steps. Timings exclude window presentation and audio.'
  let current
  function show(report) {
    current = report
    const {loadMs, frameMs, geometry, measured, settings} = report
    output.replaceChildren()
    status.textContent = [report.code + '    Revision ' + report.revision, measured + ' measured frames',
      report.result.replaceAll('_',' '), 'Health ' + report.health, 'Events fired ' + report.fired].join('    ')
    save.disabled = false
    pin.disabled = !measured
    const times = ['mission','terrain','scene','hud'].map(k => (k === 'hud' ? 'HUD' : k) + ' ' + fmt(loadMs[k], 1)).join('    ')
    output.append(el('p', 'Load ' + fmt(loadMs.total, 1) + ' ms    ' + times))
    if (measured) {
      const title = el('strong', fmt(report.meanFps, 1) + ' FPS average    ' + fmt(report.low1Fps, 1) +
        ' FPS 1% low    ' + fmt(frameMs.median) + ' ms median    ' + fmt(frameMs.p95) + ' ms p95')
      output.append(title)
      profiler(output, report)
      if (baseline) {
        output.append(el('strong', 'Baseline    ' + baseline.code + '    Revision ' + baseline.revision))
        if (baseline.code !== report.code || Object.keys(settings).some(k => baseline.settings[k] !== settings[k]) ||
            baseline.measured !== measured)
          output.append(el('p', 'Different mission, settings or frame count. Repeat with the same conditions for a direct comparison.'))
        const compare = table(output, ['Time (ms)', 'Baseline', 'Current', 'Change'])
        for (const [name, a, b] of [['Load',baseline.loadMs.total,loadMs.total],
             ['Median',baseline.frameMs.median,frameMs.median], ['p95',baseline.frameMs.p95,frameMs.p95]])
          compare(name, fmt(a), fmt(b), delta(b, a))
      }
    }
    for (const text of report.advice) output.append(el('p', text))
    if (geometry.groups.length) {
      const details = el('details')
      details.append(el('summary', 'Nearby geometry    ' + geometry.nearbyTriangles.toLocaleString() +
        ' triangles within ' + geometry.radius + ' m'))
      details.append(el('p', 'Final camera area, including objects outside the view. Triangle counts do not measure time per object.'))
      const add = table(details, ['Model', 'Instances', 'Triangles', 'Nearest', 'Object'])
      for (const g of geometry.groups) {
        const obj = state.objects.find(o => o.id === g.ssn && o.type === g.type)
        const focus = el('button', 'Find ' + g.ssn)
        focus.type = 'button'
        focus.disabled = !obj
        focus.onclick = () => { dialog.close(); view.focus(obj) }
        add(g.name, g.count, g.triangles.toLocaleString(), fmt(g.metres, 1) + ' m', focus)
      }
      output.append(details)
    }
  }
  form.onsubmit = async e => {
    e.preventDefault()
    const [width, height] = fields.size.value.split(' × ').map(Number)
    const args = {width, height, start: +fields.start.value, frames: +fields.frames.value,
      warmup: +fields.warmup.value, skip: Math.round(+fields.seconds.value * 20), enhanced: fields.enhanced.checked}
    output.replaceChildren()
    status.textContent = 'Running native mission. All measured frames, including stalls, are retained.'
    run.disabled = save.disabled = pin.disabled = find('fieldset').disabled = true
    try {
      const report = await api('benchmark', args)
      if (dialog.open) show(report)
    } catch (error) {
      status.textContent = error.message
    } finally {
      run.disabled = find('fieldset').disabled = false
    }
  }
  pin.onclick = () => { baseline = current; show(current) }
  save.onclick = () => download(current.code + '-benchmark.json', 'application/json',
    JSON.stringify({baseline: baseline || null, current}, null, 2))
  find('[data-close]').onclick = () => dialog.close()
  dialog.onclose = () => dialog.remove()
  document.body.append(dialog)
  dialog.showModal()
  run.focus()
}

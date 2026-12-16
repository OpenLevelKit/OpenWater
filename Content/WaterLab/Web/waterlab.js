// UE 5.9 intro shell. A link selects a known demo, never a command line.
(() => {
  const scenes = new Map([
    ['cove', ['Tidepool Cove', '-WaterShore']],
    ['inlet', ['Driftwood Inlet', '-WaterInlet']],
    ['launch', ['Survey Launch', '-WaterSurvey']],
    ['creek', ['Forest Creek', '-WaterShowcase']],
    ['falls', ['Fern Falls', '-WaterFalls']],
    ['tank', ['Sliding Basin', '-WaterShowcase', '-WaterTank']],
    ['outlet', ['Coupled Basins', '-WaterShowcase', '-WaterTank', '-WaterOutlet']],
    ['dive', ['Underwater', '-WaterShore', '-WaterDive', '-WaterDiveZ=-65']],
    ['breakers', ['Breaking waves', '-WaterShore', '-WaterBreakers']],
    ['buoy', ['Floating buoy', '-WaterSurvey', '-WaterBuoy']],
    ['sink', ['Sink', '-WaterScene=0']],
    ['drain', ['Drain', '-WaterScene=1']],
    ['breach', ['Breach', '-WaterScene=2']],
    ['beach', ['Beach', '-WaterScene=3']],
    ['river', ['River', '-WaterScene=4']],
    ['lake', ['Lake', '-WaterScene=5']],
    ['dam', ['Dam', '-WaterScene=6']],
  ])
  const query = new URLSearchParams(location.search)
  const choice = scenes.has(query.get('scene')) ? query.get('scene') : 'cove'
  const [title, ...flags] = scenes.get(choice)
  const lab = flags[0].startsWith('-WaterScene=')
  window.ueExtraArgs = ['-WaterPortable', '-WaterDistortion', ...flags]
  if (query.get('check') === '1') window.ueExtraArgs.push('-WaterWebCheck')
  document.title = title + ' · WaterLab · OpenWater'

  const css = document.createElement('link')
  css.rel = 'stylesheet'
  css.href = new URL('waterlab.css', document.currentScript.src)
  document.head.append(css)

  function element(tag, text) {
    const node = document.createElement(tag)
    node.textContent = text
    return node
  }

  // Use the same input callbacks as a physical keyboard. Never pass a key
  // or a command from the URL. Hold a press across the next game tick.
  const held = new Set()
  function press(key) {
    if (held.has(key)) return
    const space = key === 'Space'
    const code = space ? key : (/\d/.test(key) ? 'Digit' : 'Key') + key
    const keyCode = space ? 32 : key.charCodeAt(0)
    const send = type => window.dispatchEvent(new KeyboardEvent(type, {
      key: space ? ' ' : key.toLowerCase(), code, keyCode, which: keyCode, bubbles: true,
    }))
    held.add(key)
    send('keydown')
    setTimeout(() => {
      send('keyup')
      held.delete(key)
    }, key === 'F' ? 800 : 135)
  }

  function addControls() {
    const panel = document.createElement('details')
    panel.id = 'waterlab'
    if (lab) panel.className = 'lab'
    const toggle = element('summary', 'Controls')
    const actions = document.createElement('div')
    const button = (key, text) => {
      const control = element('button', text)
      control.type = 'button'
      control.append(element('kbd', key))
      control.addEventListener('click', () => press(key))
      actions.append(control)
    }
    button('Space', 'Pause / resume')
    if (lab) {
      button('B', 'Break sink')
      button('F', 'Add water')
      button('R', 'Reset')
      button('C', 'Water / coffee')
      let digit = 1
      for (const [name, flag] of scenes.values()) {
        if (flag.startsWith('-WaterScene=')) button(String(digit++), name)
      }
    } else {
      button('C', 'Next camera')
      button('P', 'Ripple')
      button('O', 'Water tint')
      button('W', 'Wind waves')
      if (flags.some(flag => ['-WaterShore', '-WaterInlet', '-WaterSurvey'].includes(flag))) {
        button('T', 'Sunset / day')
        button('M', 'Wave pattern')
        button('U', 'Dive / surface')
      }
      if (choice === 'outlet') {
        button('V', 'Turn valve')
        button('R', 'Refill basins')
      }
    }
    const back = element('a', '← All scenes')
    back.href = 'https://openlevelkit.dev/play/'
    actions.append(back)
    panel.append(toggle, actions)
    document.body.append(panel)
    // A keyboard click on a focused button must not also reach the game.
    for (const type of ['keydown', 'keyup']) {
      panel.addEventListener(type, event => {
        if ([' ', 'Enter'].includes(event.key)) event.stopPropagation()
      })
    }
    window.addEventListener('pointerdown', event => {
      if (!panel.contains(event.target)) panel.open = false
    }, true)
    window.addEventListener('keydown', event => {
      if (event.key === 'Escape') panel.open = false
    })
  }

  window.ue.shell.register({
    show(container) {
      const label = element('div', title)
      label.id = 'waterlab-title'
      label.prepend(element('small', 'OPENWATER   /   WATERLAB'))
      container.append(label)
      document.getElementById('cover').setAttribute('aria-labelledby', label.id)
    },
    handoff: addControls,
  })
})()

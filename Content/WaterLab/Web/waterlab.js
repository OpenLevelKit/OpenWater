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
  const choice = query.get('scene')
  const [title, ...flags] = scenes.get(choice) || scenes.get('cove')
  window.ueExtraArgs = ['-WaterPortable', '-WaterDistortion', ...flags]
  if (query.get('check') === '1') window.ueExtraArgs.push('-WaterWebCheck')
  document.title = title + ' · WaterLab · OpenWater'
  window.ue.shell.register({
    show(container) {
      const label = document.createElement('div')
      label.style.cssText = 'position:absolute;inset:0;display:grid;place-content:center;text-align:center;color:#ecfffa;font:600 min(8vw,9vh) system-ui,sans-serif'
      const brand = document.createElement('div')
      brand.textContent = 'OPENWATER   /   WATERLAB'
      brand.style.cssText = 'color:#65ead6;font-size:0.24em;letter-spacing:0.16em;margin-bottom:0.75em'
      label.append(brand, title)
      container.append(label)
    },
  })
})()

import { useState } from 'react'
import { ArrowRight, ArrowUpRight, Bot, ChevronLeft, ChevronRight, CircleCheck, MapPin, Play, Scale, Waves } from 'lucide-react'
import { agents, featuredScenes, plugins, scenePreviews, type Plugin, type Site } from './catalog'
import { PluginIcon } from './Navigation'
import { PromptPanel } from './PromptLibrary'
import { SceneCards, SceneViewer } from './Scenes'
import { NextLink } from './ui'

export function Catalog({ site }: { site: Site }) {
  return <div className="catalog-grid grid gap-6 md:grid-cols-2">
    {plugins.map(p => <a className="catalog-item" href={p.path} key={p.id}>
      <div className="catalog-image relative">
        <img src={site.scenes.find(s => s.key === p.shot)!.image} width="1600" height="900" alt="" />
        <span className="clip-tag">{p.role} · {p.status}</span>
      </div>
      <div className="flex grow flex-col p-6 sm:p-7">
        <div className="mb-4 flex items-center gap-3"><PluginIcon plugin={p} /><h2>{p.name}</h2><ArrowUpRight className="ml-auto" size={21} /></div>
        <p className="mb-8 grow muted">{p.summary}</p>
        <div className="flex flex-wrap items-center justify-between gap-2">
          <span className="font-mono text-xs muted">v{site.versions[p.id]}</span>
          <span className="text-link">Documentation <ArrowRight size={16} /></span>
        </div>
      </div>
    </a>)}
  </div>
}

function Hero({ plugin, site }: { plugin: Plugin, site: Site }) {
  const scenes = [plugin.shot, ...featuredScenes.filter(id => id !== plugin.shot)].map(id => site.scenes.find(s => s.key === id)!)
  const [index, setIndex] = useState(0)
  const [demo, setDemo] = useState(false)
  const item = scenes[index]
  const Icon = plugin === agents ? Bot : Waves
  function move(direction: number) { setIndex((index + direction + scenes.length) % scenes.length) }
  return <section className="hero relative isolate overflow-hidden" aria-label={plugin.name + ' overview'}>
    <img className="hero-image absolute inset-0 -z-20 h-full w-full object-cover" alt={item.text} src={item.image} fetchPriority="high" width="1600" height="900" />
    <div className="hero-shade absolute inset-0 -z-10" />
    <div className="hero-copy">
      <div className="hero-badges flex flex-wrap items-center gap-2.5">
        <span className="engine-badge"><Icon size={16} />{plugin === agents ? 'Editor plugin' : 'Unreal Engine 5.9'}</span>
        <a href="/docs/license/" className="license-badge"><Scale size={14} />Free &amp; MIT licensed</a>
      </div>
      <h1 className={plugin === agents ? 'long-title' : ''}>{plugin.name}</h1>
      <p>{plugin === agents ? plugin.summary :
        'Real-time, GPU-powered water simulation for Unreal Engine. Create interactive rivers, shorelines, and waterfalls.'}</p>
      <div className="hero-buttons flex flex-wrap gap-3">
        <a className="btn primary" href={plugin.install}>Get started <ArrowRight size={18} /></a>
        {plugin === agents ? <a className="btn secondary" href={plugin.start}>MCP reference <ArrowUpRight size={17} /></a>
          : <button className="btn secondary" type="button" onClick={() => setDemo(true)}><Play size={15} fill="currentColor" />Watch demo</button>}
      </div>
    </div>
    <div className="scene-controls flex items-center">
      <a href={'/showcase/#' + item.key} className="scene-tag flex items-center gap-1.5" aria-live="polite">
        <MapPin size={14} />{item.title}
      </a>
      <button type="button" aria-label="Previous scene" onClick={() => move(-1)}><ChevronLeft size={17} /></button>
      <button type="button" aria-label="Next scene" onClick={() => move(1)}><ChevronRight size={17} /></button>
    </div>
    {demo && <SceneViewer scenes={scenes} start={index} close={() => setDemo(false)} />}
  </section>
}

export function Overview({ site, plugin }: { site: Site, plugin: Plugin }) {
  return <>
    <Hero site={site} plugin={plugin} />
    <div className="home-body">
      <PromptPanel plugin={plugin} />
      <section aria-labelledby="explore">
        <div className="section-heading flex items-center justify-between gap-3">
          <h2 id="explore">Featured guides</h2>
          <NextLink href="/showcase/">View showcase</NextLink>
        </div>
        <SceneCards scenes={scenePreviews.map(id => site.scenes.find(s => s.key === id)!)} />
      </section>
      <section className="basics" aria-labelledby="basics">
        <h2 id="basics">Before you build</h2>
        <div className="grid gap-6 sm:grid-cols-2">
          <div>
            <h3><CircleCheck size={18} />Compatibility</h3>
            <p>{plugin === agents ? 'OpenWater Agents is an experimental editor-only plugin. It requires the OpenWater runtime and Unreal’s ToolsetRegistry.' :
              'The desktop sample targets Windows and Unreal Engine 5.9 with a D3D12 SM6 GPU. Physical mobile and console testing is still open.'}</p>
            <NextLink href={plugin === agents ? '/docs/agent-setup/' : '/docs/limitations/'}>{plugin === agents ? 'Connect your agent' : 'Check limitations'}</NextLink>
          </div>
          <div>
            <h3><Scale size={18} />Free under MIT</h3>
            <p>Use {plugin.name} in hobby and commercial projects. Keep the license notice with the code. Donations and sponsorship are optional.</p>
            <NextLink href="/docs/license/">Read license terms</NextLink>
          </div>
        </div>
      </section>
    </div>
  </>
}

import { useState, type KeyboardEvent } from 'react'
import { ArrowRight, ArrowUpRight, CornerDownRight, Search, Sparkles, Terminal } from 'lucide-react'
import { plugins, type Plugin, type PluginId } from './catalog'
import { featuredPrompts, prompts } from './prompts'
import { CopyButton, NextLink } from './ui'

const shortLabels: Record<string, string> = {
  install: 'Install', river: 'River', shore: 'Demo', spill: 'Spill test', connect: 'MCP', probes: 'Probe',
}

export function PromptPanel({ plugin }: { plugin: Plugin }) {
  const [active, setActive] = useState(0)
  const choices = featuredPrompts[plugin.id].map(id => prompts.find(p => p.id === id)!)
  const prompt = choices[active]
  function keys(e: KeyboardEvent<HTMLButtonElement>) {
    const next = ({ ArrowRight: active + 1, ArrowLeft: active - 1, Home: 0, End: choices.length - 1 } as Record<string, number>)[e.key]
    if (next === undefined) return
    e.preventDefault()
    const i = (next + choices.length) % choices.length
    setActive(i)
    document.getElementById('task-' + i)?.focus()
  }
  return <section className="prompt-section" aria-labelledby="start-ai">
    <div className="section-heading flex items-center justify-between gap-3">
      <h2 id="start-ai" className="inline-flex items-center gap-3"><Sparkles size={23} className="accent" />Start with AI</h2>
      <NextLink href="/prompts/">All prompts</NextLink>
    </div>
    <div className="prompt-window">
      <div className="prompt-bar flex items-center justify-between gap-3">
        <div className="prompt-tabs flex" role="tablist" aria-label="Agent task">
          {choices.map(({ id, label }, i) => <button type="button" role="tab" id={'task-' + i} aria-selected={i === active}
            aria-controls="featured-prompt" tabIndex={i === active ? 0 : -1} key={id}
            onKeyDown={keys} onClick={() => setActive(i)}>
            <span className="max-[551px]:hidden">{label}</span>
            <span className="min-[551px]:hidden">{shortLabels[id] ?? label}</span>
          </button>)}
        </div>
        <CopyButton text={prompt.text} />
      </div>
      <div id="featured-prompt" className="prompt-text flex items-start" role="tabpanel" tabIndex={0} aria-labelledby={'task-' + active}>
        <Terminal size={18} className="accent mt-1" /><p>{prompt.text}</p>
      </div>
    </div>
  </section>
}

export function PromptLibrary() {
  const [selected, setSelected] = useState<PluginId | 'all'>('all')
  const [query, setQuery] = useState('')
  const visible = prompts.filter(prompt => (selected === 'all' || selected === prompt.plugin)
    && [prompt.title, prompt.text, prompt.requires].join(' ').toLowerCase().includes(query.trim().toLowerCase()))
  return <>
    <div className="filter-row flex flex-wrap items-center justify-between gap-4">
      <div className="flex flex-wrap gap-1.5" aria-label="Filter prompts" role="group">
        {[{ id: 'all', name: 'All' } as const, ...plugins].map(({ id, name }) => <button type="button" key={id} aria-pressed={id === selected}
          className="filter" onClick={() => setSelected(id)}>{name}</button>)}
      </div>
      <label className="field-search flex items-center gap-2"><Search size={16} /><input type="search" value={query} aria-label="Filter prompts" placeholder="Find a task…" onChange={e => setQuery(e.target.value)} /></label>
    </div>
    <div className="library grid gap-5 lg:grid-cols-2">
      {visible.map(p => <article className="prompt-card flex min-w-0 flex-col" key={p.id} id={p.id}>
        <div className="mb-4 flex items-center justify-between gap-2">
          <h2><a href={'#' + p.id}>{p.title}</a></h2><CopyButton compact text={p.text} />
        </div>
        <p className="font-mono">{p.text}</p>
        <div className="mt-5 flex items-start gap-2 text-sm muted"><CornerDownRight size={16} />{p.requires}</div>
        <div className="mt-auto flex flex-wrap items-center justify-between gap-3 pt-6">
          <span className="eyebrow">{plugins.find(item => item.id === p.plugin)?.name}</span>
          <a href={p.guide} className="text-link">Guide <ArrowUpRight size={15} /></a>
        </div>
      </article>)}
    </div>
    {visible.length === 0 && <div className="py-12">
      <p className="mb-3" role="status">No prompts match that filter.</p>
      <button className="text-link" onClick={() => { setSelected('all'); setQuery('') }}>Show all prompts <ArrowRight size={16} /></button>
    </div>}
  </>
}

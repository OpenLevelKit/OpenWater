import { useEffect, useRef, useState } from 'react'
import { ArrowDown, ArrowUp, CornerDownLeft, Search as Magnifier, Sparkles, FileText, Film } from 'lucide-react'
import { type SearchEntry } from './catalog'
import { Modal } from './ui'

const suggestions = ['/docs/installation/', '/docs/quickstart/', '/docs/agent-setup/', '/prompts/', '/showcase/']

export function matches(rows: SearchEntry[], query: string) {
  const clean = query.toLowerCase().trim()
  if (!clean) return suggestions.flatMap(path => rows.filter(row => row.path === path))
  const words = clean.split(/\s+/).slice(0, 10)
  return rows.flatMap(row => {
    const title = row.title.toLowerCase()
    const label = row.label?.toLowerCase() ?? ''
    const area = row.group.toLowerCase()
    const text = row.text.toLowerCase()
    let score = title === clean || label === clean ? 100 : title.includes(clean) || label.includes(clean) ? 35 : 0
    for (const word of words) {
      if (title.includes(word) || label.includes(word)) score += 10
      else if (area.includes(word)) score += 4
      else if (text.includes(word) || row.path.includes(word)) score += 1
      else return []
    }
    return [{ score, row }]
  }).sort((a, b) => b.score - a.score).slice(0, 14).map(r => r.row)
}

let cached: SearchEntry[] | undefined

export function Search({ close }: { close: () => void }) {
  const [rows, setRows] = useState(cached)
  const [error, setError] = useState(false)
  const [query, setQuery] = useState('')
  const [active, setActive] = useState(0)
  const results = useRef<HTMLDivElement>(null)
  const hits = rows ? matches(rows, query) : []
  useEffect(() => {
    if (cached) return
    const controller = new AbortController()
    fetch('/search.json', { signal: controller.signal }).then(res => {
      if (!res.ok) throw new Error()
      return res.json()
    }).then(items => { cached = items; setRows(items) }).catch(() => {
      if (!controller.signal.aborted) setError(true)
    })
    return () => controller.abort()
  }, [])
  useEffect(() => {
    results.current?.children[active]?.scrollIntoView({ block: 'nearest' })
  }, [query, active])

  return <Modal label="Search documentation" close={close} variant="search-dialog">
    <div className="search-input flex items-center gap-3">
      <Magnifier size={21} />
      <input data-focus autoComplete="off" type="text" role="combobox" aria-autocomplete="list" aria-expanded
        aria-label="Search docs" aria-controls="matches" aria-activedescendant={hits.length ? 'hit-' + active : undefined}
        value={query} placeholder="Search docs, prompts, and scenes…" onChange={e => { setQuery(e.target.value); setActive(0) }}
        onKeyDown={e => {
          if (!hits.length) return
          if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
            e.preventDefault()
            setActive((active + (e.key === 'ArrowUp' ? -1 : 1) + hits.length) % hits.length)
          }
          if (e.key === 'Enter') { close(); window.location.assign(hits[active].path) }
        }} />
      <button type="button" onClick={close}><kbd>Esc</kbd><span className="sr-only"> to close search</span></button>
    </div>
    <div className="search-list">
      <p className="eyebrow" aria-live="polite">{error ? 'Search is unavailable. Try reloading.' : !rows ? 'Loading…' :
        !hits.length ? 'No matches. Try a different keyword.' : query.trim() ? 'Results' : 'Suggested pages'}</p>
      <div id="matches" ref={results} role="listbox" aria-label="Pages">
        {hits.map(({ path, title, group }, i) => {
          const Icon = group === 'AI prompts' ? Sparkles : group === 'Showcase' ? Film : FileText
          return <a key={path} href={path} role="option" id={'hit-' + i} aria-selected={i === active} tabIndex={-1}
            onClick={close} onPointerMove={() => setActive(i)} className="flex items-center gap-3">
            <Icon size={18} /><span className="min-w-0"><strong className="block truncate">{title}</strong><small className="block truncate">{group}</small></span>
            {active === i && <CornerDownLeft size={16} className="ml-auto" />}
          </a>
        })}
      </div>
    </div>
    <div className="search-help flex items-center gap-2"><ArrowUp size={14} /><ArrowDown size={14} /> Navigate <CornerDownLeft size={14} className="ml-3" /> Open</div>
  </Modal>
}

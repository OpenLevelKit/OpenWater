import { useEffect, useState, type MouseEvent } from 'react'
import { ArrowLeft, ArrowRight, ChevronRight, Copy, List, Check, FileText } from 'lucide-react'
import { guides, markdownURL, type Page } from './catalog'
import { copyText, MarkdownLink } from './ui'

function CopyPage({ page }: { page: Page }) {
  const [status, set] = useState<'idle' | 'copied' | 'manual'>('idle')
  useEffect(() => {
    if (status !== 'copied') return
    const timer = setTimeout(() => set('idle'), 2000)
    return () => clearTimeout(timer)
  }, [status])
  if (status === 'manual') return <MarkdownLink path={page.path} />
  return <button type="button" className="copy-page text-link" onClick={async () => {
    try {
      const response = await fetch(markdownURL(page.path))
      if (!response.ok) throw new Error()
      set(await copyText(await response.text()) ? 'copied' : 'manual')
    } catch { set('manual') }
  }} aria-live="polite">{status === 'copied' ? <><Check size={15} />Copied</> : <><Copy size={15} />Copy page</>}</button>
}

function Contents({ page }: { page: Page }) {
  const [active, setActive] = useState('')
  const headings = page.headings?.filter(h => h.level === 2) ?? []
  useEffect(() => {
    const nodes = Array.from(document.querySelectorAll<HTMLElement>('[data-guide] h2'))
    let raf = 0
    const refresh = () => {
      raf = 0
      setActive(nodes.findLast(h => h.getBoundingClientRect().top < 150)?.id ?? '')
    }
    const update = () => { if (!raf) raf = requestAnimationFrame(refresh) }
    refresh()
    window.addEventListener('scroll', update, { passive: true })
    return () => { cancelAnimationFrame(raf); window.removeEventListener('scroll', update) }
  }, [])
  return <aside className="page-contents">
    {headings.length > 0 && <nav aria-label="On this page">
      <h2 className="mb-4 flex items-center gap-2"><List size={15} />On this page</h2>
      {headings.map(h => <a key={h.id} className="toc-link" aria-current={h.id === active ? 'location' : undefined} href={'#' + h.id}>{h.label}</a>)}
    </nav>}
    <MarkdownLink path={page.path} />
  </aside>
}

async function copyCode(e: MouseEvent<HTMLElement>) {
  const button = (e.target as HTMLElement).closest<HTMLButtonElement>('[data-copy-code]')
  if (!button) return
  const code = button.closest('.code-block')!.querySelector('code')!
  const copied = await copyText(code.textContent ?? '')
  button.textContent = copied ? 'Copied' : 'Select and copy'
  if (!copied) window.getSelection()?.selectAllChildren(code)
  setTimeout(() => { button.textContent = 'Copy' }, 2000)
}

export function GuideView({ page, html }: { page: Page, html: string }) {
  const related = guides.filter(g => g.plugin.id === page.plugin)
  const index = related.findIndex(g => g.path === page.path)
  const guide = related[index]
  const prev = index === 0 ? { path: guide.plugin.path, label: 'Overview' } : related[index - 1]
  const next = related[index + 1]
  return <div className="guide-layout">
    <div className="guide-column min-w-0">
      <div className="guide-actions flex items-center justify-between gap-4">
        <nav aria-label="Breadcrumb" className="flex items-center gap-2">
          <a href={guide.plugin.path}>{guide.plugin.name}</a><ChevronRight size={14} /><span>{guide.group}</span>
        </nav>
        <CopyPage page={page} />
      </div>
      <article>
        <h1>{page.title}</h1>
        <div className="guide-prose" data-guide="" dangerouslySetInnerHTML={{ __html: html }} onClick={copyCode} />
      </article>
      <a className="text-link mt-9" href={markdownURL(page.path)}><FileText size={16} />Read as Markdown</a>
      <nav className="guide-pager grid grid-cols-2 gap-5" aria-label="Adjacent guides">
        <a href={prev.path}><small><ArrowLeft size={15} />Previous</small>{prev.label}</a>
        {next && <a className="text-right" href={next.path}><small className="justify-end">Next<ArrowRight size={15} /></small>{next.label}</a>}
      </nav>
    </div>
    <Contents page={page} />
  </div>
}

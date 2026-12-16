import { useEffect, useRef, useState, type ReactNode } from 'react'
import {
  Anchor, ArrowUpRight, AudioWaveform, BookOpen, Bot, Box, Boxes, Check, ChevronDown, ChevronsUpDown,
  CircleHelp, CodeXml, Combine, Download, Droplet, Droplets, Eye, FileText, Gauge, Image,
  Layers, ListChecks, Map, Menu, Moon, MountainSnow, Move3D, PanelLeft, Rocket, Route, Save,
  Scale, Search as Magnifier, Ship, Sparkles, Sun, SunMedium, Waves, WavesArrowDown, Waypoints, Wind, type LucideIcon,
} from 'lucide-react'
import { agents, groups, guideAt, guides, links, plugins, repository, runtime, type Page, type Plugin, type Site } from './catalog'
import { CloseButton, GitHubMark, Logo, Modal } from './ui'
import { featuredPrompts } from './prompts'
import { Search } from './Search'

const icons: Record<string, LucideIcon> = {
  installation: Download, quickstart: Rocket, 'agent-setup': Sparkles, automation: Box, shorelines: Waves,
  rivers: Route, waterfalls: WavesArrowDown, buoyancy: Anchor, wakes: Ship, breakers: Wind, containers: Move3D,
  outlets: Droplets, rendering: SunMedium, underwater: Droplet, caustics: Sun, transmission: Layers,
  'ray-tracing': Waypoints, portable: PanelLeft, ripples: AudioWaveform, queries: CodeXml,
  checkpoints: Save, numerics: Gauge, limitations: CircleHelp, 'visual-targets': Image, release: ListChecks,
  roadmap: Map, license: Scale, credits: MountainSnow, 'mcp-tools': Combine,
}

function Tabs({ page }: { page: Page }) {
  const section = page.kind === 'plugin' || page.kind === 'guide' ? '/docs/' :
    page.kind === 'comparison' ? '/showcase/' : page.path
  return <nav className="top-nav" aria-label="Main">
    {links.map(link => <a key={link.path} href={link.path} aria-current={link.path === section ? 'page' : undefined}>
      {link.path === '/prompts/' && <Sparkles size={15} />}{link.label}
    </a>)}
  </nav>
}

const sectionID = (title: string) => title.toLowerCase().replaceAll(' ', '-')

export function GuideDirectory() {
  return <>
    <nav className="group-jumps flex flex-wrap gap-3" aria-label="Guide sections">
      {groups.map(({ title }) => <a key={title} href={'#' + sectionID(title)}>{title}</a>)}
    </nav>
    {groups.map(({ title, guides }) => <section key={title} className="guide-group" aria-labelledby={sectionID(title)}>
      <h2 id={sectionID(title)}>{title}</h2>
      <div className="grid gap-4 md:grid-cols-2 xl:grid-cols-3">
        {guides.map(([slug, label, , summary]) => {
          const Icon = icons[slug] ?? FileText
          return <a key={slug} href={'/docs/' + slug + '/'}>
            <div className="flex items-center gap-3"><Icon className="accent" size={19} /><h3>{label}</h3><ArrowUpRight className="ml-auto muted" size={16} /></div>
            <p className="mt-3 text-sm muted">{summary}</p>
          </a>
        })}
      </div>
    </section>)}
  </>
}

export function PluginIcon({ plugin, size = 20 }: { plugin: Plugin, size?: number }) {
  const Icon = plugin === agents ? Bot : plugin === runtime ? Waves : Boxes
  return <span className={'plugin-icon ' + plugin.id}><Icon size={size} strokeWidth={2} /></span>
}

function Switcher({ site, plugin }: { site: Site, plugin: Plugin }) {
  const [open, setOpen] = useState(false)
  const box = useRef<HTMLDivElement>(null)
  const toggle = useRef<HTMLButtonElement>(null)
  useEffect(() => {
    if (!open) return
    const outside = (e: Event) => { if (!box.current?.contains(e.target as Node)) setOpen(false) }
    document.addEventListener('pointerdown', outside)
    document.addEventListener('focusin', outside)
    return () => {
      document.removeEventListener('pointerdown', outside)
      document.removeEventListener('focusin', outside)
    }
  }, [open])
  return <div className="switcher relative" ref={box} onKeyDown={e => {
    if (e.key === 'Escape' && open) { e.preventDefault(); setOpen(false); toggle.current?.focus() }
  }}>
    <button type="button" aria-expanded={open}
      className="plugin-picker flex w-full items-center gap-3 text-left" ref={toggle} onClick={() => setOpen(!open)}>
      <span className="sr-only">Switch plugin, current plugin</span>
      <PluginIcon plugin={plugin} size={22} />
      <span className="picker-text min-w-0"><strong>{plugin.name}</strong><span>v{site.versions[plugin.id]}</span></span>
      <ChevronsUpDown className="ml-auto" size={16} />
    </button>
    {open && <div className="switcher-menu">
      {plugins.map(item => <a key={item.id} href={item.path} className="flex items-center gap-2.5">
        <PluginIcon plugin={item} size={17} />{item.name}{item === plugin && <Check className="ml-auto accent" size={15} />}
      </a>)}
      <a href="/plugins/" className="flex items-center justify-between">All plugins <ArrowUpRight size={15} /></a>
    </div>}
  </div>
}

function Section({ title, children }: { title: string, children: ReactNode }) {
  const [expanded, setExpanded] = useState(true)
  return <div className="nav-section">
    <button className="nav-group flex w-full items-center justify-between" type="button"
      aria-expanded={expanded} onClick={() => setExpanded(!expanded)}>
      {title} <ChevronDown size={14} />
    </button>
    <div hidden={!expanded}>{children}</div>
  </div>
}

function Sidebar({ page, site }: { page: Page, site: Site }) {
  const plugin = plugins.find(p => page.plugin === p.id) ?? runtime
  const active = useRef<HTMLAnchorElement>(null)
  const nav = useRef<HTMLElement>(null)
  const currentGuide = guideAt(page.path)
  useEffect(() => {
    const item = active.current, area = nav.current
    if (item && area && item.getBoundingClientRect().bottom > area.getBoundingClientRect().bottom - 30) {
      area.scrollTop = item.getBoundingClientRect().top - area.getBoundingClientRect().top - area.clientHeight * .33
    }
  }, [])
  function link(url: string, label: string, Icon: LucideIcon) {
    const current = page.path === url
    return <a key={url} href={url} ref={current ? active : null} aria-current={current ? 'page' : undefined}
      className="side-link flex items-center gap-3"><Icon size={17} />{label}</a>
  }
  return <nav className="sidebar" ref={nav} aria-label="Plugin documentation">
    <Switcher site={site} plugin={plugin} />
    {plugin !== runtime ? <>
      <Section title="Getting started">
        {link(plugin.path, 'Overview', BookOpen)}
        {guides.filter(g => g.plugin === plugin).map(g => link(g.path, g.label, icons[g.slug] ?? FileText))}
        {link('/prompts/#' + featuredPrompts[plugin.id][0], 'Agent prompts', Bot)}
      </Section>
      <Section title="Runtime guides">
        {link('/', 'OpenWater', Waves)}
        {guides.filter(g => ['automation', 'queries', 'checkpoints', 'buoyancy'].includes(g.slug)).map(g => link(g.path, g.label, icons[g.slug]))}
      </Section>
    </> : groups.map((group, i) =>
      <Section key={group.title} title={group.title}>
        {i === 0 && link('/', 'Overview', BookOpen)}
        {group.guides.map(([slug, label]) => link(`/docs/${slug}/`, label, icons[slug] ?? FileText))}
      </Section>)}
    {currentGuide && <a className="back-top" href="#main">Back to top ↑</a>}
  </nav>
}

function ThemeButton() {
  return <button className="icon-button theme-switch" type="button" title="Toggle color theme" aria-label="Toggle color theme" onClick={() => {
    const root = document.documentElement
    const theme = root.dataset.theme === 'light' ? 'dark' : 'light'
    root.dataset.theme = theme
    try { localStorage.setItem('olk-theme', theme) } catch { /* The theme still works without storage. */ }
  }}><Sun size={19} className="sun" /><Moon size={19} className="moon" /></button>
}

export function Layout({ page, site, children }: { page: Page, site: Site, children: ReactNode }) {
  const [dialog, setDialog] = useState<'search' | 'menu' | null>(null)
  const close = () => setDialog(null)
  const docs = page.kind === 'guide' || page.kind === 'plugin'
  const [apple, setApple] = useState(false)
  useEffect(() => {
    setApple(/Mac|iPhone|iPad/.test(navigator.platform))
    function onKey(e: KeyboardEvent) {
      const input = (e.target as HTMLElement).closest('input, textarea, [contenteditable]')
      if (((e.key.toLowerCase() === 'k' && (e.metaKey || e.ctrlKey)) || (e.key === '/' && !input && !e.altKey)) && !document.querySelector('dialog[open]')) {
        e.preventDefault()
        setDialog('search')
      }
    }
    window.addEventListener('keydown', onKey)
    return () => window.removeEventListener('keydown', onKey)
  }, [])
  return <>
    <a href="#main" className="skip-link">Skip to content</a>
    <header className="topbar">
      <div className="topbar-inner flex h-full items-center">
        <button className="icon-button mobile-menu" type="button" aria-label="Open menu" onClick={() => setDialog('menu')}><Menu size={22} /></button>
        <Logo />
        <Tabs page={page} />
        <div className="top-actions ml-auto flex items-center">
          <button className="search-toggle flex items-center gap-2.5" aria-keyshortcuts="Control+k Meta+k /" type="button" onClick={() => setDialog('search')}>
            <Magnifier size={17} /><span className="max-[661px]:sr-only">Search docs...</span><kbd>{apple ? '⌘ K' : 'Ctrl K'}</kbd>
          </button>
          <span className="top-separator" aria-hidden="true" />
          <a className="icon-button github-link" href={site.publicRepo ? repository : '/source/'} title="OpenWater on GitHub" aria-label="GitHub source access"><GitHubMark /></a>
          <ThemeButton />
        </div>
      </div>
    </header>
    <div className={docs ? 'frame with-nav' : 'frame'}>
      {docs && <Sidebar page={page} site={site} />}
      <div className="min-w-0">
        <main id="main" tabIndex={-1}>{children}</main>
        <footer className="footer flex flex-wrap items-center justify-between gap-4">
          <span>Free for personal and commercial use · <a href="/docs/license/">MIT license</a></span>
          <nav aria-label="Resources" className="flex flex-wrap items-center gap-x-5 gap-y-2">
            <a href="/docs/credits/">Credits</a><a href="/llms.txt">llms.txt</a><a href="/source/">Source</a>
          </nav>
        </footer>
      </div>
    </div>
    {dialog === 'search' && <Search close={close} />}
    {dialog === 'menu' && <Modal label="Navigation" close={close} variant="nav-drawer">
      <div className="drawer-head flex items-center justify-between"><Logo /><CloseButton onClick={close} /></div>
      <Tabs page={page} />
      <Sidebar page={page} site={site} />
    </Modal>}
  </>
}

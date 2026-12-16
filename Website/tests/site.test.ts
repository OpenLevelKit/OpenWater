import assert from 'node:assert/strict'
import { existsSync, readdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { test } from 'node:test'
import { parse, type DefaultTreeAdapterMap } from 'parse5'
import { getContent, root, notFound } from '../scripts/content'
import { getOrigin, resources } from '../scripts/publishing'
import { render } from '../scripts/render'
import { renderGuide } from '../scripts/markdown'
import { toolReference } from '../scripts/toolset'
import { photoVariants } from '../scripts/photos'
import { guides, markdownURL, plugins, type Page } from '../src/catalog'
import { featuredPrompts, prompts } from '../src/prompts'
import { matches } from '../src/Search'

const base = 'https://docs.example.org'
const assets = { script: '/assets/client.js', stylesheet: '/assets/site.css' }
const content = getContent()
const machine = resources(content, base)

type Node = DefaultTreeAdapterMap['node']
type Element = DefaultTreeAdapterMap['element']
function* elements(node: Node): Generator<Element> {
  if ('tagName' in node) yield node
  if ('childNodes' in node) for (const child of node.childNodes) yield* elements(child)
}
const attr = (e: Element, name: string) => e.attrs.find(a => a.name === name)?.value
const text = (e: Element) => e.childNodes.map(c => 'value' in c ? c.value : '').join('')

function inspect(page: Page, html: string) {
  const tree = Array.from(elements(parse(html)))
  const by = (tag: string) => tree.filter(n => n.tagName === tag)
  const ids = tree.flatMap(n => attr(n, 'id') || [])
  assert.equal(new Set(ids).size, ids.length, 'duplicate ID ' + page.path)
  assert.equal(by('h1').length, 1, page.path)
  assert.equal(by('main').length, 1)
  assert.ok(by('meta').some(n => attr(n, 'name') === 'description' && attr(n, 'content') === page.description))
  const canonical = by('link').filter(n => attr(n, 'rel') === 'canonical')
  assert.deepEqual(canonical.map(n => attr(n, 'href')), [base + page.path])
  assert.ok(by('link').some(n => attr(n, 'rel') === 'alternate' && attr(n, 'href') === markdownURL(page.path)))
  assert.ok(by('meta').some(n => attr(n, 'property') === 'og:url' && attr(n, 'content') === base + page.path))
  assert.ok(by('meta').some(n => attr(n, 'name') === 'robots' && attr(n, 'content')!.startsWith('index,follow')))
  const structured = by('script').find(n => attr(n, 'type') === 'application/ld+json')!
  const graph = JSON.parse(text(structured))['@graph']
  assert.equal(graph[1].url, base + page.path)
  if (page.kind === 'plugin') assert.equal(graph[1].mainEntity.softwareVersion, content.site.versions[page.plugin!])
  if (page.kind === 'guide') {
    assert.equal(graph[1]['@type'], 'TechArticle')
    assert.equal(graph[1].about.name, plugins.find(p => p.id === page.plugin)!.name)
  }
  if (graph[1]['@type'] === 'CollectionPage') {
    const list = graph[1].mainEntity
    const urls = list.itemListElement.map((item: { url: string }) => item.url)
    const visibleLinks = by('a').map(a => new URL(attr(a, 'href')!, base + page.path).href)
    assert.equal(list.numberOfItems, new Set(urls).size)
    for (const url of urls) assert.ok(visibleLinks.includes(url) || ids.includes(new URL(url).hash.slice(1)), url)
  }
  for (const image of by('img')) {
    assert.notEqual(attr(image, 'alt'), undefined)
    assert.ok(Number(attr(image, 'width')) > 0 && Number(attr(image, 'height')) > 0, page.path)
  }
  const variants = by('source').flatMap(n => attr(n, 'srcset')?.split(', ').map(entry => entry.split(' ')[0]) ?? [])
  return { ids, title: text(by('title')[0]), links: [...variants, ...tree.flatMap(n => attr(n, 'href') || attr(n, 'src') || [])] }
}

test('every page has a unique title, static HTML, structured data and a working link graph', () => {
  const pages = new Map(content.articles.map(article => [
    article.page.path, inspect(article.page, render(article, content.site, base, assets)),
  ]))
  assert.equal(new Set([...pages.values()].map(p => p.title)).size, pages.size)
  const staticPaths = new Set([...machine.keys(), ...content.assets.keys(), ...photoVariants(content).keys(), '/logo.svg', ...Object.values(assets)])
  const failures = new Set<string>()
  function check(source: string, href: string) {
    const url = new URL(href, base + source)
    if (url.origin !== base) { assert.equal(url.protocol, 'https:', href); return }
    const { pathname, hash } = url
    if (staticPaths.has(pathname)) return
    const dest = pages.get(pathname)
    if (!dest || (hash && !dest.ids.includes(decodeURIComponent(hash.slice(1))))) failures.add(source + ' -> ' + href)
    if (url.searchParams.has('file')) {
      const file = url.searchParams.get('file')!
      if (!existsSync(resolve(root, file))) failures.add('unknown source file ' + file)
    }
  }
  for (const [path, page] of pages) for (const link of page.links) check(path, link)
  for (const [path, body] of machine) {
    if (!/(\.md|llms\.txt)$/.test(path)) continue
    for (const [, link] of body.matchAll(/\]\(([^)\s]+)\)/g)) check(path, link)
  }
  for (const s of content.search) check('/search.json', s.path)
  for (const p of prompts) check('/prompts/', p.guide)
  for (const t of content.toolIndex.tools) check('/mcp-tools.json', t.path)
  for (const scene of content.site.scenes) check('/showcase/', scene.clip)
  assert.deepEqual([...failures], [])
})

test('indexing and repository access are separate, explicit build settings', () => {
  assert.equal(getOrigin(), '')
  assert.equal(getOrigin(base + '/'), base)
  for (const value of ['http://example.org', base + '/nested/', base + '?override=1', base + '#hash', 'bad']) {
    assert.throws(() => getOrigin(value))
  }
  const preview = resources(content, '')
  assert.equal(preview.get('/robots.txt'), 'User-agent: *\nDisallow: /\n')
  assert.equal(preview.has('/sitemap.xml'), false)
  assert.ok(preview.get('/plugins.json')!.includes('"access":"private"'))
  for (const [page, origin] of [[content.articles[0], ''], [notFound, base]] as const) {
    const html = render(page, content.site, origin, assets)
    assert.match(html, /noindex,nofollow/)
    assert.doesNotMatch(html, /rel="canonical"/)
  }
  const shared = getContent(true)
  const sharedLinks = shared.articles.map(a => a.markdown).join('')
  assert.doesNotMatch(sharedLinks, /\/source\/\?file=/)
  assert.match(sharedLinks, /github\.com\/devnull9090\/OpenWater\/blob\/main\//)
  assert.ok(machine.get('/robots.txt')!.includes(base + '/sitemap.xml'))
  const entries = [...machine.get('/sitemap.xml')!.matchAll(/<loc>([^<]+)<\/loc>/g)].map(m => m[1])
  assert.deepEqual(entries, content.articles.map(a => base + a.page.path))
})

test('site covers the full documentation set and exposes working agent files', () => {
  const disk = readdirSync(resolve(root, 'Docs')).filter(n => n.endsWith('.md'))
  for (const name of disk) assert.ok(guides.some(g => g.file + '.md' === name), name)
  const all = machine.get('/llms-full.txt')!
  for (const { page } of content.articles) {
    assert.ok(machine.get('/llms.txt')!.includes(base + markdownURL(page.path)), page.path)
    assert.ok(all.includes(machine.get(markdownURL(page.path))!.trim()), page.path)
  }
  assert.ok(machine.get('/skills/openwater/SKILL.md')!.includes('OpenWaterAgents.OpenWaterToolset'))
  const feed = JSON.parse(machine.get('/prompts.json')!)
  assert.equal(feed.length, prompts.length)
  assert.equal(new Set(prompts.map(p => p.id)).size, prompts.length)
  for (const [i, prompt] of prompts.entries()) {
    assert.equal(feed[i].text, prompt.text)
    assert.ok(all.includes(prompt.text))
    assert.ok(plugins.some(p => p.id === prompt.plugin))
  }
  const owned = plugins.flatMap(plugin => [...plugin.guideSlugs])
  assert.equal(new Set(owned).size, owned.length, 'a guide must have exactly one owner')
  for (const slug of owned) assert.ok(guides.some(g => g.slug === slug), 'unknown guide ' + slug)
  for (const p of plugins) {
    assert.ok(content.site.versions[p.id])
    for (const path of [p.install, p.start]) {
      assert.ok(guides.some(g => g.path === path && g.plugin === p), p.name + ' needs a matching guide at ' + path)
    }
    assert.ok(featuredPrompts[p.id].length)
    for (const id of featuredPrompts[p.id]) assert.ok(prompts.some(item => item.id === id))
  }
  assert.equal(content.site.scenes.length, 10)
  assert.ok(content.articles.some(a => a.page.kind === 'comparison'))
})

test('search finds setup, in-page topics and real scenes', () => {
  const search = (q: string) => matches(content.search, q).map(r => r.path)
  assert.ok(search('installation').includes('/docs/installation/'))
  assert.ok(search('unreal mcp').some(path => path.endsWith('#unreal-mcp')))
  assert.equal(search('SetWaterOptics')[0], '/docs/mcp-tools/#setwateroptics')
  assert.equal(search('AI agent setup')[0], '/docs/agent-setup/')
  assert.equal(search('Rivers & oceans')[0], '/docs/rivers/')
  assert.ok(search('Fern Falls').includes('/showcase/#falls'))
  assert.deepEqual(search('no-such-unmatched-query'), [])
})

test('MCP index matches Unreal access modes and fails on missing tools', () => {
  const { tools, toolset_name, discovery } = JSON.parse(machine.get('/mcp-tools.json')!)
  assert.deepEqual(discovery, { toolset_names: [toolset_name], include_schemas: true })
  const byName = new Map(tools.map((t: { name: string, access: string }) => [t.name, t.access]))
  assert.equal(byName.size, tools.length)
  assert.equal(byName.get('ListWater'), 'Read')
  assert.equal(byName.get('CreateWater'), 'Write')
  const docs = '| Tool | Behavior |\n| --- | --- |\n| ListWater | List domains |\n\n'
  const header = 'UFUNCTION(meta=(AICallable,AIAccessMode="Read"))\nstatic TArray<FWaterReport> ListWater();'
  assert.equal(toolReference(header, docs).index.tools[0].access, 'Read')
  assert.throws(() => toolReference(header, docs.replace('ListWater', 'UnknownTool')))
  assert.throws(() => toolReference(header + '\n' + header.replace('ListWater', 'MissingTool'), docs))
})

test('guides cannot add raw executable HTML, linked local files or unreviewed external images', () => {
  const content = renderGuide('# Example\n\n<script>alert(1)</script>\n\n## Test\n\n## Test', false)
  assert.doesNotMatch(content.html, /<script>/)
  assert.deepEqual(content.headings.map(h => h.id), ['test', 'test-1'])
  for (const link of ['[file](../../outside)', '![remote](https://example.org/image.png)', '[link](javascript:invalid)']) {
    assert.throws(() => renderGuide('# Page\n\n' + link, false))
  }
})

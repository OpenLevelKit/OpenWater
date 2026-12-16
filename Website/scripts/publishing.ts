import { escapeUTF8 as escape } from 'entities'
import { brand, engine, guides, markdownURL, plugins, repository, type Page, type Site } from '../src/catalog.ts'
import { prompts } from '../src/prompts.ts'
import { agentSkill, license, type Content } from './content.ts'
import { resolveLink } from './markdown.ts'

export function getOrigin(value = '') {
  if (!value) return ''
  const url = new URL(value)
  if (url.protocol !== 'https:' || url.pathname !== '/' || url.search || url.hash || url.username || url.password) {
    throw new Error('SITE_URL must be an HTTPS origin without a path, credentials or query string.')
  }
  return url.origin
}

export const json = (value: unknown) => JSON.stringify(value).replaceAll('<', '\\u003c')
const absolute = (text: string, origin: string) => text.replace(/\]\(\/(?!\/)/g, `](${origin}/`)

export function resources({ articles, site, search, toolIndex }: Content, origin: string) {
  const files = new Map<string, string>()
  const pluginCatalog = plugins.map(p => ({
    name: p.name, version: site.versions[p.id], description: p.summary, engine,
    module: p.role, status: p.status, license: 'MIT', url: origin + p.path, installation: origin + p.install,
    source: repository, access: site.publicRepo ? 'public' : 'private',
  }))
  files.set('/plugins.json', json(pluginCatalog))
  files.set('/mcp-tools.json', json({
    ...toolIndex, tools: toolIndex.tools.map(({ path, ...tool }) => ({ ...tool, url: origin + path })),
  }))
  files.set('/prompts.json', json(prompts.map(p => ({ ...p, guide: origin + p.guide, url: origin + '/prompts/#' + p.id }))))
  files.set('/search.json', json(search))
  files.set('/license.txt', license)
  files.set('/robots.txt', origin ? `User-agent: *\nAllow: /\n\nSitemap: ${origin}/sitemap.xml\n` : 'User-agent: *\nDisallow: /\n')
  if (origin) {
    files.set('/sitemap.xml', `<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n${articles.map(({ page }) => `  <url><loc>${escape(origin + page.path)}</loc></url>`).join('\n')}\n</urlset>\n`)
  }

  const skill = agentSkill.replace(/\]\(\.\.\/\.\.\/\.\.\/([^)]+)\)/g, (_, path: string) => {
    const link = path.startsWith('Docs/') ? path.slice(5) : '../' + path
    return '](' + resolveLink(link, site.publicRepo) + ')'
  })
  files.set('/skills/openwater/SKILL.md', absolute(skill, origin))
  const index = [
    '# ' + brand, '',
    `> Free MIT-licensed plugins for ${engine}. Personal and commercial use are free. Donations and sponsorship are optional. ${site.publicRepo ? 'The source is public.' : 'The repository is private during development. Source access is required to build the plugins.'}`,
    '', '## Start here', '',
    '- [Plugin catalog](/plugins.json) — version, module type, license and access',
    '- [Agent prompts](/prompts.json) — tasks and prerequisites',
    '- [Unreal MCP tool index](/mcp-tools.json) — tool names, access modes and discovery arguments',
    '- [OpenWater agent skill](/skills/openwater/SKILL.md) — Unreal MCP and validation instructions',
    '- [Combined documentation](/llms-full.txt)', '',
  ]
  const all: string[] = [absolute(index.join('\n'), origin)]
  for (const kind of ['plugin', 'catalog', 'directory', 'source', 'prompts', 'guide', 'showcase', 'comparison']) {
    const items = articles.filter(a => a.page.kind === kind)
    if (kind === 'guide') index.push('', '## Guides', '')
    if (kind === 'showcase') index.push('', '## Examples and comparisons', '')
    for (const { markdown, page } of items) {
      const path = markdownURL(page.path)
      const document = absolute(markdown.trim() + '\n', origin)
      files.set(path, document)
      index.push(`- [${page.title}](${path}) — ${page.description}`)
      all.push(document)
    }
  }
  files.set('/llms.txt', absolute(index.join('\n') + '\n', origin))
  files.set('/llms-full.txt', all.join('\n---\n\n'))
  return files
}

export function documentTitle(page: Page) {
  const owner = plugins.find(p => p.id === page.plugin)
  const titles: Partial<Record<Page['kind'], string>> = {
    plugin: `${page.title} for ${engine}`,
    catalog: `Free ${engine} plugins`,
    directory: `${engine} plugin documentation`,
    prompts: 'AI prompts for OpenWater and Unreal MCP',
    showcase: 'WaterLab showcase · OpenWater scenes in Unreal Engine',
    source: 'Get the OpenWater source and WaterLab project',
    guide: owner && !page.title.includes(owner.name) ? `${page.title} · ${owner.name}` : page.title,
    comparison: `${page.title} · OpenWater comparison`,
  }
  return `${titles[page.kind] ?? page.title} | ${brand}`
}

export function structuredData(page: Page, site: Site, origin: string) {
  const plugin = plugins.find(p => p.id === page.plugin)
  const url = origin + page.path
  const main: Record<string, unknown> = {
    '@type': page.kind === 'guide' ? 'TechArticle' : ['catalog','directory','prompts','showcase'].includes(page.kind) ? 'CollectionPage' : 'WebPage',
    '@id': url + '#page', url, name: page.title, description: page.description, inLanguage: 'en',
    isPartOf: { '@id': origin + '/#website' }, image: origin + (page.image ?? site.scenes[0].image),
  }
  if (page.kind === 'guide') {
    main.headline = page.title
    main.articleSection = guides.find(g => g.path === page.path)?.group
    if (plugin) main.about = { '@type': 'SoftwareApplication', '@id': origin + plugin.path + '#plugin', name: plugin.name }
  }
  if (page.kind === 'plugin' && plugin) main.mainEntity = {
    '@type': 'SoftwareApplication', '@id': url + '#plugin', name: plugin.name, url, description: plugin.summary,
    applicationCategory: 'DeveloperApplication', applicationSuite: brand, softwareVersion: site.versions[plugin.id],
    softwareRequirements: engine, license: 'https://opensource.org/license/mit', isAccessibleForFree: true,
    offers: { '@type': 'Offer', price: 0, priceCurrency: 'USD' },
  }
  const list = page.kind === 'catalog' ? plugins
    : page.kind === 'directory' ? guides.map(g => ({ name: g.label, path: g.path }))
    : page.kind === 'prompts' ? prompts.map(p => ({ name: p.title, path: '/prompts/#' + p.id }))
    : page.kind === 'showcase' ? site.scenes.map(s => ({ name: s.title, path: '/showcase/#' + s.key }))
    : undefined
  if (list) main.mainEntity = {
    '@type': 'ItemList', numberOfItems: list.length,
    itemListElement: list.map((item, i) => ({ '@type': 'ListItem', position: i + 1, name: item.name, url: origin + item.path })),
  }
  const crumbs = [[brand, '/']]
  if (page.kind === 'guide') {
    crumbs.push(['Documentation', '/docs/'])
    if (plugin && plugin.path !== '/') crumbs.push([plugin.name, plugin.path])
  }
  if (page.kind === 'comparison') crumbs.push(['Showcase', '/showcase/'])
  if (page.kind === 'plugin' && page.path !== '/') crumbs.push(['Plugins', '/plugins/'])
  if (page.path !== '/') crumbs.push([page.title, page.path])
  return {
    '@context': 'https://schema.org',
    '@graph': [
      { '@type': 'WebSite', '@id': origin + '/#website', name: brand, url: origin + '/', inLanguage: 'en' },
      main,
      ...(crumbs.length > 1 ? [{ '@type': 'BreadcrumbList', itemListElement: crumbs.map(([name, path], i) => ({
        '@type': 'ListItem', position: i + 1, name, item: origin + path,
      })) }] : []),
    ],
  }
}

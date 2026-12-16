import { readFileSync } from 'node:fs'
import { basename, resolve } from 'node:path'
import { brand, engine, groups, guides, guideByFile, mediaURL, plugins, repository, type Comparison, type Page, type Scene, type SearchEntry, type Site } from '../src/catalog.ts'
import { prompts } from '../src/prompts.ts'
import { plain, renderGuide } from './markdown.ts'
import { dimensions, mediaPath } from './photos.ts'
import { toolReference } from './toolset.ts'

export const root = resolve(import.meta.dirname, '../..')
const read = (name: string) => readFileSync(resolve(root, name), 'utf8')
export const license = read('LICENSE')
export const agentSkill = read('.agents/skills/openwater/SKILL.md')
export const descriptor = (folder: string) => JSON.parse(read(`Plugins/${folder}/${folder}.uplugin`))

function readScenes(): Scene[] {
  // Same manifest used by Tools/gallery.py. Export only web-facing fields.
  const block = read('Docs/gallery.html').match(/^const scenes = (\[.*?^\])\r?$/ms)
  if (!block) throw new Error('Missing gallery manifest')
  type SceneSource = Omit<Scene, 'image' | 'width' | 'height'> & { still: string }
  return JSON.parse(block[1]).map(({ key, title, tag, text, still, clip, guide }: SceneSource) => ({
    key, title, tag, text, image: mediaURL(still + '.jpg'), clip: mediaURL(clip + '-motion.webp'),
    guide: guideByFile.get(guide)!.path, ...dimensions(mediaURL(still + '.jpg')),
  }))
}

function readComparisons(): Comparison[] {
  const block = read('Tools/compare.html').match(/<script id="examples" type="application\/json">(.*?)<\/script>/s)
  if (!block) throw new Error('Missing comparison manifest')
  const extra = ['bed', 'shelf', 'normals', 'traced', 'mobile'] as const
  type Example = { key: string, title: string, description: string, modes: Record<string, string>, file: string, label: string }
    & Partial<Record<(typeof extra)[number], { original: string, revised: string }>>
  const views: Example[] = JSON.parse(block[1]).views
  const image = (file: string, label: string) => {
    const src = mediaURL(basename(file) + '.png')
    return { src, label, ...dimensions(src) }
  }
  return views.flatMap(view => {
    const { key, title, label, description, modes, file } = view
    const path = `/showcase/compare/${key}/`
    const images = [image(file, label), ...Object.entries(modes).map(([src, name]) => image(src, name))]
    return [{ path, title, description, images }, ...extra.flatMap(mode => {
      const pair = view[mode]
      if (!pair) return []
      return [{ path: `${path}${mode}/`, title: `${title} · ${mode}`, description,
        images: [image(pair.revised, 'Revised'), image(pair.original, 'Original')] }]
    })]
  })
}

export interface Article {
  page: Page
  markdown: string
  html?: string
}

export function getContent(publicRepo = false) {
  const versions = Object.fromEntries(plugins.map(p => {
    const data = descriptor(p.folder)
    const module = data.Modules.find((item: { Name: string }) => item.Name === p.folder)
    const status = data.IsExperimentalVersion ? 'Experimental' : data.IsBetaVersion ? 'Beta' : 'Stable'
    if (!data.VersionName || data.FriendlyName !== p.name || module?.Type !== p.role || status !== p.status) {
      throw new Error('Update plugin catalog to match ' + p.folder + '.uplugin')
    }
    return [p.id, data.VersionName]
  })) as Site['versions']
  const scenes = readScenes()
  const tools = toolReference(read('Plugins/OpenWaterAgents/Source/OpenWaterAgents/Private/OpenWaterToolset.h'), read('Docs/Automation.md'))
  const site = { versions, publicRepo, scenes }
  const articles: Article[] = []
  const search: SearchEntry[] = []
  const media = new Set<string>()
  const register = (page: Page, markdown: string, html?: string) => {
    if (articles.some(a => a.page.path === page.path) || !/^\/([a-z0-9-]+\/)*$/.test(page.path)) throw new Error('Duplicate or invalid page path')
    articles.push({ page, markdown, html })
    const guide = guides.find(g => g.path === page.path)
    const sections = html?.split(/<h[2-6] id="[^"]+">/)
    search.push({ path: page.path, title: page.title, group: guide?.group ?? brand, label: guide?.label,
      text: [page.description, plain(sections?.[0] ?? '')].join(' ').trim() })
    if (sections) {
      page.headings?.forEach(({ label, id }, i) => {
        search.push({ title: label, group: page.title, path: page.path + '#' + id, text: plain(sections[i + 1]) })
      })
    }
  }
  const pluginList = plugins.map(p => `- [${p.name}](${p.path}) — ${p.summary}`).join('\n')
  for (const plugin of plugins) {
    const image = scenes.find(s => s.key === plugin.shot)!.image
    const { name, path, role, status, summary, start, install } = plugin
    register({ path, title: name, description: summary, kind: 'plugin', plugin: plugin.id, image },
      `# ${name} for ${engine}\n\n${summary}\n\n${role} plugin · ${status} · ${versions[plugin.id]}\n\nFree for personal and commercial use under [MIT](/docs/license/). Sponsorship is optional.\n\n- [Install](${install})\n- [Get started](${start})\n- [Agent prompts](/prompts/)\n- [Showcase](/showcase/)\n- [Limitations](/docs/limitations/)\n\n## Plugins\n\n${pluginList}\n\n## Documentation\n\n${guides.map(g => `- [${g.label}](${g.path}) — ${g.description}`).join('\n')}`)
  }
  const other = (kind: Page['kind'], path: string, title: string, description: string, body: string) =>
    register({ kind, path, title, description }, `# ${title}\n\n${description}\n\n${body}`)
  other('catalog', '/plugins/', 'Plugins', 'Free, MIT-licensed plugins for Unreal Engine 5.9, with optional sponsorship and no revenue threshold.', pluginList)
  other('directory', '/docs/', 'Documentation', 'Install OpenWater, run a water scene or connect an agent. Browse the guides for simulation, rendering and Unreal MCP.',
    groups.map(group => '## ' + group.title + '\n\n' + group.guides.map(([slug, label, , summary]) =>
      `- [${label}](/docs/${slug}/) — ${summary}`).join('\n')).join('\n\n'))
  other('prompts', '/prompts/', 'AI prompts', 'Copy a task into your coding agent to install OpenWater, run a demo or work with water through Unreal MCP.',
    prompts.map(p => `## ${p.title}\n\nRequires ${p.requires}.\n\n${p.text}\n\n[Read the guide](${p.guide})`).join('\n\n'))
  for (const p of prompts) search.push({ title: p.title, group: 'AI prompts', path: '/prompts/#' + p.id, text: p.text })
  other('showcase', '/showcase/', 'WaterLab showcase', 'Explore ten in-engine scenes from the WaterLab sample project. Open a preview or follow the guide to try it yourself.',
    scenes.map(s => `## ${s.title}\n\n${s.text}\n\n[Motion preview](${s.clip}) · [Scene guide](${s.guide})`).join('\n\n'))
  for (const s of scenes) {
    search.push({ title: s.title, group: 'Showcase', path: '/showcase/#' + s.key, text: s.text })
    media.add(s.image)
    media.add(s.clip)
  }
  other('source', '/source/', 'Get the source',
    publicRepo ? 'Clone the OpenWater repository to get the plugins, WaterLab sample project, tests and build tools.' :
      'The OpenWater repository is private during development. You need repository access or a copy of the source to follow the build steps.',
    `[OpenWater on GitHub](${repository})\n\n[Install the plugin](/docs/installation/) · [MIT license](/docs/license/)`)
  for (const compare of readComparisons()) {
    const { path, title, description, images } = compare
    images.forEach(img => media.add(img.src))
    register({ path, title, description, image: images[0].src, kind: 'comparison', compare },
      `# ${title}\n\n${description}\n\n${images.map(i => `- [${i.label}](${i.src})`).join('\n')}\n\n[Surface artifacts](/docs/ripples/)`)
  }
  const generated = new Map([['MCPTools', tools.markdown], ['Automation', tools.shortened]])
  for (const g of guides) {
    const isSiteGuide = g.group === 'Getting started'
    const source = generated.get(g.file) ?? read(`${isSiteGuide ? 'Website/guides' : 'Docs'}/${g.file}.md`)
    const { title, html, headings, markdown } = renderGuide(source, publicRepo)
    const images = [...html.matchAll(/(?:src|href)="(\/media\/[^"]+)"/g)].map(match => match[1])
    images.forEach(image => media.add(image))
    register({ kind: 'guide', path: g.path, title, headings, description: g.description,
      image: images.find(i => !i.endsWith('.webp')), plugin: g.plugin.id }, markdown, html)
  }

  const assets = new Map<string, string>()
  for (const url of media) assets.set(url, mediaPath(url))
  return { articles, site, assets, search, toolIndex: tools.index }
}

export type Content = ReturnType<typeof getContent>
export const notFound: Article = { page: { path: '/404/', kind: '404', title: 'Page not found', description: 'Search the documentation or return to the OpenWater overview.' }, markdown: '' }

import { copyFileSync, mkdirSync, readFileSync, readdirSync, unlinkSync, writeFileSync } from 'node:fs'
import { dirname, resolve, sep } from 'node:path'
import { getContent, notFound } from './content'
import { getOrigin, resources } from './publishing'
import { render } from './render'
import { photoVariants } from './photos'

const out = resolve('dist')
const origin = getOrigin(process.env.SITE_URL)
const content = getContent(process.env.PUBLIC_REPOSITORY === 'true')
const manifest = resolve(out, '.vite/manifest.json')
const entry = JSON.parse(readFileSync(manifest, 'utf8'))['src/client.tsx']
const font = readdirSync(resolve(out, 'assets')).find(name => name.startsWith('geist-latin-wght-'))
const assets = { script: '/' + entry.file, stylesheet: '/' + entry.css[0], font: font && '/assets/' + font }

function target(url: string) {
  const file = resolve(out, '.' + url)
  if (!file.startsWith(out + sep)) throw new Error('Unexpected output path')
  mkdirSync(dirname(file), { recursive: true })
  return file
}
function write(url: string, body: string) {
  writeFileSync(target(url), body, { flag: 'wx' })
}

for (const a of content.articles) write(a.page.path + 'index.html', render(a, content.site, origin, assets))
write('/404.html', render(notFound, content.site, origin, assets))
for (const [url, body] of resources(content, origin)) write(url, body)
for (const [url, src] of content.assets) copyFileSync(src, target(url))
// Bound memory on shared build runners. Never transcode comparison references.
const photos = [...photoVariants(content)]
for (let i = 0; i < photos.length; i += 3) {
  await Promise.all(photos.slice(i, i + 3).map(async ([url, encode]) => {
    writeFileSync(target(url), await encode(), { flag: 'wx' })
  }))
}
for (const name of ['geist', 'jetbrains-mono']) {
  copyFileSync(`node_modules/@fontsource-variable/${name}/LICENSE`, target(`/licenses/${name}.txt`))
}
unlinkSync(manifest)
console.log(`${content.articles.length} static pages, ${content.assets.size} media files. ${origin || 'Private preview. Set SITE_URL to enable indexing.'}`)

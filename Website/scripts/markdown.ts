import { posix } from 'node:path'
import { Marked } from 'marked'
import { decodeHTML, escapeUTF8 as escapeHTML } from 'entities'
import GithubSlugger from 'github-slugger'
import { guideByFile, mediaURL, repository, type Heading } from '../src/catalog.ts'
import { photoSources } from '../src/photos.ts'
import { dimensions, mediaPattern } from './photos.ts'

export const plain = (html: string) => decodeHTML(html.replace(/<[^>]*>/g, ' ')).replace(/\s+/g, ' ').trim()

export function resolveLink(href: string, publicRepo: boolean) {
  if (/^(?:https?:\/\/|#|\/(?!\/))/.test(href)) return href
  const [file, hash] = href.split('#')
  if (file === '../Tools/compare.html') return hash ? `/showcase/compare/${hash}/` : '/showcase/compare/ledge/'
  if (file === 'gallery.html') return '/showcase/' + (hash ? '#' + hash : '')
  if (file === '../LICENSE') return '/license.txt'
  if (mediaPattern.test(file)) return mediaURL(file)
  if (file.endsWith('.md')) {
    const target = guideByFile.get(file.slice(0, -3))
    if (!target) throw new Error(`Unknown guide: ${href}`)
    return target.path + (hash ? '#' + hash : '')
  }
  if (!file.startsWith('../')) throw new Error(`Unsupported link: ${href}`)
  const path = posix.normalize(decodeURIComponent(file.slice(3)))
  if (!/^[.\w/-][\w./ -]*$/.test(path) || path.includes('..') || path.startsWith('/')) throw new Error('Invalid project link')
  return publicRepo ? `${repository}/blob/main/${encodeURI(path)}` : `/source/?file=${encodeURIComponent(path)}`
}

// Repository-authored Markdown only. Do not forward raw HTML or executable URLs.
export function renderGuide(source: string, publicRepo: boolean) {
  const slugger = new GithubSlugger()
  const headings: Heading[] = []
  const markdown = source.replace(/\r\n/g, '\n').replace(/(\[[^\]\n]*\]\()([^\s)]+)\)/g, (_, open, href) =>
    open + resolveLink(href, publicRepo) + ')')
  const [titleLine, ...body] = markdown.split('\n')
  if (!titleLine.startsWith('# ')) throw new Error('Missing guide title')
  let firstImage = true
  const parser = new Marked({
    gfm: true,
    walkTokens(token) {
      if (token.type === 'image' && !/^\/media\/[a-z0-9-]+\.(jpg|png|webp)$/.test(token.href)) throw new Error('Unexpected image')
      if (token.type === 'link' && !/^(?:https?:\/\/|#|\/(?!\/))/.test(token.href)) throw new Error('Unexpected Markdown link')
    },
    renderer: {
      html({ text }) { return escapeHTML(text) },
      heading({ tokens, depth }) {
        const html = this.parser.parseInline(tokens)
        const label = plain(html)
        const id = slugger.slug(decodeHTML(html.replace(/<[^>]*>/g, '')))
        headings.push({ id, label, level: depth })
        return `<h${depth} id="${id}"><a href="#${id}">${html}</a></h${depth}>`
      },
      code({ text, lang }) {
        return `<div class="code-block"><div><span>${escapeHTML(lang || 'code')}</span><button type="button" data-copy-code>Copy</button></div><pre tabindex="0"><code>${escapeHTML(text)}</code></pre></div>`
      },
      image({ href, text }) {
        const { width, height } = dimensions(href)
        const priority = firstImage && !headings.length ? 'loading="eager" fetchpriority="high"' : 'loading="lazy"'
        firstImage = false
        const img = `<img alt="${escapeHTML(decodeHTML(text))}" width="${width}" height="${height}" ${priority} decoding="async" src="${escapeHTML(href)}">`
        const sources = href.endsWith('.jpg') && photoSources(href, width)
        if (!sources) return img
        const sizes = '(max-width: 990px) 92vw, (max-width: 1190px) 72vw, min(55vw, 890px)'
        return `<picture><source type="image/avif" srcset="${sources}" sizes="${sizes}">${img}</picture>`
      },
    },
  })
  let table = 0
  const html = parser.parse(body.join('\n'), { async: false })
    .replaceAll('<table>', () => `<div class="table-scroll" tabindex="0" role="region" aria-label="Data table ${++table}"><table>`)
    .replaceAll('</table>', '</table></div>')
  return { title: titleLine.slice(2), html, headings, markdown }
}

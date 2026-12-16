import { renderToString } from 'react-dom/server'
import { escapeUTF8 as escape } from 'entities'
import { App } from '../src/App'
import { brand, markdownURL, type Site } from '../src/catalog'
import type { Article } from './content'
import { documentTitle, json, structuredData } from './publishing'

export interface Assets { script: string, stylesheet: string, font?: string }

export function render({ page, html }: Article, site: Site, origin: string, assets: Assets) {
  const url = escape(origin + page.path)
  const title = escape(documentTitle(page))
  const description = escape(page.description)
  const indexable = origin && page.kind !== '404'
  const preview = origin + (page.image ?? site.scenes[0].image)
  const content = renderToString(<App page={page} site={site} article={html} />)
  return `<!doctype html>
<html lang="en" data-theme="dark">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title}</title>
<meta name="description" content="${description}">
<meta name="theme-color" content="#0b0e12">
<link rel="icon" type="image/svg+xml" href="/logo.svg">
${indexable ? `<link rel="canonical" href="${url}">
<meta name="robots" content="index,follow,max-image-preview:large">
<meta property="og:url" content="${url}">
<meta property="og:image" content="${escape(preview)}">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:image" content="${escape(preview)}">
<script type="application/ld+json">${json(structuredData(page, site, origin))}</script>` : '<meta name="robots" content="noindex,nofollow">'}
<meta property="og:type" content="${page.kind === 'guide' ? 'article' : 'website'}">
<meta property="og:title" content="${title}">
<meta property="og:site_name" content="${brand}">
<meta property="og:description" content="${description}">
${page.kind === '404' ? '' : `<link rel="alternate" type="text/markdown" href="${markdownURL(page.path)}" title="Read as Markdown">`}
${assets.font ? `<link rel="preload" as="font" href="${assets.font}" type="font/woff2" crossorigin>` : ''}
<script>try{if(localStorage.getItem('olk-theme')==='light')document.documentElement.dataset.theme='light'}catch{}</script>
<link rel="stylesheet" href="${assets.stylesheet}">
</head>
<body>
<div id="root">${content}</div>
<script type="application/json" id="page-data">${json({ site, page })}</script>
<script type="module" src="${assets.script}"></script>
</body>
</html>`
}

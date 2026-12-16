import { createReadStream, existsSync, readFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'
import tailwind from '@tailwindcss/vite'
import { getContent, notFound, type Content } from './scripts/content.ts'
import { resources } from './scripts/publishing.ts'
import { photoVariants } from './scripts/photos.ts'

const mime: Record<string, string> = {
  jpg: 'image/jpeg', png: 'image/png', webp: 'image/webp',
  md: 'text/markdown; charset=utf-8', json: 'application/json; charset=utf-8',
}

export default defineConfig(({ command, isPreview }) => ({
  appType: command === 'serve' && !isPreview ? 'custom' : 'mpa',
  preview: { host: '127.0.0.1', port: 4173 },
  plugins: [react(), tailwind(), {
    name: 'plugin-guides',
    // Match a directory-index host. Vite's MPA preview otherwise serves a blank
    // 404 for both missing guides and valid deep links without a trailing slash.
    configurePreviewServer(server) {
      const out = resolve(server.config.root, server.config.build.outDir)
      server.middlewares.use((req, res, next) => {
        if (req.method !== 'GET' && req.method !== 'HEAD') return next()
        const { pathname, search } = new URL(req.url ?? '/', 'http://localhost')
        if (!/^\/(?:[a-z0-9-]+\/)*[a-z0-9-]+\/?$/.test(pathname)) return next()
        if (!existsSync(resolve(out, '.' + pathname, 'index.html'))) {
          res.writeHead(404, { 'Content-Type': 'text/html; charset=utf-8' })
          res.end(readFileSync(resolve(out, '404.html')))
        } else if (!pathname.endsWith('/')) {
          res.writeHead(308, { Location: pathname + '/' + search })
          res.end()
        } else next()
      })
    },
    configureServer(server) {
      let content: Content | undefined
      let files: Map<string, string>
      let photos: ReturnType<typeof photoVariants>
      server.watcher.add([resolve('../Docs'), resolve('../Plugins/OpenWater/OpenWater.uplugin'),
        resolve('../Plugins/OpenWaterAgents/OpenWaterAgents.uplugin'),
        resolve('../Plugins/OpenWaterAgents/Source/OpenWaterAgents/Private/OpenWaterToolset.h')])
      server.watcher.on('change', file => {
        if (/\.(?:md|html|uplugin|ts|h)$/.test(file)) {
          content = undefined
          if (/\.(?:md|html|uplugin|h)$/.test(file)) server.ws.send({ type: 'full-reload' })
        }
      })
      return () => server.middlewares.use(async (req, res, next) => {
        try {
          const { pathname } = new URL(req.url ?? '/', 'http://localhost')
          if (!content) {
            content = getContent(process.env.PUBLIC_REPOSITORY === 'true')
            files = resources(content, '')
            photos = photoVariants(content)
          }
          const encode = photos.get(pathname)
          if (encode) {
            res.setHeader('Content-Type', 'image/avif')
            res.end(await encode())
            return
          }
          const media = content.assets.get(pathname)
          if (media || files.has(pathname)) {
            res.setHeader('Content-Type', mime[pathname.split('.').at(-1)!] ?? 'text/plain; charset=utf-8')
            if (media) createReadStream(media).pipe(res)
            else res.end(files.get(pathname))
            return
          }
          const article = content.articles.find(a => a.page.path === pathname || a.page.path === pathname + '/') ?? notFound
          const { render } = await server.ssrLoadModule('/scripts/render.tsx')
          const html = render(article, content.site, '', { script: '/src/client.tsx', stylesheet: '/src/styles.css' })
          res.statusCode = article === notFound ? 404 : 200
          res.setHeader('Content-Type', 'text/html; charset=utf-8')
          res.end(await server.transformIndexHtml(pathname, html))
        } catch (error) { next(error) }
      })
    },
  }],
  build: {
    manifest: true,
    license: { fileName: 'licenses/dependencies.txt' },
    rolldownOptions: { input: 'src/client.tsx' },
  },
}))

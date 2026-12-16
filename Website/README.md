# OpenLevelKit documentation

The site covers OpenWater and OpenWater Agents for Unreal Engine 5.9. React 19 renders each page to HTML at build time. Tailwind CSS 4 styles it. The browser adds search, copying, scene previews and comparison controls. The site needs no API, database, analytics account, remote fonts or Unreal installation.

## Run locally

Use a full checkout of this repository, Node.js 24 and npm. From the repository root, run these commands.

```sh
cd Website
npm ci --ignore-scripts
npm run dev
```

Open the local URL printed by Vite. Start at `/`, browse `/docs/` or `/plugins/`, and copy a task from `/prompts/`. Press Ctrl+K, Command+K or / to search. Keep the development server on loopback.

## Verify the static build

Run these commands inside `Website`. The browser tests use installed Google Chrome and start a loopback preview on port 4173. Set `BROWSER_CHANNEL=chromium` if using Playwright's Chromium instead. The clipboard tests intercept writes inside the test page.

```sh
npm test
npm run build
npm run test:browser
python ../Tools/release_check.py dist
npm run preview
```

`npm run build` type-checks, bundles the client and writes the static site to `dist/`. The preview serves this build at [localhost](http://127.0.0.1:4173/). Rebuild after editing. Keep personal configuration, raw reports and test screenshots outside the published directory.

[Documentation CI](../.github/workflows/docs.yml) exercises an example HTTPS origin on Linux. It checks links, anchors, metadata, navigation, clipboard behavior, accessibility and privacy. It publishes nothing.

## Deploy to a static host

1. Check out the **whole repository** on a trusted builder. The site reads the plugin descriptors, Markdown guides, public agent skill, tool annotations and curated WaterLab assets from the parent directory. For a private repository, you can build locally and upload only the generated output.
2. Set the build environment for the intended deployment. Use an HTTPS domain or subdomain at its root. Paths such as `/OpenWater/` are unsupported.
3. Use `Website` as the working directory and run `npm ci --ignore-scripts && npm test && npm run build`. From a repository-root build runner, use `npm --prefix Website ci --ignore-scripts && npm --prefix Website test && npm --prefix Website run build`.
4. Run the browser suite and privacy check above on the final build. Publish **only the contents of `Website/dist/`**. Leave source files, credentials, `.cache/`, the Unreal project and local release folders on the builder.
5. Enable HTTPS and directory indexes. Serve `/docs/quickstart/index.html` at `/docs/quickstart/` and redirect missing trailing slashes, preserving the query string. Serve `404.html` with status 404 for unknown routes. Disable fallback rewrites to the home page. Serve `.md` as UTF-8 Markdown, `.json` as JSON, `.avif` and `.webp` with their image types. Use long immutable caching only for hashed files in `/assets/`.
6. Check the home page, a deep guide URL, `/prompts/`, `/robots.txt` and `/sitemap.xml` on the final domain. Confirm canonical URLs and links in `/llms.txt` use that domain. Verify the source-access message before sharing links.

| Build variable | Default | When to change it |
| --- | --- | --- |
| `SITE_URL` | Unset | Set to your final HTTPS origin, for example `https://docs.example.org`, **only for an indexable build**. Use a domain you control. |
| `PUBLIC_REPOSITORY` | Unset | Set to exactly `true` once the repository is public. This enables direct GitHub file links and marks the source as public in the catalog. |

Set these as process environment variables for the build command. The domain example above is a placeholder. Changing either setting requires a rebuild. Neither setting changes GitHub permissions or deploys anything.

For a local or staging preview, leave `SITE_URL` unset. Preview pages request `noindex,nofollow`, disallow crawling and omit the sitemap and canonical URLs. These signals do **not** restrict access. A deployed copy includes guides, pictures, agent instructions and source references. Protect private previews with authentication.

## Search and agent interfaces

Production pages have separate titles, descriptions, canonical URLs, social cards, a Markdown alternate and JSON-LD for the site, breadcrumbs, plugin software and technical articles. All guide text and links render before JavaScript starts. The deployment includes an XML sitemap and a local search index fetched when the reader opens search.

| Path | Purpose |
| --- | --- |
| `/llms.txt` | Curated starting points and Markdown links for agents |
| `/llms-full.txt` | Combined documentation for tools that can read the full set |
| `/index.md` and `/docs/quickstart.md` | Home page and an example per-page Markdown export |
| `/plugins.json` | Versions, engine, module type, installation, license and source availability |
| `/prompts.json` | Copyable tasks, prerequisites and links to the guides |
| `/mcp-tools.json` | Unreal tool names, read/write access and discovery arguments |
| `/skills/openwater/SKILL.md` | The tracked OpenWater skill with web links |

These files help readers and agents discover the docs. They do not guarantee indexing or citations. Discover the live MCP schemas in Unreal before calling tools. Copying a prompt never executes a command or contacts an editor.

## Maintain the catalog

- Define plugins in [src/catalog.ts](src/catalog.ts). Give each plugin a unique ID, a stable path, its descriptor folder and a showcase image. The first entry owns `/` and all guides outside companion plugins’ `guideSlugs`. Version numbers come from `Plugins/<folder>/<folder>.uplugin`. The build checks names, module types and release status against the descriptors.
- Register each guide under a group in the same catalog. Getting-started articles live in [guides](guides/). The other authored guides come from [Docs](../Docs/). Use one H1 and stable H2 headings. Prefer links to existing source Markdown files. Review each new file and image for public distribution.
- Edit [src/prompts.ts](src/prompts.ts) for the visible prompts and JSON feed. Include prerequisites, clear scope, how to verify the result and a real guide URL. Add featured prompt IDs per plugin and test narrow screens.
- Maintain tool behavior in [Automation.md](../Docs/Automation.md) alongside the Unreal declarations. [The extractor](scripts/toolset.ts) checks every documented tool against its access annotation and fails on discrepancies. The website splits the table into a dedicated reference without changing the source guide.
- Keep the scene and comparison manifests in [gallery.html](../Docs/gallery.html) and [compare.html](../Tools/compare.html) in sync with their original captures. The build generates responsive AVIF images for photographs and preserves comparison PNGs. Motion previews load on demand.
- Keep tracked project documentation separate from local instructions. Review the final static output and run the full verification sequence before publication.

import { useEffect, useState } from 'react'
import { ArrowUpRight, BookOpen, LockKeyhole, TableOfContents } from 'lucide-react'
import { brand, plugins, repository, repositoryId, type Payload } from './catalog'
import { GuideView } from './Guide'
import { GuideDirectory, Layout } from './Navigation'
import { Catalog, Overview } from './Plugins'
import { PromptLibrary } from './PromptLibrary'
import { ComparisonViewer, SceneCards } from './Scenes'
import { CopyButton, GitHubMark, NextLink } from './ui'

function Source({ shared }: { shared: boolean }) {
  const [file, setFile] = useState('')
  useEffect(() => {
    const path = new URLSearchParams(window.location.search).get('file')
    if (path && /^[\w./ -]+$/.test(path) && !path.includes('..')) setFile(path)
  }, [])
  const url = repository + (file ? '/blob/main/' + encodeURI(file) : '')
  const clone = 'git clone ' + repository + '.git'
  return <div className="source-block">
    <h2 className="flex items-center gap-3"><GitHubMark />{repositoryId}</h2>
    {file && <p className="mt-3 font-mono text-sm break-all">{file}</p>}
    {!shared && <p className="mt-5 flex items-center gap-2 text-sm muted"><LockKeyhole size={16} />Sign in with a GitHub account that has access before opening this link.</p>}
    <div className="clone-line my-6 flex flex-wrap items-center justify-between gap-3">
      <code className="text-sm break-all">{clone}</code>
      <CopyButton text={clone} label="Copy command" />
    </div>
    <div className="flex flex-wrap items-center gap-6">
      <a className="btn primary" href={url} rel="noreferrer">Open {file ? 'file ' : ''}on GitHub <ArrowUpRight size={16} /></a>
      <NextLink href="/docs/installation/">Installation guide</NextLink>
    </div>
  </div>
}

function Content({ page, site, article }: Payload & { article?: string }) {
  if (page.kind === 'plugin') return <Overview site={site} plugin={plugins.find(p => p.id === page.plugin)!} />
  if (page.kind === 'guide') return <GuideView page={page} html={article!} />
  return <div className={'collection ' + page.kind}>
    <div className="collection-intro">
      <div className="eyebrow flex items-center gap-2"><BookOpen size={15} />{brand}</div>
      <h1>{page.title}</h1>
      <p>{page.description}</p>
    </div>
    {page.kind === 'catalog' && <Catalog site={site} />}
    {page.kind === 'directory' && <GuideDirectory />}
    {page.kind === 'source' && <Source shared={site.publicRepo} />}
    {page.kind === 'prompts' && <PromptLibrary />}
    {page.kind === 'showcase' && <>
      <SceneCards scenes={site.scenes} showcase />
      <div className="mt-10"><NextLink href="/docs/ripples/">Explore before-and-after comparisons</NextLink></div>
    </>}
    {page.compare && <ComparisonViewer data={page.compare} />}
    {page.kind === '404' && <a href="/" className="btn primary"><TableOfContents size={18} />Open documentation</a>}
  </div>
}

export function App(props: Payload & { article?: string }) {
  return <Layout page={props.page} site={props.site}><Content {...props} /></Layout>
}

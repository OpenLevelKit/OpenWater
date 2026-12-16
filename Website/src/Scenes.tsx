import { useState, type CSSProperties } from 'react'
import { ArrowRight, ArrowUpRight, ChevronLeft, ChevronRight, Columns2, Image, Play, RotateCcw } from 'lucide-react'
import { type Comparison, type Scene } from './catalog'
import { Photo } from './Photo'
import { CloseButton, Modal, NextLink } from './ui'

export function SceneViewer({ scenes, start, close }: { scenes: Scene[], start: number, close: () => void }) {
  const [index, setIndex] = useState(start)
  const [motion, setMotion] = useState(true)
  const [replay, setReplay] = useState(0)
  const item = scenes[index]
  function move(step: number) { setIndex((index + step + scenes.length) % scenes.length) }
  return <Modal variant="scene-viewer" label="WaterLab demo" close={close}>
    <div onKeyDown={e => {
      if (e.key === 'ArrowLeft') move(-1)
      if (e.key === 'ArrowRight') move(1)
    }}>
      <div className="viewer-bar flex items-center justify-between">
        <h2 aria-live="polite">{item.title}</h2>
        <div className="flex items-center gap-1">
          <button type="button" className="icon-button" data-focus aria-label="Previous demo" onClick={() => move(-1)}><ChevronLeft size={20} /></button>
          <span className="counter">{index + 1} / {scenes.length}</span>
          <button type="button" className="icon-button" aria-label="Next demo" onClick={() => move(1)}><ChevronRight size={20} /></button>
          <CloseButton onClick={close} />
        </div>
      </div>
      <div className="viewer-media relative">
        <img key={item.key + replay} src={motion ? item.clip : item.image} className="aspect-video w-full object-cover" alt={item.text} />
        <div className="absolute right-3 bottom-3 flex gap-2">
          {motion && <button type="button" className="media-button" aria-label="Replay clip" onClick={() => setReplay(v => v + 1)}><RotateCcw size={15} /></button>}
          <button type="button" className="media-button" onClick={() => setMotion(!motion)}>
            {motion ? <><Image size={15} />Still frame</> : <><Play size={15} />Play clip</>}
          </button>
        </div>
      </div>
      <div className="viewer-info flex flex-wrap items-center justify-between gap-4"><p>{item.text}</p><NextLink href={item.guide}>Scene guide</NextLink></div>
    </div>
  </Modal>
}

export function SceneCards({ scenes, showcase = false }: { scenes: Scene[], showcase?: boolean }) {
  const [open, setOpen] = useState<number>()
  return <div className="scene-grid grid gap-5 sm:grid-cols-2 lg:grid-cols-3">
    {scenes.map((scene, i) => {
      const image = <Photo kind="card" scene={scene} />
      const link = <span className="scene-label flex items-center justify-between gap-2">{scene.title}<ArrowUpRight size={17} /></span>
      return showcase ? <article className="scene-card" key={scene.key} id={scene.key}>
        <button type="button" className="scene-shot relative block w-full overflow-hidden" onClick={() => setOpen(i)}>
          {image}<span className="sr-only">Preview {scene.title}</span><span className="clip-tag"><Play size={14} fill="currentColor" /> 0:08</span>
        </button>
        <div className="flex flex-1 flex-col p-5"><h2>{scene.title}</h2><p className="mt-2 mb-5 flex-1 text-sm muted">{scene.text}</p><NextLink href={scene.guide}>Scene guide</NextLink></div>
      </article> : <a className="scene-card scene-guide" href={scene.guide} key={scene.key}>
        <div className="scene-shot overflow-hidden">{image}</div>{link}
      </a>
    })}
    {open !== undefined && <SceneViewer scenes={scenes} start={open} close={() => setOpen(undefined)} />}
  </div>
}

export function ComparisonViewer({ data }: { data: Comparison }) {
  const [split, setSplit] = useState(50)
  const [alt, setAlt] = useState(1)
  const base = data.images[0], before = data.images[alt]
  return <>
    {data.images.length > 2 && <div className="mb-4 flex flex-wrap gap-2">
      {data.images.slice(1).map((image, i) => <button type="button" className="filter" key={image.src}
        aria-pressed={alt === i + 1} onClick={() => setAlt(i + 1)}>{image.label}</button>)}
    </div>}
    <div className="compare relative overflow-hidden" style={{ '--split': split + '%' } as CSSProperties}>
      <img className="block w-full" src={base.src} alt={base.label} width={base.width} height={base.height} />
      <img className="comparison-overlay absolute inset-0 h-full w-full" src={before.src} alt={before.label} width={before.width} height={before.height} />
      <div className="compare-divider"><Columns2 size={19} /></div>
      <span className="compare-chip left-3">{before.label}</span><span className="compare-chip right-3">{base.label}</span>
      <input aria-label="Comparison split" type="range" min="0" max="100" value={split} onChange={e => setSplit(Number(e.target.value))}
        className="absolute inset-0 h-full w-full cursor-ew-resize opacity-0" />
    </div>
    <div className="mt-6 flex flex-wrap items-center justify-between gap-5">
      <p className="muted">Drag across the image or use the arrow keys to compare.</p>
      <a href="/docs/ripples/" className="text-link">Read the analysis <ArrowRight size={16} /></a>
    </div>
  </>
}

import { useEffect, useId, useRef, useState, type ReactNode } from 'react'
import { ArrowRight, Check, Copy, ExternalLink, FileText, X } from 'lucide-react'
import { brand, markdownURL } from './catalog'

export function Logo() {
  return <a className="logo inline-flex shrink-0 items-center gap-2.5" href="/">
    <img src="/logo.svg" width="32" height="32" alt="" />{brand}
  </a>
}

export function GitHubMark() {
  return <svg aria-hidden="true" width="21" height="21" viewBox="0 0 24 24" fill="currentColor">
    <path d="M12 .7a11.6 11.6 0 0 0-3.67 22.61c.58.11.79-.25.79-.56l-.02-2.16c-3.23.7-3.91-1.37-3.91-1.37-.52-1.34-1.29-1.7-1.29-1.7-1.06-.72.08-.71.08-.71 1.17.08 1.79 1.2 1.79 1.2 1.04 1.77 2.73 1.26 3.4.96.1-.75.41-1.26.74-1.55-2.58-.3-5.29-1.29-5.29-5.73 0-1.27.45-2.31 1.2-3.12-.12-.3-.52-1.48.11-3.08 0 0 .98-.32 3.2 1.19a11.07 11.07 0 0 1 5.82 0c2.22-1.51 3.19-1.19 3.19-1.19.64 1.6.24 2.78.12 3.08.75.81 1.2 1.85 1.2 3.12 0 4.45-2.72 5.43-5.3 5.72.42.36.79 1.07.79 2.16l-.02 3.18c0 .31.21.67.8.56A11.6 11.6 0 0 0 12 .7Z" />
  </svg>
}

export function Modal({ label, close, children, variant = '' }: {
  label: string, close: () => void, children: ReactNode, variant?: string
}) {
  const ref = useRef<HTMLDialogElement>(null)
  useEffect(() => {
    const dialog = ref.current!
    dialog.showModal()
    dialog.querySelector<HTMLElement>('[data-focus]')?.focus()
    const old = document.body.style.overflow
    document.body.style.overflow = 'hidden'
    return () => { dialog.close(); document.body.style.overflow = old }
  }, [])
  return <dialog ref={ref} aria-label={label} className={'modal ' + variant}
    onClick={e => { if (e.target === e.currentTarget) close() }}
    onCancel={e => { e.preventDefault(); close() }}>
    <div className="modal-inside">{children}</div>
  </dialog>
}

export const CloseButton = ({ onClick }: { onClick: () => void }) =>
  <button type="button" className="icon-button" aria-label="Close" onClick={onClick}><X size={20} /></button>

export async function copyText(text: string) {
  try {
    await navigator.clipboard.writeText(text)
    return true
  } catch {
    // Some in-app browsers block the Clipboard API even on HTTPS.
    const previous = document.activeElement
    const area = document.createElement('textarea')
    area.value = text
    area.className = 'sr-only'
    ;(document.querySelector('dialog[open]') ?? document.body).appendChild(area)
    area.select()
    try { return document.execCommand('copy') } catch { return false }
    finally { area.remove(); if (previous instanceof HTMLElement) previous.focus({ preventScroll: true }) }
  }
}

export function CopyButton({ text, label = 'Copy prompt', compact }: {
  text: string, label?: string, compact?: boolean
}) {
  const [result, setResult] = useState<'copied' | 'manual' | null>(null)
  const id = useId()
  useEffect(() => { setResult(null) }, [text])
  useEffect(() => {
    if (result !== 'copied') return
    const timer = setTimeout(() => setResult(null), 2100)
    return () => clearTimeout(timer)
  }, [result])
  return <>
    <button type="button" className={`copy-button ${compact ? 'compact' : ''}`} aria-label={result === 'copied' ? 'Copied' : label}
      onClick={async () => setResult(await copyText(text) ? 'copied' : 'manual')}>
      {result === 'copied' ? <Check size={15} /> : <Copy size={15} />}
      <span aria-live="polite">{result === 'copied' ? 'Copied' : label}</span>
    </button>
    {result === 'manual' && <Modal label="Copy manually" close={() => setResult(null)} variant="manual-copy">
      <div className="flex items-center justify-between gap-4"><label htmlFor={id}>Select and copy the text</label><CloseButton onClick={() => setResult(null)} /></div>
      <textarea data-focus id={id} readOnly value={text} onFocus={e => e.currentTarget.select()} />
    </Modal>}
  </>
}

export const MarkdownLink = ({ path }: { path: string }) =>
  <a className="text-link" href={markdownURL(path)}><FileText size={15} /> Markdown</a>

export function NextLink({ href, children, external = false }: { href: string, children: ReactNode, external?: boolean }) {
  return <a className="text-link" href={href}>{children}{external ? <ExternalLink size={15} /> : <ArrowRight size={16} />}</a>
}

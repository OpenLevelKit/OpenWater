import type { Scene } from './catalog'
import { photoSources } from './photos'

const sizes = {
  hero: '(min-width:1840px) 1550px, (max-width:990px) max(100vw, 680px), 81vw',
  catalog: '(max-width:767px) 92vw, (min-width:1330px) 600px, 45vw',
  card: '(max-width:550px) 92vw, (max-width:730px) 45vw, (min-width:1330px) 390px, 30vw',
}

// The original WaterLab JPEG remains the fallback and social sharing image.
export function Photo({ scene, alt = '', kind }: { scene: Scene, alt?: string, kind: keyof typeof sizes }) {
  const hero = kind === 'hero'
  const { image, width, height } = scene
  return <picture className="contents">
    <source type="image/avif" srcSet={photoSources(image, width)} sizes={sizes[kind]} />
    <img className={hero ? 'hero-image absolute inset-0 -z-20 h-full w-full object-cover' : undefined}
      alt={alt} src={image} width={width} height={height} loading={hero ? 'eager' : 'lazy'} fetchPriority={hero ? 'high' : 'auto'} />
  </picture>
}

import sharp from 'sharp'
import { photoWidths, photoURL } from '../src/photos.ts'
import type { Content } from './content.ts'

export function photoVariants({ site, assets }: Content) {
  const photos = new Map<string, () => Promise<Buffer>>()
  for (const scene of site.scenes) {
    const src = assets.get(scene.image)!
    for (const width of photoWidths) {
      const url = photoURL(scene.image, width)
      if (url === scene.image) throw new Error('Expected a scene JPEG')
      photos.set(url, () => sharp(src).resize({ width, withoutEnlargement: true }).avif({ quality: 56, effort: 4 }).toBuffer())
    }
  }
  return photos
}

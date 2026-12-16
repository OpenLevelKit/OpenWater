import { lstatSync, readFileSync, realpathSync } from 'node:fs'
import { resolve } from 'node:path'
import { imageSize } from 'image-size'
import sharp from 'sharp'
import { photoWidths, photoURL } from '../src/photos.ts'
import type { Content } from './content.ts'

export const mediaPattern = /^[a-z0-9-]+\.(?:jpg|png|webp)$/

export function mediaPath(url: string) {
  const file = url.slice('/media/'.length)
  const path = resolve(import.meta.dirname, '../../Docs', file)
  if (!url.startsWith('/media/') || !mediaPattern.test(file) || !lstatSync(path).isFile() || realpathSync(path) !== path) {
    throw new Error('Unapproved image ' + url)
  }
  return path
}

export function dimensions(url: string) {
  const { width, height } = imageSize(readFileSync(mediaPath(url)))
  return { width, height }
}

export function photoVariants({ assets }: Content) {
  const photos = new Map<string, () => Promise<Buffer>>()
  for (const [image, src] of assets) {
    if (!image.endsWith('.jpg')) continue
    for (const width of photoWidths(dimensions(image).width)) {
      const url = photoURL(image, width)
      photos.set(url, () => sharp(src).resize({ width, withoutEnlargement: true }).avif({ quality: 56, effort: 4 }).toBuffer())
    }
  }
  return photos
}

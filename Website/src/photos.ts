export const photoWidths = (maxWidth: number) => [480, 768, 1200, 1600].filter(width => width <= maxWidth)
export const photoURL = (jpeg: string, width: number) => jpeg.replace(/\.jpg$/, `-${width}.avif`)
export const photoSources = (jpeg: string, maxWidth: number) =>
  photoWidths(maxWidth).map(width => `${photoURL(jpeg, width)} ${width}w`).join(', ')

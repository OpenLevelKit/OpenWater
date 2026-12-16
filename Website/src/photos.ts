export const photoWidths = [480, 768, 1200, 1600]
export const photoURL = (jpeg: string, width: number) => jpeg.replace(/\.jpg$/, `-${width}.avif`)

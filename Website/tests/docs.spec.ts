import { test, expect, type Page } from '@playwright/test'
import AxeBuilder from '@axe-core/playwright'
import { featuredPrompts, prompts } from '../src/prompts'
import { guides, type SearchEntry } from '../src/catalog'

test.beforeEach(async ({ page }) => {
  // Capture requests locally so tests never overwrite a developer's clipboard.
  await page.addInitScript(() => {
    Object.defineProperty(navigator, 'clipboard', {
      configurable: true, value: { writeText: async (text: string) => { document.body.dataset.copied = text } },
    })
  })
})

async function checkFrame(page: Page) {
  const spill = await page.evaluate(() => document.documentElement.scrollWidth - innerWidth)
  expect(spill, page.url()).toBeLessThanOrEqual(1)
}

test('keyboard search and plugin switcher use real page URLs', async ({ page }) => {
  await page.goto('/')
  await expect(page.getByRole('button', { name: 'Open menu' })).toBeHidden()
  await page.keyboard.press('Control+k')
  const input = page.getByRole('combobox')
  await expect(input).toBeFocused()
  await input.fill('Unreal MCP')
  await expect(page.getByRole('option').first()).toContainText('Unreal MCP')
  await page.keyboard.press('Enter')
  await expect(page).toHaveURL(/\/docs\/automation\/#unreal-mcp$/)
  await expect(page.locator('#unreal-mcp')).toBeInViewport()
  await page.getByRole('button', { name: /Switch plugin/ }).click()
  await page.getByRole('link', { name: 'OpenWater Agents', exact: true }).first().click()
  await expect(page.getByRole('heading', { level: 1 })).toHaveText('OpenWater Agents')
  await page.getByRole('link', { name: 'Get started', exact: true }).click()
  await expect(page).toHaveURL(/\/docs\/agent-setup\/$/)
  const breadcrumb = page.getByRole('navigation', { name: 'Breadcrumb' })
  await expect(breadcrumb.getByRole('link', { name: 'OpenWater Agents' })).toHaveAttribute('href', '/plugins/openwater-agents/')
  await page.getByRole('navigation', { name: 'Adjacent guides' }).getByRole('link', { name: /Next/ }).click()
  await expect(page).toHaveURL(/\/docs\/mcp-tools\/$/)
  await page.getByRole('button', { name: /Search docs/ }).click()
  await page.getByRole('combobox').fill('no-such-guide-zzz')
  await expect(page.getByText('No matches.', { exact: false })).toBeVisible()
  await page.keyboard.press('Escape')
  await expect(page.getByRole('dialog')).toHaveCount(0)
})

test('prompt tabs copy the selected task and the library filters by plugin or task', async ({ page }) => {
  await page.goto('/')
  for (const [i, id] of featuredPrompts.openwater.entries()) {
    const tab = page.getByRole('tab').nth(i)
    await tab.click()
    await expect(tab).toHaveAttribute('aria-selected', 'true')
    const prompt = prompts.find(p => p.id === id)!
    await expect(page.getByRole('tabpanel')).toHaveText(prompt.text)
    await page.locator('.prompt-window .copy-button').click()
    await expect(page.locator('body')).toHaveAttribute('data-copied', prompt.text)
    await expect(page.getByText('Copied', { exact: true })).toBeVisible()
  }
  await page.getByRole('tab').last().focus()
  await page.keyboard.press('ArrowRight')
  await expect(page.getByRole('tab').first()).toBeFocused()
  await page.getByRole('link', { name: 'All prompts' }).click()
  await expect(page.locator('.prompt-card')).toHaveCount(prompts.length)
  await page.getByRole('button', { name: 'OpenWater Agents', exact: true }).click()
  await expect(page.locator('.prompt-card')).toHaveCount(prompts.filter(p => p.plugin === 'agents').length)
  await page.getByRole('searchbox').fill('broken sink')
  await expect(page.locator('.prompt-card')).toHaveCount(1)
  await page.getByRole('button', { name: 'Copy prompt' }).click()
  await expect(page.locator('body')).toHaveAttribute('data-copied', prompts.find(p => p.id === 'spill')!.text)
  await page.getByRole('searchbox').fill('notfoundzzz')
  await page.getByRole('button', { name: 'Show all prompts' }).click()
  await expect(page.locator('.prompt-card')).toHaveCount(prompts.length)
})

test('manual copy is possible when the browser blocks clipboard access', async ({ page }) => {
  await page.goto('/')
  await page.evaluate(() => {
    Object.defineProperty(navigator, 'clipboard', { value: undefined })
    document.execCommand = () => false
  })
  await page.getByRole('button', { name: 'Copy prompt' }).click()
  await expect(page.getByRole('textbox')).toHaveValue(prompts[0].text)
  await page.keyboard.press('Escape')
  await expect(page.getByRole('dialog')).toHaveCount(0)
})

test('guide code and page copy match the authored text', async ({ page }) => {
  await page.goto('/docs/quickstart/')
  await page.locator('[data-copy-code]').first().click()
  await expect(page.locator('body')).toHaveAttribute('data-copied', './Tools/creek.ps1 Play -Scene Shore')
  await page.getByRole('button', { name: 'Copy page' }).click()
  const md = await (await page.request.get('/docs/quickstart.md')).text()
  await expect(page.locator('body')).toHaveAttribute('data-copied', md)
  await page.getByRole('link', { name: 'Make a wave', exact: true }).last().click()
  await expect(page.locator('#make-a-wave')).toBeInViewport()
  await page.getByRole('button', { name: 'Toggle color theme' }).click()
  await page.reload()
  await expect(page.locator('html')).toHaveAttribute('data-theme', 'light')
})

test('scene previews load on demand and the comparison works without a mouse', async ({ page }) => {
  const clips: string[] = []
  page.on('request', req => { if (req.url().includes('-motion.webp')) clips.push(req.url()) })
  await page.goto('/')
  await expect(page.locator('.scene-tag')).toHaveText('Tidepool Cove')
  await page.getByRole('button', { name: 'Next scene' }).click()
  await expect(page.locator('.scene-tag')).toHaveText('Driftwood Inlet')
  expect(clips).toEqual([])
  await page.getByRole('button', { name: 'Watch demo' }).click()
  const dialog = page.getByRole('dialog')
  await expect(dialog.locator('img')).toHaveAttribute('src', '/media/driftwood-motion.webp')
  await expect.poll(() => dialog.locator('img').evaluate(img => (img as HTMLImageElement).naturalWidth)).toBeGreaterThan(0)
  await dialog.getByRole('button', { name: 'Still frame' }).click()
  await expect(dialog.locator('img')).toHaveAttribute('src', '/media/driftwood-inlet.jpg')
  await page.keyboard.press('ArrowRight')
  await expect(dialog.getByRole('heading')).toHaveText('Fern Falls')
  await page.keyboard.press('Escape')
  await expect(dialog).toHaveCount(0)
  await page.goto('/showcase/')
  await expect(page.locator('.scene-card')).toHaveCount(10)
  await page.getByRole('button', { name: 'Preview Forest Creek' }).click()
  await dialog.getByRole('link', { name: 'Scene guide' }).click()
  await expect(page).toHaveURL(/\/docs\/rendering\/$/)
  await page.goto('/showcase/compare/mobile/')
  const slider = page.getByRole('slider')
  await slider.press('ArrowLeft')
  await expect(slider).toHaveValue('49')
  const overlay = page.locator('.comparison-overlay')
  const src = await overlay.getAttribute('src')
  await page.locator('.filter').last().click()
  await expect(overlay).not.toHaveAttribute('src', src!)
})

test('phone menu and compact prompt tabs open the selected task or guide', async ({ page }) => {
  await page.setViewportSize({ width: 375, height: 812 })
  await page.goto('/')
  const menu = page.getByRole('button', { name: 'Open menu' })
  await expect(menu).toBeVisible()
  await page.getByRole('tab', { name: 'Spill test' }).click()
  await expect(page.getByRole('tabpanel')).toContainText('0.25 seconds')
  await menu.click()
  await page.getByRole('dialog').getByRole('link', { name: 'Installation', exact: true }).click()
  await expect(page.getByRole('heading', { level: 1 })).toHaveText('Install OpenWater')
  await page.getByRole('button', { name: /Search docs/ }).click()
  await expect(page.getByRole('combobox')).toBeFocused()
  await page.keyboard.press('Escape')
})

test('every indexed page fits phones and desktops and renders using local assets', async ({ page, baseURL }) => {
  test.setTimeout(120000)
  const entries: SearchEntry[] = await (await page.request.get('/search.json')).json()
  const pages = entries.filter(e => !e.path.includes('#'))
  expect(pages.length).toBeGreaterThan(guides.length)
  const failures: string[] = []
  page.on('pageerror', error => failures.push(page.url() + ' ' + error.message))
  page.on('console', message => {
    if (message.type() === 'error') failures.push(page.url() + ' ' + message.text())
  })
  page.on('request', request => {
    if (new URL(request.url()).origin !== baseURL) failures.push('external request on ' + page.url())
  })
  for (const { path } of pages) {
    const response = await page.goto(path, { waitUntil: 'domcontentloaded' })
    expect(response?.status(), path).toBe(200)
    await page.evaluate(async () => { await document.fonts.ready })
    for (const width of [320, 390, 768, 991, 1280]) {
      await page.setViewportSize({ width, height: 820 })
      await checkFrame(page)
      if (await page.locator('.prompt-tabs').count()) {
        expect(await page.locator('.prompt-tabs').evaluate(el => el.scrollWidth - el.clientWidth)).toBeLessThanOrEqual(1)
      }
    }
  }
  expect(failures).toEqual([])
})

test('deep links keep their query and fragment and missing guides serve a useful 404', async ({ page }) => {
  const redirect = await page.request.get('/docs/quickstart?via=agent', { maxRedirects: 0 })
  expect(redirect.status()).toBe(308)
  expect(redirect.headers().location).toBe('/docs/quickstart/?via=agent')
  await page.goto('/docs/quickstart?via=agent#make-a-wave')
  await expect(page).toHaveURL(/\/quickstart\/\?via=agent#make-a-wave$/)
  await expect(page.locator('#make-a-wave')).toBeInViewport()
  const response = await page.goto('/docs/no-such-topic/')
  expect(response?.status()).toBe(404)
  await expect(page.getByRole('heading', { level: 1 })).toHaveText('Page not found')
  await expect(page.locator('meta[name=robots]')).toHaveAttribute('content', 'noindex,nofollow')
  await page.getByRole('link', { name: 'Open documentation' }).click()
  await expect(page.getByRole('heading', { level: 1 })).toHaveText('OpenWater')
})

test('every guide renders without JavaScript', async ({ browser, baseURL }) => {
  const agent = await browser.newContext({ javaScriptEnabled: false, baseURL, viewport: { width: 375, height: 812 } })
  const page = await agent.newPage()
  await page.goto('/')
  await page.getByRole('link', { name: 'Documentation', exact: true }).click()
  await expect(page.locator('.guide-group a')).toHaveCount(guides.length)
  await checkFrame(page)
  await page.getByRole('link', { name: 'AI Prompts', exact: true }).click()
  await expect(page.locator('.prompt-card')).toHaveCount(prompts.length)
  for (const route of guides) {
    const response = await page.goto(route.path, { waitUntil: 'domcontentloaded' })
    expect(response?.status()).toBe(200)
    await expect(page.getByRole('heading', { level: 1 })).toHaveCount(1)
    expect((await page.locator('[data-guide]').innerText()).length).toBeGreaterThan(350)
    await checkFrame(page)
  }
  await agent.close()
})

test('accessibility checks cover documentation, prompts and dialogs', async ({ page }) => {
  test.setTimeout(90000)
  async function audit() {
    const scan = await new AxeBuilder({ page }).withTags(['wcag2a','wcag2aa','wcag21a','wcag21aa','best-practice']).analyze()
    const failures = scan.violations.map(v => [v.id, v.nodes[0].target, v.nodes[0].failureSummary])
    expect(failures, page.url()).toEqual([])
  }
  for (const path of ['/docs/', '/docs/automation/', '/docs/mcp-tools/', '/plugins/', '/prompts/', '/showcase/', '/']) {
    await page.goto(path)
    await audit()
  }
  await page.keyboard.press('Control+k')
  await page.locator('#matches a').first().waitFor()
  await audit()
  await page.keyboard.press('Escape')
  await page.getByRole('button', { name: 'Toggle color theme' }).click()
  await audit()
  await page.setViewportSize({ width: 390, height: 844 })
  await audit()
  await page.getByRole('button', { name: 'Open menu' }).click()
  await audit()
})

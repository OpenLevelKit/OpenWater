import { defineConfig } from '@playwright/test'

const url = 'http://127.0.0.1:4173'
export default defineConfig({
  testDir: './tests',
  testMatch: '**/*.spec.ts',
  use: {
    baseURL: url,
    browserName: 'chromium',
    channel: process.env.BROWSER_CHANNEL || 'chrome',
    viewport: { width: 1366, height: 900 },
    reducedMotion: 'reduce',
  },
  webServer: {
    command: 'npm run preview -- --host 127.0.0.1 --port 4173 --strictPort',
    url,
    reuseExistingServer: !process.env.CI,
  },
  reporter: 'list',
})

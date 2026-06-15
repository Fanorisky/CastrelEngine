#!/usr/bin/env node
// Open an address in Chromium without a window and print its console. Usage: node web/open.mjs URL
import { launchChromium } from './browser.mjs';

// Playwright handles this signal by closing the browser alone.
process.on('SIGTERM', () => process.exit());
const page = await (await launchChromium()).newPage();
page.on('console', (message) => console.log('page:', message.text()));
for (let i = 0; ; ++i) {
  try {
    await page.goto(process.argv[2]);
    break;
  } catch (error) {
    if (i === 50) throw error;
    await new Promise((resolve) => setTimeout(resolve, 200));
  }
}
setTimeout(() => {}, 1 << 30);

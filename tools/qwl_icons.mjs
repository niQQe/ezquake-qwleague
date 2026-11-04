#!/usr/bin/env node
// Render the QWLeague UI's SVG icons to PNGs through a headless Chrome.
//
//   node tools/qwl_icons.mjs <qwleague/frontend> <gamedir> [--cdp http://localhost:9222]
//
// Sources: every `{#snippet iName()} <svg>…</svg>` in the web app's
// LeftNav.svelte (so nav icons stay identical to the site), the EXTRA icons
// below, and static/qwl-logo-anim.svg (the nav logo). Writes
// <gamedir>/gfx/qwl/icon-<name>.png (96px, white on transparent — the UI
// tints by alpha), _logo-mark-raw.png and _logo-splash-raw.png, which
// qwl_assets.py trims into logo-mark.png and logo-splash.png.
//
// Needs a Chrome with remote debugging. From WSL, if none is listening this
// starts the Windows one headless:
//   chrome.exe --headless=new --remote-debugging-port=9222 --remote-allow-origins=*
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

const [frontend, gamedir] = process.argv.slice(2);
const cdpArg = process.argv.indexOf('--cdp');
const CDP = cdpArg > 0 ? process.argv[cdpArg + 1] : 'http://localhost:9222';
if (!frontend || !gamedir) {
  console.error('usage: node tools/qwl_icons.mjs <frontend> <gamedir> [--cdp url]');
  process.exit(1);
}

// LeftNav snippet name -> icon name in the client
const RENAME = {
  iLadder: 'ladder', iRecent: 'recent', iActiveGames: 'active', iProfile: 'profile', iStudio: 'clips',
  iChangelog: 'changelog', iShop: 'shop', iClans: 'clans', iTournaments: 'tournaments',
  iSchedule: 'schedule', iPlay: 'play-nav', iFeedback: 'feedback', iFaq: 'faq',
};

const S = (d, extra = '') =>
  `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linecap="round" stroke-linejoin="round" ${extra}>${d}</svg>`;
const EXTRA = {
  users: S('<circle cx="6" cy="5.5" r="2.2"/><path d="M2.5 13c0-2 1.6-3.4 3.5-3.4S9.5 11 9.5 13"/><circle cx="11" cy="6" r="1.8"/><path d="M11 9.6c1.6 0 2.8 1.2 2.8 3.4"/>'),
  friends: S('<circle cx="5.5" cy="5.5" r="2.2"/><path d="M1.8 13c0-2 1.7-3.5 3.7-3.5S9.2 11 9.2 13"/><circle cx="11" cy="6" r="1.8"/><path d="M10.5 9.6c2 0 3.5 1.3 3.5 3.4"/>'),
  plus: S('<path d="M8 3.5v9M3.5 8h9"/>', 'stroke-width="1.8"'),
  check: S('<path d="M3.5 8.5l3 3 6-6.5"/>', 'stroke-width="2"'),
  bell: S('<path d="M4 11V7.5a4 4 0 0 1 8 0V11l1 1.5H3z"/><path d="M6.5 14a1.5 1.5 0 0 0 3 0"/>'),
  map: S('<path d="M2 4l4-1.5 4 1.5 4-1.5v9.5l-4 1.5-4-1.5-4 1.5zM6 2.5v9.5M10 4v9.5"/>'),
  chevron: S('<path d="M6 3.5L10.5 8 6 12.5"/>', 'stroke-width="1.8"'),
  'chevron-left': S('<path d="M10 3.5L5.5 8 10 12.5"/>', 'stroke-width="1.8"'),
  'chevron-up': S('<path d="M3.5 10L8 5.5 12.5 10"/>', 'stroke-width="1.8"'),
  pause: S('<rect x="4" y="3" width="2.8" height="10" rx=".6"/><rect x="9.2" y="3" width="2.8" height="10" rx=".6"/>', 'fill="currentColor" stroke="none"'),
  'skip-back': S('<path d="M3.2 8a4.8 4.8 0 1 0 1.5-3.5"/><path d="M4.4 2.2v2.6H7"/>', 'stroke-width="1.5"'),
  'skip-fwd': S('<path d="M12.8 8a4.8 4.8 0 1 1-1.5-3.5"/><path d="M11.6 2.2v2.6H9"/>', 'stroke-width="1.5"'),
  restart: S('<path d="M3 8a5 5 0 1 0 1.6-3.7"/><path d="M3.6 1.8v3h3"/><path d="M6.8 5.9v4.2L10.2 8z" fill="currentColor" stroke="none"/>', 'stroke-width="1.5"'),
  eye2: S('<path d="M1.5 8s2.4-4.2 6.5-4.2S14.5 8 14.5 8s-2.4 4.2-6.5 4.2S1.5 8 1.5 8Z"/><circle cx="8" cy="8" r="1.9" fill="currentColor"/>', 'stroke-width="1.4"'),
  flame: S('<path d="M8 2.5c.5 2 2.8 3 2.8 6a2.8 2.8 0 0 1-5.6 0c0-1.2.6-2 1.1-2.6.2 1 .7 1.4 1.2 1.6C7.2 6 7.4 4 8 2.5z"/>'),
  gear: S('<circle cx="8" cy="8" r="2.2"/><path d="M8 1.8v1.6M8 12.6v1.6M1.8 8h1.6M12.6 8h1.6M3.6 3.6l1.1 1.1M11.3 11.3l1.1 1.1M3.6 12.4l1.1-1.1M11.3 4.7l1.1-1.1"/><circle cx="8" cy="8" r="5.2"/>', 'stroke-width="1.3"'),
  coin: S('<circle cx="8" cy="8" r="5.5"/><path d="M8 5v6M6 6.5h3a1 1 0 0 1 0 2H7a1 1 0 0 0 0 2h3"/>', 'stroke-width="1.3"'),
  star: S('<path d="M8 2.2l1.6 3.3 3.6.5-2.6 2.5.6 3.6L8 10.4l-3.2 1.7.6-3.6L2.8 6l3.6-.5z"/>'),
  eye: S('<path d="M1.5 8s2.4-4.2 6.5-4.2S14.5 8 14.5 8s-2.4 4.2-6.5 4.2S1.5 8 1.5 8Z"/><circle cx="8" cy="8" r="1.9"/>', 'stroke-width="1.4"'),
  back: S('<path d="M13 8H3.5M7.5 3.5L3 8l4.5 4.5"/>', 'stroke-width="1.8"'),
  alert: S('<path d="M8 2.3L14.2 13H1.8z"/><path d="M8 6.4v3.1"/><circle cx="8" cy="11.3" r=".55" fill="currentColor" stroke="none"/>', 'stroke-width="1.4"'),
  offline: S('<path d="M1.8 6.2a9 9 0 0 1 12.4 0M4 8.6a5.8 5.8 0 0 1 8 0M6.2 11a2.6 2.6 0 0 1 3.6 0"/><path d="M2.5 2.5l11 11"/>', 'stroke-width="1.4"'),
  lock: S('<rect x="3.5" y="7" width="9" height="6.5" rx="1.2"/><path d="M5.5 7V5.2a2.5 2.5 0 0 1 5 0V7"/>', 'stroke-width="1.5"'),
  smile: S('<circle cx="8" cy="8" r="5.8"/><path d="M5.6 9.4c.6.9 1.4 1.4 2.4 1.4s1.8-.5 2.4-1.4"/><circle cx="6" cy="6.6" r=".7" fill="currentColor"/><circle cx="10" cy="6.6" r=".7" fill="currentColor"/>', 'stroke-width="1.3"'),
  film: S('<rect x="2" y="3" width="12" height="10" rx="1.5"/><path d="M2 6h12M2 10h12M5 3v3M8 3v3M11 3v3M5 10v3M8 10v3M11 10v3"/>', 'stroke-width="1.2"'),
  trash: S('<path d="M2.8 4.5h10.4M6.2 4.5V3h3.6v1.5M4.3 4.5l.7 8.5h6l.7-8.5M6.8 7v3.8M9.2 7v3.8"/>', 'stroke-width="1.4"'),
};

function navIcons() {
  const src = fs.readFileSync(path.join(frontend, 'src/lib/components/LeftNav.svelte'), 'utf8');
  const out = {};
  const re = /\{#snippet (\w+)\(\)\}\s*(?:<!--[\s\S]*?-->\s*)*(<svg[\s\S]*?<\/svg>)\s*\{\/snippet\}/g;
  for (const m of src.matchAll(re)) {
    if (RENAME[m[1]]) out[RENAME[m[1]]] = m[2].replace(/class="[^"]*"/g, '');
  }
  return out;
}

async function cdpReady() {
  try { await (await fetch(`${CDP}/json/version`)).json(); return true; } catch { return false; }
}

async function ensureChrome() {
  if (await cdpReady()) return;
  const chrome = 'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe';
  // $env:TEMP must expand inside PowerShell, so the arguments are built there.
  execFileSync('powershell.exe', ['-NoProfile', '-Command',
    `Start-Process -FilePath '${chrome}' -ArgumentList @('--headless=new','--disable-gpu','--remote-debugging-port=9222','--remote-allow-origins=*',("--user-data-dir=" + $env:TEMP + "\\qwl-icons-chrome"),'about:blank')`],
    { timeout: 20000 });
  for (let i = 0; i < 40 && !(await cdpReady()); i++) await new Promise((r) => setTimeout(r, 250));
  if (!(await cdpReady())) throw new Error(`no Chrome DevTools at ${CDP}`);
}

async function session() {
  const t = await (await fetch(`${CDP}/json/new?about:blank`, { method: 'PUT' })).json();
  const ws = new WebSocket(t.webSocketDebuggerUrl);
  await new Promise((r) => (ws.onopen = r));
  let id = 0; const pending = new Map();
  ws.onmessage = (e) => { const m = JSON.parse(e.data); if (m.id) { pending.get(m.id)?.(m); pending.delete(m.id); } };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; pending.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  const close = async () => { ws.close(); await fetch(`${CDP}/json/close/${t.id}`); };
  return { send, close };
}

async function main() {
  await ensureChrome();
  const icons = { ...navIcons(), ...EXTRA };
  const names = Object.keys(icons);
  const cell = 64; // CSS px; captured at 2x -> 96px icon with a 16px trim
  const html = '<!doctype html><meta charset="utf-8"><style>html,body{margin:0;background:transparent}' +
    'div{position:absolute;width:48px;height:48px;color:#fff}svg{width:48px;height:48px}</style>' +
    names.map((n, i) => `<div style="left:${(i % 8) * cell + 8}px;top:${Math.floor(i / 8) * cell + 8}px">${icons[n]}</div>`).join('');

  const out = path.join(gamedir, 'gfx', 'qwl');
  fs.mkdirSync(out, { recursive: true });
  const { send, close } = await session();
  await send('Emulation.setDeviceMetricsOverride', { width: 8 * cell, height: Math.ceil(names.length / 8) * cell + 260, deviceScaleFactor: 2, mobile: false });
  await send('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } });
  await send('Page.enable');
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(html).toString('base64') });
  await new Promise((r) => setTimeout(r, 800));
  for (const [i, n] of names.entries()) {
    const clip = { x: (i % 8) * cell + 8, y: Math.floor(i / 8) * cell + 8, width: 48, height: 48, scale: 1 };
    const shot = await send('Page.captureScreenshot', { format: 'png', clip, fromSurface: true });
    fs.writeFileSync(path.join(out, `icon-${n}.png`), Buffer.from(shot.result.data, 'base64'));
  }

  // nav logo: the site's animated SVG, captured once it has settled
  const svg = fs.readFileSync(path.join(frontend, 'static/qwl-logo-anim.svg'));
  const logoHtml = `<!doctype html><style>html,body{margin:0;background:transparent;overflow:hidden}img{display:block}</style><img src="data:image/svg+xml;base64,${svg.toString('base64')}" style="width:180px;height:198px;margin:11px 10px">`;
  await send('Emulation.setDeviceMetricsOverride', { width: 200, height: 220, deviceScaleFactor: 2, mobile: false });
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(logoHtml).toString('base64') });
  await new Promise((r) => setTimeout(r, 2500));
  const logo = await send('Page.captureScreenshot', { format: 'png', fromSurface: true });
  fs.writeFileSync(path.join(out, '_logo-mark-raw.png'), Buffer.from(logo.result.data, 'base64'));
  // ...and large, for the splash the client opens on (its 4K size: no scaling up)
  const bigHtml = logoHtml.replace('width:180px;height:198px;margin:11px 10px', 'width:520px;height:572px;margin:24px 20px');
  await send('Emulation.setDeviceMetricsOverride', { width: 560, height: 620, deviceScaleFactor: 2, mobile: false });
  await send('Page.navigate', { url: 'data:text/html;base64,' + Buffer.from(bigHtml).toString('base64') });
  await new Promise((r) => setTimeout(r, 2500));
  const big = await send('Page.captureScreenshot', { format: 'png', fromSurface: true });
  fs.writeFileSync(path.join(out, '_logo-splash-raw.png'), Buffer.from(big.result.data, 'base64'));
  await close();
  console.log(`rendered ${names.length} icons + logo into ${out}`);
}

main().catch((e) => { console.error(e.message); process.exit(1); });
